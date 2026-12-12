"""build171 stage 'base' checks (package 4). python3 tools/port171/test_build171.py [-v]; BENTO_SWEEP=1 adds the M4
emulator sweep (device171, 16 buttons x 2, ~3 min): the base image must navigate exactly like stock 1.7.1 except the
Mixer footer without 1010's 'Track FX' plugin button. GPL-3.0-or-later."""
import json,os,sys,tempfile,unittest,subprocess
from pathlib import Path
H=Path(__file__).resolve().parent;sys.path.insert(0,str(H))
import build171,layout171,core171,m7core171
STOCK=Path(layout171.STOCK171).read_bytes();BASE=0x08040000
class Base(unittest.TestCase):
 @classmethod
 def setUpClass(c):
  c.img,c.w,c.left=build171.build_base(STOCK,'Playground 1.1 p171 exp2')
  c.kimg,c.kw,c.kleft=build171.build_base(STOCK,'Playground 1.1 p171 exp2',keep_plugins=True)
 def test_reversal_and_bounds(s):
  for img,w in((s.img,s.w),(s.kimg,s.kw)):build171.check(STOCK,img,w)
 def test_free_regions_are_free(s):
  for r in s.left:
   seg=s.img[r['lo']-BASE:r['hi']-BASE];s.assertEqual(seg,bytes(len(seg)),r['name'])   # the append lies past the image end
   if not r['name'].startswith(('plugin_','append')):s.assertEqual(s.img[r['lo']-0x10-BASE:r['lo']-BASE],bytes(16),'guard '+r['name'])  # plugin pieces: the guard is dead code
  s.assertGreater(sum(r['hi']-r['lo'] for r in s.left),185000)
 def test_plugin_switch(s):
  s.assertFalse([w for w in s.kw if w['reason'].startswith('plugin cut')])
  s.assertEqual(len(s.kleft),3)
  n=[w for w in s.w if w['reason'].startswith('plugin cut: dead')];s.assertGreaterEqual(len(n),15)
  # nothing but the plugin cut differs between the variants in the stock range
  diff=[i for i in range(len(STOCK)) if s.img[i]!=s.kimg[i]]
  cut=[(w['address']-BASE,w['address']-BASE+w['size']) for w in s.w if w['reason'].startswith('plugin cut')]
  s.assertTrue(all(any(a<=i<b for a,b in cut) for i in diff))
 def test_m7core_present(s):
  ws=m7core171.writes(STOCK,full=True)
  for a,o,n,_ in ws:s.assertEqual(s.img[a-BASE:a-BASE+len(n)],n,hex(a))
 def test_controller_untouched(s):
  s.assertTrue(all(w['address']<0x081E0000 for w in s.w))
 @unittest.skipUnless(os.environ.get('BENTO_SWEEP')=='1','emulator sweep: BENTO_SWEEP=1')
 def test_sweep_like_stock(s):
  sys.path.insert(0,str(H.parents[1]/'eu4_work/integration/port'));import device171 as D
  def run(img):
   d=D.Device171(img);d.boot(300);return D.sweep(d,buttons=range(16),repeats=2,arrows=False)
  a=run(STOCK);b=run(s.img)
  norm=lambda r:[(tuple(p),x.replace('|Track FX','')) for p,x in r if ('footer','Track FX') not in p]
  s.assertFalse([x for x in b if x[1].startswith('FAULT')])
  s.assertEqual(norm(a),norm(b))
TREE=os.environ.get('BENTO_TREE171')   # a translated tree made with tools/port171/tree_layout171.json
@unittest.skipUnless(TREE,'stage k16: set BENTO_TREE171')
class K16(unittest.TestCase):
 @classmethod
 def setUpClass(c):
  img,w,left=build171.build_base(STOCK,'Playground 1.1 p171 exp2')
  c.img,c.w,c.left,c.extra=build171.build_k16(STOCK,img,w,left,TREE)
 def test_reversal_and_bounds(s):build171.check(STOCK,s.img,s.w)
 def test_only_m4_written(s):
  import k16stage171
  s.assertFalse([w for w in s.w if 0x08040000<=w['address']<0x08100000 and w['reason'].startswith(('K7','L3','T2','K13','K15','input','startup'))])
  s.assertEqual(sorted(int(d['address'],16) for d in s.extra['k16_dropped'] if int(d['address'],16) not in k16stage171.DROP),[])
 def test_identity_kept(s):s.assertEqual(s.img[0x0819AA48-BASE:0x0819AA4E-BASE],b'1.7.1\0')
 def test_append_left(s):
  a=[r for r in s.left if r['name']=='append'][0];s.assertGreater(a['lo'],0x081CF3C0);s.assertEqual(s.img[a['lo']-BASE:],b'')
FULL=os.environ.get('BENTO_FULL171')   # OUT directory of `build171.py --stage ui` (bento1.bin + BUILD171_MANIFEST.json)
@unittest.skipUnless(FULL,'full image: set BENTO_FULL171=OUT')
class Full(unittest.TestCase):
 """Session 9: the full image navigates without a fault (16 buttons x 2 with arrows, every footer/burger) and every
 displaced-instruction replay / bl chain of our adapters matches 1.7.1 (replaycheck171)."""
 @classmethod
 def setUpClass(c):c.img=Path(FULL,'bento1.bin').read_bytes()
 def test_replays(s):
  r=subprocess.run([sys.executable,str(H/'replaycheck171.py'),str(Path(FULL,'bento1.bin')),'--manifest',str(Path(FULL,'BUILD171_MANIFEST.json'))],capture_output=True,text=True)
  s.assertEqual(r.returncode,0,r.stdout[-2000:])
 @unittest.skipUnless(os.environ.get('BENTO_SWEEP')=='1','emulator sweep: BENTO_SWEEP=1')
 def test_sweep_no_fault(s):
  sys.path.insert(0,str(H.parents[1]/'eu4_work/integration/port'));import device171 as D
  d=D.Device171(s.img);d.boot(300);r=D.sweep(d,buttons=range(16),repeats=2,arrows=True)
  s.assertGreater(len(r),100);s.assertEqual([x for x in r if x[1].startswith('FAULT')],[])
if __name__=='__main__':unittest.main()
