#!/usr/bin/env python3
from pathlib import Path
import base64,hashlib,io,json,re,shutil,zipfile
import yaml
root=Path(__file__).resolve().parents[1];dist=root/'dist';dist.mkdir(exist_ok=True)
version = re.search(r'^#define TRANSFER360_VERSION "([^"]+)"', (root/'native/core.h').read_text(), re.M).group(1)
mem=io.BytesIO()
with zipfile.ZipFile(mem,'w',zipfile.ZIP_DEFLATED,9) as z:
 for name in ['bridge.py','dashboard.html','google_drive.py','qrencoder.py','release_updates.py','bug_reports.py','release_installer.py','xbbm.py']:z.write(root/'bridge'/name,name)
 z.write(root/'assets/icon.svg','icon.svg')
payload=mem.getvalue();digest=hashlib.sha256(payload).hexdigest()
bootstrap='''import base64,hashlib,io,os,pathlib,runpy,sys,tempfile,zipfile
payload=base64.b64decode(%r,validate=True)
if hashlib.sha256(payload).hexdigest()!=%r:
    raise SystemExit('Transfer360 package checksum mismatch')
app=pathlib.Path(tempfile.mkdtemp(prefix='transfer360-'))
with zipfile.ZipFile(io.BytesIO(payload)) as archive:
    for item in archive.infolist():
        p=pathlib.PurePosixPath(item.filename)
        if p.is_absolute() or '..' in p.parts or item.is_dir():
            raise SystemExit('Invalid package path')
        target=app.joinpath(*p.parts)
        target.parent.mkdir(parents=True,exist_ok=True)
        target.write_bytes(archive.read(item))
sys.dont_write_bytecode=True
sys.argv=['bridge.py']
runpy.run_path(str(app/'bridge.py'),run_name='__main__')
'''%(base64.b64encode(payload).decode(),digest)
icon='data:image/svg+xml;base64,'+base64.b64encode((root/'assets/icon.svg').read_bytes()).decode()
compose={'name':'transfer360','services':{'transfer360':{
 'image':'python:3.12-slim','container_name':'transfer360','restart':'unless-stopped','network_mode':'host',
 'volumes':[{'type':'bind','source':'/DATA/Transfers','target':'/shares','read_only':True},{'type':'bind','source':'/DATA/AppData/transfer360','target':'/data'}],
 'environment':{'TRANSFER360_SHARE_NAME':'ZimaOS shared folder','TRANSFER360_EXTRA_SHARES':'[]','TRANSFER360_GOOGLE_RELAY':'','PYTHONUNBUFFERED':'1','PYTHONDONTWRITEBYTECODE':'1','TRANSFER360_DATA':'/data','TRANSFER360_SHARE':'/shares','TRANSFER360_PORT':'8100','TRANSFER360_DISCOVERY_PORT':'8101'},
 'command':['python3','-u','-c',bootstrap],
 'read_only':True,'tmpfs':['/tmp:rw,noexec,nosuid,size=16m'],'cap_drop':['ALL'],'security_opt':['no-new-privileges:true'],
 'healthcheck':{'test':['CMD','python3','-c',"import urllib.request; urllib.request.urlopen('http://127.0.0.1:8100/health',timeout=3).read()"],'interval':'30s','timeout':'5s','retries':3,'start_period':'15s'},
 'logging':{'driver':'json-file','options':{'max-size':'3m','max-file':'2'}}}},
 'x-casaos':{'id':'local.transfer360','main':'transfer360','index':'/','port_map':'8100','scheme':'http','icon':icon,
 'title':{'en_US':'Transfer360'},'tagline':{'en_US':'Your files. Your Xbox 360.'},
 'description':{'en_US':'Dark-mode dashboard for Transfer360. Choose shared folders near the top of the YAML, optionally add FTP/FTPS sources, and pair your Xbox with a six-digit code. Optional Google Drive sign-in uses a separate HTTPS OAuth callback relay. Files download to the Xbox hard drive or USB.'},
 'category':'Networking','author':'Transfer360','developer':'Transfer360','architectures':['amd64','arm64'],'version':'0.2.3-dev.1',
 'tips':{'before_install':{'en_US':'Uses TCP 8100 and UDP 8101. Put files in /DATA/Transfers. The dashboard has no password and is for your trusted local network. Google Drive requires a separately hosted HTTPS OAuth callback. First installation downloads the official Python runtime.'}}}}
# Keep editable folder paths above the embedded runtime, and put all share examples beside them.
yml=dist/'Transfer360-ZimaOS.yml'
text=yaml.safe_dump(compose,sort_keys=False,width=110)
text=text.replace('    volumes:\n', '''    # === SHARED FOLDERS: EDIT THIS SECTION ===
    # Change source below to the ZimaOS folder you want the Xbox to access.
    # Keep target: /shares and read_only: true. Only this folder and its children are shared.
    volumes:
''',1)
text=text.replace('    - type: bind\n      source: /DATA/AppData/transfer360', '''    # Optional second folder: uncomment these four lines.
    # - type: bind
    #   source: /DATA/Games
    #   target: /shares-games
    #   read_only: true
    # Keep the settings/data folder below as it is to preserve pairing and FTP sources.
    - type: bind
      source: /DATA/AppData/transfer360''',1)
text=text.replace("      TRANSFER360_EXTRA_SHARES: '[]'", '''      # For the optional second folder above, replace [] with:
      # '[{"id":"games","name":"Games","path":"/shares-games"}]'
      # More folders: add one read-only bind per folder and one JSON entry per bind.
      TRANSFER360_EXTRA_SHARES: '[]' ''',1)
text=text.replace('      TRANSFER360_GOOGLE_RELAY: \'\'', '''      # Optional: HTTPS URL of your deployed Google OAuth callback service.
      # See GOOGLE-DRIVE.md. Leave blank to keep Google Drive disabled.
      TRANSFER360_GOOGLE_RELAY: '' ''',1)
text=text.replace('    command:\n','    # === APP RUNTIME BELOW: NO FOLDER CHANGES NEEDED HERE ===\n    command:\n',1)
yml.write_text('# Transfer360 0.2.3-dev.1. Import this entire file as a ZimaOS custom app.\n'+text)
(root/'build/embedded-sha256.txt').write_text(digest+'\n')
# Source zip contains only editable sources, tests, assets and reproducible build instructions.
source=dist/'Transfer360-Source.zip'
with zipfile.ZipFile(source,'w',zipfile.ZIP_DEFLATED,9) as z:
 for folder in ['native','vendor','bridge','relay','tests','scripts','assets']:
  for p in sorted((root/folder).rglob('*')):
   if p.is_file() and '__pycache__' not in p.parts:z.write(p,'Transfer360-Source/'+p.relative_to(root).as_posix())
 for name in ['README.md','BUILD.md','LICENSE','VALIDATION.md','GOOGLE-DRIVE.md','XBBM.md','.gitignore']:
  z.write(root/name,'Transfer360-Source/'+name)
has_xex=(root/'build/default.xex').is_file()
has_metadata=(root/'build/build.json').is_file()
if has_xex != has_metadata:
 raise SystemExit('XEX and build metadata must both exist before packaging')
compiled=has_xex
if compiled:
 report=json.loads((root/'build/build.json').read_text())
 if report.get('version')!=version or report.get('xex_sha256')!=hashlib.sha256((root/'build/default.xex').read_bytes()).hexdigest():
  raise SystemExit('XEX does not match this development build metadata')
 source_paths=sorted(p for folder in ('native','vendor') for p in (root/folder).rglob('*') if p.is_file())
 sources={p.relative_to(root).as_posix():hashlib.sha256(p.read_bytes()).hexdigest() for p in source_paths}
 if report.get('updater_sha256')!=hashlib.sha256((root/'build/updater.xex').read_bytes()).hexdigest():
  raise SystemExit('Updater does not match this development build metadata')
 if report.get('source_sha256')!=sources:
  raise SystemExit('Native source changed since the XDK build; rebuild the XEX')
package=dist/(f'Transfer360-v{version}.zip' if compiled else f'Transfer360-v{version}-bridge-preview.zip')
with zipfile.ZipFile(package,'w',zipfile.ZIP_DEFLATED,9) as z:
 prefix=f'Transfer360-v{version}/'
 if compiled:
  z.write(root/'build/default.xex',prefix+'USB/Transfer360/default.xex')
  z.write(root/'build/updater.xex',prefix+'USB/Transfer360/updater.xex')
 for p in sorted((root/'assets').iterdir()):z.write(p,prefix+'USB/Transfer360/assets/'+p.name)
 for name in ['README.md','BUILD.md','LICENSE','VALIDATION.md','GOOGLE-DRIVE.md','XBBM.md']:z.write(root/name,prefix+name)
 z.write(yml,prefix+'ZimaOS/Transfer360-ZimaOS.yml');z.write(source,prefix+'Source/Transfer360-Source.zip')
 if compiled:z.write(root/'build/build.json',prefix+'Source/build.json')
 for name in ['browse','transfers','connection','settings','menu','keyboard','number-pad','saved-servers',
              'smb-help','accent-picker','google-qr','report-qr','xbbm-updates','xbbm-history','update-confirm']:
  z.write(dist/f'Transfer360-{name}.png',prefix+f'Preview/{name}.png')
with zipfile.ZipFile(package) as z:
 assert z.testzip() is None
 if compiled:assert z.read(prefix+'USB/Transfer360/default.xex')==(root/'build/default.xex').read_bytes()
 assert z.read(prefix+'ZimaOS/Transfer360-ZimaOS.yml')==yml.read_bytes()
versioned_yml=dist/'Transfer360-ZimaOS-v0.2.3-dev.1.yml';shutil.copyfile(yml,versioned_yml)
for p in [package,versioned_yml]:print(p.name,p.stat().st_size,hashlib.sha256(p.read_bytes()).hexdigest())
