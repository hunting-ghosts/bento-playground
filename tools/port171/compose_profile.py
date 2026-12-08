"""Composite address profile 1.6.1 -> 1.7.1 (read-only; writes a profile JSON in the make_tree format).

Two independent routes per token of the current build:
  via168: 1.6.1 -> 1.6.8 (the hardware-proven 1.6.8 port: generated profile, auto+review, plus the manual
          bento-1.6.8.overrides.json) -> 1.7.1 (tools/port171/map168.py: relocation-masked matcher + hand list);
  direct: the generated 1.6.1 -> 1.7.1 profile (tools/port171/run_analysis171.sh).
Decision per flash token:
  both routes agree                        -> auto ('agree')
  via168 high/medium/manual, direct other  -> review ('via168', the direct value is kept in 'alt')
  only one route has a value               -> review
  none                                     -> unresolved
RAM: M4 SRAM and M7 AXI .data/.bss through literal evidence 1.6.8 -> 1.7.1 (map168.mapram); M7 heap / our
reservation (>= end of the 1.6.8 M7 .bss 2401EDC0) is ours and keeps its value; DTCM/ITCM/SRAM4/SDRAM unchanged.
usage: compose_profile.py G168_PROFILE DIRECT_PROFILE OVERRIDES168 OUT.json
"""
import sys,os,json,collections
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
import map168
OK=('high','medium','manual')
def main(g168p,directp,ov168p,outp):
    g=json.load(open(g168p));d=json.load(open(directp));ov=json.load(open(ov168p))
    man168={int(k,16):int(v,16) for k,v in ov['addresses'].items()}
    m=map168.load()
    def via(t):
        n=man168.get(t)
        if n is None and t&1 and (t&~1) in man168:n=man168[t&~1]|1
        if n is None:
            e=g['flash'].get('%08x'%t) or g['flash'].get('%08x'%(t|1)) or g['flash'].get('%08x'%(t&~1))
            if e and e['status'] in ('auto','review') and e.get('new'):n=int(e['new'],16);n=(n|1) if t&1 else (n&~1)
        if n is None:return None,None,'no 1.6.8 value'
        th=n&1;a=n&~1
        if a in map168.MANUAL:return map168.MANUAL[a]|th,'manual',''
        new,conf,how=map168.mapf(m,a)
        if new is None:return None,conf,'1.6.8 %08x: %s'%(n,how)
        return new|th,conf,'1.6.8 %08x: %s'%(n,how)
    out=dict(profile_schema=2,firmware_version='1.7.1',status='composite (via 1.6.8 + direct); review before use',
             main=d.get('main'),controller_sha256=d.get('controller_sha256'),derived_from=dict(g168=g168p,direct=directp,overrides168=ov168p),
             hooks=d.get('hooks'),flash={},ram={},param_keys=d.get('param_keys'),ui_ids=d.get('ui_ids'),constants_needing_review=d.get('constants_needing_review'))
    st=collections.Counter()
    for k,e in d['flash'].items():
        t=int(k,16);dn=int(e['new'],16) if e.get('new') else None
        vn,vc,vh=via(t)
        if vn is not None and dn is not None and vn==dn:r=dict(new='%08x'%vn,status='auto',conf='agree',how=vh)
        elif vn is not None and vc in OK:r=dict(new='%08x'%vn,status='review',conf='via168-'+vc,how=vh,alt=('%08x'%dn) if dn is not None else None)
        elif dn is not None and e['status'] in ('auto','review'):r=dict(new='%08x'%dn,status='review',conf='direct-'+e.get('conf','?'),how=e.get('how',''),alt=('%08x'%vn) if vn is not None else None)
        elif vn is not None:r=dict(new='%08x'%vn,status='review',conf='via168-'+str(vc),how=vh)
        else:r=dict(new=None,status='unresolved',conf='none',how=vh+' | direct: '+e.get('how',''))
        r['used_by']=e.get('used_by',[]);out['flash'][k]=r;st['flash',r['status'],r['conf'].split('-')[0]]+=1
    for k,e in d['ram'].items():
        t=int(k,16)
        if 0x24000000<=t<0x24080000 and t>=0x2401edc0:r=dict(new='%08x'%t,status='auto',conf='ours',how='M7 heap / Playground reservation')
        elif 0x20000000<=t<0x20020000 or 0x38000000<=t<0x38010000 or t>=0xc0000000:r=dict(new='%08x'%t,status='auto',conf='unchanged',how='DTCM/SRAM4/SDRAM')
        else:
            g8=g['ram'].get(k);t8=int(g8['new'],16) if g8 and g8.get('new') and g8['status'] in ('auto','review') else (t if 0x24000000<=t<0x2401edc0 else None)
            if t8 is None and t in man168:t8=man168[t]
            if t8 is None:r=dict(new=None,status='unresolved',conf='none',how='no 1.6.8 value')
            else:
                n,c,h=map168.mapram(m,t8)
                r=dict(new=('%08x'%n) if n is not None else None,status=('auto' if c in ('ram-exact',) else 'review') if n is not None else 'unresolved',conf=c,how='1.6.8 %08x: %s'%(t8,h))
        r['used_by']=e.get('used_by',[]);out['ram'][k]=r;st['ram',r['status'],r['conf']]+=1
    json.dump(out,open(outp,'w'),indent=1)
    for k,v in sorted(st.items()):print(k,v)
if __name__=='__main__':main(*sys.argv[1:5])
