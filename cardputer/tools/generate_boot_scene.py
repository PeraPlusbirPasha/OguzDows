from pathlib import Path
from PIL import Image,ImageDraw,ImageFont
r=Path(__file__).resolve().parents[1]/'main'
im=Image.new('RGB',(120,67),'#0b101b');d=ImageDraw.Draw(im)
# Horizontally aligned crescent/star, sampled at pixel centers. The complete
# emblem bounds are centered on x=60 of the120px source, not each glyph alone.
import math
CY=16.5; MOON_X=52.5; INNER_X=56.0; STAR_X=72.5
R=11.0; INNER_R=9.0; STAR_R=6.0
points=[(STAR_X+(STAR_R if i%2==0 else STAR_R*0.38196601125)*math.cos(i*math.pi/5),
         CY+(STAR_R if i%2==0 else STAR_R*0.38196601125)*math.sin(i*math.pi/5)) for i in range(10)]
def in_polygon(x,y):
 inside=False
 for a,b in zip(points,points[1:]+points[:1]):
  if (a[1]>y)!=(b[1]>y) and x<(b[0]-a[0])*(y-a[1])/(b[1]-a[1])+a[0]:inside=not inside
 return inside
for y in range(30):
 for x in range(120):
  px=x+0.5;py=y+0.5
  crescent=(px-MOON_X)**2+(py-CY)**2<=R**2 and (px-INNER_X)**2+(py-CY)**2>INNER_R**2
  if crescent or in_polygon(px,py):d.point((x,y),fill='#efe7d3')
# Alignment regression: exact vertical mirror about the shared horizontal axis.
mask={(x,y) for y in range(30) for x in range(120) if im.getpixel((x,y))!=(11,16,27)}
assert all((x,32-y) in mask for x,y in mask)
lo=min(x for x,y in mask);hi=max(x for x,y in mask)
assert abs((lo+hi+1)/2-60)<=0.5,(lo,hi)

f='/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf'
for text,y,size,col in [('OğuzDows',31,13,'#efe7d3'),('Köklerinden güç alır.',49,6,'#9babb8')]:
 font=ImageFont.truetype(f,size); box=d.textbbox((0,0),text,font=font);d.text(((120-(box[2]-box[0]))//2,y),text,font=font,fill=col,stroke_width=0)
d.rectangle((28,60,92,60),fill='#263848');d.rectangle((28,60,78,60),fill='#ef554b')
for x in (56,60,64):d.point((x,64),fill='#efe7d3')
# Palette indexed pixels, intentionally nearest-neighbor doubled on LCD.
im=im.quantize(colors=32);pal=im.getpalette();rgb=[(pal[i*3]<<16)|(pal[i*3+1]<<8)|pal[i*3+2] for i in range(32)]
(r/'oguz_boot_art.h').write_text('/* Original PC OguzDows branding, pixel-art adaptation. */\nstatic const uint32_t boot_palette[32]={'+','.join(hex(c) for c in rgb)+'};\nstatic const unsigned char boot_pixels[8040]={'+','.join(map(str,im.getdata()))+'};\n')
im.convert('RGB').resize((240,134),Image.Resampling.NEAREST).save(str(r.parent/'boot-preview.png'))
