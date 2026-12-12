"""Package 3: evidence for every native address an M7 module source uses on 1.7.1 (the translated tree vs the 1.6.1 source).
  python3 tools/port171/m7natives171.py --tree DIR [--json OUT] [FILE ...]   (default: the M7 sources of m7core/modules.py)
Pairs the 8-digit hex tokens of the source (1.6.1 addresses) and of the translated file (make_tree171.py) by position and
classifies each pair:
  code   flash, both an instruction stream: n of 40 instructions identical (branch / pc-relative targets masked) -> 'same'
         at >= 36, else 'REVIEW'
  data   flash, not code-like at either address: the 64 bytes there identical modulo words that are flash pointers
         -> 'same' or 'REVIEW'
  ours   inside the 1.6.1 Playground caves (080CF000..080E0000): our own code at a fixed address -> 'OURS' (must become a
         symbol inside m7core.bin, never a flash address on 1.7.1)
  ram    RAM / peripheral / constant: listed with the translation; stock RAM (2400xxxx..2403FFFF, 30000000..) -> 'RAM-CHECK'
         when the value changed, ours (24040000..2404AA88) -> 'ours-ram'
GPL-3.0-or-later."""
import argparse,json,re,sys,struct
from pathlib import Path
import capstone
H=Path(__file__).resolve().parent;ROOT=H.parents[1];B=0x08040000
O=open('stock/bento1.bin','rb').read();N=open('fw171/bento1.bin','rb').read()
md=capstone.Cs(capstone.CS_ARCH_ARM,capstone.CS_MODE_THUMB|capstone.CS_MODE_MCLASS)
TOK=re.compile(r'0x([0-9a-fA-F]{8})')
def ins(img,a,k=40):
 r=[]
 for i in md.disasm(img[a-B:a-B+k*4+8],a):
  op=i.op_str
  if i.mnemonic.startswith(('b','cb')) or 'pc' in op:op=re.sub(r'#0x[0-9a-f]+','#X',op)
  r.append((i.mnemonic,op))
  if len(r)>=k:break
 return r
def code_score(a,b):
 x=ins(O,a&~1);y=ins(N,b&~1);return sum(p==q for p,q in zip(x,y)),len(x)
def data_same(a,b):
 x=O[a-B:a-B+64];y=N[b-B:b-B+64]
 if len(x)<64 or len(y)<64:return False
 for i in range(0,64,4):
  u,v=struct.unpack_from('<I',x,i)[0],struct.unpack_from('<I',y,i)[0]
  if u!=v and not (0x08040000<=u<0x08200000 and 0x08040000<=v<0x08200000):return False
 return True
def classify(a,b):
 if 0x080cf000<=a<0x080e0000:return 'OURS',''
 if 0x08040000<=a<0x08200000:
  s,n=code_score(a,b)
  if n>=20 and s>=36:return 'same','code %d/%d'%(s,n)
  if data_same(a,b):return 'same','data 64 B'
  return 'REVIEW','code %d/%d'%(s,n)
 if 0x24040000<=a<0x2404aa88:return 'ours-ram',''
 if (0x20000000<=a<0x24040000 or 0x30000000<=a<0x30048000) and a!=b:return 'RAM-CHECK',''
 return 'const',''
def pairs(src,dst):
 x=TOK.findall(src.read_text(errors='replace'));y=TOK.findall(dst.read_text(errors='replace'))
 assert len(x)==len(y),('token count differs',src,len(x),len(y))
 return [(int(p,16),int(q,16)) for p,q in zip(x,y)]
def run(tree,files):
 out={};tree=Path(tree)
 for f in files:
  rel=Path(f).resolve().relative_to(tree.resolve()) if str(Path(f).resolve()).startswith(str(tree.resolve())) else Path(f)
  src=ROOT/rel;dst=tree/rel
  if not src.exists():continue
  seen={}
  for a,b in pairs(src,dst):
   if (a,b) in seen:continue
   seen[(a,b)]=classify(a,b)
  out[str(rel)]=[dict(old='%08x'%a,new='%08x'%b,verdict=v,why=w) for (a,b),(v,w) in sorted(seen.items())]
 return out
if __name__=='__main__':
 p=argparse.ArgumentParser();p.add_argument('--tree',required=True);p.add_argument('--json');p.add_argument('files',nargs='*')
 a=p.parse_args()
 if not a.files:
  sys.path.insert(0,str(H/'m7core'));import modules
  a.files=[str(x) for x in modules.resolve(list(modules.MODULES),a.tree)[0] if a.tree in str(x)]
 r=run(a.tree,a.files)
 for f,l in r.items():
  bad=[e for e in l if e['verdict'] not in ('same','const','ours-ram')]
  print('%-55s %3d tokens, %d to look at'%(f,len(l),len(bad)))
  for e in bad:print('   %s -> %s  %-9s %s'%(e['old'],e['new'],e['verdict'],e['why']))
 if a.json:Path(a.json).write_text(json.dumps(r,indent=1))
