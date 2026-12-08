"""exp54 (6 Dec 2026): the Track FX page and the drum synth edit page moved out of the firmware image into the SD-card
extension's code overlays (tools/ext/port/trackfx.c OVL_TFX, drumsyn.c OVL_DSY). 1.6.8 only, whole emulated M4
(port/device168.py). Emulator evidence, not hardware evidence.

Same: the candidate (BENTO_FX_CANDIDATE + EXT_BIN, or an ext.bin built here) and a baseline build with its own ext.bin
(EXP54_BASE = build dir, EXP54_BASE_EXT = its ext.bin with <stem>_ovl.bin beside it; e.g. the exp52d package) run the
same maintainer-style input script; after every step the page, the footer, the footer text and the whole screen (full
repaint) must be identical. Screens of both go to $EXP54_SHOTS (default /tmp/exp54/shots), named <step>_new / _base.
FailSafe: without ext.bin (and with ext.bin but no ext_ovl.bin) nothing faults; Track FX is not offered (the page stays
Tracks) and a drum synth pad shows the native sample page.
The M7 is not emulated; the drum pads' carrier files are not on the card (the pads show their synth pages all the same)."""
import sys as _s,pathlib as _p;_s.path.insert(0,str(next(p for p in _p.Path(__file__).resolve().parents if (p/'eu4_work/integration/native_ids.py').exists())/'eu4_work/integration'));import native_ids as N
import os,sys,subprocess,tempfile,unittest
from pathlib import Path
if N.BENTO_FW>=168:
 sys.path.insert(0,str(Path(__file__).resolve().parent/'port'));import device168 as D;sys.path.pop(0)
KEEP=[]
SHOTS=Path(os.environ.get('EXP54_SHOTS','/tmp/exp54/shots'))
NAMES=['Kick','Snare','HiHat','Clap','Tom','Metal'];MODELS=[1,3,5,7,9,15]
def pads():
 return ''.join('<cell type="saminst"><params celldisppos="%d" bento_kick_version="1" bento_drum_model="%d"/></cell>\n'
  '<cell type="samasst"><params filename="\\Drum Synths\\%s.wav" samlen="%d"/></cell>\n'%(i,m,n,144018+m) for i,(n,m) in enumerate(zip(NAMES,MODELS)))
PROJ=('<?xml version="1.0" encoding="UTF-8"?>\n<document><session version="2">\n'
 '<track type="samtrack"><params cellname="Drums" celldisppos="0"/>\n'+pads()+'</track>\n'
 '<track type="wttrack"><params cellname="Bass" celldisppos="1"/></track>\n'
 '<track type="samtrack"><params cellname="Kit" celldisppos="2"/><cell type="saminst"><params celldisppos="0"/></cell></track>\n'
 '<track type="mastrack"><params/></track>\n</session></document>\n').encode()
if N.BENTO_FW>=168:Dev=D.Device168   # (the drum synth carriers are not on the card: nothing streams, the pcmStreamer runs as is)
def repo():
 for c in [os.environ.get('BENTO_REPO','')]+[str(p) for p in Path(__file__).resolve().parents]:
  if c and (Path(c)/'tools/ext/port/build_ext.py').exists():return Path(c)
 raise unittest.SkipTest('tools/ext/port/build_ext.py not found (set BENTO_REPO)')
_EXT=[]
def ext_new():
 if os.environ.get('EXT_BIN'):return D.read_ext(os.environ['EXT_BIN'])
 if not _EXT:
  out=Path(tempfile.mkdtemp())/'ext.bin';subprocess.run([sys.executable,str(repo()/'tools/ext/port/build_ext.py'),'--build',str(Path(D.image_path()).parent),'--out',str(out)],check=True,capture_output=True);_EXT.append(D.read_ext(out))
 return _EXT[0]
def boot(image,ext):
 files={'Projects/Demo/project.xml':PROJ}
 if ext is not None:files['Playground/ext.bin']=ext
 d=Dev(image,files);KEEP.append(d);d.boot();d.run(60);return d
def state(d):return (d.page(),[f[0] for f in d.footer()],d.title())
def tracks_fx(d):d.footer_tap('Track FX');d.run(6)
def drum_page(d):d.press(D.INST);d.run(10);d.footer_tap('Pad');d.run(10)
def pad(d,n):d.footer_tap('Kit');d.run(6);d.tap(85+159*n,150);d.run(6);d.footer_tap('Pad');d.run(10)   # Kit view tile, then Pad
DET=12800   # one detent
def script():
 """[(step name, action)]: what the maintainer does on the two pages (each action on a device that did the steps before)."""
 s=[('tfx_open',tracks_fx),('tfx_comp',lambda d:d.press(D.RIGHT)),('tfx_sat',lambda d:d.press(D.RIGHT)),
    ('tfx_sat_end',lambda d:d.press(D.RIGHT))]
 s+=[('tfx_sat_enc%d'%i,(lambda i:lambda d:d.turn(i,3*DET))(i)) for i in range(5)]
 s+=[('tfx_comp_back',lambda d:d.press(D.LEFT))]+[('tfx_comp_enc%d'%i,(lambda i:lambda d:d.turn(i,-2*DET))(i)) for i in range(8)]
 s+=[('tfx_eq_back',lambda d:d.press(D.LEFT))]+[('tfx_eq_enc%d'%i,(lambda i:lambda d:d.turn(i,(i%3-1)*4*DET or DET))(i)) for i in range(8)]
 s+=[('tfx_tap_sat',lambda d:d.tap(1100,250)),('tfx_tap_eq',lambda d:d.tap(300,250)),('tfx_tap_switch',lambda d:d.tap(80,45)),
     ('tfx_track2',lambda d:(d.press(D.RIGHT),d.press(D.RIGHT),d.turn(7,DET))),('tfx_track1',lambda d:d.turn(7,-DET)),
     ('tfx_tracks',lambda d:d.footer_tap('Tracks'))]
 s+=[('dsy_kick',drum_page)]+[('dsy_kick_enc%d'%i,(lambda i:lambda d:d.turn(i,(2 if i%2 else -3)*DET))(i)) for i in range(8)]
 s+=[('dsy_mix',lambda d:d.press(D.UP)),('dsy_mix_enc0',lambda d:d.turn(0,-2*DET)),('dsy_body',lambda d:d.press(D.DOWN))]
 s+=[('dsy_pad%d'%n,(lambda n:lambda d:pad(d,n))(n)) for n in range(1,6)]
 s+=[('dsy_metal_enc%d'%i,(lambda i:lambda d:d.turn(i,2*DET))(i)) for i in range(8)]
 s+=[('dsy_metal_mix',lambda d:d.press(D.UP)),('dsy_metal_body',lambda d:d.press(D.DOWN)),('dsy_pad0',lambda d:pad(d,0)),
     ('dsy_kit',lambda d:d.footer_tap('Kit')),('dsy_pad_again',lambda d:d.footer_tap('Pad')),('dsy_other_track',lambda d:(d.press(D.RIGHT),d.press(D.RIGHT))),
     ('dsy_back_to_drums',lambda d:(d.press(D.LEFT),d.press(D.LEFT)))]
 return s
@unittest.skipUnless(N.BENTO_FW>=168,'1.6.8 only')
class Same(unittest.TestCase):
 """Every moved page step for step against the baseline: page, footer, footer text, whole screen."""
 def test_pages_match_the_baseline_pixel_for_pixel(self):
  base,bext=os.environ.get('EXP54_BASE'),os.environ.get('EXP54_BASE_EXT')
  if not base or not bext:self.skipTest('EXP54_BASE / EXP54_BASE_EXT not set')
  SHOTS.mkdir(parents=True,exist_ok=True)
  new=boot(Path(D.image_path()).read_bytes(),ext_new());old=boot((Path(base)/'bento1.bin').read_bytes(),D.read_ext(bext))
  diffs=[]
  for name,act in script():
   for d in (new,old):act(d);d.run(4);d.full_repaint(3)
   for d,k in ((new,'new'),(old,'base')):d.shot(str(SHOTS/('%s_%s.png'%(name,k))))
   a,b=new.screen(),old.screen();n=int((a!=b).sum())
   if state(new)!=state(old) or n:diffs.append((name,state(new),state(old),n))
  self.assertEqual(new.page(),old.page())
  self.assertEqual(diffs,[],'steps that differ (name, new state, base state, differing pixels)')
@unittest.skipUnless(N.BENTO_FW>=168,'1.6.8 only')
class Reached(unittest.TestCase):
 """The script really reaches both pages with the candidate (so Same compares the moved code, not two empty pages)."""
 def test_track_fx_and_drum_pages_are_shown(self):
  d=boot(Path(D.image_path()).read_bytes(),ext_new());tracks_fx(d);self.assertEqual(d.page(),0x1a)
  self.assertEqual([f[0] for f in d.footer()],['Tracks','Track FX'])
  d.footer_tap('Tracks');drum_page(d);self.assertEqual(d.page(),8);self.assertEqual([f[0] for f in d.footer()],['Kit','Pad','Matrix','Motion'])
  self.assertEqual(d.title(),'Drums: 01 Kick')
@unittest.skipUnless(N.BENTO_FW>=168,'1.6.8 only')
class FailSafe(unittest.TestCase):
 """Without the extension (or without its overlay file) the pages are not offered and nothing faults."""
 def run_both(self,d):
  tracks_fx(d);self.assertEqual(d.page(),2,'Track FX is not offered without its overlay')
  d.press(D.TRACKS);d.press(D.TRACKS);d.run(10);self.assertEqual(d.page(),2)
  drum_page(d);self.assertEqual(d.page(),8);self.assertEqual([f[0] for f in d.footer()],['Kit','Pad','WAV'],'the native sample page')
  for i in range(8):d.turn(i,DET)
  d.press(D.UP);d.press(D.DOWN);d.footer_tap('Kit');d.run(6);d.tap(85+159*5,150);d.run(6);d.footer_tap('Pad');d.run(10);d.full_repaint(3)
  self.assertEqual((d.page(),d.title()),(8,'Drums: 06 Metal'))
 def test_no_extension(self):
  d=boot(Path(D.image_path()).read_bytes(),None);self.assertEqual(d.r(int('24048a5c',16))&0xffff,0x101,'no ext.bin (skipped code 1)');self.run_both(d)
 def test_extension_without_its_overlays(self):
  d=Dev(Path(D.image_path()).read_bytes(),{'Projects/Demo/project.xml':PROJ,'Playground/ext.bin':ext_new(),'Playground/ext_ovl.bin':None})
  KEEP.append(d);d.boot();d.run(60);self.assertEqual(d.r(int('24048a5c',16))&0xffff,2,'ext.bin loaded');self.run_both(d)
if __name__=='__main__':unittest.main()
