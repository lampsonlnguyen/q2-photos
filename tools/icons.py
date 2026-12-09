# Build-time artwork, no device dependency. White shortcut glyph; blue app tile.
import math, struct, zlib, pathlib
out=pathlib.Path("dist/.qphotos")
out.mkdir(parents=True,exist_ok=True)
def png(path,n,shortcut):
    def pixel(x,y):
        u,v=(x+.5)/n,(y+.5)/n
        # Rounded blue tile, or monochrome transparent shortcut.
        qx=max(.12-u,0,u-.88);qy=max(.12-v,0,v-.88)
        bg=(36,108,206,255) if qx*qx+qy*qy<.12**2 and not shortcut else (0,0,0,0)
        frame=.15<u<.85 and .23<v<.77
        border=frame and (u<.20 or u>.80 or v<.28 or v>.72)
        sun=(u-.66)**2+(v-.39)**2<.055**2
        peaks=frame and .21<u<.79 and .32<v<.72 and v>min(.50+abs(u-.39)*.95,.59+abs(u-.67)*.85)
        return (255,255,255,255) if border or sun or peaks else bg
    raw=b"".join(b"\0"+b"".join(bytes(pixel(x,y)) for x in range(n)) for y in range(n))
    def chunk(t,d):return struct.pack(">I",len(d))+t+d+struct.pack(">I",zlib.crc32(t+d)&0xffffffff)
    path.write_bytes(b"\x89PNG\r\n\x1a\n"+chunk(b"IHDR",struct.pack(">IIBBBBB",n,n,8,6,0,0,0))+chunk(b"IDAT",zlib.compress(raw,9))+chunk(b"IEND",b""))
for name,n,shortcut in (("icon.png",52,False),("icon-40.png",40,False),("pane.png",96,True)):
    png(out/name,n,shortcut)
