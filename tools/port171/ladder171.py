"""p171 diagnostic ladder (7 Dec 2026, exp3 on hardware: black display + clicks, no log line): numbered images that add
one layer of the full build at a time, so the maintainer finds the first step that fails in one session.

  python3 tools/port171/ladder171.py --full FULL_DIR --k16 K16_DIR --out DIR

  L1  stock 1.7.1 + Playground colours + label (= exp1 kind; no code of ours)
  L2  + plugin cut (1010 plugin system switched off; no code of ours)
  L3  + the dead plugin pieces zeroed (nothing placed there; no code of ours)
  L4  + the audio-core layer (m7core171 --full: M7 RAM reservation = heap end 24040000 + overflow heap (exp3 fix),
        M7 reset init, MPU region 15, SDRAM pool shift, loader entry, hook veneers) = build171 stage base
  L5  + the K16 M4 layer (build171 --stage k16; not fully usable alone - boot check only)
  L6  the full image (build171 --stage ui = FULL_DIR, exp3b) WITHOUT the SD Playground folder
  L7  the same image WITH the SD Playground folder (ext.bin, ext_ovl.bin, m7core.bin)
Every image: build171 checks (hash guards, exact reversal to stock, bounds, nothing in 080E0000..080F8E7C).
GPL-3.0-or-later."""
import argparse,hashlib,json,sys
from pathlib import Path
H=Path(__file__).resolve().parent;sys.path.insert(0,str(H))
import core171,build171,layout171
sha=lambda b:hashlib.sha256(b).hexdigest()
def main():
 ap=argparse.ArgumentParser();ap.add_argument('--stock',default=layout171.STOCK171);ap.add_argument('--full',type=Path,required=True)
 ap.add_argument('--k16',type=Path,required=True);ap.add_argument('--out',type=Path,required=True);a=ap.parse_args()
 stock=open(a.stock,'rb').read();a.out.mkdir(parents=True,exist_ok=True);res={}
 def save(n,img,writes,label):
  build171.check(stock,img,writes)
  assert label.encode() in img
  d=a.out/n;d.mkdir(exist_ok=True);(d/'bento1.bin').write_bytes(img)
  (d/'MANIFEST.json').write_text(json.dumps(dict(label=label,sha256=sha(img),bytes=len(img),writes=writes),indent=1)+'\n')
  res[n]=(label,sha(img),len(img),len(writes))
 L='Playground p171 L%d'
 img,w=core171.build(stock,L%1,plugin_cut=False);save('L1',img,w,L%1)
 img,w=core171.build(stock,L%2,plugin_cut=True);save('L2',img,w,L%2)
 img,w,_=build171.build_base(stock,L%3,m7core=False);save('L3',img,w,L%3)
 img,w,_=build171.build_base(stock,L%4);save('L4',img,w,L%4)
 for n,src in (('L5',a.k16),('L6',a.full)):
  m=json.loads((src/'BUILD171_MANIFEST.json').read_text());img=(src/'bento1.bin').read_bytes()
  assert sha(img)==m['sha256'];save(n,img,m['writes'],m['label'])
 (a.out/'LADDER.json').write_text(json.dumps(res,indent=1)+'\n')
 for n,(lab,h,b,nw) in res.items():print(n,lab,h,b,nw)
if __name__=='__main__':main()
