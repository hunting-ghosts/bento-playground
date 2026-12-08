"""p171 arphold: the arpeggiator mode "Hold" (Off / On / Latch / Hold) in the m7core arp module on 1.7.1 (Unicorn).
  python3 tools/port171/test_m7core_arp171.py   (TREE171 = translated tree from make_tree171.py)
Builds m7core.bin with the arp module from the translated tree (arp_audio.cpp with BENTO_FW 171), loads it through the
resident loader of the patched 1.7.1 image and calls arp_press / arp_release / arp_block directly. The native router
post (080A41A0, 1.6.1 0809ECA0) and the Syncussion clock symbol are intercepted and recorded; the arp block layout
comes from the tree's own headers (compiled for the M7 target). Checks, all with every note-on matched by a note-off:
Hold sounds the whole held set at once (chord tones included), keeps it after letting go, a new group replaces it,
adding a key while others are held joins the group, and leaving Hold (Off, On, Latch, another track)
switches everything off; transport STOP (the adapter's arp_clock calls end) stops every mode with all note-offs
(7 Dec); Latch and On keep their old behaviour otherwise. Emulator only - not a hardware test. GPL-3.0-or-later."""
import os,sys,struct,unittest,tempfile,subprocess
from pathlib import Path
from unicorn import *
from unicorn.arm_const import *
H=Path(__file__).resolve().parent;sys.path.insert(0,str(H));sys.path.insert(0,str(H/'m7core'))
import m7core171 as M,build_m7core as BM,modules
TREE=Path(os.environ.get('TREE171','work/p171/tree'))
STOCK=Path(os.environ.get('STOCK171','fw171/bento1.bin')).read_bytes();B=0x08040000
IMG=bytes(M.apply(STOCK,M.writes(STOCK,heap=True)));_,SYM=M.build_resident(STOCK)
TMP=Path(tempfile.mkdtemp(prefix='m7arp_'));(TMP/'img.bin').write_bytes(IMG)
src,per=modules.resolve_per(['arp','kick'],TREE)   # kick: the Syncussion clock arp_block calls (BENTO_SYNCUSSION)
MOD=TMP/'m7core.bin';R=BM.build(TMP/'img.bin',MOD,src,None,True,tree=TREE,per=per);MODB=MOD.read_bytes();S=R['symbols']
# layout of the shared structures, from the tree's headers (the M4 and the M7 compile the same ones)
LAYOUT=['sizeof(EuBank)','__builtin_offsetof(EuBank,serial)','__builtin_offsetof(EuBank,reserved)','__builtin_offsetof(EuBank,chord_mail)',
 'sizeof(ArpBlock)','__builtin_offsetof(ArpBlock,state)','__builtin_offsetof(ArpState,cfg)','__builtin_offsetof(ArpState,nroots)',
 '__builtin_offsetof(ArpState,hold)','__builtin_offsetof(ArpState,ndr)','__builtin_offsetof(ArpState,dr)','__builtin_offsetof(ArpBlock,prof)']
c=TMP/'lay.c';c.write_text('#include "arp_shared.h"\n'+''.join('unsigned L%d=%s;\n'%(i,x) for i,x in enumerate(LAYOUT)))
asm=subprocess.run(['clang','--target=thumbv7em-none-eabi','-mcpu=cortex-m7','-S','-o','-','-I',str(TREE/'eu4_work/integration'),str(c)],capture_output=True,text=True,check=True).stdout
def _lay():
 out={};cur=None
 for l in asm.splitlines():
  l=l.strip()
  if l.endswith(':') and l[:-1].startswith('L') and l[:-1][1:].isdigit():cur=int(l[1:-1])
  elif cur is not None and l.startswith('.long'):out[cur]=int(l.split()[1]);cur=None
 return [out[i] for i in range(len(LAYOUT))]
EUB,EUB_SERIAL,EUB_RES,EUB_CHORD,ARPB,ARP_STATE,ST_CFG,ST_NROOTS,ST_HOLD,ST_NDR,ST_DR,ARP_PROF=_lay()
POST=0x080a41a0;CLOCK=0x080a7f20;CLK=0x20022000;RET=0x20030000;ROUTER=0x20020000;TRACK=0xab01;OTHER=0xab02
class Dev:
 BANK=0x30000000;ARP=0xc0100000
 def __init__(s):
  u=s.u=Uc(UC_ARCH_ARM,UC_MODE_THUMB);u.ctl_set_cpu_model(UC_CPU_ARM_MAX)
  u.reg_write(UC_ARM_REG_C1_C0_2,0xf<<20);u.reg_write(UC_ARM_REG_FPEXC,0x40000000)
  u.mem_map(0,0x10000);u.mem_map(0x08000000,0x200000);u.mem_write(B,IMG)
  for a,n in ((0x20000000,0x40000),(0x24000000,0x80000),(0x30000000,0x40000),(0xc0100000,0x10000),(0xc1000000,0x100000),(0xe0000000,0x100000)):u.mem_map(a,n)
  u.mem_write(RET,b'\x00\xbf'*8);u.mem_write(0xe000ed14,struct.pack('<I',1<<16))
  s.call(M.MPU_SETUP)
  u.mem_write(0xc1000000,MODB);u.mem_write(0x2404a700,struct.pack('<4I',0x4c44374d,1,0xc1000000,len(MODB)));s.call(SYM['m7c_poll'])
  assert s.r(0x2404a724)==2,('not loaded',s.r(0x2404a724),s.r(0x2404a728))
  assert EUB<=0x40000,EUB
  u.mem_write(0x24041fc0,struct.pack('<4I',0x324c5545,s.BANK,EUB,0))
  s.w(s.BANK+EUB_SERIAL,2);s.w(s.BANK+EUB_RES+12,s.ARP)
  s.posts=[];s.serial=0
  u.hook_add(UC_HOOK_CODE,s.post,begin=POST,end=POST);s.tick=0
  u.hook_add(UC_HOOK_CODE,s.clock,begin=CLOCK,end=CLOCK)
 def post(s,u,a,n,d):
  r=u.reg_read(UC_ARM_REG_R1);t,_,h,p,v,_=struct.unpack('<6I',u.mem_read(r,24))
  s.posts.append((t,h,p,v,u.reg_read(UC_ARM_REG_R0)));s.ret()
 def clock(s,u,a,n,d):
  u.mem_write(u.reg_read(UC_ARM_REG_R0),struct.pack('<q',s.tick));s.ret()
 def ret(s):s.u.reg_write(UC_ARM_REG_PC,s.u.reg_read(UC_ARM_REG_LR))
 def w(s,a,v):s.u.mem_write(a,struct.pack('<I',v&0xffffffff))
 def r(s,a):return struct.unpack('<I',s.u.mem_read(a,4))[0]
 def call(s,fn,*args):
  for i,v in enumerate(args):s.u.reg_write(UC_ARM_REG_R0+i,v)
  s.u.reg_write(UC_ARM_REG_SP,0x2003f000);s.u.reg_write(UC_ARM_REG_LR,RET|1);s.u.emu_start(fn|1,RET,count=5_000_000)
  return s.u.reg_read(UC_ARM_REG_R0)
 def config(s,on,track=TRACK,magic=0x50524141,mode=0,rate=4,octaves=1,gate=50,bpm=120):
  s.serial+=2;s.u.mem_write(s.ARP,struct.pack('<9I',s.serial,magic,on,track,mode,rate,octaves,gate,bpm)+bytes(28))
 def chords(s,offsets):
  """ChordMail: every pitch class plays root + offsets"""
  m=s.BANK+EUB_CHORD;s.u.mem_write(m,struct.pack('<4I',2,1,100,0)+bytes([len(offsets)]*12)+bytes(4)+b''.join(bytes([o&255 for o in offsets]+[0]*(6-len(offsets))) for _ in range(12)))
 def press(s,pitch,vel=100,track=TRACK):
  rec=0x20021000;s.u.mem_write(rec,struct.pack('<6I',2,0,track,pitch,vel,0));return s.call(S['arp_press'],ROUTER,rec,0)
 def release(s,pitch,track=TRACK):
  rec=0x20021000;s.u.mem_write(rec,struct.pack('<6I',3,0,track,pitch,0,0));return s.call(S['arp_release'],ROUTER,rec,0)
 def block(s,n=1):
  for _ in range(n):s.call(S['arp_block'],128,0)
 def play(s,n=1):
  """blocks with the transport running: the pre-graph adapter calls arp_clock (native run byte set), then arp_block"""
  for _ in range(n):s.call(S['arp_clock'],CLK);s.call(S['arp_block'],128,0);s.tick+=128*120//3000+1
 def take(s):p=s.posts;s.posts=[];return p
 def ndr(s):return s.u.mem_read(s.ARP+ARP_STATE+ST_NDR,1)[0]
def ons(p):return sorted(x[2] for x in p if x[0]==2)
def offs(p):return sorted(x[2] for x in p if x[0]==3)
class T(unittest.TestCase):
 def balanced(s,d,allp):
  """every note-on has its note-off (to the same router and track handle)"""
  live={}
  for t,h,p,v,router in allp:
   k=(h,p,router)
   if t==2:s.assertNotIn(k,live,'note %d switched on twice without an off'%p);live[k]=1
   else:s.assertIn(k,live,'note-off %d without a note-on'%p);del live[k]
  s.assertEqual(live,{},'hanging notes')
 def test_layout(s):
  s.assertEqual((ARPB,ARP_PROF),(1280,480),'Hold keeps the arp block size and the profiler line where the M4 expects it')
  s.assertGreaterEqual(ST_HOLD,ST_NROOTS)
 def test_hold_basic(s):
  d=Dev();d.config(3);allp=[]
  s.assertEqual(d.press(60),1,'Hold keeps the press (no native note)');s.assertEqual(d.press(64),1);s.assertEqual(d.press(67),1)
  p=d.take();s.assertEqual(p,[],'nothing posted from the press itself');d.block();p=d.take();allp+=p
  s.assertEqual(ons(p),[60,64,67],'all three at once');s.assertTrue(all(x[3]==100 and x[1]==TRACK and x[4]==ROUTER for x in p if x[0]==2))
  d.block(50);s.assertEqual(d.take(),[],'no steps, no retriggers while held')
  for k in (60,64,67):s.assertEqual(d.release(k),1,'release kept')
  d.block(200);s.assertEqual(d.take(),[],'still sounding after letting go')
  d.press(62);p=d.take();allp+=p;s.assertEqual(offs(p),[60,64,67],'a new group lets the old one go at once')
  d.block();p=d.take();allp+=p;s.assertEqual(ons(p),[62])
  d.press(65);d.block();p=d.take();allp+=p;s.assertEqual(ons(p),[65],'a key added while the group is held joins it')
  d.release(62);d.release(65);d.block(10);s.assertEqual(d.take(),[])
  d.config(0);d.block();p=d.take();allp+=p;s.assertEqual(offs(p),[62,65],'arp Off: all notes off');s.assertEqual(d.ndr(),0)
  d.block(10);s.assertEqual(d.take(),[]);s.balanced(d,allp)
 def test_hold_chords(s):
  d=Dev();d.chords([0,4,7]);d.config(3);allp=[]
  d.press(60,90);d.press(67,80);d.block();p=d.take();allp+=p
  s.assertEqual(ons(p),[60,64,67,71,74],'chord tones of both roots, the shared 67 once')
  s.assertEqual({x[2]:x[3] for x in p if x[0]==2},{60:90,64:90,67:90,71:80,74:80},'each tone at its root\'s velocity (first root wins)')
  d.release(60);d.release(67);d.block(5);d.press(48);p=d.take();allp+=p;s.assertEqual(offs(p),[60,64,67,71,74])
  d.block();p=d.take();allp+=p;s.assertEqual(ons(p),[48,52,55])
  d.config(3,track=OTHER);d.block();p=d.take();allp+=p;s.assertEqual(offs(p),[48,52,55],'another track selected: all off')
  s.balanced(d,allp)
 def test_leave_hold(s):
  for to in (1,2):
   d=Dev();d.config(3);allp=[]
   d.press(60);d.press(64);d.block();allp+=d.take();d.release(60);d.release(64);d.block(3);allp+=d.take()
   d.config(to);d.block();p=d.take();allp+=p
   s.assertEqual(offs(p),[60,64],'Hold -> %s: the held notes go off'%('On','Latch')[to-1])
   d.block(400);p=d.take();allp+=p;s.assertEqual(ons(p),[],'and the old Hold group is not arpeggiated on')
   d.press(67);d.block(400);p=d.take();allp+=p;s.assertTrue(ons(p) and set(ons(p))=={67},'the arp works normally after it')
   d.release(67);d.config(0);d.block();allp+=d.take();s.balanced(d,allp)
 def test_bad_mail_and_hold_reenter(s):
  d=Dev();d.config(3);allp=[]
  d.press(60);d.block();allp+=d.take()
  d.config(3,magic=0);d.block();s.assertEqual(d.take(),[],'a mail without the magic is ignored (the M4 never writes one)')
  d.release(60);d.press(61);p=d.take();allp+=p;s.assertEqual(offs(p),[60],'next group');d.block();p=d.take();allp+=p;s.assertEqual(ons(p),[61])
  d.config(2);d.block();allp+=d.take();d.config(3);d.block();allp+=d.take()
  d.release(61);d.config(0);d.block();allp+=d.take();s.balanced(d,allp)
 def test_hold_cap(s):
  d=Dev();d.chords([0,1,2,3,4,5]);d.config(3);allp=[]
  for k in range(16):d.press(30+k*7)
  d.press(100);d.block(3);p=d.take();allp+=p;s.assertEqual(len(ons(p)),21,'at most 21 pitches, no overflow');s.assertEqual(d.ndr(),21)
  d.config(0);d.block();p=d.take();allp+=p;s.assertEqual(len(offs(p)),21);s.balanced(d,allp)
 def test_transport_stop(s):
  """maintainer 7 Dec: STOP stops the arp in every mode - every sounding note gets its note-off, nothing plays on while
  stopped, and a new press (or Play) starts clean"""
  for on in (1,2,3):
   d=Dev();d.config(on);allp=[]
   d.play(4);d.press(60);d.press(64);d.play(200);p=d.take();allp+=p;s.assertTrue(ons(p),'mode %d plays while running'%on)
   if on>=2:d.release(60);d.release(64);d.play(50);allp+=d.take()
   d.block(4);p=d.take();allp+=p
   s.balanced(d,allp);d.block(300);s.assertEqual(ons(d.take()),[],'mode %d: silent after STOP'%on)
   s.assertEqual(d.u.mem_read(d.ARP+ARP_STATE+ST_NROOTS,1)[0],0,'held set forgotten')
   d.press(67);d.block(100);p=d.take();allp+=p;s.assertTrue(ons(p) and set(ons(p))=={67},'mode %d: a new press starts clean (free running)'%on)
   if on==1:d.release(67);d.block();allp+=d.take()
   d.play(100);allp+=d.take();d.block(4);allp+=d.take();s.balanced(d,allp)
  d=Dev();d.config(0);d.play(10);d.block(5);d.config(3);d.press(60);d.block();s.assertEqual(ons(d.take()),[60],'arp switched on while stopped: first press not lost')
 def test_latch_unchanged(s):
  d=Dev();d.config(2);allp=[]
  d.press(60);d.press(64);d.block(200);p=d.take();allp+=p
  s.assertEqual(set(ons(p)),{60,64},'Latch arpeggiates');s.assertTrue(max(len([x for x in p if x[0]==2 and x[2]==60]),0)>1)
  s.assertTrue(all(sum(1 for x in p[:i+1] if x[0]==2)-sum(1 for x in p[:i+1] if x[0]==3)<=1 for i in range(len(p))),'one note at a time')
  d.release(60);d.release(64);d.block(200);p=d.take();allp+=p;s.assertTrue(ons(p),'Latch keeps playing after letting go')
  s.assertEqual(d.ndr(),0,'Latch never uses the Hold list');d.config(0);d.block();allp+=d.take();s.balanced(d,allp)
 def test_on_unchanged(s):
  d=Dev();d.config(1);allp=[]
  d.press(60);d.block(100);p=d.take();allp+=p;s.assertTrue(ons(p))
  d.release(60);d.block(100);p=d.take();allp+=p;s.assertEqual(ons(p),[],'On stops when the key is let go')
  s.balanced(d,allp)
if __name__=='__main__':
 print('m7core.bin (arp+kick): %d B + %d B bss; ArpBlock %d B, ArpState.hold +%d'%(R['size'],R['bss'],ARPB,ST_HOLD))
 unittest.main(verbosity=2)
