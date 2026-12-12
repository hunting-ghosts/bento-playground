"""Unicorn tests for package 3 (m7core171.py + m7core/): the real patched 1.7.1 M7 code with modelled hardware.
  python3 tools/port171/test_m7core171.py        (STOCK171 = stock 1.7.1 bento1.bin, default fw171/bento1.bin)
Covers: MPU (regions 0..14 stock, region 15 added, enable argument), SDRAM pool start, loader (good image, every refusal,
no file), cache maintenance order, veneers with and without the module, the background-work entry, exact revert.
Not covered (needs hardware): real cache behaviour, timing, the M4 side. GPL-3.0-or-later."""
import os,sys,struct,unittest,tempfile
from pathlib import Path
from unicorn import *
from unicorn.arm_const import *
H=Path(__file__).resolve().parent;sys.path.insert(0,str(H));sys.path.insert(0,str(H/'m7core'))
import m7core171 as M,build_m7core as BM
STOCK=Path(os.environ.get('STOCK171','fw171/bento1.bin')).read_bytes();B=0x08040000
W=M.writes(STOCK,heap=True);IMG=bytes(M.apply(STOCK,W));_,SYM=M.build_resident(STOCK)
SENT=0x08000000
TMP=Path(tempfile.mkdtemp(prefix='m7c_'))
def module(corrupt=None,src=None):
 p=TMP/('m%s.bin'%(corrupt or ('x' if src else 'ok')))
 r=BM.build(TMP/'img.bin' if (TMP/'img.bin').exists() else _img(),p,[src] if src else BM.DEFAULT,corrupt);return p.read_bytes(),r
def _img():(TMP/'img.bin').write_bytes(IMG);return TMP/'img.bin'
class Dev:
 def __init__(s,img=IMG,dcache=True):
  u=s.u=Uc(UC_ARCH_ARM,UC_MODE_THUMB)
  u.mem_map(0x08000000,0x200000);u.mem_write(B,img)
  for a,n in ((0,0x10000),(0x20000000,0x20000),(0x24000000,0x80000),(0xc1000000,0x100000),(0xe0000000,0x100000)):u.mem_map(a,n)
  u.mem_write(0xe000ed14,struct.pack('<I',(1<<16) if dcache else 0))
  u.mem_write(0xc1000000,b'\xaa'*0x40000)          # SDRAM garbage (bss must be zeroed by the loader)
  s.regions=[];s.enable=[];s.cache=[];s.calls=[]
  u.hook_add(UC_HOOK_CODE,s._cfg,begin=M.HAL_MPU_CONFIG,end=M.HAL_MPU_CONFIG)
  u.hook_add(UC_HOOK_CODE,s._en,begin=M.HAL_MPU_ENABLE,end=M.HAL_MPU_ENABLE)
  u.hook_add(UC_HOOK_CODE,s._ret,begin=0x08044840,end=0x08044840)
  u.hook_add(UC_HOOK_MEM_WRITE,s._cw,begin=0xe000ef50,end=0xe000ef7f)
  for a in (0x0805d600,0x08085140):u.hook_add(UC_HOOK_CODE,s._stock,begin=a,end=a)
 def _ret(s,uc,a,n,d):uc.reg_write(UC_ARM_REG_PC,uc.reg_read(UC_ARM_REG_LR))
 def _cfg(s,uc,a,n,d):
  p=uc.reg_read(UC_ARM_REG_R0);x=bytes(uc.mem_read(p,16))
  s.regions.append((x[1],x[0],struct.unpack_from('<I',x,4)[0],x[8],x[9],x[10],x[11],x[12],x[13],x[14],x[15]));s._ret(uc,a,n,d)
 def _en(s,uc,a,n,d):s.enable.append((uc.reg_read(UC_ARM_REG_R0),len(s.regions)));s._ret(uc,a,n,d)
 def _cw(s,uc,acc,a,size,v,d):s.cache.append((a,v))
 def _stock(s,uc,a,n,d):s.calls.append((a,uc.reg_read(UC_ARM_REG_R0),uc.reg_read(UC_ARM_REG_R1)));s._ret(uc,a,n,d)
 def call(s,fn,*args,regs={}):
  u=s.u;u.reg_write(UC_ARM_REG_SP,0x2404ea00);u.reg_write(UC_ARM_REG_LR,SENT|1)
  for i,v in enumerate(args):u.reg_write(UC_ARM_REG_R0+i,v)
  for r,v in regs.items():u.reg_write(r,v)
  u.emu_start(fn|1,SENT,count=2000000);return u.reg_read(UC_ARM_REG_R0)
 def w(s,a,n=1):return struct.unpack_from('<%dI'%n,bytes(s.u.mem_read(a,4*n)))
 def boot(s):s.call(M.MPU_SETUP);return s
 def post(s,blob):
  s.u.mem_write(0xc1000000,blob);s.u.mem_write(0x2404a700,struct.pack('<4I',0x4c44374d,1,0xc1000000,len(blob)))
def stock_regions():
 d=Dev(STOCK);d.call(M.MPU_SETUP);return d.regions,d.enable
class T(unittest.TestCase):
 def test_mpu(s):
  sr,se=stock_regions();d=Dev().boot()
  s.assertEqual(d.regions[:len(sr)],sr,'regions 0..14 exactly stock')
  s.assertEqual(len(d.regions),len(sr)+1)
  s.assertEqual(d.regions[-1],(15,1,0xc1000000,16,0,0,3,0,0,1,1),'region 15: C1000000 / 2^17, AP3, XN0, S0, C1, B1')
  s.assertEqual(se,[(4,len(sr))]);s.assertEqual(d.enable,[(4,len(sr)+1)],'enable once, after region 15, stock argument 4')
  s.assertTrue(all(r[0]!=15 for r in sr),'stock does not use region 15')
  idx,stock=M.hook_table(SYM);s.assertEqual(d.w(0x2404a740,len(stock)),tuple(stock))
  s.assertEqual(d.w(0x2404a720,3),(0x5453374d,0,0))
 def test_pool(s):
  for img,first in ((STOCK,0xc1000000),(IMG,0xc1030000)):   # exp3l: the pool starts above the overflow heap C1020000..C1030000 (heap=True, since session 11)
   d=Dev(img);d.u.mem_write(0x24000000,img[0x080d8104-B:0x080d8104-B+0x1d0])
   a=d.call(0x080a5b00,0x100);s.assertEqual(a,first);s.assertEqual(d.call(0x080a5b00,0x40),first+0x100)
  s.assertEqual(struct.unpack_from('<II',IMG,0x080d8264-B),(0x04fd0000,0xc1030000))
 def load(s,blob,dcache=True):
  d=Dev(dcache=dcache).boot();d.post(blob);d.cache.clear();d.call(SYM['m7c_poll']);return d
 def test_load_ok(s):
  blob,r=module();d=s.load(blob)
  st=d.w(0x2404a720,8);s.assertEqual(st[:3],(0x5453374d,2,0));s.assertEqual(st[3],len(blob));s.assertEqual(st[5],3);s.assertEqual(st[7],r['itcm'])
  h=struct.unpack_from('<15I',blob);s.assertEqual(d.w(0x2404a740,2),(h[13],h[14]))
  s.assertEqual(bytes(d.u.mem_read(0x8000,r['itcm'])),blob[r['itcm_off']:r['itcm_off']+r['itcm']],'ITCM segment copied')
  s.assertEqual(bytes(d.u.mem_read(0xc1000000+len(blob),8)),bytes(8),'bss zeroed (counters; init then set bss_ok and serial)')
  s.assertEqual(d.w(0x2404a080,5)[0],0x47444750);s.assertEqual(d.w(0x2404a080,5)[4],0x4f4b4f4b,'init ran after bss zeroing')
  ops=[a for a,v in d.cache];ic=ops.index(0xe000ef50)
  inv=[v for a,v in d.cache[:ic] if a==0xe000ef5c and 0xc1000000<=v<0xc1020000]
  cl=[v for a,v in d.cache[:ic] if a==0xe000ef70]
  s.assertEqual(sorted(set(inv)),list(range(0xc1000000,0xc1000000+len(blob),32)),'image lines invalidated before reading')
  s.assertEqual(sorted(set(cl)),list(range(0xc1000000,0xc1000000+len(blob)+r['bss'],32)),'image + bss cleaned/invalidated before I-cache invalidate')
  # one attempt per boot: a second poll does nothing
  d.u.mem_write(0x2404a740,struct.pack('<I',0));d.call(SYM['m7c_poll']);s.assertEqual(d.w(0x2404a740)[0],0)
 def test_load_nodcache(s):
  blob,_=module();d=s.load(blob,dcache=False);s.assertEqual(d.w(0x2404a720,2),(0x5453374d,2))
  s.assertFalse([a for a,v in d.cache if a!=0xe000ef50],'no D-cache ops with the D-cache off')
 def test_refusals(s):
  idx,stock=M.hook_table(SYM)
  for k in ('sum','magic','entry','init'):
   blob,_=module(k);d=s.load(blob)
   s.assertEqual(d.w(0x2404a720,3),(0x5453374d,3,2),k);s.assertEqual(d.w(0x2404a740,len(stock)),tuple(stock),k)
  blob,_=module();d=Dev().boot();d.post(blob[:-4]);d.call(SYM['m7c_poll']);s.assertEqual(d.w(0x2404a720,3)[1:],(3,2),'size mismatch')
  d=Dev().boot();d.post(blob);d.u.mem_write(0x2404a708,struct.pack('<I',0x24000000));d.call(SYM['m7c_poll']);s.assertEqual(d.w(0x2404a720,3)[1:],(3,1),'other source')
  d=Dev().boot();d.call(SYM['m7c_poll']);d.call(SYM['m7c_poll']);s.assertEqual(d.w(0x2404a720,3)[1:],(0,0),'no file: waiting, T stock')
  src=TMP/'refuse.c';src.write_text((H/'m7core'/'probe.c').read_text().replace('publish();return 0;}','publish();return 1;}'))
  blob,_=module(src=src);d=s.load(blob);s.assertEqual(d.w(0x2404a720,3)[1:],(3,3),'init refused');s.assertEqual(d.w(0x2404a740,len(stock)),tuple(stock))
 def test_veneers(s):
  d=Dev().boot()
  d.call(SYM['m7c_v0'],0x11,0x22);s.assertEqual(d.calls,[(0x0805d600,0x11,0x22)],'no module: stock')
  d.calls.clear();d.call(SYM['m7c_v1_r7'],0x33,0x44,regs={UC_ARM_REG_R7:0x7777});s.assertEqual(d.calls,[(0x08085140,0x33,0x44)]);s.assertEqual(d.w(0x2404a840)[0],0x7777)
  d.calls.clear();d.call(SYM['m7c_v1_r6'],0x55,0x66,regs={UC_ARM_REG_R6:0x6666});s.assertEqual(d.calls,[(0x08085140,0x55,0x66)]);s.assertEqual(d.w(0x2404a840)[0],0x6666)
  blob,_=module();d=s.load(blob);d.calls.clear()
  for i in range(256):d.call(SYM['m7c_v0'],0x11,0x22)
  d.call(SYM['m7c_v1_r7'],0x33,0x44,regs={UC_ARM_REG_R7:0x1234})
  s.assertEqual(d.calls,[(0x0805d600,0x11,0x22)]*256+[(0x08085140,0x33,0x44)],'module wrappers pass the arguments through to stock')
  s.assertEqual(d.w(0x2404a080,3),(0x47444750,256,0),'probe counted (ITCM wrapper ran)')
  # the patched sites reach the veneers
  vt=struct.unpack_from('<I',IMG,0x080b4bf0-B)[0];s.assertEqual(vt,SYM['m7c_v0']|1)
 def test_bg(s):
  d=Dev().boot();blob,_=module();d.post(blob);u=d.u
  u.reg_write(UC_ARM_REG_SP,0x2404ea00);[u.reg_write(UC_ARM_REG_R4+i,0x40+i) for i in range(4)];u.reg_write(UC_ARM_REG_R0,0x1234);u.reg_write(UC_ARM_REG_LR,0x08091efd)
  u.emu_start(M.BG|1,M.BG+4,count=2000000)
  s.assertEqual(u.reg_read(UC_ARM_REG_PC),M.BG+4);s.assertEqual(u.reg_read(UC_ARM_REG_R0),0x1234)
  sp=u.reg_read(UC_ARM_REG_SP);s.assertEqual(sp,0x2404ea00-0x14-0x24)
  s.assertEqual(d.w(sp+0x24,5),(0x40,0x41,0x42,0x43,0x08091efd),'stock prologue replayed')
  s.assertEqual(d.w(0x2404a720,2),(0x5453374d,2),'loader step ran')
 def test_revert(s):
  s.assertEqual(bytes(M.revert(IMG,W)),STOCK)
  changed=sum(1 for i in range(len(STOCK)) if STOCK[i]!=IMG[i]);s.assertLessEqual(changed,sum(len(n) for _,_,n,_ in W))
if __name__=='__main__':unittest.main(verbosity=2)
