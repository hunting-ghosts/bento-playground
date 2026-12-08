"""exp51: the Multisample dashboard graphs (tools/ext/port/msdash.c), 1.6.8 only, on the whole emulated M4
(port/device168.py) with the default ext.bin (or EXT_BIN). Emulator evidence, not hardware evidence.

The M7 and the sample streaming are not emulated: a multisample track with sample cells shows the dashboard only when the
pcmStreamer's three streaming passes are skipped (they fault without the audio core's sample cache), so this test's device
skips them. The native sample widget then stays hidden (view +87D0 = 0, no sample data) - test_fake_sample un-hides it and
puts a known picture into its first zone surface, so the native blit + our fold / double runs on real native code.
Screens go to $MSDASH_SHOTS (default /tmp/msdash)."""
import sys as _s,pathlib as _p;_s.path.insert(0,str(next(p for p in _p.Path(__file__).resolve().parents if (p/'eu4_work/integration/native_ids.py').exists())/'eu4_work/integration'));import native_ids as N
import os,math,struct,unittest
from pathlib import Path
if N.BENTO_FW>=168:
 import test_berlin as T;D=T.D
 from unicorn import UC_HOOK_MEM_WRITE
SHOTS=Path(os.environ.get('MSDASH_SHOTS','/tmp/msdash'))
ROOT=int('300366e8',16);VIEW_VT=int('081a14ec',16)
STREAM=(int('08110534',16),int('08112bec',16),int('08112e0c',16))
WAVE,ENV,LFO,BSYNC,RESTART=int('71c0',16),int('710c',16),int('715c',16),int('7e60',16),int('7f30',16)
LABELS=(int('80b4',16),int('8124',16),int('8194',16));FRAMES=(int('8204',16),int('8244',16),int('8284',16))
OURS={WAVE:(7,78,314,187),ENV:(640,78,316,188),LFO:(976,164,288,92),BSYNC:(970,84,140,56),RESTART:(1128,84,140,56),
 LABELS[0]:(6,50,630,216),LABELS[1]:(640,50,316,216),LABELS[2]:(960,50,318,216),FRAMES[0]:(6,50,630,216),FRAMES[1]:(640,50,316,216),FRAMES[2]:(960,50,318,216)}
def wav(n=24000):
 data=b''.join(struct.pack('<h',int(math.sin(2*math.pi*220*i/48000)*math.exp(-i/20000)*30000)) for i in range(n))
 return b'RIFF'+struct.pack('<I',36+len(data))+b'WAVEfmt '+struct.pack('<IHHIIHH',16,1,1,48000,96000,2,16)+b'data'+struct.pack('<I',len(data))+data
PROJ=b'''<?xml version="1.0" encoding="UTF-8"?>
<document><session version="2">
<track type="samtrack"><params cellname="Kit" celldisppos="0"/><cell type="saminst"><params celldisppos="0"/></cell></track>
<track type="grtrack"><params cellname="Pad" celldisppos="1"/><cell type="saminst"><params celldisppos="0"/></cell></track>
<track type="multisamtrack"><params cellname="Keys" celldisppos="2"/><cell type="saminst"><params celldisppos="0" multisammode="1"/></cell>
<cell type="samasst"><params filename="Patches\\Multisamples\\Keys\\Keys C3.wav" rootnote="48" keyrangebottom="0" keyrangetop="53" velroot="0" velrangebottom="0" velrangetop="127" samstart="0" samlen="24000" loopstart="0" loopend="24000"/></cell>
<cell type="samasst"><params filename="Patches\\Multisamples\\Keys\\Keys C4.wav" rootnote="60" keyrangebottom="54" keyrangetop="127" velroot="0" velrangebottom="0" velrangetop="127" samstart="0" samlen="24000" loopstart="0" loopend="24000"/></cell></track>
<track type="mastrack"><params/></track>
</session></document>'''
if N.BENTO_FW>=168:
 class Dev(D.Device168):
  def call(self,a,*args,**kw):
   if a in STREAM:return 0   # no sample streaming without the M7 (see the module text)
   return super().call(a,*args,**kw)
def boot(ext=True):
 files={'Projects/Demo/project.xml':PROJ,'Patches/Multisamples/Keys/Keys C3.wav':wav(),'Patches/Multisamples/Keys/Keys C4.wav':wav()}
 if ext:files['Playground/ext.bin']=T.ext_bin()
 d=Dev(Path(D.image_path()).read_bytes(),files);T.KEEP.append(d);d.boot();d.run(40);return d
def inst(d,track=2):
 d.press(D.TRACKS,2,6);d.press(D.TRACKS,2,6);d.run(4)
 for _ in range(track):d.press(D.RIGHT,2,6)
 d.press(D.INST,2,6);d.run(20)
def rect(d,w):return tuple(struct.unpack('<4i',bytes(d.u.mem_read(w+4,16))))
@unittest.skipUnless(N.BENTO_FW>=168,'1.6.8 only')
class MultisampleDashboard(unittest.TestCase):
 @classmethod
 def setUpClass(cls):
  SHOTS.mkdir(parents=True,exist_ok=True)
  cls.d=boot();cls.snap=cls.d.snapshot()
  n=boot(ext=False);inst(n);n.full_repaint(3);cls.native=n.screen();n.shot(str(SHOTS/'native.png'))
 def setUp(self):
  self.d.restore(self.snap);inst(self.d);self.v=self.d.r(ROOT+0x2c)
 def test_layout(self):
  d,v=self.d,self.v;self.assertEqual(d.page(),8);self.assertEqual(d.r(v),VIEW_VT)
  for o,r in OURS.items():self.assertEqual(rect(d,v+o),r,hex(o))
  self.assertNotEqual(d.r(v+WAVE),int('081b6950',16));self.assertEqual(d.r(v+BSYNC),d.r(v+RESTART))   # RAM vtable copies
  self.assertEqual(d.b(v+LABELS[0]+0x51),2)   # the sample name centred
  for b in (BSYNC,RESTART):self.assertEqual(d.b(v+b+0x3c+0x30),2)   # native caption child hidden by us
  d.full_repaint(3);d.shot(str(SHOTS/'dashboard.png'))
 def test_rest_is_native(self):
  """Header rows (screen rows 0..205) and the footer (431..479) are pixel-identical to the page without the extension."""
  d=self.d;d.full_repaint(3);s=d.screen()
  self.assertTrue((s[:206]==self.native[:206]).all())
  self.assertTrue((s[431:]==self.native[431:]).all())
  self.assertFalse((s[206:431]==self.native[206:431]).all())
 def test_switches_toggle_the_native_buttons(self):
  d,v=self.d,self.v;d.full_repaint(3);s0=d.screen()
  self.assertEqual((d.b(v+BSYNC+0xac),d.b(v+RESTART+0xac)),(0,0))
  d.tap(1040,381);d.run(5);self.assertEqual((d.b(v+BSYNC+0xac),d.b(v+RESTART+0xac)),(1,0))
  d.full_repaint(3);s1=d.screen();d.shot(str(SHOTS/'beat_sync_on.png'))
  self.assertFalse((s1[370:394,1015:1065]==s0[370:394,1015:1065]).all())   # the switch moved
  self.assertTrue((s1[370:394,1173:1223]==s0[370:394,1173:1223]).all())   # Restart untouched
  d.tap(1198,381);d.run(5);self.assertEqual((d.b(v+BSYNC+0xac),d.b(v+RESTART+0xac)),(1,1))
  d.tap(1040,381);d.run(5);self.assertEqual((d.b(v+BSYNC+0xac),d.b(v+RESTART+0xac)),(0,1))
 def test_no_repaint_loop(self):
  d=self.d;hits=[]
  h=d.u.hook_add(UC_HOOK_MEM_WRITE,lambda uc,acc,addr,size,val,ud:hits.append(val),begin=ROOT+0x210,end=ROOT+0x210)
  d.run(30);d.u.hook_del(h);self.assertEqual([x for x in hits if x],[])
  for o,r in OURS.items():self.assertEqual(rect(d,self.v+o),r)
 def test_fake_sample(self):
  """A known picture in the native sample widget's first zone surface: the native paint blits it into the 314-px
  rectangle, msdash doubles every column into the 628-px tile, and repeated repaints leave it unchanged."""
  d,v=self.d,self.v;w=v+WAVE;z=w+0x3c;buf=d.r(z);h=struct.unpack('<H',bytes(d.u.mem_read(z+4,2)))[0]
  self.assertEqual(struct.unpack('<H',bytes(d.u.mem_read(z+6,2)))[0],320)   # the native zone surfaces are 320 px wide
  col=0xb0|(d.call(D.TRACK_COLOUR,2)&15);rows=bytearray()
  for r in range(320):
   x=319-r;a=int(abs(math.sin(x*0.21)*0.8+math.sin(x*0.047)*0.3)*math.exp(-x/260)*80);line=bytearray([0xf1]*h)
   for c in range(h//2-a,h//2+a):line[c]=col
   rows+=line
  d.u.mem_write(buf,bytes(rows));d.u.mem_write(z+0x24,b'\x01\x00\x01\x00');d.w(v+int('87d0',16),1)
  d.full_repaint(3);s=d.screen();d.shot(str(SHOTS/'fake_sample.png'))
  self.assertEqual(d.b(w+0x30),0)
  tile=s[215:402,7:635];self.assertTrue((tile==col).sum()>2000)
  self.assertTrue((tile[:,0::2]==tile[:,1::2]).all())   # every column doubled
  for _ in range(3):d.full_repaint(3);self.assertTrue((d.screen()==s).all())
 def test_other_inst_pages_untouched(self):
  d=self.d;d.restore(self.snap);inst(d,1);v=d.r(ROOT+0x2c);self.assertNotEqual(d.r(v),VIEW_VT)
  d.full_repaint(3);d.shot(str(SHOTS/'granular.png'))
if __name__=='__main__':unittest.main()
