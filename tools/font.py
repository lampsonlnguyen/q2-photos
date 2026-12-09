# Rasterize a small, licensed, build-time-only font subset. No font engine on Q2.
from PIL import Image, ImageDraw, ImageFont
import pathlib
path=pathlib.Path("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf")
f=ImageFont.truetype(str(path),19)
asc,desc=f.getmetrics();height=asc+desc
points=list(range(32,127))+list(range(160,384))+list(range(0x1e00,0x1f00))+[0x2026,0x2192]
data=bytearray();entries=[]
for cp in points:
    ch=chr(cp);adv=max(1,round(f.getlength(ch)))
    bbox=f.getbbox(ch,anchor="ls")
    width=max(adv,bbox[2])+max(0,-bbox[0])
    if width>40:continue
    im=Image.new("L",(width,height))
    ImageDraw.Draw(im).text((max(0,-bbox[0]),asc),ch,font=f,fill=255,anchor="ls")
    offset=len(data)
    bits=bytearray((width*height+7)//8)
    for i,value in enumerate(im.getdata()):
        if value>=105:bits[i//8]|=1<<(i%8)
    data.extend(bits);entries.append((cp,offset,width,adv))
p=pathlib.Path("build/font-generated.h");p.parent.mkdir(parents=True,exist_ok=True)
with p.open("w") as out:
    out.write("/* Bitmap subset of DejaVu Sans; see FONT-LICENSE in package. */\n")
    out.write(f"#define FONT_HEIGHT {height}\n")
    out.write("static const struct {unsigned short cp;unsigned off;unsigned char w,adv;} glyphs[]={\n")
    for e in entries:out.write("{%d,%d,%d,%d},\n"%e)
    out.write("};\nstatic const unsigned char glyph_pixels[]={\n")
    for i in range(0,len(data),24):out.write(",".join(map(str,data[i:i+24]))+",\n")
    out.write("};\n")
