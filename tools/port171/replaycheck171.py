"""Package 4 (port 1.7.1): check every displaced-instruction replay of our M4 adapters against the 1.7.1 code.

  python3 tools/port171/replaycheck171.py IMAGE [--stock S171] --manifest BUILD171_MANIFEST.json [-v]

Every write in native M4 code (08100000..stock end) whose new first instruction branches into our code is checked:

b.w adapters: follow the target (300 instructions, linear) to the return into the native function: a `b.w X`, a
  `movw/movt rN, X|1` (+ `bx rN`) or a literal X|1 loaded from the pool, with SITE < X <= SITE+64 (nearest X wins).
  The native instructions SITE..X must be replayed by the adapter: directly before a `b.w X` return, otherwise as a
  contiguous run anywhere in the adapter (K16 style `push {r0,lr}; ldr r0,=X; ... pop {r0,pc}`). Same mnemonic and
  operands; PC-relative operands compared by loaded value/target; `cmp ..; bCC T` replayed as `cmp ..; bNCC L; b.w T`
  (L = the return branch) counts as the same code. An adapter with no such return replaces the native function
  ('replaces', information only).
bl adapters: a displaced native `bl N` must still be reachable from the adapter (direct bl/b/b.w N or the literal N|1
  in the adapter or in a function of ours it calls, depth 2), unless DROPS_CALL names the site with a reason; a
  displaced non-call instruction must appear in the adapter's first 200 instructions.
Mismatches and missing calls exit 1. GPL-3.0-or-later."""
import argparse,json,re,struct,sys,capstone
B=0x08040000
INV={'eq':'ne','ne':'eq','hi':'ls','ls':'hi','hs':'lo','lo':'hs','cs':'cc','cc':'cs','ge':'lt','lt':'ge','gt':'le','le':'gt',
     'mi':'pl','pl':'mi','vs':'vc','vc':'vs'}
# b.w adapters whose return/replay was checked by hand (session 9; the tool cannot see them)
REVIEWED={0x08101584:'LTDC error counter replaces the whole 3-instruction native function (movs r3,#0; str r3,[r0,#0xa4]; bx lr): adapter 081DA860 stores 0 to +0xA4 and returns itself',
 0x0813F8CC:'L3: the native instruction is `bx lr` (empty function); the adapter calls the L3 hook and ends in bx lr',
 0x08171A50:'K13 draw filter: native `ldrb r3,[r1]; cbnz r3,+6; bx lr`, trampoline 081CF320 `ldrb r3,[r1]; cbz r3,L; b.w 08171A56; L: bx lr` (same)',
 0x08164770:'EU10/T2 selected-step query: adapter 081CF768 (EU10) falls back to K16 step_selected (holdstep.c), which replaces the native leaf (scan of the 32-word selection array, 1.7.1 +0x11460 = translated K16 constant since session 9)',
 0x0818BA34:'K13 draw filter: native `ldrb r3,[r1]; cbnz r3,+6; bx lr`, trampoline 081CF340 `ldrb r3,[r1]; cbz r3,L; b.w 0818BA3A; L: bx lr` (same)'}
# bl adapters that intentionally do not call the displaced native function (reviewed by hand, reason)
DROPS_CALL={0x081682AC:'A1 synth page keys: native bl 081959EC is the memcpy of the 0xB0-byte key table; analog_page_keys (kick_ui.c) copies it itself',
 0x0816838E:'A1 synth page keys (Wavetable/Analog): same memcpy, copied by analog_page_keys'}
md=capstone.Cs(capstone.CS_ARCH_ARM,capstone.CS_MODE_THUMB|capstone.CS_MODE_MCLASS);md.detail=False
def dis(img,a,n):
 o=a-B
 if o<0 or o>=len(img):return []
 return list(md.disasm(img[o:o+n*4+4],a))[:n]
def lit(img,i):
 m=re.search(r'\[pc, #(0x[0-9a-f]+|\d+)\]',i.op_str)
 if not m:return None
 a=((i.address+4)&~3)+int(m[1],0)
 return struct.unpack_from('<I',img,a-B)[0] if 0<=a-B<=len(img)-4 else None
def norm(img,i):
 op=i.op_str;v=lit(img,i)
 if v is not None:op=re.sub(r'\[pc, #[^\]]+\]','=%x'%v,op)
 return i.mnemonic.replace('.w',''),op
def tgt(i):
 try:return int(i.op_str[1:],16) if i.op_str.startswith('#') else None
 except ValueError:return None
def same(img,st,u,v):
 if u.mnemonic.replace('.w','').split('.')[0]!=v.mnemonic.replace('.w','').split('.')[0]:return False
 if u.mnemonic[:1]=='b' and tgt(u) is not None and tgt(v) is not None:return tgt(u)==tgt(v)
 return norm(img,u)==norm(st,v)
def returns(img,seq,s,end):
 """[(index, X)] of every return into s < X <= s+64 found in seq."""
 out=[];mw={}
 for k,i in enumerate(seq):
  t=tgt(i)
  if i.mnemonic in('b','b.w') and t and s<t<=s+64:out.append((k,t))
  if i.mnemonic in('movw','movt'):
   r,v=i.op_str.split(', #');v=int(v,0);mw[r]=(mw.get(r,0)&0xffff)|(v<<16) if i.mnemonic=='movt' else v
   if i.mnemonic=='movt' and s<(mw[r]&~1)<=s+64 and mw[r]&1:out.append((k,mw[r]&~1))
  v=lit(img,i)
  if v and v&1 and s<(v&~1)<=s+64:out.append((k,v&~1))
 return out
def blocks(img,start,end,limit=400):
 """Linear runs of our code reachable from start: a run ends at an unconditional b/b.w, bx, pop {..pc} or ldr pc; every
 branch target in our code (conditional or not, not bl) starts another run. Bounded by `limit` instructions in all."""
 todo=[start];seen=set();out=[];total=0
 while todo and total<limit:
  a=todo.pop(0)
  if a in seen or a<end or a>=0x081E0000:continue
  seen.add(a);run=[]
  for i in dis(img,a,120):
   run.append(i);total+=1;tt=tgt(i)
   if tt is not None and i.mnemonic.split('.')[0] in ('b','cbz','cbnz') or i.mnemonic.startswith('b') and tt is not None and i.mnemonic not in('bl','blx','bic','bics','bfi','bfc'):
    if tt is not None and tt>=end:todo.append(tt)
   if i.mnemonic in('b','b.w','bx') or (i.mnemonic.startswith('pop') and 'pc' in i.op_str) or (i.mnemonic.startswith('ldr') and i.op_str.startswith('pc')):break
  out.append(run)
 return out
def reach(img,start,end,depth=2,n=200,seen=None):
 """Branch targets and literal words of the code at start and of our functions it calls (depth)."""
 seen=set() if seen is None else seen
 if start in seen:return set()
 seen.add(start);refs=set()
 for i in dis(img,start,n):
  t=tgt(i)
  if t is not None and i.mnemonic in('bl','b','b.w','blx'):
   refs.add(t)
   if t>=end and depth and i.mnemonic in('bl','b.w'):refs|=reach(img,t,end,depth-1,n,seen)
  v=lit(img,i)
  if v is not None:
   refs.add(v&~1)
   if v&1 and v>=end and v<0x081E0000 and depth:refs|=reach(img,v&~1,end,depth-1,n,seen)
  if i.mnemonic in('movw','movt'):pass
 return refs
def main():
 ap=argparse.ArgumentParser();ap.add_argument('image');ap.add_argument('--stock',default='fw171/bento1.bin')
 ap.add_argument('--manifest',required=True);ap.add_argument('-v',action='store_true')
 a=ap.parse_args();img=open(a.image,'rb').read();st=open(a.stock,'rb').read();end=B+len(st)
 global LIN
 sk=capstone.Cs(capstone.CS_ARCH_ARM,capstone.CS_MODE_THUMB|capstone.CS_MODE_MCLASS);sk.skipdata=True
 LIN=[i for lo,hi in((end,B+len(img)),(0x080F8E90,0x08100000),(0x080D82F0,0x080E0000)) if hi>lo for i in sk.disasm(img[lo-B:hi-B],lo)]
 sites=[(w['address'],w['size'],w['reason']) for w in json.load(open(a.manifest))['writes'] if 0x08100000<=w['address']<end and w['original_hex']]
 n=dict(reviewed=0,tramp=0,ok=0,contig=0,bad=0,replaces=0,bl_ok=0,bl_bad=0,bl_drop=0,bl_disp=0);out=[]
 def bad(s,msg,nat,rep):
  out.append('MISMATCH %08X %s'%(s,msg));out.append('   native: '+'; '.join('%s %s'%(i.mnemonic,i.op_str) for i in nat))
  out.append('   replay: '+'; '.join('%s %s'%(i.mnemonic,i.op_str) for i in rep))
 for s,size,why in sites:
  ins=dis(img,s,1)
  if not ins:continue
  t=tgt(ins[0])
  if t is None or t<end:continue
  if ins[0].mnemonic=='b.w':
   rs=[];seq=None;runs=blocks(img,t,end);tails={r[-1].address+r[-1].size:r for r in runs if r}
   for blk in runs:
    if blk and blk[0].address in tails and tails[blk[0].address] is not blk:blk=tails[blk[0].address]+blk   # fall-through context
    r=returns(img,blk,s,end)
    if r:
     x0=min(x for _,x in r)
     if not rs or x0<min(x for _,x in rs):rs=r;seq=blk
   if not rs and s in REVIEWED:n['reviewed']+=1;continue
   if not rs:
    # a trampoline elsewhere in our code (C calls a naked `push ..; ldr pc,=X` or `..; b.w X`): replay directly before it
    hit=None
    for k,i in enumerate(LIN):
     X=tgt(i) if i.mnemonic in('b','b.w') else ((lit(img,i) or 0)&~1 if i.mnemonic.startswith('ldr') and i.op_str.startswith('pc') else None)
     if X and s<X<=s+64:
      nat=[];p=s
      while p<X:
       q=dis(st,p,1)[0];nat.append(q);p+=q.size
      rep=LIN[k-len(nat):k]
      if len(rep)==len(nat) and all(same(img,st,u,v) for u,v in zip(rep,nat)):hit=i.address;break
    if hit:n['tramp']+=1;a.v and out.append('trampoline %08X back through %08X'%(s,hit));continue
   if not rs:n['replaces']+=1;a.v and out.append('replaces %08X (%s)'%(s,why[:60]));continue
   x=min(x for _,x in rs);nat=[];p=s
   while p<x:
    i=dis(st,p,1)[0];nat.append(i);p+=i.size
   direct=[k for k,xx in rs if xx==x and seq[k].mnemonic in('b','b.w')]
   ok=False
   for k in direct:
    rep=seq[k-len(nat):k]
    if len(rep)==len(nat) and all(same(img,st,u,v) for u,v in zip(rep,nat)):ok=True;break
    last=nat[-1];c=last.mnemonic[1:].split('.')[0]
    if last.mnemonic[:1]=='b' and c in INV and k>=len(nat)+1:
     r2=seq[k-len(nat)-1:k]
     if (r2[-2].mnemonic.split('.')[0]=='b'+INV[c] and tgt(r2[-2])==seq[k].address and r2[-1].mnemonic=='b.w' and tgt(r2[-1])==tgt(last)
         and all(same(img,st,u,v) for u,v in zip(r2[:-2],nat[:-1]))):ok=True;break
   if ok:n['ok']+=1;continue
   if not direct and any(all(same(img,st,seq[j+q],nat[q]) for q in range(len(nat))) for j in range(len(seq)-len(nat)+1)):
    n['contig']+=1;continue
   n['bad']+=1;k=direct[0] if direct else rs[0][0];bad(s,'-> %08X back %08X (%s)'%(t,x,why[:70]),nat,seq[max(0,k-len(nat)):k])
  elif ins[0].mnemonic=='bl':
   o=dis(st,s,1)[0]
   if o.mnemonic=='bl':
    N=tgt(o)
    if N in reach(img,t,end):n['bl_ok']+=1;continue
    if s in DROPS_CALL:n['bl_drop']+=1;continue
    n['bl_bad']+=1;out.append('MISSING CALL %08X: native bl %08X not reached from adapter %08X (%s)'%(s,N,t,why[:70]))
   else:
    seq=dis(img,t,200)
    if any(same(img,st,i,o) for i in seq):n['bl_disp']+=1;continue
    n['bl_bad']+=1;out.append('MISSING REPLAY %08X: displaced `%s %s` not in adapter %08X (%s)'%(s,o.mnemonic,o.op_str,t,why[:70]))
 print('\n'.join(out))
 print('b.w replays ok %(ok)d (+%(contig)d contiguous, +%(tramp)d through a trampoline, +%(reviewed)d reviewed by hand), mismatches %(bad)d, replacing adapters %(replaces)d; bl adapters: call kept %(bl_ok)d, '
       'displaced instruction replayed %(bl_disp)d, intentional drops %(bl_drop)d, missing %(bl_bad)d'%n)
 sys.exit(1 if n['bad'] or n['bl_bad'] else 0)
if __name__=='__main__':main()
