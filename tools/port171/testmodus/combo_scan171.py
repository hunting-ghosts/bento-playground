"""Collision scan for the Testmodus key combination (evidence: docs/port-1.7.1/evidence/testmodus_combo.json).
Stage 1 (all A+B): hold A, press B, release A vs hold A alone on 13 base states; stage 2 (--strict A+B,...): the
combination must leave the device exactly as before A (page, footer, frame buffer, MODEL changed flag).
  python3 tools/port171/testmodus/combo_scan171.py [--strict 3+5,5+3] [--full DIR]   (about 1 h for stage 1)
Only the M4 is emulated: buttons whose effect needs the audio core (B13..B15 = transport) look free here and are excluded.
GPL-3.0-or-later."""
import sys,hashlib,json,argparse
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[3]/'eu4_work/integration/port'))
import device171 as D
BASES={'tracks':[],'trackfx':[('b',2)],'launch':[('b',3)],'b4':[('b',4)],'mixer':[('b',5)],'fx':[('b',6)],'proj':[('b',7)],
 'macro':[('b',7),('f','Macro')],'settings':[('b',7),('f','Settings')],'inst':[('b',10)],'seq':[('b',11)],'seq_wt':[('b',9),('b',11)],'b12':[('b',12)]}
def main():
    a=argparse.ArgumentParser();a.add_argument('--full',default='work/p171/s10/full');a.add_argument('--strict');a.add_argument('--bases',help='comma list (default all)');a.add_argument('--pairs',help='stage 1 only these A+B (nav2 scan: page key held + Left/Right)');o=a.parse_args()
    out=Path(o.full);files={'Projects/Demo/project.xml':D.project([('samtrack','Kit'),('wttrack','Bass')])}
    for n in ('ext.bin','ext_ovl.bin','m7core.bin'):files['Playground/'+n]=(out/n).read_bytes()
    d=D.Device171((out/'bento1.bin').read_bytes(),files);d.boot(400);root=d.snapshot()
    st=lambda:(d.page(),tuple(f[0] for f in d.footer()),hashlib.md5(bytes(d.u.mem_read(D.FB,480*1280))).hexdigest()[:10],d.b(D.MODEL+0x4010))
    allp=[(x,y) for x in range(16) for y in range(16) if x!=y and not {x,y}&{13,14,15}]   # B13..B15: transport, effect needs the audio core
    pairs=allp if o.strict in (None,'all') else [tuple(map(int,p.split('+'))) for p in o.strict.split(',')]
    if o.pairs:pairs=[tuple(map(int,p.split('+'))) for p in o.pairs.split(',')]
    res={}
    for name,path in BASES.items():
        if o.bases and name not in o.bases.split(','):continue
        d.restore(root)
        for k,v in path:
            if k=='b':d.press(v,2,6)
            else:d.footer_tap(v);d.run(10)
        d.run(10);bs=d.snapshot();base=st();ref={}
        for A,B in pairs:
            d.restore(bs)
            try:
                if o.strict:d.down(A,6);at=st();d.down(B,3);d.up(B,6);d.up(A,6);d.run(6);r=[at==base,st()==base]
                else:
                    if A not in ref:d.down(A,6);d.run(9);d.up(A,6);ref[A]=st();d.restore(bs)
                    d.down(A,6);d.down(B,3);d.up(B,6);d.up(A,6);r=st()==ref[A]
            except D.Fault as e:r='FAULT'
            res.setdefault('%d+%d'%(A,B),{})[name]=r
        print(name,'done',flush=True)
    ok=lambda v:all((x is True) if not isinstance(x,list) else all(x) for x in v.values())
    print(json.dumps({'no_effect_on_all_bases':[k for k,v in res.items() if ok(v)],'all':res}))
if __name__=='__main__':main()
