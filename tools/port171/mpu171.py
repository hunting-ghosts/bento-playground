"""Read-only: run the stock M7 MPU setup (1.7.1: 08050B20, called once from M7 main 080AD1A0) in Unicorn with
HAL_MPU_ConfigRegion 080447C0 stubbed and print every region (number, base, size, XN, C/B/S).
usage: mpu171.py bento1.bin 08050b20"""
import sys,struct
from unicorn import *
from unicorn.arm_const import *
b=open(sys.argv[1],'rb').read();B=0x08040000
u=Uc(UC_ARCH_ARM,UC_MODE_THUMB)
u.mem_map(B,0x200000);u.mem_write(B,b)
u.mem_map(0x20000000,0x100000)
START=int(sys.argv[2],16)
regs=[]
def cfg(uc,addr,size,ud):
  sp=uc.reg_read(UC_ARM_REG_R0);s=bytes(uc.mem_read(sp,16))
  en,num=s[0],s[1];base=struct.unpack_from('<I',s,4)[0];size_=s[8];srd=s[9];tex=s[10];ap=s[11];xn=s[12];sh=s[13];c=s[14];bb=s[15]
  regs.append((num,en,base,2**(size_+1),srd,tex,ap,xn,sh,c,bb))
  uc.reg_write(UC_ARM_REG_PC,uc.reg_read(UC_ARM_REG_LR))
def ret(uc,addr,size,ud):uc.reg_write(UC_ARM_REG_PC,uc.reg_read(UC_ARM_REG_LR))
u.hook_add(UC_HOOK_CODE,cfg,begin=0x080447c0,end=0x080447c0)
for a in (0x08044840,0x0804485c):u.hook_add(UC_HOOK_CODE,ret,begin=a,end=a)
u.reg_write(UC_ARM_REG_SP,0x20080000);u.reg_write(UC_ARM_REG_LR,0x0)
try:u.emu_start(START|1,0,count=2000)
except UcError as e:pass
for r in regs:print('region %d en%d base %08x size %08x srd %02x tex%d ap%d XN%d S%d C%d B%d'%r)
