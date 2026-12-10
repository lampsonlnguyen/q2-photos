import os,pathlib,subprocess,tempfile
from PIL import Image
app=pathlib.Path("build/photos-host").resolve()
helper=pathlib.Path("build/webp-decode-host").resolve()
env=dict(os.environ,QPHOTOS_WEBP_HELPER=str(helper))
with tempfile.TemporaryDirectory() as d:
    d=pathlib.Path(d)
    for i,c in enumerate(("red","blue")):
        subprocess.run(["ffmpeg","-v","error","-f","lavfi","-i",f"color=c={c}:s=64x32","-frames:v","1","-threads","1",str(d/f"f{i}.png")],check=True)
    gif=d/"anim.gif";webp=d/"anim.webp"
    subprocess.run(["ffmpeg","-v","error","-framerate","2","-i",str(d/"f%d.png"),"-threads","1",str(gif)],check=True)
    subprocess.run(["img2webp","-lossless","-d","500",str(d/"f0.png"),"-d","500",str(d/"f1.png"),"-o",str(webp)],check=True)
    for p in (gif,webp):
        out=d/"out.rgb"
        subprocess.run([app,"--animation-check",p,out],check=True,timeout=12,env=env)
        raw=out.read_bytes();n=375*320*3;assert len(raw)==2*n
        pos=(160*375+187)*3
        first=raw[pos:pos+3];second=raw[n+pos:n+pos+3]
        assert first[0]>200 and first[2]<50,(p,first)
        assert second[2]>200 and second[0]<50,(p,second)
    subprocess.run([app,"--preview",webp,out],check=True,timeout=25,env=env)
    assert out.read_bytes()[pos]>200
print("GIF and WebP animation: two distinct composited frames and first-frame preview passed.")

with tempfile.TemporaryDirectory() as tmp:
    d=pathlib.Path(tmp)
    delays=[20,70,230,280]
    images=[Image.new("RGB",(64,32),c) for c in ("red","blue","green","yellow")]
    gif=d/"variable.gif"
    images[0].save(gif,save_all=True,append_images=images[1:],duration=delays,loop=0)
    cmd=["img2webp","-lossless"]
    for i,(im,ms) in enumerate(zip(images,delays)):
        p=d/f"{i}.png";im.save(p);cmd+=["-d",str(ms),str(p)]
    webp=d/"variable.webp"
    subprocess.run(cmd+["-o",str(webp)],check=True)
    for p in (gif,webp):
        def timing(mode):
            out=subprocess.check_output([app,"--animation-timing",p,mode],env=env,text=True,timeout=18)
            return [tuple(map(int,line.split())) for line in out.splitlines()]
        original=timing("original")
        assert [x[0] for x in original]==delays,(p,original)
        assert original[-1][1]-original[0][1]<1100,original
        saver=timing("saver")
        assert len(saver)==6 and all(x[0]==100 for x in saver),(p,saver)
    # Fast frame delays survive, including 10ms (100 fps source).
    quick=d/"quick.gif"
    images[0].save(quick,save_all=True,append_images=images[1:],duration=[10,20,30,40],loop=0)
    out=subprocess.check_output([app,"--animation-timing",quick,"original"],env=env,text=True,timeout=18)
    assert [int(x.split()[0]) for x in out.splitlines()]==[10,20,30,40],out
print("Original variable GIF/WebP timing, 100fps GIF source delay, and 10Hz battery mode passed.")

# Direct parser regression: missing/zero graphic-control delay uses 100ms;
# malformed/truncated GIF cannot produce a fabricated frame.
with tempfile.TemporaryDirectory() as tmp:
    p=pathlib.Path(tmp)/"static.gif"
    Image.new("RGB",(2,2),"red").save(p)
    assert subprocess.check_output([app,"--gif-delays",p],text=True).strip()=="100"
    p.write_bytes(p.read_bytes()[:-2])
    assert subprocess.run([app,"--gif-delays",p],stdout=subprocess.DEVNULL).returncode!=0
