"""Testmodus cost in the emulator: instructions executed per UI frame (whole M4: native + extension), Testmodus Aus vs on,
idle frames, frames with input, and the frame of a screenshot. Instruction counts are NOT device time (no wait states,
no SDRAM latency; the M4 has no cache): see TESTMODUS.md for the reading. GPL-3.0-or-later.
  BENTO_TM171=work/tm/full python3 tools/port171/testmodus/measure171.py"""
import sys
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parent))
import tmdev as T
D=T.D
def counted(d,fn):
    n=[0];h=d.u.hook_add(D.UC_HOOK_CODE,lambda u,a,s,_:n.__setitem__(0,n[0]+1));d.u.ctl_remove_cache(0x08040000,0x08200000);d.u.ctl_remove_cache(0x38000000,0x38010000)
    try:fn()
    finally:d.u.hook_del(h)
    return n[0]
def run(mode):
    d=T.boot(mode);d.run(30);out={}
    out['idle frame']=counted(d,lambda:d.run(20))/20
    out['key press (2 frames)']=counted(d,lambda:(d.down(D.RIGHT,1),d.up(D.RIGHT,1)))/1
    out['encoder turn (1 frame)']=counted(d,lambda:d.turn(3,12800,1))
    out['page change PROJ (10 frames)']=counted(d,lambda:d.press(D.PROJ,2,8))
    out['key combination + photo (12 frames)']=counted(d,lambda:(d.down(D.RIGHT,3),d.down(D.LEFT,3),d.up(D.LEFT,3),d.up(D.RIGHT,3)))
    out['hint frames (20 frames, per frame)']=counted(d,lambda:d.run(20))/20
    return out
if __name__=='__main__':
    a=run(0);b=run(1)
    for k in b:print('%-40s Aus %10s   Taste %10d   +%s'%(k,('%d'%a[k]) if k in a else '-',b[k],('%d'%(b[k]-a[k])) if k in a else ''))
