import os, pathlib, subprocess, tempfile
app = pathlib.Path("build/photos-host").resolve()
def run(*args, **kw):
    return subprocess.run([app, *args], check=True, timeout=30, **kw)
with tempfile.TemporaryDirectory() as d:
    root = pathlib.Path(d)
    a = root/"A"; b = a/"nested"; c = root/"a"
    b.mkdir(parents=True); c.mkdir()
    for f in (a/"z.jpg", b/"b.jpg", a/"a.jpg", c/"c.jpg"):
        f.touch()
    albums = subprocess.check_output([app,"--albums",root],text=True).splitlines()
    assert sorted(albums)==sorted([f"2 {a}",f"1 {b}",f"1 {c}"]),albums
    raw = root/"alpha_2x2.rgba8888"
    out = root/"out.raw"
    # Native decoding must work without FFmpeg.
    env = dict(os.environ,QPHOTOS_FFMPEG="/nonexistent",QPHOTOS_CACHE=str(root/"cache.bin"))
    raw.write_bytes(bytes([200,100,50,128])*4)
    run("--preview",raw,out,env=env)
    data=out.read_bytes(); pos=(160*375+187)*3
    assert data[pos:pos+3]==bytes([100,50,25]),data[pos:pos+3]
    for name,pixel,expected in [
        ("r_2x2.rgb565",b"\0\xf8",bytes([255,0,0])),
        ("r_2x2.rgb565be",b"\xf8\0",bytes([255,0,0])),
        ("r_2x2.rgb8888",bytes([12,34,56,0]),bytes([12,34,56])),
        ("r_2x2.bgra8888",bytes([50,100,200,128]),bytes([100,50,25])),
        ("r_2x2.rgb24",bytes([12,34,56]),bytes([12,34,56])),
    ]:
        p=root/name;p.write_bytes(pixel*4);run("--preview",p,out,env=env)
        assert out.read_bytes()[pos:pos+3]==expected,name
    wallpaper=root/"wallpaper.rgb565";wallpaper.write_bytes(b"\0\xf8"*(375*320))
    run("--preview",wallpaper,out,env=env)
    assert out.read_bytes()[pos:pos+3]==bytes([255,0,0])
    wallpaper.write_bytes(b"\0"*100)
    assert subprocess.run([app,"--preview",wallpaper,out],env=env,timeout=15).returncode!=0
    run("--thumbnail",raw,out,env=env)
    before=out.read_bytes();assert len(before)==88*76*3
    cache=root/"cache.bin";assert 0<cache.stat().st_size<=512*(32+88*76*3)
    # Same source, cache should recover even after corrupting the entry.
    run("--thumbnail",raw,out,env=env);assert out.read_bytes()==before
    with cache.open("r+b") as f:
        f.seek(0);f.write(b"\0"*cache.stat().st_size)
    run("--thumbnail",raw,out,env=env);assert out.read_bytes()==before
    raw.write_bytes(bytes([0,255,0,255])*4)
    # Ensure cache invalidation even on coarse timestamp filesystems.
    st=raw.stat();os.utime(raw,ns=(st.st_atime_ns,st.st_mtime_ns+2000000000))
    run("--thumbnail",raw,out,env=env);assert out.read_bytes()!=before
    assert out.read_bytes()[(38*88+44)*3:(38*88+44)*3+3]==b"\0\xff\0"
print("Album grouping, all native raw channel layouts, bounded cache and invalidation passed.")
