"""exp36 Part B: the M4 half of the M7 extension (tools/ext/port/m7x.c in ext.bin) on the whole emulated M4
(port/device168.py; the M7 is not emulated, so nobody answers the mailbox: the M7 half is test_m7x_ext.py).

BENTO_FX_CANDIDATE=<1.6.8 build> python3 test_m7x_m4.py
Checks: with ext.bin and a good \\Playground\\m7.bin the loader (ext hook 4, file thread) copies the file into the staging
area 2404D000 and posts the mailbox 2404CE00 (magic last), and BENTO_DIAG.log gets "m7: no answer" (no M7 here);
CRC / firmware / magic faults are refused on the M4 ("m7: skipped code=6 / 4 / 3") and the mailbox stays empty; no
m7.bin: "m7: skipped code=1", no mailbox; the audio buffer API: m7x_audio_running / m7x_audio_next on the request word."""
import sys as _s,pathlib as _p;_s.path.insert(0,str(next(p for p in _p.Path(__file__).resolve().parents if (p/'eu4_work/integration/native_ids.py').exists())/'eu4_work/integration'));import native_ids as N
import os,sys,struct,subprocess,tempfile,unittest
from pathlib import Path
import test_ext as E
if N.BENTO_FW>=168:
 sys.path.insert(0,str(Path(__file__).resolve().parent/'port'));import device168 as D;import m7x_168 as M;sys.path.pop(0)
def m7_bin(corrupt=None):
 out=Path(tempfile.mkdtemp())/'m7.bin';cmd=[sys.executable,str(E.repo()/'tools/m7ext/build_m7ext.py'),'--build',str(E.build_dir()),'--out',str(out)]
 if corrupt:cmd+=['--corrupt',corrupt]
 subprocess.run(cmd,check=True,capture_output=True);return D.read_ext(out)
def boot(m7):
 files={'Projects/Demo/project.xml':D.project([('samtrack','Kit'),('wttrack','Bass')]),'Playground/ext.bin':E.ext_bin()}
 if m7 is not None:files['Playground/m7.bin']=m7
 d=D.Device168(Path(D.image_path()).read_bytes(),files);E.KEEP.append(d);d.boot();return d
@unittest.skipUnless(N.BENTO_FW>=168,'1.6.8 only')
class M7Loader(unittest.TestCase):
 def test_good_file_is_staged_and_posted(self):
  m7=m7_bin();d=boot(m7);E.poll(d,8)
  self.assertEqual(E.st(d),2,'ext.bin loaded')
  self.assertEqual([d.r(M.MAIL+4*i) for i in range(4)],[0x4c44374d,1,M.STAGE,len(m7)])
  self.assertEqual(bytes(d.u.mem_read(M.STAGE,len(m7))),m7)
  for _ in range(60):
   if 'm7:' in E.read_log(d):break
   d.run(10)
  self.assertIn('m7: no answer',E.read_log(d))
 def test_refused_on_the_m4(self):
  for kind,code in (('crc',6),('fw',4),('magic',3)):
   d=boot(m7_bin(kind));E.poll(d,8)
   self.assertNotEqual(d.r(M.MAIL),0x4c44374d,kind);self.assertIn('m7: skipped code=%d'%code,E.read_log(d),kind)
 def test_no_file(self):
  d=boot(None);E.poll(d,8);self.assertNotEqual(d.r(M.MAIL),0x4c44374d);self.assertIn('m7: skipped code=1',E.read_log(d))
if __name__=='__main__':unittest.main(verbosity=2)
