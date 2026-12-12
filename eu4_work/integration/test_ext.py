"""Playground extension loader (docs/ext/DESIGN.md), 1.6.8 only, on the whole emulated M4 (port/device168.py).

Emulator evidence, not hardware evidence. exp26 (exp25 on hardware: the extension never loaded and no "ext:" line
was written): exp25's loader sat in card_poll before the file thread's IDLE queue wait, which these tests reached only by
calling card_poll directly. The loader now runs from file_tick, the file thread's watchdog report before every job
(08112ED0) and after every queue wait (08112F4E); port/device168.py executes the real report site 08112ECE..08112ED4 in
every frame, so these tests load the extension through the firmware's own call path, never by a direct call.
The M4 MPU is not emulated, so its setup is run on its own and the region registers it writes are compared with stock.
ext.bin files are built by tools/ext/port/build_ext.py against this very build (BENTO_FX_CANDIDATE); the wrong-firmware
case is linked against a different image length/CRC (--corrupt fw)."""
import sys as _s,pathlib as _p;_s.path.insert(0,str(next(p for p in _p.Path(__file__).resolve().parents if (p/'eu4_work/integration/native_ids.py').exists())/'eu4_work/integration'));import native_ids as N
import os,sys,json,struct,subprocess,tempfile,unittest
from pathlib import Path
KEEP=[]
if N.BENTO_FW>=168:
 sys.path.insert(0,str(Path(__file__).resolve().parent/'port'));import device168 as D;import ext_168 as X;sys.path.pop(0)
def repo():
 for c in [os.environ.get('BENTO_REPO','')]+[str(p) for p in Path(__file__).resolve().parents]:
  if c and (Path(c)/'tools/ext/port/build_ext.py').exists():return Path(c)
 raise unittest.SkipTest('tools/ext/port/build_ext.py not found (set BENTO_REPO)')
def build_dir():return Path(D.image_path()).parent
def ext_bin(corrupt=None):
 out=Path(tempfile.mkdtemp())/'ext.bin';cmd=[sys.executable,str(repo()/'tools/ext/port/build_ext.py'),'--build',str(build_dir()),'--out',str(out)]
 if corrupt:cmd+=['--corrupt',corrupt]
 subprocess.run(cmd,check=True,capture_output=True);return D.read_ext(out)
def symbols():return json.loads((build_dir()/'manifest.json').read_text())['ui_symbols']
def boot(ext=None,stale=None):
 files={'Projects/Demo/project.xml':D.project([('samtrack','Kit'),('wttrack','Bass')])}
 if ext is not None:files['Playground/ext.bin']=ext
 d=D.Device168(Path(D.image_path()).read_bytes(),files);KEEP.append(d)
 if stale:d.u.mem_write(X.EXT_BASE,stale)
 d.boot();return d
OKF=int('30001109',16)   # 1.6.8 card manager 300010F4 +15 (ok flag); written so make_tree leaves it
WHY={1:'no file',2:'read error',3:'bad header',4:'other firmware',5:'too big',6:'bad CRC'}
def st(d):return d.r(X.EXT_STATE)&0xffff   # exp27: low half = loader state (high bits: FatFs result, line flags)
def poll(d,times=3):d.run(times)   # exp26: frames only; the file thread's report site runs file_tick
def settings_title(d):d.press(D.PROJ);d.footer_tap('Settings');d.run(6);return d.title()
def read_log(d):
 buf,fil,got,dst=0x20010000,0x20011000,0x20011400,0x20012000
 d.u.mem_write(buf,b'\\BENTO_DIAG.log\0');d.u.mem_write(fil,bytes(0x400))
 if d.call(D.F_OPEN,fil,buf,1):return ''
 out=b''
 while True:
  d.call(D.F_READ,fil,dst,0x1000,got);n=d.r(got);out+=bytes(d.u.mem_read(dst,n))
  if n<0x1000:break
 d.call(D.F_CLOSE,fil);return out.decode()

@unittest.skipUnless(N.BENTO_FW>=168,'1.6.8 only')
class Ext(unittest.TestCase):
 @classmethod
 def setUpClass(cls):
  cls.good=ext_bin();cls.stock_title=None
 def skipped(self,ext,code):
  d=boot(ext);poll(d)
  self.assertEqual(st(d),0x100|code)
  self.assertEqual(d.call(symbols()['ext_hook']|1,0),0)                  # no hook
  t=settings_title(d);self.assertNotIn('Ext',t);self.assertTrue(t.startswith(('P168 ','Playground ')),t)   # exp54: the image label is 'Playground 1.0 exp54'
  log=read_log(d);self.assertEqual(log.count('ext: skipped '),1,log);self.assertIn('ext: skipped code=%d %s fr='%(code,WHY[code]),log)
  self.assertEqual(log.count('ext: loaded'),0,log);self.assertLessEqual(log.count('ext: pending at '),1,log)
  d.press(D.SEQ);d.press(D.INST);d.press(D.MIXER);d.press(D.TRACKS);d.run(4)   # the UI goes on as usual
  return d
 def test_load_ok_settings_title_and_log(self):
  d=boot(self.good);self.assertEqual(st(d),2)                           # loaded during the boot frames (real path)
  poll(d);self.assertEqual(st(d),2);self.assertTrue(d.r(X.EXT_STATE)&0x20000)   # final line written
  self.assertEqual(bytes(d.u.mem_read(X.EXT_BASE,len(self.good))),self.good)
  t=settings_title(d);self.assertEqual(t,'Playground 1.0 exp54')   # exp54: the same text as the image label; release: the image's build text replaced by the release name (proof.c)
  log=read_log(d);self.assertIn('ext: loaded %d bytes at 38000000 fr=0 at '%len(self.good),log);self.assertEqual(log.count('ext: loaded'),1,log)
  self.assertEqual(log.count('ext: skipped'),0,log);self.assertLessEqual(log.count('ext: pending at '),1,log)
  poll(d);self.assertEqual(read_log(d).count('ext: '),log.count('ext: '))   # once per boot
  # what is opened: the extension once, the log once
  self.assertEqual([o for o in d.opens if 'ext.bin' in o[0]],[('\\Playground\\ext.bin',1)])
 def test_missing_file(self):self.skipped(None,1)
 def test_wrong_build(self):self.skipped(ext_bin('fw'),4)
 def test_bad_crc(self):self.skipped(ext_bin('crc'),6)
 def test_oversize(self):
  big=ext_bin('oversize');self.assertGreater(len(big),X.EXT_SIZE);d=self.skipped(big,5)
  self.assertEqual(bytes(d.u.mem_read(X.EXT_BASE,16)),bytes(16))        # never read
 def test_bad_magic(self):self.skipped(ext_bin('magic'),3)
 def test_truncated(self):self.skipped(self.good[:-4],3)
 def test_stale_image_in_sram4_without_file_is_never_used(self):
  d=self.skipped(None,1)
  d2=boot(None,stale=self.good);poll(d2);self.assertEqual(st(d2),0x101)
  self.assertNotIn('Ext',settings_title(d2))
 def test_hook_absent_before_load(self):
  d=boot(self.good);d.w(X.EXT_STATE,0);self.assertEqual(d.call(symbols()['ext_hook']|1,0),0)
  d.w(X.EXT_STATE,1);self.assertEqual(d.call(symbols()['ext_hook']|1,0),0)  # loading: still absent
 def test_loader_sits_on_both_file_thread_report_sites(self):
  # exp26: the BLs at the job report (08112ED0) and the post-wait report (08112F4E) of the file thread loop go to file_tick
  img=Path(D.image_path()).read_bytes();ft=symbols()['file_tick']&~1
  def bl(a):
   h1,h2=struct.unpack_from('<HH',img,a-0x08040000);s_=(h1>>10)&1;j1=(h2>>13)&1;j2=(h2>>11)&1
   off=(s_<<24)|((1-(j1^s_))<<23)|((1-(j2^s_))<<22)|((h1&0x3ff)<<12)|((h2&0x7ff)<<1)
   return a+4+off-(s_<<25)
  self.assertEqual([bl(int('8112ed0',16)),bl(int('8112f4e',16))],[ft,ft])   # 1.6.8 addresses, written so make_tree leaves them
 def test_pending_is_logged(self):
  # every boot's log says what happened: with the loader kept from running, bb_card notes "pending" once
  files={'Projects/Demo/project.xml':D.project([('samtrack','Kit'),('wttrack','Bass')]),'Playground/ext.bin':self.good}
  d=D.Device168(Path(D.image_path()).read_bytes(),files);KEEP.append(d)
  d.hook(symbols()['ext_poll']&~1,lambda:d.ret(0))
  d.boot();log=read_log(d)
  self.assertEqual(log.count('ext: pending at '),1,log);self.assertIn(' card=1 fr=0\r\n',log);self.assertNotIn('ext: loaded',log)
 def test_waits_for_stock_mount(self):
  # exp27 (exp26 on hardware): nothing mounts the card before stock's first card job (08104068 in 0812B27C). The
  # emulator now boots like that: no FatFs volume, card manager ok flag 30001109 = 0. The loader must not open (and give
  # up) before; it loads after stock mounted, and the log has exactly one final line.
  files={'Projects/Demo/project.xml':D.project([('samtrack','Kit'),('wttrack','Bass')]),'Playground/ext.bin':self.good}
  d=D.Device168(Path(D.image_path()).read_bytes(),files);KEEP.append(d)
  fat=d.r(int('811f6c4',16));self.assertEqual(d.r(fat),0);self.assertEqual(d.b(OKF),0)    # device-like: not mounted
  seen=[]
  d.hook(D.F_OPEN,lambda:seen.append((d.text(d.args()[1]),d.r(fat)!=0,d.b(OKF))))
  d.boot()
  ext=[o for o in seen if 'ext.bin' in o[0]];self.assertEqual(ext,[('\\Playground\\ext.bin',True,1)])
  self.assertEqual(st(d),2);log=read_log(d);self.assertEqual(log.count('ext: loaded'),1,log)
 def test_open_failure_before_mount_retried(self):
  # a not-ready card (FatFs error other than no file / no path) is retried, not given up at the first pass
  files={'Projects/Demo/project.xml':D.project([('samtrack','Kit'),('wttrack','Bass')]),'Playground/ext.bin':self.good}
  d=D.Device168(Path(D.image_path()).read_bytes(),files);KEEP.append(d)
  n=[0]
  def fail():
   if 'ext.bin' in d.text(d.args()[1]) and n[0]<2:n[0]+=1;d.ret(3)   # FR_NOT_READY twice
  d.hook(D.F_OPEN,fail);d.boot();poll(d,80)
  self.assertEqual(n[0],2);self.assertEqual(st(d),2)
  log=read_log(d);self.assertEqual(log.count('ext: loaded'),1,log);self.assertEqual(log.count('ext: skipped'),0,log)
 def test_missing_file_line_after_mount(self):
  # the final line is owed until written (retried once a second, or by ext_late): here after stock mounted the card
  d=boot(None);log=read_log(d);self.assertEqual(log.count('ext: skipped code=1 no file fr='),1,log)
  self.assertTrue(d.r(X.EXT_STATE)&0x20000)

@unittest.skipUnless(N.BENTO_FW>=168,'1.6.8 only')
class Mpu(unittest.TestCase):
 """The M4 MPU setup run on its own: regions 0..6 as stock 1.6.8, region 7 = SRAM4 64 KB executable."""
 def regions(self,image):
  from unicorn import UC_HOOK_MEM_WRITE
  d=D.Device168.__new__(D.Device168)
  from unicorn import Uc,UC_ARCH_ARM,UC_MODE_THUMB
  u=Uc(UC_ARCH_ARM,UC_MODE_THUMB);u.ctl_set_cpu_model(D.UC_CPU_ARM_CORTEX_M7) if hasattr(D,'UC_CPU_ARM_CORTEX_M7') else None
  for a,n in [(0x08040000,0x1c0000),(0x30000000,0x48000),(0xe0000000,0x100000)]:u.mem_map(a,n)
  u.mem_write(0x08040000,image);d.u=u;d.actions=[]
  regs={};cur=[0]
  def w(u,acc,a,s,v,ud):
   if a==X.MPU_REGS+8:cur[0]=v
   elif a==X.MPU_REGS+0xc:regs.setdefault(cur[0],[None,None])[0]=v
   elif a==X.MPU_REGS+0x10:regs.setdefault(cur[0],[None,None])[1]=v
  u.hook_add(UC_HOOK_MEM_WRITE,w,begin=X.MPU_REGS,end=X.MPU_REGS+0x20)
  d.call(X.MPU_SETUP,sp=0x30030000);return regs
 def test_region_7_only(self):
  stock=self.regions(Path(os.environ['BENTO_STOCK_IMAGE']).read_bytes());ours=self.regions(Path(D.image_path()).read_bytes())
  self.assertEqual(sorted(ours),list(range(8)))
  for r in range(7):
   if r==1:   # BENTO_M4_MPU_WIDE (region 1 = 08000000 / 2 MB) or stock
    self.assertIn((ours[1][0]&~0x1f,(ours[1][1]>>1)&0x1f),[(0x08100000,0x13),(0x08000000,0x14)]);self.assertEqual(ours[1][1]&~0x3e,stock[1][1]&~0x3e);continue
   self.assertEqual(ours[r],stock[r],r)
  base,attr=ours[7];self.assertEqual(stock[7][0]&~0x1f,0x1ff0f000)
  self.assertEqual(base&~0x1f,X.EXT_BASE)
  self.assertEqual(attr&1,1)                 # enabled
  self.assertEqual((attr>>1)&0x1f,0x0f)      # 2^(15+1) = 64 KB
  self.assertEqual((attr>>8)&0xff,0)         # no subregion disabled
  self.assertEqual((attr>>28)&1,0)           # XN = 0: executable
  self.assertEqual((attr>>24)&7,3)           # full access
  self.assertEqual((attr>>16)&0x3f,0b000101) # TEX 0, S 1, C 0, B 1

H8=lambda x:int(x,16)   # 1.6.8 addresses kept out of make_tree
BRIGHT_FN,DIM_FN,STATE=H8('8142a38'),H8('8142a98'),H8('240487f4')
def read_file(d,path):
 buf,fil,got,dst=0x20010000,0x20011000,0x20011400,0x20012000
 d.u.mem_write(buf,path.encode()+b'\0');d.u.mem_write(fil,bytes(0x400))
 if d.call(D.F_OPEN,fil,buf,1):return None
 d.call(D.F_READ,fil,dst,0x1000,got);n=d.r(got);d.call(D.F_CLOSE,fil);return bytes(d.u.mem_read(dst,n)).decode()
def project_row(d):d.press(D.PROJ);d.footer_tap('Settings');d.run(4);d.tap(560,315);d.run(3)
def registered(d,key):r=d.r(H8('30032de4'));return d.text(d.r(r+key*32+4)) if d.r(r+key*32+4) else ''

@unittest.skipUnless(N.BENTO_FW>=168,'1.6.8 only')
class PadEdit(unittest.TestCase):
 """exp26 item 3: the temporary Settings "Pad Edit" tool (removed in exp37, owner); colours saved in pads.txt still load.
 Without ext.bin: the built-in colours."""
 @classmethod
 def setUpClass(cls):cls.good=ext_bin()
 def test_absent_without_extension(self):
  d=boot(None);builtin=[d.call(BRIGHT_FN,t) for t in range(8)];project_row(d)
  self.assertEqual(registered(d,0xb7),'');self.assertEqual((d.r(STATE+4),d.r(STATE+8)),(0,0))
  self.assertEqual([d.call(BRIGHT_FN,t) for t in range(8)],builtin)
 def test_edit_tool_gone_saved_colours_load(self):
  """exp37: the Pad Edit tool is gone (no Pad Edit switch, no Pads row); colours an earlier build saved in
  pads.txt ("tK r g b r g b") still load, Colours too, and pads.txt keeps them when it is written again."""
  d=boot(self.good);self.assertEqual(st(d),2);builtin=[(d.call(BRIGHT_FN,t),d.call(DIM_FN,t)) for t in range(8)]
  project_row(d);self.assertEqual(registered(d,0xb7),'');self.assertEqual(registered(d,0xb8),'Audio Buffer')   # exp46: key B8 = Audio Buffer
  self.assertEqual(registered(d,0xed),'Pad Velocity','Pad Velocity stays')
  b,m=0x112233,0x050607
  files={'Projects/Demo/project.xml':D.project([('samtrack','Kit'),('wttrack','Bass')]),'Playground/ext.bin':self.good,
         'Playground/pads.txt':('colours 1\r\nt1 %d %d %d %d %d %d\r\n'%(b>>16,b>>8&255,b&255,m>>16,m>>8&255,m&255)).encode()}
  d2=D.Device168(Path(D.image_path()).read_bytes(),files);KEEP.append(d2);d2.boot()
  self.assertEqual((d2.call(BRIGHT_FN,0),d2.call(DIM_FN,0)),(b,m))
  self.assertEqual([(d2.call(BRIGHT_FN,t),d2.call(DIM_FN,t)) for t in range(1,8)],builtin[1:])
  d2.press(D.PROJ);d2.footer_tap('Settings');d2.run(4);d2.call(symbols()['ext_settings_set']|1,0xed,1);d2.run(4)   # a save
  for _ in range(140):d2.run(1)
  txt=read_file(d2,'\\Playground\\pads.txt');self.assertIn('t1 %d %d %d %d %d %d'%(b>>16,b>>8&255,b&255,m>>16,m>>8&255,m&255),txt);self.assertIn('padvel 1',txt)
 def test_colours_kept_with_extension(self):
  files={'Projects/Demo/project.xml':D.project([('samtrack','Kit'),('wttrack','Bass')]),'Playground/ext.bin':self.good,'Playground/pads.txt':b'colours 3\r\n'}
  d=D.Device168(Path(D.image_path()).read_bytes(),files);KEEP.append(d);d.boot();self.assertEqual(d.r(STATE),2)
if __name__=='__main__':unittest.main(verbosity=2)
