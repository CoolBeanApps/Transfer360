#!/usr/bin/env python3
"""Run native controller, TLS, installer and LAN transfer paths on a host."""
import hashlib
import http.server
import importlib.util
import io
import json
import os
from pathlib import Path
import ssl
import subprocess
import tempfile
import threading
from urllib.parse import parse_qs, urlsplit
import zipfile

root = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('native_test_bridge', root/'bridge/bridge.py')
bridge = importlib.util.module_from_spec(spec)
spec.loader.exec_module(bridge)


def compile_runtime():
    build = root/'build/runtime-tls'
    build.mkdir(parents=True, exist_ok=True)
    tls = root/'vendor/mbedtls'
    flags = ['-I'+str(tls/'include'), '-I'+str(tls), '-include', str(tls/'transfer360_config.h')]
    sources = sorted((tls/'library').glob('*.c')) + [root/'vendor/puff/puff.c']
    subprocess.run(['gcc', '-O2', '-c', *flags, *map(str, sources)], cwd=build, check=True)
    objects = [build/(source.stem+'.o') for source in sources]
    subprocess.run(['g++', '-std=c++11', '-pthread', '-DTRANSFER360_HOST', '-DTRANSFER360_RUNTIME_TEST',
                    '-I'+str(root/'native'), *flags, *map(str, [root/'native'/name for name in
                    ['core.cpp', 'xbbm.cpp', 'qrcodegen.cpp', 'github_release.cpp', 'github_https.cpp']]),
                    str(root/'tests/runtime/runtime_test.cpp'), *map(str, objects),
                    '-o', str(root/'build/runtime_test')], check=True)


def make_certificate(base):
    key, pem = base/'fixture.key', base/'fixture.pem'
    subprocess.run(['openssl', 'req', '-x509', '-newkey', 'rsa:2048', '-nodes', '-days', '1',
                    '-subj', '/CN=Transfer360 test TLS', '-addext',
                    'subjectAltName=DNS:api.github.com,DNS:github.com,DNS:release-assets.githubusercontent.com',
                    '-keyout', str(key), '-out', str(pem)], capture_output=True, check=True)
    return key, pem


def main():
    compile_runtime()
    with tempfile.TemporaryDirectory(prefix='transfer360-native-') as tmp:
        base = Path(tmp)
        share, workspace = base/'share', base/'xbox'
        share.mkdir()
        workspace.mkdir()
        payload = bytes(range(256))*4096
        for name in ('payload.bin', 'restart.bin'):
            (share/name).write_bytes(payload)
        (share/'empty.bin').touch()
        (share/'stall.bin').write_bytes(b'stall')
        (share/'timeout.bin').write_bytes(b'timeout')
        store = bridge.Store(base/'data', share)
        token = store.pair(store.code)
        release = threading.Event()
        cut = False
        bridge_update_requests = []

        class LanHandler(bridge.Handler):
            def do_GET(self):
                nonlocal cut
                request = urlsplit(self.path)
                path = parse_qs(request.query).get('path', [''])[0]
                if request.path.startswith(('/api/update', '/api/xbbm/releases')):
                    bridge_update_requests.append(request.path)
                if request.path == '/api/file' and path in ('local/stall.bin', 'local/timeout.bin'):
                    if path == 'local/stall.bin':
                        (workspace/'stall-entered').touch()
                    release.wait(4)
                    self.close_connection = True
                    return
                if request.path == '/api/file' and path == 'local/restart.bin' and not cut:
                    cut = True
                    item = next(x for x in store.listing('local') if x['name'] == 'restart.bin')
                    self.send_response(200)
                    self.send_header('Content-Length', str(len(payload)))
                    self.send_header('ETag', item['etag'])
                    self.send_header('Connection', 'close')
                    self.end_headers()
                    self.wfile.write(payload[:13711])
                    self.wfile.flush()
                    self.close_connection = True
                    return
                super().do_GET()

            def do_POST(self):
                if urlsplit(self.path).path.startswith('/api/update'):
                    bridge_update_requests.append(self.path)
                super().do_POST()

        lan = bridge.Server(('127.0.0.1', 0), store)
        lan.RequestHandlerClass = LanHandler
        report_uploaded = set()

        def report_receiver(url, **kwargs):
            ident = url.split('/api/bug-reports/')[1].split('/')[0]
            if kwargs:
                report_uploaded.add(ident)
            return dict(reportId=ident, txtSaved=ident in report_uploaded, detailsSaved=not kwargs)

        lan.reporter.request = report_receiver

        from release_installer import APP_FILES
        from release_updates import DOWNLOADS
        target = '0.3.0-dev.1'
        archive_bytes = io.BytesIO()
        with zipfile.ZipFile(archive_bytes, 'w', zipfile.ZIP_DEFLATED) as archive:
            for path in APP_FILES:
                archive.writestr('Transfer360-v'+target+'/USB/Transfer360/'+path,
                                 b'XEX2fixture' if path.endswith('.xex') else b'fixture')
        package = archive_bytes.getvalue()
        asset_requests, catalog_requests = [], []

        def metadata(version, prerelease):
            name = 'Transfer360-v'+version+'.zip'
            return dict(tag_name='v'+version, draft=False, prerelease=prerelease, body='Test notes\nUnicode: café',
                        assets=[dict(name=name, state='uploaded', size=len(package),
                                     digest='sha256:'+hashlib.sha256(package).hexdigest(),
                                     browser_download_url=DOWNLOADS+'v'+version+'/'+name)])

        catalog = json.dumps([metadata('0.2.5', False), metadata('0.2.3-dev.1', True), metadata(target, True)]).encode()

        class GitHubHandler(http.server.BaseHTTPRequestHandler):
            protocol_version = 'HTTP/1.1'

            def log_message(self, *_):
                pass

            def chunks(self, data):
                self.send_response(200)
                self.send_header('Transfer-Encoding', 'chunked')
                self.send_header('Connection', 'close')
                self.end_headers()
                for offset in range(0, len(data), 527):
                    block = data[offset:offset+527]
                    self.wfile.write(f'{len(block):x}\r\n'.encode()+block+b'\r\n')
                self.wfile.write(b'0\r\n\r\n')
                self.close_connection = True

            def do_GET(self):
                host = self.headers.get('Host')
                assert self.headers.get('X-Transfer360-Key') is None
                if host == 'api.github.com' and self.path == '/repos/CoolBeanApps/Transfer360/releases?per_page=100':
                    catalog_requests.append(self.path)
                    self.chunks(catalog)
                    return
                if host == 'github.com' and self.path == '/CoolBeanApps/Transfer360/releases/download/v'+target+'/Transfer360-v'+target+'.zip':
                    self.send_response(302)
                    self.send_header('Location', 'https://release-assets.githubusercontent.com/github-production-release-asset/fixture')
                    self.send_header('Content-Length', '0')
                    self.end_headers()
                    return
                if host != 'release-assets.githubusercontent.com' or self.path != '/github-production-release-asset/fixture':
                    self.send_error(404)
                    return
                asset_requests.append(self.path)
                attempt = len(asset_requests)
                if attempt == 1:
                    self.send_response(200)
                    self.send_header('Content-Length', str(len(package)))
                    self.end_headers()
                    self.wfile.write(package[:len(package)*3//4])
                    self.wfile.flush()
                    (workspace/'update-stalled').touch()
                    release.wait(4)
                    self.close_connection = True
                elif attempt == 2:
                    self.chunks(package[:-1]+bytes([package[-1]^1]))
                elif attempt == 3:
                    self.send_response(200)
                    self.send_header('Content-Length', str(len(package)))
                    self.send_header('Connection', 'close')
                    self.end_headers()
                    self.wfile.write(package[:-20])
                    self.close_connection = True
                else:
                    self.chunks(package)

        github = http.server.ThreadingHTTPServer(('127.0.0.1', 0), GitHubHandler)
        key, pem = make_certificate(base)
        context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        context.maximum_version = ssl.TLSVersion.TLSv1_2
        context.load_cert_chain(pem, key)
        github.socket = context.wrap_socket(github.socket, server_side=True)
        threads = [threading.Thread(target=server.serve_forever, daemon=True) for server in (lan, github)]
        for thread in threads:
            thread.start()
        try:
            env = dict(os.environ, TRANSFER360_TEST_CA=str(pem), TRANSFER360_TEST_HTTPS_PORT=str(github.server_port))
            result = subprocess.run([str(root/'build/runtime_test'), str(workspace), str(lan.server_port), token],
                                    env=env, capture_output=True, text=True, timeout=45)
            (root/'build/native-runtime-tests.log').write_text(result.stdout+result.stderr)
            print(result.stdout+result.stderr, end='')
            if result.returncode:
                raise SystemExit(result.returncode)
            assert len(catalog_requests) >= 2 and len(asset_requests) == 4, (catalog_requests, asset_requests)
            assert not bridge_update_requests, bridge_update_requests
            print('Native TLS update and companion integration passed. All update requests went directly to the GitHub fixture.')
        finally:
            release.set()
            for server in (github, lan):
                server.shutdown()
                server.server_close()
            for thread in threads:
                thread.join()


if __name__ == '__main__':
    main()
