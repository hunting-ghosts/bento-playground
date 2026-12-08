"""exp48: the Song page Arrange view (tools/ext/port/arrange.c), 1.6.8 only, on the whole emulated M4 (port/device168.py)
with the default ext.bin (or EXT_BIN). Emulator evidence, not hardware evidence: the M7 is not emulated, so the transport
position (*(3000F65C)+7A70) and the play records are written by the test, and launches / stops are read at the native
calls. Screens go to $ARRANGE_SHOTS (default /tmp/arrange)."""
import sys as _s,pathlib as _p;_s.path.insert(0,str(next(p for p in _p.Path(__file__).resolve().parents if (p/'eu4_work/integration/native_ids.py').exists())/'eu4_work/integration'));import native_ids
import os,struct,subprocess,unittest
from pathlib import Path
N=native_ids
if N.BENTO_FW>=168:
 import test_berlin as T;D=T.D
 from unicorn import UC_HOOK_CODE
 from unicorn.arm_const import UC_ARM_REG_R1,UC_ARM_REG_R2
SHOTS=Path(os.environ.get('ARRANGE_SHOTS','/tmp/arrange'))
SONG=4;DET=12800
LAUNCH=int('08137ec0',16);STOP=int('0810b898',16);SHM_PTR=int('3000f65c',16)
BLK=12;NB=128   # arrange.c Blk {u32 h; u16 start, mute; u8 len, row, track; s8 gain}, NB
FIELDS=('shown','mode','loop','llen','lstart','zoom','first','cur_bar','cur_trk','pos')   # Arr after nb (menu_x / menu_y: words 169 / 170)
def ext_build():
 """ext.bin + its ELF (the address of arrange.c's state): EXT_BIN with EXT_ELF, else built here."""
 if os.environ.get('EXT_BIN') and os.environ.get('EXT_ELF'):return os.environ['EXT_ELF']
 import tempfile;t=Path(tempfile.mkdtemp());env=dict(os.environ,EXT_ELF=str(t/'ext.elf'))
 subprocess.run([sys.executable,str(T.repo()/'tools/ext/port/build_ext.py'),'--build',str(T.build_dir()),'--out',str(t/'ext.bin')],check=True,capture_output=True,env=env)
 os.environ['EXT_BIN']=str(t/'ext.bin');return str(t/'ext.elf')
def ext_sym(elf,name):
 for l in subprocess.run(['llvm-nm',elf],capture_output=True,text=True).stdout.splitlines():
  f=l.split()
  if len(f)==3 and f[2]==name:return int(f[0],16)
 raise KeyError(name)
@unittest.skipUnless(N.BENTO_FW>=168,'1.6.8 only')
class Arrange(unittest.TestCase):
 @classmethod
 def setUpClass(cls):
  cls.A=ext_sym(ext_build(),'A')
  cls.d=T.boot(tracks=(('wttrack','Bass'),('samtrack','Kit'),('wttrack','Lead')));cls.snap=cls.d.snapshot();SHOTS.mkdir(parents=True,exist_ok=True)
 def setUp(self):
  self.d.restore(self.snap);d=self.d
  if not hasattr(d,'_turn1'):
   d._turn1=d.turn
   def slow(i,v,d=d):   # one detent at a time with a pause: the native acceleration stays at 1 (arrange.c steps)
    for _ in range(abs(v)//DET):d._turn1(i,DET if v>0 else -DET);d.run(60)
   d.turn=slow
 def blocks(self):
  d=self.d;n=d.r(self.A+BLK*NB);out=[]
  for i in range(n):h,st,mu,ln,row,tr,g=struct.unpack('<IHHBBBb',bytes(d.u.mem_read(self.A+BLK*i,BLK)));out.append(dict(h=h,start=st,mute=mu,len=ln,row=row,track=tr,gain=g))
  return sorted(out,key=lambda b:(b['track'],b['start']))
 def st(self):return dict(zip(FIELDS,struct.unpack('<10I',bytes(self.d.u.mem_read(self.A+BLK*NB+4,40)))))
 def save(self):
  d=self.d;d.press(D.PROJ);d.run(4);d.footer_tap('Projects');d.run(6);d.footer_tap('Save');d.run(40)
  buf,fil,got,dst=int('20010000',16),int('20011000',16),int('20011400',16),int('20012000',16)
  d.u.mem_write(buf,b'\\Projects\\Demo\\project.xml\0');d.u.mem_write(fil,bytes(0x400))
  self.assertEqual(d.call(D.F_OPEN,fil,buf,1),0);out=b''
  while True:
   d.call(D.F_READ,fil,dst,0x1000,got);k=d.r(got);out+=bytes(d.u.mem_read(dst,k))
   if k<0x1000:break
  d.call(D.F_CLOSE,fil);return out.decode('latin1')
 def hold(self,x,top,frames=40):
  rec=bytearray(0x40);struct.pack_into('<H',rec,0,1);struct.pack_into('<hhB',rec,4,x,480-top,0)
  for _ in range(frames):self.d.frame(bytes(rec))
  self.d.run(4)
 def lights(self):
  """the 16 pad light records as arrange.c's arr_lights_o leaves them (caught on its return)"""
  from unicorn import UC_HOOK_CODE;from unicorn.arm_const import UC_ARM_REG_LR,UC_ARM_REG_R0
  d=self.d;out={}
  def ret(u,a,n,_):out['v']=[struct.unpack('<4I',bytes(u.mem_read(out['buf']+16*p,16))) for p in range(16)]
  def ent(u,a,n,_):
   out['buf']=u.reg_read(UC_ARM_REG_R0);lr=u.reg_read(UC_ARM_REG_LR)&~1
   if 'h' not in out:out['h']=u.hook_add(UC_HOOK_CODE,ret,begin=lr,end=lr)
  al=ext_sym(ext_build(),'arr_lights_o')&~1;h=d.u.hook_add(UC_HOOK_CODE,ent,begin=al,end=al)
  try:
   d.event(0xac,self.st()['cur_trk']);d.run(8)   # a track pad (no change) refreshes the lights
  finally:
   d.u.hook_del(h)
   if 'h' in out:d.u.hook_del(out['h'])
  return out.get('v')
 def song(self):self.d.press(SONG);self.d.run(10)
 def stopped(self):
  d=self.d;shm=d.r(SHM_PTR)
  for t in range(8):
   for k in (0,4,8):d.w(shm+int('4888',16)+16*t+k,0xffffffff)
 def test_song_opens_arrange_and_song_toggles_scenes(self):
  d=self.d;self.song();self.assertEqual(d.page(),0x21);d.shot(str(SHOTS/'arrange.png'))
  scr=d.screen();names=bytes(scr[16][0:160])   # header cell 1 = "Bar"
  d.press(SONG);d.run(10);d.shot(str(SHOTS/'scenes.png'));self.assertEqual(d.page(),0x21)
  self.assertNotEqual(bytes(d.screen()[16][0:160]),names,'SONG again shows the native Scenes header')
  d.press(SONG);d.run(10);self.assertEqual(bytes(d.screen()[16][0:160]),names,'and back to Arrange')
 def test_footer_tabs_switch_arrange_and_scenes(self):
  d=self.d;self.song();f=[x[0] for x in d.footer()];self.assertEqual(f,['Arranger','Scenes','Arranger On','Rec'],'Arranger: the tabs and its two buttons')
  names=bytes(d.screen()[16][0:160]);d.footer_tap('Scenes');d.run(10);d.shot(str(SHOTS/'footer_scenes.png'))
  self.assertEqual([x[0] for x in d.footer()],['Arranger','Scenes','Play Count','Song']);self.assertEqual([x[1] for x in d.footer()],[2,3,4,5]);self.assertNotEqual(bytes(d.screen()[16][0:160]),names)
  d.footer_tap('Arranger');d.run(10);d.shot(str(SHOTS/'footer_arrange.png'))
  self.assertEqual([x[0] for x in d.footer()],['Arranger','Scenes','Arranger On','Rec']);self.assertEqual(bytes(d.screen()[16][0:160]),names)
  d.press(D.LAUNCH);d.run(10);d.press(SONG);d.run(10);self.assertEqual([x[0] for x in d.footer()],['Arranger','Scenes','Arranger On','Rec'],'again after another page')
 def test_header_tap_does_not_flip_scene_hold(self):
  d=self.d;self.song();before=d.screen()[45][0:320].tobytes()
  d.tap(80,40);d.tap(240,40);d.press(SONG);d.run(10)
  d.shot(str(SHOTS/'after_header_taps.png'))
  scr=d.screen()
  # native Scene Hold / Song Loop still Off: their value text unchanged in the Scenes header
  d2=self.d;d2.restore(self.snap);d2.press(SONG);d2.run(10);d2.press(SONG);d2.run(10)
  self.assertEqual(scr[45][0:320].tobytes(),d2.screen()[45][0:320].tobytes())
 def launches(self,bars):
  d=self.d;log=[]
  h1=d.u.hook_add(UC_HOOK_CODE,lambda u,a,n,x:log.append(('launch',d.r(u.reg_read(UC_ARM_REG_R1)),u.reg_read(UC_ARM_REG_R2))),begin=LAUNCH,end=LAUNCH)
  d.u.ctl_remove_cache(int('08040000',16),int('08200000',16));shm=d.r(SHM_PTR);t=1;out=[]
  for b in range(bars):
   for k in range(4):self.stopped();d.w(shm+int('7a70',16),t);d.run(3);t+=960
   out.append([x for x in log if x[0]=='launch']);log.clear()
  d.u.hook_del(h1);return out
 def test_blocks_launch_per_bar(self):
  d=self.d;self.song();tr=dict((n,h) for h,n in d.tracks())
  d.turn(1,DET)                                  # Bass: a 4-bar block at bar 1
  d.tap(bar_x(4),lane_y(1));d.turn(1,DET)        # Kit: bar 5
  d.footer_tap('Arranger On');d.run(5)           # Arranger On
  d.shot(str(SHOTS/'blocks.png'))
  out=self.launches(8)
  self.assertIn(('launch',tr['Bass'],0),out[0])
  self.assertTrue(all(('launch',tr['Kit'],0) not in o for o in out[:3]),out)
  self.assertIn(('launch',tr['Kit'],0),out[3],'launched in bar 4 for bar 5 (the audio core quantises to the bar)')
  self.assertEqual(out[7],[],'nothing after the blocks')
 def test_off_launches_nothing(self):
  d=self.d;self.song();d.turn(1,DET);d.run(5)
  self.assertEqual(sum(len(o) for o in self.launches(3)),0)
 def test_tap_twice_drops_a_block(self):
  d=self.d;self.song();y=62+30+2*42+20   # Lead lane
  d.tap(196+3*135+20,y);d.tap(196+3*135+20,y);d.run(5);d.shot(str(SHOTS/'tap_block.png'))
  d.footer_tap('Arranger On');d.run(3);tr=dict((n,h) for h,n in d.tracks())
  out=self.launches(5);self.assertIn(('launch',tr['Lead'],0),out[2],out)
def bar_x(bar,vis=8):return 196+bar*(1084//vis)+20   # arrange.c GRIDX / GRIDW (exp49b)
def lane_y(t):return 62+30+t*42+20
class ArrangeMore(Arrange):
 def test_rec_writes_what_plays(self):
  d=self.d;self.song();d.footer_tap('Rec');d.run(5);self.assertEqual(self.st()['mode'],2)
  shm=d.r(SHM_PTR);t=1;tr=dict((n,h) for h,n in d.tracks())
  for b in range(6):
   for k in range(4):
    self.stopped()
    if 1<=b<=3:d.w(shm+int('4888',16)+16*0,0);d.w(shm+int('4888',16)+16*0+4,0)   # Bass plays its row 0 in bars 2..4
    d.w(shm+int('7a70',16),t);d.run(3);t+=960
  self.assertEqual([(b['track'],b['start'],b['len'],b['row']) for b in self.blocks()],[(0,1,3,0)])
 def test_block_menu_split_duplicate_delete(self):
  d=self.d;self.song();d.turn(1,DET);[d.turn(2,DET) for _ in range(4)];d.run(4)            # Bass 1..8 (8 bars)
  L=self.blocks()[0]['len'];self.assertGreater(L,4);self.assertEqual(self.blocks()[0]['start'],0)
  self.hold(bar_x(3),lane_y(0));d.shot(str(SHOTS/'menu.png'));m=self.st()
  d.tap(int(d.r(self.A+BLK*NB+4+4*169))+40,int(d.r(self.A+BLK*NB+4+4*170))+20)   # menu_x / menu_y: Split at Cursor
  self.assertEqual([(b['start'],b['len']) for b in self.blocks()],[(0,3),(3,L-3)])
  self.hold(bar_x(0),lane_y(0));mx,my=d.r(self.A+BLK*NB+4+4*169),d.r(self.A+BLK*NB+4+4*170);d.tap(mx+40,my+2*44+20)   # Duplicate
  self.assertEqual([(b['start'],b['len']) for b in self.blocks()],[(0,3),(3,L-3)],'no room after it: nothing')
  self.hold(bar_x(4),lane_y(0));mx,my=d.r(self.A+BLK*NB+4+4*169),d.r(self.A+BLK*NB+4+4*170);d.tap(mx+40,my+3*44+20)   # Delete
  self.assertEqual([(b['start'],b['len']) for b in self.blocks()],[(0,3)])
  self.hold(bar_x(0),lane_y(0));mx,my=d.r(self.A+BLK*NB+4+4*169),d.r(self.A+BLK*NB+4+4*170);d.tap(mx+40,my+2*44+20)   # Duplicate
  self.assertEqual([(b['start'],b['len']) for b in self.blocks()],[(0,3),(3,3)])
 def test_pads_toggle_the_drum_block_mutes(self):
  d=self.d;self.song();d.press(D.DOWN);d.turn(1,DET);d.run(4)            # Kit block at bar 1
  d.event(0xac,3);d.run(4);d.event(0xac,12);d.run(4);d.event(0xac,3);d.run(4)
  self.assertEqual(self.blocks()[0]['mute'],1<<12)
  d.press(D.UP);d.event(0xac,5);d.run(4);self.assertEqual(self.blocks()[0]['mute'],1<<12,'a melodic track: the pads are the clip palette, no mutes')
 def test_saved_with_the_project(self):
  d=self.d;self.song();d.turn(1,DET);d.turn(2,DET);d.tap(bar_x(6),lane_y(1));d.turn(1,DET);d.event(0xac,2);d.run(4)
  d.tap(1000,30);[d.turn(7,DET) for _ in range(3)];d.run(4);pos=self.st()['pos'];self.assertGreater(pos,0);before=self.blocks();x=self.save()
  self.assertIn('bento_arn=',x);self.assertIn('bento_ar00a=',x);self.assertIn('bento_arg=',x)
  d.load_project(0);d.press(SONG);d.run(30)
  strip=lambda bs:[(b['track'],b['start'],b['len'],b['row'],b['mute']) for b in bs]
  self.assertEqual(strip(self.blocks()),strip(before));s=self.st();self.assertEqual((s['loop'],s['pos']),(1,pos))
 def test_make_unique_copies_the_clip(self):
  d=self.d;bass=d.tracks()[0][0];seq=d.sequence(0)
  d.press(D.SEQ);d.run(10);d.tap(100,150);d.run(10)                           # a note in Bass Seq 1
  self.song();d.turn(1,DET);d.run(4);self.hold(bar_x(0),lane_y(0))
  mx,my=d.r(self.A+BLK*NB+4+4*169),d.r(self.A+BLK*NB+4+4*170);d.tap(mx+40,my+1*44+20);d.run(10)   # Make Unique
  d.shot(str(SHOTS/'unique.png'))
  self.assertEqual(d.page(),0x21,'still the Song page');b=self.blocks()[0];self.assertEqual(b['row'],1)
  rows=[]
  for i in range(16):
   d.w(int('20010410',16),bass);d.w(int('20010420',16),0)
   if not d.call(int('08134d76',16),D.MODEL,int('20010410',16),i,int('20010420',16)):break
   c=d.r(int('20010420',16));d.w(int('20010430',16),c)
   if d.call(int('08135490',16),D.MODEL,int('20010430',16))==0x18:rows.append((d.prop(c,0x73),c))
  self.assertEqual(sorted(r for r,c in rows),[0,1])
  nl=lambda c:d.r(D.MODEL) and c
  def count(c):
   d.w(int('20010440',16),0);r=d.call(int('0812eedc',16),d.r(D.MODEL),c,int('20010440',16));n=d.r(int('20010440',16));return d.r(n+12+int('3000',16)) if r and n else -1
  src=[c for r,c in rows if r==0][0];dst=[c for r,c in rows if r==1][0];self.assertGreater(count(src),0);self.assertEqual(count(dst),count(src))
 def test_cursor_selects_the_track_and_seq(self):
  d=self.d;lead=d.tracks()[2][0];d.w(int('20010400',16),lead);d.call(int('08138168',16),D.MODEL,int('20010400',16),1,1);d.run(5)   # Lead: a 2nd clip (row 1)
  self.song();d.tap(bar_x(2),lane_y(2));d.turn(1,DET);d.turn(1,DET);d.run(8)   # Lead block at bar 3, its Clip turned to row 1
  self.assertEqual(self.blocks()[0]['row'],1);d.press(D.SEQ);d.run(10);seq=d.r(D.MODEL+int('144',16))
  self.assertEqual(d.prop(seq,0x73),1,'SEQ opens the Seq of the cursor block')
 def test_encoders(self):
  d=self.d;self.song();d.turn(0,DET);d.run(3);self.assertEqual(self.st()['cur_trk'],1,'1 Track')
  d.turn(4,DET);d.run(3);self.assertEqual(self.st()['zoom'],0,'5 Zoom: right = closer');d.turn(4,-DET);self.assertEqual(self.st()['zoom'],1)
  d.turn(5,DET);d.turn(5,DET);self.assertEqual(self.st()['lstart'],2,'6 Loop Start')
  d.turn(6,DET);self.assertEqual(self.st()['llen'],1,'7 Loop: the length');d.tap(1000,30);d.run(4);self.assertEqual(self.st()['loop'],1,'tap: On')
  d.turn(7,DET);self.assertEqual(self.st()['pos'],1,'8 Position')
 def test_pad_lights_follow_the_drum_block(self):
  d=self.d;self.song();d.press(D.DOWN);d.turn(1,DET);d.run(4);d.event(0xac,4);d.run(6)
  from unicorn import UC_HOOK_CODE;from unicorn.arm_const import UC_ARM_REG_R0,UC_ARM_REG_LR
  out={}
  def ret(u,a,n,_):out['v']=[struct.unpack('<4I',bytes(u.mem_read(out['buf']+16*p,16))) for p in range(16)]
  def ent(u,a,n,_):
   out['buf']=u.reg_read(UC_ARM_REG_R0)
   if 'h' not in out:out['h']=u.hook_add(UC_HOOK_CODE,ret,begin=u.reg_read(UC_ARM_REG_LR)&~1,end=u.reg_read(UC_ARM_REG_LR)&~1)
  h=d.u.hook_add(UC_HOOK_CODE,ent,begin=ext_sym(ext_build(),'arr_lights_o')&~1,end=ext_sym(ext_build(),'arr_lights_o')&~1)
  d.event(0xac,5);d.run(6);d.event(0xac,5);d.run(6);d.u.hook_del(h);d.u.hook_del(out['h']);rec=lambda p:out['v'][p]
  self.assertEqual(rec(4)[0],0,'muted pad dark');self.assertNotEqual(rec(4)[1],0)
def _palette(self):
  # exp50 (3 Dec): the clip palette - top row = tracks, bottom row = Seq 1-8 of the cursor track
  d=self.d;lead=d.tracks()[2][0];d.w(int('20010400',16),lead);d.call(int('08138168',16),D.MODEL,int('20010400',16),1,1);d.run(5)
  self.song()

  d.event(0xac,8);d.run(4);d.event(0xac,8);d.run(4)
  self.assertEqual([(b['track'],b['start'],b['row']) for b in self.blocks()],[(0,0,0),(0,4,0)],'clip pad: a block at the cursor, then behind it')
  self.assertEqual(self.st()['cur_bar'],8)
  d.event(0xac,2);d.run(4);self.assertEqual(self.st()['cur_trk'],2,'top row: the track');d.event(0xac,9);d.run(4)
  self.assertIn((2,8,1),[(b['track'],b['start'],b['row']) for b in self.blocks()])
  d.event(0xac,6);d.run(4);self.assertEqual(self.st()['cur_trk'],2,'an empty track pad does nothing')
  d.event(0xac,13);d.run(4);self.assertEqual(len(self.blocks()),3,'a clip pad without a clip does nothing')
  d.press(D.LEFT);d.run(4);d.event(0xac,8);d.run(4)
  self.assertIn((2,0),[(b['track'],b['row']) for b in self.blocks()],'Left, then a clip pad: another block')
  snap=self.lights();rec=lambda p:snap[p]
  self.assertNotEqual(rec(2)[0],0,'the selected track bright');self.assertEqual(rec(1)[0],0);self.assertNotEqual(rec(1)[2],0,'other tracks dim')
  self.assertEqual(rec(5)[2],0,'no track: dark');self.assertEqual(rec(10)[2],0,'no clip: dark')
Arrange.test_clip_palette=_palette
for _n in [n for n in dir(Arrange) if n.startswith('test_')]:setattr(ArrangeMore,_n,None)
if __name__=='__main__':unittest.main(verbosity=2)
