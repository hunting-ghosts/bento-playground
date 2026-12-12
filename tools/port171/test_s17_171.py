"""p171 session 17 (exp3k): the maintainer's exp3j hardware findings that the M4 emulator can show, each as a test on the build
(BENTO_FULL171 = a full build dir with bento1.bin/ext.bin/ext_ovl.bin/m7core.bin; its workspace manifest gives the symbols).
Not hardware evidence. GPL-3.0-or-later."""
import os,sys,json,unittest
from pathlib import Path
H=Path(__file__).resolve().parent;sys.path.insert(0,str(H.parents[1]/'eu4_work/integration/port'));sys.path.insert(0,str(H))
import device171 as D,test_exp3_171 as T
FULL=Path(os.environ.get('BENTO_FULL171','work/exp3k/full'));T.OUT=FULL
SYM=json.load(open(os.environ.get('BENTO_MANIFEST171',str(FULL.parent/'fullw/out/manifest.json'))))['ui_symbols']
MODEL=0x30025ae0;ROOT=0x30037248;CELL=0x470
def slot_text(d,v,i,label):return d.text(v+0x55f0+0x38+i*CELL+(0x3c8 if label=='title' else 0xa8)+0x31,24)
class S17(unittest.TestCase):
 @classmethod
 def setUpClass(c):c.d=T.boot();c.snap=c.d.snapshot()
 def setUp(s):s.d.restore(s.snap)
 def test_a_seq_len_tap_one_shot(s):
  """exp3j: a tap on Seq Len of a ONE-SHOT clip did nothing (seqview.c op 3 compared with a = 0); now bars -> steps"""
  d=s.d;d.press(11);d.run(12);d.tap(320,160);d.run(6);d.press(11);d.run(20)
  v=d.call(SYM['piano_current_view'],0) or d.r(ROOT+0x2c);s.assertEqual(d.b(MODEL+0x12c),0x17)
  s.assertEqual((slot_text(d,v,4,'title'),slot_text(d,v,4,'value')),('Seq Len','1 bar'))
  d.tap(720,40,hold=12,after=40);s.assertEqual(slot_text(d,v,4,'value'),'16 steps')
 def test_a_seq_len_tap_melodic(s):
  d=s.d;d.press(9);d.run(6);d.press(11);d.run(12);d.tap(250,200);d.run(6);d.footer_tap('Seq');d.run(12)
  v=d.call(SYM['piano_current_view'],0);d.tap(720,40,hold=12,after=40);s.assertEqual(slot_text(d,v,4,'value'),'16 steps')
 def perform(s):
  d=s.d;d.press(7);d.run(12);d.footer_tap('Perform');d.run(12);p=d.r(d.call(SYM['perf_state_slot'],0));return d,p
 def test_h_rate_tap_shows_gate(s):
  """exp3j: a tap on Rate did not show Gate (refresh re-reads values only); now the page is built again"""
  d,p=s.perform();bar=lambda:d.r(p+8)+0x2470
  s.assertEqual(d.r(bar()+0x38+2*CELL+0x9c)&0xffff,0xaa)
  d.tap(400,40,hold=10,after=20);s.assertEqual(d.r(bar()+0x38+2*CELL+0x9c)&0xffff,0xb3,'Gate')
  d.tap(400,40,hold=10,after=20);s.assertEqual(d.r(bar()+0x38+2*CELL+0x9c)&0xffff,0xaa,'Rate again')
 def test_g_second_row_tap_focuses(s):
  """exp3j: tapping the second Perform row did nothing (exp17 range 149..219, the row is at 77..147 since exp44)"""
  d,p=s.perform();g=d.r(p+8)+0x9118
  d.press(1);d.run(10);s.assertEqual(d.r(g+0x39c),1,'Up: top row')
  d.tap(640,110,hold=10,after=20);s.assertEqual(d.r(g+0x39c),0,'tap on the second row focuses it')
  d.tap(640,40,hold=10,after=20)
 def test_c_slow_horizontal_slide_paints(s):
  """exp3j: a slow left -> right slide over empty melodic steps set nothing (the first wide cell became a 300 ms hold)"""
  d=s.d;d.press(9);d.run(6);d.press(11);d.run(12)
  rec=lambda x,t:(lambda r:(r.__setitem__(slice(0,2),(1).to_bytes(2,'little')),r.__setitem__(slice(4,6),x.to_bytes(2,'little',signed=True)),r.__setitem__(slice(6,8),(480-t).to_bytes(2,'little',signed=True)),bytes(r))[-1])(bytearray(0x40))
  before=d.screen().copy()
  for k in range(81):d.frame(rec(82+k*4,120))   # 4 px a frame: 80 px (the first cell's half width) after 20 frames = 320 ms
  d.run(20);after=d.screen()
  lit=[c for c in range(4) if (after[100:150,6+c*159+20:6+c*159+100]!=before[100:150,6+c*159+20:6+c*159+100]).any()]
  s.assertGreaterEqual(len(lit),3,'cells changed by the slide: %s'%lit)
 def test_f_chord_type_dots(s):
  """exp3j: no tap dots under Chord type (a tap switches to Progression); now the header slot marks (n=2)"""
  d=s.d;d.press(9);d.run(6);d.press(11);d.run(12);d.footer_tap('Chord');d.run(20);x=d.screen()
  bg=int(x[61,84]);s.assertNotEqual(int(x[61,77]),bg,'first dot under Chord type');s.assertNotEqual(int(x[61,91]),bg,'second dot')
  s.assertNotEqual(int(x[61,77]),int(x[61,91]),'one dot active (white), one grey')
if __name__=='__main__':unittest.main()
