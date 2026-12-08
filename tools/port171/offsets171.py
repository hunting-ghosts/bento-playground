"""Struct-offset evidence 1.6.8 -> 1.7.1 (read-only).

For a constant c (a 1.6.8 value) every 1.6.8 instruction that uses c as an immediate (memory offset, add/sub/movw/cmp) is
mapped through the relocation-masked blocks (fwmatch, 1.6.8 -> 1.7.1; any block, the instruction itself must still have
the same mnemonic and operand shape) and the immediate of the 1.7.1 instruction is read. Result: votes {new value: n}.
usage: offsets171.py 0x19d0 0x3ff4 ...   (or --file list.txt)  [--json out.json]
"""
import sys,os,re,json,bisect,collections,pickle
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
import map168
from capstone import Cs,CS_ARCH_ARM,CS_MODE_THUMB
B=0x08040000
CODE168=[(0x08040000,0x080a675c),(0x08100000,0x0818b40c)]
CACHE='/tmp/ins168.pickle'
IMM=re.compile(r'#(-?0x[0-9a-f]+|-?\d+)')
def insns(img):
    if os.path.exists(CACHE):return pickle.load(open(CACHE,'rb'))
    md=Cs(CS_ARCH_ARM,CS_MODE_THUMB);md.skipdata=True;out=[]
    for lo,hi in CODE168:
        for i in md.disasm(img[lo-B:hi-B],lo):
            if i.mnemonic=='.byte':continue
            for m in IMM.findall(i.op_str):
                v=int(m,16) if '0x' in m else int(m)
                if abs(v)>=0x20:out.append((abs(v),i.address,i.size,i.mnemonic,i.op_str))
    pickle.dump(out,open(CACHE,'wb'));return out
REG=re.compile(r'^(r\d+|sb|sl|fp|ip|lr|sp)\b')
def splits(img):
    """(c, address of the add, address of the memory access): add[w] rd,rn,#hi then within 10 instructions [rd,#lo] or add rd2,rd,#lo."""
    f=CACHE+'.split'
    if os.path.exists(f):return pickle.load(open(f,'rb'))
    md=Cs(CS_ARCH_ARM,CS_MODE_THUMB);md.skipdata=True;out=[]
    for lo,hi in CODE168:
        L=[i for i in md.disasm(img[lo-B:hi-B],lo) if i.mnemonic!='.byte']
        for k,i in enumerate(L):
            if i.mnemonic not in ('add.w','addw','add') :continue
            m=re.match(r'(\w+), (\w+), #(0x[0-9a-f]+|\d+)$',i.op_str)
            if not m:continue
            rd=m.group(1);h=int(m.group(3),0)
            if h<0x100:continue
            for j in L[k+1:k+11]:
                mm=re.search(r'\[%s, #(0x[0-9a-f]+|\d+)\]'%rd,j.op_str)
                if mm:out.append((h+int(mm.group(1),0),i.address,j.address,h,int(mm.group(1),0)))
                if j.op_str.startswith(rd+',') and not mm:break
    pickle.dump(out,open(f,'wb'));return out
def shape(op):return IMM.sub('#I',op)
def evidence(consts):
    m=map168.load();old=m.old;new=m.new
    md=Cs(CS_ARCH_ARM,CS_MODE_THUMB)
    idx=collections.defaultdict(list)
    for v,a,sz,mn,op in insns(old):idx[v].append((a,sz,mn,op))
    sidx=collections.defaultdict(list)
    for t in splits(old):sidx[t[0]].append(t)
    res={}
    for c in consts:
        votes=collections.Counter();ex=[]
        for a,sz,mn,op in idx.get(c,[]):
            cands=m.candidates(a-B)
            if not cands:continue
            b=max(cands,key=lambda x:x.e-x.s);na=a+b.d
            ins=list(md.disasm(new[na-B:na-B+4],na))
            if not ins:continue
            j=ins[0]
            if j.mnemonic!=mn or shape(j.op_str)!=shape(op):continue
            nv=[int(x,16) if '0x' in x else int(x) for x in IMM.findall(j.op_str)]
            ov=[int(x,16) if '0x' in x else int(x) for x in IMM.findall(op)]
            for o_,n_ in zip(ov,nv):
                if abs(o_)==c:votes[abs(n_)]+=1;len(ex)<3 and ex.append('%08x %s %s -> %08x %s'%(a,mn,op,na,j.op_str))
        for cc,a1,a2,h,l in sidx.get(c,[]):
            got=[]
            for a in (a1,a2):
                cands=m.candidates(a-B)
                if not cands:break
                b=max(cands,key=lambda x:x.e-x.s);na=a+b.d;ins=list(md.disasm(new[na-B:na-B+4],na))
                if not ins:break
                got.append(ins[0])
            if len(got)<2:continue
            v1=IMM.findall(got[0].op_str);v2=re.search(r'#(0x[0-9a-f]+|\d+)\]',got[1].op_str)
            if v1 and v2:votes[int(v1[-1],0)+int(v2.group(1),0)]+=1;len(ex)<3 and ex.append('split %08x+%08x -> %s / %s'%(a1,a2,got[0].op_str,got[1].op_str))
        res['%#x'%c]=dict(votes={'%#x'%k:v for k,v in votes.most_common()},uses=len(idx.get(c,[])),examples=ex)
    return res
if __name__=='__main__':
    args=sys.argv[1:];out=None
    if '--json' in args:i=args.index('--json');out=args[i+1];del args[i:i+2]
    if args and args[0]=='--file':args=open(args[1]).read().split()
    r=evidence([int(x,16) for x in args])
    for k,v in r.items():print('%-9s uses %4d votes %s'%(k,v['uses'],v['votes']))
    if out:json.dump(r,open(out,'w'),indent=1)
