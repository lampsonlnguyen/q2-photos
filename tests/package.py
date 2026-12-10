"""Assert canonical package names, manifest, helper locations and protocol IDs."""
from pathlib import Path
from zipfile import ZipFile
with ZipFile("dist/q2-photos.zip") as z:
    names=set(z.namelist())
    required={".photos/"+name for name in ("q2-photos","q2app","run","webp-decode","heif-first","icon.png","icon-40.png","pane.png")}
    assert required <= names,required-names
    assert all(n.startswith(".photos/") for n in names),names
    assert not any("qphotos" in n for n in names),names
    manifest=z.read(".photos/q2app").decode().splitlines()
    assert "name=Photos" in manifest and "row=library" in manifest
    assert "game=1" not in manifest
    run=z.read(".photos/run")
    assert b'q2-photos.bin' in run and b'q2-qphotos' not in run
    binary=z.read(".photos/q2-photos")
    for s in (b"/tmp/q2-photos.input.sock",b"/tmp/q2-photos.browse.sock",b"/mnt/mmc/.photos/heif-first",b"/mnt/mmc/.photos/webp-decode",b"/mnt/mmc/.photos/library-v1.bin",b"/mnt/mmc/.photos/thumbs-v2.bin"):
        assert s in binary,s
print("Canonical Photos card package, launcher, manifest, sockets and paths passed.")
