"""Package 4 (port 1.7.1): the full-Playground builder for stock 1.7.1 (replaces build_g3 -> build_k16 -> build_fx there).

  python3 tools/port171/build171.py --stock S171 --out DIR [--label L] [--keep-plugins] [--stage base]
         [--controller BENTO2] [--m7core-tree TREE]

Stages (in this order; every write hash-guarded, recorded with its original bytes, the whole image reverses exactly to
stock 1.7.1, nothing below 08040000, nothing in 080E0000..080FFFFF outside the maintainer-approved 080F8A00..080FFFFC,
application <= 081E0000, controller bento2.bin byte-identical):
  base  (done)  core171: Playground palette + pad colours + identity label; plugin_cut171 (unless --keep-plugins);
                the dead plugin pieces of layout171 zeroed (unless --keep-plugins: then no piece is used, and the plugin
                system stays stock - the single switch the maintainer asked for, see STATUS.md); m7core171 --full (M7 hook
                veneers, loader, reset init, heap end) -> the audio core plays stock until \\Playground\\m7core.bin loads.
  k16   (done)  K16 M4 layer re-laid for 1.7.1 (k16stage171.py; UI append, consumer 08144624, UI start 081004B6, drum
                selection, step_lock_ui, kick_ui, kick_install, conditions-UI, holdstep, K13 draw filter) WITHOUT its
                M7/startup parts (each dropped K16 write is on k16stage171.DROP with its stage-1 coverage). Needs
                --tree: a translated tree made with tools/port171/tree_layout171.json.
  ui    (done, space open) eu4_work/integration/build_fx.py with BENTO_P171=1 on the k16-stage image (M4 only; the
                1.7.1 pads of layout171: append, tail, bank 1, plugin pieces). Every write build_fx makes below 08100000
                outside our pads is dropped there and must be covered here (a stage-1 m7core write at the same place, or
                one of the 1.6.x M7 caves whose code is an m7core module: CAVE_CODE). All writes are folded against stock.
                Needs --tree and --work (scratch directory). --chord-editor ovl (session 9, does NOT fit yet: SRAM4): the chord progression editor lives in ext.bin's Chord overlay
                (tools/ext/port/chordedit.c; build ext.bin with EXT_CHORD_OVL=1); 1 = resident (does not fit); 0 builds without the chord progression editor
                (until package 5 moves it into an ext overlay, the full set does not fit: about 7 KB over).
The free regions left for the open stages are written to DIR/LAYOUT_LEFT.json.
GPL-3.0-or-later."""
import argparse,hashlib,json,os,sys
from pathlib import Path
H=Path(__file__).resolve().parent;sys.path.insert(0,str(H))
import core171,plugin_cut171,m7core171,layout171
BASE=0x08040000
sha=lambda b:hashlib.sha256(b).hexdigest()
def dead_ranges(stock,cut):
 import deadproof171
 res=deadproof171.analyse(stock,cut)
 bad=[k for k,v in res['must_dead'].items() if not v]+[k for k,v in res['must_live'].items() if not v]
 if bad:raise SystemExit('deadproof171 failed: %s'%bad)
 DEAD_OBJS.extend((int(a,16),int(b,16)) for a,b in res['dead_vtables'])
 return res['ranges']
DEAD_OBJS=[]   # proven-dead data objects (vtables, the M7 import table): their words are no references
def extra_regions(stock,img,have=()):
 """have: dead ranges already reclaimed (deadproof171 sees the M7 loader cut too); only the rest is new"""
 import deadall171
 res=deadall171.differential(stock,img,64);out=[]
 DEAD_OBJS.extend((int(a,16),int(b,16)) for a,b in res['dead_objects'])
 for kind,what in (('code','code'),('strings','strings')):
  for lo,hi,_ in res[kind]:
   cur=[[int(lo,16),int(hi,16)]]
   for x,y in have:
    nx=[]
    for p,q in cur:
     if y<=p or x>=q:nx.append([p,q]);continue
     if p<x:nx.append([p,x])
     if y<q:nx.append([y,q])
    cur=nx
   for lo,hi in cur:
    if lo<0x08100000:continue   # exp3 hardware fix (7 Dec): M7-side pieces of deadall171 are NOT dead - the M7 boot (Unicorn,
    # tools/port171/m7boot171.py) calls 080A8C60/080A8C80 through the live vtable 080B5458 (+0x4C..+0x54); exp3 had M4 code there
    a=(lo+layout171.GUARD+3)&~3;b=(hi-layout171.GUARD)&~3
    if b-a>=64:out.append(dict(name='plugin_n%08x'%lo,lo=a,hi=b,kind='M4 room in code/strings the plugin cut made dead (deadall171)',dead=(lo,hi),what=what))
 return out
def reclaimed(regions):
 return [(r['dead'][0],r['dead'][1]) for r in regions if r['name'].startswith('plugin_')]
def final_check(img,writes,regions,extras=()):
 """session 10: our own code (every image write except the zeroing itself, plus ext.bin, ext_ovl.bin, m7core.bin)
 may reference a reclaimed range only where our code was placed. Stock bytes are covered by the proofs
 (deadproof171/deadall171 decode real instruction streams; a raw halfword scan would invent branches in jump tables).
 References: every BL/BLX/B.W and every aligned word inside our writes, every aligned word of the extra binaries."""
 import struct
 sys.path.insert(0,str(H.parent/'port'));import fwmatch
 rec=reclaimed(regions);ours=[(w['address'],w['address']+w['size']) for w in writes if not w['reason'].startswith('plugin cut: dead')]
 inrec=lambda a:any(lo<=a<hi for lo,hi in rec)
 placed=lambda a:any(lo<=a<hi for lo,hi in ours)
 bad=[]
 for lo,hi in ours:
  for a in range(lo&~1,hi,2):
   o=a-BASE
   if o+4>len(img):break
   r=fwmatch.bl_target(img,o)
   if r and inrec(r[1]) and not placed(r[1]):bad.append('%s %08X -> %08X'%(r[0],a,r[1]))
   if a%4==0:
    v=struct.unpack_from('<I',img,o)[0]&~1
    if inrec(v) and not placed(v):bad.append('word %08X -> %08X'%(a,v))
 for name,b in extras:
  for o in range(0,len(b)-3,4):
   v=struct.unpack_from('<I',b,o)[0]&~1
   if inrec(v) and not placed(v):bad.append('%s+%X -> %08X'%(name,o,v))
 if bad:raise SystemExit('reclaimed plugin ranges referenced by our code:\n'+'\n'.join(sorted(set(bad))[:40]))
 return len(rec)
def build_base(stock,label,keep_plugins=False,m7core=True):   # m7core=False: diagnostic ladder step L3 (ladder171.py)
 img,writes=core171.build(stock,label,plugin_cut=not keep_plugins)
 img=bytearray(img)
 def put(a,old,new,why):
  o=a-BASE
  if bytes(img[o:o+len(old)])!=old:raise SystemExit('guard failed at %08x (%s)'%(a,why))
  if any(a<w['address']+w['size'] and w['address']<a+len(new) for w in writes):raise SystemExit('overlap at %08x (%s) with %s'%(a,why,[(hex(w['address']),w['size'],w['reason'][:60]) for w in writes if a<w['address']+w['size'] and w['address']<a+len(new)]))
  img[o:o+len(new)]=new;writes.append(dict(address=a,size=len(new),original_hex=old.hex(),replacement_hex=new.hex(),reason=why))
 regions=[]
 if not keep_plugins:
  dead=dead_ranges(stock,bytes(img[:len(stock)]))
  for r in layout171.regions(stock,dead):
   if not r['name'].startswith('plugin_'):continue
   lo,hi=r['lo'],r['hi']
   # the cut's own writes (bx lr entries etc.) sit at function starts, i.e. inside the guards: never overwritten
   put(lo,bytes(img[lo-BASE:hi-BASE]),bytes(hi-lo),'plugin cut: dead plugin code %08X..%08X zeroed for our M4 code (deadproof171)'%r['dead'])
   regions.append(r)
 for a,o,n,why in (m7core171.writes(bytes(img),full=True) if m7core else []):put(a,o,n,why)
 # p171 s15 (exp3e: no burger menu higher than 3 rows, as in the 1.6.8 line): the native menu builder 08145EB8
 # (1.6.8 08142D70, same code) stores the caller's row limit ([sp,#4] of the caller = [sp,#0x1C] here) at menu+0xCD. All 20
 # native callers pass 3, 4 or 5 (none below 3), so a constant 3 is min(rows, 3); at most 9 entries -> at most 3 columns.
 put(0x08145f04,bytes.fromhex('9df81c30'),bytes.fromhex('032300bf'),'s15 burger menus at most 3 rows: menu builder row limit ldrb r3,[sp,#0x1c] -> movs r3,#3; nop')
 # p171 s16 (07.12.: both Steps views alike - hold >= 300 ms + release selects, as msteps.c on melodic tracks): the
 # one-shot step grid decides tap vs hold on release in 08166144 (step release, hold table view +0x11460, time 30038458 =
 # frame ms): `cmp r3,#1000; blo tap(08165E04)` else hold(08164F48). 1000 -> 300 ms. Same code serves touch and step key.
 put(0x0816617c,bytes.fromhex('b3f57a7f'),bytes.fromhex('b3f5967f'),'s16 one-shot Steps hold threshold: step release cmp.w r3,#1000 -> cmp.w r3,#300 (tap below, hold/select from 300 ms)')
 if not keep_plugins:
  # session 10 (room for the resident chord progression editor): what the cut made dead beyond deadproof171 -
  # the M7 ELF loader/validator (plugin cut item 11), its import table, M7/M4 plugin strings, small M4 helpers
  # (deadall171.py: dead in this image AND reachable in stock 1.7.1). Same treatment as the plugin pieces.
  for r in extra_regions(stock,bytes(img),[r['dead'] for r in regions]):
   put(r['lo'],bytes(img[r['lo']-BASE:r['hi']-BASE]),bytes(r['hi']-r['lo']),'plugin cut: dead %s %08X..%08X zeroed for our M4 code (deadall171)'%(r['what'],*r['dead']))
   regions.append(r)
 # free regions for the open stages: append after the label, tail, bank 1 (below the m7core resident block)
 end=BASE+len(img)
 for r in layout171.regions(stock,[]):
  r=dict(r)
  if r['name']=='append':r['lo']=(end+layout171.GUARD+0xF)&~0xF
  regions.append(r)
 for r in regions:
  if any(r['lo']<w['address']+w['size'] and w['address']<r['hi'] and not w['reason'].startswith('plugin cut: dead') for w in writes):
   raise SystemExit('free region %s overlaps a write'%r['name'])
 return bytes(img),writes,regions
def build_k16(stock,img,writes,regions,tree):
 import k16stage171
 new,kw,dropped=k16stage171.build(img,tree)
 for w in kw:
  if any(w['address']<x['address']+x['size'] and x['address']<w['address']+w['size'] for x in writes):raise SystemExit('k16 write %08X overlaps stage 1'%w['address'])
 writes=writes+kw;end=BASE+len(new);out=[]
 for r in regions:
  r=dict(r)
  if r['name']=='append':r['lo']=(end+layout171.GUARD+0xF)&~0xF
  if any(r['lo']<w['address']+w['size'] and w['address']<r['hi'] and not w['reason'].startswith('plugin cut: dead') for w in writes):raise SystemExit('free region %s overlaps a k16 write'%r['name'])
  out.append(r)
 return new,writes,out,dict(k16_dropped=dropped)
# 1.6.x M7 caves whose contents are m7core modules / sites171 adapters since stage 1 (reason prefixes of build_fx)
CAVE_CODE=('EU10 same synth formulas','Workflow: remove PROJ','P26 LAUNCH hold','W21 ','W22 ','P15 note send routing',
  'R6.6 transpose (M7)','R6.13 ratchet playback','R6.16 ratchet mono roll','P28 arpeggiator','P14 melodic locks',
  'P14 preserving adapters','TF2 M7 code')
def build_ui(stock,img,writes,regions,tree,work,chord_editor='ovl'):
 import shutil,subprocess
 tree=Path(tree).resolve();work=Path(work).resolve()
 if work.exists() and any(work.iterdir()):raise SystemExit('Choose an empty --work directory')
 ws=work/'ws'
 for d in ('eu4_work','tf2_work','k16_work','k16_overlay','chord_work','research/display_emulator'):
  shutil.copytree(tree/d,ws/d,ignore=shutil.ignore_patterns('__pycache__','*.pyc','*.elf','*.o'))
 (work/'k16.bin').write_bytes(img)
 left=[dict(name=r['name'],lo='%08X'%r['lo'],hi='%08X'%r['hi']) for r in regions]
 (work/'LAYOUT_LEFT.json').write_text(json.dumps(dict(regions=left)))
 env=dict(os.environ,BENTO_P171='1',BENTO_P171_BASE_SHA=sha(img),BENTO_P171_BASE=str(work/'k16.bin'),BENTO_P171_LAYOUT=str(work/'LAYOUT_LEFT.json'),
  BENTO_M4_MPU_WIDE='1',BENTO_NATIVE_MOTION='0',BENTO_SYNCUSSION='1',BENTO_CHORD_EDITOR='0' if chord_editor=='0' else '1',BENTO_CHORD_OVL='1' if chord_editor=='ovl' else '0',
  PYTHONPATH=os.pathsep.join([str(tree/'tools/ks_guard')]+[x for x in os.environ.get('PYTHONPATH','').split(os.pathsep) if x]))
 r=subprocess.run([sys.executable,str(ws/'eu4_work/integration/build_fx.py'),str(work/'k16.bin'),str(work/'out')],env=env,capture_output=True,text=True)
 (work/'build_fx.log').write_text(r.stdout+r.stderr)
 if r.returncode:raise SystemExit('build_fx (BENTO_P171) failed, see %s:\n%s'%(work/'build_fx.log',(r.stdout+r.stderr)[-1500:]))
 out=json.loads((work/'out/manifest.json').read_text());new=(work/'out/bento1.bin').read_bytes()
 # every dropped M7 write is covered by stage 1
 m7=[w for w in writes if w['reason'].startswith('m7core')];unc=[]
 for d in out['p171_dropped']:
  a,e=d['address'],d['address']+d['size']
  if any(a<w['address']+w['size'] and w['address']<e for w in m7):d['covered_by']='stage-1 m7core write';continue
  if 0x080CF000<=a<0x080E0000 and d['reason'].startswith(CAVE_CODE):d['covered_by']='m7core module / sites171 adapter (1.6.x cave code)';continue
  if a==m7core171.RESET:d['covered_by']='m7core171 --full M7 start';continue
  unc.append('%08X %s'%(a,d['reason'][:80]))
 if unc:raise SystemExit('M7 writes of build_fx without stage-1 coverage:\n'+'\n'.join(unc))
 # fold all writes against stock: disjoint spans, original = stock (nothing past its end), replacement = final image
 spans=sorted([(w['address'],w['address']+w['size'],w['reason']) for w in writes]+[(w['address'],w['address']+w['size'],w['reason']) for w in out['writes']])
 fold=[]
 for lo,hi,why in spans:
  if fold and lo<=fold[-1][1]:fold[-1][1]=max(fold[-1][1],hi);fold[-1][2].append(why)
  else:fold.append([lo,hi,[why]])
 end=BASE+len(stock);merged=[]
 for lo,hi,whys in fold:
  for a,b in ((lo,min(hi,end)),(max(lo,end),hi)):
   if a>=b:continue
   merged.append(dict(address=a,size=b-a,original_hex=stock[a-BASE:b-BASE].hex() if b<=end else '',replacement_hex=new[a-BASE:b-BASE].hex(),reason='; '.join(dict.fromkeys(whys))[:400]))
 rest=bytearray(new)
 for w in merged:
  if w['original_hex']:o=w['address']-BASE;rest[o:o+w['size']]=bytes.fromhex(w['original_hex'])
 if bytes(rest[:len(stock)])!=stock:raise SystemExit('ui stage: folded writes do not restore stock')
 endn=BASE+len(new);outr=[]
 for r in regions:
  r=dict(r)
  if r['name']=='append':r['lo']=(endn+layout171.GUARD+0xF)&~0xF
  outr.append(r)
 return new,merged,outr,dict(ui_dropped=out['p171_dropped'],ui_symbols=out['ui_symbols'])
def check(stock,img,writes):
 if len(img)%4 or BASE+len(img)>layout171.END:raise SystemExit('bound/alignment')
 for w in writes:
  a,e=w['address'],w['address']+w['size']
  if a<BASE:raise SystemExit('write below the application')
  if a<0x08100000 and e>0x080E0000 and not(layout171.TAIL_APPROVED[0]<=a and e<=layout171.TAIL_APPROVED[1]):raise SystemExit('write into 080E0000..080FFFFF: %08x'%a)
 back=bytearray(img[:len(stock)])
 for w in reversed(writes):
  if not w['original_hex']:continue
  o=w['address']-BASE;back[o:o+w['size']]=bytes.fromhex(w['original_hex'])
 if bytes(back)!=stock:raise SystemExit('reversal to stock failed')
def main():
 ap=argparse.ArgumentParser();ap.add_argument('--stock',default=layout171.STOCK171);ap.add_argument('--out',type=Path,required=True)
 ap.add_argument('--label',default='Playground 1.1 p171 exp2');ap.add_argument('--keep-plugins',action='store_true')
 ap.add_argument('--stage',default='base',choices=['base','k16','ui'])
 ap.add_argument('--work',type=Path,help='scratch directory for stage ui (a copy of the tree parts, build_fx output)')
 ap.add_argument('--chord-editor',default='0',choices=['0','1','ovl']);ap.add_argument('--controller')
 ap.add_argument('--tree',type=Path,help='translated tree (tree_layout171.json) for the stages after base')
 ap.add_argument('--verify-refs',type=Path,help='only check a finished build directory (image + ext.bin, ext_ovl.bin, m7core.bin) against its reclaimed ranges')
 if '--verify-refs' in sys.argv:
  d=Path(sys.argv[sys.argv.index('--verify-refs')+1]);man=json.loads((d/'BUILD171_MANIFEST.json').read_text())
  regs=[dict(name=r['name'],dead=tuple(int(x,16) for x in r['dead'])) for r in json.loads((d/'LAYOUT_LEFT.json').read_text())['regions'] if 'dead' in r]
  ex=[(n,(d/n).read_bytes()) for n in ('ext.bin','ext_ovl.bin','m7core.bin') if (d/n).exists()]
  n=final_check((d/'bento1.bin').read_bytes(),man['writes'],regs,ex)
  print('reclaimed ranges: %d, referenced only by our placed code (image writes + %s)'%(n,', '.join(x for x,_ in ex)));return
 a=ap.parse_args();stock=open(a.stock,'rb').read()
 if a.out.exists() and any(a.out.iterdir()):raise SystemExit('Choose an empty output directory')
 a.out.mkdir(parents=True,exist_ok=True)
 img,writes,regions=build_base(stock,a.label,a.keep_plugins);check(stock,img,writes);extra={}
 if a.stage in ('k16','ui'):
  if not a.tree:raise SystemExit('--stage %s needs --tree'%a.stage)
  img,writes,regions,extra=build_k16(stock,img,writes,regions,a.tree);check(stock,img,writes)
 if a.stage=='ui':
  if not a.work:raise SystemExit('--stage ui needs --work')
  img,writes,regions,x=build_ui(stock,img,writes,regions,a.tree,a.work,a.chord_editor);extra.update(x);check(stock,img,writes)
 final_check(img,writes,regions)
 (a.out/'bento1.bin').write_bytes(img)
 if a.controller:
  c=open(a.controller,'rb').read()
  if sha(c)!=core171.CTL171:raise SystemExit('controller is not the 1.7.1 bento2.bin')
  (a.out/'bento2.bin').write_bytes(c)
 left=[dict(name=r['name'],lo='%08X'%r['lo'],hi='%08X'%r['hi'],size=r['hi']-r['lo'],kind=r['kind'],**({'dead':['%08X'%x for x in r['dead']]} if 'dead' in r else {})) for r in regions]
 (a.out/'LAYOUT_LEFT.json').write_text(json.dumps(dict(regions=left,total=sum(x['size'] for x in left)),indent=1)+'\n')
 (a.out/'BUILD171_MANIFEST.json').write_text(json.dumps(dict(label=a.label,stage=a.stage,keep_plugins=a.keep_plugins,stock_sha256=sha(stock),
   sha256=sha(img),bytes=len(img),end='%08X'%(BASE+len(img)),writes=writes,**extra),indent=1)+'\n')
 print('%s stage %s: %s %d bytes, %d writes, free for M4 %d B in %d regions; exact reversal verified'%(a.label,a.stage,sha(img),len(img),len(writes),
       sum(x['size'] for x in left),len(left)))
if __name__=='__main__':main()
