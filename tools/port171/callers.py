"""callers.py IMAGE TARGET: list BL/B.W sites to TARGET with 8 instructions before."""
import sys,struct
sys.path.insert(0,'perf1/tools/port')
from fwmatch import bl_target
from capstone import *
B=0x08040000;img=open(sys.argv[1],'rb').read();t=int(sys.argv[2],16);k=int(sys.argv[3]) if len(sys.argv)>3 else 8
md=Cs(CS_ARCH_ARM,CS_MODE_THUMB)
for o in range(0,len(img)-4,2):
    r=bl_target(img,o)
    if r and r[1]==t:
        print('-- %s at %08x'%(r[0],B+o))
        for i in list(md.disasm(img[o-2*k*2:o+4],B+o-2*k*2))[-k-1:]:print('   %08x %-7s %s'%(i.address,i.mnemonic,i.op_str))
