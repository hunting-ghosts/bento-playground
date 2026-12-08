"""Growth of stock 1.7.1 over 1.6.8 by feature (read-only analysis).

Method:
 1. functions of both images: BL/B.W targets and code pointers (odd words) whose target starts with a prologue;
    a function runs to the next start (capped at the code end);
 2. a 1.7.1 function is MATCHED when >= 50 % of its bytes lie in relocation-masked equal blocks (fwmatch, 1.6.8 ->
    1.7.1), else NEW;
 3. seeds: a NEW function that loads a pointer to a 1.7.1-only string is assigned that string's feature (keyword
    table FEATURES); ties: the most specific feature (first in the table wins);
 4. propagation: an unassigned NEW function called ONLY from functions of one feature gets that feature (fixpoint);
    the rest stays 'new, unattributed';
 5. rodata: 1.7.1-only strings by keyword, plus uncovered non-string rodata near them (tables) as 'rodata other'.
Output JSON: per function {start, end, size, side, matched, feature, why, callers}.
"""
import sys,os,re,json,struct,collections,bisect
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)));sys.path.insert(0,os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','port'))
import map168
from fwmatch import bl_target
B=0x08040000
CODE={'168':[(0x08040000,0x080a675c),(0x08100000,0x0818b40c)],'171':[(0x08040000,0x080adfbc),(0x08100000,0x08197994)]}
RO={'168':[(0x080a67a8,0x080cfa8c),(0x0818b468,0x081b6d30)],'171':[(0x080ae00c,0x080d8104),(0x081979f8,0x081c5868)]}
# (feature, regex on 1.7.1-only strings) - order = priority
FEATURES=[
 ('plugin: ELF loader/validator',r"ELF|relocat|symbol (index|table)|section|-fno-|static constructors|thread-local|alignment %u|imports over|out of code space|RELA|branch out of range|MP_FX|mp_fx|SDK version|param (key|table)|choices table|bad creator|unknown category|state_bytes|buffer_bytes|function pointer outside|id or name|more than 8 plugins|aeabi|^(sinf|cosf|tanf|tanhf|expf|logf|log10f|sqrtf|floorf|ceilf|powf|fmodf|atan2f)$|bad load address|unloaded section|not allowed"),
 ('plugin: index/load/crash (SD, M4)',r"/Plugins|plugin\.elf|index\.xml|loaded\.xml|crashed|pluginindex|pluginset|Plugin (set|purge|unload|index)|the CM7 loaded|didn't answer|^(image|folder|refused|size|code|buffer|contexts|param|label|unit|curve|choice|saved|unchanged)$"),
 ('plugin: Plugins screen + Developer tab',r"Plugin code|Plugin buffers|ECC errors|Crashed the device|plugin crashes|Log \(|Nothing logged|Loading plugins|No plugins|in use|not on the card|^(running|idle|Loaded|Unloaded|Not on card|Not loaded|Memory|Refused.*|Name|Used by|Status|Plugin|Code|Peak|Other|Developer|Plugins)$|%u.%u%%|off: too|KB of"),
 ('plugin: FX browser',r"FX Browser|Category|^Effect$|No creator|code space for|current$|No effects in|built in|%s %u\.%u\.%u|Amp/Cabinet|Delay & Loop|%\.10s-%s"),
 ('plugin: Track FX insert screen (Mixer)',r"No track here|No insert plugin|more params than fit|Per-pad FX sends|Track FX|Track Plugins|Change FX|trackinsert|plugtrack|^Insert$|insertalgo|insertbypass|Insert Plugin|insertplugin"),
 ('plugin: DJ FX screen (X/Y)',r"X/Y FX|X/Y Grid|[AB]: Hold|FX [AB]$|Live [AB]$|LiveA|LiveB|fxlive"),
 ('plugin: host in audio core (slots, arenas, staging)',r"fxPlugin|fxInsertArena|FXSlot|pluginStaging|too many plugins|duplicate plugin id|plugin %u|not loaded|file empty or too large|A plugin|Turned off|didn't load|Select it again"),
 ('plugin: registry/project (Param 1..32, Creator, fxplugin)',r"plugp\d+|^Param \d+$|^Creator$|fxplugin|FXPL"),
 ('USB audio host (UAC class driver)',r"UAC|AC (header|input|output|feature|clock|subtype)|AS (general|format|subtype)|MIDI subtype|CS endpoint|IAD|interfaces %d|rate %lu|implicit-fb|^(async|adaptive|sync|bulk|ctrl|reserved|high|full|in rate|out rate|unmute|volume)$|  UAC|desc type|config %d bytes|bad descriptor|ep %02x|rate control"),
 ('USB-H/USB-D inputs (routing)',r"^USB[HD]( L)?$"),
]
def strings(img):
    out={}
    for m in re.finditer(rb'[ -~]{2,}\0',img):out[B+m.start()]=m.group(0)[:-1].decode()
    return out
def funcs(img,ver):
    code=CODE[ver];inside=lambda a:any(lo<=a<hi for lo,hi in code)
    st=set()
    def pro(t):
        o=t-B
        if not 0<=o<len(img)-4:return False
        h=struct.unpack_from('<H',img,o)[0]
        return (h&0xFF00) in (0xB500,0xB400) or h==0xE92D or (h&0xFF80)==0xB080 or h&0xFE00==0xB400
    for o in range(0,len(img)-4,2):
        r=bl_target(img,o)
        if r and r[0] in ('bl','b.w') and inside(B+o) and inside(r[1]) and pro(r[1]):st.add(r[1])
    for o in range(0,len(img)-4,4):
        v=struct.unpack_from('<I',img,o)[0]
        if v&1 and inside(v&~1) and pro(v&~1):st.add(v&~1)
    st=sorted(st);out=[]
    for i,s in enumerate(st):
        lim=min(hi for lo,hi in code if lo<=s<hi);e=st[i+1] if i+1<len(st) and st[i+1]<lim else lim
        out.append((s,e))
    return out
def litrefs(img,s,e):
    """words loaded PC-relative (T1/T2 ldr literal) inside [s,e) -> values"""
    vals=[]
    for a in range(s,e-2,2):
        o=a-B;h=struct.unpack_from('<H',img,o)[0];t=None
        if (h&0xF800)==0x4800:t=((a+4)&~3)+(h&0xFF)*4
        elif h==0xF8DF:t=((a+4)&~3)+(struct.unpack_from('<H',img,o+2)[0]&0xFFF)
        if t is not None and 0<=t-B<=len(img)-4:vals.append(struct.unpack_from('<I',img,t-B)[0])
    return vals
def main(out):
    m=map168.load();new=m.new;old=m.old
    cov=bytearray(len(new))
    for b in m.blocks:
        if b.e-b.s>=24:cov[b.s+b.d:b.e+b.d]=b'\1'*(b.e-b.s)
    s_old=set(strings(old).values());S=strings(new);newstr={a:t for a,t in S.items() if t not in s_old and len(t)>=2}
    def feat_of(t):
        for f,rx in FEATURES:
            if re.search(rx,t):return f
        return None
    F=funcs(new,'171');info={}
    starts=[s for s,e in F]
    callers=collections.defaultdict(set);callees=collections.defaultdict(set)
    def fidx(a):
        i=bisect.bisect_right(starts,a)-1;return starts[i] if i>=0 and a<F[i][1] else None
    for s,e in F:
        for a in range(s,e-2,2):
            r=bl_target(new,a-B)
            if r:
                t=fidx(r[1])
                if t is not None and t!=s:callers[t].add(s);callees[s].add(t)
    # code pointers also count as references (vtables, tables) from 'data'
    ptrref=collections.Counter()
    for o in range(0,len(new)-4,4):
        v=struct.unpack_from('<I',new,o)[0]
        if v&1 and (v&~1) in info or True:
            if v&1:ptrref[v&~1]+=1
    for s,e in F:
        c=sum(cov[s-B:e-B]);side='M7' if s<0x080E0000 else 'M4'
        refs=[v for v in litrefs(new,s,e)]
        fs=collections.Counter(feat_of(newstr[v]) for v in refs if v in newstr and feat_of(newstr[v]))
        info[s]=dict(start=s,end=e,size=e-s,side=side,matched=c>=0.5*(e-s),cov=c,feature=None,why='',strs=[newstr[v] for v in refs if v in newstr][:4])
        if not info[s]['matched'] and fs:
            best=min(fs,key=lambda f:[x[0] for x in FEATURES].index(f));info[s]['feature']=best;info[s]['why']='string'
    changed=True
    while changed:
        changed=False
        for s,d in info.items():
            if d['matched'] or d['feature']:continue
            cs={info[c]['feature'] for c in callers[s] if c in info}
            if len(cs)==1 and None not in cs and len(callers[s])>0 and not ptrref.get(s):
                d['feature']=next(iter(cs));d['why']='only callers';changed=True
            # a NEW function whose callees are all one plugin feature and that has no string: leave unattributed
    res=dict(functions=[dict(d,start='%08x'%d['start'],end='%08x'%d['end'],callers=['%08x'%c for c in sorted(callers[s])][:6],ncallers=len(callers[s]),ptrrefs=ptrref.get(s,0)) for s,d in sorted(info.items())],
             newstrings={'%08x'%a:[t,feat_of(t)] for a,t in sorted(newstr.items())})
    json.dump(res,open(out,'w'),indent=0)
    # summary
    agg=collections.defaultdict(lambda:[0,0])
    for d in info.values():
        if d['matched']:continue
        k=(d['side'],d['feature'] or 'new, unattributed');agg[k][0]+=d['size'];agg[k][1]+=1
    for (side,f),(n,c) in sorted(agg.items(),key=lambda x:(x[0][0],-x[1][0])):print('%s %-58s %7d B %4d fn'%(side,f,n,c))
    for side in ('M7','M4'):
        tot=sum(d['size'] for d in info.values() if d['side']==side);nw=sum(d['size'] for d in info.values() if d['side']==side and not d['matched'])
        print(side,'code in functions',tot,'new/changed',nw)
    ro=collections.defaultdict(int)
    for a,t in newstr.items():
        f=feat_of(t)
        if f:ro[('M7' if a<0x080E0000 else 'M4',f)]+=len(t)+1
    for k,v in sorted(ro.items()):print('rodata strings',k,v)
if __name__=='__main__':main(sys.argv[1])
