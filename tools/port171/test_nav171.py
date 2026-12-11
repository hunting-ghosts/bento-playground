"""p171 exp3e (7 Dec 2026, exp3c on hardware: TRACKS / LAUNCH / MIXER did not open, no footer worked, pressing a page
button again did not cycle, TRACKS-hold shortcuts dead). Full build WITH the SD files, M4 emulator (device171):
- each page button from the INST page opens its page (TRACKS 02, LAUNCH 1E, MIXER 1F - the stock pages our views use);
- pressing each page button repeatedly changes the state (page or footer) at least once (the view cycles);
- every footer entry of every page reached that way can be tapped without a fault;
- TRACKS held + a pad record (the M7's 0xFE hold record, action 1 = select track) selects that track.
  BENTO_FULL171=work/p171/s13/full python3 tools/port171/test_nav171.py
GPL-3.0-or-later."""
import os,sys,struct,unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[2]/'eu4_work/integration/port'));sys.path.insert(0,str(Path(__file__).resolve().parent))
import device171 as D
import test_exp3_171 as T
T.OUT=Path(os.environ.get('BENTO_FULL171','work/p171/s13/full'))
GET_PROPERTY=0x08130cc8   # bindings.h NATIVE_GET_PROPERTY (1.7.1)
def state(d):
 # p171 s15: on the Mixer the footer labels stay the same in the 1.6.8 line too (emulator exp52d); MIXER again moves the lit
 # tab = the mixer view's current key (1.6.8 view +75BC -> 1.7.1 +8080, consts playground_ui.c)
 v=d.r(T.APPVIEW+0x2c)
 return (d.page(),tuple(f[0] for f in d.footer()),d.r(v+0x8080)&0xffff if d.page()==0x1f and v and d.r(v)==0x081af460 else 0)
class Nav(unittest.TestCase):
 @classmethod
 def setUpClass(c):c.d=T.boot();c.snap=c.d.snapshot()
 def fresh(s):s.d.restore(s.snap);return s.d
 def test_page_buttons_open_their_pages(s):
  for b,page in ((D.TRACKS,0x02),(D.LAUNCH,0x1e),(D.MIXER,0x1f)):
   d=s.fresh();d.press(D.INST);d.run(10);d.press(b);d.run(15)
   s.assertEqual(d.page(),page,'button %d: page %02x footer %s'%(b,d.page(),[f[0] for f in d.footer()]))
 def test_pressing_again_cycles(s):
  seen={}
  for b in (D.TRACKS,D.MIXER,D.FX,D.SEQ,D.PROJ,D.INST):   # LAUNCH: Launch <-> Song does not switch in the emulator even on stock 1.7.1 (open)
   d=s.fresh();st=[]
   for _ in range(4):d.press(b);d.run(15);st.append(state(d))
   seen[b]=st;s.assertGreater(len(set(st)),1,'button %d never changes the view: %s'%(b,st))
 def test_every_footer_entry(s):
  for b in (D.TRACKS,D.LAUNCH,D.MIXER,D.FX,D.SEQ,D.PROJ,D.INST):
   d=s.fresh();d.press(b);d.run(15);labels=[f[0] for f in d.footer()]
   for lab in labels:
    d=s.fresh();d.press(b);d.run(15)
    try:d.footer_tap(lab);d.run(15)
    except KeyError:continue
 def test_tracks_hold_pad_selects_track(s):
  d=s.fresh();d.press(D.INST);d.run(10);d.down(D.TRACKS,6)
  rec=struct.pack('<6I',0xfe,0x314d5442,0xfffffffe,1,1,0x31525442)   # code, magic, context, index (track 2), action 1, magic
  wr=d.r(d.shm+0x21a0);d.u.mem_write(d.shm+0x980+(wr&0xff)*24,rec);d.w(d.shm+0x21a0,wr+1);d.run(6);d.up(D.TRACKS,10)
  sel=d.call(GET_PROPERTY,D.MODEL+4,0x131)
  s.assertEqual(sel,1,'selected track after TRACKS hold + pad 2: %d (page %02x)'%(sel,d.page()))
 # --- p171 s15 (exp3g, hardware exp3e findings) ---
 def cell_lit(s,d,col,row=0):
  """step cell (col, row) of the one-shot Steps grid drawn as set (grey fill in its lower half)"""
  import tempfile;from PIL import Image
  f=tempfile.mktemp(suffix='.png');d.shot(f);px=Image.open(f).convert('RGB').getpixel((82+159*(col-1),125+89*row));os.unlink(f)
  return sum(px)>300
 def steps(s):
  d=s.fresh();d.press(D.SEQ);d.run(12)
  if 'Steps' in [f[0] for f in d.footer()]:d.footer_tap('Steps');d.run(15)
  s.assertEqual(d.page(),0x27);return d
 def test_steps_tap_sets_and_clears(s):
  """exp3e on hardware: a tap on a set step selected it instead of deleting it (emulator: every other tap was lost, the
  page jumped to 17 - raw 1.6.8 events 49/4A from nav_show). exp52d: tap on an empty step sets, tap on a set one clears."""
  d=s.steps();want=False
  for k in range(5):
   d.tap(320,160,hold=2,after=12);want=not want
   s.assertEqual(d.page(),0x27,'tap %d left the Steps page'%k);s.assertEqual(s.cell_lit(d,2),want,'tap %d: step 2 set=%s'%(k,not want))
  d.run(60);s.assertEqual(d.page(),0x27,'the Steps view did not stay')
 def test_steps_hold_keeps_step(s):
  """p171 s16 (07.12.: both Steps views alike, as msteps.c): hold >= 300 ms on a set step + release selects it and it
  STAYS selected (footer Deselect, step kept); a shorter touch (8 frames ~150 ms) is a tap and clears. Native threshold
  was 1000 ms (08166144, patched to 300 in build171). One frame here is ~19 ms of firmware time."""
  d=s.steps();d.tap(480,160,hold=2,after=12);s.assertTrue(s.cell_lit(d,3))
  snap=d.snapshot()
  d.tap(480,160,hold=20,after=12);s.assertTrue(s.cell_lit(d,3),'a 380 ms hold deleted the step')
  d.run(60);labels=[f[0] for f in d.footer()]
  s.assertIn('Deselect',labels,'a 380 ms hold did not leave the step selected: %s'%labels);s.assertTrue(s.cell_lit(d,3))
  d.restore(snap);d.tap(480,160,hold=8,after=12);s.assertFalse(s.cell_lit(d,3),'a 150 ms touch did not clear like a tap')
  s.assertNotIn('Deselect',[f[0] for f in d.footer()])
 def test_seq_cycle_oneshot_is_stable(s):
  """exp3e: SEQ pressed again on a one-shot hung between Euclid and Drummer and opened the pad overlay. Each state must stay
  for a second without a press, and the cycle (as exp52d in the 1.6.8 emulator: 27 Steps, 17 Seq, 27 Euclid, 27 Drummer,
  27 Steps) must come back to the start."""
  d=s.fresh();d.press(D.SEQ);d.run(15);first=state(d);seen=[first]
  for k in range(4):
   d.press(D.SEQ);d.run(15);a=state(d);d.run(60);b=state(d)
   s.assertEqual(a,b,'SEQ press %d: the view changed by itself %s -> %s'%(k+1,a,b));seen.append(b)
  s.assertEqual(seen[1][0],0x17,seen);s.assertEqual(seen[4],first,'cycle did not return: %s'%seen)
 def test_tracks_tap_selects_track(s):
  """exp3e: a tap on a Tracks column did not select the track (column events 7A/7B were raw 1.6.x numbers)"""
  d=s.fresh();d.press(D.INST);d.run(10);d.press(D.TRACKS);d.run(15);s.assertEqual(d.page(),0x02)
  d.tap(10+159+70,200,hold=2,after=20)
  s.assertEqual(d.call(GET_PROPERTY,D.MODEL+4,0x131),1,'selected track after tapping column 2')
 def test_mixer_strips_find_their_tracks(s):
  """exp3e: Mixer static. Column i is at +0x34+i*0x7FC in 1.7.1 (0x750 in 1.6.8); its +0x34 is the track handle that
  playground_ui.c mix_col reads"""
  d=s.fresh();d.press(D.MIXER);d.run(20);v=d.r(T.APPVIEW+0x2c);s.assertEqual(d.r(v),0x081af460)
  hs=[d.r(v+0x34+i*0x7fc+0x34) for i in range(2)]
  s.assertTrue(all(hs) and hs[0]!=hs[1],[hex(h) for h in hs])
  s.assertEqual(d.r(v+0x34+0x7fc),d.r(v+0x34),'column 2 is not the same class as column 1')
 def test_fx_footer_like_168(s):
  """maintainer: no 1.7.1 FX footer entries (X/Y Grid, FX Settings); the 1.6.8 line shows Mod FX | Send FX | XY Pads"""
  d=s.fresh();d.press(D.FX);d.run(15);s.assertEqual([f[0] for f in d.footer()],['Mod FX','Send FX','XY Pads'])
if __name__=='__main__':unittest.main()
