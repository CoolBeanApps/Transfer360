"""Local end-to-end contract test. No Google account, SDK or public host needed."""
import contextlib
import http.client
import http.server
import importlib.util
import json
import os
import sys
from pathlib import Path
import tempfile
import threading
import time
import unittest
from unittest.mock import patch
from urllib.parse import parse_qs, quote, urlsplit

from relay import oauth_relay
ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('transfer360_bridge_google_test', ROOT/'bridge/bridge.py')
bridge = importlib.util.module_from_spec(spec)
spec.loader.exec_module(bridge)
google_drive = sys.modules[bridge.GoogleDrive.__module__]

PAYLOAD = bytes(range(256))*512


class FakeGoogle(http.server.BaseHTTPRequestHandler):
    def log_message(self, *args):
        pass

    def do_GET(self):
        if self.headers.get('Authorization') != 'Bearer mock-access':
            return self.reply(401, b'bad token')
        path = urlsplit(self.path)
        if path.path == '/drive/v3/files':
            query = parse_qs(path.query)['q'][0]
            files = ([{'id':'folder1','name':'Videos','mimeType':google_drive.FOLDER},
                      {'id':'doc1','name':'Notes','mimeType':'application/vnd.google-apps.document'}]
                     if "'root'" in query else
                     [{'id':'file1','name':'clip.bin','mimeType':'application/octet-stream','size':str(len(PAYLOAD)),
                       'version':'7','md5Checksum':'abc','capabilities':{'canDownload':True}}])
            return self.reply(200, json.dumps({'files':files}).encode(), 'application/json')
        if path.path == '/drive/v3/files/file1':
            if parse_qs(path.query).get('alt') == ['media']:
                offset = int(self.headers.get('Range', 'bytes=0-')[6:-1])
                if offset:
                    return self.reply(206, PAYLOAD[offset:], extra={'Content-Range': 'bytes %d-%d/%d' %
                                          (offset,len(PAYLOAD)-1,len(PAYLOAD))})
                return self.reply(200, PAYLOAD)
            return self.reply(200, json.dumps({'id':'file1','name':'clip.bin','mimeType':'application/octet-stream',
                'size':str(len(PAYLOAD)),'version':'7','md5Checksum':'abc','trashed':False}).encode(), 'application/json')
        self.reply(404, b'not found')

    def reply(self, code, body, content_type='application/octet-stream', extra=None):
        self.send_response(code)
        self.send_header('Content-Type', content_type)
        self.send_header('Content-Length', str(len(body)))
        for k,v in (extra or {}).items():self.send_header(k,v)
        self.end_headers()
        self.wfile.write(body)


def serve(server):
    threading.Thread(target=server.serve_forever, daemon=True).start()


def get(port, path, headers=None):
    conn = http.client.HTTPConnection('127.0.0.1', port, timeout=8)
    conn.request('GET', path, headers=headers or {})
    r = conn.getresponse()
    out = (r.status, dict(r.getheaders()), r.read())
    conn.close()
    return out


class GoogleBridgeTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.root = Path(self.temp.name)
        (self.root/'share').mkdir()
        self.relay = oauth_relay.Relay(('127.0.0.1',0), 'mock-id', 'mock-secret', 'http://127.0.0.1/oauth/callback')
        serve(self.relay)
        self.fake = http.server.ThreadingHTTPServer(('127.0.0.1',0), FakeGoogle)
        serve(self.fake)
        self.env = patch.dict(os.environ, {'TRANSFER360_GOOGLE_RELAY': 'http://127.0.0.1:%d' % self.relay.server_port})
        self.env.start()
        self.store = bridge.Store(self.root/'data', self.root/'share')
        self.server = bridge.Server(('127.0.0.1',0), self.store)
        serve(self.server)
        self.key = self.store.pair(self.store.code)
        self.api = patch.object(sys.modules[bridge.GoogleDrive.__module__], 'DRIVE',
                                'http://127.0.0.1:%d/drive/v3/' % self.fake.server_port)
        self.api.start()

    def tearDown(self):
        self.api.stop()
        for srv in (self.server,self.fake,self.relay):
            srv.shutdown();srv.server_close()
        self.env.stop();self.temp.cleanup()

    def test_qr_auth_and_range_download(self):
        headers = {'X-Transfer360-Key':self.key, 'Host':'127.0.0.1:%d' % self.server.server_port}
        self.assertEqual(get(self.server.server_port,'/api/google-qr')[0],401)
        code, _, body = get(self.server.server_port,'/api/google-qr',headers)
        self.assertEqual(code,200)
        rows = body.decode().splitlines()
        self.assertTrue(rows[0].startswith('http://127.0.0.1:'))
        self.assertEqual(len(rows)-1,len(rows[1]))
        self.assertTrue(set(''.join(rows[1:])) <= set('01'))
        ticket = rows[0].rsplit('/',1)[-1]
        code, _, page = get(self.server.server_port,'/connect/'+ticket)
        self.assertEqual(code,200)
        self.assertIn(b'Continue with Google',page)
        self.assertNotIn(self.store.google.pending['secret'].encode(),page)
        self.assertEqual(get(self.relay.server_port,'/api/session/'+self.store.google.pending['id'])[0],404)
        self.assertEqual(get(self.relay.server_port,'/oauth/callback?state=wrong&code=mock')[0],400)
        state = next(iter(self.relay.sessions.values()))['state']
        def tokens(params):
            return {'access_token':'mock-access','refresh_token':'mock-refresh','expires_in':3600}
        with patch.object(oauth_relay,'exchange',side_effect=tokens):
            self.assertEqual(get(self.relay.server_port,'/oauth/callback?state='+quote(state)+'&code=mock')[0],200)
            for _ in range(30):
                if get(self.server.server_port,'/api/google-status',headers)[2] == b'connected':break
                time.sleep(.15)
            else:self.fail('Bridge did not receive OAuth result')
        self.assertIn(b'Google%20Drive',get(self.server.server_port,'/api/list',headers)[2])
        self.assertIn(b'Videos',get(self.server.server_port,'/api/list?path=google_drive',headers)[2])
        item = self.store.listing('google_drive/folder1')[0]
        self.assertEqual(item['path'],'google_drive/folder1/file1')
        path = '/api/file?path='+quote(item['path'])
        status, _, payload = get(self.server.server_port,path,headers)
        self.assertEqual((status,payload),(200,PAYLOAD))
        status, response, payload = get(self.server.server_port,path,{**headers,'Range':'bytes=6543-', 'If-Match':item['etag']})
        self.assertEqual((status,payload),(206,PAYLOAD[6543:]))
        self.assertEqual(response['Content-Range'],'bytes 6543-%d/%d'%(len(PAYLOAD)-1,len(PAYLOAD)))
        self.assertEqual(get(self.server.server_port,path,{**headers,'Range':'bytes=10-', 'If-Match':'"wrong"'})[0],412)
        self.assertEqual(os.stat(self.store.file).st_mode&0o777,0o600)
        self.assertNotIn('mock-refresh',get(self.server.server_port,'/dashboard')[2].decode())


if __name__ == '__main__':unittest.main()
