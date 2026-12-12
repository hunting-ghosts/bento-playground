"""Unicorn tests for the session-6 m7core sites (m7core/sites171.py): every full-build M7 site of the 1.6.x Playground
as a hook of the patched 1.7.1 image.
  python3 tools/port171/test_m7core_sites171.py      (STOCK171 = stock 1.7.1 bento1.bin, TREE171 = translated tree)
1. Without m7core.bin (T = resident defaults) every 'jmp' / 'bl' / 'vt' site behaves exactly like stock: from random
   registers, flags and stack contents the patched image reaches the same next stock instruction with identical r0-r12,
   sp, lr, APSR flags, s0-s31 and stack memory (both branch outcomes are covered by the random flags / zero registers).
2. The veneers are register-transparent: entering any hook veneer with T pointing at a probe leaves all registers,
   flags and the stack as they were at the site.
3. The module image with all modules (sites included) links, stays inside the 128 KB region and every site hook has
   its entry (header slot) inside the image; each module adapter starts with the instruction the table says.
Not covered here (needs hardware or a full-system model): what the adapters do with real engine objects.
GPL-3.0-or-later."""
import os,sys,struct,random,unittest,tempfile
from pathlib import Path
from unicorn import *
from unicorn.arm_const import *
H=Path(__file__).resolve().parent;sys.path.insert(0,str(H));sys.path.insert(0,str(H/'m7core'))
import m7core171 as M,sites171 as S
STOCK=Path(os.environ.get('STOCK171','fw171/bento1.bin')).read_bytes();B=0x08040000
TREE=os.environ.get('TREE171')
if not TREE:   # exp3m: the old default tree (work/p171/tree) is stale (no Ladder): translate this checkout once
 import subprocess;TREE=tempfile.mkdtemp(prefix='tree171_')+'/t'
 subprocess.run([sys.executable,str(H/'make_tree171.py'),'--profile','work/p171/profile171.json','--out',TREE,'--patch',str(H.parents[1]/'bento_mods/profiles/bento-1.7.1.patch'),'--layout',str(H/'tree_layout171.json'),'--experimental'],check=True,stdout=subprocess.DEVNULL)
W=M.writes(STOCK,heap=True);IMG=bytes(M.apply(STOCK,W));_,SYM=M.build_resident(STOCK)
IDX,DEF=M.hook_table(SYM)
REGS=[UC_ARM_REG_R0+i for i in range(13)]
SCR=0x24000000
def dev(img):
 u=Uc(UC_ARCH_ARM,UC_MODE_THUMB|UC_MODE_MCLASS)
 u.mem_map(0x08000000,0x200000);u.mem_write(B,img)
 for a,n in ((0x24000000,0x80000),(0xc1000000,0x40000),(0x30000000,0x40000)):u.mem_map(a,n)
 # T = resident defaults (what m7c_boot copies), as without m7core.bin
 u.mem_write(0x2404a740,struct.pack('<%dI'%len(DEF),*DEF))
 return u
def state(u):
 r=[u.reg_read(x) for x in REGS]+[u.reg_read(UC_ARM_REG_SP),u.reg_read(UC_ARM_REG_LR),u.reg_read(UC_ARM_REG_APSR)>>27]
 s=[u.reg_read(UC_ARM_REG_S0+i) for i in range(32)]
 return r,s,bytes(u.mem_read(0x2404d800,0x800))   # memory below sp is free (the veneer's push/pop uses it)
def run(img,start,seed,stop,regs=None,callees=()):
 """run from start with seeded random state until pc leaves `stop` (a predicate on pc: True = keep running)"""
 rnd=random.Random(seed);u=dev(img)
 u.mem_write(0x24000000,bytes(rnd.getrandbits(8) for _ in range(0x1000))*0x40)   # pointer targets: random words
 u.mem_write(0x2404d000,bytes(rnd.getrandbits(8) for _ in range(0x1000)))
 for i,x in enumerate(REGS):
  v=rnd.choice([0,1,SCR+rnd.randrange(0,0x3f000)&~3,rnd.getrandbits(32)]) if regs is None else regs[i]
  u.reg_write(x,v)
 u.reg_write(UC_ARM_REG_SP,0x2404d800);u.reg_write(UC_ARM_REG_LR,0x08123457)
 u.reg_write(UC_ARM_REG_APSR,rnd.getrandbits(4)<<28)
 for i in range(32):u.reg_write(UC_ARM_REG_S0+i,rnd.getrandbits(32))
 end=[None]
 def h(uc,a,n,d):
  if a in callees:uc.reg_write(UC_ARM_REG_PC,uc.reg_read(UC_ARM_REG_LR));return   # a replayed call: return at once
  if not stop(a):end[0]=a;uc.emu_stop()
 u.hook_add(UC_HOOK_CODE,h)
 try:u.emu_start(start|1,0,count=400)
 except UcError as e:   # a random register used as a pointer outside the mapped RAM: compare the faulting access
  return ('fault',str(e)),state(u)
 return end[0],state(u)
class T(unittest.TestCase):
 def test_stock_equivalence_without_module(s):
  res=(M.RES,M.RES_END)
  n=0
  for h in M.HOOKS:
   if not h.get('tv') or h['kind']=='vt':continue
   site=h['site']
   if h['kind']=='jmp':size=len(M.asm(h['old'],site))
   else:size=4
   inside=lambda a,site=site,size=size:site<=a<site+size or res[0]<=a<res[1]
   import re
   callees=tuple(int(x,16) for x in re.findall(r'\bbl (0x[0-9a-f]{8})',h.get('old') or '')) if h['kind']=='jmp' else ()
   for seed in range(24):
    # the stock image: run the site's own instructions; the patched: veneer -> T default -> replay
    ea,sa=run(STOCK,site,seed,lambda a,site=site,size=size:site<=a<site+size,callees=callees)
    eb,sb=run(IMG,site,seed,inside,callees=callees)
    if callees:   # lr after a replayed `bl` points into the resident stub (dead after any call)
     sa=(sa[0][:14]+sa[0][15:],)+sa[1:];sb=(sb[0][:14]+sb[0][15:],)+sb[1:]
    if isinstance(ea,tuple) and isinstance(eb,tuple):s.assertEqual(ea,eb);continue   # same fault both (state differs: pc)
    s.assertEqual(ea,eb,(h['name'],seed,'next pc'));s.assertEqual(sa,sb,(h['name'],seed,'state'));n+=1
  s.assertGreater(n,24*25,'enough non-faulting runs')
 def test_vtable_hooks_reach_stock(s):
  for h in M.HOOKS:
   if not (h.get('tv') and h['kind']=='vt'):continue
   v=struct.unpack_from('<I',IMG,h['site']-B)[0];s.assertEqual(v&1,1)
   for seed in range(8):
    eb,sb=run(IMG,v&~1,seed,lambda a:M.RES<=a<M.RES_END)
    s.assertEqual(eb,h['stock']&~1,h['name'])
    # registers at the stock entry = registers at the call
    rnd=random.Random(seed);ea,sa=run(STOCK,h['stock']&~1,seed,lambda a:False)
    s.assertEqual(sa,sb,(h['name'],seed))
 def test_veneers_transparent_to_module(s):
  probe=0x24070000   # stands for a module entry: the test only checks the state on arrival
  for h in M.HOOKS:
   if not h.get('tv'):continue
   i=IDX[h['name']]
   img=bytearray(IMG)
   for seed in range(4):
    v=SYM[M.veneer_name(h)]
    ea,sa=run_with_T(img,v,seed,i,probe)
    _,sref=run_with_T(img,probe,seed,i,probe)   # entering the probe directly = the state at the site
    s.assertEqual(ea,probe);s.assertEqual(sa,sref,(h['name'],seed))
 def test_module_image(s):
  import build_m7core as BM,modules
  t=Path(tempfile.mkdtemp(prefix='m7s_'));(t/'img.bin').write_bytes(IMG)
  src,per=modules.resolve_per(modules.ALL,TREE);r=BM.build(t/'img.bin',t/'m7core.bin',src,None,True,tree=TREE,per=per)
  img=(t/'m7core.bin').read_bytes()
  s.assertLessEqual(r['size']+r['bss'],0x20000)
  hdr=struct.unpack_from('<%dI'%r['count'],img,4*13)
  for h in M.HOOKS:
   if not h.get('tv'):continue
   e=hdr[IDX[h['name']]];s.assertTrue(e&1 and 0xc1000000<e<0xc1000000+r['size'],(h['name'],hex(e)))
  # the adapters begin with their first table instruction (spot checks across the kinds)
  import capstone
  md=capstone.Cs(capstone.CS_ARCH_ARM,capstone.CS_MODE_THUMB|capstone.CS_MODE_MCLASS)
  for name,first in (('arp','push.w'),('route','push'),('evaluate','ldr'),('ch6_press','mov'),('kick_render','push.w'),('play_bank','push.w')):
   e=hdr[IDX[name]]&~1;i=next(md.disasm(img[e-0xc1000000:e-0xc1000000+8],e))
   s.assertEqual(i.mnemonic,first,name)
class Reset(unittest.TestCase):
 def test_m7_reset_init(s):
  """full build: the M7 reset zeroes our RAM, publishes the K16 state, then runs the stock .data copy bounds"""
  w=M.writes(STOCK,full=True);img=bytes(M.apply(STOCK,w))
  s.assertEqual(bytes(M.revert(img,w)),STOCK,'exact revert')
  u=dev(img);u.mem_write(0x24040000,b'\xa5'*0xa890)   # exp3l: up to the heap flag 2404A880 (RESET_ZERO; the old 0x8DA0 window made its slice empty)
  for x in REGS:u.reg_write(x,0x11111111)
  u.reg_write(UC_ARM_REG_SP,0x2404d800)
  end=[]
  def h(uc,a,n,d):
   if a==M.RESET+4:end.append(a);uc.emu_stop()
  u.hook_add(UC_HOOK_CODE,h);u.emu_start(M.RESET|1,0,count=200000)
  s.assertEqual(end,[M.RESET+4])
  s.assertEqual((u.reg_read(UC_ARM_REG_R0),u.reg_read(UC_ARM_REG_R1)),(0x080adfbc,0x080ae00c),'stock literal loads replayed')
  s.assertEqual([u.reg_read(x) for x in REGS[2:]],[0x11111111]*11);s.assertEqual(u.reg_read(UC_ARM_REG_SP),0x2404d800)
  m=bytes(u.mem_read(0x24040000,0xa890))
  st=m[0x8ca0:0x8cc0]
  s.assertEqual(st[:4],b'BMS1');s.assertEqual(st[12],1);s.assertEqual(st[16:32],bytes(range(16)))
  for a,n in M.RESET_ZERO:
   if a==0x24048ca0:continue
   s.assertEqual(m[a-0x24040000:a-0x24040000+4*n],bytes(4*n),hex(a))
_MOD=[]
def module():
 if not _MOD:
  import build_m7core as BM,modules
  d=Path(tempfile.mkdtemp(prefix='m7s_'));(d/'img.bin').write_bytes(IMG)
  src,per=modules.resolve_per(modules.ALL,TREE);r=BM.build(d/'img.bin',d/'m7core.bin',src,None,True,tree=TREE,per=per)
  _MOD.append(((d/'m7core.bin').read_bytes(),r))
 return _MOD[0]
class PadInput(unittest.TestCase):
 """the pad-input chain adapter (Kit/Seq -> K16 hold controls -> W21) on modelled state; ARMv8-AArch32 mode
 (Unicorn's M profile does not execute SDRAM)"""
 REC=0x24060000;Q=0x24070000
 def setup(s,magic=True,mask=0,running=0,held_bits=0,kitseq=0,tag=0,kheld=0):
  img,r=module();u=Uc(UC_ARCH_ARM,UC_MODE_THUMB)
  u.mem_map(0x08000000,0x200000);u.mem_write(B,IMG)
  for a,n in ((0x24000000,0x80000),(0xc1000000,0x40000),(0x30000000,0x40000)):u.mem_map(a,n)
  u.mem_write(0xc1000000,img)
  st=0x24048ca0
  if magic:u.mem_write(st,struct.pack('<IHH',0x31534d42,held_bits,kheld)+bytes([0,0,0,0,1,0,kitseq,tag])+bytes(range(16)))
  rec=s.REC;u.mem_write(rec+0x2410,struct.pack('<H',mask))
  tr=0x24068000;u.mem_write(rec+0x8d0,struct.pack('<I',tr));u.mem_write(tr+0x40,bytes([running]))
  u.mem_write(0x2401c92c,struct.pack('<I',s.Q))   # producer: queue head/tail at +0x2180/+0x21A0 = 0 (room)
  s.posts=[]
  def enq(uc,a,n,d):
   s.posts.append(struct.unpack('<6I',bytes(uc.mem_read(uc.reg_read(UC_ARM_REG_R1),24))));uc.reg_write(UC_ARM_REG_PC,uc.reg_read(UC_ARM_REG_LR))
  u.hook_add(UC_HOOK_CODE,enq,begin=0x08085840,end=0x08085840)
  return u,r
 def press(s,u,r,new=1,old=0,pad=3):
  e=struct.unpack_from('<I',module()[0],4*(13+IDX['pad_input']))[0]
  for i,x in enumerate(REGS):u.reg_write(x,0x100+i)
  u.reg_write(UC_ARM_REG_R4,new);u.reg_write(UC_ARM_REG_R3,old);u.reg_write(UC_ARM_REG_R7,pad);u.reg_write(UC_ARM_REG_R11,s.REC)
  u.reg_write(UC_ARM_REG_SP,0x2404d800)
  end=[]
  def h(uc,a,n,d):
   if a in (0x08090f10,0x08090f22):end.append(a);uc.emu_stop()
  u.hook_add(UC_HOOK_CODE,h,begin=0x08090f10,end=0x08090f22)
  u.emu_start(e,0,count=5000)
  regs=[u.reg_read(x) for x in REGS];return end,regs
 def test_without_state_native(s):
  u,r=s.setup(magic=False);end,regs=s.press(u,r)
  s.assertEqual(end,[0x08090f22],'changed pad -> native PAD_CHANGED');s.assertEqual(s.posts,[])
  s.assertEqual(regs[4],1);s.assertEqual(regs[11],s.REC);s.assertEqual(u.reg_read(UC_ARM_REG_SP),0x2404d800)
  u,r=s.setup(magic=False);end,_=s.press(u,r,new=5,old=5);s.assertEqual(end,[0x08090f10],'unchanged -> PAD_NEXT')
 def test_play_held_running_mutes(s):
  u,r=s.setup(mask=1,running=1);end,_=s.press(u,r,pad=3)
  s.assertEqual(end,[0x08090f10],'consumed');s.assertEqual(len(s.posts),1)
  s.assertEqual(s.posts[0][1:],(0x314d5442,0x31544d50,3,10,0x31525442),'W21 mute request: pad 3, action 10')
 def test_tracks_modifier(s):
  u,r=s.setup(mask=0x2000);end,_=s.press(u,r,pad=9)
  s.assertEqual(end,[0x08090f10]);s.assertEqual(s.posts[0][3:5],(1,2),'TRACKS + bottom-row pad 9 -> column 1 (map & 7), action 1+1')
 def test_launch_and_proj_pass_through(s):
  # 1.6.x full build: P26 (LAUNCH + pad -> the native Launch page) and Workflow (PROJ is no pad modifier)
  for m in (0x1000,0x100):
   u,r=s.setup(mask=m);end,_=s.press(u,r,pad=9);s.assertEqual(end,[0x08090f22],hex(m));s.assertEqual(s.posts,[])
  u,r=s.setup(mask=0x400);end,_=s.press(u,r,pad=9);s.assertEqual(end,[0x08090f10]);s.assertEqual(s.posts[0][4],6,'MIXER stays')
 def test_no_modifier_native(s):
  u,r=s.setup(mask=0);end,_=s.press(u,r);s.assertEqual(end,[0x08090f22]);s.assertEqual(s.posts,[])
 def test_nav2_level_owns_pads_under_modifiers(s):
  """exp3m: gate byte +14 = 2 (nav2 second level): the pad is silent and goes to the M4 as a Kit/Seq record (12 press,
  13 release, tail byte +15 = nav2's tag) - also while LAUNCH / TRACKS / FX / SEQ / INST is held (modifier skipped)"""
  for m in (0,0x1000,0x2000,0x200,0x10,0x20,0x400):
   u,r=s.setup(mask=m,kitseq=2,tag=0xa3);end,_=s.press(u,r,pad=9)
   s.assertEqual(end,[0x08090f10],hex(m));s.assertEqual(len(s.posts),1,hex(m))
   s.assertEqual(s.posts[0][1:],(0x314d5442,0x3151534b,9,12,0x315254a3),hex(m))
  u,r=s.setup(mask=0x1000,kitseq=2,tag=0xa3,kheld=1<<9);end,_=s.press(u,r,new=0,old=1,pad=9)
  s.assertEqual(end,[0x08090f10]);s.assertEqual(s.posts[0][3:5],(9,13),'release of an owned pad: action 13')
  u,r=s.setup(mask=0x1000,kitseq=2,held_bits=1<<9);end,_=s.press(u,r,pad=9)
  s.assertEqual(s.posts,[],'a pad K16 already holds is not taken')
 def test_kitseq_gate_still_yields_to_modifiers(s):
  u,r=s.setup(mask=0x2000,kitseq=1);end,_=s.press(u,r,pad=9)
  s.assertNotEqual(s.posts[0][2],0x3151534b,'TRACKS held: K16, not Kit/Seq')
  u,r=s.setup(mask=0,kitseq=1,tag=5);end,_=s.press(u,r,pad=4);s.assertEqual(s.posts[0][1:],(0x314d5442,0x3151534b,4,12,0x31525405))
  u,r=s.setup(mask=0,kitseq=3);end,_=s.press(u,r,pad=4);s.assertEqual(end,[0x08090f22],'other gate values: native');s.assertEqual(s.posts,[])
def run_with_T(img,start,seed,i,probe):
 u=dev(bytes(img));u.mem_write(0x2404a740+4*i,struct.pack('<I',probe|1))
 u.mem_write(probe,b'\x00\xbf'*8)   # nops (never executed: the hook stops on arrival)
 rnd=random.Random(seed)
 for k,x in enumerate(REGS):u.reg_write(x,rnd.getrandbits(32))
 u.mem_write(0x2404d000,bytes(rnd.getrandbits(8) for _ in range(0x1000)))
 u.reg_write(UC_ARM_REG_SP,0x2404d800);u.reg_write(UC_ARM_REG_LR,0x08123457);u.reg_write(UC_ARM_REG_APSR,rnd.getrandbits(4)<<28)
 for k in range(32):u.reg_write(UC_ARM_REG_S0+k,rnd.getrandbits(32))
 end=[None]
 def h(uc,a,n,d):
  if a==probe:end[0]=a;uc.emu_stop()
 u.hook_add(UC_HOOK_CODE,h);u.emu_start(start|1,0,count=100)
 return end[0],state(u)
if __name__=='__main__':unittest.main(verbosity=2)
