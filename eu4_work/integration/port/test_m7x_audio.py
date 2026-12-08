"""exp36 Part B, audio I/O stays stock (29 Nov: no buffer setting): Unicorn harness for the M7 (the emulator
device168.py runs the M4 only). Usage: python3 test_m7x_audio.py IMAGE STOCK_IMAGE
- the audio I/O init, DMA start, both NDTR getters and the audio loop 0808E9E0 are byte-identical to stock;
- the real stock loop of the image, with the patched background-work entry 08081FA0 (m7x_bg: the M7 extension loader
  step, then the stock body, stubbed from 08081FA4) still renders 128-frame blocks into the right halves.
The rest of this docstring describes the withdrawn 64-frame harness this one was cut down from.

Runs the REAL patched M7 code of a built 1.6.8 image:
- m7x_boot (port/m7x_audio.cpp) + the DMA start 08057040 (the four HAL DMA starts stubbed, their lengths recorded),
- the NDTR getter 08057140,
- the endless stock audio loop 0808E9E0 with a modelled RX/TX DMA (one clock: NDTR counts down 8 words per frame,
  the RX half / complete interrupts advance 2401D320+1C exactly like 0808EE20) and every callee stubbed; the render
  stub can take a chosen share of the block time.
Checks per mode (no request = stock 128 frames, request PGA|64 = 64 frames): DMA lengths, ring words in the I/O
descriptor, frames given to the input stage (0808DA40), render size (0808D2A0), output size and offset (0808D980),
that every block reads the RX half that has just been filled and writes the TX half that is not playing, that the
block rate is one per half, and that the stock late-block counter 2401D9D8+4 stays 0 when the render fits.
Usage: python3 test_m7x_audio.py IMAGE   (an image built with port/m7x_168.py)
Limits: no SAI/DMA hardware, no codec, no real render (stubs), no device cycles: hardware decides the rest."""
import struct,sys,unittest
from unicorn import Uc,UC_ARCH_ARM,UC_MODE_THUMB,UC_MODE_MCLASS,UC_HOOK_CODE,UcError
from unicorn.arm_const import *
sys.path.insert(0,__import__('os').path.dirname(__file__));import m7x_168 as M
IO=0x2401d320;LOOP=0x0808e9e0 # stock audio I/O descriptor and loop
IMG=None;BASE=0x08040000
DEV=0x2401b8ec            # audio device object (literal of the loop's getter calls)
STUBS=[0x08055080,0x08081740,0x080817a0,0x08081fa4,0x0808d2a0,0x0808d860,0x0808d980,0x0808da40,0x0808db60,
       0x0808e440,0x0808e5c0,0x080a1080,0x080494c0,0x08049660]
RET=0x20030000
def bl_target(img,a):
 h1,h2=struct.unpack_from('<HH',img,a-BASE);S=(h1>>10)&1;J1=(h2>>13)&1;J2=(h2>>11)&1
 assert (h1>>11)==0x1e and (h2&0xd000)==0xd000,('not a bl',hex(a))
 return a+4+((S<<24)|((1-(J1^S))<<23)|((1-(J2^S))<<22)|((h1&0x3ff)<<12)|((h2&0x7ff)<<1))-(S<<25)
class Rig:
 def __init__(self,request,frame_cost=160,render_share=0.4):
  u=Uc(UC_ARCH_ARM,UC_MODE_THUMB|UC_MODE_MCLASS);self.u=u
  u.reg_write(UC_ARM_REG_C1_C0_2,0xf<<20);u.reg_write(UC_ARM_REG_FPEXC,0x40000000)
  u.mem_map(0x08000000,0x200000);u.mem_write(BASE,IMG)
  for a,s in((0x20000000,0x40000),(0x24000000,0x80000),(0x30000000,0x50000),(0x40000000,0x30000),(0xe0000000,0x100000),(0x38000000,0x10000)):u.mem_map(a,s) # 40020000: DMA2 streams (the loop checks their EN / address registers; zero = disabled, the checks are skipped)
  u.mem_write(RET,b'\x00\xbf'*8)
  self.W=lambda a,v:u.mem_write(a,struct.pack('<I',v&0xffffffff));self.R=lambda a:struct.unpack('<I',u.mem_read(a,4))[0]

  self.W(0x24048da0,0x57ac2674) # M7 stack canary checked by the loop
  self.frame_cost=frame_cost;self.render_share=render_share;self.t=0;self.extra=0;self.calls=[];self.ring=None
  self.events=0;self.out=[]
  self.request=request;self.slow=None;u.hook_add(UC_HOOK_CODE,self.code)
 def call(self,fn,*args,count=2_000_000):
  for i,v in enumerate(args):self.u.reg_write(UC_ARM_REG_R0+i,v)
  self.u.reg_write(UC_ARM_REG_SP,0x2003f000);self.u.reg_write(UC_ARM_REG_LR,RET|1)
  self.u.emu_start(fn|1,RET,count=count)
 # time model: one instruction = one tick; frame_cost ticks per frame; 8 words per frame (TDM8)
 def pos(self):return (self.t+self.extra)//self.frame_cost*8 # words since the DMA start (unwrapped)
 def code(self,u,a,n,x):
  if self.ring:
   self.t+=1;p=self.pos();half=self.ring//2
   while self.events<p//half:   # RX half / complete interrupt (0808EE20: code 0 half -> bit0 0, code 1 cplt -> bit0 1)
    self.events+=1;c=self.R(IO+0x1c);c=(c&~1)+2;c|=0 if self.events%2 else 1;self.W(IO+0x1c,c)
   self.W(self.stream+4,self.ring-(p%self.ring))      # NDTR counts down
   self.W(self.tx+4,self.txring-(p%self.txring))       # exp46: the TX streams (their own ring length in Safe)
  if a in STUBS:
   r=[u.reg_read(UC_ARM_REG_R0+i) for i in range(4)];sp=u.reg_read(UC_ARM_REG_SP)
   self.calls.append((a,r,self.pos() if self.ring else 0))
   if a==0x0808d2a0 and self.ring:self.extra+=int(self.render_share*self.frame_cost*self.ring//16) # render cost
   if a==0x0808d2a0 and self.ring and self.slow is not None and sum(1 for c in self.calls if c[0]==a)==self.slow:self.extra+=int(1.3*self.frame_cost*self.ring//16)   # exp46: one slow block (~1.7 block times)
   if a==0x0808d980:
    self.out.append((self.pos(),r[1],r[2],r[3]))
    if len(self.out)>=self.stop_after:u.emu_stop()
   if a==0x08081fa4:   # inside the stock background body after its prologue (run by m7x_bg): return as its epilogue would
    sp=u.reg_read(UC_ARM_REG_SP)+0x20;r4,r5,r6,pc=struct.unpack('<4I',u.mem_read(sp,16))
    for reg,v in ((UC_ARM_REG_R4,r4),(UC_ARM_REG_R5,r5),(UC_ARM_REG_R6,r6),(UC_ARM_REG_SP,sp+16)):u.reg_write(reg,v)
    u.reg_write(UC_ARM_REG_R0,0);u.reg_write(UC_ARM_REG_PC,pc);return
   u.reg_write(UC_ARM_REG_R0,0);u.reg_write(UC_ARM_REG_PC,u.reg_read(UC_ARM_REG_LR))
 def boot(self):
  # what the stock I/O init leaves (0808EE80): ring 0x800 in +10/+14; RX +0/+4 and TX +8/+C buffers
  for o,v in ((0,0x24060000),(4,0x24062000),(8,0x3003c000),(0xc,0x3003e000),(0x10,0x800),(0x14,0x800),(0x18,0),(0x1c,0)):self.W(IO+o,v)
  self.W(0x3800fff0,self.request);self.W(M.LEN,0x5a5a5a5a)   # exp46: request word (garbage after power-on), LEN unset
  self.calls=[];self.call(bl_target(IMG,0x080571c6),DEV) # the DMA start as the I/O init calls it (m7x_ring, then stock)
  starts=[(a,r[2]) for a,r,_ in self.calls if a in (0x080494c0,0x08049660)]
  return starts
 def run(self,blocks):
  self.ring=self.R(IO+0x10);self.stream=0x20020000;self.tx=0x20020200;self.txring=self.R(M.LEN)
  self.W(DEV+0x24c,0x20020100) # RX SAI2 B: one modelled stream
  for o in (0x80,0x1b0):self.W(DEV+o,0x20020300) # both TX DMA handles: one modelled TX stream (lock-step with RX)
  self.W(0x20020100,self.stream);self.W(0x20020300,self.tx)
  obj=struct.unpack_from('<I',IMG,0x08051d90-BASE)[0];self.W(obj,self.tx)   # the picker's stream object -> the TX stream
  self.stop_after=blocks;self.calls=[]
  try:self.call(LOOP,IO,count=60_000_000)
  except UcError as e:raise AssertionError('loop faulted at %08X: %s'%(self.u.reg_read(UC_ARM_REG_PC),e))
  return self.out
class AudioStock(unittest.TestCase):
 def test_audio_io_and_loop_byte_identical(self):
  skip=set()
  for a,n in M.SAFE_SITES.items():skip.update(range(a,a+n))
  for lo,hi in M.STOCK_RANGES:
   for a in range(lo,hi):
    if a not in skip:self.assertEqual(IMG[a-BASE],STOCK[a-BASE],hex(a))
 def mode(self,share=0.4,blocks=16):
  r=Rig(0,render_share=share);starts=r.boot();ring=0x800;frames=128
  self.assertEqual([n for _,n in starts],[ring]*4,'four DMA lengths (stock)')
  self.assertEqual((r.R(DEV+0x448),r.R(DEV+0x44c),r.R(IO+8),r.R(IO+0xc)),(0,0,0x3003c000,0x3003e000),'Normal: stock TX buffers')
  out=r.run(blocks);half=ring//2
  ins=[x for x in r.calls if x[0]==0x0808da40];ren=[x for x in r.calls if x[0]==0x0808d2a0]
  self.assertTrue(len(out)==blocks and len(ren)>=blocks-1)
  self.assertTrue(all(x[1][1]==frames for x in ins))
  self.assertTrue(all(x[1][1]==half for x in ren))
  bg=[x for x in r.calls if x[0]==0x08081fa4];self.assertTrue(bg,'background work reached through m7x_bg')
  for p,o1,o2,n in out[2:]:
   self.assertEqual(n,half);off=(o1-0x3003c000)//4;self.assertIn(off,(0,half));self.assertNotEqual(off,(p%ring)//half*half)
  return r
 def test_loop_renders_128_frame_blocks(self):
  r=self.mode();self.assertEqual(r.R(0x2401d9d8+4),0,'late blocks')
 def test_loop_with_waiting_loader(self):
  # the loader polls its mailbox at every background pass (no mailbox posted): blocks still on time
  r=self.mode(share=0.85);self.assertEqual(r.R(M.STATUS+4),0)
class AudioSafe(unittest.TestCase):
 """exp46 Safe (request word 'PGAS'): TX rings of 3 blocks in AXI 24050000 / 24053000, RX stock; each block goes to
 the slot after the next (playing + 2 mod 3), a slow block is absorbed (no write into the playing slot, no late block)."""
 def run_safe(self,share,blocks=24,slow=None):
  r=Rig(0x50474153,render_share=share)
  r.slow=slow
  starts=r.boot();self.assertEqual([n for _,n in starts],[0x800,0xc00,0x800,0xc00],'RX 0x800, TX 0xC00')
  self.assertEqual((r.R(DEV+0x448),r.R(DEV+0x44c),r.R(IO+8),r.R(IO+0xc)),(0x24050000,0x24053000,0x24050000,0x24053000))
  return r,r.run(blocks)
 def check(self,r,out):
  half=0x400;slots=[]
  for p,o1,o2,n in out[2:]:
   self.assertEqual(n,half);off=(o1-0x24050000)//4;self.assertEqual(o2-0x24053000,o1-0x24050000)
   self.assertIn(off,(0,half,2*half));playing=(p%0xc00)//half;self.assertNotEqual(off//half,playing,'never the playing slot')
   slots.append(off//half)
  self.assertEqual(set(slots),{0,1,2},'all three slots used')
  self.assertEqual(r.R(0x2401d9d8+4),0,'late blocks')
 def test_safe_rotation(self):r,out=self.run_safe(0.4);self.check(r,out)
 def test_safe_heavy_render(self):r,out=self.run_safe(0.85);self.check(r,out)
 def test_safe_absorbs_one_slow_block(self):r,out=self.run_safe(0.4,slow=8);self.check(r,out)
if __name__=='__main__':
 IMG=open(sys.argv.pop(1),'rb').read();STOCK=open(sys.argv.pop(1),'rb').read()
 unittest.main(verbosity=2)
