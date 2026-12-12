"""p171 session 10: find MORE unreachable stock M4 code/strings in the (plugin-)cut 1.7.1 image, beyond the 23.2 KB of
deadproof171 (read-only analysis, writes JSON only). Maintainer decision 6 Dec: room for the resident chord progression editor.

Method = deadproof171 generalised to the whole M4 application (greatest fixpoint, conservative):
- nodes: every M4 function start of stock 1.7.1 (BL targets with a prologue, Thumb code pointers with a prologue,
  fwmatch starts, the plugin-block starts of deadproof171) in 08100000..08197994 (M4 code), extent = next start; plus
  every vtable-like run of code pointers (object range = run start - 8 .. run end; constructors store vt+8);
- references: deadproof171.refs() over the CUT image + movw/movt pairs (absolute addresses built in registers) +
  every aligned word of the whole image (data tables, literal pools, init_array, vector table);
- all nodes start dead; a node becomes live when a reference lands inside it from a byte outside every dead node
  (M7 code never counts as a source for M4 code). Fixpoint.
- safety filters for a node to be REPORTED dead (otherwise it is forced live and the fixpoint repeats):
  * it starts with a real prologue (push {..,lr} / stmdb sp!,{..,lr}) - a false start inside a live function would
    otherwise make the live function's tail "dead";
  * the code just before it ends in a return / tail branch (bx lr, pop {..,pc}, b.w, ldr pc / ldmia ..pc), possibly
    followed by a literal pool / nop padding: no fall-through from a live predecessor;
  * no branch of any kind (B<c>, CBZ, B) from outside lands inside it (already a reference above).
- strings: a NUL-terminated printable string in M4 .rodata (08197994..stock end) whose every reference (aligned word,
  literal) comes from dead code is dead; reported as runs of such strings (each preceded by a NUL), never other data.
The result must still be confirmed by an emulator sweep with execution hooks on every range (check_dead171.py) and
re-checked on the final image (build171 --dead-extra).
usage: deadall171.py STOCK171 CUT_IMAGE OUT.json [--min 128]"""
import sys,os,json,struct,bisect,re,collections
H=os.path.dirname(os.path.abspath(__file__));sys.path.insert(0,H);sys.path.insert(0,os.path.join(H,'..','port'))
import fwmatch,deadproof171
from capstone import Cs,CS_ARCH_ARM,CS_MODE_THUMB
B=0x08040000
M4CODE=(0x08100000,0x08197994)
M7CODE=(0x08040000,0x080adfbc)
SIDES=[M7CODE,M4CODE]
RODATA=[(0x080adfbc,0x080d82d0),(0x08197994,None)]   # M7 / M4 constants (M4: up to stock end)
# M7 (session 10): the plugin host poll 08083560 calls the ELF loader 08083CE0 only when the request serial shared+7BC0
# changed; its only writer (M4 0817CF36) is proven dead (deadproof171). The cut replaces that one call with 'load
# failed' (r0 = 0, the stock path of a rejected ELF) -> the loader, the ELF validator and its import table become
# statically dead. Applied here to the analysed image; build171 writes it (hash-guarded) as plugin cut item 11.
M7_LOADER_CALL=(0x0808365C,bytes.fromhex('00f040fb'),bytes.fromhex('002000bf'))
# data objects that are not code-pointer runs: the ELF validator's import table (pairs code, name; head word = name)
DATA_NODES=[(0x080af63c,0x080af720)]
side=lambda a:0 if a<0x08100000 else 1
incode=lambda a:any(lo<=a<hi for lo,hi in SIDES)
def prologue(img,a):
    o=a-B
    if o<0 or o+4>len(img):return False
    h=struct.unpack_from('<H',img,o)[0]
    if h&0xFF00==0xB500:return True                 # push {..,lr}
    if h==0xE92D and struct.unpack_from('<H',img,o+2)[0]&0x4000:return True   # stmdb sp!,{..,lr}
    return False
_md=Cs(CS_ARCH_ARM,CS_MODE_THUMB)
def ends_cleanly(img,a,prev):
    """The code of the function before a (starting at prev) ends with a non-fall-through instruction before a
    (decoded from prev; trailing nop/zero padding and a literal pool after the last such instruction are allowed)."""
    seg=img[prev-B:a-B];last=None;lastend=prev
    for i in _md.disasm(seg,prev):
        last=i;lastend=i.address+i.size
    # walk decoded instructions; remember the end of the last terminator; after it only pool/padding may follow
    term_end=None
    for i in _md.disasm(seg,prev):
        mn,op=i.mnemonic,i.op_str
        t=(mn in('bx',) and op=='lr') or (mn.startswith('pop') and 'pc' in op) or (mn in('b','b.w') and '#' in op) \
          or (mn.startswith('ldr') and op.startswith('pc,')) or (mn.startswith('ldm') and 'pc' in op) or (mn=='bx')
        if t:term_end=i.address+i.size
    if term_end is None:return False
    tail=img[term_end-B:a-B]
    # a literal pool / padding cannot contain a valid continuing instruction stream we could prove; accept when the
    # rest is <= 64 bytes (pools of small functions) or all zero / nop
    if all(x==0 for x in tail) or tail.replace(b'\x00\xbf',b'')==b'':return True
    return len(tail)<=0x80
def movw_movt(img,lo,hi):
    """target -> sources for movw rX,#a; movt rX,#b pairs (within 8 instructions, same register)."""
    R=collections.defaultdict(set);md=Cs(CS_ARCH_ARM,CS_MODE_THUMB);md.skipdata=True
    pend={}
    for i in md.disasm(img[lo-B:hi-B],lo):
        m=re.match(r'(r\d+|sb|sl|fp|ip|lr), #(0x[0-9a-f]+|\d+)$',i.op_str)
        if i.mnemonic in('movw','mov.w','mov') and m and i.size==4:pend[m.group(1)]=(int(m.group(2),0),i.address)
        elif i.mnemonic=='movt' and m and m.group(1) in pend:
            v,src=pend.pop(m.group(1));t=(int(m.group(2),0)<<16)|v
            if 0x08000000<=t<0x08200000:R[t&~1].add(src)
    return R
def analyse(stock,img,minsize=128,m7cut=True):
    end=B+len(stock);img=bytearray(img)
    if m7cut:
        a,o,n=M7_LOADER_CALL
        if img[a-B:a-B+4] not in(o,n):raise SystemExit('M7 loader call site changed')
        img[a-B:a-B+4]=n
    img=bytes(img)
    m=fwmatch.Matcher(stock,stock);starts=set(B+x for x in m.fstarts)
    for o in range(0,len(stock)-3,2):
        r=fwmatch.bl_target(stock,o)
        if r and r[0]=='bl' and incode(r[1]):starts.add(r[1])
    for o in range(0,len(stock)-3,4):
        v=struct.unpack_from('<I',stock,o)[0]
        if v&1 and incode(v&~1):starts.add(v&~1)
    for lo,hi in deadproof171.BLOCKS:starts.add(lo)
    starts.update(deadproof171.SPLIT)
    S=sorted(s for s in starts if incode(s))
    nodes={}
    for k,s in enumerate(S):
        top=next(hi for lo,hi in SIDES if lo<=s<hi)
        nodes[s]=(s,min(S[k+1],top) if k+1<len(S) else top)
    for lo,hi in DATA_NODES:nodes[('d',lo)]=(lo,hi)
    # vtable-like runs outside code
    o=0
    while o<len(img)-3:
        run=o
        while run<len(img)-3:
            v=struct.unpack_from('<I',img,run)[0]
            if v&1 and incode(v&~1):run+=4
            else:break
        if run-o>=8 and not incode(B+o):nodes[('vt',B+o)]=(B+o-8,B+run);o=run
        else:o+=4
    # strings (nodes too: a string is dead when only dead code points at it)
    strs={}
    allst=set(S)|set(deadproof171.BLOCKS[i][0] for i in range(len(deadproof171.BLOCKS)))
    for o in range(0,len(stock)-3,2):
        r=fwmatch.bl_target(stock,o)
        if r and r[0]=='bl' and B<=r[1]<end:allst.add(r[1])
    R=deadproof171.refs(img,allst,end)
    for lo,hi in deadproof171.CODE:
        for t,ss in movw_movt(img,lo,hi).items():R[t]|=ss
    Rs=deadproof171.refs(stock,allst,end)          # string nodes: targets of the STOCK image (the cut zeroed some users)
    inrod=lambda t:any(lo<=t<(hi or end) for lo,hi in RODATA)
    for t in list(Rs):
        if inrod(t) and img[t-B-1]==0:
            e=t
            while e<end and 0x20<=img[e-B]<0x7f:e+=1
            if e-t>=2 and e<end and img[e-B]==0:strs[('s',t)]=(t,e+1)
    nodes.update(strs)
    tg=sorted(R);rng=sorted((v[0],v[1],k) for k,v in nodes.items() if not isinstance(k,tuple) or k[0]!='s')
    rs=[x[0] for x in rng]
    def owner(a):
        i=bisect.bisect_right(rs,a)-1
        while i>=0:
            lo,hi,k=rng[i]
            if lo<=a<hi:return k
            if a-lo>0x4000:break
            i-=1
        return None
    forced=set()
    def fixpoint():
        dead=set(k for k in nodes if k not in forced);why={};changed=True
        so={}
        while changed:
            changed=False
            for k in list(dead):
                lo,hi=nodes[k];i=bisect.bisect_left(tg,lo)
                while i<len(tg) and tg[i]<hi:
                    for src in R[tg[i]]:
                        if lo<=src<hi:continue
                        if any(cl<=src<ch for cl,ch,_ in deadproof171.DEAD_CASES):continue
                        if incode(src) and side(src)!=side(lo):continue   # the M7 never runs M4 code and vice versa
                        if src not in so:so[src]=owner(src)
                        ow=so[src]
                        if ow is None or ow not in dead:dead.discard(k);why[k]='%08x <- %08x'%(tg[i],src);changed=True;break
                    if k not in dead:break
                    i+=1
        return dead,why
    Si={x:i for i,x in enumerate(S)}
    def head_ok(lo):
        """first node of a dead run: a real function entry (prologue; M7: or 32-byte aligned after padding - the M7
        compiler aligns every function to 32 bytes) and no fall-through from the live code before it"""
        i=Si[lo]
        if not(prologue(stock,lo) or (lo<0x08100000 and lo&0x1F==0)):return False
        return i==0 or ends_cleanly(stock,lo,S[i-1])
    for rnd in range(40):
        dead,why=fixpoint();bad=[]
        for k in dead:
            if isinstance(k,tuple):continue
            lo,hi=nodes[k];i=Si[lo]
            if i>0 and S[i-1] in dead and nodes[S[i-1]][1]==lo:continue      # inside a dead run
            if not head_ok(lo):bad.append(k)
        if not bad:break
        forced.update(bad)
    fn=sorted(nodes[k] for k in dead if not isinstance(k,tuple))
    merged=[]
    for lo,hi in fn:
        if merged and merged[-1][1]==lo:merged[-1][1]=hi
        else:merged.append([lo,hi])
    sd=sorted(nodes[k] for k in dead if isinstance(k,tuple) and k[0] in('s','d'))
    smerged=[]
    for lo,hi in sd:
        hi=(hi+3)&~3 if all(x==0 for x in img[hi-B:((hi+3)&~3)-B]) else hi
        if smerged and smerged[-1][1]>=lo-3 and all(x==0 for x in img[smerged[-1][1]-B:lo-B]):smerged[-1][1]=hi
        else:smerged.append([lo,hi])
    old=set()
    try:
        P=json.load(open(os.path.join(H,'..','..','docs','port-1.7.1','evidence','plugin_cut_proof.json')))['ranges']
        old=[(int(a,16),int(b,16)) for a,b,_ in P]
    except Exception:old=[]
    def new_part(lo,hi):
        """subtract the deadproof171 ranges (already reclaimed)"""
        out=[[lo,hi]]
        for a,b in old:
            nx=[]
            for x,y in out:
                if b<=x or a>=y:nx.append([x,y]);continue
                if x<a:nx.append([x,a])
                if b<y:nx.append([b,y])
            out=nx
        return out
    code=[r for lo,hi in merged for r in new_part(lo,hi)]
    res=dict(code=[['%08x'%l,'%08x'%h,h-l] for l,h in code if h-l>=minsize],
             strings=[['%08x'%l,'%08x'%h,h-l] for l,h in smerged if h-l>=minsize],
             forced_live=['%08x'%k for k in sorted(forced)],
             dead_objects=[['%08x'%nodes[k][0],'%08x'%nodes[k][1]] for k in sorted(dead,key=str) if isinstance(k,tuple) and k[0] in('vt','d')],
             all_code=[['%08x'%l,'%08x'%h,h-l] for l,h in merged])
    res['code_bytes']=sum(x[2] for x in res['code']);res['string_bytes']=sum(x[2] for x in res['strings'])
    return res,nodes,dead,why
def differential(stock,img,minsize=128):
    """only what the cuts made dead: dead in the cut image AND reachable in stock 1.7.1 (code that stock itself never
    references is NOT claimed - the static view of such code may miss a computed reference)"""
    res,nodes,dead,why=analyse(stock,img,minsize)
    r0,n0,d0,w0=analyse(stock,stock,minsize,m7cut=False)
    def sub(rs,deadset,nd):
        st=sorted(nd[k] for k in deadset if (not isinstance(k,tuple)) or k[0] in('s','d'))
        out=[]
        for l,h,_ in rs:
            l=int(l,16);h=int(h,16);cur=[[l,h]]
            for a,b in st:
                if b<=l or a>=h:continue
                nx=[]
                for x,y in cur:
                    if b<=x or a>=y:nx.append([x,y]);continue
                    if x<a:nx.append([x,a])
                    if b<y:nx.append([b,y])
                cur=nx
            out+=[[x,y] for x,y in cur if y-x>=minsize]
        return [['%08x'%x,'%08x'%y,y-x] for x,y in out]
    res['stock_dead_not_claimed']=dict(code=res['code'],strings=res['strings'])
    res['code']=sub(res['code'],d0,n0);res['strings']=sub(res['strings'],d0,n0)
    res['code_bytes']=sum(x[2] for x in res['code']);res['string_bytes']=sum(x[2] for x in res['strings'])
    return res
def main():
    stock=open(sys.argv[1],'rb').read();img=open(sys.argv[2],'rb').read()
    mn=int(sys.argv[sys.argv.index('--min')+1]) if '--min' in sys.argv else 128
    res=differential(stock,img,mn);json.dump(res,open(sys.argv[3],'w'),indent=1)
    print('new dead code %d B in %d ranges, dead strings %d B in %d runs (>= %d B each); forced live %d'%(res['code_bytes'],len(res['code']),
          res['string_bytes'],len(res['strings']),mn,len(res['forced_live'])))
    for r in res['code']:print(' code',*r)
    for r in res['strings']:print(' str ',*r)
if __name__=='__main__':main()
