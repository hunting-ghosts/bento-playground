"""Stepper v2 (30 Nov 2026; tools/ext/port/berlin_view.c, docs/berlin/DESIGN_v2.md), 1.6.8 only, on the whole emulated
M4 (port/device168.py) with the default ext.bin (exp38: Stepper is in it; set EXT_BIN to use a prebuilt one). Emulator
evidence, not hardware evidence: the M7 is not emulated (notes are checked in the model's note container, the play
position is written into the M7 play record as test_drummer.py does). Screens go to $BERLIN_SHOTS (default
/tmp/berlin/shots). Addresses are written as int('...',16) so make_tree leaves them (1.6.8 values)."""
import sys as _s,pathlib as _p;_s.path.insert(0,str(next(p for p in _p.Path(__file__).resolve().parents if (p/'eu4_work/integration/native_ids.py').exists())/'eu4_work/integration'));import native_ids as N
import os,sys,json,struct,subprocess,tempfile,unittest
from pathlib import Path
KEEP=[]
if N.BENTO_FW>=168:
 sys.path.insert(0,str(Path(__file__).resolve().parent/'port'));import device168 as D;sys.path.pop(0)
SHOTS=Path(os.environ.get('BERLIN_SHOTS','/tmp/berlin/shots'))
HEAP_END=int('30000048',16);XBSS=int('c7fd0000',16)   # exp54: 192 KB
SHM_PTR=int('3000f65c',16);PLAY=int('4888',16);MODEL=int('30025300',16);UNDO=int('c3c0',16);PADS=MODEL+int('19d0',16)
DETENT=12800
PU,VU,GU,LU=3700,1260,8000,10000   # exp42: raw units per value (berlin_view.c units: pitch degree, velocity, gate, lane length)
def repo():
 for c in [os.environ.get('BENTO_REPO','')]+[str(p) for p in Path(__file__).resolve().parents]:
  if c and (Path(c)/'tools/ext/port/build_ext.py').exists():return Path(c)
 raise unittest.SkipTest('tools/ext/port/build_ext.py not found (set BENTO_REPO)')
def build_dir():return Path(D.image_path()).parent
_EXT=[]
def ext_bin(berlin=True):
 if os.environ.get('EXT_BIN'):return D.read_ext(os.environ['EXT_BIN'])
 out=Path(tempfile.mkdtemp())/'ext.bin'
 subprocess.run([sys.executable,str(repo()/'tools/ext/port/build_ext.py'),'--build',str(build_dir()),'--out',str(out)],check=True,capture_output=True)
 return D.read_ext(out)
def syms():return json.loads((build_dir()/'manifest.json').read_text())['ui_symbols']
def stopped(d):
 shm=d.r(SHM_PTR)
 for t in range(8):d.w(shm+PLAY+16*t,0xffffffff);d.w(shm+PLAY+16*t+4,0xffffffff)
def boot(berlin=True,tracks=(('wttrack','Bass'),('samtrack','Kit'))):
 files={'Projects/Demo/project.xml':D.project(list(tracks)),'Playground/ext.bin':ext_bin(berlin)}
 d=D.Device168(Path(D.image_path()).read_bytes(),files);KEEP.append(d);d.boot();stopped(d);d.run(200);return d
def op(d,a,b=0):
 v=d.call(d.r(int('38000044',16)),30,a,b,0,0);return v-(1<<32) if v>=1<<31 else v   # hook 7, Stepper test op 30
NP=8
def clip(d):
 """The shown clip's Stepper state (berlin_view.c Clip)."""
 a=op(d,0)&0xffffffff;assert a,'no Stepper clip shown'
 raw=bytes(d.u.mem_read(a,300));o=64
 f=dict(zip(('rate','scale','root','due','used','ever','on','mine','leave','wrote','ask'),raw[o:o+11]));o+=11
 f['sum'],f['pend']=struct.unpack_from('<2I',raw,24)
 f['mode']=list(raw[o:o+8]);o+=8
 f['len']=list(raw[o:o+8]);o+=8
 f['pitch']=list(struct.unpack_from('<16b',raw,o));o+=16
 for k in ('vel','prob','rprob','sprob'):f[k]=list(raw[o:o+16]);o+=16
 f['oct']=list(struct.unpack_from('<16b',raw,o));o+=16
 for k in ('gate','rat','shape'):f[k]=list(raw[o:o+16]);o+=16
 f['lk']=[list(raw[o:o+16]),list(raw[o+16:o+32])];o+=32
 o=(o+1)&~1;f['gon']=struct.unpack_from('<H',raw,o)[0];f['lkp']=list(raw[o+4:o+6]);f['edited']=raw[o+6];return f
def view_state(d):
 v=struct.unpack('<12I',bytes(d.u.mem_read(op(d,1)&0xffffffff,48)));return dict(zip(('view','bank','lmode','padseq','lstep','seen','pad_at','held','turned','pmode','rmode','lrow'),v))
def slow(d,k,delta,frames=6):
 """exp42: one turn with the native acceleration history cleared (factor 1): delta / units values."""
 sgn=1 if delta>0 else -1;left=abs(delta)
 while left>0:   # a big delta in one record reads as a fast spin: slow detents, each with the history cleared
  c=min(left,DETENT);op(d,11);d.turn(k,sgn*c,1);left-=c
 d.run(frames)
def stepper(d):d.press(D.SEQ);d.run(10);d.footer_tap('Stepper');d.run(20)
MENU={'Dir': (828, 266), 'Rate': (828, 334), 'Scale': (828, 402), 'Root': (1008, 266), 'Latch': (1008, 334), 'Randomize': (1008, 402), 'Clear': (1188, 266), 'Undo': (1188, 334)}
def menu(d,cell,frames=8):
 d.tap(*D.BURGER);d.run(8);d.tap(*MENU[cell]);d.run(6)
 if int(d.screen()[300,1277])==int('f2',16):d.tap(*D.BURGER)   # exp44: the popup's right edge (3 x 3 popups differ in width): still open
 d.run(frames)
def menu_texts(d):
 """The cell texts the Stepper burger gave the native popup (berlin_view.c Mem.cell)."""
 d.tap(*D.BURGER);d.run(8);a=op(d,6)&0xffffffff;d.tap(*D.BURGER);d.run(8)
 return [d.text(a+26*i,26) for i in range(5)]+['Randomize','Clear']
def view(d):return d.call(syms()['piano_current_view']|1)
def seq(d):return d.r(view(d)+int('11cd00',16))
def container(d):
 tmp=int('20010100',16);d.w(tmp,0);d.call(int('0812eedc',16)|1,d.r(MODEL),seq(d),tmp);return d.r(tmp)+12
def notes(d):
 c=container(d);return sorted((tuple(d.r(c+i*24+4*k) for k in range(6)) for i in range(d.r(c+int('3000',16)))),key=lambda e:e[1])
def play(d,pos,row=0,track=0,frames=1):
 shm=d.r(SHM_PTR);d.w(shm+PLAY+16*track,pos);d.w(shm+PLAY+16*track+4,row);d.run(frames)
def shot(d,name):SHOTS.mkdir(parents=True,exist_ok=True);d.full_repaint();d.shot(str(SHOTS/name))
def name(p):return ['C','C#','D','D#','E','F','F#','G','G#','A','A#','B'][p%12]+str(p//12-1)
def hw(d,code,pad):
 e=int('20010200',16);d.u.mem_write(e,struct.pack('<HHII',code,0,0,pad));return d.call(syms()['piano_hw']|1,view(d),e)
def hold(d,pad):hw(d,int('b0',16),pad);d.run(4)
def release(d,pad,late=True):
 if late:d.w(int('3001fe2c',16),d.r(int('3001fe2c',16))+600)
 hw(d,int('b1',16),pad);d.run(20)
def claimed(d):
 """Stepper owns the shown clip: the first encoder turn on an empty clip writes at once (no prompt)."""
 slow(d,0,DETENT);d.run(40);slow(d,0,-DETENT);d.run(40)
@unittest.skipUnless(N.BENTO_FW>=168,'1.6.8 only')
class Stepper(unittest.TestCase):
 @classmethod
 def setUpClass(cls):
  cls.d=boot();cls.snap=cls.d.snapshot()
 def dev(self):self.d.restore(self.snap);stopped(self.d);self.d.run(2);return self.d
 def test_sdram_bss(self):
  d=self.dev();self.assertEqual(d.r(HEAP_END),XBSS,'the native heap ends below the extension\'s 64 KB of SDRAM')
  self.assertEqual(d.r(int('3800fffc',16)),0,'Undo gate word cleared (SRAM4)')
  init=d.r(int('38000024',16));self.assertTrue(init,'the header has an init entry')
  d.w(HEAP_END,int('c7000000',16));self.assertEqual(d.call(init),7,'a heap end other than the stock C8000000: init refuses (code 7, "no SDRAM")')
  d.w(HEAP_END,XBSS);self.assertEqual(d.call(init),0,'already reserved (the same boot): accepted')
 def test_footer(self):
  d=self.dev();d.press(D.SEQ);d.run(10)
  self.assertEqual([f[0] for f in d.footer()],['Steps','Seq','Chord','Euclid','Stepper','Select'])
  d.footer_tap('Stepper');d.run(20)
  self.assertEqual([f[0] for f in d.footer()],['Steps','Seq','Chord','Euclid','Stepper','Seq'])
  self.assertTrue(op(d,0),'Stepper shown')
  d.footer_tap('Seq');d.run(20);self.assertEqual(view_state(d)['view'],0,'another view leaves Stepper')
 def test_open_writes_nothing_first_turn_claims(self):
  d=self.dev();stepper(d);c=clip(d)
  self.assertEqual((c['on'],c['len'],c['gon'],c['vel'][0],c['gate'][0],c['pitch'],c['lk']),(0,[16]*8,0xffff,100,20,[0]*16,[[255]*16]*2),'exp41/42: every stage on the root, 16 steps, locks Off')
  self.assertEqual(notes(d),[],'opening the view writes nothing')
  shot(d,'stepper_open.png')
  slow(d,2,PU);d.run(40);c=clip(d)
  self.assertEqual((c['on'],c['mine'],c['pitch'][2]),(1,1,1),'empty clip: the first turn claims it and changes stage 3 at once')
  n=notes(d);self.assertEqual(len(n),16,'8 stages at 1/16 = two passes in one bar')
  self.assertEqual(d.prop(seq(d),int('62',16)),16)
  self.assertEqual([e[1] for e in n],[i*960 for i in range(16)])
  self.assertEqual({e[2] for e in n},{960},'exp42: gate 100 % = a drawn 1/16 note (960 ticks)');self.assertEqual({e[4]>>16 for e in n},{0},'velocity 100 written as the piano roll does (0)')
  self.assertEqual({e[0] for e in n},{1},'melodic records: +2 (drum pad) stays 0');self.assertEqual({e[5] for e in n},{0},'locks Off: no lock word')
  self.assertEqual(d.r(int('3800fffc',16)),0,'Undo gate off after the write')
  d.footer_tap('Seq');d.run(20);d.footer_tap('Stepper');d.run(20);self.assertEqual(clip(d)['on'],0,'leaving the view ends it')
 def test_foreign_notes_prompt(self):
  d=self.dev();stepper(d);slow(d,0,DETENT);d.run(40)
  c=clip(d);self.assertEqual(c['on'],1)
  d.footer_tap('Seq');d.run(30)   # Stepper off; the owner edits the clip elsewhere
  cn=container(d)
  # an outside edit: change one note's pitch in place (the checksum sees it)
  d.w(cn+4*0,(d.r(cn)&0xffff)|(30<<16))
  d.w(int('3001fe2c',16),d.r(int('3001fe2c',16))+300);d.run(4)
  d.footer_tap('Stepper');d.run(20)
  self.assertEqual((clip(d)['edited'],clip(d)['on']),(1,0),'exp43: the outside edit is seen before any turn ("Edited outside")')
  shot(d,'stepper_edited_outside.png')
  slow(d,1,DETENT);d.run(10)
  self.assertEqual(clip(d)['ask'],2,'own clip edited elsewhere: "Stepper will rewrite this clip"')
  shot(d,'stepper_rewrite_prompt.png')
  self.assertEqual(clip(d)['pitch'][1],0,'nothing changed yet')
 def test_hold_pad_values_and_cells(self):
  d=self.dev();stepper(d);claimed(d);self.assertEqual(view_state(d)['padseq'],1,'exp42: the pads open in Seq mode')
  self.assertEqual(view_state(d)['padseq'],1)
  hold(d,5);self.assertEqual(view_state(d)['held'],6)
  slow(d,1,VU*20);d.run(10)                    # velocity -> 120
  slow(d,2,-3200*50);d.run(10)                 # stage prob 50 %
  slow(d,3,DETENT);d.run(10)                   # octave +1
  slow(d,4,-GU*10);d.run(10)                  # gate 50 %
  slow(d,5,DETENT*2);d.run(10)                 # ratchet 3x
  shot(d,'stepper_held.png')
  d.tap(400,40);d.run(6);self.assertEqual(view_state(d)['pmode'],1,'exp46: a tap on the Prob value in the header: ratchet prob')
  slow(d,2,-3200*75);d.run(10)
  d.tap(880,40);d.run(6);self.assertEqual(view_state(d)['rmode'],1,'exp46: a tap on the Ratchet value in the header: shape')
  slow(d,5,DETENT);d.run(10)
  release(d,5);c=clip(d)
  self.assertEqual(view_state(d)['held'],0)
  self.assertEqual((c['vel'][5],c['prob'][5],c['oct'][5],c['gate'][5],c['rat'][5],c['rprob'][5],c['shape'][5]),(120,50,1,10,2,25,1))
  d.run(60);n={e[1]:e for e in notes(d)}
  e=n[5*960];self.assertEqual((e[0]>>8&255,e[2],e[4]>>16),(50,960,120),'prob byte, gate 50 % (a step clip plays whole steps: one step), velocity')
  self.assertEqual(name(e[4]&0xffff),'C4','stage 6: the root (C3, exp41 default), Octave +1')
  self.assertTrue(e[5],'the ratchet word (3x, Fade)')
  shot(d,'stepper_cells.png')
 def test_slide_and_gate_tap(self):
  d=self.dev();stepper(d);claimed(d);self.assertEqual(view_state(d)['padseq'],1,'exp42: the pads open in Seq mode')
  hold(d,2);slow(d,4,DETENT*6);d.run(10);release(d,2);self.assertEqual(clip(d)['gate'][2],21,'past 100 %: Slide')
  hold(d,3);release(d,3,late=False);self.assertEqual(clip(d)['gon'],0xffff&~8,'a short pad tap: stage 4 gate off')
  d.run(60);n={e[1]:e for e in notes(d)}
  self.assertEqual(n[2*960][2],1920,'Slide: one step into the next stage');self.assertNotIn(3*960,n,'gate off: no note')
  shot(d,'stepper_slide.png')
 def test_lengths_and_banks(self):
  d=self.dev();stepper(d);claimed(d)
  d.press(D.RIGHT);d.run(4);self.assertEqual(view_state(d)['lmode'],1,'Right: Lengths')
  slow(d,0,-LU*4);d.run(4);slow(d,2,-LU*11);d.run(30);c=clip(d)
  self.assertEqual(c['len'][:3],[12,16,5]);self.assertEqual(op(d,3),240,'cycle LCM(12, 16, 5) = 240')
  self.assertEqual(op(d,2),240,'240 sixteenths = 15 bars')
  shot(d,'stepper_lengths.png')
  d.press(D.LEFT);d.run(4);d.press(D.DOWN);d.run(4);self.assertEqual(view_state(d)['bank'],1,'Down: stages 9-16')
  slow(d,0,PU);d.run(30);self.assertEqual(clip(d)['pitch'][8],1)
 def test_drift(self):
  """exp45 (exp41 design): a cycle longer than the longest clip (256 steps) drifts - the bar the playhead leaves
  is written again with what it plays on the next pass; an outside edit stops it ("Edited outside")."""
  d=self.dev();stepper(d);claimed(d)
  for k in range(1,8):slow(d,k,PU*k);d.run(2)
  d.press(D.RIGHT);d.run(4);slow(d,0,-LU);d.run(4);slow(d,1,-LU*3);d.run(4);slow(d,2,-LU*5);d.run(60)
  self.assertEqual(clip(d)['len'][:3],[15,13,11]);self.assertEqual(op(d,2),256,'the longest clip')
  stopped(d);d.run(120);bar0=lambda:[e[4]&0xffff for e in notes(d) if e[1]<16*960]
  first=bar0();self.assertEqual(len(first),16)
  for p in range(0,20):play(d,p,frames=3)
  second=bar0();p0=[clip(d)['pitch'][i%15] for i in range(16)];p1=[clip(d)['pitch'][(256+i)%15] for i in range(16)]
  self.assertNotEqual(second,first,'bar 1 written again after the playhead left it');self.assertEqual(len(second),16)
  self.assertEqual([a-b for a,b in zip(first,second)].count(0)<16,True)
  shot(d,'stepper_drift.png')
  c=container(d);d.w(c+0*24+16,(d.r(c+16)&0xffff0000)|((d.r(c+16)+1)&0xffff));   # an outside edit: a pitch one semitone up
  play(d,33,frames=3);play(d,50,frames=30)
  self.assertTrue(clip(d)['edited'],'an outside edit stops the drift');self.assertFalse(clip(d)['on'])
 def test_lane_modes(self):
  d=self.dev();stepper(d);claimed(d);d.press(D.RIGHT);d.run(4);d.press(D.DOWN);d.run(4)
  self.assertEqual((view_state(d)['lmode'],view_state(d)['lrow']),(1,1),'Lanes page, Down: the modes row')
  slow(d,0,DETENT*4);d.run(4);slow(d,1,DETENT);d.run(4);slow(d,4,DETENT*2);d.run(40)
  self.assertEqual(clip(d)['mode'],[4,1,0,0,2,0,0,0],'Pitch Walk, Velocity Rev, Gate Pend');self.assertEqual(op(d,3),240,'LCM(16, Gate Pend 30) = 240')
  shot(d,'stepper_lanes_modes.png')
  w=[op(d,9,(n<<3)|0) for n in range(32)];self.assertEqual(w[0],0,'Walk starts on stage 1')
  self.assertTrue(all((b-a)%8 in (1,7) for a,b in zip(w,w[1:])),('Walk: +-1 a step, wrapping',w))
  self.assertEqual([op(d,9,(n<<3)|0) for n in (31,3,17)],[w[31],w[3],w[17]],'deterministic in any order')
  self.assertEqual([op(d,9,(n<<3)|1) for n in range(8)],[15,14,13,12,11,10,9,8],'Velocity Rev')
  before=notes(d);d.press(D.UP);d.run(4);slow(d,7,LU);d.run(4);slow(d,7,-LU);d.run(60)
  self.assertEqual([e[:3] for e in notes(d)],[e[:3] for e in before],'a rewrite gives the same clip (Walk from the seed)')
  d.press(D.UP);d.run(4);self.assertEqual(view_state(d)['lrow'],0);shot(d,'stepper_lanes_lengths.png')
 def test_playheads(self):
  d=self.dev();stepper(d);claimed(d);d.press(D.RIGHT);d.run(4);slow(d,1,-LU*3);d.run(10);d.press(D.LEFT);d.run(4)
  play(d,6,frames=6);shot(d,'stepper_playing.png');stopped(d)
 def test_directions_rate(self):
  d=self.dev();stepper(d);claimed(d)
  for k in range(1,4):slow(d,k,DETENT*k);d.run(4)
  d.run(40);fwd=[e[4]&0xffff for e in notes(d)][:16];self.assertEqual(len(set(fwd)),4)
  menu(d,'Dir',60);self.assertEqual(clip(d)['mode'],[1]*8,'"All lanes": every lane Rev');self.assertEqual(op(d,3),16)
  self.assertEqual([e[4]&0xffff for e in notes(d)][:16],fwd[::-1],'Rev: the pitches backwards')
  menu(d,'Dir',30);self.assertEqual(clip(d)['mode'],[2]*8);self.assertEqual(op(d,3),30,'Pendulum: 2 x 16 - 2')
  menu(d,'Dir',10);menu(d,'Dir',10);menu(d,'Dir',30);self.assertEqual(clip(d)['mode'],[0]*8,'Rand, Walk, back to Fwd')
  menu(d,'Rate',60);self.assertEqual(clip(d)['rate'],2);self.assertEqual(op(d,2),32,'16 stages of 1/8 = two bars')
  self.assertEqual([e[1] for e in notes(d)],[i*1920 for i in range(16)])
 def test_transpose_latch_status(self):
  d=self.dev();stepper(d);menu(d,'Latch',10)
  self.assertEqual(d.call(syms()['tr_get']|1,d.r(view(d)+int('11cd08',16)),0),1,'the track\'s Live Transpose is on')
  t=d.call(syms()['tr_block']|1,0);d.u.mem_write(t+96,bytes([7]));d.u.mem_write(t+56,bytes([48]));d.run(20)
  shot(d,'stepper_transposed.png')
 def test_save_and_load(self):
  d=self.dev();stepper(d);claimed(d);self.assertEqual(view_state(d)['padseq'],1,'exp42: the pads open in Seq mode');hold(d,1);slow(d,1,-VU*30);d.run(6);slow(d,4,DETENT*6);d.run(6);release(d,1)
  d.press(D.RIGHT);d.run(4);slow(d,5,-LU*8);d.run(4);d.press(D.DOWN);d.run(4);slow(d,3,DETENT*3);d.run(40);c=clip(d);x=self.save(d)   # Ratchet length 4: the clip stays one bar (the emulator's project reader crashes on long clips, known since exp35)
  self.assertIn('bento_stp_r0_0=',x);self.assertIn('bento_stp_r0_51=',x);self.assertEqual(c['mode'][3],3);self.assertIn('bento_stp_r0_cs=',x)
  d.load_project(0);d.press(D.SEQ);d.run(40)
  self.assertTrue(op(d,0),'the remembered view after the load: Stepper')
  k=('mode','len','pitch','vel','prob','rprob','sprob','oct','gate','rat','shape','lk','gon','mine','rate')
  self.assertEqual({a:clip(d)[a] for a in k},{a:c[a] for a in k});self.assertEqual(clip(d)['on'],0)
 def save(self,d):
  d.press(D.PROJ);d.run(4);d.footer_tap('Projects');d.run(6);d.footer_tap('Save');d.run(40)
  buf,fil,got,dst=int('20010000',16),int('20011000',16),int('20011400',16),int('20012000',16)
  d.u.mem_write(buf,b'\\Projects\\Demo\\project.xml\0');d.u.mem_write(fil,bytes(0x400))
  self.assertEqual(d.call(D.F_OPEN,fil,buf,1),0);out=b''
  while True:
   d.call(D.F_READ,fil,dst,0x1000,got);k=d.r(got);out+=bytes(d.u.mem_read(dst,k))
   if k<0x1000:break
  d.call(D.F_CLOSE,fil);return out.decode('latin1')
 def test_burger_texts(self):
  d=self.dev();stepper(d);t=menu_texts(d)
  self.assertEqual(t,['Dir: Fwd > Rev','Rate: 1/16 > 1/8','Scale: Project >','Root: Project > C','Latch: Off > On','Randomize','Clear'])
def diag(d):
 buf,fil,got,dst=int('20010000',16),int('20011000',16),int('20011400',16),int('20012000',16)
 d.u.mem_write(buf,b'\\BENTO_DIAG.log\0');d.u.mem_write(fil,bytes(0x400))
 if d.call(D.F_OPEN,fil,buf,1):return ''
 out=b''
 while True:
  d.call(D.F_READ,fil,dst,0x1000,got);n=d.r(got);out+=bytes(d.u.mem_read(dst,n))
  if n<0x1000:break
 d.call(D.F_CLOSE,fil);return out.decode('latin1')
def ovl(d):v=op(d,10)&0xffffffff;return v&255,v>>8   # (overlay in the slot, file state 1 loaded / 2 failed)
def fx_px(d):
 d.press(D.FX);d.run(10);d.full_repaint();s=d.screen();return int((s[100:300,300:980]!=s[100,300]).sum())
def boot_files(files,tracks=(('wttrack','Bass'),('samtrack','Kit'))):
 f={'Projects/Demo/project.xml':D.project(list(tracks)),'Playground/ext.bin':ext_bin()};f.update(files)
 d=D.Device168(Path(D.image_path()).read_bytes(),f);KEEP.append(d);d.boot();stopped(d);d.run(200);return d
@unittest.skipUnless(N.BENTO_FW>=168,'1.6.8 only')
class Overlays(unittest.TestCase):
 """exp39: FX pictures, Stepper's view code and the Drummer view drawing are code overlays (tools/ext/port/ovl.c) in one
 slot at the top of SRAM4, read once from \\Playground\\ext_ovl.bin into SDRAM."""
 @classmethod
 def setUpClass(cls):
  cls.d=boot();cls.snap=cls.d.snapshot()
 def dev(self):self.d.restore(self.snap);stopped(self.d);self.d.run(2);return self.d
 def test_loaded_once_and_logged(self):
  d=self.dev();self.assertEqual(ovl(d)[1],1,'ext_ovl.bin loaded');self.assertEqual(diag(d).count('ovl: loaded '),1)
 def test_fx_pictures_and_stepper_in_one_build(self):
  d=self.dev();px=fx_px(d);self.assertGreater(px,200,'the FX picture');self.assertEqual(ovl(d)[0],1);shot(d,'exp39_fx_picture.png')
  stepper(d);claimed(d);self.assertEqual(ovl(d)[0],2,'Stepper in the slot');self.assertEqual(len(notes(d)),16);shot(d,'exp39_stepper.png')
  self.assertGreater(fx_px(d),200,'FX picture again');stepper(d);self.assertTrue(op(d,0));self.assertEqual(ovl(d)[0],2)
 def test_rapid_switching_while_playing(self):
  d=self.dev();stepper(d);claimed(d);n=notes(d)
  for i in range(12):
   play(d,i%16,frames=2)
   if i%2:d.press(D.FX,hold=1,after=2)
   else:d.press(D.SEQ,hold=1,after=2);d.footer_tap('Stepper',hold=1,after=2)
  play(d,5,frames=4);self.assertGreater(fx_px(d),200);stepper(d);slow(d,0,PU);d.run(40)
  self.assertEqual(ovl(d)[0],2);self.assertEqual(clip(d)['pitch'][0],1,'the encoders still reach Stepper')
  self.assertEqual(len(notes(d)),16);stopped(d)
 def test_drummer_view_draws_from_its_overlay(self):
  d=boot_files({},tracks=(('samtrack','Kit'),('wttrack','Bass')));d.press(D.SEQ);d.run(10);d.footer_tap('Drummer');d.run(40);d.full_repaint()
  self.assertEqual(ovl(d)[0],3,'the Drummer drawing in the slot');shot(d,'exp39_drummer.png')
  self.assertGreater(fx_px(d),200);self.assertEqual(ovl(d)[0],1)
 def test_missing_overlay_file_stock_behaviour(self):
  d=boot_files({'Playground/ext_ovl.bin':None});self.assertEqual(ovl(d),(0,2));self.assertIn('ovl: skipped code=1',diag(d))
  d.press(D.SEQ);d.run(10);self.assertEqual([f[0] for f in d.footer()],['Steps','Seq','Chord','Euclid','Select'],'no Stepper tab')
  self.assertLess(fx_px(d),50,'the stock FX page (no picture)')
  e=boot_files({'Playground/ext_ovl.bin':None},tracks=(('samtrack','Kit'),('wttrack','Bass')));e.press(D.SEQ);e.run(10);e.footer_tap('Drummer');e.run(40);e.full_repaint()
  self.assertEqual(ovl(e)[0],0,'Drummer view without its drawing: no fault')
 def test_corrupt_or_foreign_overlay_file(self):
  good=D.OVL[ext_bin()];bad=bytearray(good);bad[-5]^=0x40
  d=boot_files({'Playground/ext_ovl.bin':bytes(bad)});self.assertEqual(ovl(d),(0,2));self.assertIn('ovl: skipped code=6',diag(d))
  self.assertLess(fx_px(d),50)
  other=bytearray(good);other[16]^=1;import zlib;struct.pack_into('<I',other,12,zlib.crc32(bytes(other[16:])))
  d=boot_files({'Playground/ext_ovl.bin':bytes(other)});self.assertEqual(ovl(d),(0,2));self.assertIn('ovl: skipped code=4',diag(d),'built for another ext.bin')
def three():return boot_files({},tracks=(('wttrack','Bass'),('samtrack','Kit'),('wttrack','Lead')))
def to_track(d,y):d.press(D.TRACKS);d.run(10);d.tap(400,y);d.run(10)   # the Tracks page: tap a track's row (y 200 = track 3 here)
def grid_white(d):d.full_repaint();sc=d.screen();return int((sc[205:412,196:720]==int('f2',16)).sum())   # exp46: from the Velocity row down (the Pitch row is white note names now)
def playing(d,frames,track=0,start=0):
 for i in range(frames):play(d,(start+i)%16,track=track,frames=1)
@unittest.skipUnless(N.BENTO_FW>=168,'1.6.8 only')
class HardwareRepro(unittest.TestCase):
 """exp40 (exp39 on hardware: Stepper wrote no notes; a second Stepper on track 3 did nothing). Not reproduced in
 the emulator; these follow the maintainer's steps (fresh project, synths on tracks 1 and 3, the overlays read from the card
 by the extension) and pin what must hold."""
 def test_play_open_turn_track1_then_track3(self):
  d=three();playing(d,4);stepper(d);self.assertEqual(notes(d),[]);playing(d,4,start=4)
  self.assertEqual(grid_white(d),0,'not Stepper\'s clip yet: no playheads while the transport runs')
  slow(d,0,DETENT);playing(d,60,start=8);self.assertTrue(clip(d)['on'])
  n1=len(notes(d));self.assertGreaterEqual(n1,14,'written while playing (the two steps at the play position wait)')
  self.assertGreater(grid_white(d),0,'Stepper\'s clip: playheads')
  stopped(d);d.run(120);self.assertEqual(len(notes(d)),16,'stopped: the rest')
  to_track(d,200);d.press(D.SEQ);d.run(10);self.assertTrue(d.title().startswith('Lead'))
  if 'Stepper' in [f[0] for f in d.footer()] and not op(d,0):d.footer_tap('Stepper');d.run(20)
  self.assertTrue(op(d,0),'Stepper on track 3');self.assertEqual(notes(d),[])
  playing(d,4,track=2);slow(d,0,PU);d.run(4);slow(d,1,PU);playing(d,60,track=2,start=4)
  c=clip(d);self.assertEqual((c['on'],c['pitch'][0],c['pitch'][1]),(1,1,1),'the encoders reach the second Stepper')
  self.assertGreaterEqual(len(notes(d)),14);stopped(d);d.run(120);self.assertEqual(len(notes(d)),16)
  log=diag(d);self.assertIn('stp: claim r=0',log);self.assertIn('stp: write put=',log);self.assertIn('stp: view owner=',log)
  shot(d,'exp40_track3.png')
 def test_open_stopped_then_play(self):
  d=three();stepper(d);slow(d,2,DETENT);d.run(60);self.assertEqual(len(notes(d)),16);n=notes(d)
  playing(d,40);self.assertEqual(notes(d),n,'play changes nothing');self.assertGreater(grid_white(d),0)
 def test_stale_play_position_while_stopped(self):
  d=three();stepper(d);play(d,5,frames=1);d.run(150)   # a step left in the play record, not moving (hardware, inferred)
  slow(d,0,DETENT);d.run(60);self.assertEqual(len(notes(d)),16,'all steps written, also the one at the old position')
  self.assertEqual(clip(d)['due'],0)
FN_RING=int('2380',16);FN_RING_W=int('2fa0',16)
def ring_since(d,w0):
 shm=d.r(SHM_PTR);w1=d.r(shm+FN_RING_W);return [bytes(d.u.mem_read(shm+FN_RING+0x30*(i%64),0x30)) for i in range(w0,w1)]
def ring_w(d):return d.r(d.r(SHM_PTR)+FN_RING_W)
@unittest.skipUnless(N.BENTO_FW>=168,'1.6.8 only')
class PadLights(unittest.TestCase):
 """exp42: Seq pad mode from the start; the native step view's pad record (kit_seq_ui.c): +0 pad, +4 held, +8
 playhead colour, flags +12 held / +13 playhead - the stage Pitch plays gets the playhead accent while the clip is
 Stepper's and playing; gate off dark; beyond the Pitch lane off."""
 def test_playhead_accent_and_gates(self):
  d=boot_files({});stepper(d);self.assertEqual(view_state(d)['padseq'],1)
  hold(d,3);release(d,3,late=False);self.assertEqual(clip(d)['gon'],0xffff&~8)
  d.press(D.RIGHT);d.run(4);slow(d,0,-LU*4);d.run(4);d.press(D.LEFT);d.run(4)   # Pitch lane 12
  playing(d,8);rec=lambda p:bytes(d.u.mem_read(PADS+16*p,16))
  self.assertEqual(d.call(d.r(int('38000044',16)),24,PADS,0,0,0),1)
  r=[rec(p) for p in range(16)];pos=view_state(d)['lstep']
  self.assertEqual([p for p in range(16) if r[p][13]],[pos],'one playhead pad');self.assertTrue(pos<12)
  self.assertEqual(struct.unpack_from('<I',r[3],0)[0],0,'gate off: dark');self.assertNotEqual(struct.unpack_from('<I',r[0],0)[0],0)
  self.assertEqual([struct.unpack_from('<3I',r[p],0) for p in range(12,16)],[(0,0,0)]*4,'beyond the Pitch lane: off')
  stopped(d);d.run(100);d.call(d.r(int('38000044',16)),24,PADS,0,0,0);self.assertFalse(any(rec(p)[13] for p in range(16)),'stopped: no playhead')
@unittest.skipUnless(N.BENTO_FW>=168,'1.6.8 only')
class Exp42Owner(unittest.TestCase):
 def test_plocks_unmapped_until_tapped(self):
  d=boot_files({});stepper(d);claimed(d);self.assertEqual(clip(d)['lkp'],[0,0],'P-Lock 1 / 2: no parameter');self.assertEqual(op(d,4),0)
  d.tap(60,190+6*30);d.run(6);self.assertEqual(clip(d)['lkp'],[1,0]);self.assertEqual(op(d,4),1,'a tap on the row name: Level')
  hold(d,0);slow(d,6,1600*3);release(d,0);d.run(60);self.assertTrue(notes(d)[0][5],'the lock word now')
 def test_pads_mode_transposes(self):
  d=boot_files({});stepper(d);o=d.r(view(d)+int('11cd08',16));tr=lambda:d.call(syms()['tr_get']|1,o,0)
  def slot5():f=[x for x in d.footer() if x[1]==5][0];d.tap(f[2]+f[4]//2,f[3]+f[5]//2);d.run(10)   # the Pads / Seq switch (slot 5; slot 1 is the Seq tab)
  self.assertEqual(tr(),0);slot5();self.assertEqual((view_state(d)['padseq'],tr()),(0,1),'Pads mode: the track transposes')
  slot5();self.assertEqual((view_state(d)['padseq'],tr()),(1,0),'Seq mode: as before')
  slot5();d.footer_tap('Steps');d.run(20);self.assertEqual(tr(),0,'leaving the view: as before')
@unittest.skipUnless(N.BENTO_FW>=168,'1.6.8 only')
class EncoderFeel(unittest.TestCase):
 """exp42 ("not sensitive enough ... as on other parts of the Bento"): native units per value and the native
 acceleration (as the Drummer)."""
 def test_one_slow_detent(self):
  d=boot_files({});stepper(d);self.assertEqual(view_state(d)['padseq'],1,'exp42: the pads open in Seq mode');hold(d,0)
  slow(d,1,DETENT);d.run(6);self.assertEqual(clip(d)['vel'][0],110,'velocity: 10 a slow detent, as a native 0..127 cell')
  release(d,0);slow(d,0,DETENT);d.run(6);self.assertEqual(clip(d)['pitch'][0],3,'pitch: 3 scale degrees a slow detent')
  v=clip(d)['pitch'][1]
  for _ in range(6):d.turn(1,DETENT,frames=1)
  d.run(6);self.assertGreater(clip(d)['pitch'][1]-v,6*3,'a fast turn moves further (native acceleration)')
@unittest.skipUnless(N.BENTO_FW>=168,'1.6.8 only')
class NativeEquivalence(unittest.TestCase):
 """exp41 (Stepper notes never reached the clip on the device): the note a Stepper stage writes must be the very
 note the piano roll makes when the user draws it - same record and the same M4 -> M7 note messages. (exp38..40 wrote
 the pitch at +2, where a drum note has its pad: no piano roll showed it, no synth played it.)"""
 def test_stepper_note_equals_a_drawn_note(self):
  d=boot_files({});d.press(D.SEQ);d.run(10);d.footer_tap('Seq');d.run(20)
  w0=ring_w(d);d.tap(300,250);d.run(10);drawn=[e for e in notes(d)];self.assertEqual(len(drawn),1);nat=drawn[0];nring=ring_since(d,w0)
  d.tap(300,250);d.run(10);self.assertEqual(notes(d),[],'the drawn note removed again')
  step=nat[1]//960;pitch=nat[4]&0xffff
  d.footer_tap('Stepper');d.run(20);w0=ring_w(d)
  menu(d,'Scale',10)
  while clip(d)['scale']!=10:menu(d,'Scale',6)   # Chromatic: one detent = one semitone from the root (C3 = 48)
  self.assertEqual(view_state(d)['padseq'],1,'exp42: the pads open in Seq mode');hold(d,step);slow(d,0,PU*(pitch-48));d.run(4);release(d,step)   # the gate stays at its default (exp42: = the drawn note's length)
  d.press(D.RIGHT);d.run(4);slow(d,0,-LU*(15-step));d.run(4);slow(d,4,-LU*(15-step));d.run(4)   # Pitch and Gate lanes end at that stage
  for k in (1,2,3,5,6,7):slow(d,k,-LU*15);d.run(2)
  d.press(D.LEFT);d.run(4)
  d.run(60)
  mine=[e for e in notes(d) if e[1]==nat[1]];self.assertEqual(len(mine),1,notes(d))
  m=mine[0];self.assertEqual((m[0],m[1],m[2],m[4],m[5]),(nat[0],nat[1],nat[2],nat[4],nat[5]),'the same record (id aside)')
  adds=[r for r in ring_since(d,w0) if r[0x18]==1 and struct.unpack_from('<I',r,4)[0]==nat[1]];self.assertTrue(adds)
  na=[r for r in nring if r[0x18]==1][0]
  strip=lambda r:r[:12]+r[16:]   # the note id differs
  self.assertEqual(strip(adds[-1]),strip(na),'the same M4 -> M7 add record (note, type, track handle, row)')
  self.assertTrue(any(r[0x18]==5 for r in ring_since(d,w0)),'and the refresh record, as after a drawn note')
  d.footer_tap('Seq');d.run(20);shot(d,'exp41_pianoroll_after_stepper.png')

def swipe(d,x,t0,t1,n=6,fingers=1):
 """Fingers moved from (x, t0) to (x, t1) (top-origin) over n + 1 frames, then lifted (a second finger 120 px right)."""
 for k in range(n+1):
  rec=bytearray(0x40);struct.pack_into('<H',rec,0,fingers)
  for f in range(fingers):struct.pack_into('<hhB',rec,4+12*f,x+120*f,480-(t0+(t1-t0)*k//n),f)
  d.frame(bytes(rec))
 d.run(8)
@unittest.skipUnless(N.BENTO_FW>=168,'1.6.8 only')
class MacrosAnywhere(unittest.TestCase):
 def test_two_finger_swipe_down_up(self):
  """exp46: two fingers down from the top = macros on any page, two fingers up from the middle = off;
  one finger does nothing."""
  d=boot();ov=lambda:d.call(syms()['macro_overlay']|1)
  d.press(D.INST);d.run(12);self.assertEqual(ov(),0);swipe(d,500,30,160,4);d.run(10);self.assertEqual(ov(),0,'one finger: nothing')
  swipe(d,500,30,170,4,2);d.run(10);self.assertNotEqual(ov(),0,'two fingers down: macros')
  d.press(D.TRACKS);d.run(20);self.assertNotEqual(ov(),0,'still on the Tracks page');shot(d,'macros_anywhere_tracks.png')
  d.press(D.SEQ);d.run(20);self.assertNotEqual(ov(),0)
  swipe(d,500,300,150,4,2);d.run(10);self.assertEqual(ov(),0,'two fingers up from the middle: the page row again')
  swipe(d,500,30,170,4,2);d.run(10);self.assertNotEqual(ov(),0)
  swipe(d,500,30,170,4,2);d.run(10);self.assertEqual(ov(),0,'exp47: the same swipe down again closes')
if __name__=='__main__':unittest.main()
