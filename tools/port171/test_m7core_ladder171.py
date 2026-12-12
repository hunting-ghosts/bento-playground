"""Playground 1.1 Track FX Ladder as part of the m7core tf2 module on 1.7.1 (Unicorn, real patched 1.7.1 M7 code).
  TREE171=<translated tree> python3 tools/port171/test_m7core_ladder171.py
Same rig as test_m7core_tf2_171.py (stock MPU setup + m7c_boot, loader, patched strip site 080A66F0), modules
filters + tf2 + seqfx. Checks: Ladder mail present but Off -> bit-identical; On -> a 2 kHz tone through Cutoff 500 Hz
is attenuated as the picture formula says (ladder.c ld_response_db), other tracks untouched, registers restored;
Ladder before EQ (+12 dB low shelf still works on top); the note-on entry (transpose adapter tr_note_ladder) restarts
the envelope of the track owning the sequence only; instruction count of the Ladder per stereo frame (Unicorn
instructions, NOT device cycles - hardware decides the CPU %). GPL-3.0-or-later."""
import os,sys,struct,unittest,math,ctypes
import numpy as np
from pathlib import Path
from unicorn import *
from unicorn.arm_const import *
H=Path(__file__).resolve().parent;sys.path.insert(0,str(H));sys.path.insert(0,str(H/'m7core'));sys.path.insert(0,str(H/'ladder'))
import m7core171 as M,build_m7core as BM,modules,tempfile
TREE=os.environ.get('TREE171','work/p171/ldtree')
STOCK=Path(os.environ.get('STOCK171','fw171/bento1.bin')).read_bytes();B=0x08040000
IMG=bytes(M.apply(STOCK,M.writes(STOCK,heap=True)));_,SYM=M.build_resident(STOCK)
TMP=Path(tempfile.mkdtemp(prefix='m7ld_'));(TMP/'img.bin').write_bytes(IMG)
src,inc,defs=modules.resolve(['filters','tf2','seqfx'],TREE)
# exp3n: the note's lock word comes from mellock (mel_pending -> mel_ladder_word) in the full m7core.bin; here a stand-in reads
# it from two test words (sequence, word) so the tf2 side is checked alone (mellock needs the full resident layout)
LDW=0x2003f800;(TMP/'ldw.c').write_text('typedef unsigned u32;u32 mel_ladder_word(void *s){volatile u32 *w=(volatile u32*)0x%08x;return w[0]==(u32)s?w[1]:0;}\n'%LDW)
src=list(src)+[TMP/'ldw.c']
MOD=TMP/'m7core.bin';R=BM.build(TMP/'img.bin',MOD,src,None,True,inc,defs);MODB=MOD.read_bytes();SY=R['symbols']
RET=0x20030000;SITE=0x080a66f0;BACK=0x080a66f4;MIXVT=0x080b573c;MAIL=0x24041440;META=0x240416c0;LDM=0x2404a400
DEFAULT=[0,120,0,1000,0,100,6000,0,0,-18,3,10,120,1,0,100,4,1];LDEF=[0,1200,30,20,0,250,0,100]
import render as Rn  # host build of the same ladder.c (formula)
def resp(v,f):return Rn.L.ld_response_db((ctypes.c_int*8)(*[x*10 if i in (2,3,4,6) else x for i,x in enumerate(v)]),f)   # exp3y: the host model takes tenths too
class Dev:
 MIX=0x24060000;L=0x24064000;Rr=0x24066000;SEQ=0x24068000
 def __init__(s):
  u=s.u=Uc(UC_ARCH_ARM,UC_MODE_THUMB);u.ctl_set_cpu_model(UC_CPU_ARM_MAX)
  u.reg_write(UC_ARM_REG_C1_C0_2,0xf<<20);u.reg_write(UC_ARM_REG_FPEXC,0x40000000)
  u.mem_map(0,0x10000);u.mem_map(0x08000000,0x200000);u.mem_write(B,IMG)
  for a,n in ((0x20000000,0x40000),(0x24000000,0x80000),(0xc1000000,0x100000),(0xe0000000,0x100000)):u.mem_map(a,n)
  u.mem_write(RET,b'\x00\xbf'*8);u.mem_write(0xe000ed14,struct.pack('<I',1<<16))
  s.call(M.MPU_SETUP)
  u.mem_write(0xc1000000,MODB);u.mem_write(0x2404a700,struct.pack('<4I',0x4c44374d,1,0xc1000000,len(MODB)));s.call(SYM['m7c_poll'])
  assert s.r(0x2404a724)==2,('module not loaded',s.r(0x2404a724),s.r(0x2404a728))
  s.w(s.MIX,MIXVT);s.w(s.MIX+0x860,8);s.serial=0;s.count=None
  u.hook_add(UC_HOOK_CODE,s._count)
 def _count(s,u,a,n,d):
  if s.count is not None:s.count+=1
 def w(s,a,v):s.u.mem_write(a,struct.pack('<I',v&0xffffffff))
 def r(s,a):return struct.unpack('<I',s.u.mem_read(a,4))[0]
 def call(s,fn,*args):
  for i,v in enumerate(args):s.u.reg_write(UC_ARM_REG_R0+i,v)
  s.u.reg_write(UC_ARM_REG_SP,0x2003f000);s.u.reg_write(UC_ARM_REG_LR,RET|1);s.u.emu_start(fn|1,RET,count=20_000_000)
  return s.u.reg_read(UC_ARM_REG_R0)
 def mail(s,vals,ladder,meter=8):
  s.serial+=2;b=struct.pack('<10I',0x324d5846,s.serial,*[0x100+t for t in range(8)])
  b+=b''.join(struct.pack('<18i',*v) for v in vals)+struct.pack('<I',meter);s.u.mem_write(MAIL,b)
  s.u.mem_write(LDM,struct.pack('<2I',0x3244414c,s.serial)+b''.join(struct.pack('<8h',*[x*10 if i in (2,3,4,6) else x for i,x in enumerate(v)]) for v in ladder))   # exp3y: the mail carries tenths of a %
 def site(s,track,x,y=None):
  strip=s.MIX+0x18+track*0x108;buf=strip+12;n=len(x)
  s.u.mem_write(strip,struct.pack('<f',0.75))
  s.w(buf,n);s.w(buf+4,n);s.w(buf+8,s.L);s.w(buf+12,s.Rr if y is not None else 0);s.u.mem_write(buf+16,bytes([0,1 if y is not None else 0,0,0]))
  s.u.mem_write(s.L,np.asarray(x,dtype='<f4').tobytes())
  if y is not None:s.u.mem_write(s.Rr,np.asarray(y,dtype='<f4').tobytes())
  base={UC_ARM_REG_R0:0x1000,UC_ARM_REG_R1:0x1111,UC_ARM_REG_R2:0x2222,UC_ARM_REG_R3:0x3333,UC_ARM_REG_R4:buf,UC_ARM_REG_R5:strip,
        UC_ARM_REG_R6:0x6666,UC_ARM_REG_R7:0x7777,UC_ARM_REG_R8:0x8888,UC_ARM_REG_R9:s.MIX,UC_ARM_REG_R10:track,UC_ARM_REG_R11:0xbbbb,
        UC_ARM_REG_R12:0xcccc,UC_ARM_REG_LR:0x0809ffff,UC_ARM_REG_SP:0x2003e000}
  for k,v in base.items():s.u.reg_write(k,v)
  s.u.reg_write(UC_ARM_REG_CPSR,(s.u.reg_read(UC_ARM_REG_CPSR)&0x0fffffff)|0x60000000)
  s.u.emu_start(SITE|1,BACK,count=50_000_000)
  regs={k:s.u.reg_read(k) for k in base}
  out=np.frombuffer(bytes(s.u.mem_read(s.L,4*n)),dtype='<f4').copy()
  outr=np.frombuffer(bytes(s.u.mem_read(s.Rr,4*n)),dtype='<f4').copy() if y is not None else None
  return out,outr,regs,base
 def note(s,track_handle,pitch):
  s.w(s.SEQ+12,track_handle);return s.call(SY['tr_note_ladder'],s.SEQ,pitch)
def tone(f,n,a=0.1):return (a*np.sin(2*np.pi*f*np.arange(n)/48000.0)).astype(np.float32)
def rms(x):return float(np.sqrt(np.mean(np.square(x.astype(np.float64)))))
def run(d,track,x,block=64,stereo=False):
 o=[]
 for k in range(0,len(x),block):
  out,_,regs,base=d.site(track,x[k:k+block],x[k:k+block] if stereo else None);o.append(out)
  for kk,v in base.items():assert regs[kk]==v,'register restored'
 return np.concatenate(o)
class T(unittest.TestCase):
 def test_off_bitexact(s):
  d=Dev();d.mail([DEFAULT]*8,[LDEF]*8);x=tone(200,64*20);y=run(d,3,x);s.assertTrue(np.array_equal(y,x),'Ladder Off: bit-identical')
 def test_lowpass(s):
  d=Dev();lv=[list(LDEF) for _ in range(8)];lv[3]=[1,500,40,0,0,250,0,100];d.mail([DEFAULT]*8,lv)
  n=64*300;x=tone(2000,n);y=run(d,3,x);o=run(d,2,x);t=slice(n//2,n)
  g=20*math.log10(rms(y[t])/rms(x[t]));want=resp(lv[3],2000)
  s.assertLess(abs(g-want),1.5,(g,want));s.assertTrue(np.array_equal(o,x),'other track untouched')
 def test_ladder_then_eq(s):
  d=Dev();v=[list(DEFAULT) for _ in range(8)];v[3][0]=1;v[3][1]=200;v[3][2]=120   # EQ low shelf +12 dB at 200 Hz
  lv=[list(LDEF) for _ in range(8)];lv[3]=[1,2000,0,0,0,250,0,100];d.mail(v,lv)
  n=64*300;x=tone(60,n);y=run(d,3,x);t=slice(n//2,n);g=20*math.log10(rms(y[t])/rms(x[t]))
  s.assertTrue(10.5<g<13.5,('Ladder open + low shelf',g))
 def test_note_envelope(s):
  d=Dev();lv=[list(LDEF) for _ in range(8)];lv[3]=[1,150,0,0,100,150,0,100];d.mail([DEFAULT]*8,lv)
  x=tone(3000,64*200);run(d,3,x[:64*150])  # switch-on fade (about 90 ms) done
  s.assertEqual(d.note(0x999,60),60,'pitch passes unchanged (no transpose block)')
  quiet=run(d,3,x[:64*2])  # another maintainer: the envelope stays closed (3 kHz far above 150 Hz)
  d.note(0x103,60)          # track 3's handle (mail handles 0x100+t)
  bright=run(d,3,x[:64*2]);later=run(d,3,x[:64*30])
  want=10**(resp([1,int(150*2**4.9),0,0,0,150,0,100],3000)/20)*rms(x)  # env ~0.98 in the first block: cutoff ~4.5 kHz
  s.assertLess(rms(quiet),1e-4);s.assertGreater(rms(bright),0.5*want,(rms(bright),want))
  s.assertLess(rms(later[-640:]),0.05*rms(bright),'the envelope decays')
 def test_note_lock_cutoff(s):
  """exp3n: a note with a Ladder Cutoff lock (kind 32, step_lock_shared.h) opens the track's Ladder from that note on;
  the next note without one gives the track's own Cutoff back (mel_pending -> mel_ladder_word -> tf_ladder_note)"""
  def hz(raw):
   e=raw*653;i=e>>16;f=e&65535;m=65536+((f*(45426+((f*(15743+((f*3638)>>16)))>>16)))>>16);return ((20*m)<<i)>>16
  raw=max(r for r in range(1001) if hz(r)<=8000);word=0x51000000|32<<16|raw
  d=Dev();lv=[list(LDEF) for _ in range(8)];lv[3]=[1,150,0,0,0,150,0,100];d.mail([DEFAULT]*8,lv)
  x=tone(3000,64*200);run(d,3,x[:64*150])
  d.note(0x103,60);closed=run(d,3,x[:64*40])[-640:]
  d.u.mem_write(LDW,struct.pack('<2I',d.SEQ,word));d.note(0x103,60);d.u.mem_write(LDW,bytes(8))
  opened=run(d,3,x[:64*40])[-640:]
  d.note(0x103,60);back=run(d,3,x[:64*40])[-640:]
  s.assertLess(rms(closed),0.02*rms(x));s.assertGreater(rms(opened),0.5*rms(x),'locked note: Cutoff 8 kHz');s.assertLess(rms(back),0.02*rms(x),'next note: the track value again')
  d.u.mem_write(LDW,struct.pack('<2I',d.SEQ+0x100,word));d.note(0x103,60);d.u.mem_write(LDW,bytes(8));s.assertLess(rms(run(d,3,x[:64*40])[-640:]),0.02*rms(x),'another sequence\'s word: not this note')
 def test_cost(s):
  d=Dev();lv=[list(LDEF) for _ in range(8)];lv[3]=[1,800,60,40,50,200,50,100];d.mail([DEFAULT]*8,lv)
  x=tone(110,64)*5;run(d,3,x,stereo=True)
  d.count=0;run(d,3,x,stereo=True);on=d.count
  lv[3][0]=0;d.mail([DEFAULT]*8,lv);[run(d,3,x,stereo=True) for _ in range(150)] # fade out (about 90 ms), then bypass
  d.count=0;run(d,3,x,stereo=True);off=d.count
  d.count=0;run(d,2,x,stereo=True);none=d.count
  per=(on-none)/64.0
  print('\nLadder cost (Unicorn instructions): stereo 64-frame block %d, all Track FX off %d -> %.1f instructions per stereo frame; '
        'Ladder off after fade: %d (bypass)'%(on,none,per,off))
  s.assertLess(per,140,'per-frame budget (2 % of 480 MHz = 200 cycles/frame at 48 kHz)')
  s.assertLess(off-none,200,'Ladder off costs only the check')
 def test_silence_gate(s):
  """cpu1: Ladder on, the strip falls silent WITHOUT the native silence flag (synth tracks): once rung out, a silent block
  costs only the input check; the first non-silent sample processes again (output identical to a fresh run)."""
  d=Dev();lv=[list(LDEF) for _ in range(8)];lv[3]=[1,800,60,40,50,200,50,100];d.mail([DEFAULT]*8,lv)
  x=tone(110,64)*5;z=np.zeros(64,np.float32);run(d,3,x,stereo=True)
  d.count=0;run(d,3,x,stereo=True);on=d.count
  for _ in range(400):run(d,3,z,stereo=True)   # ring out
  d.count=0;o=run(d,3,z,stereo=True);sil=d.count
  d.count=0;run(d,2,z,stereo=True);none=d.count
  print('\nsilent block with the Ladder on, no native flag: %d instructions (sounding block %d, Track FX off %d)'%(sil,on,none))
  s.assertTrue(np.all(o==0))
  s.assertLess(sil-none,(on-none)//4,'a rung-out silent block must cost far less than processing')
  y=run(d,3,x,stereo=True);s.assertGreater(rms(y),0.0)
if __name__=='__main__':
 print('m7core.bin (filters + tf2 + seqfx): %d B + %d B bss'%(R['size'],R['bss']))
 unittest.main(verbosity=2)
