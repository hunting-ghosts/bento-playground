"""Map 1.6.8 addresses to 1.7.1 (read-only analysis; never writes firmware).
Library: M=load(); mapf(M,addr) -> (new, conf, how); mapram(M,addr) -> (new, conf, how).
CLI: python3 map168.py FILE.py OUT.py REPORT.json  rewrites 0x08/0x30/0x24 address tokens of a
1.6.8 harness file to 1.7.1 (only high/medium/ram-evidence results; the rest is listed, file left as is)."""
import sys,os,re,json,bisect,pickle
sys.path.insert(0,os.path.join(os.path.dirname(__file__),'..','port'))
from fwmatch import Matcher
S168=os.environ.get('STOCK168','fw168/bento1.bin');S171=os.environ.get('STOCK171','fw171/bento1.bin')
CACHE='/tmp/map168_171.pickle'
def load():
    if os.path.exists(CACHE):
        try:return pickle.load(open(CACHE,'rb'))
        except Exception:pass
    m=Matcher(open(S168,'rb').read(),open(S171,'rb').read())
    pickle.dump(m,open(CACHE,'wb'));return m
def mapf(m,a):
    r=m.map(a)
    return r.get('new'),r.get('conf'),r.get('how','')
_seg=None
def mapram(m,a):
    """RAM: exact literal evidence first, else the nearest evidence below with the same delta as the nearest above."""
    global _seg
    r=m.map_value(a)
    if r['conf']=='high':return r['new'],'ram-exact','%d votes'%r['votes']
    if _seg is None:_seg=m.ram_segments()
    keys=[s[0] for s in _seg];i=bisect.bisect_right(keys,a)
    lo=_seg[i-1] if i else None;hi=_seg[i] if i<len(_seg) else None
    if lo and hi and lo[1]==hi[1] and (a>>24)==(lo[0]>>24):return a+lo[1],'ram-bracketed','between %08x and %08x, delta %+x'%(lo[0],hi[0],lo[1])
    if lo and (a>>24)==(lo[0]>>24):return a+lo[1],'ram-below','nearest below %08x delta %+x (above: %s)'%(lo[0],lo[1],'%08x %+x'%(hi[0],hi[1]) if hi else '-')
    return None,'unmatched',''
# Verified by hand (side-by-side disassembly / literal of the same caller, tools/port171/sbs.py, callers.py; 6 Dec 2026)
MANUAL={0x08000000:0x08000000,0x08040000:0x08040000,0x081ff000:0x081ff000,0x30000000:0x30000000,0x30048000:0x30048000,
 0x0810b890:0x0810d4cc,0x08119c1c:0x0811b998,0x0812eb68:0x08130cc8,0x08134dbc:0x08137f6e,0x08141ea4:0x08145104,
 0x08142a04:0x08145cfe,0x08164f98:0x0816c148,0x08100590:0x08100590,0x3000ec34:0x3000ec94,
 # package 1 run 2 (vtable slots / side-by-side): X_GET, FX Settings view event (slot 13), XY receive (slot 12), step view
 # event (slot 12), Tracks footer snprintf argument site
 0x08109836:0x0810b432,0x08149390:0x081500b0,0x08149508:0x081503c4,0x0815f3ac:0x081662f4,0x08162920:0x08169860,
 # generic child paint (vtable slot 1 of every plain view), SectionGroup setrect (SG vtable slot 8)
 0x08171c4c:0x08178e44,0x08172824:0x08179f14}
TOK=re.compile(r'0x(0?8[01][0-9a-fA-F]{5}|30[0-9a-fA-F]{6}|24[0-9a-fA-F]{6})\b')
def main(src,dst,rep):
    m=load();text=open(src).read();out={};
    def sub(mo):
        tok=mo.group(0);a=int(tok,16)
        if a in out:n=out[a]
        elif a in MANUAL:n=out[a]=dict(new=MANUAL[a],conf='manual',how='verified by hand')
        else:
            if 0x08040000<=a<0x08200000:new,c,h=mapf(m,a)
            elif 0x24000000<=a<0x24080000 and a>=0x2401edc0:new,c,h=a,'ram-heap-identity','M7 heap/our region: not native .bss'
            else:new,c,h=mapram(m,a)
            n=out[a]=dict(new=new,conf=c,how=h)
        ok=n['new'] is not None and n['conf'] in ('high','medium','ram-exact','ram-bracketed','ram-heap-identity','manual')
        return '0x%08x'%n['new'] if ok else tok
    res=TOK.sub(sub,text);open(dst,'w').write(res)
    json.dump({'%08x'%k:{**v,'new':('%08x'%v['new']) if v['new'] is not None else None} for k,v in sorted(out.items())},open(rep,'w'),indent=1)
    from collections import Counter
    print(Counter(v['conf'] for v in out.values()))
if __name__=='__main__':main(*sys.argv[1:4])
