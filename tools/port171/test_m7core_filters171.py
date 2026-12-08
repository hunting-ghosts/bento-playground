"""Package 3: the m7ext filters as the first real m7core module on 1.7.1 (Unicorn, real patched 1.7.1 M7 code).
  python3 tools/port171/test_m7core_filters171.py
Runs: stock MPU setup with m7c_boot, the loader (m7c_poll) with \\Playground\\m7core.bin built from tools/m7ext/filters.c
(addresses translated by m7core/maps171.py), the synth filter object built by the stock constructor 0805D760 and fed
128-frame blocks through the patched vtable slot 080B4BF0 (veneer -> T[0] -> stock 0805D600 or the module).
Checks: 12 dB Low/High Pass and Band Pass without an entry are bit-identical to stock; 24 dB is steeper with the passband
kept; the sampler hook passes unlisted pads through to the stock function with the owner in the context word.
Limits as in eu4_work/integration/port/test_m7x_ext.py (resonance map 08050600 runs as its measured formula; static
fixtures; hardware decides the sound). GPL-3.0-or-later."""
import os,sys,struct,unittest,tempfile
import numpy as np
from pathlib import Path
from unicorn import *
from unicorn.arm_const import *
H=Path(__file__).resolve().parent;sys.path.insert(0,str(H));sys.path.insert(0,str(H/'m7core'))
import m7core171 as M,build_m7core as BM
STOCK=Path(os.environ.get('STOCK171','fw171/bento1.bin')).read_bytes();B=0x08040000
IMG=bytes(M.apply(STOCK,M.writes(STOCK,heap=True)));_,SYM=M.build_resident(STOCK)
TMP=Path(tempfile.mkdtemp(prefix='m7cf_'));(TMP/'img.bin').write_bytes(IMG)
MOD=TMP/'m7core.bin';BM.build(TMP/'img.bin',MOD,[H.parent/'m7ext'/'filters.c']);MODB=MOD.read_bytes()
RET=0x20030000;FS=48000.0;SLOPES=0x2404a000;RENDER=0x2401f6b8;CTOR=0x0805d760;GENERIC_VT=0x080b4ff0;SAMPLER_VT=0x080b532c
class M7:
 INST=0x24060000;OBJ=0x24061000;BUF=0x24062000;L=0x24063000;R=0x24064000
 def __init__(s,module=True):
  u=s.u=Uc(UC_ARCH_ARM,UC_MODE_THUMB);u.ctl_set_cpu_model(UC_CPU_ARM_MAX)   # ARMv8 AArch32 (VSEL like the M7's FPv5); not MCLASS: Unicorn's M profile applies the default map (SDRAM XN) and does not
  # emulate the MPU registers, so it cannot model our region 15; test_m7core171.py checks the region values instead
  u.reg_write(UC_ARM_REG_C1_C0_2,0xf<<20);u.reg_write(UC_ARM_REG_FPEXC,0x40000000)
  u.mem_map(0,0x10000);u.mem_map(0x08000000,0x200000);u.mem_write(B,IMG)
  for a,n in ((0x20000000,0x40000),(0x24000000,0x80000),(0xc1000000,0x100000),(0xe0000000,0x100000)):u.mem_map(a,n)
  u.mem_write(RET,b'\x00\xbf'*8);u.mem_write(0xe000ed14,struct.pack('<I',1<<16))
  def resmap(u,a,n,x):
   r=struct.unpack('<f',struct.pack('<I',u.reg_read(UC_ARM_REG_S0)))[0]
   u.reg_write(UC_ARM_REG_S0,struct.unpack('<I',struct.pack('<f',0.1*2**(7.5*r)))[0]);u.reg_write(UC_ARM_REG_PC,u.reg_read(UC_ARM_REG_LR))
  u.hook_add(UC_HOOK_CODE,resmap,begin=0x08050600,end=0x08050600)
  s.sampler=[]
  def samp(u,a,n,x):s.sampler.append((u.reg_read(UC_ARM_REG_R0),u.reg_read(UC_ARM_REG_R1)));u.reg_write(UC_ARM_REG_PC,u.reg_read(UC_ARM_REG_LR))
  u.hook_add(UC_HOOK_CODE,samp,begin=0x08085140,end=0x08085140)
  s.call(M.MPU_SETUP)
  if module:
   u.mem_write(0xc1000000,MODB);u.mem_write(0x2404a700,struct.pack('<4I',0x4c44374d,1,0xc1000000,len(MODB)));s.call(SYM['m7c_poll'])
  s.v0=struct.unpack_from('<I',IMG,0x080b4bf0-B)[0]
 def w(s,a,v):s.u.mem_write(a,struct.pack('<I',v&0xffffffff))
 def r(s,a):return struct.unpack('<I',s.u.mem_read(a,4))[0]
 def wf(s,a,v):s.u.mem_write(a,struct.pack('<f',v))
 def call(s,fn,*args,regs={}):
  for i,v in enumerate(args):s.u.reg_write(UC_ARM_REG_R0+i,v)
  for k,v in regs.items():s.u.reg_write(k,v)
  s.u.reg_write(UC_ARM_REG_SP,0x2003f000);s.u.reg_write(UC_ARM_REG_LR,RET|1);s.u.emu_start(fn|1,RET,count=20_000_000)
 def filter(s,typ,cut,res,handle=0x1234,bits=None):
  s.u.mem_write(s.INST,bytes(0x200));s.w(s.INST,GENERIC_VT);s.w(s.INST+0xc,handle);rec=s.INST+0xc8
  s.wf(rec,cut);s.wf(rec+4,res);s.u.mem_write(rec+8,bytes([typ,1,0,0]))
  s.u.mem_write(s.OBJ,bytes(0xd8));s.call(CTOR,s.OBJ);s.w(s.OBJ+4,rec)
  s.wf(s.OBJ+0x40,cut);s.wf(s.OBJ+0x88,res);s.u.mem_write(s.OBJ+0xd5,b'\x01')
  if bits is not None:
   ser=(s.r(SLOPES+4)+2)&~1;s.u.mem_write(SLOPES,bytes(128));s.w(SLOPES,0x53464750);s.w(SLOPES+4,ser);s.w(SLOPES+8,handle);s.w(SLOPES+12,bits)
 def process(s,x,block=128):
  out=[]
  for o in range(0,len(x),block):
   blk=np.asarray(x[o:o+block],dtype=np.float32);k=len(blk)
   s.w(s.BUF,k);s.w(s.BUF+4,k);s.w(s.BUF+8,s.L);s.w(s.BUF+12,s.R);s.u.mem_write(s.BUF+16,bytes([0,1,0,0]))
   s.u.mem_write(s.L,blk.tobytes());s.u.mem_write(s.R,(blk*0.5).tobytes());s.w(RENDER,s.r(RENDER)+1)
   s.call(s.v0,s.OBJ,s.BUF)
   out.append(np.frombuffer(bytes(s.u.mem_read(s.L,4*k)),dtype=np.float32).copy())
  return np.concatenate(out)
N=1<<13
def noise():return np.random.default_rng(7).standard_normal(N).astype(np.float32)*0.3
def resp(m,typ,cut,res,bits):
 m.filter(typ,cut,res,bits=bits);x=np.zeros(N,dtype=np.float32);x[0]=1.0;y=m.process(x)
 Hh=np.fft.rfft(y.astype(np.float64));f=np.fft.rfftfreq(N,1/FS);return f,20*np.log10(np.abs(Hh)+1e-30)
class T(unittest.TestCase):
 def test_loaded(s):
  m=M7();s.assertEqual([m.r(0x2404a720+4*i) for i in range(3)],[0x5453374d,2,0]);s.assertNotEqual(m.r(0x2404a740),0x0805d601)
 def test_12db_and_bandpass_bit_identical(s):
  x=noise()
  for typ in (5,1,6,7):
   a=M7(False);a.filter(typ,0.5,0.3);ya=a.process(x)
   b=M7(True);b.filter(typ,0.5,0.3);yb=b.process(x)
   s.assertTrue(np.array_equal(ya,yb),typ)
   c=M7(True);c.filter(typ,0.5,0.3,bits=0);s.assertTrue(np.array_equal(ya,c.process(x)),('bits 0',typ))
 def test_24db_low_pass_steeper(s):
  cut=0.5;fc=20.0*2**(10*cut)
  f,d12=resp(M7(True),5,cut,0.0,0);f,d24=resp(M7(True),5,cut,0.0,1)
  at=lambda d,hz:float(np.interp(hz,f,d))
  s.assertLess(abs(at(d24,fc/4)-at(d12,fc/4)),1.0,'passband kept')
  s.assertLess(at(d24,fc*4),at(d12,fc*4)-9.0,'about 12 dB/oct more two octaves above the cutoff')
 def test_sampler_hook_unlisted_is_stock(s):
  m=M7(True);root=0x24065000;m.u.mem_write(root,bytes(0x40));m.w(root,SAMPLER_VT);m.w(root+0xc,0x4321)
  site=0x08096d3e;h1,h2=struct.unpack_from('<HH',IMG,site-B);S=(h1>>10)&1;J1=(h2>>13)&1;J2=(h2>>11)&1
  ven=site+4+((S<<24)|((1-(J1^S))<<23)|((1-(J2^S))<<22)|((h1&0x3ff)<<12)|((h2&0x7ff)<<1))-(S<<25)
  s.assertEqual(ven,SYM['m7c_v1_r7'])
  m.w(m.BUF,128);m.w(m.BUF+4,128);m.w(m.BUF+8,m.L);m.w(m.BUF+12,m.R);x=noise()[:128];m.u.mem_write(m.L,x.tobytes())
  m.call(ven,0x24066000,m.BUF,regs={UC_ARM_REG_R7:root})
  s.assertEqual(m.sampler,[(0x24066000,m.BUF)]);s.assertEqual(m.r(0x2404a840),root)
  s.assertTrue(np.array_equal(np.frombuffer(bytes(m.u.mem_read(m.L,512)),dtype=np.float32),x),'unlisted pad: stock output')
if __name__=='__main__':unittest.main(verbosity=2)
