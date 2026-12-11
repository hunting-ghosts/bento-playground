"""exp28/exp29/exp31 Drummer (SD-card extension, tools/ext/port/drummer_view.c; resident hooks port/ext_ui.c ext_drum), 1.6.8
only, on the whole emulated M4 (port/device168.py). Emulator evidence, not hardware evidence.

exp31 (hardware video of exp30): the Drummer is explicit On / Off per clip (burger), has its own stable 8-bar
phrase, rewrites the rest of the playing bar at once after a settings change, writes a bar only when its content changes,
sets the clip length the way the native Step Count encoder does (model post D7 -> the audio core gets track handle + row)
and shows ONE bar with the hits that come in / drop out next. Screens go to /tmp/exp31/shots.

The emulator has no M7 and no transport. exp29: the Drummer reads the play position exactly where the native step view
reads its playhead (081336B0 -> the M7 per-track play record, shared block +4888 + 16 x track: step, playing row); the
tests write that record (step -1 = stopped, as the step view's own check treats it) and so drive the bar writer step by
step. Whether the device's M7 fills that record while playing is not shown here (the native step view's playhead on the
device depends on the same record). Screens go to /tmp/exp29_shots. Addresses are written as int('...',16) so make_tree
leaves them (1.6.8 values)."""
import sys as _s,pathlib as _p;_s.path.insert(0,str(next(p for p in _p.Path(__file__).resolve().parents if (p/'eu4_work/integration/native_ids.py').exists())/'eu4_work/integration'));import native_ids as N
import os,sys,glob,json,struct,subprocess,tempfile,unittest
from pathlib import Path
KEEP=[]
if N.BENTO_FW>=168:
 sys.path.insert(0,str(Path(__file__).resolve().parent/'port'));import device168 as D;sys.path.pop(0)
SHOTS=Path('/tmp/exp33/shots');SHOTS.mkdir(parents=True,exist_ok=True)
SHM_PTR=int('3000f65c',16);PLAY=int('4888',16);GATE=int('3800fffc',16);MODEL=int('30025300',16);UNDO=int('c3c0',16)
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
def grooves():
 d=os.environ.get('BENTO_DRUMMER_DIR','dwork/sd_v3');fs=sorted(glob.glob(d+'/*.bdg'))
 if not fs:raise unittest.SkipTest('no .bdg files (set BENTO_DRUMMER_DIR)')
 return {'Playground/Drummer/'+os.path.basename(f):open(f,'rb').read() for f in fs}
def syms():return json.loads((build_dir()/'manifest.json').read_text())['ui_symbols']
def stopped(d):
 shm=d.r(SHM_PTR)
 for t in range(8):d.w(shm+PLAY+16*t,0xffffffff);d.w(shm+PLAY+16*t+4,0xffffffff)
def boot(ext=True,groove=True,project=None,new_clip=1):
 files={'Projects/Demo/project.xml':project or D.project([('samtrack','Kit'),('wttrack','Bass')])}
 if ext:files['Playground/ext.bin']=ext_bin()
 if groove:files.update(grooves())
 d=D.Device168(Path(D.image_path()).read_bytes(),files);KEEP.append(d);d.boot();stopped(d);d.run(2)
 if new_clip:d.call(syms()['perf_session']|1,1,new_clip);d.run(2)   # exp33: Settings New Clip (1 = 1 bar), so On keeps a one-bar clip
 return d
def labels(d):return [f[0] for f in d.footer()]
def view(d):return d.call(syms()['step_current_view']|1)
def container(d):
 """The model's note container of the shown clip (node + 12; native node lookup 0812EEDC(root, seq, &node))."""
 tmp=int('20010100',16);d.w(tmp,0);d.call(int('0812eedc',16)|1,d.r(MODEL),d.r(view(d)+int('113e4',16)),tmp);return d.r(tmp)+12
def notes(d):
 c=container(d);return [tuple(d.r(c+i*24+4*k) for k in range(6)) for i in range(d.r(c+int('3000',16)))]
def first_bar_only(d):
 """Length 1 bar and only bar 1's notes left in the container (the emulator crashes loading a project with an 8-bar
 Drummer clip - its project reader, exp35 too - so the save / load tests keep the project small)."""
 for _ in range(3):slow(d,7,-DETENT);d.run(30)
 d.run(60);c=container(d);keep=[bytes(d.u.mem_read(c+i*24,24)) for i in range(d.r(c+int('3000',16)))]
 keep=[b for b in keep if struct.unpack_from('<i',b,4)[0]<16*960-479]
 for i,b in enumerate(keep):d.u.mem_write(c+i*24,b)
 d.w(c+int('3000',16),len(keep));d.run(4)
def steps(d):return d.prop(d.r(view(d)+int('113e4',16)),int('62',16))
def drummer(d):d.press(D.SEQ);d.run(10);d.footer_tap('Drummer');d.run(40)
def q(d,what):
 """A value of the shown clip from the extension (drum op 13): 0..15 encoder values, 16 row, 17 memory, 18 marked steps,
 19 fill kind of the playing bar (0 none, 1 short, 2 full), 20 played-bar index, 21 playing, 22 Drummer on, 23 bars the
 audio core was heard to loop (0 = not yet), 24 bars shown as the clip length, 25 clip bars written whole, 26 settings
 generation."""
 v=d.call(d.r(int('38000040',16)),13,what,0);return v-(1<<32) if v>=1<<31 else v
def play(d,steps,row=0,track=0,frames=1):
 shm=d.r(SHM_PTR)
 for pos in steps:d.w(shm+PLAY+16*track,pos);d.w(shm+PLAY+16*track+4,row);d.run(frames)
def stop(d,frames=6):stopped(d);d.run(frames)
def screen_has(d,x0,y0,x1,y1):
 s=d.screen();return int((s[y0:y1,x0:x1]!=s[y0,x0]).sum())
def bar_notes(n,bar):return sorted(e[:5] for e in n if bar*16*960-480<=e[1]<(bar+1)*16*960-480)
DETENT=12800
MENU={'Reroll': (828, 266), 'Hand': (828, 334), 'Cross': (828, 402), 'Crash': (1008, 266), 'Follow': (1008, 334), 'Undo': (1008, 402), 'Copy': (1188, 266), 'Paste': (1188, 334)}   # exp37: the 8 burger cells (no On / Off line)
def menu(d,cell,frames=8):
 """A real burger action: open the menu, tap the cell, close the menu again if it stayed open."""
 d.tap(*D.BURGER);d.run(8);d.tap(*MENU[cell]);d.run(6)
 if (d.screen()[300,1274:1280]==int('f2',16)).any():d.tap(*D.BURGER)   # exp44: the popup's right edge (3 x 3 popups differ in width)
 d.run(frames)
def on(d,frames=60):
 """exp37 (no On switch, a touch turns the Drummer on): what the first touch of a Drummer value does (drum op 19,
 the claim): an empty / own unchanged clip is written, a clip with other notes asks."""
 d.call(d.r(int('38000040',16)),19,0,0);d.run(frames)
def off(d,frames=40):
 """exp37: leaving the view ends the Drummer (the notes stay); back in the view it is off until touched."""
 d.footer_tap('Steps');d.run(10);d.footer_tap('Drummer');d.run(frames)
def toggle(d,frames=60):
 if q(d,22):off(d,frames)
 else:on(d,frames)
PROMPT={'Overwrite':(360,278),'New clip':(640,278),'Cancel':(920,278),'Rewrite':(500,278),'Cancel rewrite':(780,278)}   # exp36: the On prompt of a clip with notes
def answer(d,button,frames=60):d.tap(*PROMPT[button]);d.run(frames)
def records(d):
 """A list that collects the 3E records the M4 sends to the audio core: (object handle, key, value, last word)."""
 from unicorn import UC_HOOK_MEM_WRITE
 shm=d.r(SHM_PTR);touched=set();KEEP.append(touched)
 def wr(u,acc,a,size,v,x):touched.add((a-shm)//24)
 KEEP.append(wr);d.u.hook_add(UC_HOOK_MEM_WRITE,wr,begin=shm,end=shm+int('5ff',16))
 def take():
  import struct
  out=[]
  for i in sorted(touched):
   r=struct.unpack('<6I',bytes(d.u.mem_read(shm+i*24,24)))
   if r[0]==int('3e',16):out.append((r[2],r[3],r[4],r[5]))
  touched.clear();return out
 return take
def by_step(n):
 """{(pad, step): (tick in the step, velocity)} of a note list (step = the step whose window holds the note)."""
 out={}
 for e in n:
  st=(e[1]+479)//960;k=(e[0]>>16,st);assert k not in out,('two notes on one pad and step',k);out[k]=(e[1]-st*960,e[4]>>16)
 return out
def slow(d,i,delta,frames=6):
 """exp33: one Drummer encoder turn with the native acceleration history cleared first (a row switch clears it), so the
 native factor is 1: a list moves delta / 12800 items, a number its share of 160000 units."""
 r=q(d,16);d.press(D.DOWN if r==0 else D.UP,hold=2,after=1);d.press(D.UP if r==0 else D.DOWN,hold=2,after=1);d.turn(i,delta,frames)
def row2(d):d.press(D.DOWN);d.run(2)
def fill(d,value):
 """Fill interval (row 2, encoder 3) to `value` (exp36: from whatever it is; the default is 2 = 8 bars)."""
 row2(d);cur=q(d,10)
 for _ in range(abs(value-cur)):slow(d,2,DETENT if value>cur else -DETENT);d.run(2)
 d.press(D.UP);d.run(2)
@unittest.skipUnless(N.BENTO_FW>=168,'1.6.8 only')
class Drummer(unittest.TestCase):
 @classmethod
 def setUpClass(cls):
  cls.d=boot();cls.snap=cls.d.snapshot()
 def dev(self):
  """The class device, back at the booted state (ext.bin and grooves on the card, one kit track, stopped)."""
  self.d.restore(self.snap);return self.d
 def test_footer_with_and_without_extension(self):
  d=self.dev();d.press(D.SEQ);d.run(10);self.assertEqual(labels(d),['Steps','Seq','Euclid','Drummer','Select'])
  d.footer_tap('Drummer');d.run(20);self.assertEqual(labels(d),['Steps','Seq','Euclid','Drummer','Store'])   # exp29: memory
  d=boot(ext=False);d.press(D.SEQ);d.run(10);self.assertEqual(labels(d),['Steps','Seq','Euclid','Auto','Select'])  # stock-like without the card file
 # ---- A5: explicit On / Off
 def test_opening_the_view_turns_nothing_on(self):
  d=self.dev();drummer(d);self.assertEqual(q(d,22),0);self.assertEqual(notes(d),[],'the view alone writes nothing')
  d.full_repaint();d.shot(str(SHOTS/'drummer_off.png'))
  play(d,range(16));play(d,range(16));self.assertEqual(notes(d),[]);stop(d)
  for _ in range(5):d.press(D.SEQ);d.run(12)                       # SEQ cycles past the Drummer view and back to it
  d.footer_tap('Drummer');d.run(20);self.assertEqual(q(d,22),0,'cycling past the view did not turn it on');self.assertEqual(notes(d),[])
 def test_on_writes_every_bar_at_once_while_stopped(self):
  d=self.dev();drummer(d);slow(d,7,DETENT);d.run(6);slow(d,7,DETENT);d.run(10);self.assertEqual(steps(d),64)   # 4 bars
  on(d,90);self.assertEqual(q(d,22),1);n=notes(d);self.assertEqual(steps(d),128,'exp36: On gives the clip 8 bars')
  self.assertTrue(all(e[2]==960 and (e[0]&255)==1 and (e[0]>>16)<16 for e in n),n)       # exp29: normal sixteenths
  for b in range(8):self.assertTrue(bar_notes(n,b),'bar %d written while stopped'%(b+1))
  self.assertEqual(q(d,25),8);self.assertEqual(q(d,18),0,'exp36: the rewrite is done (nothing due)')
  v=view(d);self.assertTrue(all(d.b(v+int('34',16)+i*int('704',16)+int('30',16)) for i in range(32)),'native step cells hidden')
  d.full_repaint();d.shot(str(SHOTS/'drummer_stopped_groove.png'))
  self.assertGreater(screen_has(d,150,165,1275,420),500)                                     # lanes drawn
  self.assertGreater(screen_has(d,0,0,1280,60),500)                                          # encoder row 1
  self.assertGreater(screen_has(d,0,137,600,163),100)                                        # the status line
 def test_a3_the_first_write_is_not_lost_while_the_grooves_load(self):
  # exp30: the write asked for before the style file was in memory was dropped (dirty cleared first): empty view while
  # stopped, first bar after Play silent. On is tapped here before any groove was ever asked for.
  d=self.dev();d.press(D.SEQ);d.run(10);d.footer_tap('Drummer');d.run(1)
  on(d,3)
  self.assertEqual(q(d,22),1);early=notes(d)
  if int(d.screen()[300,739])==int('f2',16):d.tap(*D.BURGER)
  d.run(60);self.assertTrue(notes(d),'written as soon as the grooves are there, without another input (early: %d notes)'%len(early))
 def test_off_keeps_the_notes_and_stops_writing(self):
  d=self.dev();drummer(d);on(d);n=notes(d);self.assertTrue(n)
  toggle(d);self.assertEqual(q(d,22),0);self.assertEqual(notes(d),n,'Off keeps the notes')
  for _ in range(3):play(d,range(16))
  self.assertEqual(notes(d),n,'Off: playing writes nothing');stop(d)
  d.full_repaint();d.shot(str(SHOTS/'drummer_off_with_notes.png'))
  toggle(d);self.assertEqual(q(d,31),0,'exp37: its own unchanged clip: no prompt');self.assertEqual(q(d,22),1)
 # ---- encoders
 def test_up_down_switch_rows_left_right_stay_native(self):
  d=self.dev();drummer(d);self.assertEqual(q(d,16),0)
  d.press(D.DOWN);d.run(4);self.assertEqual(q(d,16),1)
  d.press(D.UP);d.run(4);self.assertEqual(q(d,16),0)
  d.press(D.RIGHT);d.run(4);self.assertEqual(q(d,16),0,'Right does not switch rows');self.assertEqual(d.page(),0x27)
  d.press(D.LEFT);d.run(4);self.assertEqual(q(d,16),0)
 def test_encoder_steps(self):
  d=self.dev();drummer(d);on(d)   # exp34 (item 5): the encoders change nothing while the Drummer is off
  # exp33 (A2 / A3): native arithmetic - a list moves one item per native list unit (12800), a number the share of
  # its range a native percent control moves (whole range in 160000 units), native acceleration; up = down
  st=q(d,0);slow(d,0,DETENT);d.run(4);self.assertEqual(q(d,0),st+1,'Style: one per detent')
  h=q(d,4);slow(d,3,DETENT);d.run(4);self.assertEqual(q(d,4)-h,8,'Humanize (encoder 4): exp34 0..100 in 160000 units')
  slow(d,3,-DETENT);d.run(4);self.assertEqual(q(d,4),h,'the same detent back: the same value (A3)')
  g=q(d,5);self.assertEqual((g,h,q(d,11)),(50,80,25),'A7 defaults: Ghosts 50, Humanize 80, Variation 25')
  for k in range(3):slow(d,5,-DETENT//4);d.run(8)
  down=g-q(d,5)
  for k in range(3):slow(d,5,DETENT//4);d.run(8)
  self.assertEqual(q(d,5),g,'Ghosts: down and up by the same turns land on the same value (A3)');self.assertGreater(down,0)
  d.press(D.DOWN);d.run(2);f=q(d,10);self.assertEqual(f,2,'exp36 Fill default: every 8 bars (the last bar of the 8-bar clip)')
  slow(d,2,DETENT);d.run(4);self.assertEqual(q(d,10),3);slow(d,2,-DETENT*6);d.run(4);self.assertEqual(q(d,10),0,'a list moves as many items as the turn holds units (native), down to the end');slow(d,2,DETENT);d.run(4);self.assertEqual(q(d,10),1,'the first detent back counts');slow(d,2,DETENT);slow(d,2,DETENT);d.run(4);self.assertEqual(q(d,10),3)
  for _ in range(4):slow(d,2,-DETENT);d.run(2)
  self.assertEqual(q(d,10),0,'Fill Off')
  x=q(d,8);[d.turn(0,DETENT//8,frames=1) for _ in range(8)]  ;d.run(4);fast=q(d,8)-x
  self.assertGreater(fast,8,'fast turns accelerated (native factor)')
 # ---- A1: Length reaches the audio core the way the native Step Count encoder sends it
 def test_a1_length_is_sent_as_the_native_step_count_encoder_sends_it(self):
  d=self.dev();drummer(d);take=records(d);self.assertEqual(steps(d),16);take()
  track=d.tracks()[0][0];seq=d.r(view(d)+int('113e4',16))
  slow(d,7,DETENT);d.run(10);self.assertEqual(steps(d),32);self.assertEqual(q(d,7),1)
  sent=[r for r in take() if r[1]==int('62',16)]
  # stock (traced on the stock image, test_exp31): the encoder posts D7 and the audio core gets 3E {track, 62, steps, row};
  # exp29/30 posted CF: 3E {CLIP handle, 62, steps, 0}, which the audio core's router has no entry for
  self.assertEqual(sent,[(track,int('62',16),32,0)],'track handle + row, as the native encoder')
  self.assertNotIn(seq,[r[0] for r in sent])
  slow(d,7,DETENT);d.run(10);self.assertEqual(steps(d),64)
  for _ in range(4):slow(d,7,DETENT);d.run(6)
  self.assertEqual(steps(d),256,'16 bars = 256 steps, the native clip limit')
  for _ in range(6):slow(d,7,-DETENT);d.run(6)
  self.assertEqual(steps(d),16)
 def test_a1_the_view_shows_the_length_that_really_loops(self):
  d=self.dev();drummer(d)
  for _ in range(3):slow(d,7,DETENT);d.run(8)
  self.assertEqual(steps(d),128);on(d);self.assertEqual(q(d,24),8,'stopped: the clip\'s own length')
  take=records(d);track=d.tracks()[0][0]
  play(d,range(16));self.assertEqual(q(d,23),0);self.assertEqual(q(d,24),8,'no wrap seen yet')
  play(d,range(5));take_all=take()                                  # the play position wrapped after 16 steps: one bar loops
  self.assertEqual(q(d,23),1);self.assertEqual(q(d,24),1,'never "of 8" while one bar loops')
  self.assertIn((track,int('62',16),128,0),take_all,'the length is sent once more')
  d.full_repaint();d.shot(str(SHOTS/'drummer_length_mismatch_bar_1_of_1.png'))
  play(d,range(5,16));play(d,range(4));self.assertEqual([r for r in take() if r[1]==int('62',16)],[],'only once')
  stop(d);play(d,range(128));play(d,range(3));self.assertEqual(q(d,23),8);self.assertEqual(q(d,24),8)
 # ---- B: phrase, stable, immediate, fills
 def test_own_eight_bar_phrase_on_a_one_bar_clip(self):
  # exp36: the clip (8 bars after On) holds the phrase once - Variation across its bars - and then loops as it is
  d=self.dev();drummer(d);on(d,90);fill(d,0);d.run(90);n=notes(d)
  rel=lambda k:sorted(((e[0]>>16),(e[1]+479)//960-k*16,e[4]>>16) for e in n if k*16*960-479<=e[1]<(k+1)*16*960-479)
  for k in (1,2,4,5,6):self.assertEqual(rel(k),rel(0),'Variation 25: bar %d is the main bar'%(k+1))
  self.assertTrue(rel(3)!=rel(0) or rel(7)!=rel(0),'bars 4 / 8 vary')
  adds,h=d.count_calls(int('08137adc',16))
  for p in range(3):play(d,range(128))
  self.assertEqual(len(adds),0,'the clip is not rewritten pass after pass');self.assertEqual(notes(d),n);d.u.hook_del(h)
 def test_stable_no_rewrite_while_nothing_changes(self):
  d=self.dev();drummer(d);on(d);fill(d,0);row2(d)
  while q(d,11)>0:slow(d,4,-DETENT*4);d.run(2)                      # Variation 0: every bar the same
  d.run(60);n=notes(d);adds,h=d.count_calls(int('08137adc',16))          # native bulk add
  for p in range(10):play(d,range(16))
  self.assertEqual(len(adds),0,'nothing is written while nothing changes');self.assertEqual(notes(d),n);d.u.hook_del(h)
 def test_immediate_the_rest_of_the_playing_bar_follows_a_change(self):
  d=self.dev();drummer(d);on(d,90);self.assertEqual(steps(d),128)
  play(d,range(0,21),frames=2);n0=notes(d)                          # bar 2 plays, playhead on its step 5 (position 20)
  slow(d,0,DETENT);d.run(1);slow(d,1,DETENT);play(d,[20]*30)         # Style + Groove changed
  n1=notes(d);cut=(16+4+2)*960-479                                   # the second step after the playhead
  self.assertEqual(sorted(e[:5] for e in n1 if 16*960-479<=e[1]<cut),sorted(e[:5] for e in n0 if 16*960-479<=e[1]<cut),'what has started stays')
  self.assertNotEqual(sorted(e[:5] for e in n1 if cut<=e[1]<32*960-479),sorted(e[:5] for e in n0 if cut<=e[1]<32*960-479),'the rest of the playing bar changed at once')
  self.assertNotEqual(bar_notes(n1,2),bar_notes(n0,2),'the following bars follow');self.assertNotEqual(bar_notes(n1,0),bar_notes(n0,0))
  by_step(n1)                                                       # no doubled hits
  d.full_repaint();d.shot(str(SHOTS/'drummer_playing_after_change.png'))
  play(d,range(21,30),frames=2);n2=notes(d);slow(d,1,DETENT);play(d,[29]*30);n3=notes(d)   # a change on step 14 of the bar:
  self.assertEqual(bar_notes(n3,1),bar_notes(n2,1),'nothing of the playing bar is touched so late')
  self.assertNotEqual(bar_notes(n3,2),bar_notes(n2,2),'the next bar follows')
 def test_stopped_change_rewrites_every_bar(self):
  d=self.dev();drummer(d);slow(d,7,DETENT);d.run(10);on(d);before=notes(d)
  slow(d,0,DETENT);d.run(40);after=notes(d)
  self.assertNotEqual(bar_notes(after,0),bar_notes(before,0));self.assertNotEqual(bar_notes(after,1),bar_notes(before,1))
 def test_fills_fill_amount_and_a_crash_only_after_a_fill(self):
  """exp36: the 8-bar clip is written once; Fill = interval: a fill in every Nth bar of the clip (the last bar at
  least), the crash on the one of the bar after a fill - bar 1 follows the clip's last bar."""
  d=self.dev();drummer(d);on(d,90);fill(d,1);row2(d)
  while q(d,11)>0:slow(d,4,-DETENT*4);d.run(2)                      # Variation 0: every bar the same, so only fills change it
  d.press(D.UP);d.run(90);n=notes(d)
  rel=lambda k,lo=0,hi=16:sorted(((e[0]>>16),e[1]-k*16*960) for e in n if k*16*960+lo*960-479<=e[1]<k*16*960+hi*960-479)
  for k in (1,2,5,6):self.assertEqual(rel(k),rel(2),'bar %d: no fill, no crash'%(k+1))
  for k in (3,7):self.assertNotEqual(rel(k,12),rel(2,12),'bar %d: the fill changes the last beat'%(k+1));self.assertEqual(rel(k,1,12),rel(2,1,12),'and leaves the rest')
  for k in (0,4):self.assertIn(12,[x[0] for x in rel(k,0,1)],'bar %d: the crash on the one after the fill'%(k+1))
  self.assertNotIn(12,[x[0] for x in rel(2,0,1)])
  play(d,range(16*3+2),frames=1);d.full_repaint();d.shot(str(SHOTS/'drummer_fill_now.png'));self.assertEqual(q(d,19),1);stop(d)
  fill(d,0);d.run(90)
  self.assertFalse(any((e[0]>>16)==12 for e in notes(d)),'Fill Off: no fill, no crash')
 def test_fill_amount_own_encoder_length_memory_and_project(self):
  """exp32: Fill Amount = fill length, 0..100 %, default 50; 0 -> the last 2 sixteenths, 50 -> 4, 100 -> 8 (two beats,
  never more); saved per clip, part of Store / Back. exp33 (A6): its own encoder (row 2, encoder 4, next to Fill);
  the tap on Fill and the two dots are gone."""
  d=self.dev();drummer(d);on(d,90);fill(d,1);row2(d)
  while q(d,11)>0:slow(d,4,-DETENT*4);d.run(2)
  self.assertEqual((q(d,27),q(d,29)),(50,4),'default 50 %: one beat')
  d.full_repaint();d.shot(str(SHOTS/'drummer_rows.png'));s=d.screen()
  d.tap(400,112);d.run(6);self.assertEqual((q(d,27),q(d,10)),(50,1),'a tap on Fill changes nothing')
  fl=q(d,10);slow(d,3,-DETENT*20);d.run(4);self.assertEqual(q(d,27),0,'encoder 4 of row 2 turns Fill Amount');self.assertEqual(q(d,10),fl,'Fill stays')
  self.assertEqual(q(d,29),2)
  d.run(90)
  def fill_steps():   # exp36: bar 4 of the clip (a fill every 4 bars) against bar 3
   n=notes(d);rel=lambda k,st:sorted(((e[0]>>16),e[1]-k*16*960) for e in n if (e[1]+479)//960==k*16+st)
   return [k for k in range(16) if rel(3,k)!=rel(2,k)]
  a0=fill_steps();self.assertTrue(a0 and min(a0)>=14,'Amount 0: only the last two sixteenths change: %r'%a0)
  slow(d,3,DETENT*20);d.run(4);slow(d,3,DETENT*20);d.run(90);self.assertEqual((q(d,27),q(d,29)),(100,8))
  a1=fill_steps();self.assertTrue(a1 and min(a1)>=8 and min(a1)<14,'Amount 100: up to two beats, never more: %r'%a1)
  slow(d,2,DETENT);d.run(4);self.assertEqual((q(d,27),q(d,10)),(100,2),'Fill (encoder 3) is its own encoder (8 bars)')
  # Store / Back keeps Fill Amount
  d.footer_tap('Store');d.run(4);slow(d,3,-DETENT*10);d.run(4);self.assertLess(q(d,27),100);d.footer_tap('Back');d.run(4);self.assertEqual(q(d,27),100,'Back restores Fill Amount')
  slow(d,3,-DETENT*3);d.run(6);amt=q(d,27);self.assertTrue(0<amt<100,amt)
  # saved with the project; a project from before exp32 (no Fill Amount bits) comes back with 50
  first_bar_only(d)
  d.press(D.PROJ);d.run(4);d.footer_tap('Projects');d.run(6);d.footer_tap('Save');d.run(40)
  buf,fil,got,dst=int('20010000',16),int('20011000',16),int('20011400',16),int('20012000',16)
  d.u.mem_write(buf,b'\\Projects\\Demo\\project.xml\0');d.u.mem_write(fil,bytes(0x400))
  self.assertEqual(d.call(D.F_OPEN,fil,buf,1),0);x=b''
  while True:
   d.call(D.F_READ,fil,dst,0x1000,got);k=d.r(got);x+=bytes(d.u.mem_read(dst,k))
   if k<0x1000:break
  d.call(D.F_CLOSE,fil);x=x.decode('latin1')
  d.load_project(0);d.press(D.SEQ);d.run(10);d.footer_tap('Drummer');d.run(40);self.assertEqual((q(d,27),q(d,10)),(amt,2),'loaded')
  import re
  def clear(m):
   k,v=m.group(1),int(m.group(2))&0xffffffff
   v&=~(0xf<<28) if k=='2' else ~(7<<12);v&=0xffffffff
   return 'bento_drum_r0_%s="%d"'%(k,v-(1<<32) if v>=1<<31 else v)
  old=re.sub('bento_drum_r0_([23])="(-?[0-9]+)"',clear,x)
  self.assertNotEqual(old,x)
  e=boot(project=old.encode("latin1"));drummer(e);self.assertEqual((q(e,27),q(e,10),q(e,36)),(50,2,1),'an older project: Fill Amount 50, the rest as saved')
 # ---- hand-made notes
 def test_hand_notes_stay_until_a_change_then_undo_brings_them_back(self):
  """exp36: outside the Drummer the clip is ordinary; back in the Drummer nothing changes until a Drummer
  parameter is turned, then the whole clip is rewritten; Undo restores the clip from before the rewrite."""
  d=self.dev();drummer(d);on(d,90);d.footer_tap('Steps');d.run(10)
  c=container(d);n=d.r(c+int('3000',16))                           # a hand-made note on pad 2, step 5 (as the step view makes it)
  d.u.mem_write(c+n*24,bytes(24));d.w(c+n*24,1|(2<<16));d.w(c+n*24+4,5*960+7);d.w(c+n*24+8,960);d.w(c+n*24+16,33<<16)
  d.w(c+n*24+12,d.call(int('0812ef64',16)|1,d.r(MODEL),d.r(view(d)+int('113e4',16)),c+n*24));d.w(c+int('3000',16),n+1)   # with a native note id
  hand=(1|(2<<16),5*960+7,960);d.footer_tap('Drummer');d.run(40)
  for p in range(3):play(d,range(128),frames=1)
  stop(d);self.assertIn(hand,[e[:3] for e in notes(d)],'back in the Drummer: nothing changes by itself')
  before=notes(d);slow(d,1,DETENT);d.run(10);self.assertEqual(q(d,31),2,'exp37: its own clip edited outside: the rewrite warning');answer(d,'Rewrite',90);after=notes(d)
  self.assertNotIn(hand,[e[:3] for e in after],'a Groove turn rewrites the whole clip');self.assertNotEqual(after,before)
  self.assertEqual(d.r(GATE),0,'Undo gate off after every write');self.assertEqual(q(d,18),0)
  menu(d,'Undo',40);self.assertIn(hand,[e[:3] for e in notes(d)],'Undo: the clip from before the rewrite')
  self.assertEqual(sorted((e[0],e[1],e[2],e[4]) for e in notes(d)),sorted((e[0],e[1],e[2],e[4]) for e in before))
  d.run(60);self.assertIn(hand,[e[:3] for e in notes(d)],'and the Drummer leaves it so (the clip object is new: nothing is due)')
 def test_exp28_drummer_notes_are_still_the_drummers(self):
  d=self.dev();drummer(d);on(d);c=container(d);n=d.r(c+int('3000',16))
  for i in range(n):d.w(c+i*24+8,241)                              # as exp28 wrote them (241 ticks, no marks)
  slow(d,1,DETENT);d.run(40);self.assertFalse([e for e in notes(d) if e[2]==241],'old Drummer notes replaced')
 def test_cleared_clip_stays_cleared_until_a_change(self):
  d=self.dev();drummer(d);on(d,90);c=container(d);d.w(c+int('3000',16),0)    # every note gone (as Clear)
  d.run(60);self.assertEqual(notes(d),[],'exp36: a cleared clip stays as it is');slow(d,1,DETENT);d.run(90);self.assertTrue(notes(d),'a turn writes it again')
 def test_memory_store_back_hold(self):
  d=self.dev();drummer(d);on(d);self.assertEqual(q(d,17),0)
  d.footer_tap('Store');d.run(4);self.assertEqual(q(d,17),3);d.run(4);self.assertEqual(labels(d)[-1],'Back')
  d.press(D.DOWN);d.run(2);x=q(d,8);slow(d,0,DETENT*3);d.run(4);self.assertNotEqual(q(d,8),x)
  d.footer_tap('Back');d.run(4);self.assertEqual(q(d,8),x,'Back restores');self.assertEqual(q(d,17),1);d.run(4);self.assertEqual(labels(d)[-1],'Store')
  d.footer_tap('Store');d.run(6);self.assertEqual(labels(d)[-1],'Back');slow(d,0,DETENT*3);d.run(4);y=q(d,8);self.assertNotEqual(y,x)
  # hold Back ~1.3 s: the memory is overwritten with the current state (a tap would have brought x back and shown Store).
  # exp31: the hold never worked before (the pressed flag was read from a wrong address)
  t=[f for f in d.footer() if f[0]=='Back'][0];d.tap(t[2]+t[4]//2,t[3]+t[5]//2,hold=80);d.run(6)
  self.assertEqual(q(d,8),y,'a hold does not restore');self.assertEqual(q(d,17),3);self.assertEqual(labels(d)[-1],'Back')
  slow(d,0,-DETENT*6);d.run(4);d.footer_tap('Back');d.run(4);self.assertEqual(q(d,8),y,'the held store was kept')
 # ---- C: the view
 def test_view_playhead_and_no_marks(self):
  d=self.dev();drummer(d);on(d);fill(d,0);d.run(60)
  play(d,[5]);d.full_repaint();s=d.screen()
  x=160+5*70-5;self.assertEqual(int(s[200,x]),int('f2',16),'1 px white outline left of the playing step');self.assertEqual(int(s[200,x+31]),int('f2',16))
  play(d,[5],row=3);d.run(4);d.full_repaint();s=d.screen();self.assertNotEqual(int(s[200,x]),int('f2',16),'another clip row playing: no playhead')
  stop(d);tc=int(s[170+11,160+11])&15                               # the kick on the one, in the track colour
  self.assertNotIn(tc,(1,2,3,6),'hits in the track colour')
  # exp34 (item 3): no change marks - pass 3 of the phrase (the next bar varies): nothing white besides the playhead
  for p in range(2):play(d,range(16),frames=2)
  play(d,range(6),frames=2);d.full_repaint();d.shot('/tmp/exp34/shots/drummer_playing_no_marks.png');s=d.screen()
  white=[(l,k) for l in range(9) for k in range(16) if k!=5 and int(s[170+l*28+1,160+k*70+1])==int('f2',16)]
  self.assertEqual(white,[],'no white outline on any step box')
  n=by_step(notes(d));role_pad={0:0,1:2,2:4,3:8,4:10,5:13,6:12}
  for l,pad in role_pad.items():
   for k in range(16):
    hit=(pad,k) in n;edge=int(s[170+l*28+11,160+k*70])
    if hit:self.assertEqual(edge&15,tc,'lane %d step %d: a hit box in the track colour'%(l,k))
    else:self.assertEqual(edge,int('f1',16),'exp36: lane %d step %d: an empty step is a dot, no box'%(l,k))
 def test_pads_untouched_by_the_drummer(self):
  d=self.dev();d.press(D.SEQ);d.run(10);v=view(d);d.event(int('a3',16),3,0);d.run(6);a=d.r(v+int('11400',16))
  drummer(d);d.event(int('a3',16),5,0);d.run(6);d.footer_tap('Steps');d.run(6);d.event(int('a3',16),3,0);d.run(6)
  self.assertEqual(d.r(view(d)+int('11400',16)),a,'a pad record reaches the native step view the same way')
 def test_reroll_and_switches_from_the_real_burger(self):
  """exp36: burger Reroll, Hand (Hat / Ride), Cross Stick, Crash after fill, Follow; Freeze is gone. Every switch is
  a Drummer parameter: the clip is rewritten."""
  d=self.dev();drummer(d);on(d,90);a=notes(d)
  menu(d,'Reroll',90);b=notes(d);self.assertEqual(q(d,22),1);self.assertNotEqual(a,b,'Reroll rewrites')
  hats=lambda n:sum(1 for e in n if e[0]>>16==8);ride=lambda n:sum(1 for e in n if e[0]>>16==13)
  h0,r0=hats(b),ride(b);menu(d,'Hand',90);self.assertEqual(q(d,30)&1,1);c=notes(d)
  self.assertGreater(h0,0);self.assertEqual(hats(c),0,'Hand = Ride: no closed hat');self.assertGreater(ride(c),r0)
  menu(d,'Cross',90);self.assertEqual(q(d,30)>>1&1,1);x=notes(d)
  self.assertFalse([e for e in x if e[0]>>16==2 and (e[1]+479)//960%16 in (4,12) and e[4]>>16>=50],'Cross Stick: no snare backbeat');self.assertTrue([e for e in x if e[0]>>16==4],'on the rim pad')
  crash=lambda n:[e for e in n if e[0]>>16==12 and e[1]<480];self.assertTrue(crash(x),'the crash on bar 1 after the fill of bar 8')
  menu(d,'Crash',90);self.assertEqual(q(d,30)>>2&1,1);self.assertFalse(crash(notes(d)),'Crash after fill Off')
  seen=texts(d);d.full_repaint();d.shot(str(SHOTS/'exp36_switches.png'))
  self.assertIn('Ride \xb7 Cross Stick \xb7 No Crash',seen,'the active switches in the status line')
  menu(d,'Follow',20);self.assertEqual(q(d,31),2,'Follow opens the track list');d.full_repaint();d.shot(str(SHOTS/'exp36_follow_list.png'))
  d.tap(280+100,185+28);d.run(60);self.assertEqual(q(d,30)>>4,1,'Track 1 picked');self.assertEqual(q(d,31),0)
  menu(d,'Follow',20);d.tap(40+100,185+28);d.run(60);self.assertEqual(q(d,30)>>4,0,'Off picked')
  self.assertEqual(steps(d),128,'the clip length untouched by the burger')
 def test_missing_grooves(self):
  d=boot(groove=False);drummer(d);on(d);self.assertEqual(notes(d),[],'no grooves: nothing written');d.full_repaint();d.shot(str(SHOTS/'drummer_no_grooves.png'))
  self.assertGreater(screen_has(d,0,230,1280,270),50)                                        # the message
 def test_leave_and_come_back(self):
  d=self.dev();drummer(d);on(d);d.footer_tap('Steps');d.run(10);v=view(d)
  self.assertFalse(any(d.b(v+int('34',16)+i*int('704',16)+int('30',16)) for i in range(16)),'cells back')
  d.footer_tap('Euclid');d.run(6);d.footer_tap('Drummer');d.run(10);self.assertEqual((q(d,22),q(d,36)),(0,1),'exp37: off after leaving, still its clip')
  d.press(D.SEQ);d.run(10);self.assertEqual(d.page(),0x27);self.assertEqual(labels(d)[0],'Steps')   # exp31: Drummer -> Steps
 def test_settings_on_off_marks_and_memory_saved_with_the_project(self):
  d=self.dev();drummer(d);on(d,90);slow(d,0,DETENT);d.run(60);d.footer_tap('Store');d.run(4)        # Style -> Funk (index 1), memory
  first_bar_only(d)
  n=notes(d)
  def save():
   d.press(D.PROJ);d.run(4);d.footer_tap('Projects');d.run(6);d.footer_tap('Save');d.run(40)
   buf,fil,got,dst=int('20010000',16),int('20011000',16),int('20011400',16),int('20012000',16)
   d.u.mem_write(buf,b'\\Projects\\Demo\\project.xml\0');d.u.mem_write(fil,bytes(0x400))
   self.assertEqual(d.call(D.F_OPEN,fil,buf,1),0);out=b''
   while True:
    d.call(D.F_READ,fil,dst,0x1000,got);k=d.r(got);out+=bytes(d.u.mem_read(dst,k))
    if k<0x1000:break
   d.call(D.F_CLOSE,fil);return out.decode('latin1')
  x=save()
  self.assertIn('bento_drum_style="385"',x);self.assertIn('bento_drum_r0_4=',x);self.assertIn('bento_drum_r0_ms=',x);self.assertNotIn('bento_drum_r0_s0=',x,'exp36: no step marks')  # exp35: 1 << 8 | 0x80 (v5 index) | Funk
  import re
  w1=int(re.search('bento_drum_r0_1="(-?[0-9]+)"',x).group(1))&0xffffffff;self.assertEqual(w1>>29&1,0,'saved as on')
  d.load_project(0);d.press(D.SEQ);d.run(10);d.footer_tap('Drummer');d.run(40);d.full_repaint();d.shot(str(SHOTS/'drummer_after_load.png'))
  self.assertEqual(q(d,0),1);self.assertEqual(q(d,17),3);self.assertEqual(q(d,36),1,'exp37: a Drummer clip stays the Drummer\'s after a load')
  self.assertEqual(q(d,18),0,'nothing due after a load');self.assertEqual(by_step(notes(d)),by_step(n),'the clip as saved')
  toggle(d);self.assertEqual(q(d,22),0);x=save()
  w1=int(re.search('bento_drum_r0_1="(-?[0-9]+)"',x).group(1))&0xffffffff;self.assertEqual(w1>>29&1,0,'exp37: bit 29 = not the Drummer\'s clip: this one is');self.assertIn('bento_drum_r0_cs=',x,'the checksum is saved')
  d.load_project(0);d.press(D.SEQ);d.run(10);d.footer_tap('Drummer');d.run(40);self.assertEqual(q(d,22),0,'and comes back off');self.assertEqual(by_step(notes(d)),by_step(n))
 def test_a7_on_gives_an_empty_clip_the_new_clip_length(self):
  """exp33 (A7): turned on for an empty clip, the clip gets Settings "New Clip" (8 bars when never set); new clips
  start with Ghosts 50, Humanize 80, Variation 25."""
  d=boot(new_clip=0);drummer(d);self.assertEqual(steps(d),16);on(d);d.run(10);self.assertEqual(steps(d),128,'no setting: 8 bars')
  self.assertEqual((q(d,5),q(d,4),q(d,11),q(d,3)),(50,80,25,0))
  d=boot(new_clip=3);drummer(d);on(d);d.run(10);self.assertEqual(steps(d),128,'exp36: Drummer clips are 8 bars, whatever New Clip says')
  slow(d,7,-DETENT);d.run(10);self.assertEqual(steps(d),64);toggle(d);toggle(d);self.assertEqual(q(d,31),0,'exp37: its own unchanged clip: no prompt');self.assertEqual(steps(d),64,'exp37: its own clip keeps its length')
 def test_a10_footer_font_after_drummer_playback(self):
  """exp33 (A10: the footer text stayed small on the other pages after the Drummer had played). seq_location gives
  the footer title font 3 for a one-shot clip over 32 steps; leaving page 27 while playing (the native recolours the title)
  kept it until a restart. The title must have its normal font 0 on every other page."""
  L=int('3003693c',16);d=self.dev();drummer(d)
  for _ in range(3):slow(d,7,DETENT);d.run(6)
  on(d);play(d,range(40));self.assertEqual(d.b(L+int('55',16)),0,'exp34: the Drummer view keeps the normal footer font')
  self.assertFalse(d.title()[:1].isdigit(),'exp34 (item 7): the Drummer view shows the kit name, not the Steps location line (%r)'%d.title())
  d.full_repaint();d.shot('/tmp/exp34/shots/drummer_footer_kit_name.png')
  d.footer_tap('Steps');play(d,range(40,44));self.assertTrue(d.title()[:1].isdigit(),'the Steps view keeps its location line')
  self.assertEqual(d.b(L+int('55',16)),0,'exp34 (item 4): in the normal footer font');d.full_repaint();d.shot('/tmp/exp34/shots/steps_footer_location.png')
  for page in (D.TRACKS,D.INST,D.MIXER,D.LAUNCH,D.PROJ):
   d.press(page);play(d,range(40,48));self.assertEqual(d.b(L+int('55',16)),0,'page %02x while playing: normal footer font'%d.page())
  d.full_repaint();d.shot(str(SHOTS/'footer_after_drummer_playback.png'))
 def test_exp34_bar_shows_what_plays_and_off_changes_nothing(self):
  """exp34 (items 3 and 5): the bar has no change marks (the pixels of every step box are the box or the hit,
  nothing white or grey besides); off-grid hits move their fill inside the fixed box by their real offset (inside 18 px
  = one step); while Off the encoders change nothing (except Length) and the bar shows the clip's own notes."""
  d=self.dev();drummer(d)
  n0=notes(d);d.full_repaint();d.shot('/tmp/exp34/shots/drummer_off.png')
  on(d);slow(d,3,DETENT*8);d.run(60);self.assertEqual(q(d,4),100,'Humanize up to 100 % (exp33: 200)');slow(d,3,DETENT*4);self.assertEqual(q(d,4),100)
  slow(d,5,DETENT*8);d.run(10);self.assertEqual(q(d,5),100,'Ghosts up to 100 % (exp33: 200)')
  play(d,range(0,16));d.full_repaint();d.shot('/tmp/exp34/shots/drummer_bar_offgrid_no_marks.png')
  stop(d);d.full_repaint();sc=d.screen();self.assertEqual(int((sc[166:430,152:1280]==int('f2',16)).sum()),0,'no white marks in the lanes (stopped: no playhead)')
  off=[e for e in notes(d) if abs(((e[1]+479)%960)-479)>100];self.assertTrue(off,'hits off the grid at Humanize 100')
  toggle(d);self.assertEqual(q(d,22),0);n1=notes(d);d.run(60)
  self.assertEqual(notes(d),n1,'exp37: back in the view nothing is written until a touch')
 def test_fx_pictures_need_the_extension(self):
  for ext in (True,False):
   d=boot(ext=ext,groove=False);d.press(D.FX);d.run(10);d.full_repaint();px=screen_has(d,300,100,980,300)
   if ext:self.assertGreater(px,200,'exp39: the FX overlay (ext_ovl.bin)')
   else:self.assertLess(px,50)

NOTE_POST=int('0810bc30',16)   # M4 -> M7 note ring poster (records type 1 add / 2 delete, track handle + clip row)
class M7Notes:
 """exp33 (A1, maintainer: turning a Drummer encoder while playing went silent, sometimes for long). The audio core's note list
 of one clip (track, row) with its play cursor, as the stock M7 keeps it (1.6.8, read 28 Nov 2026): add 08096CA0 (same id
 and time: overwritten where it is; same id, other time: removed, then inserted), insert 08096AC0 (not earlier than the
 last note: appended, and a cursor at the end moves past it; else before the first later note, and a cursor at or after
 that place moves on), remove 08096980 (a cursor after the note moves back one); the renderer 08060D8C plays from the
 cursor forward only, the cursor restarts with the loop. A model of the M7 (not emulated), driven by the real records."""
 def __init__(self,d,track):
  self.d=d;self.track=track;self.n=[];self.c=0;self.heard={};d.hook(NOTE_POST,self.post)
 def post(self):
  rec=bytes(self.d.u.mem_read(self.d.args()[1],0x30));e=struct.unpack_from('<6I',rec,0)
  if struct.unpack_from('<I',rec,0x1c)[0]!=self.track or struct.unpack_from('<H',rec,0x24)[0]!=0:return
  n=(e[3],e[1],e[0]>>16&0xffff)
  if os.environ.get('M7LOG'):print('  rec',rec[0x18],n,'cursor',self.c,'len',len(self.n),'t_cursor',self.n[self.c][1] if self.c<len(self.n) else None)
  if rec[0x18]==1:self.add(n)
  elif rec[0x18]==2:self.remove(e[3])
 def remove(self,i):
  for j,o in enumerate(self.n):
   if o[0]==i:
    del self.n[j]
    if self.c>j:self.c-=1
    return
 def add(self,n):
  for j,o in enumerate(self.n):
   if o[0]==n[0]:
    if o[1]==n[1]:self.n[j]=n;return
    self.remove(n[0]);break
  L=self.n
  if not L or n[1]>=L[-1][1]:
   if self.c==len(L):self.c=len(L)+1
   L.append(n);return
  k=next(i for i,o in enumerate(L) if n[1]<o[1]);L.insert(k,n)
  if self.c>=k:self.c+=1
 def play_to(self,t,pas):
  while self.c<len(self.n) and self.n[self.c][1]<t:
   o=self.n[self.c];self.heard.setdefault(pas,[]).append(((o[1]+479)//960,o[2]));self.c+=1
class M7All:
 """exp34 (plan item 1: other tracks went silent): the audio core's note lists of EVERY clip, keyed (track handle,
 row), fed with the real M4 records - the note ring (type 1 add, 2 delete by id, id 0 = the whole list, 08096900;
 5 = batch end, an acknowledgement only: M7 0805A4DC) and the 3E ring (key 62 Step Count / 60 Step Len of a track + row:
 M7 08062BDA / 08062C00 only store the value; the renderer loops a clip when step + 1 >= Step Count and starts its cursor
 again, 08061B60; Step Count 0 = Open: the loop length is the Quant Size, 08060644). Same list rules as M7Notes; notes
 keep (id, time, pad, velocity). `log` = every record in order: ('note', type, track, row, id) / ('3e', handle, key,
 value, row). A model of the M7 (not emulated), driven by the real records."""
 def __init__(self,d):
  from unicorn import UC_HOOK_MEM_WRITE
  self.d=d;self.lists={};self.count={};self.log=[];self.heard={};d.hook(NOTE_POST,self.post)
  shm=d.r(SHM_PTR)
  def wr(u,acc,a,size,v,x):
   if (a-shm)%24!=20:return
   r=struct.unpack('<5I',bytes(d.u.mem_read(a-20,20)))+(v&0xffffffff,)
   if r[0]&0xff!=0x3e:return
   self.log.append(('3e',r[2],r[3],r[4],r[5]))
   if r[3]==0x62:self.count[(r[2],r[5]&0xffff)]=r[4]
  self.wr=wr;d.u.hook_add(UC_HOOK_MEM_WRITE,wr,begin=shm,end=shm+0x5ff)
 def seed(self,track,row,notes,count):
  """the notes the audio core already has (a clip loaded before the model was attached)"""
  L=self.lists.setdefault((track,row),[[],0]);L[0][:]=sorted(((e[3],e[1],e[0]>>16&0xffff,e[4]>>16) for e in notes),key=lambda n:n[1]);L[1]=0
  self.count[(track,row)]=count
 def post(self):
  rec=bytes(self.d.u.mem_read(self.d.args()[1],0x30));e=struct.unpack_from('<6I',rec,0)
  k=(struct.unpack_from('<I',rec,0x1c)[0],struct.unpack_from('<H',rec,0x24)[0]);self.log.append(('note',rec[0x18],k[0],k[1],e[3]))
  L=self.lists.setdefault(k,[[],0])
  if rec[0x18]==1:self.add(L,(e[3],e[1],e[0]>>16&0xffff,e[4]>>16))
  elif rec[0x18]==2:
   if e[3]==0:L[0][:]=[];L[1]=0
   else:self.remove(L,e[3])
 def remove(self,L,i):
  for j,o in enumerate(L[0]):
   if o[0]==i:
    del L[0][j]
    if L[1]>j:L[1]-=1
    return
 def add(self,L,n):
  for j,o in enumerate(L[0]):
   if o[0]==n[0]:
    if o[1]==n[1]:L[0][j]=n;return
    self.remove(L,n[0]);break
  N_=L[0]
  if not N_ or n[1]>=N_[-1][1]:
   if L[1]==len(N_):L[1]=len(N_)+1
   N_.append(n);return
  k=next(i for i,o in enumerate(N_) if n[1]<o[1]);N_.insert(k,n)
  if L[1]>=k:L[1]+=1
 def play_to(self,key,t,pas):
  """play the clip's list up to time t (960 a step): what the renderer plays, into heard[key][pas]"""
  L=self.lists.setdefault(key,[[],0])
  while L[1]<len(L[0]) and L[0][L[1]][1]<t:
   o=L[0][L[1]];self.heard.setdefault(key,{}).setdefault(pas,[]).append(((o[1]+479)//960,o[2],o[3]));L[1]+=1
 def loop(self,key):self.lists.setdefault(key,[[],0])[1]=0
@unittest.skipUnless(N.BENTO_FW>=168,'1.6.8 only')
class OtherTracks(unittest.TestCase):
 """exp34 (plan item 1a: after the Drummer's crash that follows the fill, a synth line on another track was silent
 for two passes). Every record the M4 sends while the Drummer plays an 8-bar clip with fills (every 4 bars) and the
 crash after each fill, over three passes, goes to the Drummer's own track and row; the other track's list and play
 cursor in the M7 model stay as they were. Emulator + M7 model: the Drummer does not address another track."""
 def test_fill_and_crash_never_touch_another_track(self):
  d=boot();drummer(d)
  for _ in range(3):slow(d,7,DETENT);d.run(6)
  self.assertEqual(steps(d),128);fill(d,1)
  (kit,_),(bass,_)=d.tracks()[:2];m7=M7All(d);KEEP.append(m7)
  other=[(i,960*i,60,100<<16) for i in range(1,17)];m7.seed(bass,0,[(1|60<<16,t,240,i,v,0) for i,t,_,v in other],16)
  before=[list(m7.lists[(bass,0)][0]),m7.lists[(bass,0)][1]];on(d);n=steps(d);shm=d.r(SHM_PTR)
  for pas in range(3):
   for pos in range(n):
    d.w(shm+PLAY,pos);d.w(shm+PLAY+4,0);d.run(1)
  self.assertTrue(any(x[0]=='note' for x in m7.log),'the Drummer wrote')
  # the song object (handle FFFFFFF7) gets every row's scene length (78) and the song flag (6A) about 120 frames after a
  # Step Count change (stock M4 08139EC0 -> 08139E20; here: the Length turns before the model was attached); the M7
  # only stores them (0805F58C / 0805F5AE): not a message to another track
  foreign=[x for x in m7.log if (x[0]=='note' and (x[2],x[3])!=(kit,0)) or (x[0]=='3e' and x[1]!=kit and not (x[1]==0xfffffff7 and x[2] in (0x78,0x6a)))]
  self.assertEqual(foreign,[],'every record addresses the Drummer track, row 0')
  self.assertEqual([m7.lists[(bass,0)][0],m7.lists[(bass,0)][1]],before,'the other track: same notes, same cursor')
 def test_ghosts_reach_the_audio_core(self):
  """exp34 (item 3: turning Ghosts down made the screen fainter but the sound did not change): after a Ghosts turn
  the audio core's list holds exactly the velocities the clip shows (in-place replacements carry the new velocity)."""
  d=boot();drummer(d);on(d)
  for _ in range(14):                                                               # a groove with snare ghost notes
   if any(e[0]>>16==2 and e[4]>>16<50 for e in notes(d)):break
   slow(d,1,DETENT);d.run(60)
  self.assertTrue(any(e[0]>>16==2 and e[4]>>16<50 for e in notes(d)),'ghost notes on the snare pad')
  kit=d.tracks()[0][0];m7=M7All(d);KEEP.append(m7);m7.seed(kit,0,notes(d),steps(d))
  def vels():return sorted((e[1],e[0]>>16&0xffff,e[4]>>16) for e in notes(d))
  def m7v():return sorted((n[1],n[2],n[3]) for n in m7.lists[(kit,0)][0])
  a=vels();self.assertEqual(m7v(),a)
  play(d,range(0,3));slow(d,5,-DETENT*4);play(d,range(3,16));play(d,range(16));play(d,[0])
  b=vels();self.assertNotEqual(a,b,'Ghosts changed velocities');self.assertEqual(m7v(),b,'the audio core has the new velocities')
 def test_on_for_an_empty_playing_clip_is_heard_from_the_first_loop(self):
  """exp34 (item 6: Drummer On for an empty clip while playing: bars 3..8 silent, sound only at the clip loop).
  The transport is modelled as the M7 runs it: the clip's step counts on and the clip loops when step + 1 >= its Step
  Count (from the 3E records), the list cursor starting again. From the first loop after On, every step of the clip
  plays every note the clip holds."""
  d=boot(new_clip=4);drummer(d);kit=d.tracks()[0][0];m7=M7All(d);KEEP.append(m7);key=(kit,0)
  m7.count[key]=steps(d);self.assertEqual(m7.count[key],16);shm=d.r(SHM_PTR);st={'s':0,'pas':0};atplay={}
  def tick(k=1):
   for _ in range(k):
    c={}
    for e in notes(d):c[(e[1]+479)//960]=c.get((e[1]+479)//960,0)+1
    atplay[(st['pas'],st['s'])]=c.get(st['s'],0)
    m7.play_to(key,st['s']*960+480,st['pas']);d.w(shm+PLAY,st['s']);d.w(shm+PLAY+4,0);d.run(1)
    st['s']+=1
    if st['s']>=max(m7.count.get(key,16),1):m7.play_to(key,1<<40,st['pas']);st['s']=0;st['pas']+=1;m7.loop(key)
  tick(5);on(d,frames=1)
  while st['pas']<3:tick()
  self.assertEqual(m7.count[key],128,'New Clip 8 bars, given after the first loop')
  for pas in (1,2):
   hd={}
   for stp,pad,vel in m7.heard[key].get(pas,[]):hd[stp]=hd.get(stp,0)+1
   steps_=[k[1] for k in atplay if k[0]==pas];self.assertEqual(len(steps_),128,'pass %d is the whole 8-bar clip'%pas)
   for stp in steps_:self.assertGreaterEqual(hd.get(stp,0),atplay[(pas,stp)],'pass %d step %d: every note the clip holds plays'%(pas,stp))
   self.assertGreater(sum(hd.values()),100)
@unittest.skipUnless(N.BENTO_FW>=168,'1.6.8 only')
class NoSilence(unittest.TestCase):
 """exp33 (A1): every encoder of both rows is turned while the clip plays; the audio core's note list (M7Notes, fed with
 the real M4 records) must play every step at least as many hits as the old and the new pattern both have there: no step
 that had a hit before and after the change goes silent, in the bar of the change, the bars after it and the next pass."""
 @classmethod
 def setUpClass(cls):cls.d=boot();cls.snap=cls.d.snapshot()
 def run_clip(self,bars,encoders):
  d=self.d;d.restore(self.snap);drummer(d)
  m7=M7Notes(d,d.tracks()[0][0]);KEEP.append(m7);on(d,90);n=16*bars;self.assertEqual(len(m7.n),len(notes(d)),'the On write reached the audio core')
  while steps(d)>n:slow(d,7,-DETENT);d.run(10)                      # exp36: On gives 8 bars; back to the clip length tested
  d.run(90);self.assertEqual(steps(d),n);self.assertEqual(sorted(x[1] for x in m7.n),sorted(e[1] for e in notes(d)))
  fill(d,0);row2(d)                                                  # exp34: settings after On (Off changes nothing)
  while q(d,11)>0:d.turn(4,-DETENT*4);d.run(2)
  d.press(D.UP);d.run(60)
  shm=d.r(SHM_PTR);st={'pas':0,'last':None};start={};atplay={}
  def counts():
   out={}
   for e in notes(d):k=(e[1]+479)//960;out[k]=out.get(k,0)+1
   return out
  def drive(positions):
   for pos in positions:
    if st['last'] is None or pos<st['last']:
     if st['last'] is not None:m7.play_to(n*960,st['pas']);m7.c=0;st['pas']+=1
     start[st['pas']]=counts()
    atplay[(st['pas'],pos)]=counts().get(pos,0)    # what the clip holds on this step when its time comes
    m7.play_to(pos*960+480,st['pas']);st['last']=pos
    d.w(shm+PLAY,pos);d.w(shm+PLAY+4,0);d.run(1)
  drive(list(range(n))*2)
  for row,k,delta in encoders:
   if row:row2(d)
   drive(range(0,3));P=st['pas'];d.turn(k,delta,frames=0);drive(range(3,n));drive(range(n));drive([0])
   if row:d.press(D.UP);d.run(1)
   for pas in (P,P+1):
    hd={}
    for stp,pad in m7.heard.get(pas,[]):hd[stp]=hd.get(stp,0)+1
    for stp in range(n):
     want=min(start[pas].get(stp,0),atplay[(pas,stp)])
     self.assertGreaterEqual(hd.get(stp,0),want,'row %d encoder %d, pass %d, step %d: heard %d, at the start %d, when played %d'%(row+1,k+1,pas-P,stp,hd.get(stp,0),start[pas].get(stp,0),atplay[(pas,stp)]))
  return m7
 def test_every_encoder_on_a_one_bar_clip(self):
  self.run_clip(1,[(0,1,DETENT),(0,2,DETENT*4),(0,3,DETENT*3),(0,4,DETENT),(0,5,-DETENT),(0,6,DETENT*4),
                   (1,0,DETENT*8),(1,1,DETENT*4),(1,3,DETENT*8),(1,4,DETENT*8),(1,5,DETENT),(1,6,-DETENT),(1,7,DETENT),(0,0,DETENT)])
 def test_every_encoder_on_a_two_bar_clip(self):
  self.run_clip(2,[(0,1,DETENT),(0,2,DETENT*4),(0,3,-DETENT*3),(0,4,-DETENT),(0,5,DETENT*2),(0,6,-DETENT*4),
                   (1,0,-DETENT*8),(1,1,-DETENT*4),(1,4,DETENT*8),(1,5,-DETENT),(1,6,DETENT),(1,7,-DETENT),(0,0,DETENT)])



S35=Path('/tmp/exp35/shots')
def bdg_grooves(path):
 """[(name, bpm)] of a .bdg groove table (tools/drummer/FORMAT.md: 40-byte header, 40-byte entries, BPM u16 at +24)."""
 import struct
 b=open(path,'rb').read();g=struct.unpack_from('<H',b,32)[0]
 return [(b[40+40*i:64+40*i].split(b'\0')[0].decode(),struct.unpack_from('<H',b,64+40*i)[0]) for i in range(g)]
def texts(d):
 """A list that collects every label text the extension sets (native label text setter 081809DE)."""
 out=[];KEEP.append(out)
 def f():out.append(d.text(d.args()[1],40))
 d.hook(int('081809de',16),f);return out
def ink(s,y0,y1,x0,x1,ground=int('f1',16)):
 """Columns (x) in a screen box that hold anything but the ground."""
 import numpy as np
 c=np.where((s[y0:y1,x0:x1]!=ground).any(axis=0))[0];return [x0+int(x) for x in c]
@unittest.skipUnless(N.BENTO_FW>=168,'1.6.8 only')
class Exp35(unittest.TestCase):
 """exp35 (plan /tmp/exp35/PLAN.md items 2 and 3): the v5 library (five styles 01..05, each with its own fills), the
 groove's original BPM next to the Groove name, old projects with a style number of the 13-style library."""
 @classmethod
 def setUpClass(cls):
  lib=os.environ.get('BENTO_DRUMMER_DIR','dwork/sd_v3')
  if sorted(os.path.basename(f) for f in glob.glob(lib+'/*.bdg'))!=['01_Rock.bdg','02_Funk.bdg','03_Pop.bdg','04_Hip-hop.bdg','05_Soul.bdg']:
   raise unittest.SkipTest('BENTO_DRUMMER_DIR is not the v5 library')
  cls.lib=lib;cls.d=boot();cls.snap=cls.d.snapshot()
 def dev(self):self.d.restore(self.snap);return self.d
 def test_five_styles_and_the_groove_bpm(self):
  import glob as G
  d=self.dev();drummer(d);on(d);seen=texts(d);names=[]
  files=sorted(G.glob(self.lib+'/*.bdg'));widest=(0,'')
  for st,f in enumerate(files):
   self.assertEqual(q(d,0),st);table=bdg_grooves(f)
   for g,(name,bpm) in enumerate(table):
    self.assertEqual(q(d,1),g);seen.clear();d.full_repaint();s=d.screen()
    self.assertIn(name,seen);self.assertIn('%d BPM'%bpm,seen,'the BPM of %s'%name)
    title=ink(s,8,32,160,340);value=ink(s,35,59,150,330)
    self.assertTrue(title and value,name)
    self.assertTrue(any(x<232 for x in title) and any(x>=240 for x in title) and not any(232<=x<240 for x in title),'"Groove" | "%d BPM" apart: %s'%(bpm,name))
    self.assertLess(max(title),326,'the BPM stays clear of the Swing title');self.assertGreaterEqual(min(value),161);self.assertLess(max(value),319,'%s fits its cell'%name)
    if max(value)-min(value)>widest[0]:widest=(max(value)-min(value),name)
    if (name,bpm) in (('Half Shuffle',140),('Purdie Shuffle',130),('Slow 16ths',75)):S35.mkdir(parents=True,exist_ok=True);d.shot(str(S35/('exp35_bpm_%s.png'%name.replace(' ','_'))))
    slow(d,1,DETENT);d.run(30)
   self.assertEqual(q(d,1),len(table)-1,'the Groove list ends at the last groove of %s'%f)
   slow(d,0,DETENT);d.run(40)
  self.assertEqual(q(d,0),5,'exp37: five styles + User (the last)');print('widest groove name',widest)
  slow(d,0,-DETENT);d.run(40)   # exp37: back to Soul (User has no grooves without a saved one: no BPM)
  toggle(d);seen.clear();d.full_repaint();self.assertTrue(any(t.endswith(' BPM') for t in seen),'Off: the BPM stays (grey)')
 def test_old_project_styles_load(self):
  """A project saved by exp28..34 stores the 13-style index (1 << 8 | style): Rock, Funk, Hip-hop, Soul and Pop keep their
  style, every other style becomes Rock; a groove number past the new list plays its first groove; nothing crashes."""
  import re
  d=self.dev();drummer(d);on(d,90);slow(d,0,DETENT);d.run(60);d.footer_tap('Store');d.run(4);first_bar_only(d)
  d.press(D.PROJ);d.run(4);d.footer_tap('Projects');d.run(6);d.footer_tap('Save');d.run(40)
  if True:
   buf,fil,got,dst=int('20010000',16),int('20011000',16),int('20011400',16),int('20012000',16)
   d.u.mem_write(buf,b'\\Projects\\Demo\\project.xml\0');d.u.mem_write(fil,bytes(0x400));self.assertEqual(d.call(D.F_OPEN,fil,buf,1),0);out=b''
   while True:
    d.call(D.F_READ,fil,dst,0x1000,got);k=d.r(got);out+=bytes(d.u.mem_read(dst,k))
    if k<0x1000:break
   d.call(D.F_CLOSE,fil);x=out.decode('latin1')
  self.assertIn('bento_drum_style="%d"'%(1<<8|0x80|1),x,'exp35 saves the v5 index with bit 7')
  self.assertIn('bento_drum_r0_ms="%d"'%(1<<9|1<<8|0x80|1),x)
  for old,new in ((0,0),(1,1),(2,0),(3,0),(4,3),(5,4),(6,0),(7,0),(8,0),(9,2),(10,0),(11,0),(12,0),(40,0)):
   y=re.sub('bento_drum_style="[0-9]+"','bento_drum_style="%d"'%(1<<8|old),x)
   y=re.sub('bento_drum_r0_ms="[0-9]+"','bento_drum_r0_ms="%d"'%(1<<9|1<<8|old),y)
   w0=int(re.search('bento_drum_r0_0="(-?[0-9]+)"',y).group(1))&0xffffffff
   y=y.replace('bento_drum_r0_0="%s"'%re.search('bento_drum_r0_0="(-?[0-9]+)"',y).group(1),'bento_drum_r0_0="%d"'%((w0&~255|60)-(1<<32 if (w0&~255|60)>=1<<31 else 0)))   # groove 60: past every list
   d.put('Projects/Demo/project.xml',y.encode('latin1'));d.load_project(0);d.press(D.SEQ);d.run(10);d.footer_tap('Drummer');d.run(60)
   self.assertEqual(q(d,0),new,'old style %d -> %d'%(old,new));self.assertEqual(q(d,36),1)
   on(d)   # exp37: written once touched (the test cut the clip by hand: the rewrite warning)
   if q(d,31)==2:answer(d,'Rewrite',60)
   self.assertEqual(q(d,1),0,'groove 60 of an old project -> the first groove');self.assertTrue(notes(d),'bars written')
   d.footer_tap('Back');d.run(20);self.assertEqual(q(d,0),new,'the memory\'s style maps the same way')

S36=Path('/tmp/exp36/shots');S36.mkdir(parents=True,exist_ok=True)
FAKE_M7X=r"""
/* tests only: an M7 extension that is "loaded with hook 0"; m7x_filter_slope logs (handle, bits) at 3800FF00.. */
typedef unsigned int u32;
u32 m7x_status(u32 *hooks){if(hooks)*hooks=3;return 2;}
void m7x_bp_res(u32 h,u32 f,u32 v){(void)h;(void)f;(void)v;}   /* exp37: Band Pass resonance (feature/m7-ext 71e74c4) */
void m7x_filter_slope(u32 handle,u32 bits){volatile u32 *l=(volatile u32*)0x2003f000u;u32 n=l[0];if(n<14){l[1+2*n]=handle;l[2+2*n]=bits;l[0]=n+1;}}
int m7x_filter_slope_pad(u32 sound,u32 on){volatile u32 *l=(volatile u32*)0x2003f080u;u32 n=l[0];if(n<14){l[1+2*n]=sound;l[2+2*n]=on;l[0]=n+1;}return 1;}
void m7x_poll(void){}
int m7x_keys(u32 handle,u32 *out){(void)handle;(void)out;return 1;}
void m7x_note(u32 kind,u32 h,u32 w){(void)kind;(void)h;(void)w;}   /* exp42: slope.c's tap log */
"""
def ext_with_fake_m7x():
 sys.path.insert(0,str(repo()/'tools/ext/port'));import build_ext as BE;sys.path.pop(0)
 t=Path(tempfile.mkdtemp());f=t/'fake_m7x.c';f.write_text(FAKE_M7X);out=t/'ext.bin'
 BE.build(build_dir(),out,[x for x in BE.DEFAULT if x.name!='m7x.c']+[f]);return D.read_ext(out)
@unittest.skipUnless(N.BENTO_FW>=168,'1.6.8 only')
class Exp36(unittest.TestCase):
 """exp36 (29 Nov 2026, plan /tmp/exp36/PLAN_A_UI.md): the Drummer clip workflow (On asks Overwrite / New clip, the
 clip is written once, a new clip object in the row is found again), tap pairs (Swing / Tempo, Humanize / Dynamics, Hats /
 Hat Open), the mini pads hidden in the Drummer view only, the filter slope tap on synth tracks."""
 @classmethod
 def setUpClass(cls):cls.d=boot();cls.snap=cls.d.snapshot()
 def dev(self):self.d.restore(self.snap);return self.d
 def test_on_asks_for_a_clip_with_notes_new_clip_and_cancel(self):
  d=self.dev();drummer(d);c=container(d)   # exp37: a clip with notes that are not the Drummer's (one snare, put in directly)
  d.u.mem_write(c,struct.pack('<6I',1|2<<16,0,240,99,100<<16,0));d.w(c+int('3000',16),1);d.run(4);first=notes(d)
  toggle(d,20);self.assertEqual(q(d,31),1,'notes: the prompt')
  d.full_repaint();d.shot(str(S36/'drummer_on_prompt.png'));self.assertGreater(screen_has(d,250,250,1030,306),500,'three buttons')
  answer(d,'Cancel',20);self.assertEqual((q(d,22),q(d,31)),(0,0),'Cancel: off, as it was');self.assertEqual(notes(d),first)
  toggle(d,20);answer(d,'New clip',120)
  self.assertEqual(q(d,35),1,'the view shows the new clip in the next row');self.assertEqual(q(d,22),1);self.assertEqual(steps(d),128)
  self.assertTrue(notes(d),'written there');self.assertEqual(q(d,0),0)
  d.footer_tap('Steps');d.run(6)
 def test_a_new_clip_object_in_the_row_is_written(self):
  """exp36 bug 7 (clip deleted in Launch, or Seq 2 selected in Launch, then Drummer On: nothing written). The clip
  object of the row is resolved fresh: after Undo (which puts a NEW clip object into the row) a turn writes into it, and
  a clip made in another row (as Launch makes it) is written at On."""
  d=self.dev();drummer(d);on(d,90);seq0=d.r(view(d)+int('113e4',16))
  slow(d,1,DETENT);d.run(90);menu(d,'Undo',40);seq1=d.r(view(d)+int('113e4',16));self.assertNotEqual(seq0,seq1,'Undo made a new clip object')
  n=notes(d);slow(d,1,DETENT);d.run(90);self.assertNotEqual(notes(d),n,'a turn writes into the new object');self.assertEqual(q(d,18),0)
  owner=d.r(view(d)+int('113e8',16));tmp=int('20010300',16);d.w(tmp,owner)
  d.call(int('08138168',16)|1,MODEL,tmp,2,1);d.run(20);self.assertEqual(q(d,35),2,'Seq 3 selected (made as Launch makes it)')
  self.assertEqual(notes(d),[]);on(d,90);self.assertEqual(q(d,22),1);self.assertTrue(notes(d),'written');self.assertEqual(steps(d),128)
 def test_tap_pairs_tempo_dynamics_hat_open(self):
  d=self.dev();drummer(d);on(d,90);self.assertEqual(q(d,32),0)
  bpm=q(d,34);d.tap(400,30);d.run(6);self.assertEqual(q(d,32),1,'Swing -> Tempo');self.assertEqual(q(d,16),0)
  slow(d,2,DETENT*4);d.run(10);self.assertGreater(q(d,34),bpm,'the project tempo moves');n=notes(d);d.run(60);self.assertEqual(notes(d),n,'Tempo is no Drummer value')
  d.tap(560,30);d.run(6);self.assertEqual(q(d,32),3,'Humanize -> Dynamics');self.assertEqual(q(d,33),50)
  spread=lambda:max(e[4]>>16 for e in notes(d))-min(e[4]>>16 for e in notes(d))
  s0=spread();slow(d,3,-DETENT*20);d.run(90);self.assertEqual(q(d,33),0);self.assertLess(spread(),s0,'Dynamics 0: hits alike')
  d.tap(1040,100);d.run(6);self.assertEqual(q(d,32),7,'Hats -> Hat Open');self.assertEqual(q(d,16),1,'the tap selects its row')
  d.full_repaint();d.shot(str(S36/'drummer_tap_pairs.png'))
  d.footer_tap('Steps');d.run(6);d.footer_tap('Drummer');d.run(10);self.assertEqual(q(d,32),0,'back to the first values when the view is left')
 def test_mini_pads_hidden_in_the_drummer_view_only(self):
  d=self.dev();d.press(D.SEQ);d.run(10);d.full_repaint();self.assertGreater(screen_has(d,190,432,296,474),300,'Steps: the mini pads')
  d.footer_tap('Drummer');d.run(20);d.full_repaint();self.assertLess(screen_has(d,190,432,296,474),20,'Drummer: none')
  d.footer_tap('Steps');d.run(20);d.full_repaint();self.assertGreater(screen_has(d,190,432,296,474),300,'back in Steps')
 def test_view_design_screens(self):
  d=self.dev();drummer(d);on(d,90);play(d,range(37),frames=1);d.full_repaint();d.shot(str(S36/'drummer_view_v3b.png'))
  s=d.screen();x=160+4*70-24;self.assertNotEqual(int(s[200,x]),int('f1',16),'a quarter line after step 4')
  dots=[int(s[170+8*28+11,160+k*70+11]) for k in range(16)]   # the Perc lane (no pad in the paired layout): dots only
  self.assertTrue(all(v!=int('f1',16) for v in dots),'every step of an empty lane is a dot: %r'%dots)
 def test_filter_slope_tap(self):
  """exp45 (decided 2 Dec): Low Pass 24 is a Type entry (Low Pass · Low Pass 24 · High Pass ...); the Cutoff tap is
  gone for synth filters. The emulator's encoder turns do not reach this page, so the turn records go straight to the
  extension's drum op 4 (as the M7 record path does)."""
  d=D.Device168(Path(D.image_path()).read_bytes(),{'Projects/Demo/project.xml':D.project([('samtrack','Kit'),('wttrack','Bass')]),'Playground/ext.bin':ext_with_fake_m7x()})
  KEEP.append(d);d.boot();stopped(d);d.run(2);d.press(D.RIGHT);d.run(4);d.press(D.INST);d.run(20);d.tap(950,150);d.run(10)
  log=lambda:[(d.r(int('2003f004',16)+8*i),d.r(int('2003f008',16)+8*i)) for i in range(d.r(int('2003f000',16)))]
  bass=d.tracks()[1][0];self.assertEqual(log(),[],'nothing sent while every track is 12 dB')
  d.full_repaint();d.tap(404,30);d.run(10);self.assertEqual(log(),[],'a Cutoff tap no longer switches 24 dB')
  v=d.r(int('300366e8',16)+int('2c',16));bar=next(b for b in range(v,v+int('30000',16),4) if d.r(b)==int('081b5718',16) and d.r(b+int('38',16)+int('468',16)+int('9c',16))&65535==int('d0',16))
  slot=bar+int('38',16)+int('468',16);rec=int('20010800',16)
  def turn(n):
   for i in range(5):d.w(rec+4*i,0)
   d.w(rec+16,n&0xffffffff);r=d.call(d.r(int('38000040',16)),4,int('ab',16)|1<<16,rec);d.run(4);d.full_repaint();d.run(2);return r
  self.assertEqual(turn(12800),1,'up from Low Pass: taken');self.assertEqual(log()[-1:],[(bass,1)],'Filter 1 = 24 dB')
  self.assertEqual(d.text(slot+int('a8',16)+int('31',16)),'Low Pass 24');d.shot(str(S36/'type_lp24.png'))
  self.assertEqual(turn(-12800),1,'down from Low Pass 24: taken');self.assertEqual(log()[-1],(bass,0),'back to 12 dB')
  self.assertEqual(d.text(slot+int('a8',16)+int('31',16)),'Low Pass')
  turn(12800);self.assertEqual(turn(12800),0,'up from Low Pass 24: to the native list');self.assertEqual(log()[-1],(bass,0))
  turn(12800);d.press(D.PROJ);d.run(4);d.footer_tap('Projects');d.run(6);d.footer_tap('Save');d.run(40)
  d.w(int('2003f000',16),0);d.load_project(0);d.run(20);self.assertIn(1,[b for h,b in log()],'sent again after the project load (%r)'%log())

def read_file(d,path):
 buf,fil,got,dst=int('20010000',16),int('20011000',16),int('20011400',16),int('20012000',16)
 d.u.mem_write(buf,path.encode()+b'\0');d.u.mem_write(fil,bytes(0x400))
 if d.call(D.F_OPEN,fil,buf,1):return None
 out=b''
 while True:
  d.call(D.F_READ,fil,dst,0x1000,got);n=d.r(got);out+=bytes(d.u.mem_read(dst,n))
  if n<0x1000:break
 d.call(D.F_CLOSE,fil);return out
def clip_name(d,v):
 d.w(int('20010300',16),d.r(v+int('11cd00',16)));d.call(int('08134d6a',16)|1,MODEL,int('20010300',16),int('82',16),int('20010400',16));return d.text(int('20010400',16))
KEYS={'A':(122,207),'S':(246,207),'enter':(1036,454),'cancel':(718,454)}

@unittest.skipUnless(N.BENTO_FW>=168,'1.6.8 only')
class Exp37(unittest.TestCase):
 """exp37 (plan C item 2): Save as Groove - the Seq view burger of a drum clip (Lane Off), the native Rename Seq
 keyboard titled "Groove name:", \\Drummer\\06_User.bdg rebuilt on the file thread while stopped, style "User"."""
 def seqview(self):
  d=boot();drummer(d);on(d);d.run(60);n=notes(d);d.footer_tap('Seq');d.run(20)
  v=d.r(int('300366e8',16)+int('2c',16));self.assertEqual(d.page(),int('17',16));return d,v,n
 def open_kb(self,d):
  d.tap(*D.BURGER);d.run(8);d.tap(1188,266);d.run(10);self.assertEqual(d.page(),6,'the native keyboard page')   # exp44: burger 3 x 3 (cell 6)
 def test_save_and_user_style(self):
  d,v,n=self.seqview();self.assertIsNone(read_file(d,'\\Playground\\Drummer\\06_User.bdg'))
  self.open_kb(d);d.full_repaint();d.shot(str(SHOTS/'exp37_groove_keyboard.png'))
  d.tap(*KEYS['A']);d.run(4);d.tap(*KEYS['enter']);d.run(40)
  self.assertEqual(d.page(),int('17',16));self.assertEqual(clip_name(d,v),'Seq 1','the clip keeps its name')
  u=read_file(d,'\\Playground\\Drummer\\06_User.bdg');self.assertIsNotNone(u);self.assertEqual(u[:4],b'BDG1')
  self.assertEqual(struct.unpack_from('<H',u,32)[0],1);self.assertEqual(u[40:48],b'User 1A\0')
  self.assertEqual(struct.unpack_from('<H',u,40+30)[0],8,'8 bars');self.assertGreater(struct.unpack_from('<H',u,34)[0],0,'fills of the style')
  # a second groove is appended
  self.open_kb(d);d.tap(*KEYS['S']);d.run(4);d.tap(*KEYS['enter']);d.run(40)
  u=read_file(d,'\\Playground\\Drummer\\06_User.bdg');self.assertEqual(struct.unpack_from('<H',u,32)[0],2);self.assertEqual(u[80:88],b'User 2S\0')
  d.footer_tap('Drummer');d.run(40)
  for _ in range(5):slow(d,0,DETENT);d.run(10)
  d.run(80);self.assertEqual(q(d,0),5,'style User');self.assertTrue(notes(d),'written from the user groove')
  d.full_repaint();d.shot(str(SHOTS/'exp37_user_style.png'))
 def test_cancel_saves_nothing(self):
  d,v,n=self.seqview();self.open_kb(d);d.tap(*KEYS['A']);d.run(4);d.tap(*KEYS['cancel']);d.run(40)
  self.assertEqual(clip_name(d,v),'Seq 1');self.assertIsNone(read_file(d,'\\Playground\\Drummer\\06_User.bdg'))
 def test_no_write_while_playing(self):
  d,v,n=self.seqview();self.open_kb(d);d.tap(*KEYS['A']);d.run(4)
  shm=d.r(SHM_PTR)
  d.tap(*KEYS['enter'],after=0)
  for i in range(40):d.w(shm+PLAY,i%16);d.w(shm+PLAY+4,0);d.run(1)
  self.assertIsNone(read_file(d,'\\Playground\\Drummer\\06_User.bdg'),'no card write while a clip plays')
  stopped(d);T=int('3001fe2c',16);d.w(T,d.r(T)+1300)   # 1.3 s later (the emulator's tick moves slowly)
  for i in range(300):
   if read_file(d,'\\Playground\\Drummer\\06_User.bdg'):break
   d.run(1)
  self.assertIsNotNone(read_file(d,'\\Playground\\Drummer\\06_User.bdg'),'written after the stop')

 def test_seq_footer_does_not_blink_on_lane(self):
  """exp37 (the "Seq" footer button blinked when Lane was turned; exp36 emulator: one frame unlit on a melodic
  track). Every frame after each Lane detent, on a melodic and a drum track, the footer stays the same with Seq lit."""
  ROOT=int('300366e8',16)
  def foot(d):
   out=[]
   for k in range(6):
    for base in (int('564',16),int('a44',16)):
     w=ROOT+base+k*int('d0',16)
     if not d.b(w+int('30',16)):out.append((d.text(w+int('3c',16)+int('31',16),16),d.b(w+int('ac',16))))
   return tuple(out)
  for track in (0,1):
   d=boot()
   if track:d.press(D.RIGHT);d.run(6)
   d.press(D.SEQ);d.run(10);d.footer_tap('Seq');d.run(20);ref=foot(d);self.assertIn(('Seq',1),ref)
   for delta in (DETENT,DETENT,-2*DETENT):
    slow(d,7,delta,frames=0)
    for i in range(30):d.run(1);self.assertEqual(foot(d),ref,'track %d, frame %d after a Lane detent'%(track,i))

 def test_seq_len_reaches_the_audio_core(self):
  """exp37 (Seq Len turned down while playing changed only the display; "1 bar" kept playing 4 bars): every Seq Len
  change in the merged Seq view (bars and steps) sends the audio core 3E {track handle, 62, steps, row} (model post D7),
  not only the CLIP-handle record its router drops."""
  d=boot();kit=d.tracks()[0][0];d.press(D.SEQ);d.run(10);d.footer_tap('Seq');d.run(20);take=records(d);take()
  def sent():return [r for r in take() if r[0]==kit and r[1]==int('62',16)]
  v=d.r(int('300366e8',16)+int('2c',16));cnt=lambda:d.r(v+int('11cd18',16));prev=cnt();changes=0
  for n in [1]*7+[-1]*5:   # bars, the stops (1, 2, 4) hold two detents (exp23): every change must reach the audio core
   slow(d,4,n*DETENT);d.run(8);c=cnt();r=sent()
   if c!=prev:changes+=1;self.assertIn((kit,int('62',16),c,0),r,'%d -> %d steps'%(prev,c));prev=c
  self.assertGreaterEqual(changes,3,'longer and shorter')
  # steps mode (Length tap) on a melodic clip (on a drum clip the tap is not verified in the emulator)
  d=boot();bass=d.tracks()[1][0];d.press(D.RIGHT);d.run(6);d.press(D.SEQ);d.run(10);d.footer_tap('Seq');d.run(20);take=records(d);take()
  v=d.r(int('300366e8',16)+int('2c',16));cnt=lambda:d.r(v+int('11cd18',16))
  def sent():return [r for r in take() if r[0]==bass and r[1]==int('62',16)]
  d.tap(720,30);d.run(10)
  slow(d,4,-DETENT);d.run(10);r=sent();self.assertTrue(r and r[-1][2]==cnt(),'steps mode, one step shorter: %r'%r)

 def test_tempo_reaches_the_audio_core(self):
  """exp37 (Drummer Tempo did nothing on the device): the Tempo pair sends 3E {FFFFFFFE, 8C, bpm} (model D4) as the
  native Tracks BPM cell does, besides the settings node's record."""
  d=boot();take=records(d);drummer(d);on(d);d.run(20);take();d.tap(400,30);d.run(6);slow(d,2,DETENT);d.run(10)
  bpm=q(d,34);r=take();self.assertIn((int('fffffffe',16),int('8c',16),bpm,0),r,r)

 def test_chord_view_keeps_its_encoders(self):
  """exp37 ("in the chord mode I am missing quite a lot of encoders"; since exp34 the Chord view showed the native
  Event row once the merged Seq view had titled the shared Bars descriptor "Seq Len"). After Seq, then Chord: the chord row."""
  d=boot();d.press(D.RIGHT);d.run(6);d.press(D.SEQ);d.run(12);d.footer_tap('Seq');d.run(20);d.footer_tap('Chord');d.run(20)
  v=d.r(int('300366e8',16)+int('2c',16));bar=v+int('55f0',16)
  names=[d.text(bar+int('38',16)+k*int('468',16)+int('3c8',16)+int('31',16),20) for k in range(8)]
  d.full_repaint();d.shot('/tmp/exp37/shots/chord_after_fix.png')
  self.assertEqual(names[0],'Chord type',names);self.assertIn('Voicing',names);self.assertEqual(names[7],'Bars',names)
  d.footer_tap('Seq');d.run(20);d.footer_tap('Chord');d.run(20)
  self.assertEqual(d.text(bar+int('38',16)+int('3c8',16)+int('31',16),20),'Chord type','again after Seq')

 def test_seq_view_names_grey_and_quiet(self):
  """exp37: Seq-page encoder names in the Drummer grey (#757C7B, palette B6); the piano page stays quiet while
  nothing changes (no repaint per frame from the colour)."""
  for track in (0,1):
   d=boot()
   if track:d.press(D.RIGHT);d.run(6)
   d.press(D.SEQ);d.run(10);d.footer_tap('Seq');d.run(30)
   v=d.r(int('300366e8',16)+int('2c',16));bar=v+int('55f0',16)
   ink=[d.b(bar+int('38',16)+k*int('468',16)+int('3c8',16)+int('53',16)) for k in range(8) if not d.b(bar+int('38',16)+k*int('468',16)+int('30',16))]
   self.assertTrue(ink and all(c==int('b6',16) for c in ink),ink)
   ops=d.dma.ops;d.run(60);self.assertEqual(d.dma.ops-ops,0,'track %d: idle'%track)

 def test_no_on_switch_claim_and_rewrite_warning(self):
  """exp37 (30 Nov): opening the view writes nothing; a knob writes an empty clip at once; a clip with other notes
  asks Overwrite / New clip / Cancel; the Drummer's own clip edited outside asks "Drummer will rewrite this clip"
  (Rewrite / Cancel); leaving the view ends it, the notes stay; the burger has no On line."""
  d=boot();drummer(d);self.assertEqual(notes(d),[],'opening writes nothing');self.assertEqual(q(d,22),0)
  slow(d,5,DETENT);d.run(60);self.assertEqual(q(d,22),1,'a knob turns it on');n=notes(d);self.assertTrue(n)
  d.footer_tap('Steps');d.run(60);d.footer_tap('Drummer');d.run(30);self.assertEqual(q(d,22),0,'left = off');self.assertEqual(notes(d),n,'notes stay')
  slow(d,5,DETENT);d.run(60);self.assertEqual(q(d,31),0,'own unchanged clip: no prompt');self.assertEqual(q(d,22),1)
  d.footer_tap('Steps');d.run(60)
  c=container(d);e=bytearray(d.u.mem_read(c,24));struct.pack_into('<I',e,0,1|15<<16);d.u.mem_write(c,bytes(e));d.run(4)   # an edit outside
  d.footer_tap('Drummer');d.run(30);slow(d,5,DETENT);d.run(10);self.assertEqual(q(d,31),2,'edited outside: the rewrite warning')
  d.full_repaint();d.shot('/tmp/exp37/shots/drummer_rewrite_warning.png')
  d.tap(800,278);d.run(10);self.assertEqual((q(d,31),q(d,22)),(0,0),'Cancel')
  slow(d,5,DETENT);d.run(10);d.tap(500,278);d.run(60);self.assertEqual(q(d,22),1,'Rewrite')

if __name__=='__main__':unittest.main()
