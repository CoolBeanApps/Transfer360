import contextlib
import ftplib
import http.client
import importlib.util
import json
import os
from pathlib import Path
import posixpath
import socket
import socketserver
import tempfile
import threading
import time
import unittest
from unittest.mock import patch
from urllib.parse import quote

spec=importlib.util.spec_from_file_location('bridge', Path(__file__).resolve().parents[1]/'bridge/bridge.py')
bridge=importlib.util.module_from_spec(spec);spec.loader.exec_module(bridge)

class MiniFTP(socketserver.StreamRequestHandler):
    """A real passive FTP test peer; includes MLSD, SIZE, MDTM, REST and RETR."""
    data_socket=None
    def handle(self):
        cwd='/'
        offset=0
        def reply(s):self.wfile.write((s+'\r\n').encode());self.wfile.flush()
        reply('220 test FTP')
        try:
            while True:
                raw=self.rfile.readline()
                if not raw:return
                cmd,_,arg=raw.decode().rstrip('\r\n').partition(' ')
                cmd=cmd.upper()
                target=posixpath.normpath(posixpath.join(cwd,arg))
                if cmd=='USER':reply('331 Password required')
                elif cmd=='PASS':reply('230 Logged in')
                elif cmd in ('TYPE','OPTS','NOOP'):reply('200 OK')
                elif cmd=='PWD':reply('257 "'+cwd+'"')
                elif cmd=='CWD':
                    if target in ('/','/folder'):cwd=target;reply('250 OK')
                    else:reply('550 Missing directory')
                elif cmd=='SIZE':
                    if target=='/folder/file.bin':reply('213 '+str(len(self.server.payload)))
                    else:reply('550 Not found')
                elif cmd=='MDTM':reply('213 20261020123456')
                elif cmd=='PASV':
                    self.data_socket=socket.socket();self.data_socket.bind(('127.0.0.1',0));self.data_socket.listen(1)
                    port=self.data_socket.getsockname()[1];reply('227 Entering Passive Mode (127,0,0,1,%d,%d)'%(port//256,port%256))
                elif cmd=='REST':offset=int(arg);reply('350 Ready')
                elif cmd in ('MLSD','RETR'):
                    reply('150 Data connection')
                    conn,_=self.data_socket.accept()
                    try:
                        if cmd=='MLSD':
                            if cwd=='/':data=b'type=dir; folder\r\n'
                            else:data=('type=file;size=%d;modify=20261020123456; file.bin\r\n'%len(self.server.payload)).encode()
                        else:data=self.server.payload[offset:];offset=0
                        conn.sendall(data)
                    except (BrokenPipeError,ConnectionResetError):pass
                    finally:conn.close();self.data_socket.close();self.data_socket=None
                    reply('226 Complete')
                elif cmd=='QUIT':reply('221 Bye');return
                else:reply('502 Unsupported')
        except (ConnectionResetError,BrokenPipeError):pass
        finally:
            if self.data_socket:self.data_socket.close()

class FTPServer(socketserver.ThreadingTCPServer):
    allow_reuse_address=True
    daemon_threads=True

class Tests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.ftp=FTPServer(('127.0.0.1',0),MiniFTP);cls.ftp.payload=bytes(range(256))*1024
        cls.ftp_thread=threading.Thread(target=cls.ftp.serve_forever,daemon=True);cls.ftp_thread.start()
    @classmethod
    def tearDownClass(cls):cls.ftp.shutdown();cls.ftp.server_close()
    def setUp(self):
        self.tmp=tempfile.TemporaryDirectory();self.root=Path(self.tmp.name);self.share=self.root/'share';self.share.mkdir()
        (self.share/'folder').mkdir();(self.share/'folder/a file.bin').write_bytes(bytes(range(256))*2048)
        (self.share/'empty.txt').touch()
        self.store=bridge.Store(self.root/'data',self.share)
        self.server=bridge.Server(('127.0.0.1',0),self.store)
        self.thread=threading.Thread(target=self.server.serve_forever,daemon=True);self.thread.start()
        self.token=self.store.pair(self.store.code)
    def tearDown(self):self.server.shutdown();self.server.server_close();self.thread.join();self.tmp.cleanup()
    def request(self,path,headers=None,body=None,method='GET'):
        conn=http.client.HTTPConnection('127.0.0.1',self.server.server_port,timeout=5)
        head={'X-Transfer360-Key':self.token};head.update(headers or {})
        conn.request(method,path,body,head);res=conn.getresponse();out=(res.status,dict(res.getheaders()),res.read());conn.close();return out
    def post(self,path,body):return self.request(path,{'Content-Type':'application/json','X-Transfer360-Dashboard':'1'},json.dumps(body),method='POST')
    def ftp_source(self):
        return self.store.add_ftp({'host':'127.0.0.1','port':self.ftp.server_address[1],'username':'test','password':'secret','root':'/','name':'Test FTP'})
    def test_dashboard_is_dark_and_no_password(self):
        s,h,b=self.request('/');self.assertEqual(s,200);self.assertIn(b'color-scheme:dark',b);self.assertNotIn(b'dashboard password',b)
    def test_pair_once_and_expiry(self):
        code=self.store.new_code();s,_,key=self.request('/api/pair?code='+code);self.assertEqual(s,200);self.assertEqual(len(key),48)
        self.assertEqual(self.request('/api/pair?code='+code)[0],403)
        self.store.new_code();self.store.code_until=0;self.assertEqual(self.request('/api/pair?code='+self.store.code)[0],403)
    def test_authorization_and_revoke(self):
        self.assertEqual(self.request('/api/list',{'X-Transfer360-Key':'bad'})[0],401)
        self.post('/dashboard/revoke',{});self.assertEqual(self.request('/api/list')[0],401)
    def test_update_check_is_paired_and_never_forwards_pairing_key(self):
        seen=[]
        def check(version):seen.append(version);return 'available\t0.2.1-dev.2\n'
        self.server.release_checker.check=check
        self.assertEqual(self.request('/api/update?version=0.2.1-dev.1',{'X-Transfer360-Key':'bad'})[0],401)
        status,_,body=self.request('/api/update?version=0.2.1-dev.1')
        self.assertEqual((status,body),(200,b'available\t0.2.1-dev.2\n'))
        self.assertEqual(seen,['0.2.1-dev.1'])
    def test_pairing_throttled(self):
        for i in range(8):self.assertEqual(self.request('/api/pair?code=invalid')[0],403)
        self.assertEqual(self.request('/api/pair?code=invalid')[0],429)
    def test_report_start_and_status_use_existing_receiver_without_credentials(self):
        seen=[]
        def receiver(url, **kwargs):
            seen.append((url,kwargs))
            ident=url.split('/api/bug-reports/')[1].split('/')[0]
            return dict(reportId=ident,txtSaved=True,detailsSaved=not kwargs)
        self.server.reporter.request=receiver
        from bug_reports import COUNTERS
        obj=dict(version=bridge.VERSION,request_id='123',counters={x:0 for x in COUNTERS})
        headers={'Content-Type':'application/json'}
        self.assertEqual(self.request('/api/report/start',{**headers,'X-Transfer360-Key':'bad'},json.dumps(obj),'POST')[0],401)
        status,_,wire=self.request('/api/report/start',headers,json.dumps(obj),'POST')
        self.assertEqual(status,200)
        ident=wire.decode().splitlines()[0]
        self.assertEqual(self.request('/api/report/status?id='+ident)[2],b'complete')
        self.assertNotIn(self.token,repr(seen))
        obj['key']='do not upload';self.assertEqual(self.request('/api/report/start',headers,json.dumps(obj),'POST')[0],400)
    def test_update_preparation_requires_pairing_and_file_is_bounded(self):
        seen=[]
        self.server.installer.prepare=lambda installed,target: seen.append((installed,target)) or 'verified manifest'
        obj=json.dumps(dict(installed=bridge.VERSION,target='0.3.0-dev.1'))
        headers={'Content-Type':'application/json'}
        self.assertEqual(self.request('/api/update/prepare',{**headers,'X-Transfer360-Key':'bad'},obj,'POST')[0],401)
        self.assertEqual(self.request('/api/update/prepare',headers,obj,'POST')[2],b'verified manifest')
        self.assertEqual(seen,[(bridge.VERSION,'0.3.0-dev.1')])
        self.server.installer.version='0.3.0-dev.1';self.server.installer.files={'default.xex':b'XEX2verified'}
        self.assertEqual(self.request('/api/update/file?version=0.3.0-dev.1&path=default.xex')[2],b'XEX2verified')
        self.assertEqual(self.request('/api/update/file?version=0.3.0-dev.1&path=../settings.json')[0],404)
    def test_folder_and_percent_encoded_names(self):
        s,_,b=self.request('/api/list?path=local/folder');self.assertEqual(s,200);self.assertIn(b'a%20file.bin',b)
        self.assertEqual(self.store.listing('local')[0]['kind'],'d')
    def test_traversal_and_symlinks_blocked(self):
        (self.share/'outside').symlink_to(self.root/'data',target_is_directory=True)
        self.assertFalse(any(x['name']=='outside' for x in self.store.listing('local')))
        for p in ['local/../data/settings.json','local/folder/../../data','local/outside/settings.json','local/%2e%2e/data']:
            s,_,_=self.request('/api/file?path='+quote(p,safe=''));self.assertIn(s,(400,403,404))
    def test_local_full_and_empty_download(self):
        s,h,b=self.request('/api/file?path=local/folder/a%20file.bin');self.assertEqual(s,200);self.assertEqual(b,(self.share/'folder/a file.bin').read_bytes());self.assertIn('ETag',h)
        self.assertEqual(self.request('/api/file?path=local/empty.txt')[2],b'')
    def test_resume_is_byte_exact(self):
        item=self.store.listing('local/folder')[0]
        s,h,b=self.request('/api/file?path='+quote(item['path']),{'Range':'bytes=12345-','If-Match':item['etag']})
        self.assertEqual(s,206);self.assertEqual(b,(self.share/'folder/a file.bin').read_bytes()[12345:]);self.assertEqual(h['Content-Range'],'bytes 12345-524287/524288')
    def test_source_change_rejects_resume(self):
        item=self.store.listing('local/folder')[0];(self.share/'folder/a file.bin').write_bytes(b'changed')
        self.assertEqual(self.request('/api/file?path='+quote(item['path']),{'Range':'bytes=2-','If-Match':item['etag']})[0],412)
    def test_ranges_require_identity_and_valid_bounds(self):
        path='/api/file?path=local/folder/a%20file.bin';etag=self.store.listing('local/folder')[0]['etag']
        self.assertEqual(self.request(path,{'Range':'bytes=5-'})[0],412)
        for r in ['bytes=-10','bytes=1-4','bytes=900000-','bytes=0-1,2-3']:
            self.assertEqual(self.request(path,{'Range':r,'If-Match':etag})[0],416)
    def test_recursive_manifest_preserves_relative_folders(self):
        (self.share/'folder/sub').mkdir();(self.share/'folder/sub/child').write_bytes(b'child')
        result=self.store.manifest('local/folder');self.assertEqual({e['name'] for e in result},{'folder/a file.bin','folder/sub/child'})
        with self.assertRaises(ValueError):self.store.manifest('local')
    def test_saved_tokens_persist_and_codes_not_saved(self):
        saved=bridge.Store(self.root/'data',self.share);self.assertTrue(saved.authorized(self.token));s=(self.root/'data/settings.json').read_text();self.assertNotIn(self.token,s);self.assertNotIn('code',s)
        self.assertEqual(os.stat(self.root/'data/settings.json').st_mode&0o777,0o600)
    def test_dashboard_csrf_and_credential_redaction(self):
        self.assertEqual(self.request('/dashboard/code',body='{}',method='POST')[0],403)
        self.assertEqual(self.request('/dashboard',{'Origin':'http://evil.example'})[0],403)
        self.ftp_source();s,_,b=self.request('/dashboard');self.assertEqual(s,200);self.assertNotIn(b'secret',b);self.assertNotIn(b'password',b)
    def test_real_ftp_browse_download_resume(self):
        ident=self.ftp_source();item=self.store.listing(ident+'/folder')[0];self.assertEqual(item['size'],len(self.ftp.payload))
        s,_,b=self.request('/api/file?path='+quote(item['path']),{'If-Match':item['etag']});self.assertEqual(s,200);self.assertEqual(b,self.ftp.payload)
        s,h,b=self.request('/api/file?path='+quote(item['path']),{'If-Match':item['etag'],'Range':'bytes=6789-'});self.assertEqual(s,206);self.assertEqual(b,self.ftp.payload[6789:])
    def test_ftp_no_stamp_disables_resume(self):
        ident=self.ftp_source()
        original=ftplib.FTP.sendcmd
        def nostamp(ftp,cmd):
            if cmd.startswith('MDTM '):raise ftplib.error_perm('502 MDTM unsupported')
            return original(ftp,cmd)
        with patch.object(ftplib.FTP,'sendcmd',nostamp):
            path='/api/file?path='+quote(ident+'/folder/file.bin')
            self.assertEqual(self.request(path)[0],200)
            self.assertEqual(self.request(path,{'Range':'bytes=20-','If-Match':'-'})[0],400)
    def test_ftp_source_rejects_command_injection(self):
        for obj in [{'host':'host\r\nUSER x'},{'host':'127.0.0.1','username':'x\nPASS x'},{'host':'127.0.0.1','root':'/../private'}]:
            with self.assertRaises(ValueError):self.store.add_ftp(obj)
    def test_discovery_has_no_auth_secrets(self):
        probe=socket.socket(socket.AF_INET,socket.SOCK_DGRAM);probe.bind(('127.0.0.1',0));port=probe.getsockname()[1];probe.close()
        stop=threading.Event()
        with patch.dict(os.environ,{'TRANSFER360_DISCOVERY_PORT':str(port)}):
            thread=threading.Thread(target=bridge.discovery,args=(self.server,stop),daemon=True);thread.start()
            client=socket.socket(socket.AF_INET,socket.SOCK_DGRAM);client.settimeout(.2)
            try:
                response=b''
                for attempt in range(10):
                    client.sendto(b'TRANSFER360_DISCOVER_V1',('127.0.0.1',port))
                    try:response,_=client.recvfrom(512);break
                    except socket.timeout:continue
                self.assertTrue(response.startswith(b'TRANSFER360\t'))
                self.assertIn(str(self.server.server_port).encode(),response)
                self.assertNotIn(self.token.encode(),response)
            finally:client.close();stop.set();thread.join(2)
    def test_corrupt_settings_recover_without_deleting_evidence(self):
        self.store.file.write_text('{not-json')
        recovered=bridge.Store(self.root/'data',self.share)
        self.assertFalse(recovered.authorized(self.token))
        self.assertEqual(len(list((self.root/'data').glob('settings.corrupt.*.json'))),1)
        self.assertEqual(recovered.sources()[0]['id'],'local')
    def test_special_local_files_cannot_hang_downloads(self):
        os.mkfifo(self.share/'pipe')
        self.assertNotIn('pipe',[e['name'] for e in self.store.listing('local')])
        self.assertEqual(self.request('/api/file?path=local/pipe')[0],400)
        (self.share/'bad\nname').touch()
        self.assertIn('empty.txt',[e['name'] for e in self.store.listing('local')])

    def test_configured_shares_have_names_and_independent_roots(self):
        extra=self.root/'games';extra.mkdir();(extra/'game.bin').write_bytes(b'game data')
        self.server.store=bridge.Store(self.root/'data',self.share,
            [{'id':'games','name':'My games','path':str(extra)}],share_name='My downloads')
        self.assertTrue(self.server.store.authorized(self.token))
        status,_,body=self.request('/api/list')
        self.assertEqual(status,200);self.assertIn(b'My%20downloads',body);self.assertIn(b'My%20games',body)
        item=self.server.store.listing('share_games')[0]
        status,_,body=self.request('/api/file?path=share_games/game.bin')
        self.assertEqual((status,body),(200,b'game data'))
        status,_,body=self.request('/api/file?path=share_games/game.bin',{'Range':'bytes=5-','If-Match':item['etag']})
        self.assertEqual((status,body),(206,b'data'))
    def test_extra_shares_cannot_access_other_roots_by_traversal_or_symlink(self):
        extra=self.root/'games';extra.mkdir();(extra/'private.bin').write_bytes(b'private')
        (extra/'escape').symlink_to(self.share,target_is_directory=True)
        self.server.store=bridge.Store(self.root/'data',self.share,[{'id':'games','path':str(extra)}])
        self.assertNotIn('escape',[e['name'] for e in self.server.store.listing('share_games')])
        for path in ['share_games/../share/empty.txt','share_games/escape/empty.txt','local/../games/private.bin','unshared/private.bin']:
            self.assertIn(self.request('/api/file?path='+quote(path,safe=''))[0],(400,403,404))
    def test_extra_share_configuration_rejects_invalid_entries(self):
        for config in [{},[None],[{'id':'../x','path':str(self.share)}],
                       [{'id':'valid','path':'relative'}],
                       [{'id':'same','path':str(self.share)},{'id':'SAME','path':str(self.share)}],
                       [{'id':'missing','path':str(self.root/'missing')}]]:
            with self.assertRaises(ValueError):bridge.Store(self.root/'data',self.share,config)
    def test_adding_share_preserves_existing_file_identity_and_pairing(self):
        original=self.store.listing('local/folder')[0]
        extra=self.root/'extra';extra.mkdir()
        replacement=bridge.Store(self.root/'data',self.share,[{'id':'extra','path':str(extra)}])
        self.assertTrue(replacement.authorized(self.token))
        self.assertEqual(replacement.listing('local/folder')[0]['etag'],original['etag'])
        self.assertEqual(replacement.sources()[1]['source_type'],'local')

if __name__=='__main__':unittest.main(verbosity=2)
