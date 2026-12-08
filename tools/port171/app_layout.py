"""App object layout 1.6.8 -> 1.7.1 from the running emulators (read-only analysis).

Both stock images boot to the same state in their harness (device168 / device171). The App object (every native view,
1.6.8 0x68B6D8 B, 1.7.1 0x75BBC0 B) is dumped from both. Words are normalised (flash pointers -> the 1.7.1 address the
matcher gives for them, RAM/SDRAM pointers -> a token), vtable words become anchors (a 1.6.8 vtable maps to one 1.7.1
vtable; the k-th occurrence pairs with the k-th), and every segment between two consecutive anchor pairs is aligned with
difflib. Result: a piecewise map of App offsets (old -> new) with the anchors that prove it.
usage: app_layout.py OUT.json            library: load(OUT.json) -> f(old_app_offset) -> new offset or None
"""
import sys,os,json,struct,bisect,difflib,collections,pickle
H=os.path.dirname(os.path.abspath(__file__));sys.path.insert(0,H);sys.path.insert(0,os.path.join(H,'..','..','eu4_work','integration','port'))
B=0x08040000
def dump(dev,img,frames=300):
    d=dev(open(img,'rb').read());d.boot(frames)
    import importlib
    size=d.r(d.app-4) if False else None
    return d
def norm(words,m,new):
    out=[]
    for w in words:
        if 0x08040000<=w<0x08200000:
            if new:out.append(('F',w))
            else:
                r=m.map(w&~1);out.append(('F',(r['new']|(w&1)) if r.get('new') and r.get('conf') in ('high','medium','low') else ('?',w)))
        elif 0x20000000<=w<0x38010000 or 0xC0000000<=w<0xC8000000:out.append('P')
        else:out.append(w)
    return out
def main(outp):
    import map168
    import device168 as D8, device171 as D7
    m=map168.load()
    a=D8.Device168(open('fw168/bento1.bin','rb').read());a.boot(300)
    b=D7.Device171(open('fw171/bento1.bin','rb').read());b.boot(300)
    na,nb=0x68b6d8,0x75bbc0
    A=struct.unpack('<%dI'%(na//4),bytes(a.u.mem_read(a.app,na)));Bw=struct.unpack('<%dI'%(nb//4),bytes(b.u.mem_read(b.app,nb)))
    nA=norm(A,m,False);nB=norm(Bw,m,True)
    # anchors: words that are mapped flash pointers into rodata (vtables) present in both
    def vt(x):return isinstance(x,tuple) and x[0]=='F' and isinstance(x[1],int) and 0x08100000<=x[1]<0x08200000 and not x[1]&1
    occA=collections.defaultdict(list);occB=collections.defaultdict(list)
    for i,x in enumerate(nA):
        if vt(x):occA[x[1]].append(i)
    for i,x in enumerate(nB):
        if vt(x):occB[x[1]].append(i)
    pairs=[]
    for k in occA:
        if k in occB and len(occA[k])==len(occB[k]):pairs+=list(zip(occA[k],occB[k]))
    pairs.sort()
    # keep a monotonic chain (longest increasing subsequence on new index)
    import bisect as bs
    tails=[];prev=[None]*len(pairs);idx=[]
    for i,(x,y) in enumerate(pairs):
        j=bs.bisect_left(tails,y)
        if j==len(tails):tails.append(y);idx.append(i)
        else:tails[j]=y;idx[j]=i
        prev[i]=idx[j-1] if j else None
    chain=[];k=idx[-1] if idx else None
    while k is not None:chain.append(pairs[k]);k=prev[k]
    chain.reverse()
    segs=[]   # (old_start_word, old_end_word, new_start_word) equal runs
    bounds=[(0,0)]+chain+[(len(nA),len(nB))]
    for (x0,y0),(x1,y1) in zip(bounds,bounds[1:]):
        if x1-x0==y1-y0 and nA[x0:x1]==nB[y0:y1]:segs.append((x0,x1,y0));continue
        if x1-x0>20000 or y1-y0>20000:
            # large segment: anchors on 4-word windows unique in both halves (not all zero/pointer tokens),
            # a monotonic chain of them, equal-length gaps between anchors keep the anchor delta
            def wins(L,lo,hi):
                c={}
                for i in range(lo,hi-3):
                    w=tuple(L[i:i+4])
                    if all(v==0 or v=='P' for v in w):continue
                    c[w]=-1 if w in c else i
                return c
            wa=wins(nA,x0,x1);wb=wins(nB,y0,y1)
            sub=sorted((i,wb[w]) for w,i in wa.items() if i>=0 and wb.get(w,-1)>=0)
            t2=[];p2=[None]*len(sub);ix=[]
            for i,(x,y) in enumerate(sub):
                j=bs.bisect_left(t2,y)
                if j==len(t2):t2.append(y);ix.append(i)
                else:t2[j]=y;ix[j]=i
                p2[i]=ix[j-1] if j else None
            ch=[];k=ix[-1] if ix else None
            while k is not None:ch.append(sub[k]);k=p2[k]
            ch.reverse()
            bb=[(x0,y0)]+ch+[(x1,y1)]
            for (u0,v0),(u1,v1) in zip(bb,bb[1:]):
                if u1-u0==v1-v0:segs.append((u0,u1,v0))
            continue
        sm=difflib.SequenceMatcher(None,nA[x0:x1],nB[y0:y1],autojunk=False)
        for t,i1,i2,j1,j2 in sm.get_opcodes():
            if t=='equal' or (t=='replace' and i2-i1==j2-j1):segs.append((x0+i1,x0+i2,y0+j1))
    segs.sort()
    # merge runs with the same delta
    merged=[]
    for s,e,ns in segs:
        if merged and merged[-1][1]==s and merged[-1][2]-merged[-1][0]==ns-s:merged[-1][1]=e
        else:merged.append([s,e,ns])
    json.dump(dict(anchors=len(chain),segments=[[4*s,4*e,4*ns-4*s] for s,e,ns in merged]),open(outp,'w'))
    cov=sum(e-s for s,e,_ in merged)*4
    print('anchors',len(chain),'segments',len(merged),'mapped bytes',cov,'of',na)
def load(p):
    S=json.load(open(p))['segments'];starts=[s for s,e,d in S]
    def f(o):
        i=bisect.bisect_right(starts,o)-1
        if i>=0 and o<S[i][1]:return o+S[i][2]
        return None
    return f
if __name__=='__main__':main(sys.argv[1])
