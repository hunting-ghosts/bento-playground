"""Reachability inside plugin blocks of 1.7.1: which bytes become dead if a chosen set of entry points is cut."""
import sys,struct,json,bisect,collections;sys.path.insert(0,'../port')
from fwmatch import bl_target
B=0x08040000;img=open('fw171/bento1.bin','rb').read()
G=json.load(open('work/p171/growth.json'))['functions']
# finer function starts: growth starts + every BL target inside blocks (functions without prologue)
starts=set(int(f['start'],16) for f in G)
BLK=[(0x0804f360,0x08050260),(0x080506a0,0x08050a60),(0x08052ee0,0x080536c0),(0x080834e0,0x08084260),(0x080a1b60,0x080a21a0),(0x080a2300,0x080a2fe0),
     (0x08133d70,0x08133e00),(0x08134434,0x08134a40),(0x08134d08,0x08134dc8),(0x08137ec4,0x08137f28),(0x0814b4ba,0x0814ee30),(0x081507c8,0x08150936),(0x0817c81c,0x08180a44),(0x08195920,0x081959b4)]
inblk=lambda a:any(lo<=a<hi for lo,hi in BLK)
for o in range(0,len(img)-4,2):
    r=bl_target(img,o)
    if r and inblk(r[1]):starts.add(r[1])
for o in range(0,len(img)-4,4):
    v=struct.unpack_from('<I',img,o)[0]
    if v&1 and inblk(v&~1):starts.add(v&~1)
S=sorted(s for s in starts if inblk(s))
def end(s):
    i=S.index(s);hi=[h for lo,h in BLK if lo<=s<h][0]
    return min(S[i+1],hi) if i+1<len(S) else hi
F={s:end(s) for s in S}
# for leading gap of a block before its first start
calls=collections.defaultdict(set)   # caller fn (in blocks) -> callees (in blocks)
ext=collections.defaultdict(list)    # target -> external sites
for o in range(0,len(img)-4,2):
    r=bl_target(img,o)
    if not r or not inblk(r[1]):continue
    a=B+o;t=max(s for s in S if s<=r[1])
    if inblk(a):
        c=max(s for s in S if s<=a);calls[c].add(t)
    else:ext[t].append(('call',a))
for o in range(0,len(img)-4,4):
    v=struct.unpack_from('<I',img,o)[0]
    if v&1 and inblk(v&~1):
        a=B+o;t=max(s for s in S if s<=(v&~1))
        if inblk(a):c=max(s for s in S if s<=a);calls[c].add(t)
        else:ext[t].append(('ptr',a))
def closure(roots):
    seen=set(roots);st=list(roots)
    while st:
        x=st.pop()
        for y in calls[x]:
            if y not in seen:seen.add(y);st.append(y)
    return seen
def report(cut,label):
    live=closure([t for t in ext if t not in cut])
    dead=[s for s in S if s not in live]
    # merge dead into ranges
    rng=[]
    for s in dead:
        e=F[s]
        if rng and rng[-1][1]==s:rng[-1][1]=e
        else:rng.append([s,e])
    tot=sum(e-s for s,e in rng)
    m7=sum(e-s for s,e in rng if s<0x080E0000);m4=tot-m7
    big=[(s,e) for s,e in rng if e-s>=1024]
    print('%s: dead %d B (M7 %d, M4 %d) in %d ranges; >=1KB: %s'%(label,tot,m7,m4,len(rng),', '.join('%08x..%08x %d'%(s,e,e-s) for s,e in big)))
    return rng
if __name__=='__main__':
    print('blocks total',sum(h-l for l,h in BLK),'functions',len(S),'external entries',len(ext))
    for t in sorted(ext):
        live=closure([t]);own=sum(F[s]-s for s in live)
        print('  entry %08x (%d B reach) <- %s'%(t,own,', '.join('%s %08x'%x for x in ext[t][:4])))
    json.dump({'%08x'%t:['%s %08x'%x for x in v] for t,v in ext.items()},open('/tmp/ext_entries.json','w'))
