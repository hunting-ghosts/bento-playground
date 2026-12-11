"""Package 3 (port 1.7.1): the Playground M7 core - resident part, MPU region and hook sites for stock 1.7.1.

  python3 tools/port171/m7core171.py apply  IN.bin OUT.bin [--heap]   # all writes, hash/byte guarded
  python3 tools/port171/m7core171.py revert IN.bin OUT.bin            # exact inverse (guards the patched bytes)
  python3 tools/port171/m7core171.py list                             # the write list (address, length, note)

Library: build_resident(base) -> (code, symbols); writes(base, heap=False) -> [(addr, old, new, note)]; apply / revert.
The full build (package 4) takes writes() after plugin_cut171.writes(); `--heap` adds the M7 heap-end lowering
(2404AA88 -> 24040000, five literals) that the K16 layer does in the full build - for standalone test images only.

What it changes (design and evidence: docs/port-1.7.1/M7CORE.md):
 1. MPU: the final `bl HAL_MPU_Enable` 08050CB2 of the stock M7 MPU setup 08050B20 -> `bl m7c_boot` (adds region 15 =
    C1000000/128 KB executable, write-back; then calls HAL_MPU_Enable with the stock argument). Regions 0..14 unchanged.
 2. SDRAM pool (M7 allocator 080A5B80 kind 3): .data initial values 24000160 (rest) 05000000 -> 04FE0000 and
    24000164 (next) C1000000 -> C1020000 (flash 080D8264 / 080D8268, the .data load image). C1000000..C1020000 is then
    never handed out by stock code.
 3. Loader: 08084CE0 (audio loop background work, only caller 08091EF8) `push {r4-r7,lr}; sub sp,#0x24` -> `b.w m7c_bg`.
 4. Hook sites (HOOKS): each jumps to a generated veneer `ldr ip,=T+4i; ldr pc,[ip]` (context veneers first store the
    owner register in M7C_CTX). T holds the stock target until m7core.bin installs its entry.
 5. Resident code in the bank-1 cave RES..RES_END (stock zero, asserted).
Every write carries the exact stock bytes it replaces (guard) and is reverted by `revert`. Nothing here is hardware-tested.
GPL-3.0-or-later."""
import os,sys,struct,hashlib,subprocess,tempfile,argparse
from pathlib import Path
H=Path(__file__).resolve().parent;SRC=H/'m7core'
BASE=0x08040000
STOCK171_SHA=None   # writes are guarded per site (exact bytes); the base may already carry other package writes
RES=0x080df000;RES_END=0x080dfd80          # resident code (bank-1 cave, M7 flash region 4 = executable for the M7); exp3m: 3,456 B (uses about 3,340 with the m7bus guard), 080DFD90..080DFFF0 = M4 code (build171 'plugin_m7tail')
MPU_EN_SITE=0x08050cb2;HAL_MPU_ENABLE=0x08044860;HAL_MPU_CONFIG=0x080447c0;MPU_SETUP=0x08050b20
POOL_REST=0x080d8264;POOL_NEXT=0x080d8268;LOAD=0xc1000000;REGION=0x20000;POOL_SIZE=0x05000000
BG=0x08084ce0;BG_CALLER=0x08091ef8
# stock replays the modules may call (they replace a hooked stock entry's first instructions): name -> (entry, n bytes)
# Evaluator 080A5F60 (1.6.1 0809FD80, 40/40 identical; plock_hooks.py ORIGINAL = `ldr r3,[r0,#0x30]; cmp r3,#0` + b.w +4)
REPLAYS={'m7c_eval_original':(0x080a5f60,'ldr r3,[r0,#0x30]; cmp r3,#0')}
# exp3 hardware fix (7 Dec): overflow heap (m7core_res.c m7c_malloc). Entry of the heap allocator 080AB918
# `push {r4,lr}; ldr r3,[pc,#0x94]` (literal 080AB9B0 = heap end) and the free range check 080AB618
# `ldr r2,[pc,#0x20]; cmp r0,r2` (literal 080AB63C = heap end; next 080AB61C `bhi` -> 080AB632 return, else 080AB61E).
MALLOC=0x080ab918;FREE_CHK=0x080ab618;HEAP2=0xc1020000;HEAP2_SIZE=0x10000;HEAP2_FLAG=0x2404a880
HEAP_END_LITS=(0x08040588,0x080ab63c,0x080ab9b0);HEAP_END=0x2404aa88;HEAP_END_PG=0x24040000
# exp3b hardware fix (7 Dec, L7 black screen): the other two words 2404AA88 are NOT the heap end but the M7 STACK GUARD
# (stack bottom): M7 main 080AD132 (literal 080AD458) writes the guard pattern there, the audio loop 08091E5A (literal
# 080920F4) stores 57AC2674 and checks it every pass (mismatch -> deliberate store to DEADBxxx = imprecise bus fault).
# Lowering them moved the guard to 24040000 = our K16/TF2 RAM -> the first write of ours there crashed the M7.
STACK_GUARD_LITS=(0x080920f4,0x080ad458)
RAM_LO=0x2404a000;RAM_HI=0x2404aa00   # exp3 fix: + 2404A880 overflow-heap flag; m7bus: + bus-fault blocks 2404A900/A980
# m7bus (8 Dec): M7 bus-fault guard. Stock HardFault entry 0804AE40: `tst.w lr,#4; ite eq; mrseq r0,msp; mrsne r0,psp;
# mov r1,lr; push.w {r4-r11}; mov r2,sp; bl 0804AE60` (0804AE60 = `push {r3,lr}; movs r3,#1; bl recorder 0804B440`).
HF_ENTRY=0x0804ae40;HF_SITE=0x0804ae56;HF_STOCK=0x0804ae60
SAFE_DMA_CALL=0x08058ba6;SAFE_PICK=0x08052e60   # cpu2 audio buffer Safe
# Hook sites (index = position). kind: 'vt' = a vtable slot word (site) holding the stock target; 'bl' = a `bl stock` at
# site; ctx = register whose value goes to M7C_CTX+4*ctx_word first (None = plain veneer).
# Evidence (1.6.8 -> 1.7.1, tools/port171/map168.py + callers): synth filter module process 0805BA00 -> 0805D600
# ("high": containing function identical modulo relocation), its vtable slot 080AC700 -> 080B4BF0 (the only word
# 0805D601 in the image; next slot 0805D501 as in 1.6.8). Sampler filter process 08082400 -> 08085140 ("high"); its
# three callers are exactly 08096D3E (postprocess 08096CA0, root r0 -> r7), 08077822 and 0809BFAA (r0 -> r6).
HOOKS=[
 dict(name='synth_filter',kind='vt',site=0x080b4bf0,stock=0x0805d601,ctx=None),
 dict(name='sampler_filter',kind='bl',site=0x08096d3e,stock=0x08085141,ctx=('r7',0)),
 dict(name='sampler_filter',kind='bl',site=0x08077822,stock=0x08085141,ctx=('r6',0)),
 dict(name='sampler_filter',kind='bl',site=0x0809bfaa,stock=0x08085141,ctx=('r6',0)),
]
# kind 'adapter' (session 5): an ADDED call inside a stock function, no stock target. The site's instructions `old`
# become `b.w adapter`; the resident adapter saves r0-r12, lr, APSR (and d0-d7 with fpu), moves the arguments (`args`),
# calls T[i], restores everything, replays `old` (or `replay`) and branches back to `back`. T[i] starts as m7c_nop
# (returns 0) - without m7core.bin the site does exactly the stock instructions. Evidence per entry in the note.
# Before `args` run, r0..r12 hold their values at the site (r0 is reloaded after the APSR save). result: register whose
# saved value gets T[i]'s return value (e.g. 'r1' = a modified argument). default: T[i] before m7core.bin is loaded -
# 'nop' (returns 0), 'one' (returns 1), 'arg1' (returns r1 unchanged) or a stock address. For 'sym' hooks (no site:
# the full build's own adapters call the resident veneer m7c_s_<name>) only name/default/note matter.
DEFAULTS={'nop':'m7c_nop','one':'m7c_one','arg1':'m7c_arg1'}
def adapter(name,site,old,args,back,fpu=True,replay=None,note='',result=None,default='nop'):
 return dict(name=name,kind='adapter',site=site,stock=None,ctx=None,old=old,args=args,back=back,fpu=fpu,
             replay=old if replay is None else replay,note=note,result=result,default=default)
def sym(name,default='nop',note=''):
 return dict(name=name,kind='sym',site=None,stock=None,ctx=None,default=default,note=note)
HOOKS+=[
 # TF2 Track FX (1.6.1 080A0510 / build_fx.py): mixer per-track strip render 080A66A0 (1.6.1 080A04C0) is identical
 # instruction for instruction up to the site (prologue r9 = mixer, r10 = track, r5 = strip, r4 = strip+12 = buffer;
 # its only caller 080A6A6A/080A6AA2 in mixer process 080A6981 = slot 2 of the mixer vtable 080B573C, strips at
 # mixer+0x18 step 0x108, count at +0x860 - all as in 1.6.1). Site: after the native Level (bl 0805D800), before pan.
 adapter('tf2',0x080a66f0,'vldr s15,[r5]','mov r0,r9; mov r1,r4; mov r2,r10; mov r3,r5',0x080a66f4,
         note='TF2 per-track Track FX after native Level, before pan and sends'),
 # R6.6 Transpose (1.6.1 0805F8E0 / 0805FE00 entry hooks, build_fx.py): note-on 08061920 and note-off 08061E80 are the
 # same functions as 1.6.1 with a new register allocation - argument use checked instruction by instruction (note-on:
 # r1 pitch -> record +0x10.., r2/r3/[sp+0x58]/[sp+0x5C] as before, frame 0x38; note-off: r1 pitch, r2 frame -> record
 # +4, r3 compared with 15, router = first stack word [sp+0x48] = 1.6.1 [sp+0x38] after the larger push). The 8-byte
 # prologues are position independent and are replayed as 1.7.1 has them. Pitch (r1) := T(s, pitch); default arg1.
 adapter('tr_note_pitch',0x08061920,'push.w {r4,r5,r6,r7,r8,r9,r10,lr}; add.w r4,r0,#0x8000','',0x08061928,fpu=False,
         result='r1',default='arg1',note='R6.6 transpose pitch at the native note-on entry'),
 adapter('tr_off_pitch',0x08061e80,'push.w {r4,r5,r6,r7,r8,r9,lr}; add.w r5,r0,#0x8000','',0x08061e88,fpu=False,
         result='r1',default='arg1',note='R6.6 transpose pitch at the native note-off entry'),
 # called by the full build's CH6 keyboard-pad adapters (int f(router, rec, pad, slot), 1 = kept): default 0 = native
 sym('tr_press',note='R6.6 keyboard pad press (CH6 adapters)'),sym('tr_release',note='R6.6 keyboard pad release'),
]
# Session 6: every other M7 site of the full build (m7core/sites171.py): register-transparent veneers; 'jmp' sites get a
# resident stock replay (m7c_r_<name>) as T's start value, 'bl'/'vt' sites the stock target. Their adapters are the
# module 'sites' (generated from the same table). The session-5 'sym' exports 7..19 are gone (the adapters call the
# module functions directly inside m7core.bin).
sys.path.insert(0,str(SRC));import sites171 as _S;sys.path.pop(0)
for _s in _S.hooks():
 HOOKS.append(dict(name=_s['name'],kind=_s['kind'],site=_s['site'],stock=(_s['stock']|1) if _s['stock'] else None,ctx=None,
                   old=_s['old'],back=_s['back'],replay=_s['replay'] or _s['old'],tv=True,note=_s['note'],default=None))
PATCHES=_S.patches()
def hook_table(sym=None):  # noqa: shadowing of sym() is local
 """index per distinct hook name, in order of first appearance; stock target per index (adapter hooks: m7c_nop, the
 resident 'return 0' - its address needs the resident symbols `sym`, else None)"""
 idx={};stock=[]
 for h in HOOKS:
  d=h.get('default','nop')
  if h['kind']=='jmp':st=(sym['m7c_r_'+h['name']]|1) if sym else None
  else:st=h['stock'] if h['kind'] in ('vt','bl') else d if isinstance(d,int) else (sym[DEFAULTS[d]]|1 if sym else None)
  if h['name'] not in idx:idx[h['name']]=len(stock);stock.append(st)
  assert stock[idx[h['name']]]==st,h
 _check_enum(idx)
 return idx,stock
def _check_enum(idx):
 """m7core_api.h enum M7C_HOOK_<NAME> must match the HOOKS order (module sources use the enum)"""
 import re
 e=dict((n.lower(),int(v)) for n,v in re.findall(r'M7C_HOOK_([A-Z0-9_]+)=(\d+)',(SRC/'m7core_api.h').read_text()))
 assert e==idx,('m7core_api.h hook enum differs from HOOKS',e,idx)
def _ks():
 import keystone
 return keystone.Ks(keystone.KS_ARCH_ARM,keystone.KS_MODE_THUMB)
def asm(s,addr):
 e,_=_ks().asm(s,addr);return bytes(e)
# Session 6: M7 reset (1.6.x K16 startup.s at 080404B6 + build_fx 'Initialize new M7-owned FX memory'): our RAM
# 24040000..24048DA0 is zeroed before stock .data/.bss init, the K16 state 24048CA0 gets its pad map, byte +12 = 1 and
# the magic. 1.7.1 site 080404B6 = `ldr r0,[pc,#0x90]; ldr r1,[pc,#0x90]` (the .data copy bounds 080ADFBC / 080AE00C;
# the translated startup.s still had the 1.6.1 value 080A5F9C for r0) - replayed with the values read from the image.
# Only with full=True (the full build; it implies the heap-end lowering).
RESET=0x080404b6
RESET_ZERO=((0x2404a880,1),(0x24040000,1296),(0x240416c0,208),(0x24048ca0,8),(0x24048c60,8),(0x24048a60,128),(0x24042000,6144))
def gen_reset(lits):
 z=''.join('ldr r0,=%#x\\n movs r1,#0\\n movw r2,#%d\\n 1: str r1,[r0],#4\\n subs r2,#1\\n bne 1b\\n '%(a,n) for a,n in RESET_ZERO)
 return ('__attribute__((naked,used)) void m7c_reset(void){__asm__ volatile("push.w {r0-r12,lr}\\n '+z+
  'ldr r0,=0x24048ca0\\n movs r1,#1\\n strb r1,[r0,#12]\\n movs r1,#0\\n 2: add.w r2,r0,#16\\n strb r1,[r2,r1]\\n adds r1,#1\\n '
  'cmp r1,#16\\n bne 2b\\n ldr r1,=0x31534d42\\n dsb\\n str r1,[r0]\\n pop.w {r0-r12,lr}\\n ldr r0,=%#x\\n ldr r1,=%#x\\n '
  'b.w BACK_%08x\\n .ltorg\\n");}'%(lits[0],lits[1],RESET+4))
RESET_LITS=None   # set by writes(full=True) before build_resident
HEAP_FIX=False    # set by writes(heap) before build_resident (exp3 hardware fix)
def gen_c():
 idx,stock=hook_table();defaults=[None]*len(stock)
 for h in HOOKS:
  if h['kind'] in ('adapter','sym'):defaults[idx[h['name']]]=h['default']
 L=['/* generated by tools/port171/m7core171.py - do not edit */','#include "m7core_api.h"',
  '__attribute__((used)) const u32 m7c_count=%d;'%len(stock),
  '__attribute__((naked,used)) u32 m7c_nop(void){__asm__ volatile("movs r0,#0\\n bx lr\\n");}',
  '__attribute__((naked,used)) u32 m7c_one(void){__asm__ volatile("movs r0,#1\\n bx lr\\n");}',
  '__attribute__((naked,used)) u32 m7c_arg1(void){__asm__ volatile("mov r0,r1\\n bx lr\\n");}',
  *['__attribute__((naked,used)) void m7c_r_%s(void);'%h['name'] for h in HOOKS if h['kind']=='jmp'],
  '__attribute__((used)) const u32 m7c_stock[%d]={%s};'%(len(stock),','.join(stock_init(i,s,d) for i,(s,d) in enumerate(zip(stock,defaults))))]
 assert len(stock)<=64
 done=set()
 for h in HOOKS:
  i=idx[h['name']];c=h['ctx'];name=veneer_name(h)
  if name in done:continue
  done.add(name)
  if h.get('tv'):
   body='push {r0,r1}\\n ldr r0,=%#x\\n ldr r0,[r0]\\n str r0,[sp,#4]\\n pop {r0,pc}\\n .ltorg\\n'%(0x2404a740+4*i)
   if h['kind']=='jmp':
    rp=nat(h['replay']).replace('BACK','BACK_%08x'%(h['back'] or 0))
    rp=re.sub(r'@([a-z]+)',lambda m:'.Lr_%s_%s'%(h['name'],m.group(1)),rp)
    tail=('\\n b.w BACK_%08x'%h['back']) if h['back'] else ''
    L.append('__attribute__((naked,used)) void m7c_r_%s(void){__asm__ volatile("%s%s\\n");}'%(h['name'],'\\n '.join(x.strip() for x in rp.split(';')),tail))
  elif h['kind']=='sym':
   body='ldr ip,=%#x\\n ldr pc,[ip]\\n .ltorg\\n'%(0x2404a740+4*i)
  elif h['kind']=='adapter':
   sv='push.w {r0-r12,lr}; mrs r0,APSR; push {r0,r1}; '+('vpush {d0-d7}; ' if h['fpu'] else '')
   rs=('vpop {d0-d7}; ' if h['fpu'] else '')+'pop {r0,r1}; msr APSR_nzcvq,r0; pop.w {r0-r12,lr}; '
   fo=64 if h['fpu'] else 0
   sv+='ldr r0,[sp,#%d]; '%(fo+8)
   res='str r0,[sp,#%d]; '%(fo+8+4*int(h['result'][1:])) if h['result'] else ''
   seq=sv+(h['args']+'; ' if h['args'] else '')+'ldr ip,=%#x; ldr ip,[ip]; blx ip; '%(0x2404a740+4*i)+res+rs+h['replay']+'; b.w BACK_%08x; .ltorg'%h['back']
   body='\\n '.join(x.strip() for x in seq.split(';'))+'\\n'
  else:
   body=('ldr ip,=%#x\\n str %s,[ip]\\n '%(0x2404a840+4*c[1],c[0]) if c else '')+'ldr ip,=%#x\\n ldr pc,[ip]\\n .ltorg\\n'%(0x2404a740+4*i)
  L.append('__attribute__((naked,used)) void %s(void){__asm__ volatile("%s");}'%(name,body))
 for n,(a,ins) in REPLAYS.items():
  L.append('__attribute__((naked,used)) void %s(void){__asm__ volatile("%s\\n b.w BACK_%08x\\n");}'%(n,'\\n '.join(x.strip() for x in ins.split(';')),a+len(asm(ins,a))))
 if RESET_LITS:L.append(gen_reset(RESET_LITS))
 if HEAP_FIX:
  L.append('__attribute__((naked,used)) void m7c_malloc_stock(void){__asm__ volatile("push {r4,lr}\\n ldr r3,=0x080ab9b0\\n ldr r3,[r3]\\n b.w BACK_080ab91c\\n .ltorg\\n");}')
  L.append('__attribute__((naked,used)) void m7c_free_chk(void){__asm__ volatile("ldr r2,=0x080ab63c\\n ldr r2,[r2]\\n cmp r0,r2\\n bls 1f\\n ldr r2,=%#x\\n cmp r0,r2\\n blo 2f\\n ldr r2,=%#x\\n cmp r0,r2\\n bhs 2f\\n 1: b.w BACK_080ab61e\\n 2: b.w BACK_080ab632\\n .ltorg\\n");}'%(HEAP2,HEAP2+HEAP2_SIZE))
 return '\n'.join(L)+'\n'
import re
def nat(s):
 """absolute addresses in resident replays -> NAT_<hex> symbols (PROVIDEd by build_resident with the Thumb bit)"""
 return re.sub(r'0x([0-9a-fA-F]{8})',lambda m:'NAT_%s'%m.group(1).lower(),s)
def stock_init(i,s,d):
 h=[x for x in HOOKS if hook_table()[0][x['name']]==i][0]
 if h['kind']=='jmp':return '(u32)&m7c_r_%s'%h['name']   # a Thumb function's address carries bit 0 already
 return '0x%08xu'%s if s is not None else '(u32)&%s'%DEFAULTS[d] if isinstance(d,str) else '0x%08xu'%d
def veneer_name(h):
 idx,_=hook_table();return 'm7c_v%d'%idx[h['name']]+('_%s'%h['ctx'][0] if h['ctx'] else '')+('_a%08x'%h['site'] if h['kind']=='adapter' else '') if h['kind']!='sym' else 'm7c_s_%s'%h['name']
def elf_symbols(path):
 out=subprocess.run(['llvm-readelf','-s','--wide',str(path)],capture_output=True,text=True,check=True).stdout;s={}
 for l in out.splitlines():
  f=l.split()
  if len(f)>=8 and f[0].endswith(':') and f[0][:-1].isdigit():s[f[7]]=int(f[1],16)
 return s
CFLAGS=['-target','thumb-freestanding-eabihf','-mcpu=cortex_m7+fp_armv8d16sp+fpregs+fpregs16+vfp4d16sp','-mfloat-abi=hard',
 '-mfpu=fpv5-sp-d16','-Os','-ffreestanding','-fno-builtin','-fno-stack-protector','-ffunction-sections','-fdata-sections','-nostdlib']
def build_resident(base=None):
 """compile m7core_res.c + generated veneers for RES; returns (bytes, symbols). Refuses .data/.bss and overflow."""
 with tempfile.TemporaryDirectory() as t:
  t=Path(t);(t/'gen.c').write_text(gen_c())
  ld=t/'res.ld'
  backs={h['back'] for h in HOOKS if h['kind'] in ('adapter','jmp') and h['back']}|{a+len(asm(i,a)) for a,i in REPLAYS.values()}|({RESET+4} if RESET_LITS else set())|({0x080ab91c,0x080ab61e,0x080ab632} if HEAP_FIX else set())|{HF_STOCK}
  nats=set()
  for h in HOOKS:
   if h['kind']=='jmp':nats|={int(x,16) for x in re.findall(r'NAT_([0-9a-f]{8})',nat(h['replay']))}
  ld.write_text(''.join('PROVIDE(BACK_%08x = %#x);\n'%(b,b|1) for b in sorted(backs))+''.join('PROVIDE(NAT_%08x = %#x);\n'%(b,b|1) for b in sorted(nats))+
   'PROVIDE(NAT_0x080447c0 = 0x080447c1);\nPROVIDE(NAT_0x08044860 = 0x08044861);\n'
   'MEMORY { fl (rx) : ORIGIN = %#x, LENGTH = %#x }\nSECTIONS { .text : { KEEP(*(.text.m7c_boot)) *(.text*) *(.rodata*) } > fl\n'
   ' .data : { *(.data*) } > fl\n .bss : { *(.bss*) *(COMMON) } > fl\n /DISCARD/ : { *(.ARM.exidx*) *(.ARM.extab*) *(.comment*) } }\n'%(RES,RES_END-RES))
  objs=[]
  for n,src in (('res',SRC/'m7core_res.c'),('gen',t/'gen.c')):
   o=t/(n+'.o');objs.append(str(o))
   subprocess.run([sys.executable,'-m','ziglang','cc',*CFLAGS,'-I',str(SRC),'-c',str(src),'-o',str(o)],check=True)
  e=t/'res.elf'
  undef=[*sum((['-u',n] for n in REPLAYS),[]),'-u','m7c_boot','-u','m7c_bg','-u','m7c_poll','-u','m7c_nop','-u','m7c_one','-u','m7c_arg1','-u','m7c_hf','-u','m7c_ring']+sum((['-u',veneer_name(h)] for h in HOOKS),[])+sum((['-u','m7c_r_'+h['name']] for h in HOOKS if h['kind']=='jmp'),[])+(['-u','m7c_reset'] if RESET_LITS else [])+(['-u','m7c_malloc','-u','m7c_free_chk','-u','m7c_malloc_stock'] if HEAP_FIX else [])
  subprocess.run(['ld.lld','--gc-sections','--no-undefined','--entry=m7c_boot',*undef,'--script='+str(ld),*objs,'-o',str(e)],check=True)
  sh=subprocess.run(['llvm-readelf','-S','--wide',str(e)],capture_output=True,text=True,check=True).stdout
  for sec in ('.data','.bss'):
   for l in sh.splitlines():
    f=l.replace('[',' ').replace(']',' ').split()
    if sec in f:
     i=f.index(sec);assert int(f[i+4],16)==0,('resident code must not have %s'%sec)
  sym={k:(v&~1 if k.startswith('m7c_') else v) for k,v in elf_symbols(e).items()};b=t/'res.bin'
  subprocess.run(['llvm-objcopy','-O','binary','--only-section=.text',str(e),str(b)],check=True)
  code=b.read_bytes()
 assert RES+len(code)<=RES_END,('resident too big',len(code))
 return code,sym
def _w(base,a,n):return bytes(base[a-BASE:a-BASE+n])
RESIDENT_VARIANTS=(('full',True,(0x080adfbc,0x080ae00c)),('heap',True,None),('plain',False,None))
def resident_of(image):
 """(code, symbols, variant) of the resident part that IS in `image` (a patched 1.7.1 image). The resident layout depends
 on the writes() flags (heap: m7c_malloc*/m7c_free_chk, full: m7c_reset), so its symbols (RES_m7c_eval_original for the
 modules) must come from the image, not from whatever flags this process last set (p171 synthlock: build_m7core.py ran
 build_resident with the defaults = 'plain' layout, the full build is 'full' -> RES_m7c_eval_original pointed at the
 veneer m7c_v42 = p15_prepare instead of the evaluator replay: every P14/P15 evaluated lock, L3 and plock ran the Mixer
 snapshot adapter + stock 0805D800 instead of the native evaluator). Exactly one variant must match byte for byte; the
 module flags are restored afterwards."""
 global RESET_LITS,HEAP_FIX
 saved=(RESET_LITS,HEAP_FIX);hits=[]
 try:
  for name,heap,lits in RESIDENT_VARIANTS:
   RESET_LITS,HEAP_FIX=lits,heap;code,sym=build_resident(image)
   if _w(image,RES,len(code))==code:hits.append((code,sym,name))
 finally:RESET_LITS,HEAP_FIX=saved
 assert len(hits)==1,('resident part of the image matches %d variants (want exactly 1: patched 1.7.1 image)'%len(hits),[h[2] for h in hits])
 code,sym,name=hits[0]
 for n,(a,ins) in REPLAYS.items():   # each replay the modules may call: the replayed stock instruction(s), then b.w back
  r=sym[n]&~1;rb=asm(ins,r);back=asm('b.w %#x'%(a+len(asm(ins,a))),r+len(rb))
  assert _w(image,r,len(rb)+len(back))==rb+back,('resident replay %s is not where the image has it'%n,hex(r))
 return code,sym,name
def writes(base,heap=False,full=False):
 """[(addr, old, new, note)] in application order; asserts the stock shape of every site first. full: the full build's
 M7 reset init (implies the heap-end lowering)"""
 global RESET_LITS,HEAP_FIX
 heap=heap or full;HEAP_FIX=heap
 if full:
  assert _w(base,RESET,4)==asm('ldr r0,[pc,#0x90]; ldr r1,[pc,#0x90]',RESET),'M7 reset site'
  RESET_LITS=tuple(struct.unpack_from('<I',base,((a+4)&~3)+0x90-BASE)[0] for a in (RESET,RESET+2))
  assert RESET_LITS==(0x080adfbc,0x080ae00c),RESET_LITS
 else:RESET_LITS=None
 code,sym=build_resident(base);W=[]
 def put(a,new,note,old=None):
  o=_w(base,a,len(new))
  if old is not None:assert o==old,('guard',hex(a),o.hex(),old.hex())
  W.append((a,o,bytes(new),note))
 ok=lambda a,s:_w(base,a,len(asm(s,a)))==asm(s,a)
 # 1 MPU
 assert ok(MPU_EN_SITE-2,'mov r0,r7') and ok(MPU_EN_SITE,'bl %#x'%HAL_MPU_ENABLE),'MPU setup tail (mov r0,r7; bl HAL_MPU_Enable)'
 assert ok(MPU_SETUP+8,'movs r7,#4'),'r7 = 4 (PRIVDEFENA) at the MPU setup'
 nb=asm('bl %#x'%sym['m7c_boot'],MPU_EN_SITE);assert len(nb)==4
 put(MPU_EN_SITE,nb,'m7core: MPU region 15 (C1000000/128 KB, exec) then HAL_MPU_Enable(4)',asm('bl %#x'%HAL_MPU_ENABLE,MPU_EN_SITE))
 # 2 pool
 put(POOL_REST,struct.pack('<I',POOL_SIZE-REGION-(HEAP2_SIZE if heap else 0)),'m7core: SDRAM pool kind 3 size -128 KB (-192 KB with the overflow heap)',struct.pack('<I',POOL_SIZE))
 put(POOL_NEXT,struct.pack('<I',LOAD+REGION+(HEAP2_SIZE if heap else 0)),'m7core: SDRAM pool kind 3 starts above the CODE region (and the overflow heap C1020000..C1030000)',struct.pack('<I',LOAD))
 # 3 loader entry
 assert ok(BG,'push {r4,r5,r6,r7,lr}; sub sp,#0x24') and ok(BG+4,'mov r4,r0'),'audio loop background work prologue'
 assert ok(BG_CALLER,'bl %#x'%BG),'its caller'
 put(BG,asm('b.w %#x'%sym['m7c_bg'],BG),'m7core: loader step in the audio loop background work (between blocks)',asm('push {r4,r5,r6,r7,lr}; sub sp,#0x24',BG))
 # 4 hooks
 for h in HOOKS:
  v=sym[veneer_name(h)]
  if h['kind']=='sym':continue
  if h['kind']=='jmp':
   o=asm(h['old'],h['site']);assert _w(base,h['site'],len(o))==o,('site changed',h['name'],hex(h['site']))
   n=asm('b.w %#x'%v,h['site']);assert len(o)>=4 and len(o)%2==0,h
   n+=asm('nop',0)*((len(o)-len(n))//2)
   put(h['site'],n,'m7core hook %s (site): %s'%(h['name'],h['note'][:120]),o);continue
  if h['kind']=='adapter':
   o=asm(h['old'],h['site']);n=asm('b.w %#x'%v,h['site']);assert len(o)>=4 and len(o)%2==0,h
   n+=asm('nop',0)*((len(o)-len(n))//2)
   put(h['site'],n,'m7core hook %s (adapter): %s'%(h['name'],h['note']),o)
  elif h['kind']=='vt':
   assert base.count(struct.pack('<I',h['stock']))==1,('vtable target referenced elsewhere',h)
   put(h['site'],struct.pack('<I',v|1),'m7core hook %s (vtable slot)'%h['name'],struct.pack('<I',h['stock']))
  else:
   put(h['site'],asm('bl %#x'%v,h['site']),'m7core hook %s (call site)'%h['name'],asm('bl %#x'%(h['stock']&~1),h['site']))
 for p in PATCHES:
  o=asm(p['old'],p['site']);n=asm(p['new'],p['site']);assert len(o)==len(n),p['name']
  put(p['site'],n,'m7core patch %s: %s'%(p['name'],p['note'][:120]),o)
 for n,(a,ins) in REPLAYS.items():assert ok(a,ins),('replayed stock entry changed',n,hex(a))
 assert ok(0x08096ca6,'mov r7,r0') and ok(0x08096d3a,'add.w r0,r4,#0xe0'),'postprocess: root in r7, filter at voice+E0'
 assert ok(0x08077622,'mov r6,r0') and ok(0x0809bf22,'mov r6,r0'),'owner in r6 at the other two voice renders'
 # 4b M7 bus-fault guard (m7bus): HardFault entry -> m7c_hf (resumes only SDRAM bus errors, else stock recorder)
 assert ok(HF_ENTRY,'tst.w lr,#4') and ok(HF_SITE-8,'mov r1,lr; push.w {r4,r5,r6,r7,r8,r9,r10,r11}; mov r2,sp'),'stock HardFault entry'
 assert ok(HF_STOCK,'push {r3,lr}; movs r3,#1') and ok(HF_STOCK+4,'bl 0x804b440'),'stock fault recorder call (cause 1)'
 put(HF_SITE,asm('bl %#x'%sym['m7c_hf'],HF_SITE),'M7 bus-fault guard: HardFault entry -> m7c_hf (diag block 2404A900; resume SDRAM bus errors, else stock recorder)',asm('bl %#x'%HF_STOCK,HF_SITE))
 # 4c cpu2 (9 Dec 2026): Audio Buffer "Safe +2.7 ms" (1.6.8 exp46/exp47 on 1.7.1; m7c_ring in m7core_res.c).
 #  08058BA6 bl 08058A20 (DMA start after the audio I/O init) -> bl m7c_ring (Safe = 3-block TX rings at 24050000)
 #  08058A38 / 08058A5A mov.w r2,#0x800 (the two TX DMA lengths, streams +44C / +448) -> ldr r2,=M7C_TXLEN; ldr r2,[r2]
 #    (literal in the DMA start's stock zero padding 08058A68)
 #  08052E60 TX half picker (r0 = stream 1 / 2, stock: wait for the DMA to leave the guard zone, return the free half 0/1):
 #    entry -> its dead nop padding 08052E6C: TXLEN != 0xC00 -> the stock body (byte for byte); Safe -> NDTR of that stream
 #    (stock 08058A80 with the stock object literal 08052ED0), slot after the next = table[(0xC00 - ndtr + 0x80) >> 10]
 #    = {2,0,1,2} (no waiting; the RX ring, still 2 blocks, paces the loop). Caves: 08052E48 (zero padding: TXLEN
 #    literal), 08052E6C / 08052EAC (dead nop.w padding), 08052ED4 (zero padding).
 #  080920A8 / 080920B8 it ne; movne rX,r8 (offset = 0 or one block) -> mul rX,rX,r8 (= slot x block; same for 0 / 1)
 SAFE_TXLEN=0x2404a884
 assert ok(SAFE_DMA_CALL,'bl 0x08058a20'),'DMA start after the I/O init'
 assert ok(0x08058a20,'push {r4,lr}; mov r4,r0') and ok(0x08058a24,'ldr.w r1,[r0,#0x444]')
 for a in (0x08058a28,0x08058a38,0x08058a48,0x08058a5a):assert ok(a,'mov.w r2,#0x800'),hex(a)
 assert ok(0x08058a34,'ldr.w r1,[r4,#0x44c]') and ok(0x08058a54,'ldr.w r1,[r4,#0x448]') and ok(0x08058a40,'bl 0x08049660') and ok(0x08058a62,'b.w 0x08049660'),'TX DMA starts +44C / +448'
 assert ok(0x08058a66,'nop') and _w(base,0x08058a68,0x18)==bytes(0x18),'DMA start padding'
 assert ok(SAFE_PICK,'push {r4,r5,r6,lr}; mov r5,r0') and ok(SAFE_PICK+4,'movw r4,#0xc350; mov r6,r1; b #0x08052e92'),'TX half picker'
 assert ok(0x08052e92,'mov r1,r5; ldr r0,[pc,#0x38]; bl 0x08058a80') and _w(base,0x08052ed0,4)==struct.pack('<I',0x2401c4dc),'picker: NDTR of its stream object'
 assert ok(0x08052ea8,'mov r0,r6; pop {r4,r5,r6,pc}') and ok(0x08052eca,'mov r0,r6; pop {r4,r5,r6,pc}')
 nop5=asm('nop.w',0)*5
 assert _w(base,0x08052e48,0x18)==bytes(0x18) and _w(base,0x08052e6c,20)==nop5 and _w(base,0x08052eac,20)==nop5 and _w(base,0x08052ed4,12)==bytes(12),'picker caves'
 assert ok(0x08058a80,'cmp r1,#2'),'NDTR getter'
 for a,c in ((0x0809209c,'bl 0x08052e60'),(0x080920ac,'bl 0x08052e60'),(0x080920a2,'subs r6,r0,#0'),(0x080920a8,'it ne; movne r6,r8'),(0x080920b0,'cmp r0,#0'),(0x080920b8,'it ne; movne r0,r8')):assert ok(a,c),('loop',hex(a))
 put(SAFE_DMA_CALL,asm('bl %#x'%sym['m7c_ring'],SAFE_DMA_CALL),'cpu2 audio buffer: DMA start through m7c_ring (Safe = 3-block TX rings 24050000)',asm('bl 0x08058a20',SAFE_DMA_CALL))
 put(0x08058a68,struct.pack('<I',SAFE_TXLEN),'cpu2 audio buffer: literal = TX ring length word M7C_TXLEN',bytes(4))
 put(0x08058a38,asm('ldr r2,[pc,#0x2c]; ldr r2,[r2]',0x08058a38),'cpu2 audio buffer: TX DMA length (+44C) = M7C_TXLEN (0x800 stock, 0xC00 Safe)',asm('mov.w r2,#0x800',0))
 put(0x08058a5a,asm('ldr r2,[pc,#0xc]; ldr r2,[r2]',0x08058a5a),'cpu2 audio buffer: TX DMA length (+448) = M7C_TXLEN',asm('mov.w r2,#0x800',0))
 put(0x08052e48,struct.pack('<I',SAFE_TXLEN),'cpu2 audio buffer: picker literal M7C_TXLEN (zero padding)',bytes(4))
 put(SAFE_PICK,asm('b.w 0x08052e6c',SAFE_PICK),'cpu2 audio buffer: TX half picker entry -> Safe test',asm('push {r4,r5,r6,lr}; mov r5,r0',SAFE_PICK))
 put(0x08052e6c,asm('push {r4,r5,r6,lr}; mov r5,r0; ldr.w r2,[pc,#-0x2c]; ldr r2,[r2]; cmp.w r2,#0xc00; bne #0x08052e64; mov r1,r0; b #0x08052eac',0x08052e6c),'cpu2 audio buffer: picker Safe test (Normal = the stock body)',nop5)
 put(0x08052eac,asm('ldr r0,[pc,#0x20]; bl #0x08058a80; rsb r0,r0,#0xc00; adds r0,#0x80; lsrs r0,r0,#10; b #0x08052ed4',0x08052eac)+bytes([2,0,1,2]),'cpu2 audio buffer: Safe slot = the one after the next (table 2,0,1,2)',nop5)
 put(0x08052ed4,bytes.fromhex('aff21c01')+asm('ldrb r0,[r1,r0]; pop {r4,r5,r6,pc}',0x08052ed8),'cpu2 audio buffer: Safe slot lookup + return',bytes(8))
 put(0x080920a8,asm('mul r6,r6,r8',0x080920a8),'cpu2 audio buffer: TX offset 1 = slot x block (stock: 0 / one block)',asm('it ne; movne r6,r8',0x080920a8))
 put(0x080920b8,asm('mul r0,r0,r8',0x080920b8),'cpu2 audio buffer: TX offset 2 = slot x block',asm('it ne; movne r0,r8',0x080920b8))
 # 5 resident code
 assert _w(base,RES-0x10,RES_END-RES+0x10)==bytes(RES_END-RES+0x10),'resident cave (with a 16-byte guard below) must be stock zero'
 put(RES,code,'m7core resident: boot, loader, %d veneers'%len(HOOKS),bytes(len(code)))
 # RAM: no stock literal into the loader / mailbox RAM
 for i in range(0,len(base)-3,4):
  v=struct.unpack_from('<I',base,i)[0];assert not RAM_LO<=v<RAM_HI,('stock literal into m7core RAM',hex(BASE+i))
 if heap:
  for a in STACK_GUARD_LITS:assert _w(base,a,4)==struct.pack('<I',HEAP_END),('stack guard literal',hex(a))
  for a in HEAP_END_LITS:put(a,struct.pack('<I',HEAP_END_PG),'M7 heap end 2404AA88 -> 24040000 (our M7 RAM 24040000..2404AA88)',struct.pack('<I',HEAP_END))
  # exp3 hardware fix: overflow heap in SDRAM (stock 1.7.1 needs ~138.5 KB at start, the lowered heap has 128.3 KB)
  assert ok(MALLOC,'push {r4,lr}; ldr r3,[pc,#0x94]') and ok(MALLOC+4,'ldr r2,[pc,#0x94]'),'heap allocator entry'
  assert ok(FREE_CHK,'ldr r2,[pc,#0x20]; cmp r0,r2') and ok(FREE_CHK+4,'bhi #0x80ab632'),'free range check'
  assert ok(0x080ab632,'pop {r3,pc}') and _w(base,0x080ab9b0,4)==struct.pack('<I',HEAP_END) and _w(base,0x080ab63c,4)==struct.pack('<I',HEAP_END)
  assert _w(base,0x080ab9b8,4)==struct.pack('<I',0x24000178) and _w(base,0x080ab6d4,4)==struct.pack('<I',0x24000178),'free list head 24000178'
  put(MALLOC,asm('b.w %#x'%sym['m7c_malloc'],MALLOC),'M7 heap overflow (exp3 fix): heap allocator entry -> m7c_malloc (64 KB SDRAM block C1020000 appended once when stock runs out)',asm('push {r4,lr}; ldr r3,[pc,#0x94]',MALLOC))
  put(FREE_CHK,asm('b.w %#x'%sym['m7c_free_chk'],FREE_CHK),'M7 heap overflow (exp3 fix): free accepts the SDRAM block C1020000..C1030000 too',asm('ldr r2,[pc,#0x20]; cmp r0,r2',FREE_CHK))
 if full:
  put(RESET,asm('b.w %#x'%sym['m7c_reset'],RESET),'M7 reset: zero our RAM, K16 state magic + pad map (1.6.x startup.s + FX memory init), then stock',asm('ldr r0,[pc,#0x90]; ldr r1,[pc,#0x90]',RESET))
 # no overlaps
 s=sorted((a,a+len(n)) for a,_,n,_ in W)
 for (a0,e0),(a1,e1) in zip(s,s[1:]):assert e0<=a1,('overlap',hex(a0),hex(a1))
 return W
def apply(base,W):
 b=bytearray(base)
 for a,o,n,_ in W:
  assert bytes(b[a-BASE:a-BASE+len(o)])==o,('guard',hex(a));b[a-BASE:a-BASE+len(n)]=n
 return b
def revert(img,W):
 b=bytearray(img)
 for a,o,n,_ in reversed(W):
  assert bytes(b[a-BASE:a-BASE+len(n)])==n,('not our bytes',hex(a));b[a-BASE:a-BASE+len(o)]=o
 return b
if __name__=='__main__':
 p=argparse.ArgumentParser();p.add_argument('cmd',choices=['apply','revert','list']);p.add_argument('inp',nargs='?');p.add_argument('out',nargs='?')
 p.add_argument('--heap',action='store_true');p.add_argument('--full',action='store_true');p.add_argument('--stock',default=os.environ.get('STOCK171','fw171/bento1.bin'))
 a=p.parse_args()
 if a.cmd=='list':
  for ad,o,n,note in writes(open(a.stock,'rb').read(),a.heap,a.full):print('%08x %5d  %s'%(ad,len(n),note))
 elif a.cmd=='apply':
  base=open(a.inp,'rb').read();img=apply(base,writes(base,a.heap,a.full));open(a.out,'wb').write(img)
  print('m7core: %s sha256 %s'%(a.out,hashlib.sha256(img).hexdigest()))
 else:
  # revert needs the write list computed on the unpatched base: rebuild it from the stock image (same sites)
  stock=open(a.stock,'rb').read();img=open(a.inp,'rb').read();out=revert(img,writes(stock,a.heap,a.full));open(a.out,'wb').write(out)
  print('m7core reverted: %s sha256 %s'%(a.out,hashlib.sha256(out).hexdigest()))
