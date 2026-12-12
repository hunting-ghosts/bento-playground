"""Package 3 status check: compile + link ALL remaining 1.6.x M7 module sources of the full build (live_audio, arp,
ratchet, melodic lock / send, K16 step_lock_audio, drum engines kick.cpp + glue) from the translated tree into one trial m7core image, with the
generated *_api.h replaced by link-time symbols (apisyms/). Reports size, undefined symbols and every fixed 1.6.x cave
address still used (build_m7core refuses those). No hooks are registered: this is not a loadable module.
  python3 tools/port171/m7core/sizecheck171.py --image PATCHED.bin [--tree DIR] [--syncussion]
GPL-3.0-or-later."""
import argparse,sys,tempfile
from pathlib import Path
H=Path(__file__).resolve().parent;sys.path.insert(0,str(H));import build_m7core as BM
p=argparse.ArgumentParser();p.add_argument('--image',required=True);p.add_argument('--tree',default='work/p171/tree')
p.add_argument('--syncussion',action='store_true');a=p.parse_args()
T=a.tree;I=T+'/eu4_work/integration';t=Path(tempfile.mkdtemp(prefix='m7sz_'));w=[]
for n in ['live_audio','arp_audio','ratchet_audio','melodic_lock_audio','melodic_send_audio']:
 f=t/('w_'+n+'.cpp');f.write_text('#include "m7core_api.h"\n#include "%s.cpp"\n'%n);w.append(f)
D=T+'/eu4_work/drums'
src=w+[Path(T+'/k16_work/bento_controls/step_lock_audio.c'),Path(D+'/kick.cpp'),H/'mods/rt.c',H/'mods/k16glue.c']
inc=[I,T+'/k16_work/bento_controls',D+'/kick_support',D+'/vendor/daisysp/Source',D+'/vendor/daisysp/Source/Utility',T+'/eu4_work/track_fx',T+'/eu4_work/track_fx/arm_support']
try:
 r=BM.build(a.image,t/'trial.bin',src,None,True,inc,['BENTO_SYNCUSSION=1'] if a.syncussion else [],T)
 print('trial image %d B + %d B bss, no cave addresses'%(r['size'],r['bss']))
except AssertionError as e:
 print('REFUSED:',e)
 r=BM.build(a.image,t/'trial.bin',src,None,True,inc,['BENTO_SYNCUSSION=1'] if a.syncussion else [],T,allow_caves=True)
 print('trial image (cave addresses allowed, NOT loadable) %d B + %d B bss'%(r['size'],r['bss']))
