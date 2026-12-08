"""Package 3 (port 1.7.1): native OBJECT OFFSETS used by our M7 modules, checked against 1.7.1.

m7natives171.py checks every native ADDRESS of the M7 sources; this tool checks the struct offsets (seq +0x86C0, kick voice
+0x5DC, router +0x508, ...) that our code reads/writes on native objects.

  python3 tools/port171/m7offsets171.py --tree DIR [--json OUT] [-v]

Method (all automatic, no hand-picked answers):
 1. Inventory: every `W/B/H/FLOAT(obj, off)` and `obj+0xNN` in the M7 module sources (m7core/modules.py, translated tree)
    plus the offsets inside the site adapters (m7core/sites171.py bodies: `[rX,#off]`).
 2. Anchor function pairs 1.6.1 -> 1.7.1: (a) every hook site of sites171.py (1.6.1 address from its note, 1.7.1 site),
    (b) every M7 code address of the composed address profile (profile171.json, flash, agree/high) that our sources use,
    (c) EXTRA below (functions that own an object but are not a hook site, with the evidence of how they were paired).
    The enclosing functions (push {...,lr} start, up to the next one, max 4 KB) are aligned instruction by instruction
    with difflib on a register- and immediate-masked form (mnemonic + operand shape).
 3. Every aligned memory access / add-immediate gives an (old offset -> new offset) observation with both addresses.
 4. Verdict per inventory offset: 'same' (observed, never changed), 'CHANGED' (an aligned native access moved: lists the
    new offsets and addresses), 'mixed' (both, needs a look: small offsets are shared by many objects), 'unseen' (no
    native access in any anchor - needs a manual anchor or is our own struct).
Results: docs/port-1.7.1/M7CORE.md section 5 item 2 (session 7: 0 changed, 19 hand-checked in MANUAL). Exit 1 on any open finding. GPL-3.0-or-later."""
import argparse,difflib,json,re,sys
from collections import defaultdict
from pathlib import Path
import capstone
H=Path(__file__).resolve().parent;ROOT=H.parents[1];B=0x08040000
O=open('stock/bento1.bin','rb').read();N=open('fw171/bento1.bin','rb').read()
PROFILE=Path('work/p171/profile171.json')
M7END_O,M7END_N=0x080AF000,0x080B6000          # end of M7 code (1.6.1 .data copy source 080A5F9C.., 1.7.1 080ADFBC..)
md=capstone.Cs(capstone.CS_ARCH_ARM,capstone.CS_MODE_THUMB|capstone.CS_MODE_MCLASS)
SRC=['eu4_work/integration/arp_audio.cpp','eu4_work/integration/live_audio.cpp','eu4_work/integration/melodic_lock_audio.cpp',
     'eu4_work/integration/melodic_send_audio.cpp','eu4_work/integration/ratchet_audio.cpp','eu4_work/integration/seqfx_audio.cpp',
     'eu4_work/integration/fx_audio.cpp','k16_work/bento_controls/conditions.c','k16_work/bento_controls/plock.c',
     'k16_work/bento_controls/step_lock_audio.c','eu4_work/drums/kick.cpp',
     '@m7core/mods/k16glue.c','@../m7ext/filters.c']     # '@' = worktree tools/port171 relative (not translated sources)
# (c) extra anchor pairs: (1.6.1, 1.7.1, why)
EXTRA=[(0x08091820,0x080957C0,'K7 kick render entry (sites171 kick_render note: 60/60, both callers same)'),
       (0x0809FD80,0x080A5F60,'parameter evaluator entry (sites171 evaluator note: 40/40)'),
       (0x0807B000,0x0807D7C0,'P14 per-voice context bind callee (30/30)'),
       (0x0807E020,0x080807A0,'P14 capture callee (30/30)')]
def _vt(img,vt,slot):
 import struct;return struct.unpack_from('<I',img,vt+4*slot-B)[0]&~1
# vtables paired in sites171 (A1 notes: all slots map): every slot function is an anchor
VTABLES=[(0x080AC798,0x080B5458,22,'Wavetable voice vtable'),(0x080AC3E4,0x080B50A4,8,'WT oscillator vtable')]
# object classes: which 1.6.1 native code owns the objects a source variable points to (where its offsets must be checked)
RANGES={'seq':[(0x0805F000,0x08068000)],                                    # sequencer / note renderer (seq +0x86C0, clip, event)
        'drum':[(0x0808E000,0x08096000),(0x0809B000,0x0809D000),(0x0809FD80,0x080A0400)],   # drum voices, step locks, evaluator
        'synth':[(0x08073000,0x08082000),(0x0809D000,0x080A0400)],          # generic synth voices / router / P14 region
        'mixer':[(0x0809FD80,0x080A1000)],                                 # mixer strip render (TF2 caller)
        'filt':[(0x08040000,0x08060000),(0x0809D000,0x080A0400)],         # sampler/synth filter objects (m7ext hook 1 callers)
        'any':[(B,M7END_O)]}
FILECLASS={'k16glue.c':'drum','filters.c':'any','kick.cpp':'drum','step_lock_audio.c':'drum','plock.c':'drum','conditions.c':'seq','live_audio.cpp':'seq',
           'ratchet_audio.cpp':'seq','arp_audio.cpp':'seq','seqfx_audio.cpp':'seq','melodic_lock_audio.cpp':'synth',
           'melodic_send_audio.cpp':'synth','fx_audio.cpp':'mixer'}
VARCLASS={('kick.cpp','osc'):'synth',('filters.c','o'):'filt',('filters.c','inst'):'filt',('ratchet_audio.cpp','root'):'drum',('step_lock_audio.c','seq'):'seq',('step_lock_audio.c','prior'):'seq',
          ('plock.c','seq'):'seq',('plock.c','sequence'):'seq',('melodic_lock_audio.cpp','seq'):'seq'}
OWN={'c','r','d','temp','sub','ramp','kt','x','S','K'}   # our own structs / locals (no native layout): reported, not judged
# registers of site adapters that hold OUR structures (not native layout)
OWNREG={('play_bank','r8'),('pad_input','r8'),('evaluate','r1')}
# hand-checked verdicts (session 7) for what the automatic pairing cannot see or judges 'mixed'; evidence = 1.6.x vs 1.7.1
MANUAL={
 '0x3/drum':'same: L3 lock tag bytes 1..3 of the native 0x12 note record (our encoding, written by our M4 code); record copied whole by enqueue 08085840 (= 1.6.1 08082220, 24-byte ldm/stm identical)',
 '0x16/drum':'same: mod-route record halfwords +0x0C..+0x16 (24-byte producer record, enqueue identical; +0x14 observed same)',
 '0x12/seq':'same: event velocity, 1.6.1 0806203E `ldrh r1,[r0,#0x12]` == 1.7.1 080642DE in an identical 9-instruction context',
 '0x4/mixer':'same: audio buffer object: frames getter 080A7AC0 (+4, fallback +0) identical to 1.6.1 080A2500; buffer init 080A6680 = 1.6.1 080A04A0 (6 words +0..+0x14)',
 '0x8/mixer':'same: see 0x4/mixer (buffer init identical)','0x10/mixer':'same: see 0x4/mixer','0x11/mixer':'same: see 0x4/mixer (flag byte in the +0x10 word)',
 '0x18/mixer':'same: strip loop 1.7.1 080A6A28 `add.w r5,r7,#0x18` / stride 0x108 / count +0x860 == 1.6.1 080A0868 (M7CORE.md TF2)',
 '0x50/synth':'same: P15 mix call 1.7.1 080A670E `add.w r0,r5,#0x50` / 080A671A `#0x80` == 1.6.1 080A052E/080A053A',
 '0x5c4/synth':'same: generic voice constructor field set 0x4A8..0x734 identical (1.6.1 08068A00.., 1.7.1 0806B000.., stores only reordered), incl. 0x5C4/0x60C/0x69C/0x6E4',
 '0x60c/synth':'same: see 0x5c4/synth','0x69c/synth':'same: see 0x5c4/synth','0x6e4/synth':'same: see 0x5c4/synth',
 '0x5dc/drum':'same: 1.6.1 0808F2EC/080955BE `str [r4,#0x5dc]` == 1.7.1 08093244/0809955E (same context); LFO1 +0x5D8 observed same',
 '0x88/filt':'same: sampler filter process 1.7.1 08085140 reads +0x88/+0x8C/+0x90 exactly as 1.6.8 08082400 (the 0x90 observations are another object)',
 '0x38/any':'same: arp adapter reads byte (engine+8)+0x38 = engine+0x40 running flag; 1.7.1 MIDI realtime handler 0805CCC0 `ldrb r2,[r0,#0x40]` + `add r0,r3,#8` == 1.6.1 0805B100 (the 0x8D8 observation is a misalignment)',
 '0x40/any':'same: transport (input +0x8D0) running flag byte +0x40, see 0x38/any',
 '0x180/any':'same: producer queue read index +0x2180: 1.7.1 08085D12 `add.w r6,r4,#0x2180` == 1.6.1 080826F2',
 '0x1a0/any':'same: producer queue write index +0x21A0: enqueue 08085840 == 1.6.1 08082220',
 '0x410/any':'already 1.7.1: modifier mask input+0x2410 (session 6, sites171 play_bank note; 1.6.1 +0x1338)',
 '0x8d0/any':'already 1.7.1: transport pointer input+0x8D0 (1.6.1 +0x8C8; 19/19 stock loads moved)',
}
def klass(u):
 f,_,rest=u.partition(':');var=rest.split(' ',1)[1].rstrip('+') if ' ' in rest else ''
 if f.startswith('sites171'):
  n,r=(u.split(' ')+['',''])[1:3];r=r.strip('[]')
  return ('own' if (n,r) in OWNREG else 'any'),var
 return VARCLASS.get((f,var),FILECLASS.get(f,'any')),var
def inr(a,c):return any(lo<=a<hi for lo,hi in RANGES[c])
REG=re.compile(r'\b(r\d+|sb|sl|fp|ip|sp|lr|pc|s\d+|d\d+|q\d+)\b')
MEM=re.compile(r'\[(\w+)(?:, #(-?0x[0-9a-f]+|-?\d+))?\]')
def fstart(img,a):
 for s in range(a&~1,max(B,(a&~1)-0x3000),-2):
  for i in md.disasm(img[s-B:s-B+4],s):
   if i.mnemonic in('push','push.w','stmdb') and 'lr' in i.op_str:return s
   break
 return None
def body(img,a,end):
 s=fstart(img,a)
 if s is None:return []
 r=[];first=True
 for i in md.disasm(img[s-B:min(s-B+0x1000,end-B)],s):
  if not first and i.mnemonic in('push','push.w') and 'lr' in i.op_str:break
  first=False;r.append(i)
 return r
def key(i):
 """masked form + extracted offset (None if no offset-like immediate)."""
 m=i.mnemonic;op=i.op_str;off=None
 mm=MEM.search(op)
 if mm and mm.group(1) in('sp','pc'):pass          # stack frame / literal: not an object field
 elif mm:
  off=int(mm.group(2),0) if mm.group(2) else 0
 elif m.split('.')[0] in('add','adds','addw','sub','subs','subw') and op.count('#')==1 and op.split(', ')[1:2]!=['sp'] and op.split(', ')[0]!='sp':
  try:off=int(op.split('#')[1],0)
  except ValueError:off=None
 if m.startswith(('b','cb')) or 'pc' in op:op=re.sub(r'#-?0x[0-9a-f]+','#X',op)
 op=REG.sub('R',op);op=re.sub(r'#-?(0x[0-9a-f]+|\d+)','#I',op)
 return (m,op),off
ADDI=re.compile(r'^(r\d+|sb|sl|fp|ip), (r\d+|sb|sl|fp|ip), #(0x[0-9a-f]+|\d+)$')
def eff(ins):
 """per instruction: list of offsets it applies to an object (direct immediate, or add-immediate + following access)."""
 out=[];base={}
 for i in ins:
  k,off=key(i);l=[off] if off is not None else []
  mm=MEM.search(i.op_str)
  if mm and mm.group(1) in base:
   l.append(base[mm.group(1)][0]+(int(mm.group(2),0) if mm.group(2) else 0))
  for r in list(base):
   base[r][1]-=1
   if base[r][1]<=0:del base[r]
  m=ADDI.match(i.op_str)
  if i.mnemonic.split('.')[0] in('add','addw') and m and int(m.group(3),0)>=0x100:base[m.group(1)]=[int(m.group(3),0),5]
  elif i.op_str.split(',')[0] in base:base.pop(i.op_str.split(',')[0],None)
  out.append(l)
 return out
def align(a,b):
 x=body(O,a,M7END_O);y=body(N,b,M7END_N)
 if not x or not y:return [],0,0
 kx=[key(i) for i in x];ky=[key(i) for i in y];ex=eff(x);ey=eff(y)
 sm=difflib.SequenceMatcher(None,[k for k,_ in kx],[k for k,_ in ky],autojunk=False)
 obs=[];eq=0
 for blk in sm.get_matching_blocks():
  for t in range(blk.size):
   eq+=1;p,q=blk.a+t,blk.b+t
   for u,v in zip(ex[p],ey[q]):obs.append((u,v,x[p].address,y[q].address,x[p].mnemonic+' '+x[p].op_str,y[q].mnemonic+' '+y[q].op_str))
 return obs,eq,max(len(x),len(y))
ACC=re.compile(r'\b(?:W|B|H|F|FLOAT)\(\(?([A-Za-z_][\w>.\-]*)\)?, *(0x[0-9a-fA-F]+|\d+)u?\)')
PLUS=re.compile(r'\b([a-z_]+)\)?\+(0x[0-9a-fA-F]{2,4})u?\b')
def inventory(tree):
 inv=defaultdict(set)
 for f in SRC:
  p=H/f[1:] if f.startswith('@') else tree/f
  for n,l in enumerate(p.read_text(errors='replace').splitlines(),1):
   if l.lstrip().startswith(('//','#define K','static_assert')):continue
   for m in ACC.finditer(l):inv[int(m.group(2),0)].add('%s:%d %s'%(Path(f).name,n,m.group(1)))
   for m in PLUS.finditer(l):inv[int(m.group(2),0)].add('%s:%d %s+'%(Path(f).name,n,m.group(1)))
 sys.path.insert(0,str(H/'m7core'));import sites171
 # the generated module text (= what is really assembled, incl. W21/W22/EVAL macros and the input.s rewrite)
 for fn in re.findall(r'void m7s_(\w+)\(void\)\{__asm__ volatile\("(.*?)\\n \.ltorg',sites171.gen_module(tree)):
  name,asm=fn
  for st in sites171.SITES:   # displaced stock instructions replayed verbatim are already 1.7.1 code (hash-guarded): skip
   if st['name']==name:
    for t in (st.get('old') or '').split(';')+(st.get('replay') or '').split(';'):
     t=t.strip()
     if t:asm=asm.replace(t,'')
  for m in re.finditer(r'\[(r\d+|sb|sl|fp|ip),\s*#(0x[0-9a-fA-F]+|\d+)\]',asm):
   inv[int(m.group(2),0)].add('sites171 %s [%s]'%(name,m.group(1)))
  for m in re.finditer(r'\badd(?:\.w|w)?\s+(r\d+|sb|sl|fp|ip),\s*(r\d+|sb|sl|fp|ip),\s*#(0x[0-9a-fA-F]+|\d+)',asm):
   if int(m.group(3),0)>=0x100:inv[int(m.group(3),0)].add('sites171 %s add %s'%(name,m.group(2)))
 return inv,sites171.SITES
def anchors(tree,sites):
 out=[]
 for s in sites:
  m=re.search(r'1\.6\.1 (?:site )?(?:0x)?([0-9A-Fa-f]{8})',s.get('note',''))
  if m and s['kind']!='vt':out.append((int(m.group(1),16),s['site'],'site '+s['name']))
 prof=json.loads(PROFILE.read_text())['flash']
 for k,v in prof.items():
  a=int(k,16);b=int(v['new'],16) if v.get('new') else None
  if b and B<=a<M7END_O and B<=b<M7END_N and v.get('conf') in('agree','high','unchanged') and any(s in u for u in v.get('used_by',[]) for s in ('_audio','kick','plock','conditions')):
   out.append((a&~1,b&~1,'profile '+k))
 out+= [(a,b,w) for a,b,w in EXTRA]
 for vo,vn,k,w in VTABLES:out+=[(_vt(O,vo,i),_vt(N,vn,i),'%s slot %d'%(w,i)) for i in range(k)]
 seen=set();res=[]
 for a,b,w in out:
  fa,fb=fstart(O,a),fstart(N,b)
  if fa and fb and (fa,fb) not in seen:seen.add((fa,fb));res.append((fa,fb,w))
 return res
def sweep(img,end):
 md.skipdata=True;r=list(md.disasm(img[0:end-B],B));md.skipdata=False;return r
def global_obs(wanted,ctx=6):
 """every 1.6.1 M7 instruction with a wanted offset; its 1.7.1 counterpart = the unique place whose masked context
 (ctx instructions before AND after) matches exactly; observation = the counterpart's offset at the same slot."""
 x=sweep(O,M7END_O);y=sweep(N,M7END_N);kx=[key(i)[0] for i in x];ky=[key(i)[0] for i in y];ex=eff(x);ey=eff(y)
 idx=defaultdict(list)
 for j in range(ctx,len(y)-ctx):idx[tuple(ky[j-ctx:j])].append(j)
 obs=[]
 for i in range(ctx,len(x)-ctx):
  hit=[o for o in ex[i] if o in wanted]
  if not hit:continue
  c=[j for j in idx.get(tuple(kx[i-ctx:i]),()) if ky[j]==kx[i] and ky[j+1:j+1+ctx]==kx[i+1:i+1+ctx]]
  if len(c)!=1:continue
  j=c[0]
  for u,v in zip(ex[i],ey[j]):
   if u in wanted:obs.append((u,v,x[i].address,y[j].address,x[i].mnemonic+' '+x[i].op_str,y[j].mnemonic+' '+y[j].op_str,'global context %d+%d'%(ctx,ctx)))
 return obs
def main():
 ap=argparse.ArgumentParser();ap.add_argument('--tree',default='work/p171/tree');ap.add_argument('--json');ap.add_argument('-v',action='store_true')
 a=ap.parse_args();tree=Path(a.tree)
 inv,sites=inventory(tree);anc=anchors(tree,sites)
 obs=defaultdict(list);weak=[]
 for fa,fb,w in anc:
  o,eq,n=align(fa,fb)
  if n and eq<0.6*n:weak.append((fa,fb,w,eq,n));continue   # pairing not trustworthy: ignore its observations
  for t in o:obs[t[0]].append(t+(w,))
 for t in global_obs({k for k in inv if k>=0x40}):obs[t[0]].append(t)
 rep={};counts=defaultdict(int)
 for off in sorted(inv):
  groups=defaultdict(list)
  for u in sorted(inv[off]):
   c,var=klass(u);groups['own' if var in OWN else c].append(u)
  for c,uses in sorted(groups.items()):
   ob=[t for t in obs.get(off,[]) if c!='own' and inr(t[2],c)]
   same=[t for t in ob if t[1]==off];ch=[t for t in ob if t[1]!=off];tgt=defaultdict(int)
   for t in ch:tgt[t[1]]+=1
   v='own' if c=='own' else 'unseen' if not ob else 'same' if not ch else 'CHANGED' if not same else 'mixed'
   mk='0x%x/%s'%(off,c)
   if v in('unseen','mixed','CHANGED') and mk in MANUAL:v='manual'
   counts[v]+=1
   rep[mk]=dict(verdict=v,manual=MANUAL.get(mk,''),same=len(same),changed={('0x%x'%k):n for k,n in tgt.items()},uses=uses,
                       changed_at=['%08x->%08x %s | %s (%s)'%(t[2],t[3],t[4],t[5],t[6]) for t in ch][:12],
                       same_at=['%08x->%08x %s'%(t[2],t[3],t[4]) for t in same][:3])
 print('anchors %d (weak, ignored: %d)  offsets %d  '%(len(anc),len(weak),len(inv))+'  '.join('%s %d'%kv for kv in sorted(counts.items())))
 for k,r in rep.items():
  if r['verdict'] not in('same','own','manual') or a.v:
   print('%-13s %-8s same %3d changed %s  uses: %s'%(k,r['verdict'],r['same'],r['changed'] or '-','; '.join(r['uses'])[:150]))
   if a.v:
    for l in r['changed_at']:print('          ',l)
 if a.json:Path(a.json).write_text(json.dumps(dict(anchors=[('%08x'%x,'%08x'%y,w) for x,y,w in anc],weak=[('%08x'%x,'%08x'%y,w,e,n) for x,y,w,e,n in weak],offsets=rep),indent=1))
 sys.exit(1 if counts.get('CHANGED') or counts.get('mixed') or counts.get('unseen') else 0)
if __name__=='__main__':main()
