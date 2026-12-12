"""p171 session 10: evidence for a struct/SHM offset of 1.6.8 in 1.7.1 (read-only). For every M4 instruction of stock
1.6.8 whose immediate offset equals OFF (ldr/str/add/ldrb/ldrh with #OFF, or add.w rX,#OFF-high + #low), map its
function with map168 and print the instruction at the same relative position in 1.7.1 and every immediate there.
usage: immev171.py [--m7] OFF [OFF...]   (--m7: the audio core's code instead of the M4's)"""
import sys,os,re,collections
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
import map168
from capstone import Cs,CS_ARCH_ARM,CS_MODE_THUMB
B=0x08040000
o168=open(map168.S168,'rb').read();o171=open(map168.S171,'rb').read()
md=Cs(CS_ARCH_ARM,CS_MODE_THUMB);md.skipdata=True
M=map168.load()
def dis(img,lo,hi):return list(md.disasm(img[lo-B:hi-B],lo))
def imms(i):return [int(x,16) for x in re.findall(r'#(0x[0-9a-f]+)',i.op_str)]
def combos(ins):
    """effective offsets of 'add rD,rN,#K' (also addw/add.w) followed within 8 instructions by a memory access
    [rD,#k] (or another add) -> K+k; plus plain [rN,#k]."""
    out=[]
    for n,i in enumerate(ins):
        m=re.match(r'(\w+), (\w+), #(0x[0-9a-f]+)$',i.op_str)
        if i.mnemonic.startswith('add') and m:
            d,K=m.group(1),int(m.group(3),16)
            for j in ins[n+1:n+9]:
                mm=re.search(r'\[%s, #(0x[0-9a-f]+)\]'%d,j.op_str)
                if mm:out.append((i.address,K+int(mm.group(1),16)))
                elif re.search(r'\[%s\]'%d,j.op_str):out.append((i.address,K))
                if j.op_str.startswith(d+',') and not j.mnemonic.startswith(('str','cmp','tst')):break
        for mm in re.finditer(r'\[(\w+), #(0x[0-9a-f]+)\]',i.op_str):out.append((i.address,int(mm.group(2),16)))
    return out
def main():
    m7='--m7' in sys.argv;offs=[int(x,16) for x in sys.argv[1:] if not x.startswith('--')]
    global C168;C168=combos(dis(o168,*((0x08040000,0x080a675c) if m7 else (0x08100000,0x0818b40c))))
    for off in offs:
        hi_=off&~0xFFF;lo_=off&0xFFF;votes=collections.Counter();lines=[]
        for a,eff in C168:
            if eff!=off:continue
            new,conf,how=map168.mapf(M,a)
            if not new:lines.append('%08x -> unmapped'%a);continue
            c=combos(dis(o171,new,new+0x30))
            v=sorted(set(e for x,e in c if x==new and abs(e-off)<0x800)) or sorted(set(e for x,e in c if abs(e-off)<0x800))[:3]
            for x in v:votes[x]+=1
            lines.append('%08x -> %08x (%s): %s'%(a,new,conf,' '.join(hex(x) for x in v)))
        print('== +%X: %d sites, 1.7.1 immediates %s'%(off,len(lines),{hex(k):v for k,v in votes.items()}))
        for l in lines[:12]:print('  ',l)
if __name__=='__main__':main()
