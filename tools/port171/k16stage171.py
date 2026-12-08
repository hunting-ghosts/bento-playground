"""Package 4, build171 stage 'k16' (port 1.7.1): the M4 part of the K16 layer on top of the stage-1 image.

  import k16stage171; img,writes=k16stage171.build(stage1_image, tree)      (called by build171.py --stage k16)

TREE is a translated tree made WITH tools/port171/tree_layout171.json (our 1.6.1 append 081B3F3C.. -> +0x11B00).
The stage-1 image (end 081C59D0) is padded with zeros to 081B3F3C+0x11B00 = 081C5A3C, so the fixed K16 addresses and
the positions the K16 builders derive from the image end move by the same 0x11B00 (alignment mod 0x100 kept).

The 1.6.x K16 builder (k16_work/bento_controls/build.py + its sub-builders, k16_overlay/build.py) is NOT changed; this
module calls the same pieces and keeps only the M4 writes. Everything the K16 layer writes below 08100000 is M7 (or the
M7 boot) and is already done by m7core171 --full / sites171 in stage 1; each such write must be on the explicit DROP
list below (address -> where stage 1 covers it), otherwise the build stops. Bank-1 caves are never written here.
Every kept write is guarded against the stage-1 image (the native bytes it replaces), recorded with its original bytes.
GPL-3.0-or-later."""
import hashlib,importlib,importlib.util,json,struct,sys
from pathlib import Path
BASE=0x08040000;SHIFT=0x11B00;OLD_END=0x081B3F3C;NEW_END=OLD_END+SHIFT
M4_LO=0x08100000
# K16 writes below 08100000 (1.7.1 addresses of the translated tree) and what covers them since stage 1 (sessions 4-7):
DROP={
 0x080D0000:'input hook implementation (M7) -> sites171 pad-input adapter (08090F1E)',
 0x08090F1E:'input branch (M7) -> sites171 pad-input adapter',
 0x080D0800:'startup hook implementation (M7) -> m7core171 --full M7 start (RAM init, K16 state/pad map/magic)',
 0x080404B6:'startup branch (M7) -> m7core171 --full RESET',
 0x08040588:'M7 heap end literal -> m7core171 HEAP_END_LITS (24040000)',
 0x080AB63C:'M7 heap end literal -> m7core171 HEAP_END_LITS',
 0x080AB9B0:'M7 heap end literal -> m7core171 HEAP_END_LITS',
 0x080D1000:'L3 command (M7) -> sites171 lock_command 080932FC',0x080D1080:'L3 sequence (M7) -> sites171 080631C0',
 0x080D1100:'L3 evaluate (M7) -> sites171 080A5F60',0x080D1400:'L3 M7 code -> m7core module plock',
 0x080D1F00:'L3 evaluator original (M7) -> m7core171 REPLAYS m7c_eval_original',
 0x080932FC:'L3 hook (M7) -> sites171',0x080631C0:'L3 hook (M7) -> sites171',0x080A5F60:'L3 hook (M7) -> sites171',
 0x080D2000:'T2 gate (M7) -> sites171 conditions 08062CE4',0x080D2100:'T2 loop (M7) -> sites171 080638C0',
 0x080D2400:'T2 condition code (M7) -> m7core module conditions',
 0x08062CE4:'T2 gate hook (M7) -> sites171',0x080638C0:'T2 loop hook (M7) -> sites171',
 0x080D3400:'L3 voice-owned lock code (M7) -> m7core module steplock',
 0x080D3000:'L3 accepted-note queue/voice adapters (M7) -> sites171 adapters',
 0x08062D1A:'L3 accepted note (M7) -> sites171',0x080678A0:'L3 lock_queue (M7) -> sites171',
 0x08092950:'L3 lock_note (M7) -> sites171',0x08097C7A:'L3 lock_voice (M7) -> sites171',0x08098A7E:'L3 lock_voice (M7) -> sites171',
 0x0808FC40:'L3 sends_begin (M7) -> sites171',0x08092C82:'L3 sends_end (M7) -> sites171',
 0x0808FCC2:'L3 sends_end (M7) -> sites171 (08093C40)',
 0x080D5800:'K7 DaisySP kick (M7) -> m7core module kick',0x080957C0:'K7 kick render entry (M7) -> sites171',
}
IDENTITY=0x0819AA48   # K16 '1.6K7' / overlay '1.6KG' version text: stage 1 shows our label via the version pointer instead
def _load(tree,rel,name):
 spec=importlib.util.spec_from_file_location(name,Path(tree)/rel);m=importlib.util.module_from_spec(spec);spec.loader.exec_module(m);return m
def _m7_view(img):
 """the K16 sub-builders check their M7 caves for zero before laying M7 code there; that code is discarded here
 (DROP), so they see bank 1 080CF000..080E0000 as zero. Native M4 bytes (their guards) stay the real ones."""
 v=bytearray(img);v[0x080CF000-BASE:0x080E0000-BASE]=bytes(0x11000);return bytes(v)
def build(stage1,tree,log=print):
 tree=Path(tree).resolve();kd=tree/'k16_work/bento_controls'
 if BASE+len(stage1)>NEW_END:raise SystemExit('stage-1 image ends after %08X'%NEW_END)
 for p in (str(kd),str(tree/'bento_mods')):
  if p not in sys.path:sys.path.insert(0,p)
 from keystone import Ks,KS_ARCH_ARM,KS_MODE_THUMB
 ks=Ks(KS_ARCH_ARM,KS_MODE_THUMB)
 nat=_load(tree,'k16_work/bento_controls/build.py','k16native171')
 if nat.CONSUMER!=0x081B3F40+SHIFT:raise SystemExit('tree was not made with tree_layout171.json (CONSUMER %08X)'%nat.CONSUMER)
 prof=json.loads((kd/'bento-1.6.1.json').read_text())
 image=bytearray(stage1)+bytes(NEW_END-BASE-len(stage1));writes=[]
 writes.append(dict(address=BASE+len(stage1),size=NEW_END-BASE-len(stage1),original_hex='',replacement_hex=bytes(NEW_END-BASE-len(stage1)).hex(),
   reason='k16 stage: zero padding to 081C5A3C (our 1.6.1 append 081B3F3C.. moves by +0x11B00)'))
 for k,h in prof['hooks'].items():
  a=int(h['address'],0);o=a-BASE
  if k=='pad':continue   # M7 (DROP)
  if bytes(image[o:o+4])!=bytes.fromhex(h['original']):raise SystemExit('K16 hook %s %08X: native bytes differ'%(k,a))
 dropped=[]
 def put(a,data,expected,reason):
  if a<M4_LO and a<BASE+len(stage1):
   if a not in DROP:raise SystemExit('K16 write below 08100000 without stage-1 coverage: %08X (%s)'%(a,reason))
   dropped.append(dict(address='%08X'%a,size=len(data),reason=reason,covered_by=DROP[a]));return
  o=a-BASE
  if not BASE<=a<a+len(data)<=0x081E0000:raise SystemExit('outside application %08X'%a)
  if expected and len(expected)!=len(data):raise SystemExit('length drift %08X'%a)
  if expected==b'' and o!=len(image):raise SystemExit('append write not at the image end: %08X'%a)
  if expected and bytes(image[o:o+len(data)])!=expected:raise SystemExit('guard failed %08X (%s): image %s expected %s'%(a,reason,image[o:o+len(data)].hex(),expected.hex()))
  if any(a<w['address']+w['size'] and w['address']<a+len(data) for w in writes):raise SystemExit('overlap %08X'%a)
  if expected==b'':image.extend(data)
  else:image[o:o+len(data)]=data
  writes.append(dict(address=a,size=len(data),original_hex=expected.hex(),replacement_hex=data.hex(),reason=reason))
 sym=dict(prof['symbols'],STATE=hex(nat.STATE),STATE_MAGIC='0x31534d42',EVENT_MAGIC='0x314d5442',EVENT_TAIL='0x31525442')
 def asm(name,a):
  src='\n'.join(x.split('//')[0] for x in (kd/(name+'.s')).read_text().splitlines())
  for k,v in sym.items():src=src.replace('@'+k+'@',v)
  return bytes(ks.asm(src,a)[0])+('BENTO_MOD:hold-controls:0.13.0:'+name+'\0').encode()
 # --- appended UI implementation (same layout as build.py candidate(), minus input/startup) ---
 wrapper=asm('consumer',nat.CONSUMER)
 if len(wrapper)>nat.C_CODE-nat.CONSUMER:raise SystemExit('consumer overlap')
 payload=bytes(nat.CONSUMER-(BASE+len(image)))+wrapper+bytes(nat.C_CODE-nat.CONSUMER-len(wrapper))+nat.compile_code()
 ui=asm('ui_startup',nat.UI_STARTUP);gap=nat.UI_STARTUP-(BASE+len(image)+len(payload))
 if gap<0 or len(ui)>256:raise SystemExit('UI startup overlaps')
 payload+=bytes(gap)+ui
 sel=asm('selection',nat.SELECTION);gap=nat.SELECTION-(BASE+len(image)+len(payload))
 if gap<0 or len(sel)>256:raise SystemExit('selection overlaps')
 payload+=bytes(gap)+sel;payload+=b'\xff'*(-(len(image)+len(payload))%4)
 put(BASE+len(image),payload,b'','Appended UI implementation')
 # UI start replays the two displaced literal loads: their values must be 1.7.1's (evidence, not trust in the tree)
 o=0x081004B6-BASE
 if bytes(image[o:o+4])!=bytes.fromhex('24482449'):raise SystemExit('UI start 081004B6 differs')
 lits=[struct.unpack_from('<I',image,((0x081004B6+4)&~3)+0x24*4-BASE)[0],struct.unpack_from('<I',image,((0x081004B8+4)&~3)+0x24*4-BASE)[0]]
 src=(kd/'ui_startup.s').read_text()
 if not all(('=0x%08x'%v) in src.lower() for v in lits):raise SystemExit('UI start literals %s not replayed by ui_startup.s'%[hex(v) for v in lits])
 for a,target,old,name in [(0x08090f1e,nat.INPUT,'9c42f6d0','input'),(0x08144624,nat.CONSUMER,'3378113b','consumer'),(0x080404b6,nat.STARTUP,'24482449','startup'),
                           (0x081004b6,nat.UI_STARTUP,'24482449','UI startup'),(0x0813f1e0,nat.SELECTION,'f0b589b0','Drum selection observer')]:
  if a<M4_LO:put(a,b'\0'*4,bytes.fromhex(old),name+' branch');continue
  put(a,bytes(ks.asm('b.w '+hex(target),a)[0]),bytes.fromhex(old),name+' branch')
 for a in (0x08040588,0x080ab63c,0x080ab9b0):put(a,b'\0'*4,b'',"K16 heap reservation")
 for a in (nat.INPUT,nat.STARTUP):put(a,b'',b'','K16 M7 code')
 pl=_load(tree,'k16_work/bento_controls/plock_hooks.py','plock_hooks')
 for a in (pl.COMMAND,pl.SEQUENCE,pl.EVALUATE,0x080d1400,pl.ORIGINAL,0x080932fc,0x080631c0,0x080a5f60):put(a,b'',b'','L3 M7 (plock_hooks)')
 for modname in ('conditions','holdstep','step_locks','kick_build','kick_install_build','kick_ui_build'):
  m=importlib.import_module(modname);view=_m7_view(bytes(image))
  for a,data,old,reason in m.writes_for(view,BASE+len(image)):
   if a>=M4_LO and old and bytes(view[a-BASE:a-BASE+len(old)])!=bytes(image[a-BASE:a-BASE+len(old)]):raise SystemExit('view differs at %08X'%a)
   put(a,data,old,reason)
 put(0x081af460,struct.pack('<I',nat.C_CODE+0xF01),struct.pack('<I',int(prof['native_api']['MIXER_RENDER'],16)|1),'Native mixer render adapter runs on UI thread')
 c=prof['empty_step_color'];put(int(c['address'],0),bytes.fromhex(c['replacement_hex']),bytes.fromhex(c['original_hex']),'Unlit empty steps; native active-step track color remains unchanged')
 # --- K13/K16 direct lower-editor draw filter overlay (k16_overlay/build.py), identity write left out ---
 ov=_load(tree,'k16_overlay/build.py','k16overlay171')
 import tempfile,os
 with tempfile.TemporaryDirectory() as td:
  pre=bytes(image);o=IDENTITY-BASE
  if pre[o:o+6]!=b'1.7.1\0':raise SystemExit('version text at 0819AA48 differs')
  tmp=bytearray(pre);tmp[o:o+6]=b'1.6K7\0'   # the overlay's own identity guard; undone below
  Path(td,'in.bin').write_bytes(bytes(tmp))
  rep=ov.build(Path(td,'in.bin'),Path(td,'out'),expected_sha=hashlib.sha256(bytes(tmp)).hexdigest())
  fin=bytearray(Path(td,'out/bento1.bin').read_bytes());fin[o:o+6]=b'1.7.1\0'
 for r in rep['patches']:
  a=int(r['address'],16);new=bytes.fromhex(r['new']);old=bytes.fromhex(r['old'])
  if a==IDENTITY:continue
  if not old:put(a,bytes(fin[a-BASE:a-BASE+len(new)]),b'','K13 direct lower-editor draw filter code (k16_overlay)');continue
  w=[w for w in writes if w['address']<=a and a+len(new)<=w['address']+w['size']]
  if w:   # chains an earlier K16 write (kick_ui 0815AD30): update that record, its stock original stays
   w=w[0];o=a-BASE
   if bytes(image[o:o+len(old)])!=old:raise SystemExit('overlay chain guard %08X'%a)
   image[o:o+len(new)]=new;rel=a-w['address'];r=bytearray.fromhex(w['replacement_hex']);r[rel:rel+len(new)]=new
   w['replacement_hex']=r.hex();w['reason']+='; K13 proven direct lower-editor draw filter';continue
  put(a,new,old,'K13 proven direct lower-editor draw filter')
 if bytes(image)!=bytes(fin):raise SystemExit('overlay replay differs from the overlay build')
 if len(image)%4:raise SystemExit('alignment')
 log('k16 stage: %d M4 writes, %d K16 writes dropped (covered by stage 1), image end %08X'%(len(writes),len(dropped),BASE+len(image)))
 return bytes(image),writes,dropped
