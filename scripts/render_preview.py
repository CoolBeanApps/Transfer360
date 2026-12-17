"""Render native draw calls with the exact on-console bitmap glyphs."""
import json,subprocess,math
from pathlib import Path
from PIL import Image,ImageDraw
root=Path(__file__).resolve().parents[1]
(root/'dist').mkdir(exist_ok=True)
layout=json.loads((root/'build/font-layout.json').read_text())
atlas=Image.open(root/'assets/font.png').convert('RGBA')
scenes=[(0,'browse',''),(1,'transfers',''),(2,'connection',''),(3,'settings',''),(1,'menu','sidebar'),
        (2,'keyboard','keyboard'),(2,'number-pad','numpad'),(2,'saved-servers','saved'),
        (2,'smb-help','smb-help'),(3,'accent-picker','accent'),(2,'google-qr','google'),
        (3,'report-qr','report'),(3,'xbbm-updates','updates'),(3,'xbbm-history','history'),
        (3,'update-confirm','update-confirm')]
clipped=[]
for tab,name,flag in scenes:
 args=[str(root/'build/preview'),str(tab)]+([flag] if flag else [])
 calls=json.loads(subprocess.check_output(args));image=Image.new('RGBA',(1280,720),'#0b131c')
 for c in calls:
  if c[0]=='end':continue
  kind=c[0];overlay=Image.new('RGBA',image.size);draw=ImageDraw.Draw(overlay)
  color=c[5];rgba=((color>>16)&255,(color>>8)&255,color&255,(color>>24)&255)
  if kind=='box':
   _,x,y,w,h,_,radius=c
   if w>0 and h>0:draw.rounded_rectangle((x,y,x+w-1,y+h-1),radius=max(0,min(radius,w/2,h/2)),fill=rgba)
  elif kind=='line':
   _,x,y,x2,y2,_,width=c;draw.line((x,y,x2,y2),fill=rgba,width=max(1,int(width)))
  else:
   _,x,y,text,size,_,width=c
   bank=min(layout['banks'],key=lambda bank:abs(bank['size']-size));start=x=math.floor(x+.5);y=math.floor(y+.5)
   rendered=''
   for ch in text:
    if not 32<=ord(ch)<127:ch='?'
    gx,gy,gw,gh,left,top,advance=bank['glyphs'][ord(ch)-32]
    if x+advance-start>width:
     clipped.append(dict(scene=name,text=text,visible=rendered,width=width));break
    if ch!=' ':
     glyph=Image.new('RGBA',(gw,gh),rgba);alpha=atlas.crop((gx,gy,gx+gw,gy+gh)).getchannel('A')
     if rgba[3]!=255:alpha=alpha.point(lambda a:a*rgba[3]//255)
     glyph.putalpha(alpha);overlay.alpha_composite(glyph,(x+left,y+top))
    rendered+=ch;x+=advance
  image=Image.alpha_composite(image,overlay)
 image.convert('RGB').save(root/'dist'/f'Transfer360-{name}.png')
(root/'build/preview-clipping.json').write_text(json.dumps(clipped,indent=2))
print(f'Rendered {len(scenes)} native screens with the shipped font atlas. Clipped strings:',len(clipped))
for c in clipped:print(c['scene']+': '+c['text']+' -> '+c['visible'])
