"""Package 3: m7core glue lock_gain (C version of the 1.6.x K16 asm helper 080D33C0) against the real 1.6.x helper.
  python3 tools/port171/test_m7core_glue171.py   (K16BASE = a 1.6.1 K16 base image, default work/p171/s4/baseline)
Runs lock_gain from m7core.bin on the patched 1.7.1 image (native dB converter 08051540) and the K16 helper on the 1.6.1
K16 base (native 080503E0) for -60000..+12000 (dense in 0..1000, where the result varies): results must be bit-identical. GPL-3.0-or-later."""
import os,sys,struct,unittest,tempfile
from pathlib import Path
from unicorn import *
from unicorn.arm_const import *
H=Path(__file__).resolve().parent;sys.path.insert(0,str(H));sys.path.insert(0,str(H/'m7core'))
import m7core171 as M,build_m7core as BM,modules
STOCK=Path(os.environ.get('STOCK171','fw171/bento1.bin')).read_bytes();B=0x08040000
K16=Path(os.environ.get('K16BASE','work/p171/s4/baseline/bento1.bin'))
IMG=bytes(M.apply(STOCK,M.writes(STOCK,heap=True)));_,SYM=M.build_resident(STOCK)
TMP=Path(tempfile.mkdtemp(prefix='m7gl_'));(TMP/'img.bin').write_bytes(IMG)
src,inc,defs=modules.resolve(['k16glue'],'/nonexistent')
R=BM.build(TMP/'img.bin',TMP/'m7core.bin',src,None,True,inc,defs);MODB=(TMP/'m7core.bin').read_bytes()
RET=0x20030000
def cpu(img,mod=None):
 u=Uc(UC_ARCH_ARM,UC_MODE_THUMB);u.ctl_set_cpu_model(UC_CPU_ARM_MAX)
 u.reg_write(UC_ARM_REG_C1_C0_2,0xf<<20);u.reg_write(UC_ARM_REG_FPEXC,0x40000000)
 u.mem_map(0x08000000,0x200000);u.mem_write(B,img);u.mem_map(0x20000000,0x40000);u.mem_map(0xc1000000,0x100000)
 u.mem_write(RET,b'\x00\xbf'*8)
 if mod:u.mem_write(0xc1000000,mod)
 return u
def call(u,fn,v):
 u.reg_write(UC_ARM_REG_R0,v&0xffffffff);u.reg_write(UC_ARM_REG_SP,0x2003f000);u.reg_write(UC_ARM_REG_LR,RET|1)
 u.emu_start(fn|1,RET,count=100000);return u.reg_read(UC_ARM_REG_R0)
class T(unittest.TestCase):
 @unittest.skipUnless(K16.exists(),'no 1.6.1 K16 base image')
 def test_lock_gain_bitexact(s):
  k=K16.read_bytes();s.assertEqual(k[0x080d33c0-B:0x080d33c4-B],bytes.fromhex('10b500ee'),'K16 helper present')
  a=cpu(IMG,MODB);b=cpu(k);g=R['symbols']['lock_gain']
  vals=list(range(-60000,12001,250))+list(range(0,1001,5))+[1,-1,999,-999,6020]
  out=[call(a,g,v) for v in vals];s.assertEqual(out,[call(b,0x080d33c0,v) for v in vals])
  s.assertGreater(len(set(out)),150,'non-trivial: many distinct results')
if __name__=='__main__':unittest.main(verbosity=2)
