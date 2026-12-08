"""App constructor members: (offset in App, constructor) for 1.6.8 (08164F98) and 1.7.1 (0816C148), paired by mapped ctor."""
import sys,re,json,map168
from capstone import *
B=0x08040000
def members(img,start,length=0x1400):
    md=Cs(CS_ARCH_ARM,CS_MODE_THUMB);regs={};out=[]
    for i in md.disasm(img[start-B:start-B+length],start):
        m=re.match(r'(r\d), r4, #(0x[0-9a-f]+|\d+)$',i.op_str)
        if i.mnemonic in('add.w','addw','add') and m:regs[m.group(1)]=int(m.group(2),0);continue
        m=re.match(r'(r\d), (r\d), #(0x[0-9a-f]+|\d+)$',i.op_str)
        if i.mnemonic in('add.w','addw','add','adds') and m and m.group(2) in regs:regs[m.group(1)]=regs[m.group(2)]+int(m.group(3),0);continue
        m=re.match(r'(r\d), r4$',i.op_str)
        if i.mnemonic=='mov' and m:regs[m.group(1)]=0;continue
        if i.mnemonic=='bl':
            if 'r0' in regs:out.append((regs['r0'],int(i.op_str[1:],16)))
            regs={}
        if i.mnemonic.startswith('pop'):break
    return out
m=map168.load()
a=members(m.old,0x08164f98);b=members(m.new,0x0816c148)
bmap={}
for o,c in b:bmap.setdefault(c,[]).append(o)
res=[]
for o,c in a:
    r=m.map(c);n=r.get('new')
    res.append((o,c,n,bmap.get(n)))
json.dump([[o,'%08x'%c,('%08x'%n) if n else None,v] for o,c,n,v in res],open('work/p171/appmembers.json','w'))
for o,c,n,v in res:print('%08x %08x -> %s %s'%(o,c,('%08x'%n) if n else '-',[hex(x) for x in v] if v else ''))
