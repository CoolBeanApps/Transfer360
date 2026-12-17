#!/usr/bin/env python3
"""Exercise the shipped YAML bootstrap outside Docker, using real file bytes."""
from pathlib import Path
import hashlib,io,json,os,re,socket,subprocess,sys,tempfile,time,urllib.request,zipfile
import yaml
root=Path(__file__).resolve().parents[1]
compose=yaml.safe_load((root/'dist/Transfer360-ZimaOS.yml').read_text())
svc=compose['services']['transfer360'];assert svc['network_mode']=='host'
assert svc['volumes'][0]['target']=='/shares' and svc['volumes'][0]['read_only'] is True
assert svc['volumes'][1]['target']=='/data'
assert compose['x-casaos']['port_map']==svc['environment']['TRANSFER360_PORT']=='8100'
assert svc['environment']['TRANSFER360_DISCOVERY_PORT']=='8101'
# The optional second-share example must be directly usable when uncommented.
example=(root/'dist/Transfer360-ZimaOS.yml').read_text()
for text in ['- type: bind','  source: /DATA/Games','  target: /shares-games','  read_only: true']:
 example=example.replace('    # '+text,'    '+text,1)
example=example.replace("TRANSFER360_EXTRA_SHARES: '[]'", "TRANSFER360_EXTRA_SHARES: '[{\"id\":\"games\",\"name\":\"Games\",\"path\":\"/shares-games\"}]'",1)
expanded=yaml.safe_load(example)['services']['transfer360']
assert expanded['volumes'][1]['target']=='/shares-games' and expanded['volumes'][1]['read_only'] is True
assert json.loads(expanded['environment']['TRANSFER360_EXTRA_SHARES'])[0]['id']=='games'
bootstrap=svc['command'][3]
def port(kind=socket.SOCK_STREAM):
 s=socket.socket(socket.AF_INET,kind);s.bind(('127.0.0.1',0));p=s.getsockname()[1];s.close();return p
with tempfile.TemporaryDirectory(prefix='transfer360-installer-') as t:
 base=Path(t);data=base/'state';share=base/'shared';share.mkdir();(share/'folder').mkdir()
 extra=base/'extra';extra.mkdir();(extra/'extra.bin').write_bytes(b'another share')
 expected=bytes(range(256))*8192;(share/'folder/payload.bin').write_bytes(expected)
 env=os.environ.copy();env.update(svc['environment']);env.update(TRANSFER360_DATA=str(data),TRANSFER360_SHARE=str(share),TRANSFER360_PORT=str(port()),TRANSFER360_DISCOVERY_PORT=str(port(socket.SOCK_DGRAM)))
 env['TRANSFER360_EXTRA_SHARES']=json.dumps([dict(id='games',name='My games',path=str(extra))])
 url='http://127.0.0.1:'+env['TRANSFER360_PORT'];process=None
 def get(path,key='',headers=None):
  h={'X-Transfer360-Key':key};h.update(headers or {})
  with urllib.request.urlopen(urllib.request.Request(url+path,headers=h),timeout=4) as response:return response.status,dict(response.headers),response.read()
 def start():
  p=subprocess.Popen([sys.executable,'-u','-c',bootstrap],env=env,stdout=subprocess.PIPE,stderr=subprocess.PIPE)
  for i in range(60):
   if p.poll() is not None:raise AssertionError(p.communicate()[1].decode())
   try:
    status,_,body=get('/health');assert json.loads(body)['version']=='0.2.3-dev.1';return p
   except (OSError,ValueError):time.sleep(.1)
  p.terminate();raise AssertionError('Embedded server did not start')
 def stop(p):p.terminate();p.communicate(timeout=5)
 try:
  process=start()
  _,_,body=get('/dashboard');code=json.loads(body)['code']
  _,_,body=get('/api/pair?code='+code);key=body.decode();assert len(key)==48
  _,_,listing=get('/api/list?path=local/folder',key);assert b'payload.bin' in listing
  etag=listing.decode().strip().split('\t')[4]
  status,_,body=get('/api/file?path=local/folder/payload.bin',key,{'If-Match':etag});assert status==200 and body==expected
  offset=456789;status,h,body=get('/api/file?path=local/folder/payload.bin',key,{'Range':'bytes=%d-'%offset,'If-Match':etag});assert status==206 and body==expected[offset:]
  assert hashlib.sha256(expected[:offset]+body).digest()==hashlib.sha256(expected).digest()
  status,_,body=get('/api/file?path=share_games/extra.bin',key);assert status==200 and body==b'another share'
  stop(process);process=None
  process=start();_,_,listing=get('/api/list?path=local/folder',key);assert b'payload.bin' in listing
  assert 'password' not in json.loads(get('/dashboard')[2])
  assert json.loads(get('/dashboard')[2])['google_enabled'] is False
  print('Embedded installer: dashboard, pairing, browse, full 2 MiB transfer, exact resume, an extra shared folder and pairing after restart passed.')
 finally:
  if process is not None:stop(process)
compiled=(root/'build/default.xex').is_file() and (root/'build/build.json').is_file()
version=re.search(r'^#define TRANSFER360_VERSION "([^"]+)"', (root/'native/core.h').read_text(), re.M).group(1)
package=root/'dist'/f'Transfer360-v{version}{"" if compiled else "-bridge-preview"}.zip'
with zipfile.ZipFile(package) as z:
 assert z.testzip() is None
 prefix=f'Transfer360-v{version}/'
 source=z.read(prefix+'Source/Transfer360-Source.zip')
 with zipfile.ZipFile(io.BytesIO(source)) as src:
  assert src.testzip() is None
  assert 'Transfer360-Source/relay/oauth_relay.py' in src.namelist()
  for file in ['bridge/bug_reports.py','bridge/release_installer.py','native/update_install.h','native/updater.cpp',
               'native/smb.cpp','vendor/libsmb2/LICENCE-LGPL-2.1.txt','.gitignore']:
   assert 'Transfer360-Source/'+file in src.namelist()
 assert 'TRANSFER360_GOOGLE_RELAY' in z.read(prefix+'ZimaOS/Transfer360-ZimaOS.yml').decode()
 if compiled:
  assert z.read(prefix+'USB/Transfer360/default.xex')==(root/'build/default.xex').read_bytes()
  assert z.read(prefix+'USB/Transfer360/updater.xex')==(root/'build/updater.xex').read_bytes()
 else:assert prefix+'USB/Transfer360/default.xex' not in z.namelist()
print('Package integrity and compiled executable state passed.')
