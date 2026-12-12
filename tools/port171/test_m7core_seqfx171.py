"""Package 3: Transpose (R6.6) as an m7core module on 1.7.1 (Unicorn, real patched 1.7.1 M7 code).
  python3 tools/port171/test_m7core_seqfx171.py   (TREE171 = translated tree)
Executes the patched native note-on entry 08061920 and note-off entry 08061E80 up to the end of their replayed prologues
(08061928 / 08061E88) and the tr_press veneer of the resident part. Checks: without m7core.bin r0-r12, flags, sp and the
pushed frame are exactly what the stock prologue gives (pitch unchanged, tr_press veneer returns 0 = native); with the
module and a Transpose block (M4 layout from the module's own sizes) a track with offset +5 plays pitch 60 as 65, the
note-off releases 65, another track and pitch 0 stay untouched, and a keyboard press of the armed track sets the offset.
GPL-3.0-or-later."""
import os,sys,struct,unittest,tempfile
from pathlib import Path
from unicorn import *
from unicorn.arm_const import *
H=Path(__file__).resolve().parent;sys.path.insert(0,str(H));sys.path.insert(0,str(H/'m7core'))
import m7core171 as M,build_m7core as BM,modules
TREE=os.environ.get('TREE171','work/p171/tree')
STOCK=Path(os.environ.get('STOCK171','fw171/bento1.bin')).read_bytes();B=0x08040000
IMG=bytes(M.apply(STOCK,M.writes(STOCK,heap=True)));_,SYM=M.build_resident(STOCK)
TMP=Path(tempfile.mkdtemp(prefix='m7sq_'));(TMP/'img.bin').write_bytes(IMG)
src,inc,defs=modules.resolve(['seqfx'],TREE)
MOD=TMP/'m7core.bin';R=BM.build(TMP/'img.bin',MOD,src,None,True,inc,defs);MODB=MOD.read_bytes()
L=R['symbols']['m7t_seqfx_layout']-0xc1000000;LAY=struct.unpack_from('<12I',MODB,L)
EUB,EUB_RES,ARPB,ARP_MAIL,MAIL_SPARE,TRB,TR_ON,TR_MODE,TR_BASE,TR_OFF,TR_MAP,EUB_SERIAL=LAY
RET=0x20030000;ON=0x08061920;OFF=0x08061e80;SEQ=0x24070000;IDX,_=M.hook_table()
class Dev:
 BANK=0x30000000;ARP=0x30010000;TR=0x30011000
 def __init__(s,module=True,block=True):
  u=s.u=Uc(UC_ARCH_ARM,UC_MODE_THUMB);u.ctl_set_cpu_model(UC_CPU_ARM_MAX)
  u.reg_write(UC_ARM_REG_C1_C0_2,0xf<<20);u.reg_write(UC_ARM_REG_FPEXC,0x40000000)
  u.mem_map(0,0x10000);u.mem_map(0x08000000,0x200000);u.mem_write(B,IMG)
  for a,n in ((0x20000000,0x40000),(0x24000000,0x80000),(0x30000000,0x40000),(0xc1000000,0x100000),(0xe0000000,0x100000)):u.mem_map(a,n)
  u.mem_write(RET,b'\x00\xbf'*8);u.mem_write(0xe000ed14,struct.pack('<I',1<<16))
  s.call(M.MPU_SETUP)
  if module:
   u.mem_write(0xc1000000,MODB);u.mem_write(0x2404a700,struct.pack('<4I',0x4c44374d,1,0xc1000000,len(MODB)));s.call(SYM['m7c_poll'])
   assert s.r(0x2404a724)==2,('not loaded',s.r(0x2404a724),s.r(0x2404a728))
  s.w(SEQ+12,0xab01)
  if block:
   s.u.mem_write(0x24041fc0,struct.pack('<4I',0x324c5545,s.BANK,EUB,0))
   s.w(s.BANK+EUB_SERIAL,2);s.w(s.BANK+EUB_RES+12,s.ARP)
   s.w(s.ARP+ARP_MAIL+MAIL_SPARE+24,s.TR)
   t=struct.pack('<2I',0x31505254,0)+struct.pack('<8I',0xab01,0xab02,0,0,0,0,0,0);s.u.mem_write(s.TR,t)
   s.u.mem_write(s.TR+TR_ON,bytes([1,0,0,0,0,0,0,0]));s.u.mem_write(s.TR+TR_MODE,bytes(8))
   s.u.mem_write(s.TR+TR_BASE,bytes([48,0,0,2,4,5,7,9,11]));s.u.mem_write(s.TR+TR_OFF,bytes([5,7,0,0,0,0,0,0]))
 def w(s,a,v):s.u.mem_write(a,struct.pack('<I',v&0xffffffff))
 def r(s,a):return struct.unpack('<I',s.u.mem_read(a,4))[0]
 def call(s,fn,*args):
  for i,v in enumerate(args):s.u.reg_write(UC_ARM_REG_R0+i,v)
  s.u.reg_write(UC_ARM_REG_SP,0x2003f000);s.u.reg_write(UC_ARM_REG_LR,RET|1);s.u.emu_start(fn|1,RET,count=5_000_000)
  return s.u.reg_read(UC_ARM_REG_R0)
 def entry(s,at,end,pitch,img=None):
  regs={UC_ARM_REG_R0+i:0x1000+i for i in range(13)};regs[UC_ARM_REG_R0]=SEQ;regs[UC_ARM_REG_R1]=pitch
  regs[UC_ARM_REG_LR]=0x0809ab01;regs[UC_ARM_REG_SP]=0x2003e000
  for k,v in regs.items():s.u.reg_write(k,v)
  s.u.reg_write(UC_ARM_REG_CPSR,(s.u.reg_read(UC_ARM_REG_CPSR)&0x0fffffff)|0x90000000)
  s.u.emu_start(at|1,end,count=5_000_000)
  out={k:s.u.reg_read(k) for k in regs};sp=out[UC_ARM_REG_SP]
  return out,bytes(s.u.mem_read(sp,0x40)),s.u.reg_read(UC_ARM_REG_CPSR)>>28
def stock_entry(at,end,pitch):
 u=Uc(UC_ARCH_ARM,UC_MODE_THUMB);u.ctl_set_cpu_model(UC_CPU_ARM_MAX);u.mem_map(0x08000000,0x200000);u.mem_write(B,STOCK)
 u.mem_map(0x20000000,0x40000);u.mem_map(0x24000000,0x80000)
 regs={UC_ARM_REG_R0+i:0x1000+i for i in range(13)};regs[UC_ARM_REG_R0]=SEQ;regs[UC_ARM_REG_R1]=pitch
 regs[UC_ARM_REG_LR]=0x0809ab01;regs[UC_ARM_REG_SP]=0x2003e000
 for k,v in regs.items():u.reg_write(k,v)
 u.reg_write(UC_ARM_REG_CPSR,(u.reg_read(UC_ARM_REG_CPSR)&0x0fffffff)|0x90000000)
 u.emu_start(at|1,end,count=1000);out={k:u.reg_read(k) for k in regs};sp=out[UC_ARM_REG_SP]
 return out,bytes(u.mem_read(sp,0x40)),u.reg_read(UC_ARM_REG_CPSR)>>28
class T(unittest.TestCase):
 def test_stock_without_module(s):
  for at,end in ((ON,ON+8),(OFF,OFF+8)):
   for blk in (False,True):
    d=Dev(module=False,block=blk);got=d.entry(at,end,60);exp=stock_entry(at,end,60)
    s.assertEqual(got,exp,'prologue result exactly stock (%x, block %s)'%(at,blk))
  d=Dev(module=False);s.assertEqual(d.call(SYM['m7c_s_tr_press'],0,0x24071000,0,0),0,'tr_press default 0 = native post')
 def test_transpose(s):
  d=Dev()
  out,frame,f=d.entry(ON,ON+8,60);s.assertEqual(out[UC_ARM_REG_R1],65,'track 1 offset +5: 60 plays 65')
  exp=stock_entry(ON,ON+8,65);s.assertEqual((out,frame,f),exp,'everything else as the stock prologue with pitch 65')
  out,_,_=d.entry(OFF,OFF+8,60);s.assertEqual(out[UC_ARM_REG_R1],65,'note-off releases the sounding pitch')
  out,_,_=d.entry(OFF,OFF+8,60);s.assertEqual(out[UC_ARM_REG_R1],60,'map entry used once')
  d.w(SEQ+12,0xab02);out,_,_=d.entry(ON,ON+8,60);s.assertEqual(out[UC_ARM_REG_R1],60,'track 2 Transpose off: unchanged')
  d.w(SEQ+12,0xab01);out,_,_=d.entry(ON,ON+8,0);s.assertEqual(out[UC_ARM_REG_R1],0,'pitch 0 untouched')
 def test_press(s):
  d=Dev();d.w(Dev.TR+4,1);rec=0x24071000;d.u.mem_write(rec,struct.pack('<4I',0,0,0,55))
  s.assertEqual(d.call(SYM['m7c_s_tr_press'],0,rec,3,0),1,'armed track: press kept');s.assertEqual(d.u.mem_read(Dev.TR+TR_OFF,1)[0],7,'offset 55-48')
  out,_,_=d.entry(ON,ON+8,60);s.assertEqual(out[UC_ARM_REG_R1],67)
  s.assertEqual(d.call(SYM['m7c_s_tr_release'],0,rec,0),1,'its release swallowed')
if __name__=='__main__':
 print('m7core.bin (seqfx): %d B + %d B bss'%(R['size'],R['bss']))
 unittest.main(verbosity=2)
