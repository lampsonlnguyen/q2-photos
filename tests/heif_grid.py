"""Generate a real >16 MP HEIC grid from two small HEVC tile payloads.
The primary image is a 4x4 derived grid; all 16 hidden items have distinct IDs.
This independently exercises incremental grid decoding, not the full-image fallback.
"""
import struct, subprocess
from PIL import Image

def u16(n):return struct.pack(">H",n)
def u32(n):return struct.pack(">I",n)
def box(kind,data):return u32(8+len(data))+kind+data
def full(kind,version,flags,data):return box(kind,bytes([version])+flags.to_bytes(3,"big")+data)
def children(data):
    pos=0
    while pos+8<=len(data):
        n=int.from_bytes(data[pos:pos+4],"big");name=data[pos+4:pos+8]
        if n==1:
            n=int.from_bytes(data[pos+8:pos+16],"big");head=16
        else:head=8
        if n==0:n=len(data)-pos
        assert head<=n<=len(data)-pos,(name,n,pos,len(data))
        yield name,data[pos+head:pos+n]
        pos+=n
def read_tile(path):
    data=path.read_bytes();meta=dict(children(data))[b"meta"][4:];m=dict(children(meta))
    pitm=m[b"pitm"];pid=int.from_bytes(pitm[4:6] if pitm[0]==0 else pitm[4:8],"big")
    iloc=m[b"iloc"];v=iloc[0];pos=6
    osz,lsz=iloc[4]>>4,iloc[4]&15
    bsz,isz=iloc[5]>>4,iloc[5]&15 if v in (1,2) else 0
    def take(n):
        nonlocal pos
        val=int.from_bytes(iloc[pos:pos+n],"big");pos+=n;return val
    count=take(2 if v<2 else 4);payload=None
    for _ in range(count):
        item=take(2 if v<2 else 4)
        method=take(2)&15 if v in (1,2) else 0
        ref=take(2);base=take(bsz);extents=take(2);parts=[]
        for _ in range(extents):
            if isz:take(isz)
            off=take(osz);length=take(lsz)
            if item==pid:
                assert ref==0 and method in (0,1),(ref,method)
                src=data if method==0 else m[b"idat"]
                parts.append(src[base+off:base+off+length])
        if item==pid:payload=b"".join(parts)
    assert payload
    iprp=dict(children(m[b"iprp"]));props=list(children(iprp[b"ipco"]));ipma=iprp[b"ipma"]
    pos=4
    def take2(n):
        nonlocal pos
        val=int.from_bytes(ipma[pos:pos+n],"big");pos+=n;return val
    v=ipma[0];wide=bool(int.from_bytes(ipma[1:4],"big")&1);assoc=None
    for _ in range(take2(4)):
        item=take2(2 if v<1 else 4);n=take2(1);entries=[]
        for _ in range(n):
            val=take2(2 if wide else 1);mask=0x7fff if wide else 0x7f;idx=val&mask
            if item==pid and idx:
                kind,prop=props[idx-1]
                entries.append((kind,prop,bool(val&~mask)))
        if item==pid:assoc=entries
    assert assoc and any(k==b"hvcC" for k,_,_ in assoc)
    return payload,assoc

def make_grid(d):
    tiles=[]
    for name,col in (("red","red"),("blue","blue")):
        png=d/(name+"-tile.png");heic=d/(name+"-tile.heic")
        Image.new("RGB",(1024,1024),col).save(png)
        subprocess.run(["heif-enc","-o",str(heic),str(png)],check=True,timeout=90)
        tiles.append(read_tile(heic))
    grid=bytes([0,0,3,3])+u16(4096)+u16(4096)
    data=bytearray(grid);offsets=[]
    for payload,_ in tiles:
        offsets.append((len(data),len(payload)));data.extend(payload)
    props=[(b"ispe",b"\0"*4+u32(4096)+u32(4096)),(b"pixi",b"\0"*4+b"\3\10\10\10")]
    assoc=[[0x81,0x02]]
    for _,entries in tiles:
        links=[]
        for kind,p,essential in entries:
            props.append((kind,p));links.append(len(props)|(0x80 if essential else 0))
        assoc.append(links)
    def infe(i,typ,hidden):
        return full(b"infe",2,1 if hidden else 0,u16(i)+u16(0)+typ+b"\0")
    iinf=full(b"iinf",0,0,u16(17)+infe(1,b"grid",False)+b"".join(infe(i,b"hvc1",True) for i in range(2,18)))
    loc=b"\x44\0"+u16(17)
    def location(i,off,n):
        return u16(i)+u16(1)+u16(0)+u16(1)+u32(off)+u32(n)
    loc+=location(1,0,len(grid))
    ipma=u32(17)+u16(1)+bytes([len(assoc[0])])+bytes(assoc[0])
    for i in range(2,18):
        color=(i-2)%2;loc+=location(i,*offsets[color]);a=assoc[1+color]
        ipma+=u16(i)+bytes([len(a)])+bytes(a)
    meta=full(b"hdlr",0,0,u32(0)+b"pict"+b"\0"*12+b"\0")
    meta+=full(b"pitm",0,0,u16(1))+full(b"iloc",1,0,loc)+iinf
    meta+=full(b"iref",0,0,box(b"dimg",u16(1)+u16(16)+b"".join(u16(i) for i in range(2,18))))
    meta+=box(b"iprp",box(b"ipco",b"".join(box(k,p) for k,p in props))+full(b"ipma",0,0,ipma))
    meta+=box(b"idat",bytes(data))
    target=d/"large-grid.heic"
    target.write_bytes(box(b"ftyp",b"heic"+u32(0)+b"mif1heic")+full(b"meta",0,0,meta))
    return target
