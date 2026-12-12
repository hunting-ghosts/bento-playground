/* exp36 Part B: resident audio-core (M7) part of the Playground M7 extension, 1.6.8 only (linked into audio.elf, the
 * TF2 cave). See docs/m7ext/DESIGN.md. GPL-3.0-or-later.
 *
 * - port/m7x_168.py BOOT (M7 startup, before main): the hook table T gets the stock targets, the status line is reset.
 *   The audio I/O, DMA setup and the audio loop stay stock (29 Nov: no buffer setting).
 * - Hook veneers m7x_v<i>: `ldr ip,=T; ldr pc,[ip,#4i]`. T[i] is the stock function until an extension is installed,
 *   so every hook site behaves exactly as stock without an extension (one load and one indirect jump more).
 * - m7x_bg (entry of 08081FA0, the audio loop's background work, only caller 0808EA94: between blocks, never in a render):
 *   the loader. The M4 (tools/ext/port/m7x.c) reads \Playground\m7.bin into the staging area 2404D000 (it checks size,
 *   CRC32 and the firmware it was linked against) and posts the mailbox line. The M7 then checks the header (magic,
 *   format, size, load address 00008000 ITCM, bss, hook count), copies the image into ITCM in one pass while
 *   summing it (<= 12 KB), compares the sum, checks every entry, zeroes the bss, DSB/ISB, runs the image's init and only then writes
 *   the hook entries into T (word stores between two blocks; the audio loop is the only M7 thread that renders).
 *   Any failure: T stays stock, the status line keeps the code. One attempt per boot. The M7 never touches the card.
 * RAM (AXI 2404CDA0..24050000, above the M7 stack top, addressed by no stock code; M7 MPU region 1: cacheable, XN):
 *   2404CE00 mailbox line (M4 writes, M7 only invalidates and reads), 2404CE20 status line (M7 writes and cleans, M4
 *   reads), 2404CE40 T + 2404CE48 sampler root context (M7 only), 2404D100..24050000 staging (M4 writes, M7 invalidates
 *   and reads).
 * ITCM 00008000..00010000: the extension image + bss (stock never addresses ITCM; the low 32 KB stay unused). */
#include "../native_ids.h"
#if BENTO_FW>=168
typedef unsigned int u32;typedef unsigned char u8;
#define R32(a) (*(volatile u32*)(a))
#define M7X_MAIL 0x2404ce00u
#define M7X_STATUS 0x2404ce20u
#define M7X_T 0x2404ce40u
#define M7X_STAGE 0x2404d100u
#define M7X_STAGE_MAX 0x2f00u
#define M7X_ITCM 0x00008000u
#define M7X_ITCM_MAX 0x8000u
#define M7X_HOOKS 2u
#define M7X_MAIL_MAGIC 0x4c44374du   /* "M7DL" */
#define M7X_IMAGE_MAGIC 0x374d4750u  /* "PGM7" */
#define M7X_STATUS_MAGIC 0x5453374du /* "M7ST" */
typedef struct {u32 magic,serial,src,size;} Mail;
typedef struct {u32 magic,state,code,size,sum,hooks,serial,spare;} Status;    /* state 0 waiting, 2 loaded, 3 failed (code 1 mailbox / size, 2 header / sum / entries, 3 init refused) */
typedef struct {u32 magic,format,size,sum,fw_len,fw_crc,load,bss,count,init,hooks[M7X_HOOKS];} Image;
/* stock targets: 0 synth filter module process (vtable 080AC6F4 slot 2 = 080AC700), 1 sampler filter process
 * (08082400; call sites 0809389E, 08075822, 0809876A); their stock targets are written by port/m7x_168.py BOOT */
#define MS __attribute__((minsize,noinline))
MS static void m7x_dc(u32 op,u32 a,u32 n){
 __asm__ volatile("dsb":::"memory");
 if(R32(0xe000ed14u)&(1u<<16))for(u32 e=a+n;a<e;a+=32)R32(op)=a;
 __asm__ volatile("dsb":::"memory");
}
#define M7X_INVALIDATE 0xe000ef5cu
#define M7X_CLEAN 0xe000ef68u
MS static void m7x_set(Status *s,u32 state,u32 code){s->state=state;s->code=code;m7x_dc(M7X_CLEAN,(u32)s,32);}
MS static int m7x_bad(u32 f,u32 size){return f&&(!(f&1u)||f-1u<M7X_ITCM+sizeof(Image)||f-1u>=M7X_ITCM+size);}
/* One step per background call; the whole image is copied in one pass (at most 12 KB, a few tens of us), then checked
   in ITCM (nothing in ITCM is called before every check passed). */
MS static void m7x_step(Status *s){
 m7x_dc(M7X_INVALIDATE,M7X_MAIL,32);
 Mail *m=(Mail*)M7X_MAIL;if(m->magic!=M7X_MAIL_MAGIC)return;
 u32 size=m->size,code=1;
 if(m->src==M7X_STAGE&&size>=sizeof(Image)&&size<=M7X_STAGE_MAX&&!(size&3u)){
  m7x_dc(M7X_INVALIDATE,M7X_STAGE,size);
  /* rotate-xor sum of every word, the header's sum word counted as 0 (tools/m7ext/build_m7ext.py) */
  u32 sum=0;for(u32 o=0;o<size;o+=4){u32 w=R32(M7X_STAGE+o);R32(M7X_ITCM+o)=w;sum=(sum<<1|sum>>31)^(o==12u?0u:w);}
  const Image *x=(const Image*)M7X_ITCM;code=2;
  if(x->magic==M7X_IMAGE_MAGIC&&x->format==1u&&x->size==size&&x->load==M7X_ITCM&&x->bss<=M7X_ITCM_MAX-size&&x->count<=M7X_HOOKS&&sum==x->sum&&!m7x_bad(x->init,size)){
   u32 i=0;for(;i<x->count&&!m7x_bad(x->hooks[i],size);i++);
   if(i==x->count){
    for(i=0;i<x->bss;i+=4)R32(M7X_ITCM+size+i)=0;
    __asm__ volatile("dsb\n isb":::"memory");code=3;
    if(!x->init||!((u32(*)(void))x->init)()){
     u32 mask=0;for(i=0;i<x->count;i++)if(x->hooks[i]){R32(M7X_T+4*i)=x->hooks[i];mask|=1u<<i;}
     s->hooks=mask;return m7x_set(s,2,0);
    }
   }
  }
 }
 m7x_set(s,3,code);
}
/* M7 startup (port/m7x_168.py boot, before main): stock targets, status reset */
extern "C" __attribute__((used,retain,minsize)) void m7x_init(void){
 R32(M7X_T)=0x0805ba01u;R32(M7X_T+4)=0x08082401u;
 Status *s=(Status*)M7X_STATUS;s->hooks=0;s->magic=M7X_STATUS_MAGIC;m7x_set(s,0,0);
}
extern "C" __attribute__((used,retain,minsize)) void m7x_poll_m7(void){
 Status *s=(Status*)M7X_STATUS;if(!s->state)m7x_step(s);
}
/* 08081FA0 (the loop's background work) starts with `b.w m7x_bg`: the loader step, then the two replaced instructions,
   then the stock body from 08081FA4 (r0 = its argument, kept). */
extern "C" __attribute__((naked,used,retain)) void m7x_bg(void){
 __asm__ volatile("push {r0,r1,r2,r3,r4,r5,ip,lr}\n bl m7x_poll_m7\n pop {r0,r1,r2,r3,r4,r5,ip,lr}\n push {r4,r5,r6,lr}\n sub sp,#0x20\n"
  "ldr ip,=0x08081fa5\n bx ip\n .ltorg\n");
}
#define M7X_VENEER(i) extern "C" __attribute__((naked,used,retain)) void m7x_v##i(void){__asm__ volatile("ldr ip,=0x2404ce40\n ldr pc,[ip,#" #i "*4]\n .ltorg\n");}
M7X_VENEER(0)
/* hook 1 at the sampler voice postprocess site 0809389E only (root in r7): the root goes to the context word 2404CE48
   (M7 only, T's line) for the extension, then T[1] (stock 08082400 without an extension). */
extern "C" __attribute__((naked,used,retain)) void m7x_s1(void){
 __asm__ volatile("ldr ip,=0x2404ce48\n str r7,[ip]\n ldr ip,=0x2404ce40\n ldr pc,[ip,#4]\n .ltorg\n");
}
/* hook 1 at the voice renders of the other two owner classes (08075822 in 08075600, 0809876A in 080986C0: both keep
   their owner object, argument r0, in r6): the owner goes to the context word, then T[1]. */
extern "C" __attribute__((naked,used,retain)) void m7x_s2(void){
 __asm__ volatile("ldr ip,=0x2404ce48\n str r6,[ip]\n ldr ip,=0x2404ce40\n ldr pc,[ip,#4]\n .ltorg\n");
}
/* exp46 audio buffer "Safe" (2 Dec 2026: fix the short spikes first; cold start = Normal, "Restart now" applies
   Safe). Called instead of the DMA start 08057040 right after the I/O init (080571C6). Request word 3800FFF0 (SRAM4; exp47: the
   AXI word 24048800 is zeroed by the M7's own startup, so the exp46 restart came back Normal on hardware) ==
   'PGAS' (written by the M4 just before its software restart; garbage after power-on): the two TX rings become three
   blocks (0xC00 words) in the reserved AXI 24050000..24056000 (non-cacheable, M4 DMA allocator limit lowered), zeroed;
   the loop then writes each block into the slot after the next (picker in port/m7x_168.py). Else: stock (0x800, the
   stock buffers). LEN word 240419F8 = the TX ring length the DMA start reads (0x800 / 0xC00); the picker tells Safe
   by it. r0 = the I/O object (kept for the DMA start). */
extern "C" __attribute__((naked,used,retain)) void m7x_ring(void){
 __asm__ volatile("ldr r3,=0x240419f8\n ldr r1,=0x3800fff0\n ldr r1,[r1]\n ldr r2,=0x50474153\n cmp r1,r2\n mov.w r1,#0x800\n bne 2f\n"
  "ldr r2,=0x24050000\n str.w r2,[r0,#0x448]\n add.w r1,r2,#0x3000\n str.w r1,[r0,#0x44c]\n"      /* DMA TX buffers: stream 1 +448, stream 2 +44C */
  "ldr ip,=0x2401d320\n str r2,[ip,#8]\n str r1,[ip,#0xc]\n"                                       /* the loop's output pointers (descriptor +8 / +C) */
  "movs r1,#0\n add.w ip,r2,#0x6000\n1: str r1,[r2],#4\n cmp r2,ip\n bne 1b\n mov.w r1,#0xc00\n"   /* both rings silent */
  "2: str r1,[r3]\n ldr ip,=0x08057041\n bx ip\n .ltorg\n");
}
#endif
