import json,subprocess,sys
from pathlib import Path
from PIL import Image,ImageDraw,ImageFont
root=Path(__file__).resolve().parents[1]
(root/'dist').mkdir(exist_ok=True)
sys.path.insert(0,str(root/'bridge'))
from qrencoder import QRCode,QRErrorCorrectLevel
fontpath='/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf'
for tab,name in [(0,'browse'),(1,'transfers'),(2,'connection'),(3,'settings'),(1,'menu'),(2,'google-qr')]:
 args=[str(root/'build/preview'),str(tab)]+(['sidebar'] if name=='menu' else ['google'] if name=='google-qr' else [])
 data=None
 if name=='google-qr':
  qr=QRCode(None,QRErrorCorrectLevel.M);qr.addData('http://192.168.1.42:8100/connect/demo');qr.make()
  n=qr.getModuleCount();data='\n'.join(''.join('1' if qr.isDark(y,x) else '0' for x in range(n)) for y in range(n))+'\n'
 calls=json.loads(subprocess.check_output(args,input=data.encode() if data else None))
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
print('Rendered all pages, focused sidebar and Google QR overlay from native UI draw calls.')
