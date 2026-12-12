"""New/changed ranges of 1.7.1 vs 1.6.8 (bytes of 1.7.1 not covered by a relocation-masked equal block)."""
import sys,pickle;sys.path.insert(0,'.')
import map168
B=0x08040000
def ranges(minlen=1):
    m=map168.load();n=len(m.new)
    cov=bytearray(n)
    for b in m.blocks:
        if b.e-b.s<24:continue
        cov[b.s+b.d:b.e+b.d]=b'\1'*(b.e-b.s)
    out=[];i=0
    while i<n:
        if not cov[i]:
            j=i
            while j<n and not cov[j]:j+=1
            out.append((B+i,B+j));i=j
        else:i+=1
    return m,out
if __name__=='__main__':
    m,r=ranges()
    nb=m.new
    def zero(a,b):return nb[a-B:b-B].count(0)==b-a
    for name,lo,hi in (('M7',0x08040000,0x080E0000),('disk',0x080E0000,0x08100000),('M4',0x08100000,0x08200000)):
        rr=[(a,b) for a,b in r if lo<=a<hi and not zero(a,b)]
        print(name,'uncovered nonzero bytes',sum(b-a for a,b in rr),'in',len(rr),'ranges; >=1KB:',sum(1 for a,b in rr if b-a>=1024))
    pickle.dump(r,open('/tmp/newcov.pickle','wb'))
