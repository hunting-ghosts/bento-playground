"""Proposal table for semantic constants 1.6.8 -> 1.7.1 (view/struct offsets) per source occurrence.
Sources: view maps (views171.json, emulator App alignment) for the view(s) a file addresses, and native instruction
evidence (const_changed.json, offsets171). Writes PROPOSALS (file, line, const, new, why, status)."""
import re,json,glob,sys,collections
V=json.load(open(sys.argv[1]));CC=json.load(open(sys.argv[2]))
FILEVIEWS={'euclidean.c':['stepview'],'fx_ui.c':['stepview','fxsettings','bankpanel'],'step_lock_ui.c':['stepview'],'kit_seq_ui.c':['stepview','kickview'],
 'drummer_view.c':['stepview'],'berlin_view.c':['stepview'],'msteps.c':['stepview'],'holdstep.c':['stepview'],'claim_ui.h':['stepview','pianoview'],
 'lanes_ui.c':['pianoview'],'bars_ui.c':['pianoview'],'melodic_eu.c':['pianoview'],'device.c':['pianoview'],'seqview.c':['pianoview'],'eufreeze.h':['pianoview'],
 'chordview.c':['pianoview'],'melodic_lock_ui.c':['pianoview'],'kick_ui.c':['kickview'],'inst_bank_ui.c':['bankpanel'],'mod_ui.c':['mod'],
 'playground_ui.c':['launch','tracks','mixer'],'macro_ui.c':['tracks'],'perf_ui.c':['fxsettings']}
def vmap(view,o):
    for a,b,d in V[view]['segments']:
        if a<=o<b:return None if d is None else o+d
    return None
rows=[]
files=[g for p in ('eu4_work/integration/*.c','eu4_work/integration/*.h','tools/ext/port/*.c','tools/ext/port/*.h','chord_work/*.c') for g in glob.glob(p)]
for fn in sorted(files):
    base=fn.split('/')[-1];views=FILEVIEWS.get(base,[])
    for ln,l in enumerate(open(fn,errors='replace'),1):
        if l.lstrip().startswith(('//','/*','*')):continue
        for m in re.finditer(r'(?<![\w])0x([0-9a-fA-F]{3,6})u?(?![\w])',l):
            c=int(m.group(1),16)
            if c<0x400 or c>=0x200000:continue
            ev=CC.get('%#x'%c);evnew=None
            if ev:
                tot=sum(ev['votes'].values());top=max(ev['votes'],key=ev['votes'].get)
                if int(top,16)!=c and ev['votes'][top]/tot>=0.6:evnew=int(top,16)
            preds={v:vmap(v,c) for v in views if c<len(V[v]['segments']) or True}
            preds={v:p for v,p in preds.items() if p is not None}
            pv=set(preds.values())
            if evnew is not None and (not pv or evnew in pv):new,why,st=evnew,'native'+(' + view' if evnew in pv else ''),'auto'
            elif evnew is not None:new,why,st=evnew,'native (view says %s)'%{k:hex(v) for k,v in preds.items()},'review'
            elif len(pv)==1 and next(iter(pv))!=c:new,why,st=next(iter(pv)),'view %s'%','.join(preds),'review'
            elif len(pv)>1 and c not in pv:new,why,st=None,'views disagree %s'%{k:hex(v) for k,v in preds.items()},'review'
            else:continue
            rows.append(dict(file=fn,line=ln,const=hex(c),new=hex(new) if new is not None else None,why=why,status=st,text=l.strip()[:120]))
json.dump(rows,open(sys.argv[3],'w'),indent=1)
print(collections.Counter(r['status'] for r in rows))
for r in rows:print('%-5s %s:%d %s -> %s (%s)'%(r['status'],r['file'].split('/')[-1],r['line'],r['const'],r['new'],r['why'][:60]))
