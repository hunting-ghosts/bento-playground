"""exp30 (26-27 Nov 2026; /tmp/exp30/PLAN.md and SEQ_AUTO_DESIGN.md), 1.6.8 only, on the whole emulated M4
(port/device168.py) with the real extension (tools/ext/port/build_ext.py against this build). Emulator evidence, not
hardware evidence; screens go to /tmp/exp30/shots. Addresses are written as int('...',16) so make_tree leaves them.

- Held step (one-shot Steps view) / selected note (piano Event tab): Event | Velocity | Prob (tap) | Offset | - | Ratchet
  (tap: Shape) | Lock 1 | Lock 2 and Note | Velocity | Prob | Start | Length | Ratchet | Lock 1 | Lock 2.
- Prob tap: step -> ratchet -> lock condition; Ratchet: Count, tap -> Shape (Flat, Fade/Swell 25..100).
- Merged Seq view: one row, Lane Off = Seq tab, Lane A-D = Auto tab on that lane; Quant Off = Snap off.
- Double Seq doubles lanes A-D on a one-shot track as well (exp10 feature, checked again).
- Snare tearing candidate: M7 MPU region 9 covers 60000000..7FFFFFFF as Device (stock: 8 KB)."""
import sys as _s,pathlib as _p;_s.path.insert(0,str(next(p for p in _p.Path(__file__).resolve().parents if (p/'eu4_work/integration/native_ids.py').exists())/'eu4_work/integration'));import native_ids as N
import os,sys,json,struct,subprocess,tempfile,unittest
from pathlib import Path
KEEP=[]
if N.BENTO_FW>=168:
 sys.path.insert(0,str(Path(__file__).resolve().parent/'port'));import device168 as D;sys.path.pop(0)
SHOTS=Path('/tmp/exp30/shots')
REG=int('30032de4',16);INSPECT=int('24048d80',16)
COUNT,SHAPE,EVENT,RPROB=0x9f,0xa0,0xa1,0xa5
PROB,LOCKREAD,MCOND,NOTE,VEL,START,LEN=0x182,0x197,0x196,0x183,0x181,0x17d,0x17e
QUANT,LANE,BARS,STEPCOUNT,QSIZE,SNAP=0x91,0x92,0x175,0x62,0x68,0x61
DETENT=12800
def repo():
 for c in [os.environ.get('BENTO_REPO','')]+[str(p) for p in Path(__file__).resolve().parents]:
  if c and (Path(c)/'tools/ext/port/build_ext.py').exists():return Path(c)
 raise unittest.SkipTest('tools/ext/port/build_ext.py not found (set BENTO_REPO)')
def build_dir():return Path(D.image_path()).parent
_EXT=[]
def ext_bin():
 if os.environ.get('EXT_BIN'):return D.read_ext(os.environ['EXT_BIN'])
 if not _EXT:
  out=Path(tempfile.mkdtemp())/'ext.bin';subprocess.run([sys.executable,str(repo()/'tools/ext/port/build_ext.py'),'--build',str(build_dir()),'--out',str(out)],check=True,capture_output=True);_EXT.append(D.read_ext(out))
 return _EXT[0]
def syms():return json.loads((build_dir()/'manifest.json').read_text())['ui_symbols']
def boot(melodic=False,ext=True):
 tr=[('wttrack','Bass'),('samtrack','Kit')] if melodic else [('samtrack','Kit'),('wttrack','Bass')]
 files={'Projects/Demo/project.xml':D.project(tr)}
 if ext:files['Playground/ext.bin']=ext_bin()
 d=D.Device168(Path(D.image_path()).read_bytes(),files);KEEP.append(d);d.boot();d.run(200);return d
def hold(d,x,top,frames):
 rec=bytearray(0x40);struct.pack_into('<H',rec,0,1);struct.pack_into('<hhB',rec,4,x,480-top,0)
 for _ in range(frames):d.frame(bytes(rec))
def shot34(d,name):Path('/tmp/exp34/shots').mkdir(parents=True,exist_ok=True);d.full_repaint();d.shot('/tmp/exp34/shots/'+name)
def shot(d,name):SHOTS.mkdir(parents=True,exist_ok=True);d.full_repaint();d.shot(str(SHOTS/name))
def h16(d,a):b=d.u.mem_read(a,2);return b[0]|b[1]<<8
def step_view(d):return d.call(syms()['step_current_view']|1)
def piano_view(d):return d.call(syms()['piano_current_view']|1)
def drum_keys(d):v=step_view(d);return [(h16(d,v+int('113ac',16)+2*i),d.r(v+int('113bc',16)+4*i)) for i in range(8)]
def piano_keys(d):v=piano_view(d);return [(h16(d,v+int('11bcc0',16)+2*i),d.r(v+int('11bcd0',16)+4*i)) for i in range(8)]
def held_drum(d):
 d.press(D.SEQ);d.run(10);d.footer_tap('Steps');d.run(6)
 for x in (82,241,400,559):d.tap(x,118);d.run(3)          # steps 1-4 on pad 1
 hold(d,82,118,90);d.run(5)
def note_word(d,step):
 v=step_view(d);c=d.r(v+int('113dc',16))
 for i in range(d.r(c+int('3000',16))):
  e=[d.r(c+i*24+4*k) for k in range(6)]
  if (e[0]&255)==1 and abs(e[1]-step*960)<=480:return e[5]
def ratchet(d,word):return d.call(syms()['locks_ratchet_get']|1,word)
@unittest.skipUnless(N.BENTO_FW>=168,'1.6.8 only')
class HeldStep(unittest.TestCase):
 def test_one_shot_layout_taps_and_ratchet(self):
  d=boot();held_drum(d);k=[x[0] for x in drum_keys(d)]
  self.assertEqual(k[:6],[EVENT,0x181,PROB,0x18a,0,COUNT],'Event | Velocity | Prob | Offset | - | Ratchet')
  self.assertEqual(drum_keys(d)[0][1],1,'Event shows the step number')
  shot(d,'oneshot_held.png')
  d.turn(5,DETENT);d.run(5);d.turn(5,DETENT);d.run(5);self.assertEqual(drum_keys(d)[5],(COUNT,3),'Count one per detent')
  self.assertEqual(ratchet(d,note_word(d,0))&7,2,'3 hits stored')
  d.tap(880,40);d.run(30);self.assertEqual(drum_keys(d)[5][0],SHAPE,'tap: Shape')
  for _ in range(7):d.turn(5,DETENT);d.run(5)
  r=ratchet(d,note_word(d,0));self.assertEqual(((r>>3)&3,(r>>8)&127),(2,75),'Swell 75 (index 7)')
  shot(d,'oneshot_ratchet_swell.png')
  d.tap(404,40);d.run(30);self.assertEqual(drum_keys(d)[2][0],RPROB,'Prob tap: Ratchet Prob')
  d.tap(404,40);d.run(30);self.assertEqual(drum_keys(d)[2][0],LOCKREAD,'Lock Prob')
  shot(d,'oneshot_lock_prob.png')
  d.tap(404,40);d.run(30);self.assertEqual(drum_keys(d)[2][0],PROB,'back to Step Prob')
 def test_event_moves_through_the_hits_of_the_pad(self):
  d=boot();held_drum(d)
  seen=[]
  for delta in (1,1,1,1,-1,-1,-1,-1):d.turn(0,delta*DETENT);d.run(8);seen.append(d.r(INSPECT+16))
  self.assertEqual(seen,[1,2,3,3,2,1,0,0],'next / previous hit, staying at the ends (no 1 <-> 256 wrap)')
 def test_old_depth_kept_until_turned(self):
  d=boot();held_drum(d);v=step_view(d)
  d.turn(5,DETENT);d.run(5)
  w=note_word(d,0);r=ratchet(d,w);nr=d.call(syms()['locks_ratchet_pack']|1,2,1,60,0)
  self.assertEqual(d.call(syms()['rt_ui_value']|1,d.call(syms()['locks_ratchet_word']|1,w,nr),1),2,'60 % shows as the nearest (Fade 50); kept until turned')
 def test_melodic_layout(self):
  d=boot(melodic=True);d.press(D.SEQ);d.run(10);d.footer_tap('Steps');d.run(6)
  d.tap(250,200);d.run(10);k=[x[0] for x in piano_keys(d)]
  self.assertEqual(k[:6],[NOTE,VEL,PROB,START,LEN,COUNT],'Note | Velocity | Prob | Start | Length | Ratchet')
  n=piano_keys(d)[0][1];d.turn(0,DETENT);d.run(10);self.assertEqual(piano_keys(d)[0][1],n+1,'encoder 1 turns the Note')
  sl=piano_view(d)+int('55f0',16)+int('38',16)+3*int('468',16)
  s0=d.r(sl+int('a0',16));d.turn(3,DETENT);d.run(10);self.assertGreater(d.r(sl+int('a0',16)),s0,'Start in slot 4 moves the note')
  self.assertEqual(d.r(sl+int('454',16)),16,'Start keeps the clip range (16 steps), not the registry range')
  d.turn(5,DETENT);d.run(10);d.tap(880,40);d.run(30);self.assertEqual(piano_keys(d)[5][0],SHAPE)
  d.tap(404,40);d.run(30);d.tap(404,40);d.run(30);self.assertEqual(piano_keys(d)[2][0],LOCKREAD,'Lock Prob')
  shot(d,'melodic_selected_note.png')
@unittest.skipUnless(N.BENTO_FW>=168,'1.6.8 only')
class MergedSeq(unittest.TestCase):
 def test_footer_lane_quant_length(self):
  d=boot(melodic=True);d.press(D.SEQ);d.run(10)
  self.assertEqual([f[0] for f in d.footer()],['Steps','Seq','Chord','Euclid','Stepper','Select'])   # exp38: Stepper in the default ext.bin
  d.tap(250,200);d.run(6);d.footer_tap('Seq');d.run(10);v=piano_view(d)
  self.assertEqual(d.b(v+int('125dac',16)),1);k=piano_keys(d)
  self.assertEqual([x[0] for x in k],[0x17c,0,0,0x60,BARS,QUANT,0,LANE]);self.assertEqual(k[3][1],10,'exp33 (item 19): encoder 4 = Step Len (1/16)');self.assertEqual(k[7][1],0,'Lane Off')
  shot(d,'seq_lane_off.png')
  seq=d.r(v+int('11cd00',16))
  d.turn(5,DETENT);d.run(10);self.assertEqual((d.prop(seq,SNAP),d.prop(seq,QSIZE)),(1,2))
  for _ in range(3):d.turn(5,-DETENT);d.run(10)
  self.assertEqual(d.prop(seq,SNAP),0,'lowest Quant = Snap off')
  d.turn(7,DETENT);d.run(10);self.assertEqual(d.b(v+int('125dac',16)),2,'Lane A = Auto tab');k=piano_keys(d)
  self.assertEqual((k[4][0],k[5][0],k[7]),(BARS,QUANT,(LANE,1)))
  shot(d,'seq_lane_a.png')
  d.tap(720,40);d.run(30);self.assertEqual(piano_keys(d)[4][0],STEPCOUNT,'Length tap: single steps')
  d.turn(7,-DETENT);d.run(10);self.assertEqual(d.b(v+int('125dac',16)),1,'Lane Off = Seq tab')
 def test_lane_off_event_selects_notes(self):
  d=boot(melodic=True);d.press(D.SEQ);d.run(10)
  for x,y in ((250,200),(400,250),(600,150)):d.tap(x,y);d.run(8)
  d.footer_tap('Seq');d.run(10);v=piano_view(d);g=v+int('38',16)
  def sel():d.w(int('20010700',16),0);d.call(int('08176ed0',16)|1,g,0,int('20010700',16));return d.r(int('20010700',16))
  before=sel();d.turn(0,-DETENT);d.run(10);after=sel()
  self.assertTrue(before and after and after!=before,'Event selected the previous note');shot(d,'seq_event_previous_note.png')
 def test_without_extension_native_tabs(self):
  d=boot(melodic=True,ext=False);d.press(D.SEQ);d.run(10);d.footer_tap('Seq');d.run(10)
  self.assertEqual(piano_keys(d)[0][0],QSIZE,'native Seq tab row without ext.bin')
@unittest.skipUnless(N.BENTO_FW>=168,'1.6.8 only')
class DoubleAndMpu(unittest.TestCase):
 def test_double_one_shot_lanes(self):
  d=boot();d.press(D.SEQ);d.run(10);d.footer_tap('Steps');d.run(6);d.tap(82,118);d.run(6)
  h=d.sequence(0)
  for p in range(16):d.set_lane(h,0,p,(p+1)*10)
  d.tap(*D.BURGER);d.run(6);d.tap(828,266);d.run(10);h=d.sequence(0)   # exp44: burger 3 x 3 (Double Seq row 1 of 3)
  self.assertEqual(d.prop(h,STEPCOUNT),32);self.assertEqual(d.lane(h,0,32),[(p%16+1)*10 for p in range(32)])
 def test_m7_mpu_region_9(self):
  img=Path(D.image_path()).read_bytes();a=int('0804fafc',16)-int('08040000',16)
  from keystone import Ks,KS_ARCH_ARM,KS_MODE_THUMB
  k=Ks(KS_ARCH_ARM,KS_MODE_THUMB)
  new=bytes(k.asm('mov.w r1,#0x60000000; mov r0,sp; str r4,[sp,#0xc]; str r1,[sp,#4]; movs r1,#28; strb r1,[r0,#8]; movs r1,#9; strb r1,[r0,#1]; nop',int('0804fafc',16))[0])
  self.assertEqual(img[a:a+20],new,'region 9 = 512 MB with its stock Device attributes')
@unittest.skipUnless(N.BENTO_FW>=168,'1.6.8 only')
class SeqLen(unittest.TestCase):
 """exp34 (plan items 1b and 2). Turning Length in the Seq view made the sound drop out for seconds: a quick turn
 down arrives with the native acceleration and every value <= 0 was taken as Open (Step Count 0); an Open clip loops
 after its Quant Size (M7 08060644, 1.6.8), so only its first bar went on playing. The encoder is "Seq Len" (one title,
 no flicker), its value "x bars" (turn) or "x steps" (after a tap), Step Count x Step Len in both Snap Modes, and Open
 only from exactly 1 bar / 1 step on purpose. Emulator + M7 model (test_drummer.M7All)."""
 def setUp(self):
  d=self.d=boot(melodic=True);d.press(D.SEQ);d.run(10)
  for x,y in ((250,200),(400,250),(600,150),(800,200)):d.tap(x,y);d.run(8)
  d.footer_tap('Seq');d.run(10);self.v=piano_view(d);self.seq=d.r(self.v+int('11cd00',16))
 def title(self):return self.d.text(self.v+int('55f0',16)+int('38',16)+4*int('468',16)+int('3c8',16)+int('31',16),24)
 def value(self):return self.d.text(self.v+int('55f0',16)+int('38',16)+4*int('468',16)+int('a8',16)+int('31',16),24)
 def length(self,n):
  d=self.d;e=int('20010600',16)
  for i,w in enumerate((int('d7',16),self.seq,0x62,n,0)):d.w(e+4*i,w)
  d.call(D.MODEL_POST,D.MODEL,e);d.run(10);d.turn(5,DETENT);d.run(4);d.turn(5,-DETENT);d.run(10)  # a header rebuild (Quant there and back)
 def test_title_values_and_snap_modes(self):
  d=self.d;self.length(64);self.assertEqual((self.title(),self.value()),('Seq Len','4 bars'));shot34(d,'seq_len_4_bars.png')
  for n,t in ((16,'1 bar'),(32,'2 bars'),(20,'20 steps')):self.length(n);self.assertEqual((self.title(),self.value()),('Seq Len',t))
  self.assertEqual(d.prop(self.seq,QSIZE),8,'exp52: 20 steps of 1/16 are no whole bar: Quant follows the Step Len (1/16)')
  self.length(16)
  for _ in range(12):d.turn(5,-DETENT);d.run(10)   # exp52: from 1/16 down to Off
  self.assertEqual(d.prop(self.seq,SNAP),0,'Snap Mode Off');self.length(16);self.assertEqual(self.value(),'1 bar','16 steps of 1/16 = 1 bar with Snap Off too')
  self.length(64);self.assertEqual(self.value(),'4 bars')
  d.tap(720,40);d.run(30);self.assertEqual((self.title(),self.value()),('Seq Len','64 steps'));shot34(d,'seq_len_64_steps.png')
 def test_title_stays_while_turning(self):
  d=self.d;self.length(16);seen=set()
  for k in range(6):
   d.turn(4,DETENT,frames=0)
   for _ in range(8):d.run(1);seen.add(self.title())
  self.assertEqual(seen,{'Seq Len'},'one stable title (exp33 flickered Length / Bars)')
 def test_quick_turn_down_never_opens(self):
  import test_drummer as T
  d=self.d;bass=d.tracks()[0][0];self.length(64);m7=T.M7All(d);KEEP.append(m7)
  for _ in range(16):d.turn(4,-DETENT,frames=0)                                       # a quick turn: accelerated records
  d.run(10);n=d.prop(self.seq,0x62);self.assertGreaterEqual(n,16,'a quick turn stops at 1 bar, never Open')
  self.assertNotIn(0,[x[3] for x in m7.log if x[0]=='3e' and x[2]==0x62])
  self.assertTrue(all(x[1]==bass and x[4]==0 for x in m7.log if x[0]=='3e' and x[2]==0x62),'track handle + row')
  self.assertEqual([x for x in m7.log if x[0]=='note'],[],'a length change sends no note records')
  self.length(16)
  for _ in range(3):d.turn(4,-DETENT);d.run(30)
  self.assertEqual(d.prop(self.seq,0x62),0,'from exactly 1 bar the third detent down is Open (on purpose)')
  self.length(64);d.tap(720,40);d.run(30)
  for _ in range(16):d.turn(4,-DETENT,frames=0)
  d.run(10);self.assertEqual(d.prop(self.seq,0x62),1,'single steps: a quick turn stops at 1 step')
 def test_shorter_length_keeps_the_notes_before_the_end_playing(self):
  """M7 model: a clip of 3 bars plays at step 20; Seq Len one detent down = 2 bars: the notes of steps 20..31 still play in this pass."""
  import test_drummer as T
  d=self.d;bass=d.tracks()[0][0];self.length(48);m7=T.M7All(d);KEEP.append(m7)
  node=int('20010100',16);d.w(node,0);d.call(int('0812eedc',16)|1,d.r(D.MODEL),self.seq,node);cont=d.r(node)+12
  ns=[tuple(d.r(cont+i*24+4*k) for k in range(6)) for i in range(d.r(cont+int('3000',16)))]
  extra=[(1|60<<16,960*s_,240,900+s_,100<<16,0) for s_ in range(0,48,2)]
  m7.seed(bass,0,ns+extra,48);key=(bass,0);m7.play_to(key,20*960,0)
  d.turn(4,-DETENT);d.run(30)
  self.assertEqual(m7.count[key],32,'2 bars reached the audio core (track + row)')
  m7.play_to(key,32*960,0);got=sorted(x[0] for x in m7.heard[key][0] if x[1]==60)
  self.assertEqual(got,list(range(0,32,2)),'every note before the new end played in this pass')


EC_ADDR=int('24041fc0',16);CHORD_PUB=44704;CHORD_KEYS=46048   # EuBank (live_shared.h): ChordPub, ChordOwn.keys; bank 46080 bytes
def publish_keys(d,owner,roots,notes):
 """What the audio core's keyboard-pad wrappers publish (live_audio.cpp keys_publish): held roots and their notes under the
 track handle and bank epoch, behind an even serial. The emulator runs the M4 only, so the test writes it."""
 b=d.r(EC_ADDR+4);assert d.r(EC_ADDR+8)==46080;s=(d.r(b+CHORD_PUB)+2)&~1;r=[0]*4;n=[0]*4
 for p in roots:r[p>>5]|=1<<(p&31)
 for p in notes:n[p>>5]|=1<<(p&31)
 for i in range(4):d.w(b+CHORD_KEYS+4*i,r[i]);d.w(b+CHORD_KEYS+16+4*i,n[i])
 d.w(b+CHORD_PUB+24,owner);d.w(b+CHORD_PUB+28,d.r(b));d.w(b+CHORD_PUB,s)
@unittest.skipUnless(N.BENTO_FW>=168,'1.6.8 only')
class LitKeys(unittest.TestCase):
 """exp35 (plan item 1): the piano roll's keyboard lights the key of every note held on the pads (roots and chord
 tones, as on Perform) in the track colour and goes back to normal on release; the grid does not change; another track's
 notes light nothing; a full repaint (scroll) keeps the lit keys; without ext.bin nothing changes."""
 def setUp(self):
  d=self.d=boot(melodic=True);d.press(D.SEQ);d.run(10);d.footer_tap('Seq');d.run(10)
  v=piano_view(d);self.g=v+int('38',16);self.owner=d.r(v+int('11cd08',16));d.full_repaint();d.run(3);self.s0=d.screen()
 def rows(self):
  d,g=self.d,self.g;n=d.r(g+int('44',16));first=d.r(g+int('4f4',16));ys=[d.r(g+int('4fc',16)+4*k) for k in range(n+1)]
  return {first+k:(480-ys[k+1],480-ys[k]) for k in range(n)}
 def lit(self,s):
  import numpy as np
  c=self.d.b(self.g+int('5274',16));return {p for p,(t,b) in self.rows().items() if int((s[t:b,20:140]==c).sum())>(b-t-2)*100}
 def test_held_notes_light_and_release_restores(self):
  d=self.d;publish_keys(d,self.owner,[48],[48,52,55]);d.run(3);s1=d.screen()
  self.assertEqual(self.lit(s1),{48,52,55},'C major chord from one pad: C3 E3 G3');shot34x(d,'exp35_lit_keys_chord.png')
  self.assertTrue((s1[:,143:]==self.s0[:,143:]).all(),'the grid and the header do not change')
  t,b=self.rows()[48];self.assertGreater(int((s1[t:b,16:60]==int('f3',16)).sum()),20,'the C3 name stays on the lit key')
  publish_keys(d,self.owner,[48,60],[48,52,55,60,64,67]);d.run(3);self.assertEqual(self.lit(d.screen()),{48,52,55,60},'two pads (C4 E4 G4: only C4 on screen)')
  d.full_repaint();d.run(2);self.assertEqual(self.lit(d.screen()),{48,52,55,60},'a full repaint keeps them')
  publish_keys(d,self.owner,[],[]);d.run(3);self.assertTrue((d.screen()==self.s0).all(),'released: exactly the native keyboard again')
  publish_keys(d,self.owner+1,[50],[50]);d.run(3);self.assertTrue((d.screen()==self.s0).all(),'another track lights nothing')
 def test_scrolled_rows(self):
  d=self.d;publish_keys(d,self.owner,[57],[57]);d.run(3);self.assertEqual(self.lit(d.screen()),{57})
  before=self.rows()
  for y in range(150,330,15):                  # a drag on the keyboard scrolls the rows (native, as exp34 measured)
   rec=bytearray(0x40);struct.pack_into('<H',rec,0,1);struct.pack_into('<hhB',rec,4,60,480-y,0);d.frame(bytes(rec))
  d.run(8)
  r=self.rows();self.assertNotEqual(r,before,'scrolled');self.assertEqual(self.lit(d.screen()),{57} & set(r),'after a scroll: only what is on screen, at its new row')
def shot34x(d,name):Path('/tmp/exp35/shots').mkdir(parents=True,exist_ok=True);d.full_repaint();d.shot('/tmp/exp35/shots/'+name)

if __name__=='__main__':unittest.main(verbosity=2)
