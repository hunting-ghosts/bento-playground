"""p171 synthlock: P14/P15 melodic note locks on Wavetable (18) / Granular (19) voices, m7core on 1.7.1 (Unicorn).
  python3 tools/port171/test_m7core_mellock171.py      (TREE171 = translated tree, STOCK171 = stock 1.7.1 bento1.bin;
  BENTO_FULL171 = a finished full build dir: additionally its bento1.bin with a freshly built m7core.bin)

Hardware exp3k: melodic locks audible on Multisample, not on Wavetable/Granular. Cause (found here): build_m7core.py
linked RES_m7c_eval_original (the resident replay of the native parameter evaluator entry 080A5F60, called by mel_apply,
L3 and plock) with the resident layout of the DEFAULT writes() flags, while the full build's image has the 'full' layout
(m7c_reset / m7c_malloc* move it): 080DF778 = veneer m7c_v42 (p15_prepare) instead of 080DF7C8. Every evaluated lock ran
the Mixer snapshot adapter + stock 0805D800 instead of the evaluator and kept the unlocked value. Fix: m7core171.
resident_of(image) (byte-exact match of the image's resident part, replays checked). The module is built here the way
full_exp3k.sh does it: build_m7core.py in a fresh process, against an image patched with writes(full=True).

Native path, all real patched 1.7.1 code: mel_pending (the 'accepted' adapter's call) -> native note-on 08061920 ->
router post 080A45A0 -> queue push 080678A0 (hook 'queue': lock_queue + mel_queue tag the 0x12 record) -> queue pop
08067840 -> generic note entry 08081360 (hook p14_note) -> voice capture 0807E876 (hook p14_capture, mel_attach) on a root
built by the native Wavetable (080A03E0) / Granular (080A0260) constructor; per-voice context through the p14_ctx bl site
0807CFCE (render callee stubbed), Level through the p14_gain site 0807D964 with a native-layout buffer, Filter / Resonance /
Filter 2 / Resonance 2 through the patched evaluator entry 080A5F60 on the voice's own parameters, Env 1 Decay / Release
through the native envelope phase code (0808AF34.., 0808B280: hooks p15_env7 / p15_env9), Delay / Reverb sends through
the P15 send functions (isolated voice buffer -> locked submix with the native lock gain). Each target: the value lands on
the locked voice, another voice keeps the track value, and the next unlocked note on the same voice is back at the track
value. Not covered: the real audio render (oscillators), the Mixer bus mix (test_melodic_targets.py on 1.6.x), the M4.
Nothing here is hardware-tested. GPL-3.0-or-later."""
import os,sys,struct,unittest,tempfile,subprocess,json
from pathlib import Path
from unicorn import *
from unicorn.arm_const import *
H=Path(__file__).resolve().parent;sys.path.insert(0,str(H));sys.path.insert(0,str(H/'m7core'))
import m7core171 as M,build_m7core as BM,modules
TREE=os.environ.get('TREE171','work/p171/tree')
STOCK=Path(os.environ.get('STOCK171','fw171/bento1.bin')).read_bytes();B=0x08040000
def build(img,tag):
 """image + m7core.bin (all modules) built like full_exp3k.sh: build_m7core.py as its own process"""
 t=Path(tempfile.mkdtemp(prefix='m7ml_%s_'%tag));(t/'img.bin').write_bytes(img)
 env=dict(os.environ,M7CORE_KEEP_ELF=str(t/'m7.elf'),PATH='clangbin:'+os.environ.get('PATH',''))
 r=subprocess.run([sys.executable,str(H/'m7core/build_m7core.py'),'--image',str(t/'img.bin'),'--out',str(t/'m7core.bin'),'--tree',TREE,
                   *sum((['--module',m] for m in modules.ALL),[])],cwd=str(H/'m7core'),env=env,capture_output=True,text=True)
 assert r.returncode==0,r.stdout[-2000:]+r.stderr[-2000:]
 return dict(img=img,mod=(t/'m7core.bin').read_bytes(),sym=BM.elf_symbols(t/'m7.elf'),res=M.resident_of(img)[1],line=r.stdout.strip().splitlines()[-1])
_CACHE={}
def variant(name):
 if name not in _CACHE:
  if name=='full':_CACHE[name]=build(bytes(M.apply(STOCK,M.writes(STOCK,full=True))),'full')
  else:_CACHE[name]=build(Path(os.environ['BENTO_FULL171'],'bento1.bin').read_bytes(),'real')
 return _CACHE[name]
RET=0x20030000;EUC=0x24041fc0;BANK=0xc6000000;MEL=0xc6100000;OWNER=0xab01;HANDLE=101
WT,GRAN=0x080a03e0,0x080a0260
ROOT=0xc5000000;SEQ=0xc5040000;ROUTER=0xc5060000;QUEUE=0xc5070000;CLOCK=0xc5080000;REC=0x20020000
EVAL=0x080a5f60;F,RS,F2,R2=0x5c4,0x60c,0x69c,0x6e4
def lw(k,v):return 0x51000000|k<<16|v
class Dev:
 def __init__(s,v,ctor=WT):
  s.V=v;u=s.u=Uc(UC_ARCH_ARM,UC_MODE_THUMB);u.ctl_set_cpu_model(UC_CPU_ARM_MAX)
  u.reg_write(UC_ARM_REG_C1_C0_2,0xf<<20);u.reg_write(UC_ARM_REG_FPEXC,0x40000000)
  u.mem_map(0,0x10000);u.mem_map(0x08000000,0x200000);u.mem_write(B,v['img'])
  for a,n in ((0x20000000,0x40000),(0x24000000,0x80000),(0x30000000,0x40000),(0xc1000000,0x100000),(0xc5000000,0x100000),
              (0xc6000000,0x200000),(0xe0000000,0x100000)):u.mem_map(a,n)
  u.mem_write(RET,b'\x00\xbf'*8);u.mem_write(0xe000ed14,struct.pack('<I',1<<16))
  s.call(M.MPU_SETUP)
  u.mem_write(0xc1000000,v['mod']);u.mem_write(0x2404a700,struct.pack('<4I',0x4c44374d,1,0xc1000000,len(v['mod'])));s.call(v['res']['m7c_poll'])
  assert s.r(0x2404a724)==2,('m7core.bin not loaded',hex(s.r(0x2404a724)),hex(s.r(0x2404a728)))
  s.w(0x24000164,0xc5800000);s.w(0x24000160,0x00700000)          # M7 allocator art 3 (voices of the root)
  s.call(ctor,ROOT);s.w(ROOT+12,HANDLE);u.mem_write(ROOT+0x161,b'\1')   # +161: polyphonic (0 = mono: one voice retriggered)
  s.voices=[s.r(ROOT+0x14+4*i) for i in range(10 if ctor==WT else 6)]
  # M4 side (fixture): EuControl -> EuBank.reserved[0] = MelAudio (+ MelSends), the synth track registered as owner
  u.mem_write(EUC,struct.pack('<4I',0x324c5545,BANK,0xb400,0));s.w(BANK+16,MEL)
  s.w(MEL,2);s.w(MEL+4,OWNER);s.w(MEL+0x1480,MEL+0x1500)
  s.w(SEQ+12,OWNER);u.mem_write(SEQ+0x10,struct.pack('<H',HANDLE));s.w(SEQ+0x86dc,0xffffff00);u.mem_write(SEQ+0x86d1,b'\0\1')
  s.w(ROUTER,CLOCK);s.w(ROUTER+4,QUEUE);s.w(ROUTER+8,HANDLE);s.w(ROUTER+12,0);s.w(ROUTER+0x508,1)
  s.f(CLOCK+0x18,120);s.f(CLOCK+0x14c,.5)
  u.hook_add(UC_HOOK_CODE,lambda uc,a,n,x:uc.reg_write(UC_ARM_REG_PC,uc.reg_read(UC_ARM_REG_LR)),begin=0x080a4220,end=0x080a4220) # 1.7.1 note log: not needed
 def w(s,a,v):s.u.mem_write(a,struct.pack('<I',v&0xffffffff))
 def r(s,a):return struct.unpack('<I',s.u.mem_read(a,4))[0]
 def f(s,a,v=None):
  if v is None:return struct.unpack('<f',s.u.mem_read(a,4))[0]
  s.u.mem_write(a,struct.pack('<f',v))
 def call(s,fn,*args,fp=None,s1=None,stack=()):
  for i,v in enumerate(args):s.u.reg_write(UC_ARM_REG_R0+i,v&0xffffffff)
  sp=0x2003f000-4*len(stack)
  for i,v in enumerate(stack):s.w(sp+4*i,v)
  for reg,val in ((UC_ARM_REG_S0,fp),(UC_ARM_REG_S1,s1)):
   if val is not None:s.u.reg_write(reg,struct.unpack('<I',struct.pack('<f',val))[0])
  s.u.reg_write(UC_ARM_REG_SP,sp);s.u.reg_write(UC_ARM_REG_LR,RET|1);s.u.emu_start(fn|1,RET,count=20_000_000)
  return s.u.reg_read(UC_ARM_REG_R0)
 def at(s,start,stop,regs):
  """run patched stock code from `start` to `stop` with the given registers (a hook site)"""
  for k,v in regs.items():s.u.reg_write(k,v)
  s.u.emu_start(start|1,stop,count=20_000_000)
 def sym(s,n):return s.V['sym'][n]
 def mel(s,off):return s.r(MEL+off)
 def note(s,word,pitch=60):
  """one sequencer note through the native chain; returns the voice the native note entry started"""
  before=[s.u.mem_read(v,1)[0] for v in s.voices]
  s.call(s.sym('mel_pending'),SEQ,ROUTER,0,word)
  s.call(0x08061920,SEQ,pitch,100,0x7f,stack=[0,ROUTER])
  assert s.r(QUEUE+0x600)==1;rec=bytes(s.u.mem_read(QUEUE,24))
  assert s.call(0x08067840,QUEUE,0,REC)==1;s.w(QUEUE+0x600,0)
  s.call(0x08081360,ROOT,REC,ROUTER,fp=0.0,s1=0.5)
  s.call(s.sym('mel_pending_clear'))
  started=[v for v,b in zip(s.voices,before) if not b and s.u.mem_read(v,1)[0]]
  assert len(started)==1,started
  return started[0],rec
 def context(s,voice):
  """the p14_ctx bl site (per-voice render call; the render itself is stubbed)"""
  hit=[];h=s.u.hook_add(UC_HOOK_CODE,lambda uc,a,n,x:(hit.append(uc.reg_read(UC_ARM_REG_LR)),uc.emu_stop()),begin=0x0807d7c0,end=0x0807d7c0)
  sp=0x2003e000;s.u.mem_write(sp,bytes(0x40))
  s.at(0x0807cfce,0x0807cfd2,{UC_ARM_REG_R0:ROOT,UC_ARM_REG_R1:voice,UC_ARM_REG_SP:sp});s.u.hook_del(h)
  assert hit==[0x0807cfd3],hit   # reached the stock render call with the site's return address
 def leave(s):
  """the p14_leave site (end of one voice): context cleared"""
  s.at(0x0807cfd2,0x0807cfa0,{UC_ARM_REG_SP:0x2003e000})
 def evaluate(s,voice,off):
  s.call(EVAL,voice+off);return s.f(voice+off+0x3c)
 def level(s,voice,samples):
  buf=0x20027000;L=0x20028000;R=0x20029000;n=len(samples)
  s.u.mem_write(buf,struct.pack('<5I',1024,n,L,R,0x100))
  s.u.mem_write(L,struct.pack('<%df'%n,*samples));s.u.mem_write(R,struct.pack('<%df'%n,*samples))
  s.at(0x0807d964,0x0807d968,{UC_ARM_REG_R4:voice,UC_ARM_REG_R5:ROOT,UC_ARM_REG_R7:buf,UC_ARM_REG_SP:0x2003e000})
  return struct.unpack('<%df'%n,s.u.mem_read(L,4*n)),struct.unpack('<%df'%n,s.u.mem_read(R,4*n))
 def free(s,voice):s.u.mem_write(voice,b'\0')    # the voice finished (native: active byte +0 cleared)
class Base:
 V='full'
 def dev(s,ctor=WT):return Dev(variant(s.V),ctor)
 def test_build(s):
  v=variant(s.V);print('\n  [%s] %s'%(s.V,v['line']))
  s.assertLessEqual(len(v['mod']),0x20000)
 def test_eval_original_is_the_image_replay(s):
  """the module's evaluator call goes to the resident replay of THIS image (the bug: m7c_v42 / p15_prepare)"""
  v=variant(s.V);d=Dev(v);tr=[]
  h=d.u.hook_add(UC_HOOK_CODE,lambda uc,a,n,x:tr.append(a),begin=0x08040000,end=0x080e0000)
  voice,_=d.note(lw(4,1500));d.context(voice);d.evaluate(voice,F);d.u.hook_del(h)
  r=v['res']['m7c_eval_original']&~1
  s.assertIn(r,tr,'resident evaluator replay runs');s.assertNotIn(0x0805d800,tr,'no Mixer gain call from a lock evaluation')
 def test_native_chain_tags_and_captures(s):
  for ctor in (WT,GRAN):
   d=s.dev(ctor);word=lw(4,1500);voice,rec=d.note(word)
   s.assertEqual(rec[:4],bytes([0x12,0xb8,0x4c,0x4d]),'queue record tagged (mel_queue)');s.assertEqual(struct.unpack_from('<I',rec,20)[0],word)
   s.assertEqual((d.mel(72),d.mel(76)),(ROOT,word),'generic note capture (mel_note)')
   e=[struct.unpack('<10I',d.u.mem_read(MEL+128+40*i,40)) for i in range(128)];e=[x for x in e if x[0]]
   s.assertEqual([(x[0],x[1],x[2],x[4]) for x in e],[(voice,ROOT,word,word)],'voice entry (mel_attach)')
 def check_eval(s,ctor,off,kind,value,expect):
  d=s.dev(ctor);base=None
  a,_=d.note(0);d.context(a);base=d.evaluate(a,off);d.leave();d.free(a)
  voice,_=d.note(lw(kind,value));other,_=d.note(0,62)
  d.context(voice);got=d.evaluate(voice,off);d.leave()
  s.assertAlmostEqual(got,expect,places=5,msg='locked value on the locked voice (kind %d)'%kind)
  s.assertNotAlmostEqual(base,expect,places=3)
  d.context(other);s.assertAlmostEqual(d.evaluate(other,off),base,places=6,msg='other voice keeps the track value');d.leave()
  d.free(voice);again,_=d.note(0,64);s.assertEqual(again,voice,'fixture: the free voice is reused')
  d.context(again);s.assertAlmostEqual(d.evaluate(again,off),base,places=6,msg='after the note: track value again');d.leave()
 def test_filter(s):
  for ctor in (WT,GRAN):s.check_eval(ctor,F,4,1500,.5)
 def test_resonance(s):
  for ctor in (WT,GRAN):s.check_eval(ctor,RS,5,750,.75)
 def test_filter2(s):s.check_eval(WT,F2,30,500,.5)
 def test_resonance2(s):s.check_eval(WT,R2,31,750,.75)
 def test_mono_retrigger_returns_to_the_track_value(s):
  d=s.dev();d.u.mem_write(ROOT+0x161,b'\0');a,_=d.note(0);d.context(a);base=d.evaluate(a,F);d.leave()
  for word,expect in ((lw(4,1500),.5),(0,base),(lw(4,1800),.8),(0,base)):
   d.call(d.sym('mel_pending'),SEQ,ROUTER,0,word);d.call(0x08061920,SEQ,60,100,0x7f,stack=[0,ROUTER])
   d.call(0x08067840,QUEUE,0,REC);d.w(QUEUE+0x600,0);d.call(0x08081360,ROOT,REC,ROUTER,fp=0.0,s1=0.5)
   s.assertEqual([d.u.mem_read(v,1)[0] for v in d.voices[:2]],[1,0],'mono: the same voice')
   d.context(a);s.assertAlmostEqual(d.evaluate(a,F),expect,places=5);d.leave()
 def test_level(s):
  for ctor in (WT,GRAN):
   d=s.dev(ctor);voice,_=d.note(lw(1,900));other,_=d.note(0,62)    # 900 -> -6 dB
   d.context(voice);l,r=d.level(voice,[1.,-.5,.25]);d.leave()
   g=10**(-6/20);s.assertAlmostEqual(l[0],g,places=5);s.assertAlmostEqual(r[1],-.5*g,places=5)
   d.context(other);s.assertEqual(d.level(other,[1.,-.5,.25]),((1.,-.5,.25),)*2,'other voice untouched');d.leave()
   d.free(voice);again,_=d.note(0,64);s.assertEqual(again,voice)
   d.context(again);s.assertEqual(d.level(again,[1.,.5]),((1.,.5),)*2,'after the note: unscaled');d.leave()
 def test_pan(s):
  for ctor in (WT,GRAN):
   d=s.dev(ctor);a,_=d.note(0);base=d.f(a+0x18);d.free(a)
   voice,_=d.note(lw(3,500));s.assertAlmostEqual(d.f(voice+0x18),.25,places=6,msg='voice-local pan (-50 %)')
   other,_=d.note(0,62);s.assertEqual(d.f(other+0x18),base,'other voice: track pan')
   d.free(voice);again,_=d.note(0,64);s.assertEqual(again,voice);s.assertEqual(d.f(again+0x18),base,'after the note: track pan')
 def env(s,d,voice,kind):
  """Env 1 phase entry (native): the value the evaluator call at the hooked bl returns (s0)"""
  e=voice+0x184;got=[]
  ra=0x0808af3e if kind==7 else 0x0808b2b2
  h=d.u.hook_add(UC_HOOK_CODE,lambda uc,a,n,x:got.append(struct.unpack('<f',struct.pack('<I',uc.reg_read(UC_ARM_REG_S0)))[0]),begin=ra,end=ra)
  if kind==7:d.at(0x0808af34,0x0808af46,{UC_ARM_REG_R4:e,UC_ARM_REG_SP:0x2003e000})
  else:d.u.mem_write(e+4,b'\x03');d.f(e+0x28,.8);d.call(0x0808b280,e)
  d.u.hook_del(h);assert len(got)==1,got;return got[0]
 def check_env(s,kind,value,expect):
  for ctor in (WT,GRAN):
   d=s.dev(ctor);a,_=d.note(0);base=s.env(d,a,kind);d.free(a)
   voice,_=d.note(lw(kind,value));other,_=d.note(0,62)
   s.assertAlmostEqual(s.env(d,voice,kind),expect,places=5,msg='own Env 1 value (kind %d)'%kind)
   s.assertNotAlmostEqual(base,expect,places=3)
   s.assertAlmostEqual(s.env(d,other,kind),base,places=6,msg='other voice: track envelope')
   d.free(voice);again,_=d.note(0,64);s.assertEqual(again,voice)
   s.assertAlmostEqual(s.env(d,again,kind),base,places=6,msg='after the note: track envelope')
 def test_decay(s):s.check_env(7,500,.5)
 def test_release(s):s.check_env(9,750,.75)
 def check_send(s,kind,value):
  d=s.dev();S=d.r(MEL+0x1480);n=16
  voice,_=d.note(lw(kind,value));other,_=d.note(0,62)
  self_act=(d.mel(104)>>8)&255;s.assertEqual(self_act,1,'one note with a send lock')
  d.w(ROOT+0x284,0);bus=0;inp=ROUTER+0x5ac+bus*20
  d.u.mem_write(inp,struct.pack('<5I',1024,n,0x2002a000,0x2002b000,0x100))
  d.call(d.sym('mel_send_begin'),ROOT,ROUTER);cur=d.r(S)
  s.assertTrue(cur,'send track active')
  T=S+16+(cur-1)*(32+24+112+4*4*(5+2048))
  unl=lambda j:T+168+j*4*(5+2048);lck=lambda j:T+168+(2+j)*4*(5+2048)
  def play(v,x):
   dst=d.call(d.sym('mel_send_voice'),ROOT,v,inp);s.assertNotEqual(dst,inp,'isolated voice buffer')
   d.u.mem_write(d.r(dst+8),struct.pack('<%df'%n,*[x]*n));d.u.mem_write(d.r(dst+12),struct.pack('<%df'%n,*[x]*n))
   d.call(d.sym('mel_send_voice_end'))
  play(voice,1.0);play(other,0.5)
  j=0 if kind==10 else 1
  g=struct.unpack('<f',struct.pack('<I',d.call(d.sym('lock_gain'),value)))[0]
  first=lambda b:d.f(d.r(b+8))
  s.assertAlmostEqual(first(lck(j)),g,places=5,msg='locked voice in the locked submix with its own send level')
  s.assertAlmostEqual(first(unl(j)),.5,places=6,msg='unlocked voice keeps the track send');s.assertAlmostEqual(first(lck(1-j)),0,places=6)
  s.assertAlmostEqual(first(unl(1-j)),1.5,places=6,msg='the other send: both voices at the track level')
  d.call(d.sym('mel_send_end'),ROOT)
  d.free(voice);again,_=d.note(0,64);s.assertEqual(again,voice);s.assertEqual((d.mel(104)>>8)&255,0,'after the note: no send lock left')
 def test_delay_send(s):s.check_send(10,250)
 def test_reverb_send(s):s.check_send(11,800)
class Full(Base,unittest.TestCase):V='full'
@unittest.skipUnless(os.environ.get('BENTO_FULL171'),'BENTO_FULL171 not set')
class Real(Base,unittest.TestCase):V='real'
if __name__=='__main__':unittest.main(verbosity=2)
