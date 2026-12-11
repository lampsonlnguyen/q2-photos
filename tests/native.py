"""Exercise actual native Q2SPOT/1 socket protocol, not a mock."""
import os,pathlib,socket,subprocess,tempfile,time
from urllib.parse import unquote
app=pathlib.Path("build/photos-host").resolve()
with tempfile.TemporaryDirectory() as d:
    root=pathlib.Path(d);card=root/"card";card.mkdir()
    (card/"A% tab").mkdir();(card/"A% tab"/"a.ppm").write_bytes(b"P6\n2 2\n255\n"+bytes([200,20,30])*4)
    (card/"B").mkdir();(card/"B"/"b.ppm").write_bytes(b"P6\n2 2\n255\n"+bytes([20,150,30])*4)
    sock=root/"browse.sock";state=root/"state"
    env=dict(os.environ,QPHOTOS_NATIVE_ROOT=str(card),QPHOTOS_NATIVE_SOCKET=str(sock),QPHOTOS_NATIVE_STATE=str(state),QPHOTOS_NATIVE_TEST_CAPS="screen switch covers window art",QPHOTOS_NATIVE_ART=str(root/"art"),QPHOTOS_CACHE=str(root/"cache"))
    proc=subprocess.Popen([app,"--browse"],env=env)
    def request(op,*args):
        with socket.socket(socket.AF_UNIX,socket.SOCK_STREAM) as c:
            c.settimeout(5);c.connect(str(sock));c.sendall(("Q2SPOT/1\n17\t"+"\t".join((op,*args))+"\n").encode());c.shutdown(socket.SHUT_WR)
            data=b""
            while (b:=c.recv(4096)):data+=b
        lines=data.decode().splitlines();assert lines[0]=="Q2SPOT/1"
        head=lines[1].split("\t");assert head[0]=="17",head
        return head,[list(map(unquote,row.split("\t"))) for row in lines[2:]]
    try:
        for _ in range(100):
            if sock.exists():break
            time.sleep(.02)
        h,rows=request("menu");assert h[1]=="ok" and [r[1] for r in rows]==["all","albums","gifs","favorites","recent","slideshow","settings"],rows
        assert rows[0][0]=="screen" and rows[1][0]=="list" and rows[-1][0]=="list"
        for _ in range(400):
            h,rows=request("albums")
            if h[2]!="refresh":break
            time.sleep(.02)
        assert h[2]=="covers" and len(rows)==2 and rows[0][2]=="A% tab",rows
        def art_key(uri,ctx):
            h=2166136261
            for b in (uri+"\t"+ctx).encode():h=((h^b)*16777619)&0xffffffff
            return f"{h:08x}.jpg"
        from PIL import Image
        for row in rows:
            with Image.open(root/"art"/art_key(row[1],row[4])) as image:
                assert image.format=="JPEG" and image.size==(88,76)
        assert request("albums","1")[0][1]=="bad"
        assert all(r[0]=="screen" and len(r[4])==16 for r in rows)
        h,rows=request("settings");assert rows[2][0]=="switch"
        assert request("set","speed:1")[0][1]=="ok"
        assert request("speed")[1][1][3]=="Selected"
        assert request("set","speed:2")[0][1]=="bad"
        assert request("set","sort%3A2")[0][1]=="ok"
        assert request("sort")[1][2][3]=="Selected"
        assert request("shuffle")[0][1]=="ok"
        assert request("settings")[1][2][3]=="on"
        assert request("set","%ZZ")[0][1]=="bad"
        assert request("set","speed%00:0")[0][1]=="bad"
        assert request("stop")[0][1]=="ok";assert proc.wait(timeout=5)==0
        proc=subprocess.Popen([app,"--browse"],env=env)
        for _ in range(100):
            if sock.exists():break
            time.sleep(.02)
        assert request("speed")[1][1][3]=="Selected"
        assert request("stop")[0][1]=="ok";assert proc.wait(timeout=5)==0
    finally:
        if proc.poll() is None:proc.terminate();proc.wait(timeout=5)
print("Native Q2SPOT menu, albums, settings, escaping and persistence passed.")
