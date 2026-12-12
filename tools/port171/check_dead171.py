"""p171 session 10: emulator proof for every reclaimed range of a build171 stage-base image (the old deadproof171 pieces
and the new deadall171 ones): sweep every button/footer/burger/arrow path (device171.sweep, with arrows) and count
instructions executed AND data reads inside the zeroed spans (both must be 0; the M4 emulator cannot run the M7 - the
M7 ranges are covered by the static proof and the cut's request-serial argument, plugin_cut171 item 11).
usage: check_dead171.py BASE_DIR [OUT.json]     (BASE_DIR = build171 --stage base output)"""
import sys,json
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[2]/'eu4_work/integration/port'))
import device171 as D
from unicorn import UC_HOOK_MEM_READ
d0=Path(sys.argv[1]);man=json.loads((d0/'BUILD171_MANIFEST.json').read_text())
spans=[(w['address'],w['address']+w['size']) for w in man['writes'] if w['reason'].startswith('plugin cut: dead')]
d=D.Device171((d0/'bento1.bin').read_bytes())
ex={};rd={}
def fx(uc,addr,size,ud):ex[addr]=ex.get(addr,0)+1
def fr(uc,acc,addr,size,val,ud):rd[addr]=rd.get(addr,0)+1
for lo,hi in spans:
    d.u.hook_add(D.UC_HOOK_CODE,fx,begin=lo,end=hi-1);d.u.hook_add(UC_HOOK_MEM_READ,fr,begin=lo,end=hi-1)
d.boot(300)
res=D.sweep(d,buttons=range(16),repeats=2,arrows=True)
faults=[r for r in res if r[1].startswith('FAULT')]
out=dict(image=man['sha256'],spans=len(spans),bytes=sum(h-l for l,h in spans),paths=len(res),faults=len(faults),
         executed=sorted('%08x'%a for a in ex),reads=sorted('%08x'%a for a in rd))
print('%d spans %d B; %d paths, %d faults; executed in spans: %d, reads in spans: %d'%(out['spans'],out['bytes'],out['paths'],out['faults'],len(ex),len(rd)))
if len(sys.argv)>2:Path(sys.argv[2]).write_text(json.dumps(out,indent=1)+'\n')
sys.exit(1 if ex or rd or faults else 0)
