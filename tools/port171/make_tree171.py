"""Generate a translated source tree for stock 1.7.1 (from the committed 1.6.1-addressed tree).

  python3 tools/port171/make_tree171.py --profile PROFILE171.json --out DIR [--layout LAYOUT.json] [--patch P]

Like tools/port/make_tree.py (1.6.8), with the 1.7.1 differences:
  native flash   -> composite profile (auto + review) or bento-1.7.1.overrides.json
  M7 AND M4 RAM  -> profile 'ram' (1.7.1 moved the M7 .bss too); M7 heap/Playground reservation keeps its value
  our areas      -> LAYOUT map (old address -> new address, package 4); without a map they stay and are reported.
                    LAYOUT JSON: {"map": {old: new}, "shift": [[lo, hi, delta], ...]} (hex strings; a token v with
                    lo <= v < hi becomes v + delta) or the older flat {old: new}
                    (bank-1 caves 080CF4A0..080E0000, disk-sector tail 080F8A00.., append 081B3F3C..081E0000)
  constants      -> bento-1.7.1.consts.json: per file, exact constant tokens (1.6.8 value -> 1.7.1 value)
  port/ files    -> written with 1.6.8 addresses: flash/RAM tokens through tools/port171/map168.py
Writes DIR/PORT_REPORT.json. Fail closed: refused tokens are listed; --experimental builds anyway.
"""
import argparse,json,re,subprocess,io,tarfile,collections,sys,os
from pathlib import Path
ROOT=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(Path(__file__).resolve().parent))
TREES=('eu4_work','tf2_work','k16_work','k16_overlay','chord_work','research/display_emulator','tools','bento_mods','motion_work')
SUFFIX=('.py','.c','.h','.cpp','.s','.S','.ld','.json')
FIXED={0x08000000,0x08040000,0x08100000,0x080E0000,0x08200000,0x081E0000,0x080FFFFF,0x081FFFFF,0x0803FFFF,0x08020000,0x081F8380,0x081DFFFF,0x080DFFFF,0x080D0000,0x080C0000,0x08180000}
SUITES168={'eu4_work/integration/'+n for n in ('test_device168.py','test_drummer.py','test_exp30.py','test_exp54.py','test_fonts.py','test_arrange.py',
 'test_berlin.py','test_exp31.py','test_ext.py','test_launch.py','test_m7x_m4.py','test_msdash.py')}
TOK=re.compile(r'(?<![0-9A-Za-z_])0[xX]([0-9a-fA-F]{7,8})([uU]?)(?![0-9A-Za-z_])')
CTOK=re.compile(r'(?<![0-9A-Za-z_])0[xX]([0-9a-fA-F]{3,6})([uU]?)(?![0-9A-Za-z_])')
OLD_END=0x081b3f3c
def ascii_tag(v):
 b=v.to_bytes(4,'little');return all(32<=c<127 for c in b)
def main():
 p=argparse.ArgumentParser();p.add_argument('--profile',type=Path,required=True);p.add_argument('--out',type=Path,required=True)
 p.add_argument('--overrides',type=Path,default=ROOT/'bento_mods/profiles/bento-1.7.1.overrides.json')
 p.add_argument('--consts',type=Path,default=ROOT/'bento_mods/profiles/bento-1.7.1.consts.json')
 p.add_argument('--layout',type=Path);p.add_argument('--patch',type=Path);p.add_argument('--experimental',action='store_true');a=p.parse_args()
 prof=json.loads(a.profile.read_text());ov=json.loads(a.overrides.read_text());consts=json.loads(a.consts.read_text())
 lj=json.loads(a.layout.read_text()) if a.layout else {}
 if 'map' in lj or 'shift' in lj:
  layout={int(k,16):int(v,16) for k,v in lj.get('map',{}).items()};shifts=[(int(l,16),int(h,16),int(d,16)) for l,h,d in lj.get('shift',[])]
 else:layout={int(k,16):int(v,16) for k,v in lj.items()};shifts=[]
 out=a.out.resolve()
 if out.exists() and any(out.iterdir()):raise SystemExit('Choose an empty output directory')
 out.mkdir(parents=True,exist_ok=True)
 tar=subprocess.run(['git','-C',str(ROOT),'archive','HEAD'],capture_output=True,check=True).stdout
 tarfile.open(fileobj=io.BytesIO(tar)).extractall(out,filter='data')
 fm={int(k,16):v for k,v in prof['flash'].items()};rm={int(k,16):v for k,v in prof['ram'].items()}
 manual={int(k,16):int(v,16) for k,v in ov['addresses'].items()}
 import map168;M=map168.load()
 refused=collections.defaultdict(list);rewrites=collections.Counter();changed_files=0;layout_tokens=collections.Counter()
 def ours(v):return 0x080CF4A0<=v<0x080E0000 or 0x080F8A00<=v<0x08100000 or OLD_END<=v<0x081E0000
 def new_value(v,where,port):
  if v in manual:return manual[v],'override'
  if v&1 and (v&~1) in manual:return manual[v&~1]|1,'override'
  if v in FIXED or ascii_tag(v):return v,None
  if 0x08000000<=v<0x08040000 or 0x080E0000<=v<0x080F8A00:return v,None
  if port:   # 1.6.8 addresses
   if 0x08040000<=v<0x081b6e34:
    n,c,_=map168.mapf(M,v&~1)
    if v&~1 in map168.MANUAL:n,c=map168.MANUAL[v&~1],'manual'
    if n is not None and c in ('high','medium','manual','low'):return n|(v&1),'port-'+c
    refused['port-flash'].append(where);return v,None
   if 0x30000000<=v<0x30040000 or 0x24000000<=v<0x2401edc0:
    n,c,_=map168.mapram(M,v)
    if n is not None:return n,'port-'+c
    refused['port-ram'].append(where);return v,None
   return v,None
  if ours(v):
   if v in layout:return layout[v],'layout'
   if v&~1 in layout:return layout[v&~1]|1,'layout'
   for lo,hi,d in shifts:
    if lo<=v<hi:return v+d,'layout-shift'
   layout_tokens['%08x'%v]+=1;return v,None
  if 0x08040000<=v<OLD_END:
   e=fm.get(v) or fm.get(v|1) or fm.get(v&~1)
   if e and e['status'] in ('auto','review') and e.get('new'):
    n=int(e['new'],16);return (n|1 if v&1 else n&~1),'flash-'+e['status']
   refused['flash'].append(where);return v,None
  if 0x20000000<=v<0x38010000 or 0xC0000000<=v<0xC8000000:
   if v&0xffff==0 or v in (0x30048000,):return v,None
   if not(0x30000000<=v<0x30040000 or 0x24000000<=v<0x2401edc0):return v,None   # M7 heap/ours, DTCM, SRAM4, SDRAM, shm
   e=rm.get(v)
   if e and e.get('new') and e['status'] in ('auto','review'):return int(e['new'],16),'ram-'+e['status']
   refused['ram'].append(where);return v,None
  return v,None
 for top in TREES:
  for f in sorted((out/top).rglob('*')) if (out/top).exists() else []:
   if not f.is_file() or f.suffix not in SUFFIX:continue
   rel=str(f.relative_to(out))
   if rel.startswith(('tools/port171/','tools/port/','bento_mods/profiles/bento-1.6.8','bento_mods/profiles/bento-1.7.1')) or rel.split('/')[-1] in ('device171.py','boot171.py','check_core171.py','regdump.py'):continue
   port=(('/port/' in '/'+rel) and (rel.startswith('eu4_work/integration/port/') or rel.startswith('tools/ext/port/'))) or rel.startswith('tools/m7ext/')   # m7ext: written with 1.6.8 addresses
   # package 6 (session 9): the 1.6.8 emulator suites (written with 1.6.8 addresses for port/device168.py) run on device171
   suite=rel in SUITES168
   if suite:port=True
   text=f.read_text(errors='surrogateescape');orig=text
   if suite:text=text.replace('import device168 as D','import device171 as D')
   for old,new in ov.get('strings',{}).items():text=text.replace(old,new)
   def sub(m):
    v=int(m[1],16);where='%s:%d'%(rel,text.count('\n',0,m.start())+1)
    n,why=new_value(v,where,port)
    if why:rewrites[why]+=1
    if n==v:return m[0]
    w=len(m[1]);s=('%0*x'%(w,n)) if m[1].islower() or m[1].isdigit() else ('%0*X'%(w,n))
    return m[0][:2]+s+m[2]
   text=TOK.sub(sub,text)
   cm=consts.get(rel)
   if cm:
    used=set()
    def csub(m):
     k='%#x'%int(m[1],16);kl='%s@%d'%(k,text.count('\n',0,m.start())+1)   # session 10: per-line keys win (one file, two views)
     if kl in cm:used.add(kl);rewrites['const']+=1;n=int(cm[kl],16);return '0x%x'%n+m[2]
     # exp3v: tagged keys '0xNNN@tag' match a token on a line that carries the comment /*@tag*/ (survive code moving)
     ls=text.rfind('\n',0,m.start())+1;le=text.find('\n',m.end());line=text[ls:le if le>=0 else len(text)]
     for kk in cm:
      if kk.startswith(k+'@') and not kk[len(k)+1:].isdigit() and '/*@%s*/'%kk[len(k)+1:] in line:used.add(kk);rewrites['const']+=1;return '0x%x'%int(cm[kk],16)+m[2]
     if k in cm:rewrites['const']+=1;n=int(cm[k],16);return '0x%x'%n+m[2]
     return m[0]
    text=CTOK.sub(csub,text)
    stale=[k for k in cm if '@' in k and k not in used]
    if stale:raise SystemExit('%s: per-line constant keys match no token on their line (source moved?): %s'%(rel,stale))
   if text!=orig:f.write_text(text,errors='surrogateescape');changed_files+=1
 subprocess.run(['git','init','-q'],cwd=out,check=True);subprocess.run(['git','add','-A'],cwd=out,check=True)
 subprocess.run(['git','-c','user.email=port@local','-c','user.name=port','commit','-qm','translated tree 1.7.1'],cwd=out,check=True)
 if a.patch and (layout or shifts):
  # the version patch is written against the tree without a layout: move our-area tokens in it the same way
  def lsub(m):
   v=int(m[1],16)
   if not ours(v):return m[0]
   n=layout.get(v) or (layout[v&~1]|1 if v&~1 in layout else None)
   if n is None:n=next((v+d for lo,hi,d in shifts if lo<=v<hi),v)
   w=len(m[1]);return m[0][:2]+(('%0*x'%(w,n)) if m[1].islower() or m[1].isdigit() else ('%0*X'%(w,n)))+m[2]
  lp=out.parent/(out.name+'.layout.patch');lp.write_text(TOK.sub(lsub,a.patch.read_text()));a.patch=lp
 if a.patch:subprocess.run(['git','apply','--index',str(a.patch.resolve())],cwd=out,check=True);subprocess.run(['git','-c','user.email=port@local','-c','user.name=port','commit','-qm','version patch '+a.patch.name],cwd=out,check=True)
 rep=dict(profile=str(a.profile),changed_files=changed_files,rewrites=dict(rewrites),refused={k:v for k,v in refused.items()},layout_pending=dict(layout_tokens))
 (out/'PORT_REPORT.json').write_text(json.dumps(rep,indent=1)+'\n')
 print(json.dumps(dict(changed_files=changed_files,rewrites=dict(rewrites),refused={k:len(v) for k,v in refused.items()},layout_pending=len(layout_tokens))))
 fw=[x for k,v in refused.items() for x in v if not re.search(r'(^|/)test_|/tests/',x)]
 if fw and not a.experimental:raise SystemExit('refused firmware tokens: %d (see PORT_REPORT.json)'%len(fw))
if __name__=='__main__':main()
