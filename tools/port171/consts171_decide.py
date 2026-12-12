"""Decisions for semantic constants 1.6.8 -> 1.7.1 per (file, constant), from consts171.py proposals + rules.
Writes bento_mods/profiles/bento-1.7.1.consts.json: {"file": {"0xOLD": "0xNEW"}} (applied by make_tree171.py) and a
pending list (not applied: must be decided before the feature in that file is trusted)."""
import json,sys,collections
R=json.load(open(sys.argv[1]))
MASKS={0xffff,0xfffe,0xff00,0x10000,0x9000,0x8000,0x80a}
PRIVATE=lambda c:0x1048<=c<0x1100            # our own menu/action ids (native max 1.7.1 0x104C; ours start 0x1051)
HOLD_FILES=set()
HOLD={('perf_ui.c',0x9018),('perf_ui.c',0x9558)}
dec=collections.defaultdict(dict);pending=[]
for r in R:
    f=r['file'];base=f.split('/')[-1];c=int(r['const'],16);n=int(r['new'],16) if r['new'] else None;why=r['why']
    if c in MASKS or PRIVATE(c) or n is None:continue
    if (base,c) in HOLD:pending.append(r);continue
    ok=False
    if r['status']=='auto':ok=True
    elif why.startswith('native') and (0x1000<=c<0x1048 or base in ('inst_bank_ui.c','playground_ui.c','berlin_view.c','kit_seq_ui.c','seqview.c','fx_ui.c','device.c')):ok=True
    elif base in HOLD_FILES and why.startswith('native'):ok=True
    elif why.startswith('view stepview') or why.startswith('view pianoview'):ok=True
    elif why.startswith('view kickview') and base=='kick_ui.c' and r['line']<860:ok=True   # lines 865.. address view+0x8A000 (another object)
    elif base=='kick_ui.c' and r['line']>=860 and why.startswith('native'):ok=True
    elif base in ('kick_ui.c','perf_ui.c') and c==0x4828:n=0x48a8;ok=True
    if base=='seqview.c' and c==0x113bc:n=0x113fc;ok=True   # step view field on the same line as 0x113ac (native +0x40)
    if not ok:pending.append(r);continue
    old=dec[f].get('%#x'%c)
    if old and old!='%#x'%n:pending.append(dict(r,why='conflict %s/%#x'%(old,n)));continue
    dec[f]['%#x'%c]='%#x'%n
json.dump(dec,open(sys.argv[2],'w'),indent=1,sort_keys=True)
json.dump(pending,open(sys.argv[3],'w'),indent=1)
print('decided',sum(len(v) for v in dec.values()),'(file,const) pairs in',len(dec),'files; pending',len(pending))
for p in pending[:40]:print('  pending %s:%s %s -> %s %s'%(p['file'].split('/')[-1],p['line'],p['const'],p['new'],p['why'][:50]))
