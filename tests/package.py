"""Validate the two card IDs and their independently compiled runtime paths."""
from pathlib import Path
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
        paths+=["/mnt/mmc/"+folder+"/"+name for name in ("heif-first","webp-decode","library-v1.bin","thumbs-v2.bin")]
        for s in paths:assert s.encode() in binary,s
        other_folder=".qphotos" if folder==".photos" else ".photos"
        other_app="q2-qphotos" if app=="q2-photos" else "q2-photos"
        assert ("/tmp/"+other_app+".input.sock").encode() not in binary
        assert ("/mnt/mmc/"+other_folder+"/").encode() not in binary
        assert len(binary)<=300000,len(binary)
        assert z.getinfo(folder+"/"+app).external_attr>>16 & 0o111
        assert z.getinfo(folder+"/run").external_attr>>16 & 0o111

check("dist/q2-photos.zip",".photos","q2-photos")
check("dist/qphotos-testing.zip",".qphotos","q2-qphotos")
with ZipFile("dist/q2-photos.zip") as a,ZipFile("dist/qphotos-testing.zip") as b:
    for item in a.namelist():
        if item not in (".photos/q2-photos",".photos/run"):
            assert a.read(item)==b.read(item.replace(".photos/",".qphotos/",1)),item
print("Official and standalone Photos card IDs, binaries, launchers, permissions and shared helpers passed.")
