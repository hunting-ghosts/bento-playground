"""Unicorn tests for the M7 bus-fault guard (port/171-m7bus, m7core_res.c m7c_hf / m7c_hf_c / bf_boot, patch 0804AE56).
  python3 tools/port171/test_m7fault171.py      (STOCK171 = stock 1.7.1 bento1.bin)
Runs the real patched stock HardFault entry 0804AE4E.. (from `mov r1,lr`, after the MSP/PSP choice) with a modelled
exception frame, SCB/MPU/DWT, FMC, RCC and SDMMC1 registers. Checks: which faults resume (precise data bus error with
BFAR in SDRAM, instruction bus error with pc in SDRAM, escalated), which go to the stock recorder 0804AE60 unchanged
(registers r0/r1/r2/lr/sp exactly as the stock `bl` would pass them), the streak limit, the diagnostic block (layout,
check word = the M4's), fault-bit clearing, and the boot rotation into the PREV block.
Not covered (needs hardware): real exception return, whether a retry succeeds on the device, real register values.
GPL-3.0-or-later."""
import os,sys,struct,unittest
from pathlib import Path
from unicorn import *
from unicorn.arm_const import *
H=Path(__file__).resolve().parent;sys.path.insert(0,str(H))
import m7core171 as M
STOCK=Path(os.environ.get('STOCK171','fw171/bento1.bin')).read_bytes();B=0x08040000
W=M.writes(STOCK,full=True);IMG=bytes(M.apply(STOCK,W));_,SYM=M.build_resident(STOCK)
BF,PREV=0x2404a900,0x2404a980
HF=SYM['m7c_hf'];RESUME=HF+0x12    # `add sp,#32` (then bx r1)
FRAME=0x2404e000;EXCRET=0xffffffe9
# MPU table as stock 1.7.1 + region 15 (evidence/m7_mpu_171.txt): (base, size exponent n: size 2^(n+1), RASR extras)
REG={6:(0xc0000000,25),7:(0xc0000000,23),8:(0xc4000000,24),15:(0xc1000000,16),4:(0x08000000,19),1:(0x24000000,18)}
def rasr(n):return 1|(n<<1)|(3<<24)
def check(b):
 c=0x5a5aa5a5
 for x in b[2:32]:c=((c<<1|c>>31)&0xffffffff)^x
 return c
class Dev:
 def __init__(s):
  u=s.u=Uc(UC_ARCH_ARM,UC_MODE_THUMB)
  u.mem_map(0x08000000,0x200000);u.mem_write(B,IMG)
  for a,n in ((0x24000000,0x80000),(0xe0000000,0x100000),(0x52000000,0x10000),(0x58024000,0x1000),(0xc1000000,0x10000)):u.mem_map(a,n)
  s.wr=[];s.stop=None
  u.hook_add(UC_HOOK_MEM_WRITE,s._w,begin=0xe0000000,end=0xe00fffff)
  for a in (0x0804ae60,RESUME):u.hook_add(UC_HOOK_CODE,s._end,begin=a,end=a)
  s.set(0x580244d4,(1<<12)|(1<<16))           # RCC AHB3ENR: FMC + SDMMC1 clocks on
  s.set(0x5802444c,0x00010000)
  for a,v in ((0x52004000,0x800030d2),(0x52004140,0x19e8),(0x52004148,0x01116372),(0x52004158,0),(0x52004154,0x5b0),
              (0x52007034,0x0),(0x52007058,0xc6123400),(0xe0001004,1000),(0xe000ed94,5),(0xe000efa8,0x308)):s.set(a,v)
 def set(s,a,v):s.u.mem_write(a,struct.pack('<I',v))
 def get(s,a,n=1):return struct.unpack_from('<%dI'%n,bytes(s.u.mem_read(a,4*n)))
 def _w(s,uc,acc,a,size,v,d):
  s.wr.append((a,v))
  if a==0xe000ed98:   # MPU_RNR -> RBAR / RASR of that region
   base,n=REG.get(v,(0,0));uc.mem_write(0xe000ed9c,struct.pack('<II',base|v,rasr(n) if v in REG else 0))
 def _end(s,uc,a,n,d):s.stop=a;uc.emu_stop()
 def fault(s,cfsr,far=0,pc=0xc10078e8,hfsr=0x40000000,cyc=None):
  u=s.u;s.set(0xe000ed28,cfsr);s.set(0xe000ed2c,hfsr);s.set(0xe000ed38,far);s.set(0xe000ed34,far)
  if cyc is not None:s.set(0xe0001004,cyc)
  u.mem_write(FRAME,struct.pack('<8I',0x11,0x22,0x33,0x44,0x1212,0xc10076e5,pc,0x21000000))
  for i,r in enumerate((UC_ARM_REG_R4,UC_ARM_REG_R5,UC_ARM_REG_R6,UC_ARM_REG_R7,UC_ARM_REG_R8,UC_ARM_REG_R9,UC_ARM_REG_R10,UC_ARM_REG_R11)):
   u.reg_write(r,0x40+i)
  u.reg_write(UC_ARM_REG_SP,FRAME);u.reg_write(UC_ARM_REG_R0,FRAME);u.reg_write(UC_ARM_REG_LR,EXCRET)
  s.wr.clear();s.stop=None
  u.emu_start(0x0804ae4e|1,0,count=200000)
  r=dict(stop=s.stop,sp=u.reg_read(UC_ARM_REG_SP),r0=u.reg_read(UC_ARM_REG_R0),r1=u.reg_read(UC_ARM_REG_R1),
         r2=u.reg_read(UC_ARM_REG_R2),lr=u.reg_read(UC_ARM_REG_LR),
         hi=[u.reg_read(x) for x in (UC_ARM_REG_R4,UC_ARM_REG_R5,UC_ARM_REG_R6,UC_ARM_REG_R7,UC_ARM_REG_R8,UC_ARM_REG_R9,UC_ARM_REG_R10,UC_ARM_REG_R11)])
  return r
 def blk(s,a=BF):return s.get(a,32)
class T(unittest.TestCase):
 def assertStock(s,r):
  s.assertEqual(r['stop'],0x0804ae60,'stock recorder path')
  s.assertEqual((r['r0'],r['r1'],r['r2'],r['lr'],r['sp']),(FRAME,EXCRET,FRAME-32,0x0804ae5b,FRAME-32),'stock arguments unchanged')
  s.assertEqual(r['hi'],[0x40+i for i in range(8)])
 def assertResume(s,r):
  s.assertEqual(r['stop'],RESUME);s.assertEqual(r['r1'],EXCRET)
  s.assertEqual(r['sp']+32,FRAME,'after add sp,#32 the sp is the exception frame -> bx EXC_RETURN unstacks it')
  s.assertEqual(r['hi'],[0x40+i for i in range(8)],'r4..r11 preserved')
 def test_patch_site(s):
  s.assertEqual(IMG[0x0804ae56-B:0x0804ae5a-B],M.asm('bl %#x'%HF,0x0804ae56))
  s.assertEqual(STOCK[0x0804ae56-B:0x0804ae5a-B],M.asm('bl 0x804ae60',0x0804ae56))
  rev=M.revert(IMG,W);s.assertEqual(bytes(rev),STOCK,'revert exact')
 def test_data_sdram_resumes(s):
  d=Dev();r=d.fault(0x8200,0xc7eda5d4);s.assertResume(r)
  b=d.blk();s.assertEqual(b[0],0x4642374d);s.assertEqual(b[1],check(b),'check word (M4 side uses the same)')
  s.assertEqual(b[2:5],(1,1,1|1<<8));s.assertEqual(b[6:9],(0x8200,0xc7eda5d4,0xc10078e8))
  s.assertEqual(b[10:18],(0x8200,0x40000000,0xc7eda5d4,0x308,0xc10078e8,0xc10076e5,0x21000000,EXCRET))
  s.assertEqual(b[21],0,'C6000000..C7FFFFFF: no MPU region (background map, Device)')
  s.assertEqual(b[23:32],(0x800030d2,0x19e8,0x01116372,0,0x5b0,(1<<12)|(1<<16),0x10000,0,0xc6123400))
  w=dict(d.wr);s.assertEqual(w.get(0xe000ed28),0x8200,'CFSR cleared (W1C)');s.assertEqual(w.get(0xe000ed2c),0x40000000,'HFSR.FORCED cleared')
  s.assertEqual(w.get(0xe000efa8),0)
 def test_region_lookup(s):
  d=Dev();d.fault(0x8200,0xc5cc0420);s.assertEqual(d.blk()[21:23],(0x108,rasr(24)),'C5CC0420 in region 8')
  d.fault(0x8200,0xc14f8964,pc=0x08051b84);s.assertEqual(d.blk()[21],0x106,'C14F8964 in region 6')
  d.fault(0x100,0,pc=0xc100dd04);s.assertEqual(d.blk()[21],0x10f,'IBUSERR pc C100DD04 in region 15')
  d.fault(0x8200,0xc0100000);s.assertEqual(d.blk()[21],0x107,'C0100000 in region 7 (over 6)')
 def test_ibuserr_resumes(s):
  d=Dev();r=d.fault(0x100,0,pc=0xc100dd04);s.assertResume(r);s.assertEqual(d.blk()[12],0)
 def test_streak_limit(s):
  d=Dev()
  for i in range(16):s.assertResume(d.fault(0x8200,0xc7eda5d4,cyc=1000+i))
  r=d.fault(0x8200,0xc7eda5d4,cyc=1100);s.assertStock(r)
  b=d.blk();s.assertEqual(b[2:4],(17,16));s.assertEqual(b[4],17|17<<8|1<<16);s.assertEqual(b[1],check(b))
  s.assertNotIn(0xe000ed28,dict(d.wr),'stock path: fault bits left for the recorder')
 def test_streak_resets(s):
  d=Dev()
  for i in range(40):s.assertResume(d.fault(0x8200,0xc7eda5d4,cyc=1000+i*500000))   # > 1 ms apart: never a streak
  for i in range(40):s.assertResume(d.fault(0x8200,0xc7eda5d4+4*(i&1),cyc=1))       # alternating address
  s.assertEqual(d.blk()[4]>>8&255,1)
 def test_not_resumed(s):
  for cfsr,far,pc,hfsr,why in ((0x8200,0xdeadb000,0xc10078e8,0x40000000,'BFAR outside SDRAM'),
                               (0x8200,0xc8000000,0xc10078e8,0x40000000,'BFAR just above 128 MB'),
                               (0x0400,0,0xc10078e8,0x40000000,'imprecise (write lost)'),
                               (0x8600,0xc1000004,0xc10078e8,0x40000000,'precise + imprecise'),
                               (0x8210,0xc7eda5d4,0xc10078e8,0x40000000,'stacking error too'),
                               (0x0082,0xc7eda5d4,0xc10078e8,0x40000000,'MemManage'),
                               (0x01000000,0,0xc10078e8,0x40000000,'UsageFault'),
                               (0x0100,0,0x08051b84,0x40000000,'IBUSERR in flash'),
                               (0x8200,0xc7eda5d4,0xc10078e8,0,'not escalated (FORCED=0)'),
                               (0x8200,0xc7eda5d4,0xc10078e8,0x40000002,'vector table read')):
   d=Dev();r=d.fault(cfsr,far,pc=pc,hfsr=hfsr)
   with s.subTest(why):
    s.assertStock(r);b=d.blk();s.assertEqual((b[2],b[3],b[4]>>16),(1,0,1));s.assertEqual(b[10],cfsr);s.assertEqual(b[1],check(b))
 def test_clocks_off(s):
  d=Dev();d.set(0x580244d4,0);d.fault(0x8200,0xc7eda5d4);b=d.blk()
  s.assertEqual(b[23:28],(0xffffffff,)*5);s.assertEqual(b[30:32],(0xffffffff,)*2)
  s.assertFalse([a for a,v in d.wr if 0x52000000<=a<0x52010000])
 def test_boot_rotation(s):
  d=Dev();d.fault(0x8200,0xc7eda5d4);live=d.blk()
  fn=SYM['bf_boot']&~1;d.u.reg_write(UC_ARM_REG_SP,0x2404ea00);d.u.reg_write(UC_ARM_REG_LR,0x08000001)
  d.u.emu_start(fn|1,0x08000000,count=100000)
  s.assertEqual(d.blk(PREV),live,'previous boot block kept for the M4')
  b=d.blk();s.assertEqual(b[0],0x4642374d);s.assertEqual(b[2:5],(0,0,0));s.assertEqual(b[1],check(b));s.assertNotEqual(b[5],0)
  d.set(PREV,0x6642374d)                      # the M4 logged it
  d.u.emu_start(fn|1,0x08000000,count=100000)  # a boot without faults: PREV untouched
  s.assertEqual(d.get(PREV),(0x6642374d,))
 def test_garbage_block(s):
  d=Dev();d.u.mem_write(BF,b'\x5a'*128);r=d.fault(0x8200,0xc7eda5d4);s.assertResume(r)
  b=d.blk();s.assertEqual(b[2:4],(1,1));s.assertEqual(b[1],check(b))
 def test_ram_free(s):
  for i in range(0,len(STOCK)-3,4):
   v=struct.unpack_from('<I',STOCK,i)[0];s.assertFalse(0x2404a900<=v<0x2404aa00,hex(B+i))
if __name__=='__main__':unittest.main()
