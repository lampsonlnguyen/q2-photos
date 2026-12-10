"""Real camera HEIC compatibility report using the shipped MIPS helper.
Downloads pinned public Ente fixtures only on the CI runner, never on device.
Host QEMU elapsed time/RSS are not actual-device metrics.
"""
import hashlib,json,os,pathlib,subprocess,tempfile,time,urllib.request
root=pathlib.Path.cwd()
sysroot=pathlib.Path(os.environ.get("Q2_SYSROOT",str(pathlib.Path.home()/".cache/q2/sysroot")))
base="https://raw.githubusercontent.com/ente/test-fixtures/e2b65015d855aaee98e3d66be74dfcd681c38c05/media/heic/v1/"
outdir=root/"build/heic-report";outdir.mkdir(parents=True,exist_ok=True)
qemu=["qemu-mipsel","-cpu","P5600","-L",str(sysroot),str(root/"dist/.photos/heif-first")]
report=[]
def download(name):
    with urllib.request.urlopen(base+name,timeout=45) as f:
        return f.read(12*1024*1024+1)
manifest=json.loads(download("manifest.json"))
with tempfile.TemporaryDirectory() as tmp:
    tmp=pathlib.Path(tmp)
    for entry in manifest["files"]:
        path=tmp/pathlib.Path(entry["path"]).name
        row={"file":path.name,"tags":entry["coverage_tags"]}
        try:
            data=download(entry["path"])
            assert len(data)==entry["size"] and hashlib.sha256(data).hexdigest()==entry["sha256"]
            path.write_bytes(data)
            del data
            for width,height in [(88,76),(375,320)]:
                out=tmp/"out.rgb"
                if out.exists():out.unlink()
                start=time.monotonic()
                try:
                    p=subprocess.run(qemu+[str(path),str(out),str(width),str(height)],capture_output=True,text=True,timeout=120)
                    valid=p.returncode==0 and out.exists() and out.stat().st_size==width*height*3 and any(out.read_bytes())
                    row[f"{width}x{height}"]={"ok":valid,"seconds_qemu":round(time.monotonic()-start,2),"error":p.stderr.strip()[-300:] if not valid else ""}
                except subprocess.TimeoutExpired:
                    row[f"{width}x{height}"]={"ok":False,"error":"QEMU timeout"}
        except Exception as e:
            row["fixture_error"]=str(e)
        report.append(row)
        path.unlink(missing_ok=True)
        print(json.dumps(row),flush=True)
        (outdir/"camera-fixtures.json").write_text(json.dumps(report,indent=2)+"\n")
print("Camera compatibility report:",sum(x.get("375x320",{}).get("ok",False) for x in report),"/",len(report),"full-screen fixtures decoded")
