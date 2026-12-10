"""Build the normal-card test package from the already built official ZIP.

Only the main binary and launcher differ; codec helpers, assets, licenses and
manifest are shared byte-for-byte. Preserve Unix ZIP permissions.
"""
from pathlib import Path
from zipfile import ZipFile
from copy import copy

source=Path("dist/q2-photos.zip")
target=Path("dist/qphotos-testing.zip")
temp=target.with_suffix(".tmp")
with ZipFile(source) as src, ZipFile(temp,"w") as dst:
    for item in src.infolist():
        assert item.filename.startswith(".photos/"),item.filename
        info=copy(item)
        info.filename=info.filename.replace(".photos/",".qphotos/",1)
        data=src.read(item)
        if item.filename==".photos/q2-photos":
            info.filename=".qphotos/q2-qphotos"
            data=Path("build/q2-qphotos").read_bytes()
        elif item.filename==".photos/run":
            data=data.replace(b"q2-photos",b"q2-qphotos")
        dst.writestr(info,data)
temp.replace(target)
