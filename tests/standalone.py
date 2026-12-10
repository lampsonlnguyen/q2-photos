"""Execute the real standalone MIPS binary against a nested image library."""
import os,pathlib,subprocess,tempfile
from PIL import Image
root=pathlib.Path.cwd()
binary=(root/os.environ["Q2_STANDALONE_BINARY"]).resolve()
sysroot=pathlib.Path(os.environ.get("Q2_SYSROOT",str(pathlib.Path.home()/".cache/q2/sysroot")))
qemu=["qemu-mipsel","-cpu","P5600","-L",str(sysroot)]
with tempfile.TemporaryDirectory() as tmp:
    card=pathlib.Path(tmp)/"card";album=card/"Photos";album.mkdir(parents=True)
    (card/".qphotos").mkdir()
    Image.new("RGB",(16,16),"red").save(album/"A.GIF")
    Image.new("RGB",(16,16),"blue").save(album/"B.jpg")
    (album/"C.heic").touch()
    (card/".qphotos"/"hidden.gif").touch()
    def run(*args):
        return subprocess.check_output(qemu+[str(binary),*map(str,args)],text=True,timeout=20).splitlines()
    assert set(run("--list",card))=={str(album/name) for name in ("A.GIF","B.jpg","C.heic")}
    assert run("--list-gifs",card)==[str(album/"A.GIF")]
print("Standalone MIPS image discovery, HEIC/GIF recognition and hidden folder exclusion passed.")
