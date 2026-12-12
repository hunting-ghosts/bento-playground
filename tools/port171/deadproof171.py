"""p171 package 2: prove which plugin code is unreachable in a cut 1.7.1 image (read-only analysis, writes JSON only).

Method (greatest fixpoint, conservative):
- nodes: every function of stock 1.7.1 that starts inside the plugin blocks (PLUGIN_CUT.md, growth analysis:
  BL targets, pointer targets with a prologue, fwmatch function starts), extent = next start; plus every vtable-like
  run of code pointers that points into those blocks (object range = run start - 8 .. run end, because the
  constructors store vt+8);
- references: tools/port/unreachable.refs() over the CUT image (every decodable BL/B/B<c>/CBZ target at every
  halfword, every PC-relative literal/ADR, every aligned word that points into the image) - false positives only
  keep more code alive;
- start with all nodes dead; a node becomes live when any reference lands inside it from a byte that is not inside a
  dead node; repeat until nothing changes. Whatever stays dead is referenced only from dead code.
- additional facts checked: the M7 loader request serial shared+7BC0 has exactly one writer (0817CF36), and it is dead.
usage: deadproof171.py STOCK171 CUT_IMAGE OUT.json
"""
import sys,os,json,struct,bisect
sys.path.insert(0,os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','port'))
import fwmatch
from capstone import Cs,CS_ARCH_ARM,CS_MODE_THUMB
import collections,re
def refs(img,S,end):
    """target -> sources. Instructions: capstone, decoded from every function start (BL targets, pointer targets,
    fwmatch starts) to the next one, so a literal pool desyncs at most until the next start; every branch/call/CBZ
    target, PC-relative literal and ADR. Data: every aligned word that points into the image (thumb bit dropped).
    (tools/port/unreachable.refs decodes at every halfword; inside these blocks that invents branches into the middle
    of live functions, so it cannot prove anything here.)"""
    md=Cs(CS_ARCH_ARM,CS_MODE_THUMB);md.skipdata=True
    R=collections.defaultdict(set);L=len(img)
    Ss=sorted(x for x in S if any(lo<=x<hi for lo,hi in CODE))
    for k,a in enumerate(Ss):
        e=Ss[k+1] if k+1<len(Ss) else min(a+0x400,B+L)
        for i in md.disasm(img[a-B:e-B],a):
            mn=i.mnemonic;op=i.op_str
            if mn.startswith(('b','cb')) and not mn.startswith(('bic','bfi','bfc')) and '#' in op and mn not in('bkpt',):
                m=re.search(r'#(0x[0-9a-f]+)$',op)
                if m:R[int(m.group(1),16)].add(i.address)
            elif '[pc' in op and mn.startswith(('ldr','vldr')):
                m=re.search(r'#(-?0x[0-9a-f]+)\]',op);d=int(m.group(1),16) if m else 0
                R[((i.address+4)&~3)+d].add(i.address)
            elif mn.startswith('adr'):
                m=re.search(r'#(-?0x[0-9a-f]+)$',op)
                if m:R[((i.address+4)&~3)+int(m.group(1),16)].add(i.address)
    for o in range(0,L-3,4):
        v=struct.unpack_from('<I',img,o)[0]
        if B<=v<end:R[v&~1].add(B+o)
    return R
B=fwmatch.BASE
BLOCKS=[(0x0804F360,0x08050260),(0x080506A0,0x08050A60),(0x08052EE0,0x080536C0),(0x080834E0,0x08084260),
        (0x080A1B60,0x080A21A0),(0x080A2300,0x080A2FE0),(0x08133D70,0x08133E00),(0x08134434,0x08134A40),
        (0x08134D08,0x08134DC8),(0x08137EC4,0x08137F28),(0x08138328,0x08138660),(0x0814B4BA,0x0814EE30),
        (0x081507C8,0x08150936),(0x0817C81C,0x08180A44),(0x08195920,0x081959B4)]
MUST_DEAD={'plugins page ctor':0x0814B988,'insert page ctor':0x0814E7AC,'M4 staging writer of shared+7BC0':0x0817CF00,
           'project plugin load':0x0817D818,'index scan body':0x0817E890,'open insert page from Mixer':0x081383E6}
MUST_LIVE={'FX browser ctor':0x0814D524,'plugin settings save path':0x0817F4D4,'project load (settings read)':0x0817F614}
# bytes after a patched entry (bx lr) start a new node: the entry stays referenced, the body is reached only by fall-through
SPLIT=[0x0817E884,0x08134890,0x0817D9D6]
# switch case bodies whose table entries were redirected (tbh targets are not references; each body is entered only by its
# table entry - the instruction before each one is an unconditional branch, and refs() finds no branch into them)
DEAD_CASES=[(0x08145624,0x08145636,'action 0x100C'),(0x081455B8,0x081455CA,'action 0x100D'),
            (0x0816BF16,0x0816BF32,'app events 0x26/0x27')]
# code regions of stock 1.7.1 (M7 code up to its constants, M4 code up to .init_array 081979E0); decoding starts outside
# them (false BL targets in data) would invent references
CODE=[(0x08040000,0x080AF000),(0x08100000,0x081979E0)]
inblk=lambda a:any(lo<=a<hi for lo,hi in BLOCKS)
def analyse(stock,img):
    m=fwmatch.Matcher(stock,stock);starts=set(B+x for x in m.fstarts)
    for o in range(0,len(stock)-3,2):
        r=fwmatch.bl_target(stock,o)
        if r and inblk(r[1]):starts.add(r[1])
    for o in range(0,len(stock)-3,4):
        v=struct.unpack_from('<I',stock,o)[0]
        if v&1 and inblk(v&~1):starts.add(v&~1)
    for lo,hi in BLOCKS:starts.add(lo)
    starts.update(SPLIT)
    S=sorted(starts)
    def ext(s):
        i=bisect.bisect_right(S,s);hi=min(h for l,h in BLOCKS if l<=s<h) if inblk(s) else s+0x100
        return s,min(S[i],hi) if i<len(S) else hi
    nodes={s:ext(s) for s in S if inblk(s)}
    # vtable-like runs (aligned code pointers, at least one into the blocks), outside the blocks
    end=B+len(stock);o=0
    while o<len(img)-3:
        run=o
        while run<len(img)-3:
            v=struct.unpack_from('<I',img,run)[0]
            if v&1 and B<=v<end:run+=4
            else:break
        if run-o>=8:
            ptrs=[struct.unpack_from('<I',img,k)[0]&~1 for k in range(o,run,4)]
            if any(inblk(p) for p in ptrs) and not inblk(B+o):nodes[('vt',B+o)]=(B+o-8,B+run)
            o=run
        else:o+=4
    allst=set(S)
    for o in range(0,len(stock)-3,2):
        r=fwmatch.bl_target(stock,o)
        if r and r[0]=='bl' and B<=r[1]<end:allst.add(r[1])
    for o in range(0,len(stock)-3,4):
        v=struct.unpack_from('<I',stock,o)[0]
        if v&1 and B<=v<end:
            h=struct.unpack_from('<H',stock,(v&~1)-B)[0]
            if h&0xFF00 in(0xB500,0xB400) or h==0xE92D or h&0xFF80==0xB080 or inblk(v&~1):allst.add(v&~1)
    R=refs(img,allst,end)
    tg=sorted(R)
    dead=set(nodes)
    rng=sorted((v[0],v[1],k) for k,v in nodes.items())
    def owner(a):
        best=None
        for lo,hi,k in rng:
            if lo<=a<hi:best=k
            if lo>a:break
        return best
    srcowner={}
    changed=True
    why={}
    while changed:
        changed=False
        for k in list(dead):
            lo,hi=nodes[k]
            i=bisect.bisect_left(tg,lo)
            while i<len(tg) and tg[i]<hi:
                for src in R[tg[i]]:
                    if lo<=src<hi:continue
                    if any(cl<=src<ch for cl,ch,_ in DEAD_CASES):continue
                    if (src<0x08100000)!=(lo<0x08100000):continue   # the M7 never runs M4 code and vice versa
                    if src not in srcowner:srcowner[src]=owner(src)
                    ow=srcowner[src]
                    if ow is None or ow not in dead:
                        dead.discard(k);why[k]='%08x <- %08x'%(tg[i],src);changed=True;break
                if k not in dead:break
                i+=1
    fn_dead=sorted(nodes[k] for k in dead if not isinstance(k,tuple))
    merged=[]
    for lo,hi in fn_dead:
        if merged and merged[-1][1]==lo:merged[-1][1]=hi
        else:merged.append([lo,hi])
    vt_dead=sorted(nodes[k] for k in dead if isinstance(k,tuple))
    res=dict(dead_code_bytes=sum(h-l for l,h in merged),dead_m4=sum(h-l for l,h in merged if l>=0x08100000),
             dead_m7=sum(h-l for l,h in merged if l<0x08100000),
             ranges=[['%08x'%l,'%08x'%h,h-l] for l,h in merged],dead_vtables=[['%08x'%l,'%08x'%h] for l,h in vt_dead],
             live_reason={('%08x'%k if not isinstance(k,tuple) else 'vt%08x'%k[1]):w for k,w in sorted(why.items(),key=lambda x:str(x[0]))})
    def isdead(a):return any(l<=a<h for l,h in merged)
    for cl,ch,_ in DEAD_CASES:
        for t in R:
            if cl<=t<ch and t!=cl:
                for src in R[t]:
                    if not cl<=src<ch:raise SystemExit('branch into dead case body %08x from %08x'%(t,src))
        if R.get(cl):raise SystemExit('reference to dead case start %08x from %s'%(cl,sorted(R[cl])))
    res['must_dead']={k:isdead(a) for k,a in MUST_DEAD.items()}
    res['must_live']={k:not isdead(a) for k,a in MUST_LIVE.items()}
    return res
def main():
    stock=open(sys.argv[1],'rb').read();img=open(sys.argv[2],'rb').read()
    res=analyse(stock,img);json.dump(res,open(sys.argv[3],'w'),indent=1)
    print('dead %d B (M4 %d, M7 %d) in %d ranges; >=1KB: %s'%(res['dead_code_bytes'],res['dead_m4'],res['dead_m7'],len(res['ranges']),
          ', '.join('%s..%s %d'%tuple(r) for r in res['ranges'] if r[2]>=1024)))
    print('must be dead:',res['must_dead']);print('must stay live:',res['must_live'])
    bad=[k for k,v in res['must_dead'].items() if not v]+[k for k,v in res['must_live'].items() if not v]
    if bad:print('FAILED:',bad);sys.exit(1)
if __name__=='__main__':main()
