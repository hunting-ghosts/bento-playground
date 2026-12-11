r"""exp36 Part B: audio-core (M7) patches of Playground, 1.6.8 native addresses (this directory is not translated by
make_tree). See docs/m7ext/DESIGN.md. GPL-3.0-or-later.

Maintainer decision (29 Nov): no audio buffer setting; the audio I/O init, DMA setup, NDTR getters and the audio loop
0808E9E0 stay byte-identical to stock (check_stock, called by build_fx.py after all writes). The withdrawn boot-time
64-frame option is in Git history (e174c11..fa5452b) and docs/m7ext/DESIGN.md section 1.

M7 extension (code from \Playground\m7.bin in ITCM, port/m7x_audio.cpp):
- boot(aa) (one bl appended to the M7 startup adapter of build_fx.py at 080404B6, before main and before any audio):
  m7x_init, the hook table 2404CE40 gets the stock targets, the status line 2404CE20 is reset (cleaned if the D-cache is on).
- 08081FA0 (the audio loop's background work; its only caller is the loop's idle call 0808EA94, so it runs only between
  blocks): its first two instructions `push {r4,r5,r6,lr}; sub sp,#0x20` become `b.w m7x_bg`, which runs the loader
  step, then those two instructions, and continues at 08081FA4. The loop itself is unchanged.
- Hook 0: synth filter module process, vtable 080AC6F4 slot 3 (080AC700 = 0805BA01; the class is constructed only by
  the generic synth voice 0807FB40, Filter 1 / Filter 2; no other reference to 0805BA01) -> veneer m7x_v0.
- Hook 1: sampler filter process 08082400 at all three callers, each with its owner object in the context word
  2404CE48 (then T[1]):
  0809389E in the sampler root's voice postprocess 08093800 (root r0 -> r7; root vtable 080ACE3C) -> m7x_s1 (r7);
  08075822 in 08075600 (r0 -> r6 at 08075622; called by the generic instrument process 08074020 with its this,
  vtable 080ACB00) and 0809876A in 080986C0 (r0 -> r6 at 080986E2; called by 080978A0 with its this, vtable
  080ACEC4, process 0809B781 at slot 2) -> m7x_s2 (r6). All three classes share the base slot 3 080545E1; handle +0C.
A veneer jumps through the hook table (stock target until an extension installs its entry).
"""
import struct
BG=0x08081fa0;BG_CALLER=0x0808ea94
FILTER_VT_SLOT=0x080ac700;FILTER_PROCESS=0x0805ba01
SAMPLER_FILTER=0x08082400;SAMPLER_SITES=(0x0809389e,0x08075822,0x0809876a);SAMPLER_SITE=0x0809389e;CONTEXT=0x2404ce48
MAIL=0x2404ce00;STATUS=0x2404ce20;TABLE=0x2404ce40;STAGE=0x2404d100;STAGE_MAX=0x2f00;PADS=0x2404d000;ITCM=0x00008000;ITCM_MAX=0x8000;HOOKS=2
# stock audio I/O that must stay byte-identical (the withdrawn buffer patch touched these): DMA start with its padding,
# both NDTR getters with their padding, the I/O init and its DMA-start call, the whole audio loop
STOCK_RANGES=((0x08057040,0x080570c0),(0x08057140,0x08057160),(0x080571c0,0x080571e0),(0x080571e0,0x08057640),(0x0808e9e0,0x0808ee20))
def boot(aa):
 return 'bl %#x; '%aa['m7x_init'] # in the M7 startup adapter (port/m7x_audio.cpp m7x_init: stock hook targets, status reset)
def m7(base,BASE,asm,put,image,aa):
 ok=lambda a,s:base[a-BASE:a-BASE+len(asm(s,a))]==asm(s,a)
 assert ok(BG,'push {r4,r5,r6,lr}; sub sp,#0x20') and ok(BG+4,'mov r4,r0'),'audio loop background work prologue'
 assert ok(BG_CALLER,'bl %#x'%BG),'its only caller'
 assert struct.unpack_from('<I',base,FILTER_VT_SLOT-BASE)[0]==FILTER_PROCESS and struct.unpack_from('<I',base,FILTER_VT_SLOT+4-BASE)[0]==0x0805b901,'synth filter vtable'
 assert base.count(struct.pack('<I',FILTER_PROCESS))==1,'synth filter process referenced elsewhere'
 for a in SAMPLER_SITES:assert ok(a,'bl %#x'%SAMPLER_FILTER),hex(a)
 assert all(0x080dc400<=aa[n]<0x080e0000 for n in ('m7x_bg','m7x_v0','m7x_s1','m7x_s2','m7x_init'))
 b=asm('b.w %#x'%aa['m7x_bg'],BG);assert len(b)==4
 put(BG,b,'exp36 M7 extension: loader step in the audio loop background work (between blocks), then its stock body')
 put(FILTER_VT_SLOT,struct.pack('<I',aa['m7x_v0']|1),'exp36 M7 extension hook 0: synth filter process (stock 0805BA00 without an extension)')
 assert ok(SAMPLER_SITE-4,'add.w r0,r4,#0xe0') and ok(0x08093806,'mov r7,r0'),'postprocess: root in r7, filter at voice+E0'
 put(SAMPLER_SITE,asm('bl %#x'%aa['m7x_s1'],SAMPLER_SITE),'exp36 M7 extension hook 1: sampler voice filter with its pad root (stock 08082400 without an extension)')
 assert ok(0x08075622,'mov r6,r0') and ok(0x080986e2,'mov r6,r0'),'owner in r6 at the other two voice renders'
 for a in SAMPLER_SITES[1:]:put(a,asm('bl %#x'%aa['m7x_s2'],a),'exp36 M7 extension hook 1: sampler voice filter with its owner (r6) (stock 08082400 without an extension)')
 audio_safe(base,BASE,asm,put,image,aa)
# exp46 audio buffer "Safe" (2 Dec 2026): TX rings of 3 blocks, chosen at boot (m7x_audio.cpp m7x_ring); Normal
# computes exactly the stock values. Sites (stock shapes asserted):
#  080571C6 bl 08057040 (DMA start after the I/O init) -> bl m7x_ring
#  08057058 / 0805707A mov.w r2,#0x800 (the two TX DMA lengths) -> ldr r2,[pc]; ldr r2,[r2] (LEN 240419F8; literal 08057088)
#  0808EC3C / 0808EC4C bl 08051D20 (TX half picker) -> bl PICK (cave 080D10B0): Normal = b.w 08051D20; Safe = the slot after
#    the next (0 / 1 / 2) of the 0xC00 ring (TX NDTR 080570A0 of the picker's own stream object, guard 0x80 words)
#  0808EC48 / 0808EC58 it ne; movne rX,r8 (offset = 0 or one block) -> mul rX,rX,r8 (= slot x block; same for 0 / 1)
LEN=0x240419f8;PICK=0x080d10b0;PICK_END=0x080d10f0
SAFE_SITES={0x080571c6:4,0x08057058:4,0x0805707a:4,0x08057088:4,0x0808ec3c:4,0x0808ec4c:4,0x0808ec48:4,0x0808ec58:4}
def audio_safe(base,BASE,asm,put,image,aa):
 ok=lambda a,s:base[a-BASE:a-BASE+len(asm(s,a))]==asm(s,a)
 assert ok(0x080571c6,'bl 0x08057040'),'DMA start after the I/O init'
 for a in (0x08057048,0x08057058,0x08057068,0x0805707a):assert ok(a,'mov.w r2,#0x800'),hex(a)
 assert ok(0x08057054,'ldr.w r1,[r4,#0x44c]') and ok(0x08057074,'ldr.w r1,[r4,#0x448]'),'TX DMA buffers +44C / +448'
 assert ok(0x08057086,'nop') and base[0x08057088-BASE:0x080570a0-BASE]==bytes(0x18),'DMA start padding'
 for a in (0x0808ec3c,0x0808ec4c):assert ok(a,'bl 0x08051d20'),hex(a)
 assert ok(0x0808ec42,'subs r6,r0,#0') and ok(0x0808ec48,'it ne; movne r6,r8') and ok(0x0808ec50,'cmp r0,#0') and ok(0x0808ec58,'it ne; movne r0,r8'),'loop offsets'
 assert ok(0x08051d54,'ldr r0,[pc,#0x38]') and ok(0x08051d56,'bl 0x080570a0'),'picker: its stream object literal, TX NDTR'
 obj=struct.unpack_from('<I',base,0x08051d90-BASE)[0]
 assert base[PICK-0x10-BASE:PICK_END+0x10-BASE]==bytes(PICK_END-PICK+0x20),'PICK cave (with 16-byte guards) must be stock zero'
 put(0x080571c6,asm('bl %#x'%aa['m7x_ring'],0x080571c6),'exp46 audio buffer: DMA start through m7x_ring (Safe = 3-block TX rings)')
 put(0x08057088,struct.pack('<I',LEN),'exp46 audio buffer: literal = TX ring length word')
 for a in (0x08057058,0x0805707a):
  b=asm('ldr r2,[pc,#%d]; ldr r2,[r2]'%(0x08057088-((a+4)&~3)),a);assert len(b)==4
  put(a,b,'exp46 audio buffer: TX DMA length = LEN (0x800 stock, 0xC00 Safe)')
 # Keystone puts `ldr rX,=v` constants right behind the instruction (they would run as code): literals laid out by hand
 def pick(l1,l2):return ('ldr r2,[pc,#%d]; ldr r2,[r2]; cmp.w r2,#0xc00; beq safe; b.w 0x08051d20; '
       'safe: push {r4,lr}; mov r1,r0; ldr r0,[pc,#%d]; bl 0x080570a0; rsb r0,r0,#0xc00; adds r0,#0x80; cmp.w r0,#0xc00; it hs; subhs.w r0,r0,#0xc00; '
       'lsrs r0,r0,#10; adds r0,#2; cmp r0,#3; it hs; subhs r0,#3; pop {r4,pc}')%(l1,l2)
 body=asm(pick(0,0),PICK);lit=(PICK+len(body)+3)&~3
 i1=PICK;i2=PICK+len(asm('ldr r2,[pc,#0]; ldr r2,[r2]; cmp.w r2,#0xc00; beq safe; b.w 0x08051d20; safe: push {r4,lr}; mov r1,r0',PICK))
 c=asm(pick(lit-((i1+4)&~3),lit+4-((i2+4)&~3)),PICK);assert len(c)==len(body)
 c=c+bytes(lit-PICK-len(c))+struct.pack('<II',LEN,obj);assert len(c)<=PICK_END-PICK,len(c)
 put(PICK,c,'exp46 audio buffer: TX slot picker (Normal = the stock picker)')
 for a in (0x0808ec3c,0x0808ec4c):put(a,asm('bl %#x'%PICK,a),'exp46 audio buffer: TX picker through PICK')
 for a,r in ((0x0808ec48,'r6'),(0x0808ec58,'r0')):
  b=asm('mul %s,%s,r8'%(r,r),a);assert len(b)==4
  put(a,b,'exp46 audio buffer: TX offset = slot x block (0 / 1 as stock, 2 in Safe)')
def check_stock(base,image,BASE):
 """The audio I/O init, DMA setup, getters and the audio loop are byte-identical to stock, except the exp46 sites."""
 skip=set()
 for a,n in SAFE_SITES.items():skip.update(range(a,a+n))
 for lo,hi in STOCK_RANGES:
  for a in range(lo,hi):
   if a not in skip:assert image[a-BASE]==base[a-BASE],('audio I/O changed',hex(a))
