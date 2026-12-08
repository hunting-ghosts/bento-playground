"""External references into candidate blocks of 1.7.1 (BL/B.W from outside, code/data pointer words anywhere)."""
import sys,struct,json,bisect,collections;sys.path.insert(0,'../port')
from fwmatch import bl_target
B=0x08040000;img=open('fw171/bento1.bin','rb').read()
G=json.load(open('work/p171/growth.json'))['functions']
starts=[int(f['start'],16) for f in G];ends=[int(f['end'],16) for f in G]
def fn(a):
    i=bisect.bisect_right(starts,a)-1;return '%08x'%starts[i] if i>=0 and a<ends[i] else '?'
BLK=[('M7 ELF loader a',0x0804f360,0x08050260),('M7 ELF loader b',0x080506a0,0x08050a60),('M7 ELF symbols/validate',0x08052ee0,0x080536c0),
     ('M7 plugin host/staging',0x080834e0,0x08084260),('M7 arenas',0x080a1b60,0x080a21a0),('M7 FX slots',0x080a2300,0x080a2fe0),
     ('M4 Plugins/Browser/Insert screens',0x0814b4ba,0x0814ee30),('M4 index/load/validator',0x0817c81c,0x08180a44),('M4 misc 08134434',0x08134434,0x08134a40)]
inb=lambda a,lo,hi:lo<=a<hi
for name,lo,hi in BLK:
    calls=collections.defaultdict(list);ptrs=[]
    for o in range(0,len(img)-4,2):
        r=bl_target(img,o)
        if r and inb(r[1],lo,hi) and not inb(B+o,lo,hi):calls[r[1]].append((B+o,r[0]))
    for o in range(0,len(img)-4,4):
        v=struct.unpack_from('<I',img,o)[0]
        if inb(v&~1,lo,hi) and not inb(B+o,lo,hi):ptrs.append((B+o,v))
    print('== %s %08x..%08x (%d B): %d call targets, %d pointer words'%(name,lo,hi,hi-lo,len(calls),len(ptrs)))
    for t,cs in sorted(calls.items()):print('   call %08x <- %s'%(t,', '.join('%08x[%s in %s]'%(a,k,fn(a)) for a,k in cs[:6])))
    for a,v in ptrs[:30]:print('   ptr  %08x = %08x'%(a,v))
