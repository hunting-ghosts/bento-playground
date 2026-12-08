"""Side-by-side disassembly 1.6.8 vs 1.7.1: sbs.py OLD NEW [n]"""
import sys,struct
from capstone import *
B=0x08040000
o=open('fw168/bento1.bin','rb').read();n=open('fw171/bento1.bin','rb').read()
md=Cs(CS_ARCH_ARM,CS_MODE_THUMB);md.skipdata=True
def dis(img,a,k):
    return ['%08x %-7s %s'%(i.address,i.mnemonic,i.op_str) for i in md.disasm(img[a-B:a-B+k*4],a)][:k]
args=sys.argv[1:];k=int(args[2]) if len(args)>2 else 10
for x,y in zip(dis(o,int(args[0],16),k),dis(n,int(args[1],16),k)):print('%-48s | %s'%(x[:48],y))
