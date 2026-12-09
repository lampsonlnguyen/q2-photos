"""Build-time reuse of pinned Q2 Toolbox bitmap faces. No device dependency.
Quantize alpha to 4 bits; retain original metrics and verify Git blob hashes."""
import hashlib,pathlib,urllib.request
PIN="bc9fa571a315cf42ff2a422abd2ed639e58ac1c1"
BASE="https://raw.githubusercontent.com/lampsonlnguyen/q2-toolbox/"+PIN+"/"
ASSETS={
 "fonts/sans17.bin":"195daddc4bb03d3af2a1c10437072c302e6f495a",
 "fonts/sans14.bin":"53f738946831bab7682f36125aa8b71139bb3731",
 "fonts/bold18.bin":"8b2e346819378a7dce2c7878452abeb5ffc6d7c9",
 "fonts/classic19.bin":"2dc13a5401b06fe6d2e755fd7a9b2ffd0c1e9fe3",
 "fonts/classic15.bin":"0fb7a56c64d8a416932747b9092b1eb4ce98c9e3",
 "tools/GUST-FONT-LICENSE.txt":"60b55002ee60701a43c2523112770b400a2f0c55",
 "tools/LIBERATION-LICENSE.txt":"aba73e8a403084a93a245ca00e4a0db007886e0a",
}
build=pathlib.Path("build");build.mkdir(exist_ok=True)
cache=build/"q2-faces";cache.mkdir(exist_ok=True)
def asset(path):
 p=cache/pathlib.Path(path).name
 if not p.exists():
  with urllib.request.urlopen(BASE+path,timeout=30) as f: data=f.read(100000)
  p.write_bytes(data)
 data=p.read_bytes()
 assert hashlib.sha1(("blob %d\0"%len(data)).encode()+data).hexdigest()==ASSETS[path],path
 return data
def array(f,name,values,ctype="unsigned char"):
 f.write("static const "+ctype+" "+name+"[]={\n")
 for i in range(0,len(values),24):f.write(",".join(map(str,values[i:i+24]))+",\n")
 f.write("};\n")
with (build/"q2-faces.h").open("w") as f:
 f.write("/* Theme faces from pinned Toolbox; see packaged licenses. */\n")
 f.write("typedef struct {int h;const unsigned char *adv,*alpha;const unsigned int *off;} QFace;\n")
 for path in ASSETS:
  b=asset(path)
  if not path.endswith(".bin"):continue
  name=pathlib.Path(path).stem;h=b[0];adv=b[1:193];pixels=b[193:]
  assert len(adv)==192 and sum((a+2)*h for a in adv)==len(pixels)
  off=[];n=0
  for a in adv:off.append(n);n+=(a+2)*h
  p=[(x+8)//17 for x in pixels]
  if len(p)%2:p.append(0)
  array(f,name+"_adv",adv);array(f,name+"_off",off,"unsigned int")
  array(f,name+"_alpha",[p[i]|p[i+1]<<4 for i in range(0,len(p),2)])
  f.write("static const QFace "+name+"={"+str(h)+","+name+"_adv,"+name+"_alpha,"+name+"_off};\n")
