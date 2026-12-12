"""Run 9 (item 4): emulator instruction counts of our M7 live scheduler (live_render) per audio block.
Relative numbers only: instruction counts are NOT device cycles or CPU percentages.
Scenario: one drum sequence with four Euclid pads (16-step clip with native notes on other pads) and,
as the inactive case, the same call for a sequence without any Euclid record (as every other playing
sequence of a project gets it every block). Run inside a build workspace (PYTHONPATH as validate_p30).
  python3 tools/port/perf_run9.py [--blocks N] [--frames F]"""
import argparse,json,struct,sys
sys.path.insert(0,'eu4_work/integration')
from unicorn import UC_HOOK_CODE
from test_live import Live,note
from test_integration import AA
a=argparse.ArgumentParser();a.add_argument('--blocks',type=int,default=256);a.add_argument('--frames',type=int,default=64);o=a.parse_args()
def run(euclid,notes):
    p=Live(notes=[note(s,pad=6+(s%4),ident=100+s) for s in range(notes)])
    if euclid:
        for pad,(n,k) in enumerate(((16,4),(16,3),(12,5),(7,3))):p.setpad(pad,n,k)
    else:
        p.setpad(0,16,4);p.w(p.audioseq+12,p.owner+1)   # the bank holds a record, but not for this sequence
    for b in range(64):p.render(b*o.frames,o.frames)   # warm-up: one-time memory initialisation is not per block
    p.emitted.clear()
    count=[0]
    def hook(u,addr,size,d):count[0]+=1
    h=p.u.hook_add(UC_HOOK_CODE,hook)
    per=[]
    for b in range(o.blocks):
        c0=count[0];p.render((64+b)*o.frames,o.frames);per.append(count[0]-c0)
    p.u.hook_del(h);per.sort()
    return dict(mean=round(sum(per)/len(per),1),quiet_block=per[len(per)//4],step_block=per[-1]),len(p.hits())
res={}
for name,eu,n in (('euclid_4_pads_16_notes',1,16),('euclid_4_pads_64_notes',1,64),('no_euclid_record_for_this_sequence',0,16)):
    per,hits=run(eu,n);res[name]=dict(instructions=per,hits=hits)
print(json.dumps(dict(blocks=o.blocks,frames=o.frames,results=res),indent=1))
