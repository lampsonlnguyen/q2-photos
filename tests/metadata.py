import pathlib,subprocess,tempfile
from PIL import Image
app=pathlib.Path("build/photos-host").resolve()
with tempfile.TemporaryDirectory() as d:
    d=pathlib.Path(d); p=d/"rotated.jpg"; out=d/"out.raw"
    im=Image.new("RGB",(80,40),"red")
    im.paste((0,0,255),(40,0,80,40))
    exif=Image.Exif();exif[274]=6;exif[272]="Test camera";exif[306]="2026:12:09 12:00:00"
    im.save(p,quality=95,exif=exif)
    lines=subprocess.check_output([app,"--metadata",p],text=True).splitlines()
    assert lines[0]=="80 40 6" and lines[1]=="Test camera",lines
    subprocess.run([app,"--preview",p,out],check=True,timeout=25)
    raw=out.read_bytes()
    top=raw[(80*375+187)*3:(80*375+187)*3+3]
    bottom=raw[(240*375+187)*3:(240*375+187)*3+3]
    assert top[0]>200 and top[2]<50,(top,bottom)
    assert bottom[2]>200 and bottom[0]<50,(top,bottom)
    for ext in ("png","gif","webp","bmp","tiff"):
        q=d/("test."+ext);im.save(q)
        line=subprocess.check_output([app,"--metadata",q],text=True).splitlines()[0]
        assert line=="80 40 1",(ext,line)
    big=d/"big.jpg";Image.new("RGB",(4000,3000),"green").save(big)
    subprocess.run([app,"--thumbnail",big,out],check=True,timeout=25)
    assert out.stat().st_size==88*76*3
print("JPEG EXIF orientation, camera metadata, standard dimensions and scaled 12 MP thumbnail passed.")
