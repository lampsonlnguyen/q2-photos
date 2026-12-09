import pathlib,struct,subprocess,tempfile,os
app=pathlib.Path("build/photos-host").resolve()
with tempfile.TemporaryDirectory() as d:
    d=pathlib.Path(d);f=d/"test.qoi";out=d/"out.raw"
    # Red first row, blue second row; explicit colors + run.
    f.write_bytes(b"qoif"+struct.pack(">II",2,2)+bytes([4,0,255,255,0,0,255,0xc0,255,0,0,255,128,0xc0])+b"\0"*7+b"\1")
    env=dict(os.environ,QPHOTOS_FFMPEG="/nonexistent")
    subprocess.run([app,"--preview",f,out],check=True,timeout=25,env=env)
    data=out.read_bytes();assert len(data)==375*320*3
    p=(80*375+187)*3;q=(240*375+187)*3
    assert data[p:p+3]==b"\xff\0\0" and data[q:q+3]==b"\0\0\x80",(data[p:p+3],data[q:q+3])
    f.write_bytes(f.read_bytes()[:-1])
    assert subprocess.run([app,"--preview",f,out],timeout=25,env=env).returncode!=0
print("Native streaming QOI, alpha and malformed end marker passed.")
