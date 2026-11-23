import json,subprocess
from pathlib import Path
from PIL import Image,ImageDraw,ImageFont
root=Path(__file__).resolve().parents[1]
fontpath='/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf'
for tab,name in [(0,'browse'),(1,'transfers'),(2,'connection'),(3,'settings'),(1,'menu')]:
 calls=json.loads(subprocess.check_output([str(root/'build/preview'),str(tab)]+(['sidebar'] if name=='menu' else [])))
 image=Image.new('RGBA',(1280,720),'#0b1017')
 for c in calls:
  if c[0]=='end':continue
  kind=c[0];overlay=Image.new('RGBA',image.size);draw=ImageDraw.Draw(overlay)
  color=c[5] if kind in ('box','line') else c[5]
  rgba=((color>>16)&255,(color>>8)&255,color&255,(color>>24)&255)
  if kind=='box':
   _,x,y,w,h,_,radius=c
   if w>0 and h>0:draw.rounded_rectangle((x,y,x+w,y+h),radius=max(0,min(radius,w/2,h/2)),fill=rgba)
  elif kind=='line':_,x,y,x2,y2,_,width=c;draw.line((x,y,x2,y2),fill=rgba,width=max(1,int(width)))
  else:
   _,x,y,text,size,_,width=c
   font=ImageFont.truetype(fontpath,max(1,round(size)))
   while text and draw.textlength(text,font=font)>width:text=text[:-1]
   draw.text((x,y-6*size/28+31*size/28),text,font=font,fill=rgba,anchor='ls')
  image=Image.alpha_composite(image,overlay)
 image.convert('RGB').save(root/'dist'/f'Transfer360-{name}.png')
print('Rendered all pages and the focused sidebar from the native UI draw calls.')
