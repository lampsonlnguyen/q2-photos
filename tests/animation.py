import os,pathlib,subprocess,tempfile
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
