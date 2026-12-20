"""Validate the canonical Photos card ID, binary, and package layout."""
from zipfile import ZipFile

def check(path,folder,app):
    with ZipFile(path) as z:
        names=set(z.namelist())
        required={folder+"/"+name for name in (app,"q2app","run","webp-decode","heif-first","icon.png","icon-40.png","pane.png")}
        assert required <= names,required-names
        assert all(n.startswith(folder+"/") for n in names),names
        assert z.testzip() is None
        manifest=z.read(folder+"/q2app").decode().splitlines()
        assert "name=Photos" in manifest and "row=library" in manifest
        assert "game=1" not in manifest
        run=z.read(folder+"/run")
        assert ("/tmp/"+app+".bin").encode() in run
        assert ("/tmp/"+app+".run").encode() in run
        assert ('$dir/'+app).encode() in run
        binary=z.read(folder+"/"+app)
        paths=["/tmp/"+app+".input.sock","/tmp/"+app+".browse.sock"]
        assert "relocatable=1" in manifest
        assert b"Q2_APP_DIR" in run and b"Q2_APP_DIR" in binary
        paths+=["/mnt/mmc/"+folder]+[name for name in ("heif-first","webp-decode","library-v1.bin","thumbs-v2.bin")]
        for s in paths:assert s.encode() in binary,s
        other_folder=".qphotos"
        other_app="q2-qphotos"
        assert ("/tmp/"+other_app+".input.sock").encode() not in binary
        assert ("/mnt/mmc/"+other_folder+"/").encode() not in binary
        assert len(binary)<=300000,len(binary)
        assert z.getinfo(folder+"/"+app).external_attr>>16 & 0o111
        assert z.getinfo(folder+"/run").external_attr>>16 & 0o111

check("dist/q2-photos.zip",".photos","q2-photos")
print("Canonical Photos card package, binary, launcher, permissions and runtime paths passed.")
