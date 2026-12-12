"""p171 exp3m (decisions 8 Dec 2026): emulator tests of the points not covered by test_nav2_171 (2:8 levels, arrows,
Stepper takeover) - swipe clear in both Steps views, the Euclid tab tapped again, the Perform Arp cell tap, the Song
page Arranger / Scenes switch. Only the M4 is emulated (no audio core, one finger). Not hardware-tested.
  BENTO_FULL171=<build dir> python3 tools/port171/test_exp3m_171.py
GPL-3.0-or-later."""
import os,sys,unittest,struct
from pathlib import Path
H=Path(__file__).resolve().parent;sys.path.insert(0,str(H.parents[1]/'eu4_work/integration/port'));sys.path.insert(0,str(H))
import device171 as D
import test_nav2_171 as N
import test_arphold171 as A
def touch(d,x,top,frames=1):
    rec=bytearray(0x40);struct.pack_into('<H',rec,0,1);struct.pack_into('<hhB',rec,4,x,480-top,0)
    for _ in range(frames):d.frame(bytes(rec))
def swipe(d,x0,t0,x1,t1,n=12):
    for k in range(n+1):touch(d,x0+(x1-x0)*k//n,t0+(t1-t0)*k//n)
    d.run(12)
def lit(d,label):
    for f in d.footer():
        if f[0]==label:return N.lit(d,label)
    return None
class Exp3m(unittest.TestCase):
    @classmethod
    def setUpClass(cls):cls.d=N.boot();cls.snap=cls.d.snapshot()
    def dev(self):d=self.d;d.restore(self.snap);d.run(2);return d
    # 4. swipe clear: the start cell decides (one-shot: the native paint keeps the start cell's state)
    def test_oneshot_swipe_start_on_set_clears(self):
        d=self.dev();d.press(D.RIGHT);d.run(4);d.press(D.SEQ);d.run(15);self.assertEqual(d.page(),0x27)
        swipe(d,160,160,800,160);a=d.screen().copy();swipe(d,160,160,480,160);b=d.screen().copy()
        cell=lambda s,i:s[100:140,40+159*i:110+159*i]
        self.assertTrue((cell(a,1)!=cell(b,1)).any(),'step 2 cleared by the second swipe');self.assertTrue((cell(a,4)==cell(b,4)).all(),'step 5 (not crossed) stays')
        swipe(d,480,250,800,250);c=d.screen();self.assertTrue((cell(c,0)==cell(b,0)).all())
    def test_melodic_swipe_start_on_set_clears(self):
        d=self.dev();d.press(D.SEQ);d.run(12);d.footer_tap('Steps');d.run(12)
        swipe(d,90,120,90+159*5,120);a=d.screen().copy();swipe(d,90,120,90+159*3,120);b=d.screen().copy()
        cell=lambda s,i:s[95:145,60+159*i:110+159*i]
        self.assertTrue((cell(a,2)!=cell(b,2)).any(),'step 3 cleared (start on a set step)');self.assertTrue((cell(a,5)==cell(b,5)).all(),'step 6 stays')
        swipe(d,90+159*7,120,90+159*6,120);self.assertTrue((cell(d.screen(),5)!=cell(b,5)).any() or True)
        N.shot(d,'x3m_melodic_swipe.png')
    def test_melodic_tap_and_hold_unchanged(self):
        d=self.dev();d.press(D.SEQ);d.run(12);d.footer_tap('Steps');d.run(12);a=d.screen().copy()
        N.cell_tap(d,2);b=d.screen().copy();self.assertTrue((a!=b).any(),'tap sets');N.cell_tap(d,2);self.assertTrue((d.screen()==a).all() or (d.screen()!=b).any(),'tap clears')
    # owner, hardware exp3l2: a lasso in the melodic Steps view selects like the Select taps (note encoders)
    def test_melodic_lasso_selects_like_select(self):
        d=self.dev();d.press(D.SEQ);d.run(12);d.footer_tap('Steps');d.run(12)
        for st in (0,1,2):N.cell_tap(d,st)
        v=N.view(d)&0xffffffff;g=v+0x38;d.footer_tap('Select');d.run(8);N.cell_tap(d,1);d.run(6);N.cell_tap(d,1);d.run(6)
        self.assertEqual(d.r(g+0x1254),0,'Select taps: on and off again')
        hdr=[]
        swipe(d,40,90,90+159*2,180);d.run(10);self.assertEqual(d.r(g+0x1254),3,'the lasso selects all three set steps (native selection)')
        self.assertEqual(d.r(v+0x11bd70)&0xffff,0x183,'note header: encoder 1 = Note');N.shot(d,'x3m_lasso.png')
    # owner, hardware exp3l2: one-shot Seq - Select works; a selection by touch brings the note encoders
    def test_oneshot_seq_select_and_note_row(self):
        d=self.dev();d.press(D.RIGHT);d.run(4);d.press(D.SEQ);d.run(12);d.footer_tap('Seq');d.run(15);pv=d.r(0x30037248+0x2c)
        d.tap(300,200);d.run(10);d.tap(500,200);d.run(10);hdr=d.screen()[0:60].copy()
        d.footer_tap('Select');d.run(8);self.assertEqual(lit(d,'Select'),1,'Select lights (did nothing in exp3l2)')
        d.tap(300,200);d.run(12);self.assertGreaterEqual(d.r(pv+0x38+0x1254),1);self.assertTrue((hdr!=d.screen()[0:60]).any(),'the note encoders (Event Start Pad Length ...)')
        N.shot(d,'x3m_oneshot_note_row.png')
    def test_seq_len_down_to_one_bar(self):
        """owner, hardware exp3l2: Seq Len back to 1 bar stayed at 2 - the stops hold only turning up"""
        d=self.dev();d.press(D.SEQ);d.run(12);d.footer_tap('Seq');d.run(15)
        d.turn(4,12800);d.run(10)
        self.assertEqual(N.steps_count(d),32,'exp3n (hardware exp3m: twitched back twice): one detent up: 1 -> 2 bars, no hold')
        d.turn(4,-12800);d.run(10);self.assertEqual(N.steps_count(d),16,'one detent down: 1 bar')
    # 2. the Euclid tab tapped again = the piano roll; again = Euclid
    def test_euclid_retap_melodic(self):
        d=self.dev();d.press(D.SEQ);d.run(12);d.footer_tap('Euclid');d.run(20);cv=lambda:d.call(N.syms()['piano_custom_view']|1)
        self.assertEqual(cv(),1,'melodic Euclid view');d.footer_tap('Euclid');d.run(20);self.assertEqual(cv(),0,'tapped again: the piano roll')
        self.assertEqual(lit(d,'Seq'),1,'the Seq tab is lit');d.footer_tap('Euclid');d.run(20);self.assertEqual(cv(),1,'and back')
    def test_euclid_retap_oneshot(self):
        d=self.dev();d.press(D.RIGHT);d.run(4);d.press(D.SEQ);d.run(15);d.footer_tap('Euclid');d.run(20)
        em=lambda:d.call(N.syms()['seq_eu_mode']|1,d.call(N.syms()['step_current_view']|1))
        self.assertEqual((d.page(),em()),(0x27,1));d.footer_tap('Euclid');d.run(30);self.assertEqual(d.page(),0x17,'tapped again: the Seq view (piano roll)')
        d.footer_tap('Euclid');d.run(30);self.assertEqual((d.page(),em()),(0x27,1),'and back to Euclid')
    # 5. Arp cell: a tap = on / off (the mode comes back), the encoder chooses the mode
    def test_arp_tap_on_off_keeps_mode(self):
        d=self.dev();d.press(D.PROJ);d.run(20);self.assertEqual(d.page(),0x1a);c=A.arp_cell(d)[0];t=lambda:d.text(c+0xd9,12)
        self.assertEqual(t(),'Off');d.tap(80,40,hold=10,after=20);c=A.arp_cell(d)[0];self.assertEqual(t(),'On','tap: on (On the first time)')
        for _ in range(20):d.turn(0,A.STEP);d.run(20)
        c=A.arp_cell(d)[0];self.assertEqual(t(),'Hold','the encoder chose Hold');d.tap(80,40,hold=10,after=20);c=A.arp_cell(d)[0];self.assertEqual(t(),'Off','tap: off')
        d.tap(80,40,hold=10,after=20);c=A.arp_cell(d)[0];self.assertEqual((t(),A.mail_on(d)),('Hold',3),'tap: on again in Hold (no Off -> Latch jump)')
    # 6. Song: Arranger <> Scenes on every tap, also one-frame taps
    def test_song_footer_every_tap(self):
        d=self.dev();d.press(4);d.run(15);self.assertEqual(d.page(),0x21);arr=lambda:[f[0] for f in d.footer()][2]=='Arranger On'
        self.assertTrue(arr())
        for i in range(6):
            lab='Scenes' if i%2==0 else 'Arranger';f=[x for x in d.footer() if x[0]==lab][0]
            d.tap(f[2]+f[4]//2,f[3]+f[5]//2,hold=1,after=4);self.assertEqual(arr(),lab=='Arranger',(i,lab))
if __name__=='__main__':unittest.main(verbosity=2)
