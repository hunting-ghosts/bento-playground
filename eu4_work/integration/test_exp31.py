"""exp31 (27 Nov 2026; /tmp/exp31/PLAN.md), 1.6.8 only, on the whole emulated M4 (port/device168.py) with the real
extension (tools/ext/port/build_ext.py against this build). Emulator evidence, not hardware evidence; screens go to
/tmp/exp31/shots. Addresses are written as int('...',16) so make_tree leaves them. The Drummer itself: test_drummer.py.

- A8 MIXER opens on Track: the pending tab was applied only when a later M7 record arrived (tab_tick ran from fx_dispatch
  only). The emulator has no M7, so "press, release, no further record" is its model of the worst case; every build back
  to exp22 opens on Level in that model, this one on Track. With a record in every frame all builds open on Track, so
  what the device's M7 really sends after the release is not known here.
- A1: what the native Step Count encoder of the one-shot Seq view sends (stock image): model post D7, audio core record
  3E {track handle, 62, steps, clip row}; CF sends the CLIP handle instead.
- A2: Settings New Clip on every clip construction (FinalizeBankLoading too) and kept over a power cycle (pads.txt).
- A6 / A9: the one-shot Seq view is the piano roll (page 17) with the merged row; SEQ cycles Steps, Seq, Euclid, Drummer.
- A7: the Select / Store button is never lit without being pressed."""
import sys as _s,pathlib as _p;_s.path.insert(0,str(next(p for p in _p.Path(__file__).resolve().parents if (p/'eu4_work/integration/native_ids.py').exists())/'eu4_work/integration'));import native_ids as N
import os,sys,glob,json,struct,subprocess,tempfile,unittest
from pathlib import Path
KEEP=[]
if N.BENTO_FW>=168:
 sys.path.insert(0,str(Path(__file__).resolve().parent/'port'));import device168 as D;sys.path.pop(0)
SHOTS=Path('/tmp/exp31/shots');SHOTS.mkdir(parents=True,exist_ok=True)
DETENT=12800
SHM_PTR=int('3000f65c',16);PLAY=int('4888',16);REG=int('30032de4',16)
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
 return {'Playground/Drummer/'+os.path.basename(f):open(f,'rb').read() for f in fs}
def syms():return json.loads((build_dir()/'manifest.json').read_text())['ui_symbols']
TRACKS4=[('samtrack','Kit'),('wttrack','Wave'),('samtrack','Drums'),('multisamtrack','Keys')]
def stopped(d):
 shm=d.r(SHM_PTR)
 for t in range(8):d.w(shm+PLAY+16*t,0xffffffff);d.w(shm+PLAY+16*t+4,0xffffffff)
def boot(ext=True,tracks=TRACKS4,files=None,image=None):
 f={'Projects/Demo/project.xml':D.project(tracks)}
 if ext:f['Playground/ext.bin']=ext_bin();f.update(grooves())
 f.update(files or {})
 d=D.Device168(image or Path(D.image_path()).read_bytes(),f);KEEP.append(d);d.boot();stopped(d);d.run(2);return d
def widgets(d):
 """[(text, 'tab' | 'act', lit, pressed, left, width)] of the visible footer buttons."""
 out=[]
 for k in range(6):
  for base,kind in ((int('564',16),'act'),(int('a44',16),'tab')):
   w=D.ROOT+base+k*int('d0',16)
   if not d.b(w+int('30',16)):out.append((d.text(w+int('3c',16)+int('31',16),32),kind,d.b(w+int('ac',16)),d.b(w+int('b0',16)),d.r(w+4),d.r(w+12)))
 return out
def lit(d):return [w[0] for w in widgets(d) if w[2] and w[1]=='tab']
def labels(d):return [f[0] for f in d.footer()]
def read_file(d,path):
 buf,fil,got,dst=int('20010000',16),int('20011000',16),int('20011400',16),int('20012000',16)
 d.u.mem_write(buf,path.encode()+b'\0');d.u.mem_write(fil,bytes(0x400))
 if d.call(D.F_OPEN,fil,buf,1):return None
 d.call(D.F_READ,fil,dst,0x1000,got);n=d.r(got);d.call(D.F_CLOSE,fil);return bytes(d.u.mem_read(dst,n)).decode()
def clips(d,t):
 """[(row, Step Count)] of track t's clips (native track / child / type lookups)."""
 out=[];d.w(0x20010400,0);d.call(int('8134dbc',16),D.MODEL,t,0x20010400);tr=d.r(0x20010400)
 for i in range(32):
  d.w(0x20010410,tr);d.w(0x20010420,0)
  if not d.call(int('8134d76',16),D.MODEL,0x20010410,i,0x20010420):break
  h=d.r(0x20010420);d.w(0x20010430,h)
  if d.call(int('8135490',16),D.MODEL,0x20010430)==0x18:out.append((d.prop(h,0x73),d.prop(h,0x62)))
 return sorted(out)
def project_row(d):d.press(D.PROJ);d.footer_tap('Settings');d.run(4);d.tap(560,315);d.run(3)
def records(d):
 from unicorn import UC_HOOK_MEM_WRITE
 shm=d.r(SHM_PTR);touched=set()
 def wr(u,acc,a,size,v,x):touched.add((a-shm)//24)
 KEEP.append((wr,touched));d.u.hook_add(UC_HOOK_MEM_WRITE,wr,begin=shm,end=shm+int('5ff',16))
 def take():
  out=[]
  for i in sorted(touched):
   r=struct.unpack('<6I',bytes(d.u.mem_read(shm+i*24,24)))
   if r[0]==int('3e',16):out.append((r[2],r[3],r[4],r[5]))
  touched.clear();return out
 return take


@unittest.skipUnless(N.BENTO_FW>=168,'1.6.8 only')
class MixerOpens(unittest.TestCase):
 """A8 (hardware, every time on exp30: Settings "Mixer Opens" = Track, MIXER opens on Level)."""
 @classmethod
 def setUpClass(cls):cls.d=boot();cls.snap=cls.d.snapshot()
 def dev(self):self.d.restore(self.snap);return self.d
 def press(self,d,hold=8,after=40,records=False):
  """MIXER as the hardware sends it: the press record, `hold` frames, the release record, then frames with no further
  M7 record (records=True: one harmless record per frame, the earlier emulator model)."""
  def frames(n):
   for _ in range(n):
    if records:d.event(0x10)
    d.frame()
  d.event(int('af',16),D.MIXER);frames(hold);d.event(int('b0',16),D.MIXER);frames(after)
 def test_opens_on_track_without_any_later_m7_record(self):
  d=self.dev();self.press(d);self.assertEqual(d.page(),0x1f);self.assertEqual(lit(d),['Track'])
  d.full_repaint();d.shot(str(SHOTS/'mixer_opened_on_track.png'))
 def test_opens_on_track_with_records_and_from_every_page(self):
  for name,go in (('Tracks',None),('Seq',D.SEQ),('Inst',D.INST),('Launch',D.LAUNCH),('Proj',D.PROJ),('Fx',D.FX)):
   for rec in (False,True):
    d=self.dev()
    if go is not None:d.press(go);d.run(20)
    self.press(d,records=rec);self.assertEqual((d.page(),lit(d)),(0x1f,['Track']),(name,rec))
 def test_short_and_long_presses(self):
  for hold in (1,2,4,16,22):
   d=self.dev();self.press(d,hold=hold);self.assertEqual(lit(d),['Track'],hold)
 def test_from_the_drummer_view(self):
  d=self.dev();d.press(D.SEQ);d.run(10);d.footer_tap('Drummer');d.run(30);self.press(d);self.assertEqual(lit(d),['Track'])
 def test_mixer_opens_level_setting_and_the_cycle(self):
  d=self.dev();project_row(d);d.turn(2,DETENT);d.run(4)             # Mixer Opens -> Level
  d.press(D.TRACKS);d.run(10);self.press(d);self.assertEqual(lit(d),['Level'])
  d=self.dev();self.press(d,after=6);self.assertEqual(lit(d),['Track'])
  self.press(d,after=40);self.assertEqual(lit(d),['Level'],'a second MIXER press goes on to Level and stays there')
  self.press(d);self.assertEqual(lit(d),['Pan']);self.press(d);self.press(d);self.press(d);self.assertEqual(lit(d),['Track'])
 def test_a_tap_on_level_after_the_open_stays(self):
  d=self.dev();self.press(d,after=30);self.assertEqual(lit(d),['Track'])
  d.footer_tap('Level');d.run(60);self.assertEqual(lit(d),['Level'])


@unittest.skipUnless(N.BENTO_FW>=168,'1.6.8 only')
class LengthAsStock(unittest.TestCase):
 """A1: the stock image is the oracle for how a clip length reaches the audio core."""
 def test_native_step_count_encoder_posts_d7_and_addresses_the_track(self):
  p=os.environ.get('BENTO_STOCK_IMAGE','fw168/bento1.bin')
  if not os.path.exists(p):self.skipTest('stock 1.6.8 image not available (BENTO_STOCK_IMAGE)')
  d=boot(ext=False,tracks=[('wttrack','Wave'),('samtrack','Kit')],image=Path(p).read_bytes());take=records(d);posts=[]
  def post():
   e=struct.unpack('<5I',bytes(d.u.mem_read(d.args()[1],20)));posts.append((e[0]&0xffff,e[1],e[2],e[3]))
  d.hook(D.MODEL_POST,post);d.u.ctl_remove_cache(0x08040000,0x08200000)
  d.press(D.LAUNCH);d.run(5);d.tap(244,240);d.run(4)                 # a second clip on the kit track, row 3
  kit=d.tracks()[1][0];self.assertEqual(clips(d,1),[(0,16),(3,16)])
  new=[r for r in take() if r[1]==0x62];self.assertEqual(new,[(kit,0x62,16,3)],'a new clip is announced as track + row')
  d.press(D.RIGHT);d.run(4);d.press(D.SEQ);d.run(10);d.footer_tap('Sequence');d.run(10);take();posts.clear()
  d.turn(3,DETENT);d.run(8)                                          # the native Step Count encoder
  p62=[x for x in posts if x[2]==0x62];self.assertEqual([x[0] for x in p62],[int('d7',16)],p62);seq=p62[0][1]
  sent=[r for r in take() if r[1]==0x62];self.assertEqual(len(sent),1);self.assertEqual(sent[0][0],kit,'track handle, not the clip')
  self.assertNotEqual(seq,kit);row=d.prop(seq,0x73);self.assertEqual(sent[0][3],row,'the clip row is the last word')
  e=0x20010600
  for i,v in enumerate((int('cf',16),seq,0x62,48,0)):d.w(e+4*i,v)
  d.call(D.MODEL_POST,D.MODEL,e);d.run(4);sent=[r for r in take() if r[1]==0x62]
  self.assertEqual(sent,[(seq,0x62,48,0)],'CF (what exp29/30 posted) addresses the clip handle: no track, no row')


@unittest.skipUnless(N.BENTO_FW>=168,'1.6.8 only')
class NewClip(unittest.TestCase):
 """A2 (first clip on a fresh kit track has Step Count 16, Settings New Clip = 8 bars)."""
 KIT=('<?xml version="1.0" encoding="UTF-8"?>\n<document>\n    <session version="2">\n        <track type="samtrack"><params cellname="MyKit"/></track>\n    </session>\n</document>\n').encode()
 TR=[('wttrack','Wave'),('samtrack','Kit')]
 def eight_bars(self,d):d.call(syms()['perf_session']|1,1,4);d.run(4) # exp33: New Clip 8 bars (index 3 + 1); the Settings row itself: DEVICE168 Exp25NewClip
 def test_kit_loaded_from_the_browser_onto_an_empty_track(self):
  d=boot(tracks=self.TR,files={'UserPatches/OneShots/MyKit/patch.xml':self.KIT});self.eight_bars(d)
  d.press(D.RIGHT);d.run(4);d.press(D.RIGHT);d.run(4);d.press(D.INST);d.run(10);self.assertIn('Load',labels(d))
  d.footer_tap('Load');d.run(40);self.assertEqual([n for _,n in d.tracks()],['Wave','Kit','MyKit'])
  self.assertEqual(clips(d,2),[(0,128)],'the first clip of the loaded kit has the New Clip length (exp33: 8 bars = 128 steps of 1/16, item 16)')
  d.press(D.SEQ);d.run(10);self.assertEqual(d.page(),0x27)
 def test_tracks_that_come_out_of_a_load_without_a_clip(self):
  # SessionMgr::FinalizeBankLoading constructs the missing sequence itself (08140008) before the track preparation
  d=boot(tracks=self.TR);hits,h=d.count_calls(int('08140008',16));self.eight_bars(d)
  d.load_project(0);self.assertEqual(len(hits),2);self.assertEqual((clips(d,0),clips(d,1)),([(0,128)],[(0,128)]))
  d.u.hook_del(h)
 def test_saved_clips_keep_their_length(self):
  d=boot(tracks=self.TR);d.press(D.LAUNCH);d.run(5);d.tap(84,200);d.run(4)       # a second clip (stock length), so there is something to save
  d.press(D.PROJ);d.run(4);d.footer_tap('Projects');d.run(6);d.footer_tap('Save');d.run(40)
  self.assertIn('notestepcount="16"',read_file(d,'\\Projects\\Demo\\project.xml') or '')
  self.eight_bars(d);d.load_project(0);self.assertEqual((clips(d,0),clips(d,1)),([(0,16),(1,16)],[(0,16)]))
 def test_new_clip_and_mixer_opens_survive_a_power_cycle(self):
  d=boot(tracks=self.TR);project_row(d);d.turn(3,DETENT);d.run(4);d.turn(2,DETENT);d.run(4)   # New Clip 2 bars (exp33: one detent up from 1 bar), Mixer Opens Level
  shm=d.r(SHM_PTR)
  for k in range(200):d.w(shm+PLAY,k//4%16);d.w(shm+PLAY+4,0);d.run(1)                        # a clip plays (the position moves): no card write
  self.assertNotIn('session',read_file(d,'\\Playground\\pads.txt') or '','nothing is written while a clip plays')
  stopped(d);d.run(120);txt=read_file(d,'\\Playground\\pads.txt');self.assertIn('session 18\r\n',txt)
  d2=boot(tracks=self.TR,files={'Playground/pads.txt':txt.encode()})
  d2.press(D.LAUNCH);d2.run(5);d2.tap(84,200);d2.run(4);self.assertEqual(clips(d2,0)[-1],(1,32),'New Clip is 2 bars again after the boot')
  d2.event(int('af',16),D.MIXER);d2.run(8);d2.event(int('b0',16),D.MIXER);d2.run(40);self.assertEqual(lit(d2),['Level'],'Mixer Opens is Level again')
  project_row(d2);reg=d2.r(REG);names=d2.r(reg+0xbd*32+8)
  self.assertEqual(d2.text(d2.r(reg+0xbd*32+4)),'New Clip');d2.full_repaint();d2.shot(str(SHOTS/'settings_after_power_cycle.png'))
 def test_without_a_settings_file_the_defaults(self):
  d=boot(tracks=self.TR);d.press(D.LAUNCH);d.run(5);d.tap(84,200);d.run(4);self.assertEqual(clips(d,0),[(0,16),(1,16)])
  d.run(150);self.assertNotIn('session',read_file(d,'\\Playground\\pads.txt') or '','nothing changed: no file')


@unittest.skipUnless(N.BENTO_FW>=168,'1.6.8 only')
class OneShotSeq(unittest.TestCase):
 """A6 / A9 / A7: the drum-kit Seq view is the piano roll with the merged row; the SEQ cycle; the Select button."""
 @classmethod
 def setUpClass(cls):cls.d=boot();cls.snap=cls.d.snapshot()
 def dev(self):self.d.restore(self.snap);return self.d
 def piano_watch(self,d):
  """Collects the piano view of page 17 from the native header 0815B730 (a one-shot view is not 'current' for our melodic
  code, +125DAE = 1). Install before the page is opened."""
  seen=[];d.hook(int('0815b730',16),lambda:seen.append(d.args()[0]));d.u.ctl_remove_cache(0x08040000,0x08200000);return seen
 def row(self,d,v):
  bar=v+int('55f0',16);out=[]
  for i in range(8):
   sl=bar+int('38',16)+i*int('468',16);out.append((d.text(sl+int('3c8',16)+int('31',16),24),d.text(sl+int('a8',16)+int('31',16),24)))
  return out
 def test_footer_seq_is_the_piano_roll_with_the_merged_row(self):
  d=self.dev();d.press(D.SEQ);d.run(10);self.assertEqual((d.page(),lit(d)),(0x27,['Steps']))
  seen=self.piano_watch(d)
  d.footer_tap('Seq');d.run(20);self.assertEqual(d.page(),0x17,'the piano roll, not the 2x8 Sequence cells');self.assertEqual(lit(d),['Seq'])
  self.assertEqual(labels(d),['Steps','Seq','Euclid','Drummer','Select'])
  self.assertTrue(seen,'piano header built');v=seen[-1];self.assertEqual(d.b(v+int('125dae',16)),1,'a one-shot owner');self.assertEqual(d.b(v+int('125dac',16)),1)
  r=self.row(d,v);self.assertEqual([t for t,_ in r],['Event','Amount','Follow','Step Len','Seq Len','Quant','','Lane'])   # exp46: Slide hidden on Lane Off
  self.assertEqual(r[7][1],'Off');d.full_repaint();d.shot(str(SHOTS/'oneshot_seq_view_lane_off.png'))
  d.turn(7,DETENT);d.run(20);self.assertEqual(d.page(),0x17);self.assertEqual(d.b(v+int('125dac',16)),2,'Lane A = the Auto tab, same view')
  r=self.row(d,v);self.assertEqual((r[0][0],r[7]),('Step',('Lane','A')));self.assertEqual(lit(d),['Seq'])
  d.full_repaint();d.shot(str(SHOTS/'oneshot_seq_view_lane_a.png'))
  for want in 'BCDD':d.turn(7,DETENT);d.run(8);self.assertEqual(self.row(d,v)[7][1],want,'one lane per detent')
  for want in 'CBA':d.turn(7,-DETENT);d.run(8);self.assertEqual(self.row(d,v)[7][1],want)
  d.turn(7,-DETENT);d.run(20);self.assertEqual(d.b(v+int('125dac',16)),1);self.assertEqual(self.row(d,v)[7][1],'Off')
  self.assertEqual(d.page(),0x17,'Lane Off stays in the Seq view')
  d.turn(2,DETENT);d.run(10);f1=self.row(d,v)[2][1];d.turn(2,-DETENT);d.run(10);self.assertNotEqual(self.row(d,v)[2][1],f1,'Follow switches')
  d.turn(0,DETENT);d.run(10);d.turn(4,DETENT);d.run(10);self.assertEqual(d.page(),0x17)   # Event / Length: no fault
 def test_seq_shows_the_drummers_notes_and_goes_back_to_the_drummer(self):
  d=self.dev();d.press(D.SEQ);d.run(10);d.footer_tap('Drummer');d.run(30)
  d.call(d.r(int('38000040',16)),19,0,0)   # exp37: no On switch - the first touch (claim) turns the Drummer on
  d.run(60);d.footer_tap('Seq');d.run(20);self.assertEqual((d.page(),lit(d)),(0x17,['Seq']))
  d.full_repaint();d.shot(str(SHOTS/'oneshot_seq_view_with_drummer_notes.png'));s=d.screen()
  self.assertGreater(int(((s[75:420,100:1270]&15)==7).sum()),2000,'the notes of the kit in the roll (track 1 colour)')
  d.footer_tap('Drummer');d.run(30);self.assertEqual((d.page(),lit(d)),(0x27,['Drummer']));self.assertEqual(labels(d)[-1],'Store')
  d.footer_tap('Steps');d.run(20);self.assertEqual((d.page(),lit(d)),(0x27,['Steps']))
 def test_a9_seq_button_cycle(self):
  d=self.dev();d.press(D.SEQ);d.run(12);seen=[]
  for _ in range(9):seen.append((d.page(),tuple(lit(d))));d.press(D.SEQ);d.run(20)
  cyc=[(0x27,('Steps',)),(0x17,('Seq',)),(0x27,('Euclid',)),(0x27,('Drummer',))]
  self.assertEqual(seen,(cyc*3)[:9],'Steps, Seq (piano roll), Euclid, Drummer - never a view without a lit tab')
  d=boot(ext=False);d.press(D.SEQ);d.run(12);seen=[]
  for _ in range(7):seen.append((d.page(),tuple(lit(d))));d.press(D.SEQ);d.run(20)
  self.assertEqual(seen,([(0x27,('Steps',)),(0x27,('Seq',)),(0x27,('Euclid',))]*3)[:7],'without ext.bin: the native views, no Auto stop')
 def test_melodic_cycle_unchanged(self):
  d=self.dev();d.press(D.RIGHT);d.run(6);d.press(D.SEQ);d.run(12);seen=[]
  for _ in range(5):seen.append((d.page(),tuple(lit(d))));d.press(D.SEQ);d.run(20)
  self.assertEqual([s[1] for s in seen],[('Steps',),('Seq',),('Chord',),('Euclid',),('Stepper',)])   # exp38: Stepper (default ext.bin) is in the SEQ cycle
 def test_a7_select_and_store_are_never_lit_without_a_press(self):
  d=self.dev();d.press(D.SEQ);d.run(10)
  def button():
   w=max(widgets(d),key=lambda x:x[4]);d.full_repaint();s=d.screen()   # the rightmost button (Store / Back: the plain tab widget)
   return w[0],w[2],w[3],int(s[452,w[4]+12])                         # text, lit, pressed, a pixel inside the button
  def unlit(text):
   t,l,p,px=button();self.assertEqual((t,l,p),(text,0,0));self.assertNotEqual(px,int('f2',16),'not filled: '+text)
  unlit('Select');d.footer_tap('Seq');d.run(20);unlit('Select');d.footer_tap('Euclid');d.run(20);unlit('Select')
  d.footer_tap('Drummer');d.run(30);unlit('Store');self.assertEqual(lit(d),['Drummer'],'Store is drawn plain: no box, never lit');d.shot(str(SHOTS/'drummer_store_plain.png'))
  d.footer_tap('Store');d.run(8);unlit('Back')
  t=[f for f in d.footer() if f[0]=='Back'][0];d.tap(t[2]+t[4]//2,t[3]+t[5]//2,hold=80);d.run(8);unlit('Back')   # hold: store again (the release is swallowed)
  for tab in ('Steps','Seq','Euclid','Steps'):d.footer_tap(tab);d.run(20);unlit('Select')
  d.footer_tap('Select');d.run(8);self.assertEqual(button()[:2],('Select',1),'lit only while selecting')
  d.footer_tap('Select');d.run(8);unlit('Select')

if __name__=='__main__':unittest.main()
