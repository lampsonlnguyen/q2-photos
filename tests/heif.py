import os, pathlib, subprocess, tempfile
root = pathlib.Path.cwd()
with tempfile.TemporaryDirectory() as d:
    d = pathlib.Path(d)
    png = d / "still.png"
    heic = d / "still.heic"
    raw = d / "frame.rgb"
    subprocess.run(["ffmpeg", "-v", "error", "-f", "lavfi", "-i", "color=c=red:s=64x32", "-frames:v", "1", "-threads", "1", str(png)], check=True, timeout=20)
    subprocess.run(["heif-enc", "-o", str(heic), str(png)], check=True, timeout=30)
    env = dict(os.environ, QPHOTOS_HEIF_HELPER=str(root/"build/heif-first-host"))
    subprocess.run([str(root/"build/photos-host"), "--preview", str(heic), str(raw)], env=env, check=True, timeout=25)
    # Simulate a card helper without execute permission: the actual gallery
    # worker must copy it to a private executable and clean up afterwards.
    import shutil
    staged = d / "card-heif-first"
    shutil.copyfile(root/"build/heif-first-host", staged)
    staged.chmod(0o600)
    env["QPHOTOS_HEIF_HELPER"] = str(staged)
    raw.unlink()
    before=set(pathlib.Path("/tmp").glob("qphotos-*.decoder"))
    subprocess.run([str(root/"build/photos-host"), "--preview", str(heic), str(raw)], env=env, check=True, timeout=65)
    assert set(pathlib.Path("/tmp").glob("qphotos-*.decoder"))==before
    # Reproduce export programs that leave the original .HEIC extension.
    for fmt in ("jpg","png"):
        disguised=d/("export with spaces "+fmt+".heic")
        subprocess.run(["ffmpeg","-v","error","-i",str(png),"-frames:v","1","-threads","1","-f","image2","-c:v","mjpeg" if fmt=="jpg" else "png",str(disguised)],check=True,timeout=20)
        app=str(root/"build/photos-host")
        assert subprocess.check_output([app,"--identify",str(disguised)],text=True).strip()==("JPEG" if fmt=="jpg" else "PNG")
        tmpout=d/"mislabelled.rgb"
        subprocess.run([app,"--preview",str(disguised),str(tmpout)],env=env,check=True,timeout=30)
        assert len(tmpout.read_bytes())==375*320*3
        rr,gg,bb=tmpout.read_bytes()[(160*375+187)*3:(160*375+187)*3+3]
        assert rr>190 and gg<50 and bb<50,(rr,gg,bb)
    bad=d/"bad.heic";bad.write_bytes(b"not a valid image")
    failure=subprocess.run([str(root/"build/photos-host"),"--preview",str(bad),str(raw)],env=env,capture_output=True,text=True,timeout=65)
    assert failure.returncode!=0 and "No HEIF header" in failure.stderr,failure
    assert set(pathlib.Path("/tmp").glob("qphotos-*.decoder"))==before
    pixels = raw.read_bytes()
    assert len(pixels) == 375*320*3
    r,g,b = pixels[(160*375+187)*3:(160*375+187)*3+3]
    assert r>200 and g<40 and b<40, (r,g,b)
    assert pixels[:3] == b"\0\0\0", pixels[:3]
print("HEIC primary still, aspect ratio, and color passed.")
