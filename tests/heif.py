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
    pixels = raw.read_bytes()
    assert len(pixels) == 375*320*3
    r,g,b = pixels[(160*375+187)*3:(160*375+187)*3+3]
    assert r>200 and g<40 and b<40, (r,g,b)
    assert pixels[:3] == b"\0\0\0", pixels[:3]
print("HEIC primary still, aspect ratio, and color passed.")
