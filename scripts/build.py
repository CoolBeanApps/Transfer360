#!/usr/bin/env python3
"""Compile and package the native PowerPC executable with an installed XDK."""
from pathlib import Path
import argparse,os,sys,subprocess,hashlib,json,shutil
p=argparse.ArgumentParser();p.add_argument('--xdk',type=Path,required=True);p.add_argument('--wibo',type=Path);p.add_argument('--linker',type=Path);a=p.parse_args()
root=Path(__file__).resolve().parents[1];out=root/'build';out.mkdir(exist_ok=True)
xdk=a.xdk.resolve();win=lambda p:'Z:'+str(p.resolve()).replace('/','\\') if os.name!='nt' else str(p.resolve())
runprefix=[str(a.wibo.resolve())] if os.name!='nt' else []
env=os.environ.copy();env['INCLUDE']=';'.join(win(xdk/q) for q in ['include/xbox','include/xbox/sys','TechPreview/Jul12Compiler/include/xbox']);env['LIB']=win(xdk/'lib/xbox');env['WIBO_PATH']=str(xdk/'bin/win32');env['WIBO_PRECOMMIT_RW_RESERVATIONS']='1'
def run(args,label):
 r=subprocess.run(runprefix+list(map(str,args)),env=env,capture_output=True,text=True)
 (out/(label+'.log')).write_text(r.stdout+r.stderr)
 print(label+': '+str(r.returncode),flush=True)
 if r.returncode:print((r.stdout+r.stderr)[-12000:]);sys.exit(r.returncode)
objects=[]
for name in ['core','ui','main']:
 source=root/'native'/f'{name}.cpp';obj=out/f'{name}.obj'
 cmd=[xdk/'bin/win32/cl.exe','/nologo','/c','/O2','/MT','/GS-','/GR','/EHsc','/D_PPC_','/D_XBOX','/W3','/I'+win(root/'native'),'/Fo'+win(obj),win(source)]
 run(cmd,name+'-compile')
 if obj.stat().st_size<20 or obj.read_bytes()[:2]!=b'\xf2\x01':raise ValueError('Invalid native object '+name)
 objects.append(obj)
linker=a.linker.resolve() if a.linker else xdk/'bin/win32/link.exe'
args=[linker,'/NOLOGO','/MACHINE:PPCBE','/SUBSYSTEM:XBOX','/XEX:NO','/INCREMENTAL:NO','/PDB:NONE','/OPT:REF','/OPT:ICF','/STACK:2097152,2097152','/OUT:'+win(out/'Transfer360.exe')]+[win(x) for x in objects]+[win(xdk/'lib/xbox'/x) for x in ['d3d9.lib','d3dx9.lib','xapilib.lib','xboxkrnl.lib','xnet.lib','xonline.lib','libcmt.lib','libcpmt.lib']]
rsp=out/'link.rsp';rsp.write_text('\n'.join(subprocess.list2cmdline([str(x)]) for x in args[1:]));run([linker,'@'+win(rsp)],'native-link')
run([xdk/'bin/win32/imagexex.exe','/NOLOGO','/IN:'+win(out/'Transfer360.exe'),'/OUT:'+win(out/'Transfer360-raw.xex')],'imagexex')
sys.path.insert(0,str(root/'scripts'));from configure_xex import configure
report=configure(out/'Transfer360-raw.xex',out/'default.xex',title_id=0x54333630)
report.update(version='0.2.1-dev.1',console_tested=False,xex_sha256=hashlib.sha256((out/'default.xex').read_bytes()).hexdigest(),source_sha256={x.name:hashlib.sha256(x.read_bytes()).hexdigest() for x in sorted((root/'native').glob('*'))})
(out/'build.json').write_text(json.dumps(report,indent=2));print('Built '+str(out/'default.xex'))
