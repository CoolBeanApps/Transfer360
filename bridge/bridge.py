#!/usr/bin/env python3
"""Transfer360 LAN companion. Python standard library; no video processing."""
import argparse
import contextlib
import ftplib
import hashlib
import hmac
import html
import http.server
import ipaddress
import json
import logging
import logging.handlers
import os
from pathlib import Path
import posixpath
import re
import secrets
import socket
import ssl
import stat
import sys
import threading
import time
from urllib.parse import parse_qs, quote, unquote, urlsplit
sys.path.insert(0, str(Path(__file__).resolve().parent))
from google_drive import GoogleDrive, DriveError
from qrencoder import QRCode, QRErrorCorrectLevel
from release_updates import ReleaseChecker, UpdateError
from bug_reports import Reporter, ReportError
from release_installer import ReleaseInstaller
from xbbm import release_wire, ReportAdapter

VERSION = '0.2.3-dev.1'
MAX_ITEMS = 10000


def parts(value):
    if not isinstance(value, str) or '\\' in value or any(ord(c) < 32 for c in value):
        raise ValueError('Invalid path')
    p = value.strip('/').split('/') if value.strip('/') else []
    if any(c in ('.', '..') for c in p):
        raise ValueError('Parent paths are not allowed')
    return p


def wire(entries):
    return ''.join('%s\t%s\t%d\t%s\t%s\n' % (
        e['kind'], quote(e['name'], safe=''), e['size'],
        quote(e['path'], safe=''), e.get('etag', '-')) for e in entries).encode('ascii')


def validator(path, size, modified):
    return '"' + hashlib.sha256(('%s\0%d\0%s' % (path, size, modified)).encode()).hexdigest()[:32] + '"'


class Store:
    def __init__(self, data, share, extra_shares=None, share_name="ZimaOS shared folder"):
        self.data, self.share = Path(data), Path(share)
        self.data.mkdir(parents=True, exist_ok=True)
        self.share.mkdir(parents=True, exist_ok=True)
        self.local_shares = {'local': {'name': str(share_name).strip()[:80] or 'Shared folder', 'root': self.share}}
        if extra_shares is not None and not isinstance(extra_shares, list):
            raise ValueError('TRANSFER360_EXTRA_SHARES must be a JSON array')
        for item in extra_shares or []:
            if not isinstance(item, dict):
                raise ValueError('Each extra share needs id, name and path')
            alias = item.get('id', '')
            if not isinstance(alias, str) or not re.fullmatch(r'[A-Za-z][A-Za-z0-9_-]{0,31}', alias):
                raise ValueError('Share id must start with a letter and use only letters, digits, _ or -')
            ident = 'share_' + alias.lower()
            if ident in self.local_shares:
                raise ValueError('Duplicate shared-folder id: ' + alias)
            root = Path(item.get('path', ''))
            if not root.is_absolute() or not root.is_dir():
                raise ValueError('Extra share path must be an existing absolute container folder: ' + str(root))
            self.local_shares[ident] = {'name': str(item.get('name', alias)).strip()[:80] or alias, 'root': root}
        self.lock = threading.RLock()
        self.file = self.data / 'settings.json'
        self.settings = {'tokens': [], 'ftp': [], 'google': None}
        if self.file.exists():
            try:
                saved = json.loads(self.file.read_text())
                if not isinstance(saved, dict) or not isinstance(saved.get('tokens', []), list) or not isinstance(saved.get('ftp', []), list):
                    raise ValueError('Invalid settings file')
                self.settings.update(saved)
            except (ValueError, UnicodeError):
                os.replace(self.file, self.data / ('settings.corrupt.%d.json' % time.time_ns()))
        self.code = ''
        self.code_until = 0
        self.new_code()
        relay = os.environ.get('TRANSFER360_GOOGLE_RELAY', '')
        self.google = GoogleDrive(self, relay) if relay else None

    def save(self):
        temp = self.file.with_suffix('.tmp')
        fd = os.open(temp, os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o600)
        with os.fdopen(fd, 'w') as f:
            json.dump(self.settings, f)
            f.flush()
            os.fsync(f.fileno())
        os.replace(temp, self.file)

    def new_code(self):
        with self.lock:
            self.code = '%06d' % secrets.randbelow(1000000)
            self.code_until = time.monotonic() + 600
            return self.code

    def pair(self, code):
        with self.lock:
            if not self.code or time.monotonic() > self.code_until or not hmac.compare_digest(code, self.code):
                raise PermissionError('Incorrect or expired pairing code. Create a new code in the dashboard.')
            token = secrets.token_hex(24)
            self.settings['tokens'].append(hashlib.sha256(token.encode()).hexdigest())
            self.settings['tokens'] = self.settings['tokens'][-32:]
            self.code = ''
            self.save()
            return token

    def authorized(self, token):
        digest = hashlib.sha256(token.encode()).hexdigest()
        with self.lock:
            return any(hmac.compare_digest(digest, t) for t in self.settings['tokens'])

    def sources(self):
        with self.lock:
            entries = [dict(id=ident, name=share['name'], kind='d', path=ident, size=0, source_type='local')
                    for ident, share in self.local_shares.items()] + [
                dict(id=x['id'], name=x['name'], kind='d', path=x['id'], size=0, source_type='ftp')
                for x in self.settings['ftp']]
            if self.google and self.settings.get('google'):
                entries.append(dict(id='google_drive', name='Google Drive', kind='d', path='google_drive',
                                    size=0, source_type='google'))
            return entries

    def source(self, ident):
        with self.lock:
            for s in self.settings['ftp']:
                if s['id'] == ident:
                    return dict(s)
        raise FileNotFoundError('Source no longer exists')

    def add_ftp(self, obj):
        host = str(obj.get('host', '')).strip()
        user = str(obj.get('username', 'anonymous'))
        password = str(obj.get('password', ''))
        name = str(obj.get('name', host)).strip()[:80]
        root = '/' + '/'.join(parts(str(obj.get('root', '/'))))
        if not host or any(c in host for c in '\r\n/\\\0') or any(c in user + password for c in '\r\n\0'):
            raise ValueError('Enter a valid FTP host and credentials')
        port = int(obj.get('port', 21))
        if not 1 <= port <= 65535:
            raise ValueError('Invalid FTP port')
        source = dict(id=secrets.token_hex(6), host=host, port=port, username=user,
                      password=password, name=name or host, root=root, tls=bool(obj.get('tls', False)))
        # Save only a connection that can actually log in and read its root.
        with ftp_session(source) as ftp:
            ftp.cwd(root)
        with self.lock:
            self.settings['ftp'].append(source)
            self.save()
        return source['id']

    @contextlib.contextmanager
    def local_fd(self, rel, directory=False, root=None):
        # Walk relative to an open root. No symlinks, including parent components.
        chain = parts(rel)
        fd = os.open(self.share if root is None else root, os.O_RDONLY | os.O_DIRECTORY)
        try:
            for i, component in enumerate(chain):
                flags = os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK
                if i < len(chain) - 1 or directory:
                    flags |= os.O_DIRECTORY
                newfd = os.open(component, flags, dir_fd=fd)
                os.close(fd)
                fd = newfd
            st = os.fstat(fd)
            if directory and not stat.S_ISDIR(st.st_mode):
                raise NotADirectoryError('Not a folder')
            if not directory and not stat.S_ISREG(st.st_mode):
                raise ValueError('Not a regular file')
            yield fd, st
        finally:
            os.close(fd)

    def listing(self, path):
        pathparts = parts(path)
        if not pathparts:
            return self.sources()
        ident, relparts = pathparts[0], pathparts[1:]
        rel = '/'.join(relparts)
        entries = []
        if ident == 'google_drive':
            if not self.google:
                raise DriveError('Google Drive is not configured on this bridge')
            return self.google.listing(relparts[-1] if relparts else 'root', '/'.join(pathparts))
        if ident in self.local_shares:
            with self.local_fd(rel, True, self.local_shares[ident]['root']) as (fd, _):
                for name in os.listdir(fd):
                    if len(entries) >= MAX_ITEMS:
                        raise ValueError('This folder has too many files; split it into smaller folders')
                    try:
                        if not parts(name) or '/' in name or '\\' in name:
                            continue
                    except ValueError:
                        continue
                    st = os.stat(name, dir_fd=fd, follow_symlinks=False)
                    if not (stat.S_ISDIR(st.st_mode) or stat.S_ISREG(st.st_mode)):
                        continue
                    remote = '/'.join(pathparts + [name])
                    entries.append(dict(name=name, path=remote, kind='d' if stat.S_ISDIR(st.st_mode) else 'f',
                                        size=st.st_size if stat.S_ISREG(st.st_mode) else 0,
                                        etag=validator(remote, st.st_size, '%d:%d:%d' % (st.st_mtime_ns, st.st_dev, st.st_ino))))
        else:
            source = self.source(ident)
            with ftp_session(source) as ftp:
                target = posixpath.join(source['root'], *relparts)
                ftp.cwd(target)
                try:
                    rows = list(ftp.mlsd())
                except ftplib.error_perm as e:
                    if not str(e).startswith(('500', '501', '502', '504')):
                        raise
                    rows = []
                    for name in ftp.nlst():
                        name = posixpath.basename(name.rstrip('/'))
                        if name in ('', '.', '..'):
                            continue
                        try:
                            ftp.cwd(posixpath.join(target, name))
                            ftp.cwd(target)
                            rows.append((name, {'type': 'dir'}))
                        except ftplib.error_perm:
                            ftp.voidcmd('TYPE I')
                            size = ftp.size(name)
                            try:
                                modified = ftp.sendcmd('MDTM ' + name)[4:]
                            except ftplib.error_perm:
                                modified = ''
                            rows.append((name, {'type': 'file', 'size': str(size), 'modify': modified}))
                for name, facts in rows:
                    if facts.get('type') not in ('dir', 'file') or name in ('.', '..'):
                        continue
                    if '/' in name or not parts(name):
                        continue
                    remote = '/'.join(pathparts + [name])
                    size = int(facts.get('size', 0))
                    stamp = facts.get('modify', '')
                    # Without a modification stamp, a fresh identity prevents unsafe resume.
                    etag = validator(remote, size, stamp) if stamp else '-'
                    entries.append(dict(name=name, path=remote, size=size, etag=etag,
                                        kind='d' if facts['type'] == 'dir' else 'f'))
                    if len(entries) > MAX_ITEMS:
                        raise ValueError('Too many files in this folder')
        return sorted(entries, key=lambda e: (e['kind'] != 'd', e['name'].casefold()))

    def manifest(self, path):
        pp = parts(path)
        if len(pp) < 2:
            raise ValueError('Select a folder inside a source')
        result = []
        stack = [('/'.join(pp), pp[-1], 0)]
        while stack:
            parent, prefix, depth = stack.pop()
            if depth > 32:
                raise ValueError('Folder tree is too deep')
            for e in self.listing(parent):
                relative = prefix + '/' + e['name']
                if e['kind'] == 'd':
                    stack.append((e['path'], relative, depth + 1))
                else:
                    result.append(dict(e, name=relative))
                    if len(result) > MAX_ITEMS:
                        raise ValueError('Queue up smaller folders, at most 10000 files at once')
        return result

    @contextlib.contextmanager
    def file_stream(self, path, offset):
        pp = parts(path)
        if len(pp) < 2:
            raise ValueError('Select a file')
        if pp[0] == 'google_drive':
            if not self.google:
                raise DriveError('Google Drive is not configured on this bridge')
            with self.google.file_stream(pp[-1], offset) as stream:
                yield stream
        elif pp[0] in self.local_shares:
            with self.local_fd('/'.join(pp[1:]), root=self.local_shares[pp[0]]['root']) as (fd, st):
                etag = validator('/'.join(pp), st.st_size, '%d:%d:%d' % (st.st_mtime_ns, st.st_dev, st.st_ino))
                with os.fdopen(os.dup(fd), 'rb') as f:
                    f.seek(offset)
                    yield st.st_size, etag, f.read
        else:
            source = self.source(pp[0])
            with ftp_session(source) as ftp:
                target = posixpath.join(source['root'], *pp[1:])
                ftp.voidcmd('TYPE I')
                size = ftp.size(target)
                if size is None:
                    raise ValueError('FTP server did not provide the file size')
                try:
                    modified = ftp.sendcmd('MDTM ' + target)[4:]
                except ftplib.error_perm:
                    modified = ''
                if offset and not modified:
                    raise ValueError('This FTP server cannot safely resume this file. Start a fresh transfer.')
                etag = validator('/'.join(pp), size, modified) if modified else '-'
                conn, _ = ftp.ntransfercmd('RETR ' + target, rest=offset if offset else None)
                try:
                    yield size, etag, conn.recv
                finally:
                    conn.close()


@contextlib.contextmanager
def ftp_session(source):
    ftp = ftplib.FTP_TLS(context=ssl.create_default_context()) if source['tls'] else ftplib.FTP()
    try:
        ftp.connect(source['host'], source['port'], timeout=25)
        ftp.login(source['username'], source['password'])
        if source['tls']:
            ftp.prot_p()
        ftp.set_pasv(True)
        yield ftp
    finally:
        ftp.close()


class Server(http.server.ThreadingHTTPServer):
    daemon_threads = True
    allow_reuse_address = True
    def __init__(self, address, store):
        super().__init__(address, Handler)
        self.store = store
        self.throttle = {}
        self.rate_lock = threading.Lock()
        self.stream_slots = threading.BoundedSemaphore(4)
        self.release_checker = ReleaseChecker()
        self.reporter = Reporter()
        self.installer = ReleaseInstaller(self.release_checker)
        self.xbbm_reports = ReportAdapter(self.reporter)


class Handler(http.server.BaseHTTPRequestHandler):
    protocol_version = 'HTTP/1.1'
    server_version = 'Transfer360/' + VERSION

    def log_message(self, fmt, *args):
        # Never log URLs: pairing codes and source paths must stay out of logs.
        logging.info('%s %s', self.client_address[0], getattr(self, 'response_code', '-'))

    def respond(self, status, body=b'', content_type='text/plain; charset=utf-8', **headers):
        if isinstance(body, str):
            body = body.encode()
        self.response_code = status
        self.send_response(status)
        self.send_header('Content-Type', content_type)
        self.send_header('Content-Length', str(len(body)))
        self.send_header('Cache-Control', 'no-store')
        self.send_header('X-Content-Type-Options', 'nosniff')
        self.send_header('Connection', 'close')
        self.send_header('Content-Security-Policy', "default-src 'self'; style-src 'self' 'unsafe-inline'; script-src 'self' 'unsafe-inline'; frame-ancestors 'none'")
        for key, value in headers.items():
            self.send_header(key.replace('_', '-'), str(value))
        self.end_headers()
        self.wfile.write(body)
        self.close_connection = True

    def json(self, status, obj):
        self.respond(status, json.dumps(obj).encode(), 'application/json')

    def check_origin(self):
        origin = self.headers.get('Origin')
        if origin and urlsplit(origin).netloc != self.headers.get('Host'):
            raise PermissionError('Cross-site request rejected')

    def do_GET(self):
        try:
            self.check_origin()
            url = urlsplit(self.path)
            args = parse_qs(url.query)
            path = args.get('path', [''])[0]
            store = self.server.store
            if url.path == '/':
                return self.respond(200, Path(__file__).with_name('dashboard.html').read_bytes(), 'text/html; charset=utf-8')
            if url.path == '/health':
                return self.json(200, {'app': 'Transfer360', 'version': VERSION})
            if url.path.startswith('/connect/'):
                if not store.google:
                    return self.respond(404, 'Google Drive sign-in is not configured')
                suffix = url.path[len('/connect/'):]
                ticket = suffix.removesuffix('/status') if suffix.endswith('/status') else suffix
                current = store.google.status(ticket)
                if suffix.endswith('/status'):
                    return self.json(200, {'status': current})
                session = store.google.pending
                safe_link = html.escape(session['authorize_url'], quote=True)
                page = '''<!doctype html><html lang="en"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Connect Google Drive · Transfer360</title><style>body{background:#0b1017;color:#edf3fa;font:18px system-ui;
max-width:560px;margin:8vh auto;padding:24px}p{color:#acbdce}a{display:inline-block;background:#63e2c3;color:#09251d;
padding:15px 20px;border-radius:10px;text-decoration:none;font-weight:700}</style><h1>Connect Google Drive</h1>
<p>Sign in on Google's site. Your files will download through your local bridge to your Xbox.</p>
<a href="%s" rel="noreferrer">Continue with Google</a><p id="status">Waiting for approval…</p>
<script>setInterval(async()=>{try{let r=await fetch(location.pathname+'/status');let d=await r.json();
if(d.status==='connected')document.getElementById('status').textContent='Connected. Return to your Xbox.';
if(d.status==='error'||d.status==='expired')document.getElementById('status').textContent='Sign-in failed or expired. Start again on Xbox.';
}catch(e){}},2500)</script></html>''' % safe_link
                return self.respond(200, page, 'text/html; charset=utf-8')
            if url.path == '/dashboard':
                return self.json(200, {'version': VERSION, 'code': store.code if time.monotonic() < store.code_until else '',
                                      'sources': store.sources(), 'devices': len(store.settings['tokens']),
                                      'google_enabled': bool(store.google),
                                      'google_connected': bool(store.settings.get('google'))})
            if url.path == '/api/pair':
                ip = self.client_address[0]
                with self.server.rate_lock:
                    attempts = [x for x in self.server.throttle.get(ip, []) if x > time.monotonic() - 60]
                    if len(attempts) >= 8:
                        return self.respond(429, 'Too many attempts. Wait one minute.')
                    attempts.append(time.monotonic())
                    self.server.throttle[ip] = attempts
                return self.respond(200, store.pair(args.get('code', [''])[0]))
            token = self.headers.get('X-Transfer360-Key', '')
            if not store.authorized(token):
                return self.respond(401, 'Pair this Xbox from the Connection screen first.')
            if url.path == '/api/xbbm/releases':
                try:
                    return self.respond(200, release_wire(self.server.release_checker, args.get('version', [''])[0], args.get('channel', ['developer'])[0]))
                except UpdateError as exc:
                    return self.respond(503, str(exc))
            if url.path == '/api/xbbm/report/status':
                try:
                    return self.respond(200, self.server.xbbm_reports.status(args.get('id', [''])[0]))
                except ReportError as exc:
                    return self.respond(503, str(exc))
            if url.path == '/api/report/status':
                try:
                    return self.respond(200, self.server.reporter.status(token, args.get('id', [''])[0]))
                except ReportError as exc:
                    return self.respond(503, str(exc))
            if url.path == '/api/update/file':
                return self.respond(200, self.server.installer.file(args.get('version', [''])[0],
                                    args.get('path', [''])[0]), 'application/octet-stream')
            if url.path == '/api/update':
                try:
                    return self.respond(200, self.server.release_checker.check(args.get('version', [''])[0]))
                except UpdateError as exc:
                    return self.respond(503, str(exc))
            if url.path == '/api/google-qr':
                if not store.google:
                    return self.respond(503, 'Google Drive sign-in needs a configured HTTPS callback relay.')
                host = self.headers.get('Host', '')
                if not re.fullmatch(r'[A-Za-z0-9.-]+:[0-9]{1,5}', host):
                    return self.respond(400, 'Invalid local server address')
                session = store.google.start()
                link = 'http://' + host + '/connect/' + session['ticket']
                qr = QRCode(None, QRErrorCorrectLevel.M)
                qr.addData(link)
                qr.make()
                n = qr.getModuleCount()
                if n > 65:
                    return self.respond(500, 'QR link is too long')
                matrix = ''.join(''.join('1' if qr.isDark(y, x) else '0' for x in range(n))+'\n' for y in range(n))
                return self.respond(200, link+'\n'+matrix)
            if url.path == '/api/google-status':
                if not store.google or not store.google.pending:
                    return self.respond(200, 'idle')
                return self.respond(200, store.google.status(store.google.pending['ticket']))
            if url.path == '/api/list':
                return self.respond(200, wire(store.listing(path)))
            if url.path == '/api/manifest':
                return self.respond(200, wire(store.manifest(path)))
            if url.path == '/api/file':
                if not self.server.stream_slots.acquire(blocking=False):
                    return self.respond(503, 'Four transfers are already active. Try again shortly.')
                try:
                    return self.serve_file(path)
                finally:
                    self.server.stream_slots.release()
            return self.respond(404, 'Unknown endpoint')
        except (BrokenPipeError, ConnectionResetError, socket.timeout):
            logging.info('Transfer connection closed')
        except PermissionError as e:
            self.respond(403, str(e))
        except (FileNotFoundError, NotADirectoryError):
            self.respond(404, 'File or folder not found. Refresh the source.')
        except (ValueError, OSError, ftplib.Error) as e:
            # FTP errors may include filenames, never credentials or commands.
            self.respond(400, 'Source error: ' + str(e)[:350])
        except Exception:
            logging.exception('Internal request failure')
            self.respond(500, 'Internal bridge error. Check the server log.')

    def serve_file(self, path):
        raw = self.headers.get('Range', '')
        offset = 0
        if raw:
            if not raw.startswith('bytes=') or not raw.endswith('-') or not raw[6:-1].isdigit():
                return self.respond(416, 'Only a single open-ended byte range is supported')
            offset = int(raw[6:-1])
        with self.server.store.file_stream(path, offset) as (size, etag, read):
            expected = self.headers.get('If-Match')
            # '-' is explicitly used when a remote server offers no stable validator.
            if expected and expected != '-' and etag != expected:
                return self.respond(412, 'Source changed. Remove its partial file and queue it again.')
            if offset and (not expected or expected == '-' or etag == '-'):
                return self.respond(412, 'Resume requires a stable source identity. Start again.')
            if offset > size or (offset == size and size > 0):
                return self.respond(416, 'Resume position is outside the file', Content_Range='bytes */%d' % size)
            self.response_code = 206 if raw else 200
            self.send_response(self.response_code)
            self.send_header('Content-Type', 'application/octet-stream')
            self.send_header('Content-Length', str(size - offset))
            self.send_header('Accept-Ranges', 'bytes')
            self.send_header('ETag', etag)
            self.send_header('Connection', 'close')
            if raw:
                self.send_header('Content-Range', 'bytes %d-%d/%d' % (offset, size - 1, size))
            self.end_headers()
            left = size - offset
            while left:
                chunk = read(min(128 * 1024, left))
                if not chunk:
                    break
                self.wfile.write(chunk)
                left -= len(chunk)
            self.close_connection = True

    def do_POST(self):
        try:
            self.check_origin()
            if urlsplit(self.path).path == '/api/xbbm/report/upload':
                key = self.headers.get('X-Transfer360-Key', '')
                if not self.server.store.authorized(key):
                    return self.respond(401, 'Pair the companion before sending diagnostics.')
                size = int(self.headers.get('Content-Length', '0'))
                if self.headers.get('Content-Type') != 'application/json' or not 1 <= size <= 4096 or self.headers.get('Transfer-Encoding'):
                    return self.respond(400, 'Invalid report request')
                try:
                    return self.respond(200, self.server.xbbm_reports.upload(key, json.loads(self.rfile.read(size))))
                except ReportError as exc:
                    return self.respond(503, str(exc))
            if urlsplit(self.path).path == '/api/update/prepare':
                if not self.server.store.authorized(self.headers.get('X-Transfer360-Key', '')):
                    return self.respond(401, 'Pair this Xbox before downloading an update.')
                size = int(self.headers.get('Content-Length', '0'))
                if self.headers.get('Content-Type') != 'application/json' or not 1 <= size <= 512 or self.headers.get('Transfer-Encoding'):
                    return self.respond(400, 'Invalid update request')
                obj = json.loads(self.rfile.read(size))
                if not isinstance(obj, dict) or set(obj) not in ({'installed', 'target'}, {'installed', 'target', 'channel', 'previous'}):
                    return self.respond(400, 'Invalid update fields')
                if 'previous' in obj and type(obj['previous']) is not bool:
                    return self.respond(400, 'Invalid previous-version selection')
                try:
                    if 'channel' in obj:
                        return self.respond(200, self.server.installer.prepare(obj['installed'], obj['target'], obj['channel'], obj['previous']))
                    return self.respond(200, self.server.installer.prepare(obj['installed'], obj['target']))
                except UpdateError as exc:
                    return self.respond(503, str(exc))
            if urlsplit(self.path).path == '/api/report/start':
                token = self.headers.get('X-Transfer360-Key', '')
                if not self.server.store.authorized(token):
                    return self.respond(401, 'Pair this Xbox before creating a report.')
                if self.headers.get('Content-Type') != 'application/json':
                    return self.respond(415, 'JSON diagnostic counters required')
                size = int(self.headers.get('Content-Length', '0'))
                if not 1 <= size <= 4096 or self.headers.get('Transfer-Encoding'):
                    return self.respond(413, 'Invalid report size')
                obj = json.loads(self.rfile.read(size))
                try:
                    return self.respond(200, self.server.reporter.start(token, obj))
                except ReportError as exc:
                    return self.respond(503, str(exc))
            if self.headers.get('X-Transfer360-Dashboard') != '1':
                raise PermissionError('Dashboard request header missing')
            if 'application/json' not in self.headers.get('Content-Type', ''):
                raise ValueError('JSON body required')
            size = int(self.headers.get('Content-Length', 0))
            if size < 0 or size > 16384:
                raise ValueError('Request too large')
            obj = json.loads(self.rfile.read(size) or b'{}')
            path = urlsplit(self.path).path
            store = self.server.store
            if path == '/dashboard/code':
                return self.json(200, {'code': store.new_code()})
            if path == '/dashboard/ftp':
                return self.json(200, {'id': store.add_ftp(obj)})
            if path == '/dashboard/google/start':
                if not store.google:
                    return self.respond(503, 'Set TRANSFER360_GOOGLE_RELAY to enable Google Drive sign-in')
                session = store.google.start()
                return self.json(200, {'authorize_url': session['authorize_url']})
            if path == '/dashboard/google/remove':
                with store.lock:
                    store.settings['google'] = None
                    store.save()
                return self.json(200, {'ok': True})
            if path == '/dashboard/remove':
                with store.lock:
                    store.settings['ftp'] = [s for s in store.settings['ftp'] if s['id'] != obj.get('id')]
                    store.save()
                return self.json(200, {'ok': True})
            if path == '/dashboard/revoke':
                with store.lock:
                    store.settings['tokens'] = []
                    store.save()
                return self.json(200, {'ok': True})
            self.respond(404, 'Unknown endpoint')
        except PermissionError as e:
            self.respond(403, str(e))
        except (ValueError, OSError, ftplib.Error) as e:
            self.respond(400, str(e)[:350])


def discovery(server, stop):
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    sock.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    try:
        sock.bind(('', int(os.environ.get('TRANSFER360_DISCOVERY_PORT', '8101'))))
        sock.settimeout(1)
        while not stop.is_set():
            try:
                data, sender = sock.recvfrom(512)
                if data == b'TRANSFER360_DISCOVER_V1':
                    sock.sendto(('TRANSFER360\t%d\tZimaOS Transfer360\n' % server.server_port).encode(), sender)
            except socket.timeout:
                pass
    finally:
        sock.close()


def main():
    p = argparse.ArgumentParser()
    p.add_argument('--bind', default='0.0.0.0')
    p.add_argument('--port', type=int, default=int(os.environ.get('TRANSFER360_PORT', 8100)))
    p.add_argument('--data', default=os.environ.get('TRANSFER360_DATA', '/data'))
    p.add_argument('--share', default=os.environ.get('TRANSFER360_SHARE', '/shares'))
    p.add_argument('--share-name', default=os.environ.get('TRANSFER360_SHARE_NAME', 'ZimaOS shared folder'))
    p.add_argument('--extra-shares', default=os.environ.get('TRANSFER360_EXTRA_SHARES', '[]'))
    args = p.parse_args()
    try:
        extra_shares = json.loads(args.extra_shares)
        store = Store(args.data, args.share, extra_shares, args.share_name)
    except (ValueError, TypeError) as e:
        p.error(str(e))
    handler = logging.handlers.RotatingFileHandler(store.data / 'transfer360-bridge.log', maxBytes=1024*1024, backupCount=1)
    logging.basicConfig(level=logging.INFO, handlers=[handler], format='%(asctime)s %(levelname)s %(message)s')
    server = Server((args.bind, args.port), store)
    stop = threading.Event()
    threading.Thread(target=discovery, args=(server, stop), daemon=True).start()
    print('Transfer360 %s listening on port %d' % (VERSION, server.server_port), flush=True)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        stop.set()
        server.server_close()


if __name__ == '__main__':
    main()
