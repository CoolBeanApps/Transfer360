"""Google Drive read-only source for the Transfer360 LAN companion.

Only OAuth access/refresh tokens cross the public sign-in relay. File listing and
content go from Google to this bridge, then over the existing paired LAN protocol.
"""
import contextlib
import hashlib
import json
import secrets
import threading
import time
import urllib.error
import urllib.parse
import urllib.request

DRIVE = 'https://www.googleapis.com/drive/v3/'
FOLDER = 'application/vnd.google-apps.folder'


class DriveError(ValueError):
    pass


def validator(path, size, modified):
    return '"' + hashlib.sha256(('%s\0%d\0%s' % (path, size, modified)).encode()).hexdigest()[:32] + '"'


def request_json(url, token=None, data=None, timeout=25):
    headers = {'Accept': 'application/json'}
    if token:
        headers['Authorization'] = 'Bearer ' + token
    if data is not None:
        headers['Content-Type'] = 'application/json'
        data = json.dumps(data).encode('utf-8')
    req = urllib.request.Request(url, data=data, headers=headers)
    try:
        with urllib.request.urlopen(req, timeout=timeout) as response:
            return json.load(response)
    except (urllib.error.HTTPError, urllib.error.URLError, TimeoutError) as e:
        raise DriveError('Google Drive request failed (%s)' % getattr(e, 'code', 'network')) from None


class GoogleDrive:
    def __init__(self, store, relay_url):
        self.store = store
        self.relay_url = relay_url.rstrip('/')
        parsed = urllib.parse.urlsplit(self.relay_url)
        if parsed.scheme != 'https' and not (parsed.scheme == 'http' and parsed.hostname in ('127.0.0.1', 'localhost')):
            raise ValueError('Google sign-in relay needs HTTPS (HTTP loopback is only for tests)')
        self.refresh_lock = threading.Lock()
        self.pending = None

    def start(self):
        if self.pending and self.pending['expires'] > time.time() and self.pending['status'] == 'pending':
            return self.pending
        session = request_json(self.relay_url + '/api/session', data={})
        if not all(isinstance(session.get(k), str) for k in ('id', 'secret', 'authorize_url')):
            raise DriveError('Sign-in relay returned an invalid session')
        self.pending = dict(id=session['id'], secret=session['secret'], authorize_url=session['authorize_url'],
                            ticket=secrets.token_urlsafe(16), expires=time.time()+600, status='pending')
        threading.Thread(target=self._poll, args=(self.pending,), daemon=True).start()
        return self.pending

    def _poll(self, session):
        while time.time() < session['expires'] and session['status'] == 'pending':
            try:
                req = urllib.request.Request(self.relay_url + '/api/session/' + session['id'],
                    headers={'Authorization': 'Bearer ' + session['secret'], 'Accept': 'application/json'})
                with urllib.request.urlopen(req, timeout=15) as response:
                    if response.status == 202:
                        time.sleep(2)
                        continue
                    result = json.load(response)
                if result.get('refresh_token') and result.get('access_token'):
                    with self.store.lock:
                        self.store.settings['google'] = {'access_token': result['access_token'],
                            'refresh_token': result['refresh_token'], 'expires_at': time.time()+int(result.get('expires_in', 3500))-60}
                        self.store.save()
                    session['status'] = 'connected'
                    return
                session['status'] = 'error'
                return
            except urllib.error.HTTPError as e:
                if e.code == 202:
                    time.sleep(2)
                    continue
                session['status'] = 'error'
                return
            except (urllib.error.URLError, TimeoutError, ValueError, OSError):
                time.sleep(3)
        if session['status'] == 'pending':
            session['status'] = 'expired'

    def status(self, ticket):
        session = self.pending
        if not session or ticket != session['ticket']:
            raise FileNotFoundError('Sign-in link has expired')
        if session['expires'] <= time.time() and session['status'] == 'pending':
            session['status'] = 'expired'
        return session['status']

    def token(self):
        with self.refresh_lock:
            with self.store.lock:
                saved = dict(self.store.settings.get('google') or {})
            if not saved.get('refresh_token'):
                raise DriveError('Connect Google Drive from the Xbox first')
            if saved.get('access_token') and saved.get('expires_at', 0) > time.time():
                return saved['access_token']
            result = request_json(self.relay_url + '/api/refresh', data={'refresh_token': saved['refresh_token']})
            if not result.get('access_token'):
                raise DriveError('Google session expired; connect again')
            saved['access_token'] = result['access_token']
            saved['expires_at'] = time.time()+int(result.get('expires_in', 3500))-60
            with self.store.lock:
                self.store.settings['google'] = saved
                self.store.save()
            return saved['access_token']

    def api(self, path, query):
        return request_json(DRIVE + path + '?' + urllib.parse.urlencode(query), token=self.token())

    def metadata(self, ident):
        if not ident or any(c not in 'abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-' for c in ident):
            raise ValueError('Invalid Google file ID')
        return self.api('files/' + ident, {'fields': 'id,name,mimeType,size,version,md5Checksum,trashed,capabilities(canDownload)'})

    def listing(self, folder='root', prefix='google_drive'):
        # Return at most the same 10,000 entries supported by the native client.
        entries, page = [], None
        while True:
            query = {'q': "'%s' in parents and trashed = false" % folder,
                     'fields': 'nextPageToken,files(id,name,mimeType,size,version,md5Checksum,capabilities(canDownload))',
                     'pageSize': 1000}
            if page:
                query['pageToken'] = page
            result = self.api('files', query)
            for f in result.get('files', []):
                mime = f.get('mimeType', '')
                # Native Google Docs need an export format and size; do not advertise
                # a zero-byte transfer as a valid download.
                if mime.startswith('application/vnd.google-apps.') and mime != FOLDER:
                    continue
                if mime != FOLDER and (not f.get('capabilities', {}).get('canDownload', True) or 'size' not in f):
                    continue
                size = int(f.get('size', 0))
                ident = f['id']
                path = prefix + '/' + ident
                stamp = str(f.get('version', '')) + ':' + f.get('md5Checksum', '')
                entries.append(dict(name=f['name'], path=path, kind='d' if mime == FOLDER else 'f',
                    size=size, etag=validator('google_drive/' + ident, size, stamp)))
                if len(entries) > 10000:
                    raise DriveError('This folder has too many files')
            page = result.get('nextPageToken')
            if not page:
                break
        return sorted(entries, key=lambda e: (e['kind'] != 'd', e['name'].casefold()))

    @contextlib.contextmanager
    def file_stream(self, ident, offset):
        meta = self.metadata(ident)
        if meta.get('mimeType', '').startswith('application/vnd.google-apps.') or meta.get('trashed'):
            raise DriveError('This Google file cannot be downloaded as a regular file')
        size = int(meta['size'])
        if offset < 0 or offset >= size and offset != 0:
            raise DriveError('Invalid download offset')
        stamp = str(meta.get('version', '')) + ':' + meta.get('md5Checksum', '')
        etag = validator('google_drive/' + ident, size, stamp)
        url = DRIVE + 'files/' + urllib.parse.quote(ident, safe='') + '?alt=media'
        headers = {'Authorization': 'Bearer ' + self.token(), 'Accept': 'application/octet-stream'}
        if offset:
            headers['Range'] = 'bytes=%d-' % offset
        try:
            response = urllib.request.urlopen(urllib.request.Request(url, headers=headers), timeout=30)
        except (urllib.error.HTTPError, urllib.error.URLError, TimeoutError) as e:
            raise DriveError('Google download failed (%s)' % getattr(e, 'code', 'network')) from None
        try:
            if offset and (response.status != 206 or not response.headers.get('Content-Range', '').startswith('bytes %d-' % offset)):
                raise DriveError('Google did not honor the resume offset')
            yield size, etag, response.read
        finally:
            response.close()
