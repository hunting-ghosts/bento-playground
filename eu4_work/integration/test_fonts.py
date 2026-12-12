"""exp37 Settings "Font" (tools/ext/port/fonts.c, playground.c; font files tools/fonts/make_fonts.py), 1.6.8 only, on the whole
emulated M4 (port/device168.py). Emulator evidence, not hardware evidence.

The font table the text code reads (RAM 300000CC, slots 0 Medium 24, 1 Bold 24, 2 Medium 58, 3 Medium 14, 6 Medium 58) is
pointed at the fonts of \\Playground\\fonts\\<Family>.pgf once the file is read (file thread) and checked; the screens
are rendered by the firmware's own mcufont renderer from those descriptors. Font files: BENTO_FONT_DIR (the .pgf files
built by tools/fonts/make_fonts.py). Screens of every page per family go to BENTO_FONT_SHOTS (default /tmp/exp37/shots).
Addresses are written as int('...',16) so make_tree leaves them (1.6.8 values)."""
import sys as _s,pathlib as _p;_s.path.insert(0,str(next(p for p in _p.Path(__file__).resolve().parents if (p/'eu4_work/integration/native_ids.py').exists())/'eu4_work/integration'));import native_ids as N
import os,sys,json,struct,subprocess,tempfile,unittest
from pathlib import Path
KEEP=[]
if N.BENTO_FW>=168:
 sys.path.insert(0,str(Path(__file__).resolve().parent/'port'));import device168 as D;sys.path.pop(0)
SHOTS=Path(os.environ.get('BENTO_FONT_SHOTS','/tmp/exp37/shots'));SHOTS.mkdir(parents=True,exist_ok=True)
TABLE=int('300000cc',16);STOCK=[int(x,16) for x in ('081ab3b0','081ae8d0','081a58dc','081ad5ec','081a3e64','081a339c','081a58dc')]
CACHE=int('300378fc',16);KEY=int('e2',16);FAMILIES=['Rajdhani','Inter','Barlow','Geist']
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
def font_files(which=('Inter','Barlow','Geist')):
 d=Path(os.environ.get('BENTO_FONT_DIR','/tmp/exp37/pgf'));fs={f:d/(f+'.pgf') for f in which}
 if not all(p.exists() for p in fs.values()):raise unittest.SkipTest('no .pgf files (set BENTO_FONT_DIR)')
 return {'Playground/fonts/%s.pgf'%f:p.read_bytes() for f,p in fs.items()}
def syms():return json.loads((build_dir()/'manifest.json').read_text())['ui_symbols']
def boot(font=None,files=None,frames=0):
 f={'Projects/Demo/project.xml':D.project([('samtrack','Kit'),('wttrack','Bass')]),'Playground/ext.bin':ext_bin()}
 f.update(font_files() if files is None else files)
 if font is not None:f['Playground/pads.txt']=('colours 1\r\nsession 0\r\npadvel 0\r\nfont %d\r\n'%font).encode()
 d=D.Device168(Path(D.image_path()).read_bytes(),f);KEEP.append(d);d.boot();d.run(frames+4);return d
def table(d):return [d.r(TABLE+4*k) for k in range(7)]
def read(d,path):
 buf,fil,got,dst=int('20010000',16),int('20011000',16),int('20011400',16),int('20012000',16)
 d.u.mem_write(buf,path.encode()+b'\0');d.u.mem_write(fil,bytes(0x400))
 if d.call(D.F_OPEN,fil,buf,1):return ''
 out=b''
 while True:
  d.call(D.F_READ,fil,dst,0x1000,got);n=d.r(got);out+=bytes(d.u.mem_read(dst,n))
  if n<0x1000:break
 d.call(D.F_CLOSE,fil);return out.decode('latin1')
def set_font(d,v,frames=8):
 """The Settings set path of the extension (perf_ui -> ext_settings_set -> playground.c set), as a turn of the Font cell."""
 r=d.call(syms()['ext_settings_set']|1,KEY,v);d.run(frames);return r
def get_font(d):
 """The Settings get path (the key is the extension's once the Settings page has been built)."""
 if d.title()[:4]!='P168':d.press(D.PROJ);d.footer_tap('Settings');d.run(8)
 out=int('20010600',16);d.w(out,0xffffffff);return d.r(out) if d.call(syms()['ext_settings_get']|1,KEY,out) else None
def ours(d):t=table(d);return t[4:6]==STOCK[4:6] and t[6]==t[2] and all(int('c0000000',16)<=t[k]<int('c8000000',16) for k in range(4))

def pages(d,family,shots=True):
 """Every main page (native and ours) with a full repaint; returns the names shot."""
 done=[]
 def shot(name):
  d.full_repaint(4)
  if shots:d.shot(str(SHOTS/('%s_%s.png'%(family,name))))
  done.append(name)
 d.press(D.PROJ);d.footer_tap('Settings');d.run(8);shot('settings')
 d.press(D.PROJ);d.footer_tap('Projects');d.run(8);shot('projects')
 d.press(D.LAUNCH);d.run(8);shot('launch')
 d.press(D.TRACKS);d.run(8);shot('tracks')
 d.press(D.MIXER);d.run(8);shot('mixer')
 d.press(D.INST);d.run(8);shot('inst')
 d.press(D.FX);d.run(8);shot('fx')
 d.press(D.SEQ);d.run(10);shot('steps')
 d.footer_tap('Seq');d.run(10);shot('seq')
 d.press(D.SEQ);d.run(10);d.footer_tap('Drummer');d.run(40);shot('drummer')
 d.tap(*D.BURGER);d.run(8);shot('drummer_burger');d.tap(*D.BURGER);d.run(6)
 d.press(D.RIGHT);d.run(6);d.press(D.SEQ);d.run(10);shot('piano')
 d.press(D.B4);d.run(8);shot('perform')
 return done

@unittest.skipUnless(N.BENTO_FW>=168,'1.6.8 only')
class Fonts(unittest.TestCase):
 def test_default_is_rajdhani(self):
  d=boot();self.assertEqual(table(d),STOCK);self.assertEqual(get_font(d),0);self.assertNotIn('font:',read(d,'\\BENTO_DIAG.log'))
 def test_saved_font_loads_at_boot(self):
  for v in (1,2,3):
   d=boot(v);self.assertTrue(ours(d),[hex(x) for x in table(d)]);self.assertEqual(get_font(d),v)
   self.assertIn('font: %s loaded '%FAMILIES[v],read(d,'\\BENTO_DIAG.log'))
   t=table(d)
   for k,(h,by) in enumerate(((26,21),(27,21),(63,51),(15,12))):   # stock tier box height / baseline kept
    self.assertEqual((d.b(t[k]+9),d.b(t[k]+13)),(h,by));self.assertEqual((d.r(t[k]+20),d.r(t[k]+24)),(d.r(STOCK[k]+20),d.r(STOCK[k]+24)))
 def test_missing_or_bad_file_keeps_rajdhani(self):
  d=boot(2,files={k:v for k,v in font_files().items() if 'Barlow' not in k},frames=20)
  self.assertEqual(table(d),STOCK);self.assertIn('font: Barlow skipped code=1',read(d,'\\BENTO_DIAG.log'))
  bad=font_files(('Geist',));k=next(iter(bad));b=bytearray(bad[k]);b[5000]^=0x55;bad[k]=bytes(b)
  d=boot(3,files=bad,frames=20);self.assertEqual(table(d),STOCK);self.assertIn('font: Geist skipped code=6',read(d,'\\BENTO_DIAG.log'))
  d.run(30);self.assertEqual(read(d,'\\BENTO_DIAG.log').count('font: Geist'),1,'no new try until the next boot')
 def test_live_switch_and_saved(self):
  d=boot(0);self.assertEqual(table(d),STOCK)
  d.press(D.PROJ);d.footer_tap('Settings');d.run(8)
  for v in (1,3,2,0,1):
   d.w(CACHE,int('12345678',16))
   self.assertEqual(set_font(d,v,frames=12),1)
   if v:self.assertTrue(ours(d),(v,[hex(x) for x in table(d)]))
   else:self.assertEqual(table(d),STOCK)
   self.assertNotEqual(d.r(CACHE),int('12345678',16),'text cache flushed')
  d.run(200);self.assertIn('font 1',read(d,'\\Playground\\pads.txt'))
 def test_no_card_read_while_playing(self):
  d=boot(0);shm=d.r(int('3000f65c',16))
  for i in range(10):d.w(shm+int('4888',16),i);d.run(1)
  d.press(D.PROJ);d.footer_tap('Settings');d.run(2)   # the key is the extension's once Settings was built
  for i in range(2):d.w(shm+int('4888',16),20+i);d.run(1)
  self.assertEqual(set_font(d,1,frames=1),1)
  for i in range(10,20):d.w(shm+int('4888',16),i);d.run(1)
  self.assertEqual(table(d),STOCK,'no font read while the play position moves')
  T=int('3001fe2c',16);d.w(T,d.r(T)+1300)   # the emulator's millisecond tick moves slowly: 1.3 s later (playing() = moved within 1.2 s)
  for i in range(300):
   if ours(d):break
   d.run(1)
  self.assertTrue(ours(d),'read once the clip stopped')
 def test_every_page_every_font(self):
  for v,fam in enumerate(FAMILIES):
   d=boot(v);done=pages(d,fam);self.assertEqual(len(done),13)
   if v:self.assertTrue(ours(d))
   else:self.assertEqual(table(d),STOCK)

if __name__=='__main__':unittest.main()
