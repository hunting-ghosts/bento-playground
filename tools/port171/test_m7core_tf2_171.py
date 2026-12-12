"""Package 3: Track FX (TF2) as an m7core module on 1.7.1 (Unicorn, real patched 1.7.1 M7 code).
  python3 tools/port171/test_m7core_tf2_171.py [--tree DIR]   (TREE171 = translated tree, make_tree171.py output)
Runs the stock MPU setup with m7c_boot, the loader with an m7core.bin of the modules filters + tf2, then executes the
patched stock site 080A66F0 (mixer strip render, `vldr s15,[r5]` -> b.w adapter) on a mixer/strip/buffer laid out like
1.7.1 (vtable 080B573C, strips at +0x18 step 0x108, count +0x860, buffer = strip+12).
Checks: without m7core.bin the site does exactly the stock instruction (all core registers, flags, s15 and the buffer
unchanged); with the module and all Track FX off the audio is bit-identical; a +12 dB low shelf on track 2 raises a
60 Hz tone by ~12 dB and leaves the other tracks alone; the adapter restores every register; the meter is published.
Hardware decides the sound and the CPU cost (SDRAM code). GPL-3.0-or-later."""
import os,sys,struct,unittest,tempfile,math
import numpy as np
from pathlib import Path
from unicorn import *
from unicorn.arm_const import *
H=Path(__file__).resolve().parent;sys.path.insert(0,str(H));sys.path.insert(0,str(H/'m7core'))
import m7core171 as M,build_m7core as BM,modules
TREE=os.environ.get('TREE171','work/p171/tree')
STOCK=Path(os.environ.get('STOCK171','fw171/bento1.bin')).read_bytes();B=0x08040000
IMG=bytes(M.apply(STOCK,M.writes(STOCK,heap=True)));_,SYM=M.build_resident(STOCK)
TMP=Path(tempfile.mkdtemp(prefix='m7tf2_'));(TMP/'img.bin').write_bytes(IMG)
src,inc,defs=modules.resolve(['filters','tf2'],TREE)
MOD=TMP/'m7core.bin';R=BM.build(TMP/'img.bin',MOD,src,None,True,inc,defs);MODB=MOD.read_bytes()
RET=0x20030000;SITE=0x080a66f0;BACK=0x080a66f4;MIXVT=0x080b573c
MAIL=0x24041440;META=0x240416c0
DEFAULT=[0,120,0,1000,0,100,6000,0,0,-18,3,10,120,1,0,100,4,1]
class Dev:
 MIX=0x24060000;L=0x24064000;Rr=0x24066000
 def __init__(s,module=True):
  u=s.u=Uc(UC_ARCH_ARM,UC_MODE_THUMB);u.ctl_set_cpu_model(UC_CPU_ARM_MAX)
  u.reg_write(UC_ARM_REG_C1_C0_2,0xf<<20);u.reg_write(UC_ARM_REG_FPEXC,0x40000000)
  u.mem_map(0,0x10000);u.mem_map(0x08000000,0x200000);u.mem_write(B,IMG)
  for a,n in ((0x20000000,0x40000),(0x24000000,0x80000),(0xc1000000,0x100000),(0xe0000000,0x100000)):u.mem_map(a,n)
  u.mem_write(RET,b'\x00\xbf'*8);u.mem_write(0xe000ed14,struct.pack('<I',1<<16))
  s.call(M.MPU_SETUP)
  if module:
   u.mem_write(0xc1000000,MODB);u.mem_write(0x2404a700,struct.pack('<4I',0x4c44374d,1,0xc1000000,len(MODB)));s.call(SYM['m7c_poll'])
   assert s.r(0x2404a724)==2,('module not loaded',s.r(0x2404a724),s.r(0x2404a728))
  s.w(s.MIX,MIXVT);s.w(s.MIX+0x860,8);s.serial=0
 def w(s,a,v):s.u.mem_write(a,struct.pack('<I',v&0xffffffff))
 def r(s,a):return struct.unpack('<I',s.u.mem_read(a,4))[0]
 def call(s,fn,*args):
  for i,v in enumerate(args):s.u.reg_write(UC_ARM_REG_R0+i,v)
  s.u.reg_write(UC_ARM_REG_SP,0x2003f000);s.u.reg_write(UC_ARM_REG_LR,RET|1);s.u.emu_start(fn|1,RET,count=20_000_000)
 def mail(s,vals,meter=8):
  s.serial+=2;b=struct.pack('<10I',0x324d5846,s.serial,*[0x100+t for t in range(8)])
  b+=b''.join(struct.pack('<18i',*v) for v in vals)+struct.pack('<I',meter);s.u.mem_write(MAIL,b)
 def site(s,track,x,regs=None):
  """execute the patched stock instruction at 080A66F0 for one strip and block; returns (out, registers after)"""
  strip=s.MIX+0x18+track*0x108;buf=strip+12;n=len(x)
  s.u.mem_write(strip,struct.pack('<f',0.75))
  s.w(buf,n);s.w(buf+4,n);s.w(buf+8,s.L);s.w(buf+12,0);s.u.mem_write(buf+16,bytes([0,0,0,0]))
  s.u.mem_write(s.L,np.asarray(x,dtype='<f4').tobytes())
  base={UC_ARM_REG_R0:0x1000,UC_ARM_REG_R1:0x1111,UC_ARM_REG_R2:0x2222,UC_ARM_REG_R3:0x3333,UC_ARM_REG_R4:buf,UC_ARM_REG_R5:strip,
        UC_ARM_REG_R6:0x6666,UC_ARM_REG_R7:0x7777,UC_ARM_REG_R8:0x8888,UC_ARM_REG_R9:s.MIX,UC_ARM_REG_R10:track,UC_ARM_REG_R11:0xbbbb,
        UC_ARM_REG_R12:0xcccc,UC_ARM_REG_LR:0x0809ffff,UC_ARM_REG_SP:0x2003e000}
  for k,v in base.items():s.u.reg_write(k,v)
  for i in range(8):s.u.reg_write(UC_ARM_REG_D0+i,0x1111111100000000*(i+1)&0xffffffffffffffff)
  s.u.reg_write(UC_ARM_REG_CPSR,(s.u.reg_read(UC_ARM_REG_CPSR)&0x0fffffff)|0x60000000)
  s.u.emu_start(SITE|1,BACK,count=50_000_000)
  regs={k:s.u.reg_read(k) for k in base};regs['d']=[s.u.reg_read(UC_ARM_REG_D0+i) for i in range(8)]
  regs['nzcv']=s.u.reg_read(UC_ARM_REG_CPSR)>>28;regs['s15']=struct.unpack('<f',struct.pack('<I',s.u.reg_read(UC_ARM_REG_S15)))[0]
  regs['pc']=s.u.reg_read(UC_ARM_REG_PC)
  out=np.frombuffer(bytes(s.u.mem_read(s.L,4*n)),dtype='<f4').copy();return out,regs,base
def tone(f,n,a=0.1):return (a*np.sin(2*np.pi*f*np.arange(n)/48000.0)).astype(np.float32)
def rms(x):return float(np.sqrt(np.mean(np.square(x.astype(np.float64)))))
class T(unittest.TestCase):
 def check_regs(s,regs,base):
  for k,v in base.items():s.assertEqual(regs[k],v,'register %d restored'%k)
  s.assertEqual(regs['nzcv'],6,'flags restored');s.assertEqual(regs['pc'],BACK)
  s.assertAlmostEqual(regs['s15'],0.75,'the replayed vldr s15,[r5]')
 def test_no_module(s):
  d=Dev(module=False);x=tone(60,128);out,regs,base=d.site(2,x);s.check_regs(regs,base)
  s.assertTrue(np.array_equal(out,x),'stock: buffer untouched');s.assertEqual(d.r(META),0,'no metadata written')
  s.assertEqual([r['d'] for r in [regs]][0][0],0x1111111100000000,'d0 restored')
 def test_header(s):
  idx,_=M.hook_table();h=struct.unpack_from('<16I',MODB)
  s.assertEqual(h[8],len(idx));s.assertTrue(all(x&1 for x in h[13:13+len(idx)]),'all three hooks filled (filters + tf2)')
  d=Dev();s.assertEqual(d.r(0x2404a740+4*idx['tf2']),h[13+idx['tf2']],'T[tf2] -> fx_audio')
 def test_off_bitexact(s):
  d=Dev();d.mail([DEFAULT]*8)
  for blk in range(4):
   x=tone(60,128)*(1+blk);out,regs,base=d.site(2,x);s.check_regs(regs,base);s.assertTrue(np.array_equal(out,x),'all Track FX off: bit-identical')
  s.assertEqual(d.r(META),0x32415846,'metadata initialised')
 def test_low_shelf(s):
  d=Dev();v=[list(DEFAULT) for _ in range(8)];v[2][0]=1;v[2][2]=120;v[2][1]=200   # EQ on, Low +12.0 dB at 200 Hz
  d.mail(v,meter=2);n=128*40;x=tone(60,n);y=[];o=[]
  for k in range(0,n,128):
   out,regs,base=d.site(2,x[k:k+128]);s.check_regs(regs,base);y.append(out)
   out1,_,_=d.site(1,x[k:k+128]);o.append(out1)
  y=np.concatenate(y);o=np.concatenate(o);tail=slice(n//2,n)
  g=20*math.log10(rms(y[tail])/rms(x[tail]));s.assertTrue(10.5<g<13.5,('low shelf gain dB',g))
  s.assertTrue(np.array_equal(o,x),'track 1 (Track FX off) untouched')
  m=struct.unpack('<3I',d.u.mem_read(META+0x2b4,12));s.assertEqual(m[1]&15,2,'meter published for the requested track')
if __name__=='__main__':
 print('m7core.bin (filters + tf2): %d B + %d B bss'%(R['size'],R['bss']))
 unittest.main(verbosity=2)
