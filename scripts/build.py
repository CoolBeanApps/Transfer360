#!/usr/bin/env python3
"""Compile and package the native PowerPC executable with an installed XDK."""
from pathlib import Path
import argparse,os,sys,subprocess,hashlib,json,re
p=argparse.ArgumentParser();p.add_argument('--xdk',type=Path,required=True);p.add_argument('--wibo',type=Path);p.add_argument('--linker',type=Path);p.add_argument('--oxdk',type=Path);p.add_argument('--llvm',type=Path);a=p.parse_args()
root=Path(__file__).resolve().parents[1];out=root/'build';out.mkdir(exist_ok=True)
xdk=a.xdk.resolve();win=lambda p:'Z:'+str(p.resolve()).replace('/','\\') if os.name!='nt' else str(p.resolve())
runprefix=[str(a.wibo.resolve())] if os.name!='nt' else []
env=os.environ.copy();env['INCLUDE']=';'.join(win(xdk/q) for q in ['include/xbox','include/xbox/sys','TechPreview/Jul12Compiler/include/xbox']);env['LIB']=win(xdk/'lib/xbox');env['WIBO_PATH']=str(xdk/'bin/win32');env['WIBO_PRECOMMIT_RW_RESERVATIONS']='1'
def run(args,label):
 r=subprocess.run(runprefix+list(map(str,args)),env=env,capture_output=True,text=True,errors='replace')
 (out/(label+'.log')).write_text(r.stdout+r.stderr)
 print(label+': '+str(r.returncode),flush=True)
 if r.returncode:print((r.stdout+r.stderr)[-12000:]);sys.exit(r.returncode)
objects = {}
tls = root / 'vendor/mbedtls'
tls_includes = [tls / 'include', tls]
forced_config = tls / 'transfer360_config.h'
smb = root / 'vendor/libsmb2'
smb_includes = [smb / 'include', smb / 'include/smb2', smb / 'include/xbox 360', smb / 'lib']
smb_defines = ['HAVE_CONFIG_H', 'XBOX_360_PLATFORM', 'NEED_POLL', 'NEED_GETPID',
               'NEED_GETLOGIN_R', 'NEED_RANDOM', 'NEED_SRANDOM', 'NEED_GETADDRINFO',
               'NEED_FREEADDRINFO', '_U_=']

def compile_object(name, source, uses_tls=False, uses_smb=False):
 obj = out / (name + '.obj')
 cmd = [xdk/'bin/win32/cl.exe', '/nologo', '/c', '/O2', '/MT', '/GS-', '/D_PPC_', '/D_XBOX', '/W3', '/I'+win(root/'native')]
 if source.suffix == '.cpp':
  cmd += ['/GR', '/EHsc']
 if uses_tls:
  cmd += ['/I'+win(path) for path in tls_includes] + ['/FI'+win(forced_config)]
 if uses_smb:
  cmd += ['/I'+win(path) for path in smb_includes] + ['/D'+flag for flag in smb_defines]
 run(cmd + ['/Fo'+win(obj), win(source)], name+'-compile')
 if obj.stat().st_size < 20 or obj.read_bytes()[:2] != b'\xf2\x01':
  raise ValueError('Invalid native object '+name)
 objects[name] = obj

app = ['core', 'xbbm', 'qrcodegen', 'ui', 'main', 'github_release', 'github_https', 'smb']
installer = ['core', 'xbbm', 'qrcodegen', 'updater']
for name in app + ['updater']:
 compile_object(name, root/'native'/(name+'.cpp'), uses_tls=name=='github_https', uses_smb=name=='smb')
for source in sorted((smb/'lib').glob('*.c')):
 name = 'smb-' + source.stem
 compile_object(name, source, uses_smb=True)
 app.append(name)
compile_object('puff', root/'vendor/puff/puff.c')
app.append('puff')
for source in sorted((tls/'library').glob('*.c')):
 name = 'tls-' + source.stem
 compile_object(name, source, uses_tls=True)
 app.append(name)

targets = [('default', app), ('updater', installer)]
sys.path.insert(0,str(root/'scripts'));from configure_xex import configure
report=None
if a.oxdk:
 ox=a.oxdk.resolve()
 if (ox/'xbox360').is_dir():ox=ox/'xbox360'
 if not a.llvm:raise SystemExit('--oxdk also requires --llvm for the recovered Xenon LLVM tools')
 llvm=a.llvm.resolve();env.update(OXDK360_LLVM=str(llvm),LLVM_PREFIX=str(llvm),LLD=str(llvm/'bin/ld.lld'),OXDK360_CACHE=str(out/'sdk-cache'))
 def host_run(args,label):
  r=subprocess.run(list(map(str,args)),env=env,capture_output=True,text=True,errors='replace')
  (out/(label+'.log')).write_text(r.stdout+r.stderr);print(label+': '+str(r.returncode),flush=True)
  if r.returncode:print((r.stdout+r.stderr)[-12000:]);raise SystemExit(r.returncode)
 converted={}
 for name,obj in objects.items():
  dest=out/(name+'.elf.o');host_run([sys.executable,ox/'tools/coff2elf/coff2elf.py',obj,'-o',dest],name+'-coff2elf');converted[name]=dest
 for target,names in targets:
  target_dir=out/('oxdk-'+target);target_dir.mkdir(exist_ok=True);raw=target_dir/(target+'.xex')
  host_run([sys.executable,ox/'tools/oxdklink/oxdklink.py']+[converted[x] for x in names]+['-o',raw,'-T',ox/'oxdk360/title.ld','--xdk',xdk,'--libs','d3d9,d3dx9,xgraphics,xapilib,xnet,xonline,libcMT,libcpMT','--title-id','0x54333630','--stack','0x200000'],target+'-oxdk-link')
  configured=configure(raw,out/(target+'.xex'),title_id=0x54333630)
  host_run([sys.executable,ox/'tools/xexutil/xexcheck.py',out/(target+'.xex')],target+'-xexcheck')
  if target=='default':report=configured
 report['link_backend']='XDK compiler; OXDK360 b175c2c16446f0af33b75cb49a7140d6a2cab3b5 COFF-to-ELF linker and cxex'
else:
 linker=a.linker.resolve() if a.linker else xdk/'bin/win32/link.exe'
 sys.path.insert(0,str(root/'scripts'));from configure_xex import configure
 report=None
 for target,names in targets:
  args=[linker,'/NOLOGO','/MACHINE:PPCBE','/SUBSYSTEM:XBOX','/XEX:NO','/INCREMENTAL:NO','/PDB:NONE','/DEBUG:NONE','/OPT:REF','/OPT:ICF','/STACK:2097152,2097152','/OUT:'+win(out/(target+'.exe'))]+[win(objects[x]) for x in names]+[win(xdk/'lib/xbox'/x) for x in ['d3d9.lib','d3dx9.lib','xapilib.lib','xboxkrnl.lib','xnet.lib','xonline.lib','libcmt.lib','libcpmt.lib']]
  rsp=out/(target+'-link.rsp');rsp.write_text('\n'.join(subprocess.list2cmdline([str(x)]) for x in args[1:]));run([linker,'@'+win(rsp)],target+'-link')
  run([xdk/'bin/win32/imagexex.exe','/NOLOGO','/IN:'+win(out/(target+'.exe')),'/OUT:'+win(out/(target+'-raw.xex'))],target+'-imagexex')
  configured=configure(out/(target+'-raw.xex'),out/(target+'.xex'),title_id=0x54333630)
  if target=='default':report=configured
version = re.search(r'^#define TRANSFER360_VERSION "([^"]+)"', (root/'native/core.h').read_text(), re.M).group(1)
source_paths = sorted(p for folder in ('native', 'vendor') for p in (root/folder).rglob('*') if p.is_file())
report.update(version=version,console_tested=False,xex_sha256=hashlib.sha256((out/'default.xex').read_bytes()).hexdigest(),updater_sha256=hashlib.sha256((out/'updater.xex').read_bytes()).hexdigest(),source_sha256={x.relative_to(root).as_posix():hashlib.sha256(x.read_bytes()).hexdigest() for x in source_paths})
(out/'build.json').write_text(json.dumps(report,indent=2));print('Built '+str(out/'default.xex'))
