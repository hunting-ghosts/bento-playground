"""p171 (7 Dec 2026, exp3 hardware failure): run the M7 start of a 1.7.1 image in Unicorn up to the audio loop.
Peripherals are MMIO that alternate 0xFFFFFFFF / 0 per read (every ready/busy poll ends), HAL_GetTick advances, the
display-ID check 080710CA is passed (no DSI). Reports: where it stopped (hot PCs; the audio loop = 080AD940/08084CE0),
heap allocator results (080AB918: calls, failures, lowest block), named allocations (080A5B80), AXI pages written,
FMC writes, and - with DEADJSON=LAYOUT_LEFT.json - every execution/read in the reclaimed ranges below 08100000.
  [DEADJSON=OUT/LAYOUT_LEFT.json] python3 tools/port171/m7boot171.py IMAGE [INSTRUCTIONS]
Findings 7 Dec: stock needs ~138.5 KB heap before the audio loop; lowered heap (24040000) -> "heap exhausted ... crash";
the M7 calls 080A8C60/080A8C80 (deadall171 had declared them dead). GPL-3.0-or-later."""
import sys,struct,collections
from unicorn import *
from unicorn.arm_const import *
B=0x08040000
img=open(sys.argv[1],'rb').read();stock=open('fw171/bento1.bin','rb').read()
N=int(sys.argv[2]) if len(sys.argv)>2 else 20_000_000
u=Uc(UC_ARCH_ARM,UC_MODE_THUMB);u.ctl_set_cpu_model(UC_CPU_ARM_CORTEX_M7)
for a,n in [(0x08000000,0x200000),(0x00000000,0x10000),(0x1ff00000,0x100000),(0x10000000,0x50000),(0x20000000,0x20000),(0x24000000,0x80000),(0x30000000,0x48000),(0x38000000,0x10000),(0x38800000,0x1000),(0xc0000000,0x8000000),(0xe0000000,0x100000)]:u.mem_map(a,n)
u.mem_write(B,img)
import os as _os
if _os.environ.get('M7CORE'):
  # SDRAM code (MPU region 15 on the device): Unicorn has no M7 MPU; a virtual TLB with identity RWX mappings lifts the
  # default-map XN of C0000000..DFFFFFFF
  u.ctl_set_tlb_mode(UC_TLB_VIRTUAL)
  def tlb(uc,vaddr,acc,entry,ud):
    entry.paddr=vaddr;entry.perms=7;return True
  u.hook_add(UC_HOOK_TLB_FILL,tlb)
cnt=[0];tog=collections.Counter();preads=collections.Counter()
def rd(uc,off,size,ud):
  base=ud;tog[base+off]+=1;preads[base+off]+=1
  return 0xffffffff if tog[base+off]&1 else 0
FMCW=[]
def wr(uc,off,size,val,ud):
  if ud==0x52000000 and 0x4000<=off<0x4200 and len(FMCW)<50:FMCW.append((hex(0x52000000+off),hex(val),cnt[0]))
for base in range(0x40000000,0x60000000,0x1000000):u.mmio_map(base,0x1000000,rd,base,wr,base)
for base in (0x60000000,):u.mmio_map(base,0x1000000,rd,base,wr,base)
u.reg_write(UC_ARM_REG_C1_C0_2,0xf<<20);u.reg_write(UC_ARM_REG_FPEXC,0x40000000)
sp,pc=struct.unpack_from('<II',img,0)
u.reg_write(UC_ARM_REG_SP,sp)
zero=[];o=0
while o<len(stock):
  if stock[o]!=0 and img[o]==0 and o+16<=len(img) and img[o:o+16]==bytes(16):
    s=o
    while o<len(img) and img[o]==0:o+=1
    zero.append((B+s,B+o))
  else:o+=1
print('zeroed ranges',len(zero),sum(b-a for a,b in zero))
hits=[]
pcs=collections.Counter();last=[0]
def code(uc,a,sz,ud):
  cnt[0]+=1
  if cnt[0]%64==0:pcs[a&~0xf]+=1
import json,os
if os.environ.get('DEADJSON'):
  zero=[(int(r['dead'][0],16),int(r['dead'][1],16)) for r in json.load(open(os.environ['DEADJSON']))['regions'] if 'dead' in r and int(r['dead'][0],16)<0x08100000]
  rh=[]
  for lo,hi in zero:u.hook_add(UC_HOOK_MEM_READ,lambda uc,acc,a,sz,v,d:rh.append((a,uc.reg_read(UC_ARM_REG_PC))),begin=lo,end=hi-1)
for lo,hi in zero:u.hook_add(UC_HOOK_CODE,lambda uc,a,s,d:hits.append((a,uc.reg_read(UC_ARM_REG_LR))) if len(hits)<2000 else None,begin=lo,end=hi-1)
u.hook_add(UC_HOOK_CODE,code)
TICK=struct.unpack_from('<I',img,0x080441e8-B)[0]
def tick(uc,a,s,d):
  v=struct.unpack('<I',uc.mem_read(TICK,4))[0];uc.mem_write(TICK,struct.pack('<I',v+1))
u.hook_add(UC_HOOK_CODE,tick,begin=0x080441e0,end=0x080441e0)
SKIP={0x080710ca:0x080710bf}
for a,t in SKIP.items():u.hook_add(UC_HOOK_CODE,lambda uc,x,s,d,t=t:uc.reg_write(UC_ARM_REG_PC,t),begin=a,end=a)
hw=[0,0]
def mw(uc,acc,a,sz,v,d):
  if a>hw[0]:hw[0]=a
u.hook_add(UC_HOOK_MEM_WRITE,mw,begin=0x24020aa8,end=0x2403ffff)
def mw2(uc,acc,a,sz,v,d):hw[1]+=1
u.hook_add(UC_HOOK_MEM_WRITE,mw2,begin=0x24040000,end=0x2404aa87)
al=dict(n=0,fail=[],lo=0xffffffff,big=0)
def am(uc,a,s,d):
  if uc.reg_read(UC_ARM_REG_R4)==0:print('FAIL at insn',cnt[0])
  r=uc.reg_read(UC_ARM_REG_R4);al['n']+=1
  if r==0:al['fail'].append(hex(uc.reg_read(UC_ARM_REG_LR)))
  elif r<al['lo']:al['lo']=r
u.hook_add(UC_HOOK_CODE,am,begin=0x080ab956,end=0x080ab956)
allocs=[]
def na(uc,a,s,d):
  r0,r1,r2=[uc.reg_read(x) for x in (UC_ARM_REG_R0,UC_ARM_REG_R1,UC_ARM_REG_R2)]
  try:nm=bytes(uc.mem_read(r0,40)).split(b'\0')[0].decode('latin1')
  except Exception:nm='?'
  allocs.append((nm,r1,r2,hex(uc.reg_read(UC_ARM_REG_LR))))
u.hook_add(UC_HOOK_CODE,na,begin=0x080a5b80,end=0x080a5b80)
pages=set()
u.hook_add(UC_HOOK_MEM_WRITE,lambda uc,acc,a,sz,v,d:pages.add(a>>10),begin=0x24000000,end=0x2407ffff)
if os.environ.get('M7CORE'):
  core=open(os.environ['M7CORE'],'rb').read();u.mem_write(0xc1000000,core)
  at=int(os.environ.get('M7CORE_AT','0'))
  def post(uc,a,s,d):
    if cnt[0]>=at and not post.done:
      post.done=1;uc.mem_write(0x2404a700,struct.pack('<4I',0x4c44374d,1,0xc1000000,len(core)));print('mailbox posted at insn',cnt[0])
      if os.environ.get('LADDER'): # Playground 1.1: Track FX mail (all sections off) + Ladder mail with the Ladder ON on all 8 tracks, as fx_ui.c posts them
        fx=[0,120,0,1000,0,100,6000,0,0,-18,3,10,120,1,0,100,4,1]
        uc.mem_write(0x24041440,struct.pack('<10I',0x324d5846,2,*[0x100+t for t in range(8)])+b''.join(struct.pack('<18i',*fx) for _ in range(8))+struct.pack('<I',8))
        uc.mem_write(0x2404a400,struct.pack('<2I',0x3244414c,2)+b''.join(struct.pack("<8h",1,300+200*t,600,400,500,200,500,100) for t in range(8)));print('ladder mail posted')
  post.done=0
  u.hook_add(UC_HOOK_CODE,post,begin=0x080df000,end=0x080dffff)
if os.environ.get('DMA'):
  per=int(os.environ['DMA']);dma=[0,0]
  def dmah(uc,a,s,d):
    dma[1]+=1
    if dma[1]%per==0:
      r4=uc.reg_read(UC_ARM_REG_R4);v=struct.unpack('<I',uc.mem_read(r4+0x1c,4))[0];uc.mem_write(r4+0x1c,struct.pack('<I',v+1));dma[0]+=1
  u.hook_add(UC_HOOK_CODE,dmah,begin=0x08091e80,end=0x08091e80)
if os.environ.get('WATCH'):
  wlo,whi=[int(x,16) for x in os.environ['WATCH'].split('-')];wl=[]
  u.hook_add(UC_HOOK_MEM_WRITE,lambda uc,acc,a,sz,v,d:wl.append((hex(uc.reg_read(UC_ARM_REG_PC)),hex(a),hex(v&0xffffffff),cnt[0])) if len(wl)<40 else None,begin=wlo,end=whi)
if os.environ.get('REGCHK'):
  RR=[UC_ARM_REG_R4,UC_ARM_REG_R5,UC_ARM_REG_R6,UC_ARM_REG_R7,UC_ARM_REG_R8,UC_ARM_REG_R9,UC_ARM_REG_R10,UC_ARM_REG_R11,UC_ARM_REG_SP]
  a0,a1=[int(x,16) for x in os.environ['REGCHK'].split('-')];saved=[None];bad=[]
  u.hook_add(UC_HOOK_CODE,lambda uc,a,s,d:saved.__setitem__(0,[uc.reg_read(r) for r in RR]),begin=a0,end=a0)
  def chk(uc,a,s,d):
    now=[uc.reg_read(r) for r in RR]
    if saved[0] and now!=saved[0] and len(bad)<5:bad.append((cnt[0],[hex(x) for x in saved[0]],[hex(x) for x in now]))
  u.hook_add(UC_HOOK_CODE,chk,begin=a1,end=a1)
if os.environ.get('SAFE'):u.mem_write(0x3800fff0,struct.pack('<I',0x50474153))   # cpu2: Audio Buffer Safe request word 'PGAS'
err=None
try:u.emu_start(pc|1,0,count=N)
except UcError as e:err=e
p=u.reg_read(UC_ARM_REG_PC)
print('stop pc %08x err %s insns %d hits %s'%(p,err,cnt[0],sorted(set((hex(a),hex(l)) for a,l in hits))[:40]))
print('hot',[(hex(a),c) for a,c in pcs.most_common(8)])
print("lr %08x sp %08x"%(u.reg_read(UC_ARM_REG_LR),u.reg_read(UC_ARM_REG_SP)),[hex(u.reg_read(r)) for r in (UC_ARM_REG_R0,UC_ARM_REG_R1,UC_ARM_REG_R2,UC_ARM_REG_R3,UC_ARM_REG_R4)])
print('dead reads',[(hex(a),hex(p)) for a,p in rh[:10]] if os.environ.get('DEADJSON') else '')
print('heap high-water %08x (used %d B of start 24020AA8); writes into 24040000..2404AA88: %d'%(hw[0],hw[0]-0x24020aa8,hw[1]))
print('malloc calls %d fails %s lowest block %08x'%(al['n'],al['fail'][:5],al['lo']))
import collections
c=collections.defaultdict(lambda:[0,0])
for nm,k,sz,lr in allocs:c[k][0]+=1;c[k][1]+=sz
print('named allocs by kind',dict(c))
for x in sorted(allocs,key=lambda x:-x[2]):
  if x[1] not in (3,4):print(x)
rs=[];prev=None
for p in sorted(pages):
  if prev is not None and p==prev+1:rs[-1][1]=p
  else:rs.append([p,p])
  prev=p
print('AXI written (KB pages):',[('%08x'%(a<<10),'%08x'%((b+1)<<10)) for a,b in rs])
print('ORDER',[(i,n,k) for i,(n,k,s,l) in enumerate(allocs)][:80])
print('FMC writes',FMCW[:12])
if os.environ.get('M7CORE'):print('M7ST',[hex(x) for x in struct.unpack('<8I',u.mem_read(0x2404a720,32))],'T',[hex(x) for x in struct.unpack('<8I',u.mem_read(0x2404a740,32))])
if os.environ.get('DMA'):print('dma halves',dma[0])
print('TX %08x %08x desc %08x %08x txlen %08x'%tuple(struct.unpack('<I',u.mem_read(x,4))[0] for x in (0x2401c4dc+0x448,0x2401c4dc+0x44c,0x2401f008,0x2401f00c,0x2404a884)))   # cpu2
if os.environ.get('WATCH'):print('WATCH',wl)
if os.environ.get('REGCHK'):print('REGCHK',bad)
r7=u.reg_read(UC_ARM_REG_R7);print('r7',hex(r7),'[r7]',hex(struct.unpack('<I',u.mem_read(r7,4))[0]) if 0x24000000<=r7<0x24080000 else '?','r4..r11',[hex(u.reg_read(r)) for r in (UC_ARM_REG_R4,UC_ARM_REG_R5,UC_ARM_REG_R6,UC_ARM_REG_R8,UC_ARM_REG_R9,UC_ARM_REG_R10,UC_ARM_REG_R11)])
