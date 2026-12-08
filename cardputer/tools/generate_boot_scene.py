from pathlib import Path
from PIL import Image,ImageDraw,ImageFont
r=Path(__file__).resolve().parents[1]/'main'
im=Image.new('RGB',(120,67),'#0b101b');d=ImageDraw.Draw(im)
d.ellipse((46,6,66,26),fill='#efe7d3');d.ellipse((51,4,69,23),fill='#0b101b');d.polygon([(70,12),(72,16),(77,16),(73,19),(74,24),(70,21),(66,24),(67,19),(63,16),(68,16)],fill='#efe7d3')
f='/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf'
for text,y,size,col in [('OğuzDows',31,13,'#efe7d3'),('Köklerinden güç alır.',49,6,'#9babb8')]:
 font=ImageFont.truetype(f,size); box=d.textbbox((0,0),text,font=font);d.text(((120-(box[2]-box[0]))//2,y),text,font=font,fill=col,stroke_width=0)
d.rectangle((28,60,92,60),fill='#263848');d.rectangle((28,60,78,60),fill='#ef554b')
for x in (56,60,64):d.point((x,64),fill='#efe7d3')
# Palette indexed pixels, intentionally nearest-neighbor doubled on LCD.
im=im.quantize(colors=32);pal=im.getpalette();rgb=[(pal[i*3]<<16)|(pal[i*3+1]<<8)|pal[i*3+2] for i in range(32)]
(r/'oguz_boot_art.h').write_text('/* Original PC OguzDows branding, pixel-art adaptation. */\nstatic const uint32_t boot_palette[32]={'+','.join(hex(c) for c in rgb)+'};\nstatic const unsigned char boot_pixels[8040]={'+','.join(map(str,im.getdata()))+'};\n')
im.convert('RGB').resize((240,134),Image.Resampling.NEAREST).save(str(r.parent/'boot-preview.png'))
