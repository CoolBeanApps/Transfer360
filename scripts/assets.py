from pathlib import Path
from PIL import Image,ImageDraw,ImageFont
root=Path(__file__).resolve().parents[1]
font=ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf',28)
im=Image.new('RGBA',(512,256));draw=ImageDraw.Draw(im);adv=[]
for i,c in enumerate(map(chr,range(32,127))):
 x=(i%16)*32;y=(i//16)*40
 draw.text((x+2,y+31),c,font=font,fill='white',anchor='ls')
 adv.append(round(draw.textlength(c,font=font),3))
im.save(root/'assets/font.png');Image.new('RGBA',(4,4),'white').save(root/'assets/white.png')
(root/'native/font_data.h').write_text('// Generated from DejaVu Sans 28px. See assets/FONT-LICENSE.txt.\nstatic const float fontAdvance[95] = {'+','.join(f'{x:.3f}f' for x in adv)+'};\n')
license=Path('/usr/share/doc/fonts-dejavu-core/copyright')
(root/'assets/FONT-LICENSE.txt').write_text(license.read_text() if license.exists() else 'DejaVu Fonts, https://dejavu-fonts.github.io/License.html')
