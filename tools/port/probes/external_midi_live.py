import struct,sys
from unicorn import *
from unicorn.arm_const import *
R=[UC_ARM_REG_R0,UC_ARM_REG_R1,UC_ARM_REG_R2,UC_ARM_REG_R3]
def mk(img):
  u=Uc(UC_ARCH_ARM,UC_MODE_THUMB);u.ctl_set_cpu_model(UC_CPU_ARM_CORTEX_M7)
  for a,n in [(0x08040000,0x1c0000),(0x20000000,0x40000),(0x24000000,0x80000),(0x30000000,0x40000),(0xc0000000,0x1000000),(0xe000e000,0x2000)]:u.mem_map(a,n)
  u.mem_write(0x08040000,open(img,'rb').read());u.reg_write(UC_ARM_REG_C1_C0_2,0xf<<20);u.reg_write(UC_ARM_REG_FPEXC,0x40000000);return u
def call(u,a,*args):
  for r,v in zip(R,args):u.reg_write(r,v)
  u.reg_write(UC_ARM_REG_SP,0x2003e000);u.reg_write(UC_ARM_REG_LR,0x081ff001)
  u.emu_start(a|1,0x081ff000,count=200000)
def run(img,on,off):
  u=mk(img);SEQ=0xc0000000;CTX=0xc0100000;REC=0x20030000
  u.mem_write(SEQ+0x8000+0x6d1,b'\x01');u.mem_write(SEQ+0x31,b'\x01\x03')
  out=[]
  for fn,t,note,vel,pad in [(on,2,60,100,0),(off,3,60,0,0),(on,2,64,90,3),(off,3,64,0,3)]:
    u.mem_write(REC,struct.pack('<IIIIIHH',t,0,0x55,note,vel,pad,0))
    call(u,fn,SEQ,REC,CTX)
  n=struct.unpack('<I',u.mem_read(CTX+0x7c8+0x600,4))[0]
  for i in range(n):out.append(struct.unpack('<IIIIIHH',u.mem_read(CTX+0x7c8+i*0x18,24)))
  return [(hex(o[0]&255),)+o[1:] for o in out]
for img,on,off in [('fw168/bento1.bin',0x080602a0,0x080603e0),('work/p168_b50/bento1.bin',0x080602a0,0x080603e0),('stock/bento1.bin',0x0805ff00,0x08060040),('work/p168_s50/bento1.bin',0x0805ff00,0x08060040)]:
  print(img);[print(' ',x) for x in run(img,on,off)]
