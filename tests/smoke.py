import os, pathlib, subprocess, tempfile
app = pathlib.Path("build/photos-host").resolve()
with tempfile.TemporaryDirectory() as temp:
    root = pathlib.Path(temp)
    (root / "nested" / "deep").mkdir(parents=True)
    (root / ".cache").mkdir()
    (root / ".cache" / "hidden.jpg").touch()
    (root / "not-a-photo.mp3").touch()
    (root / "nested" / "deep" / "A.HEIC").touch()
    (root / "nested" / "b.webp").touch()
    (root / "nested" / "c.gif").touch()
    (root / "nested" / "d.png").touch()
    (root / "nested" / "e.jpg").touch()
    (root / "nested" / "f.rgba8888").touch()
    (root / "nested" / "cycle").symlink_to(root, target_is_directory=True)
    raw = root / "red_2x2.rgb565"
    raw.write_bytes(b"\x00\xf8" * 4)
    listed = subprocess.check_output([app, "--list", root], text=True).splitlines()
    assert len(listed) == 7, listed
    assert str(root / "nested" / "c.gif") in listed
    upper = root / "nested" / "deep" / "UPPER.GIF"
    upper.touch()
    (root / ".cache" / "hidden.gif").touch()
    (root / "nested" / "fake.gif.txt").touch()
    gifs = subprocess.check_output([app, "--list-gifs", root], text=True).splitlines()
    assert set(gifs) == {str(upper), str(root / "nested" / "c.gif")}, gifs
    assert str(raw) in listed
    assert not any("hidden" in s for s in listed)
    out = root / "preview.raw"
    subprocess.run([app, "--preview", raw, out], check=True, timeout=25)
    data = out.read_bytes()
    assert len(data) == 375 * 320 * 3
    r, g, b = data[(160*375+187)*3:(160*375+187)*3+3]
    assert r > 230 and g < 20 and b < 20, (r,g,b)
    bad = root / "invalid.rgb565"
    bad.write_bytes(b"abc")
    assert subprocess.run([app, "--preview", bad, out], timeout=5).returncode != 0
    for extension in ("jpg", "png", "gif", "webp", "bmp", "tiff"):
        fixture = root / ("fixture." + extension)
        subprocess.run(["ffmpeg", "-v", "error", "-f", "lavfi", "-i", "color=c=red:s=64x32", "-frames:v", "1", "-threads", "1", str(fixture)], check=True, timeout=20)
        subprocess.run([app, "--preview", fixture, out], check=True, timeout=25)
        assert out.stat().st_size == 375*320*3
print("Recursive scan, hidden/symlink exclusion, raw RGB565, malformed raw and six standard format previews passed.")
