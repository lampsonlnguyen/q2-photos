"""Run the actual MIPS executables and firmware FFmpeg, not host substitutes."""
import os, pathlib, subprocess, tempfile
from PIL import Image
from heif_grid import make_grid

root=pathlib.Path.cwd()
sysroot=pathlib.Path(os.environ.get("Q2_SYSROOT",str(pathlib.Path.home()/".cache/q2/sysroot")))
firmware=pathlib.Path(os.environ["Q2_TEST_ROOT"])
q2=root/"dist/.photos"
qemu=["qemu-mipsel","-cpu","P5600","-L",str(sysroot)]
def run(*cmd,timeout=60,**kw):
    subprocess.run(list(map(str,cmd)),check=True,timeout=timeout,**kw)
def pix(p,w,h,x,y):
    a=p.read_bytes()
    assert len(a)==w*h*3,(p,len(a),w,h)
    off=(y*w+x)*3
    return tuple(a[off:off+3])
def red(c):
    assert c[0]>190 and c[1]<65 and c[2]<65,c
def blue(c):
    assert c[2]>190 and c[0]<65 and c[1]<65,c

with tempfile.TemporaryDirectory() as d:
    d=pathlib.Path(d)
    out=d/"out.rgb"
    photos=d/"photos";photos.mkdir()
    raw=photos/"red_2x2.rgb565";raw.write_bytes(b"\0\xf8"*4)
    (photos/"nested").mkdir()
    (photos/"nested"/"a.png").touch()
    gif_lower=photos/"nested"/"visible.gif";gif_upper=photos/"UPPER.GIF"
    Image.new("RGB",(16,16),"red").save(gif_lower)
    Image.new("RGB",(16,16),"blue").save(gif_upper,format="GIF")
    (photos/".cache").mkdir();(photos/".cache"/"hidden.gif").touch()
    (photos/"fake.gif.txt").touch()
    gifs=subprocess.check_output(qemu+[str(q2/"q2-photos"),"--list-gifs",str(photos)],text=True,timeout=15).splitlines()
    assert set(gifs)=={str(gif_lower),str(gif_upper)},gifs
    listing=subprocess.check_output(qemu+[str(q2/"q2-photos"),"--list",str(photos)],text=True,timeout=15)
    if str(raw) not in listing or "a.png" not in listing:
        subprocess.run(qemu+["-strace",str(q2/"q2-photos"),"--list",str(photos)],timeout=15)
        raise AssertionError(repr(listing))
    run(*qemu,q2/"q2-photos","--preview",raw,out)
    red(pix(out,375,320,187,160))
    red_png=d/"red.png";blue_png=d/"blue.png"
    Image.new("RGB",(128,64),"red").save(red_png)
    Image.new("RGB",(128,64),"blue").save(blue_png)
    multi=d/"multi.heic"
    run("heif-enc","-o",multi,red_png,blue_png)
    # Actual MIPS C stdio reader: include spaces and a non-ASCII filename.
    renamed=d/"2025-09-21 18.03.55 café.HEIC";multi.rename(renamed);multi=renamed
    run(*qemu,q2/"heif-first",multi,out,375,320)
    red(pix(out,375,320,187,160))
    assert pix(out,375,320,0,0)==(0,0,0)
    large=make_grid(d)
    run(*qemu,q2/"heif-first",large,out,375,320,timeout=180)
    red(pix(out,375,320,67,40));blue(pix(out,375,320,147,40))
    print("4096x4096 HEIC grid: passed with bounded tile sampling")
    bad=d/"bad.heic";bad.write_bytes(b"not a valid image")
    err=subprocess.run(qemu+[str(q2/"heif-first"),str(bad),str(out),"375","320"],capture_output=True,text=True,timeout=15)
    assert err.returncode!=0 and "No HEIF header" in err.stderr,err
    jpg=d/"export.heic";Image.new("RGB",(16,16),"red").save(jpg,format="JPEG")
    assert subprocess.check_output(qemu+[str(q2/"q2-photos"),"--identify",str(jpg)],text=True).strip()=="JPEG"
    # An independently encoded two-frame WebP tests the deployed decoder.
    anim=d/"anim.webp"
    run("img2webp","-lossless","-d","300",red_png,"-d","300",blue_png,"-o",anim)
    run(*qemu,q2/"webp-decode",anim,out,375,320)
    red(pix(out,375,320,187,160))
    stream=d/"stream.rgb"
    with stream.open("wb") as f:
        run(*qemu,q2/"webp-decode",anim,"--stream",375,320,stdout=f)
    data=stream.read_bytes();frame=375*320*3;at=(160*375+187)*3
    assert len(data)==6*frame,len(data)
    red(tuple(data[at:at+3]));blue(tuple(data[3*frame+at:3*frame+at+3]))
    with stream.open("wb") as f:
        run(*qemu,q2/"webp-decode",anim,"--timed",375,320,stdout=f)
    data=stream.read_bytes()
    assert len(data)==2*(frame+4),len(data)
    assert int.from_bytes(data[:4],"little")==300
    assert int.from_bytes(data[frame+4:frame+8],"little")==300
    red(tuple(data[4+at:7+at]));blue(tuple(data[frame+8+at:frame+11+at]))
    # Exercise the exact still-image filter and arguments with stock FFmpeg 4.2.
    ffmpeg=firmware/"usr/bin/ffmpeg"
    stock=["qemu-mipsel","-cpu","P5600","-L",str(firmware),str(ffmpeg)]
    run(*stock,"-version")
    for ext in ("jpg","png","gif","bmp","tiff"):
        p=d/("fixture."+ext);Image.new("RGB",(128,64),"red").save(p)
        args=["-nostdin","-v","error","-y","-protocol_whitelist","file,pipe","-threads","1","-filter_threads","1"]
        if ext=="jpg":args+=["-noautorotate","-lowres","0"]
        args+=["-i",str(p),"-an","-sn","-dn","-frames:v","1","-vf","scale=375:320:force_original_aspect_ratio=decrease,pad=375:320:(ow-iw)/2:(oh-ih)/2:black,setsar=1","-f","rawvideo","-pix_fmt","rgb24","-threads","1",str(out)]
        run(*stock,*args)
        red(pix(out,375,320,187,160))
    # Test a stock-FFmpeg animated GIF stream with the viewer's exact filter.
    gif=d/"anim.gif";imgs=[Image.open(red_png),Image.open(blue_png)]
    imgs[0].save(gif,save_all=True,append_images=imgs[1:],duration=[10,270],loop=0)
    delays=subprocess.check_output(qemu+[str(q2/"q2-photos"),"--gif-delays",str(gif)],text=True,timeout=10)
    assert delays.splitlines()==["10","270"],delays
    run(*stock,"-nostdin","-v","error","-y","-protocol_whitelist","file,pipe","-threads","1","-filter_threads","1","-ignore_loop","1","-i",gif,"-an","-sn","-dn","-vf","fps=10,scale=375:320:force_original_aspect_ratio=decrease,pad=375:320:(ow-iw)/2:(oh-ih)/2:black,setsar=1","-f","rawvideo","-pix_fmt","rgb24","-threads","1",stream)
    frames=stream.read_bytes()
    assert len(frames)>=2*frame and len(frames)%frame==0
    red(tuple(frames[at:at+3]));blue(tuple(frames[-frame+at:-frame+at+3]))
    # Original mode must emit exactly one raw frame per source image, not CFR duplicates.
    run(*stock,"-nostdin","-v","error","-y","-protocol_whitelist","file,pipe","-threads","1","-filter_threads","1","-ignore_loop","1","-min_delay","1","-default_delay","10","-i",gif,"-an","-sn","-dn","-vsync","0","-vf","scale=375:320:force_original_aspect_ratio=decrease,pad=375:320:(ow-iw)/2:(oh-ih)/2:black,setsar=1","-f","rawvideo","-pix_fmt","rgb24","-threads","1",stream)
    frames=stream.read_bytes()
    assert len(frames)==2*frame,len(frames)
    red(tuple(frames[at:at+3]));blue(tuple(frames[frame+at:frame+at+3]))
print("Actual MIPS gallery, primary multi-image HEIC, animated WebP and stock firmware FFmpeg passed.")
