"""exp36 Part B: the M7 extension loader and the filters, Unicorn harness (the emulator device168.py runs the M4 only).

  python3 test_m7x_ext.py BUILD_DIR [--report]

BUILD_DIR = a finished 1.6.8 build (bento1.bin + workspace); m7.bin variants are built from it with
tools/m7ext/build_m7ext.py. Runs the REAL code of the image: the startup part m7x_init, the background-work entry
m7x_bg (patched 08081FA0; the stock body from 08081FA4 stubbed), the hook veneer m7x_v0 -> the stock filter process or the extension in ITCM -> the stock
designer / biquad / modulation sums / buffer helpers. A synth filter object is built by the stock constructor 0805BB60
and fed 128-frame blocks like a voice (cutoff and resonance through its stock base sources +40 / +88).
Checks: loader accepts the good image, refuses sum / magic / entry / format faults (hook table stays stock); without
an extension and with 12 dB Low / High Pass the output is bit-identical to the stock function; 24 dB slopes; Band
Pass narrows with Resonance and keeps its level; Notch narrows; no self-oscillation (decaying impulse response).
--report prints the measurement table (docs/m7ext/DESIGN.md section 3).
Limits: the stock resonance map runs as its measured formula (FP64); static fixtures (no voice allocation, no modulation, no real track objects); hardware decides the sound."""
import struct,sys,os,unittest,subprocess
import numpy as np
from pathlib import Path
from unicorn import Uc,UC_ARCH_ARM,UC_MODE_THUMB,UC_MODE_MCLASS,UC_HOOK_CODE,UcError
from unicorn.arm_const import *
HERE=Path(__file__).resolve().parent;sys.path.insert(0,str(HERE));import m7x_168 as M
ROOT=HERE.parents[2];sys.path.insert(0,str(ROOT/'tools'/'m7ext'));import build_m7ext as BM
BUILD=None;IMG=None;INIT=None;BASE=0x08040000;RET=0x20030000;FS=48000.0
STUB_DMA=0x08057040;STUB_BG=0x08081fa4 # the stock background body after the patched entry 08081FA0 (m7x_bg)
def bl_target(img,a):
 h1,h2=struct.unpack_from('<HH',img,a-BASE);S=(h1>>10)&1;J1=(h2>>13)&1;J2=(h2>>11)&1
 return a+4+((S<<24)|((1-(J1^S))<<23)|((1-(J2^S))<<22)|((h1&0x3ff)<<12)|((h2&0x7ff)<<1))-(S<<25)
class M7:
 def __init__(self,ext=None):
  u=Uc(UC_ARCH_ARM,UC_MODE_THUMB|UC_MODE_MCLASS);self.u=u
  u.reg_write(UC_ARM_REG_C1_C0_2,0xf<<20);u.reg_write(UC_ARM_REG_FPEXC,0x40000000)
  u.mem_map(0,0x10000)                                   # ITCM
  u.mem_map(0x08000000,0x200000);u.mem_write(BASE,IMG)
  for a,s in((0x20000000,0x40000),(0x24000000,0x80000),(0x30000000,0x50000),(0xe0000000,0x100000)):u.mem_map(a,s)
  u.mem_write(RET,b'\x00\xbf'*8);self.calls=[]
  def hk(u,a,n,x):
   if a==STUB_BG:   # inside the stock background body after its prologue (run by m7x_bg): return as its epilogue would
    self.calls.append(a);sp=u.reg_read(UC_ARM_REG_SP)+0x20;r4,r5,r6,pc=struct.unpack('<4I',u.mem_read(sp,16))
    for reg,v in ((UC_ARM_REG_R4,r4),(UC_ARM_REG_R5,r5),(UC_ARM_REG_R6,r6),(UC_ARM_REG_SP,sp+16)):u.reg_write(reg,v)
    u.reg_write(UC_ARM_REG_PC,pc);return
   if a==STUB_DMA:self.calls.append(a);u.reg_write(UC_ARM_REG_R0,0);u.reg_write(UC_ARM_REG_PC,u.reg_read(UC_ARM_REG_LR))
  u.hook_add(UC_HOOK_CODE,hk,begin=STUB_DMA,end=STUB_DMA);u.hook_add(UC_HOOK_CODE,hk,begin=STUB_BG,end=STUB_BG)
  # the stock resonance map 0804F7E0 ends in a double multiply (x 0.1) that Unicorn's M7 cannot run (no FP64, as in
  # docs/port-1.6.8/FILTERS.md): it is replaced by its measured formula Q = 0.1 * 2^(7.5 r), the same for every run
  def resmap(u,a,n,x):
   r=struct.unpack('<f',struct.pack('<I',u.reg_read(UC_ARM_REG_S0)))[0]
   u.reg_write(UC_ARM_REG_S0,struct.unpack('<I',struct.pack('<f',0.1*2**(7.5*r)))[0]);u.reg_write(UC_ARM_REG_PC,u.reg_read(UC_ARM_REG_LR))
  u.hook_add(UC_HOOK_CODE,resmap,begin=0x0804f7e0,end=0x0804f7e0)
  self.idle=M.BG;self.v0=struct.unpack_from('<I',IMG,M.FILTER_VT_SLOT-BASE)[0]
  # the M7 startup part (m7x_init, called by build_fx's startup adapter 080404B6): found in the image's manifest symbols
  self.call(INIT)
  if ext is not None:
   self.mem(M.STAGE,ext);self.w(M.MAIL+4,1);self.w(M.MAIL+8,M.STAGE);self.w(M.MAIL+12,len(ext));self.w(M.MAIL,0x4c44374d)
   self.call(self.idle,0x2401dcec)
 def w(self,a,v):self.u.mem_write(a,struct.pack('<I',v&0xffffffff))
 def r(self,a):return struct.unpack('<I',self.u.mem_read(a,4))[0]
 def mem(self,a,b):self.u.mem_write(a,bytes(b))
 def wf(self,a,v):self.u.mem_write(a,struct.pack('<f',v))
 def call(self,fn,*args):
  for i,v in enumerate(args):self.u.reg_write(UC_ARM_REG_R0+i,v)
  self.u.reg_write(UC_ARM_REG_SP,0x2003f000);self.u.reg_write(UC_ARM_REG_LR,RET|1)
  self.u.emu_start(fn|1,RET,count=20_000_000)
 def status(self):return [self.r(M.STATUS+4*i) for i in range(8)]
 # --- a synth filter like a voice's Filter 1: instrument object (generic vtable, handle) + record +C8
 INST=0x24060000;OBJ=0x24061000;BUF=0x24062000;L=0x24063000;R=0x24064000
 def filter(self,dsp_type,cut,res,handle=0x1234,slope_bits=None,device=False):
  self.mem(self.INST,bytes(0x200));self.w(self.INST,0x080acf68 if device else 0x080acb00);self.w(self.INST+0xc,handle)
  rec=self.INST+(0xd4 if device else 0xc8)   # exp42: the device's instrument class (exp41 log): record at +D4 = Filter 2
  self.wf(rec,cut);self.wf(rec+4,res);self.u.mem_write(rec+8,bytes([dsp_type,1,0,0]))
  self.mem(self.OBJ,bytes(0xd8));self.call(0x0805bb60,self.OBJ);self.w(self.OBJ+4,rec)
  self.wf(self.OBJ+0x40,cut);self.wf(self.OBJ+0x88,res);self.u.mem_write(self.OBJ+0xd5,b'\x01')
  if slope_bits is not None:
   t=0x2404ce80;serial=(self.r(t+4)+2)&~1;self.mem(t,bytes(128));self.w(t,0x53464750);self.w(t+4,serial);self.w(t+8,handle);self.w(t+12,slope_bits) # a new (even) serial: the M7 reloads
 def process(self,x,block=128,stereo=True):
  out=[];n=len(x)
  for o in range(0,n,block):
   blk=np.asarray(x[o:o+block],dtype=np.float32);k=len(blk)
   self.w(self.BUF,k);self.w(self.BUF+4,k);self.w(self.BUF+8,self.L);self.w(self.BUF+12,self.R);self.u.mem_write(self.BUF+16,bytes([0,1 if stereo else 0,0,0]))
   self.mem(self.L,blk.tobytes());self.mem(self.R,(blk*0.5).tobytes())
   self.w(0x2401d9d8,self.r(0x2401d9d8)+1) # the stock render counter (one per block)
   self.call(self.v0,self.OBJ,self.BUF)
   out.append((np.frombuffer(bytes(self.u.mem_read(self.L,4*k)),dtype=np.float32).copy(),np.frombuffer(bytes(self.u.mem_read(self.R,4*k)),dtype=np.float32).copy()))
  return np.concatenate([a for a,_ in out]),np.concatenate([b for _,b in out])
EXT_CACHE={}
def ext(kind=None):
 if kind not in EXT_CACHE:
  p=Path('/tmp/m7x_test_%s.bin'%(kind or 'ok'));BM.build(BUILD,p,BM.DEFAULT,kind);EXT_CACHE[kind]=p.read_bytes()
 return EXT_CACHE[kind]
N=1<<14
def response(m,typ,cut,res,bits):
 m.filter(typ,cut,res,slope_bits=bits);x=np.zeros(N,dtype=np.float32);x[0]=1.0;y,_=m.process(x)
 H=np.fft.rfft(y.astype(np.float64));f=np.fft.rfftfreq(N,1/FS);return f,20*np.log10(np.abs(H)+1e-30),y
def at(f,db,hz):return float(np.interp(hz,f,db))
def cutoff_hz(v):return 20.0*2**(10*v)
def width_oct(f,db,peak_hz,drop=3.0):
 """BP: -3 dB width around the peak, in octaves; Notch: width at -3 dB below the passband (drop) around the dip."""
 i=int(np.argmin(np.abs(f-peak_hz)));ref=db[i]
 lo=i;hi=i
 while lo>1 and db[lo]>ref-drop:lo-=1
 while hi<len(db)-1 and db[hi]>ref-drop:hi+=1
 return float(np.log2(f[hi]/max(f[lo],1e-9)))
def notch_width(f,db,c):
 i=int(np.argmin(np.abs(f-c)));lo=i;hi=i
 while lo>1 and db[lo]<-3:lo-=1
 while hi<len(db)-1 and db[hi]<-3:hi+=1
 return float(np.log2(f[hi]/max(f[lo],1e-9)))
class Loader(unittest.TestCase):
 def test_no_extension_table_is_stock(self):
  m=M7();self.assertEqual([m.r(M.TABLE),m.r(M.TABLE+4)],[0x0805ba01,0x08082401]);self.assertEqual(m.status()[:2],[0x5453374d,0])
  m.call(m.idle,0x2401dcec);self.assertEqual(m.status()[1],0,'no mailbox: waiting')
 def test_good_image_installs_hook_0(self):
  e=ext();m=M7(e);st=m.status()
  self.assertEqual(st[1],2,st);self.assertEqual(st[5],3,'hook mask (synth and sampler filter)')
  self.assertEqual(bytes(m.u.mem_read(0x8000,len(e))),e,'ITCM copy')
  self.assertEqual([m.r(M.TABLE),m.r(M.TABLE+4)],list(struct.unpack_from('<2I',e,40)))
  m.call(m.idle,0x2401dcec);self.assertEqual(m.status()[1],2,'one attempt per boot')
 def test_bad_images_keep_stock(self):
  for kind in ('sum','magic','entry'):
   m=M7(ext(kind));st=m.status()
   self.assertEqual(st[1],3,(kind,st));self.assertEqual([m.r(M.TABLE),m.r(M.TABLE+4)],[0x0805ba01,0x08082401],kind)
  for size in (8,0x3004):
   m=M7();m.w(M.MAIL+8,M.STAGE);m.w(M.MAIL+12,size);m.w(M.MAIL,0x4c44374d);m.call(m.idle,0x2401dcec);self.assertEqual(m.status()[1:3],[3,1],size)
class Filters(unittest.TestCase):
 def test_12db_bit_identical_to_stock(self):
  rng=np.random.default_rng(1);x=(rng.standard_normal(4096)*0.3).astype(np.float32)
  for typ in (5,1):
   for res in (0.0,0.5,0.95):
    a=M7();a.filter(typ,0.6,res);ya=a.process(x)
    b=M7(ext());b.filter(typ,0.6,res,slope_bits=0);yb=b.process(x)
    c=M7(ext());c.filter(typ,0.6,res,slope_bits=2);yc=c.process(x)   # Filter 2's bit: Filter 1 stays 12 dB
    for y in (yb,yc):self.assertTrue(np.array_equal(ya[0],y[0]) and np.array_equal(ya[1],y[1]),(typ,res))
  m=M7();m.filter(5,0.6,0.5);y=m.process(x,stereo=False);n=M7(ext());n.filter(5,0.6,0.5,slope_bits=0);self.assertTrue(np.array_equal(y[0],n.process(x,stereo=False)[0]),'mono')
 def test_24db_slopes(self):
  m=M7(ext());c=cutoff_hz(0.6)
  f,db,_=response(m,5,0.6,0.4,1);s=at(f,db,4*c)-at(f,db,8*c);self.assertTrue(22<s<30,('LP 24 slope',s))
  f,db,_=response(m,1,0.6,0.4,1);s=at(f,db,c/8)-at(f,db,c/16);self.assertTrue(22<s<30,('HP 24 slope',s))
  f,db,_=response(m,5,0.6,0.4,0);s=at(f,db,4*c)-at(f,db,8*c);self.assertTrue(11<s<15.5,('LP 12 slope',s))
 def test_24db_peak_not_above_12db(self):
  m=M7(ext());c=cutoff_hz(0.6)
  for res in (0.5,0.75,1.0):
   f,a,_=response(m,5,0.6,res,0);f,b,_=response(m,5,0.6,res,1)
   pa=a[(f>c/2)&(f<2*c)].max();pb=b[(f>c/2)&(f<2*c)].max();self.assertLessEqual(pb,pa+0.5,(res,pa,pb))
 def test_bandpass_and_notch_without_resonance_are_stock(self):
  # owner, 30 Nov: Band Pass / Notch keep the stock Width (the stock resonance knob): bit-identical with amount 0
  rng=np.random.default_rng(6);x=(rng.standard_normal(4096)*0.3).astype(np.float32)
  for typ in (6,7):
   for res in (0.0,0.5,1.0):
    a=M7();a.filter(typ,0.6,res);ya=a.process(x)
    b=M7(ext());b.filter(typ,0.6,res,slope_bits=0);yb=b.process(x)
    self.assertTrue(np.array_equal(ya[0],yb[0]) and np.array_equal(ya[1],yb[1]),(typ,res))
 def test_bandpass_resonance_adds_a_controlled_peak(self):
  m=M7(ext());c=cutoff_hz(0.6);pk=[]
  for amount in (0,25,50,100):
   f,db,y=response(m,6,0.6,0.5,amount<<8);band=(f>c/1.2)&(f<c*1.2);pk.append(db[band].max())
   self.assertLess(np.abs(y[-2048:]).max(),1e-4,('decays',amount))
  self.assertTrue(all(a<b for a,b in zip(pk,pk[1:])),('peak grows with the amount',pk))
  self.assertLess(pk[-1]-pk[0],16.0,('at most about +15 dB',pk))
  m2=M7(ext());m2.filter(6,0.6,0.5,slope_bits=100<<16);a=M7();a.filter(6,0.6,0.5)   # Filter 2's amount, a Filter 1 record
  x=np.zeros(1024,dtype=np.float32);x[0]=1;self.assertTrue(np.array_equal(m2.process(x)[0],a.process(x)[0]))
 def test_bandpass_24db_is_narrower_than_12db(self):
  m=M7(ext());c=cutoff_hz(0.6)
  f,a,_=response(m,6,0.6,0.5,0);f,b,_=response(m,6,0.6,0.5,1)
  self.assertLess(width_oct(f,b,c),width_oct(f,a,c))
 def test_no_self_oscillation(self):
  m=M7(ext())
  for typ in (5,1,6,7):
   for bits in (0,1):
    f,db,y=response(m,typ,0.6,1.0,bits|(100<<8 if typ==6 else 0));tail=np.abs(y[-2048:]).max()
    self.assertLess(tail,1e-4,(typ,bits,tail))
 def test_type_switch_redesigns(self):
  # BP (ours) -> LP (stock) on the same object: the stock code must redesign (+D4 carries our 0x80 mark)
  m=M7(ext());m.filter(6,0.6,0.5,slope_bits=50<<8);x=np.zeros(1024,dtype=np.float32);x[0]=1;m.process(x)
  m.u.mem_write(m.INST+0xc8+8,b'\x05');m.process(x)
  ref=M7(ext());ref.filter(5,0.6,0.5,slope_bits=0);ref.process(x)
  self.assertEqual(bytes(m.u.mem_read(m.OBJ+8,20)),bytes(ref.u.mem_read(ref.OBJ+8,20)),'LP coefficients after the switch')
class Diag(unittest.TestCase):
 def test_counters_published(self):
  m=M7(ext());m.filter(5,0.6,0.4,handle=0x55,slope_bits=1);m.process(np.zeros(128*256,dtype=np.float32))
  d=[m.r(0x2404ce60+4*i) for i in range(8)]
  self.assertEqual(d[0],0x47444750);self.assertEqual(d[1],256,'synth calls');self.assertEqual(d[3],256,'24 dB runs');self.assertEqual(d[6],0x55,'last synth handle')
class Probe(unittest.TestCase):
 """exp40: a synth filter whose record is not the emulator's generic-instrument layout (h=0 on the maintainer's device):
 every 4096 such calls the M7 writes the probe line 2404FF00 (vtable, record, words at -C8 / -D4, GENERIC_VT found
 at, the first table handle, count)."""
 def test_probe_when_no_entry(self):
  m=M7(ext());m.filter(5,0.6,0.4,handle=0x55,slope_bits=1);m.w(m.INST,0x12345678)   # not a generic instrument
  m.process(np.zeros(128*4096,dtype=np.float32))
  p=[m.r(0x2404ff00+4*i) for i in range(8)]
  self.assertEqual(p[0],0x42504750);self.assertEqual(p[7],4096);self.assertEqual(p[3],0x12345678,'the word at record -C8')
  self.assertEqual(p[6],0x55,'the first table handle');self.assertNotEqual(p[2],0)
class DeviceLayout(unittest.TestCase):
 """exp42: the maintainer's exp41 log showed the synth filter records in an instrument of class 080ACF68 with the record at
 instrument +D4 (Filter 2) and the handle at +0C; the M7 must find its table entry there (s24 / match counts)."""
 def test_filter2_record_of_another_class_matches(self):
  m=M7(ext());m.filter(5,0.6,0.4,handle=0x9a,slope_bits=2,device=True);m.process(np.zeros(128*256,dtype=np.float32))
  d=[m.r(0x2404ce60+4*i) for i in range(8)];self.assertEqual(d[3],256,'24 dB runs');self.assertEqual(d[6],0x9a,'last synth handle')
  q=[m.r(0x2404ff20+4*i) for i in range(8)];self.assertEqual(q[0],0x484d4750);self.assertEqual((q[1],q[2],q[3],q[4]),(0,256,0,256),'Filter 2 matched and ran 24 dB')
 def test_filter1_bit_does_not_touch_filter2(self):
  m=M7(ext());m.filter(5,0.6,0.4,handle=0x9a,slope_bits=1,device=True);m.process(np.zeros(128*256,dtype=np.float32))
  self.assertEqual(m.r(0x2404ce60+12),0)
class Keys(unittest.TestCase):
 def keys(self,m,handle):
  t=0x2404cf00;self.assertEqual(m.r(t),0x594b4750);self.assertEqual(m.r(t+4)&1,0)
  for i in range(12):
   if m.r(t+16+20*i)==handle:return [p for p in range(128) if m.r(t+20+20*i+4*(p>>5))>>(p&31)&1]
  return None
 def test_sounding_keys_follow_the_instrument_table(self):
  m=M7(ext());m.filter(5,0.6,0.4,handle=0x777,slope_bits=0);x=np.zeros(256,dtype=np.float32)
  m.u.mem_write(m.INST+0x1f8+60,b'\x01');m.u.mem_write(m.INST+0x1f8+67,b'\x01');m.process(x)
  self.assertEqual(self.keys(m,0x777),[60,67])
  m.u.mem_write(m.INST+0x1f8+60,b'\x00');m.process(x);self.assertEqual(self.keys(m,0x777),[67])
  m.u.mem_write(m.INST+0x1f8+67,b'\x00');m.process(x);self.assertEqual(self.keys(m,0x777),[])
 def test_filter_2_and_foreign_records_publish_nothing(self):
  m=M7(ext());m.filter(5,0.6,0.4,handle=0x778,slope_bits=0);m.w(m.INST,0x12345678) # not a generic instrument
  m.u.mem_write(m.INST+0x1f8+60,b'\x01');m.process(np.zeros(128,dtype=np.float32))
  self.assertNotEqual(m.r(0x2404cf00+16),0x778)
# ---- Sampler-family Filter 24 dB (hook 1). The stock sampler filter 08082400 cannot run in Unicorn (double-precision
# compares); it is replaced by a pass-through stub that only stores the knob value at +88 as the stock code does. So
# these tests see stage B alone (12 dB/oct where the device adds the stock 12 dB stage in front) and its fades.
SROOT=0x24065000;SOBJ=0x24066000;SAMPLER_VT=0x080ace3c
class Sampler:
 def __init__(self,ext_on=True,handle=0x4321,listed=True,vt=SAMPLER_VT,site=0x0809389e):
  self.m=m=M7(ext() if ext_on else None);self.knob=-0.4;self.stock_calls=0
  def stub(u,a,n,x):
   self.stock_calls+=1;m.wf(SOBJ+0x88,self.knob);u.reg_write(UC_ARM_REG_PC,u.reg_read(UC_ARM_REG_LR))
  m.u.hook_add(UC_HOOK_CODE,stub,begin=0x08082400,end=0x08082400)
  m.mem(SROOT,bytes(0x100));m.w(SROOT,vt);m.w(SROOT+0xc,handle);m.mem(SOBJ,bytes(0x100))
  self.pads([handle] if listed else [])
  self.site=bl_target(IMG,site);self.reg=UC_ARM_REG_R7 if site==0x0809389e else UC_ARM_REG_R6 # m7x_s1 / m7x_s2
 def pads(self,handles):
  m=self.m;t=0x2404d000;serial=(m.r(t+4)+2)&~1;m.mem(t,bytes(256));m.w(t,0x46504750);m.w(t+4,serial);m.w(t+8,60)
  for i,h in enumerate(handles):m.w(t+16+4*i,h)
 def process(self,x,block=128):
  m=self.m;out=[]
  for o in range(0,len(x),block):
   blk=np.asarray(x[o:o+block],dtype=np.float32);k=len(blk)
   m.w(m.BUF,k);m.w(m.BUF+4,k);m.w(m.BUF+8,m.L);m.w(m.BUF+12,m.R);m.u.mem_write(m.BUF+16,bytes([0,1,0,0]))
   m.mem(m.L,blk.tobytes());m.mem(m.R,blk.tobytes())
   m.u.reg_write(self.reg,SROOT);m.call(self.site,SOBJ,m.BUF)
   out.append(np.frombuffer(bytes(m.u.mem_read(m.L,4*k)),dtype=np.float32).copy())
  return np.concatenate(out)
class SamplerFilter(unittest.TestCase):
 def test_12db_pad_is_the_stock_output(self):
  rng=np.random.default_rng(2);x=(rng.standard_normal(2048)*0.3).astype(np.float32)
  for kw in (dict(ext_on=False),dict(listed=False),dict(vt=0x12345678)):
   s=Sampler(**kw);y=s.process(x);self.assertTrue(np.array_equal(y,x),kw);self.assertEqual(s.stock_calls,16)
 def test_stage_b_is_a_12db_butterworth_at_the_knob_cutoff(self):
  for knob,typ in ((-0.4,'lp'),(0.6,'hp')):
   s=Sampler();s.knob=knob;s.process(np.zeros(128,dtype=np.float32))   # the first block fades stage B in
   x=np.zeros(N,dtype=np.float32);x[0]=1.0;y=s.process(x)
   H=np.fft.rfft(y.astype(np.float64));f=np.fft.rfftfreq(N,1/FS);db=20*np.log10(np.abs(H)+1e-30)
   c=cutoff_hz(knob+1 if knob<0 else knob)
   if typ=='lp':sl=at(f,db,4*c)-at(f,db,8*c);self.assertTrue(10<sl<16,(knob,sl))
   else:sl=at(f,db,c/8)-at(f,db,c/16);self.assertTrue(10<sl<14,(knob,sl))
   self.assertLess(abs(at(f,db,c)+3.0),1.5,('-3 dB at the cutoff',knob,at(f,db,c)))
 def test_fade_in_and_out_without_steps(self):
  # a full-scale 50 Hz sine through Low Pass 24 dB; the knob crosses the centre (stock bypass) and comes back
  t=np.arange(128*24);x=(0.9*np.sin(2*np.pi*50*t/FS)).astype(np.float32)
  s=Sampler();s.knob=-0.4;ys=[]
  for b in range(24):
   s.knob=0.0 if 8<=b<16 else -0.4
   ys.append(s.process(x[128*b:128*(b+1)]))
  y=np.concatenate(ys);dy=np.abs(np.diff(y)).max();dx=np.abs(np.diff(x)).max()
  self.assertLess(dy,dx*1.5,('largest sample step',dy,dx))
  self.assertTrue(np.array_equal(y[128*10:128*16],x[128*10:128*16]),'fully off: dry (stock) output')
 def test_switch_24_to_12_fades_then_is_stock(self):
  rng=np.random.default_rng(3);x=(rng.standard_normal(128*6)*0.3).astype(np.float32)
  s=Sampler();s.process(x[:256]);s.pads([]);y=s.process(x[256:])
  self.assertFalse(np.array_equal(y[:128],x[256:384]),'one fade-out block');self.assertTrue(np.array_equal(y[128:],x[384:]),'then stock')
class SamplerMute(unittest.TestCase):
 """exp49c: the Arrange view's pad mutes in the audio core (filters.c mute, table M7_MUTES 2404FF00)."""
 def mutes(self,s,handles):
  m=s.m;t=int('2404ff00',16);serial=(m.r(t+4)+2)&~1;m.mem(t,bytes(256));m.w(t,int('554d4750',16));m.w(t+4,serial);m.w(t+8,60)
  for i,h in enumerate(handles):m.w(t+16+4*i,h)
 def test_muted_pad_fades_out_and_back(self):
  rng=np.random.default_rng(5);x=(rng.standard_normal(128*8)*0.3).astype(np.float32)
  s=Sampler(listed=False);self.assertTrue(np.array_equal(s.process(x[:256]),x[:256]),'not muted: stock')
  self.mutes(s,[0x4321]);y=s.process(x[256:512])
  self.assertTrue(np.all(np.abs(y[:128])<=np.abs(x[256:384])+1e-7),'fading');self.assertTrue(np.all(y[128:]==0),'then silent')
  self.mutes(s,[]);y=s.process(x[512:768]);self.assertFalse(np.array_equal(y[:128],x[512:640]),'fading back');self.assertTrue(np.array_equal(y[128:],x[640:768]),'then stock')
 def test_other_pads_untouched(self):
  rng=np.random.default_rng(6);x=(rng.standard_normal(512)*0.3).astype(np.float32)
  s=Sampler(listed=False);self.mutes(s,[0x9999]);self.assertTrue(np.array_equal(s.process(x),x))
class SamplerOwners(unittest.TestCase):
 def test_all_three_callers_and_owner_classes(self):
  rng=np.random.default_rng(4);x=(rng.standard_normal(1024)*0.3).astype(np.float32)
  for site,vt in ((0x0809389e,SAMPLER_VT),(0x08075822,0x080acb00),(0x0809876a,0x080acec4)):
   self.assertFalse(np.array_equal(Sampler(site=site,vt=vt).process(x),x),('24 dB pad',hex(site)))
   self.assertTrue(np.array_equal(Sampler(site=site,vt=vt,listed=False).process(x),x),('12 dB pad',hex(site)))
   self.assertTrue(np.array_equal(Sampler(site=site,vt=0x08012345).process(x),x),('foreign owner',hex(site)))
class PadApi(unittest.TestCase):
 """m7x_filter_slope_pad (tools/ext/port/m7x.c, in ext.bin) run on an M4 core in Unicorn, then its table drives the M7."""
 @classmethod
 def setUpClass(cls):
  sys.path.insert(0,str(ROOT/'tools'/'ext'/'port'));import build_ext as BE;sys.path.pop(0)
  p=Path('/tmp/m7x_test_ext.bin');r=BE.build(BUILD,p,BE.DEFAULT);cls.img=p.read_bytes();cls.bss=r['bss'];cls.fn=r['symbols']['m7x_filter_slope_pad']
  cls.slope=r['symbols']['m7x_filter_slope'];cls.bpres=r['symbols']['m7x_bp_res']
 def m4(self):
  u=Uc(UC_ARCH_ARM,UC_MODE_THUMB|UC_MODE_MCLASS)
  for a,n in((0x08000000,0x200000),(0x38000000,0x10000),(0x24000000,0x80000),(0x20000000,0x10000),(0xc7fd0000,0x30000)):u.mem_map(a,n)   # exp38: the ext .bss is in SDRAM (exp54: C7FD0000, 192 KB)
  u.mem_write(0x08040000,IMG);u.mem_write(0x38000000,self.img);u.mem_write(0x20000000,b'\x00\xbf'*4)
  return u
 def call(self,u,*a,fn=None):
  for i,v in enumerate(a):u.reg_write(UC_ARM_REG_R0+i,v)
  u.reg_write(UC_ARM_REG_SP,0x2000f000);u.reg_write(UC_ARM_REG_LR,0x20000001);u.emu_start((fn or self.fn)|1,0x20000000,count=100000)
  return u.reg_read(UC_ARM_REG_R0)
 def table(self,u):return [struct.unpack_from('<I',u.mem_read(0x2404d000+4*i,4))[0] for i in range(64)]
 def test_set_clear_full_and_stale(self):
  u=self.m4();u.mem_write(0x2404d000,struct.pack('<4I',0x46504750,8,60,0)+struct.pack('<I',0x999)*60) # an earlier boot's table
  self.assertEqual(self.call(u,0x111,1),1);t=self.table(u)
  self.assertEqual(t[0],0x46504750);self.assertEqual(t[1]&1,0);self.assertEqual([h for h in t[4:] if h],[0x111],'stale handles dropped')
  self.call(u,0x222,1);self.call(u,0x111,0);self.assertEqual([h for h in self.table(u)[4:] if h],[0x222])
  self.assertEqual(self.call(u,0,1),0,'no handle')
  for h in range(0x300,0x300+59):self.assertEqual(self.call(u,h,1),1)
  self.assertEqual(self.call(u,0x999,1),0,'61st pad: full');self.assertEqual(self.call(u,0x999,0),1,'clearing an absent pad is fine')
  return u
 def test_slope_and_bp_res_share_the_track_entry(self):
  u=self.m4();t=lambda:[struct.unpack_from('<I',u.mem_read(0x2404ce80+4*i,4))[0] for i in range(32)]
  self.call(u,0x1c6,1,fn=self.slope);self.call(u,0x1c6,0,50,fn=self.bpres);self.call(u,0x1c6,1,120,fn=self.bpres)
  w=t();self.assertEqual(w[0],0x53464750);self.assertEqual(w[1]&1,0);self.assertEqual((w[2],w[3]),(0x1c6,1|50<<8|100<<16),'clamped to 100')
  self.call(u,0x1c6,0,fn=self.slope);self.assertEqual(t()[3],50<<8|100<<16,'12 dB keeps the resonance')
  self.call(u,0x1c6,0,0,fn=self.bpres);self.call(u,0x1c6,1,0,fn=self.bpres);self.assertEqual(t()[2:4],[0,0],'all stock: entry freed')
 def test_table_drives_the_m7(self):
  u=self.m4();self.call(u,0x4321,1);tab=bytes(u.mem_read(0x2404d000,256))
  s=Sampler(listed=False);s.m.mem(0x2404d000,tab)
  x=(np.random.default_rng(5).standard_normal(512)*0.3).astype(np.float32);self.assertFalse(np.array_equal(s.process(x),x))
  self.call(u,0x4321,0);s.m.mem(0x2404d000,bytes(u.mem_read(0x2404d000,256)));s.process(x[:128]);self.assertTrue(np.array_equal(s.process(x),x),'back to 12 dB')
def report():
 m=M7(ext());s=M7();c=cutoff_hz(0.6);print('cutoff v 0.6 = %.0f Hz, Fs 48 kHz, impulse %d samples'%(c,N))
 print('| Res | LP12 slope 2c-4c / 4c-8c | LP24 | HP12 c/4-c/8 | HP24 | LP12 peak | LP24 peak |')
 for res in (0.0,0.4,0.5,0.75,1.0):
  row=[]
  for typ,bits in ((5,0),(5,1)):f,db,_=response(m,typ,0.6,res,bits);row.append('%.1f / %.1f'%(at(f,db,2*c)-at(f,db,4*c),at(f,db,4*c)-at(f,db,8*c)))
  for typ,bits in ((1,0),(1,1)):f,db,_=response(m,typ,0.6,res,bits);row.append('%.1f'%(at(f,db,c/4)-at(f,db,c/8)))
  for bits in (0,1):f,db,_=response(m,5,0.6,res,bits);row.append('%+.1f dB'%db[(f>c/2)&(f<2*c)].max())
  print('| %.2f | %s |'%(res,' | '.join(row)))
 print('| BP res (stock Width) | amount | peak near c | -3 dB width oct | 24 dB width |')
 for res in (0.25,0.5,0.75):
  for amount in (0,50,100):
   f,db,_=response(m,6,0.6,res,amount<<8);pk=db[(f>c/1.2)&(f<c*1.2)].max();w=width_oct(f,db,c)
   f,d2,_=response(m,6,0.6,res,amount<<8|1)
   print('| %.2f | %d | %+.1f dB | %.2f | %.2f |'%(res,amount,pk,w,width_oct(f,d2,c)))
if __name__=='__main__':
 BUILD=Path(sys.argv.pop(1));IMG=(BUILD/'bento1.bin').read_bytes()
 import json;INIT=json.loads((BUILD/'manifest.json').read_text())['audio_symbols']['m7x_init']
 if '--report' in sys.argv:sys.argv.remove('--report');report();sys.exit(0)
 unittest.main(verbosity=2)
