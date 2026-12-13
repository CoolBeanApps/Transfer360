#!/usr/bin/env python3
"""Run the actual native client runtime against the real companion with POSIX API adapters."""
import importlib.util
import hashlib
import io
import json
from pathlib import Path
import subprocess
import tempfile
import threading
import time
import zipfile
from urllib.parse import parse_qs,urlsplit

root=Path(__file__).resolve().parents[1]
spec=importlib.util.spec_from_file_location('native_test_bridge',root/'bridge/bridge.py')
bridge=importlib.util.module_from_spec(spec);spec.loader.exec_module(bridge)

def main():
 with tempfile.TemporaryDirectory(prefix='transfer360-native-') as tmp:
  base=Path(tmp);share=base/'shared';share.mkdir();data=base/'data';workspace=base/'xbox';workspace.mkdir()
  payload=bytes(range(256))*4096
  for name in ['payload.bin','restart.bin']:(share/name).write_bytes(payload)
  (share/'empty.bin').touch();(share/'stall.bin').write_bytes(b'stall');(share/'timeout.bin').write_bytes(b'timeout')
  store=bridge.Store(data,share);token=store.pair(store.code)
  release=threading.Event();cut=[False];corrupt_update=[True]
  class FaultHandler(bridge.Handler):
   def do_GET(self):
    path=parse_qs(urlsplit(self.path).query).get('path',[''])[0]
    if urlsplit(self.path).path=='/api/update/file' and path=='assets/font.png' and corrupt_update[0]:
     corrupt_update[0]=False;return self.respond(200,b'CORRUPT')
    if urlsplit(self.path).path=='/api/file' and path in ['local/stall.bin','local/timeout.bin']:
     if path=='local/stall.bin':(workspace/'stall-entered').touch()
     release.wait(4);self.close_connection=True;return
    if urlsplit(self.path).path=='/api/file' and path=='local/restart.bin' and not cut[0]:
     cut[0]=True;item=next(x for x in store.listing('local') if x['name']=='restart.bin')
     self.send_response(200);self.send_header('Content-Length',str(len(payload)));self.send_header('ETag',item['etag']);self.send_header('Connection','close');self.end_headers();self.wfile.write(payload[:13711]);self.wfile.flush();self.close_connection=True;return
    return super().do_GET()
  server=bridge.Server(('127.0.0.1',0),store);server.RequestHandlerClass=FaultHandler
  target='0.3.0-dev.1'
  server.release_checker.check=lambda version: 'available\t'+target+'\n' if version==bridge.VERSION else 'current\t'+version+'\n'
  from release_installer import APP_FILES
  from release_updates import DOWNLOADS
  buf=io.BytesIO()
  with zipfile.ZipFile(buf,'w',zipfile.ZIP_DEFLATED) as archive:
   for path in APP_FILES:archive.writestr('Transfer360-v'+target+'/USB/Transfer360/'+path,b'XEX2fixture' if path.endswith('.xex') else b'fixture')
  package=buf.getvalue();name='Transfer360-v'+target+'.zip'
  server.release_checker.catalog=lambda:[dict(tag_name='v'+target,draft=False,prerelease=True,assets=[dict(name=name,state='uploaded',size=len(package),digest='sha256:'+hashlib.sha256(package).hexdigest(),browser_download_url=DOWNLOADS+'v'+target+'/'+name)])]
  class AssetResponse:
   def __enter__(self):return self
   def __exit__(self,*_):pass
   def read(self,limit):return package[:limit]
  class AssetOpener:
   def open(self,*_args,**_kwargs):return AssetResponse()
  server.installer.opener=AssetOpener()
  report_uploaded=set()
  def report_receiver(url,**kwargs):
   ident=url.split('/api/bug-reports/')[1].split('/')[0]
   if kwargs:report_uploaded.add(ident)
   return dict(reportId=ident,txtSaved=ident in report_uploaded,detailsSaved=not kwargs)
  server.reporter.request=report_receiver
  thread=threading.Thread(target=server.serve_forever,daemon=True);thread.start()
  try:
   command=['g++','-std=c++11','-pthread','-DTRANSFER360_HOST','-I'+str(root/'native'),'-I'+str(root/'tests/runtime'),str(root/'native/core.cpp'),str(root/'native/xbbm.cpp'),str(root/'native/qrcodegen.cpp'),str(root/'tests/runtime/runtime_test.cpp'),'-o',str(root/'build/runtime_test')]
   subprocess.run(command,check=True)
   result=subprocess.run([str(root/'build/runtime_test'),str(workspace),str(server.server_port),token],capture_output=True,text=True,timeout=20)
   (root/'build/native-runtime-tests.log').write_text(result.stdout+result.stderr)
   print(result.stdout+result.stderr,end='')
   if result.returncode:raise SystemExit(result.returncode)
   print('Native runtime integration: all checks passed.')
  finally:release.set();server.shutdown();server.server_close();thread.join()

if __name__=='__main__':main()
