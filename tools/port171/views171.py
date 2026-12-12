"""Per-view field maps 1.6.8 -> 1.7.1 from the App alignment (evidence/app_layout.json). A view is identified by the
1.6.8 App offset of its instance (found through the vtables our build patches). Output: view -> segments
[[from, to, delta]] (fields of the view, 1.6.8 offsets) and a function view_off(view, o)."""
import json,sys,os
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
import app_layout
VIEWS={ # name: (1.6.8 App offset, size bound, evidence)
 'tracks':(0x720,0x4a60,'vt 081A1990 pg_tracks'),'bankpanel':(0x51e0,0x8000,'vt 081A13C4 A1 instrument menu'),
 'mod':(0x157350,0x3000,'vt 081A175C mod view'),'wavepane':(0x15a8a0,0x300,'vt 081B6910'),
 'pianogrid':(0x2ef508,0x60000,'vt 081B5AAC piano grid (lanes)'),'pianoview':(0x2ef4d0,0x130000,'vt 081A1678 piano view (child grid at +0x38)'),
 'padpage':(0x4adee0,0x10000,'vt 081A0AE8 drum pad page'),'fxsettings':(0x4b3290,0x10000,'vt 081A0A20 FX settings'),
 'xy':(0x4bc808,0x10000,'vt 081A0AA8 XY page'),'launch':(0x4cd500,0xe000,'vt 081A0BA8 Launch'),'mixer':(0x4db938,0x10000,'vt 081A0BE8 Mixer'),
 'stepview':(0x677738,0x14000,'vt 081A171C step view'),'kickview':(0x14eb70,0x9000,'vt 081A14EC sample pad page with three bars (kick_ui; native 0815443C uses +87BC -> +887C)'),
}
def build(path='work/p171/app_layout.json'):
    f=app_layout.load(path);out={}
    for name,(v,size,ev) in VIEWS.items():
        b=f(v);segs=[]
        if b is None:out[name]=dict(app168=v,app171=None,evidence=ev,segments=[]);continue
        o=0
        while o<size:
            n=f(v+o);d=(n-b-o) if n is not None else None
            if segs and segs[-1][2]==d:segs[-1][1]=o+4
            else:segs.append([o,o+4,d])
            o+=4
        out[name]=dict(app168=v,app171=b,evidence=ev,segments=segs)
    return out
if __name__=='__main__':
    r=build();json.dump(r,open(sys.argv[1],'w'))
    for k,v in r.items():
        s=[x for x in v['segments'] if x[2] is not None]
        print('%-11s 168 App+%06x 171 App+%s segs %d: %s'%(k,v['app168'],'%06x'%v['app171'] if v['app171'] is not None else '?',len(v['segments']),' '.join('%x..%x:%+x'%tuple(x) for x in s[:8])))
