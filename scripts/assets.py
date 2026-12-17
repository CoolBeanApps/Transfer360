"""Bake native-size glyphs. The GPU and host preview use these exact pixels."""
from pathlib import Path
import json
from PIL import Image, ImageDraw, ImageFont
root=Path(__file__).resolve().parents[1]
regular=Path('/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf')
bold=Path('/usr/share/fonts/truetype/liberation/LiberationSans-Bold.ttf')
sizes=[16,18,19,20,21,22,24,26,28,30,32,34,36]
atlas=Image.new('RGBA',(2048,1024),(255,255,255,0)); x=y=2; row_height=0; banks=[]
for size in sizes:
 face=bold if size>=28 else regular
 font=ImageFont.truetype(str(face),size); ascent,_=font.getmetrics(); glyphs=[]
 for code in range(32,127):
  ch=chr(code); left,top,right,bottom=font.getbbox(ch,anchor='ls'); w=max(1,right-left); h=max(1,bottom-top)
  if x+w+4>atlas.width:x=2;y+=row_height+4;row_height=0
  if y+h+4>atlas.height:raise RuntimeError('Glyph atlas overflow')
  mask=Image.new('L',(w,h));ImageDraw.Draw(mask).text((-left,-top),ch,font=font,fill=255,anchor='ls')
  glyph=Image.new('RGBA',(w,h),(255,255,255,0));glyph.putalpha(mask);atlas.paste(glyph,(x,y))
  advance=int(round(font.getlength(ch)))
  glyphs.append([x,y,w,h,left,ascent+top,advance]);x+=w+4;row_height=max(row_height,h)
 banks.append(dict(size=size,glyphs=glyphs))
atlas.save(root/'assets/font.png');Image.new('RGBA',(4,4),'white').save(root/'assets/white.png')
header='// Generated native-size Liberation Sans glyphs. See assets/FONT-LICENSE.txt.\n#ifndef T360_FONT_DATA_H\n#define T360_FONT_DATA_H\n'
header+='struct FontGlyph { short x,y,w,h,left,top,advance; };\nstruct FontBank { int size; FontGlyph glyphs[95]; };\n'
header+='static const int fontAtlasWidth=2048,fontAtlasHeight=1024;\nstatic const FontBank fontBanks[]={\n'
for bank in banks:header+='{'+str(bank['size'])+',{'+','.join('{'+','.join(map(str,g))+'}' for g in bank['glyphs'])+'}},\n'
header+='};\nstatic const FontBank& fontFor(float size){unsigned best=0;float distance=1000;for(unsigned i=0;i<sizeof(fontBanks)/sizeof(fontBanks[0]);++i){float d=(float)fontBanks[i].size-size;if(d<0)d=-d;if(d<distance){distance=d;best=i;}}return fontBanks[best];}\n#endif\n'
(root/'native/font_data.h').write_text(header)
(root/'build').mkdir(exist_ok=True)
(root/'build/font-layout.json').write_text(json.dumps(dict(width=atlas.width,height=atlas.height,banks=banks),separators=(',',':')))
license=Path('/usr/share/doc/fonts-liberation/copyright');(root/'assets/FONT-LICENSE.txt').write_text(license.read_text())
print('Baked 13 native font sizes with white RGB gutters and integer glyph advances.')
