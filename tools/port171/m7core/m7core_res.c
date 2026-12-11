/* Playground M7 core, resident part (M7 flash, bank-1 cave; stock 1.7.1). Linked by tools/port171/m7core171.py together
 * with the generated veneers (m7core_gen.c). Design: docs/port-1.7.1/M7CORE.md. GPL-3.0-or-later.
 *
 * m7c_boot  - replaces the final `bl HAL_MPU_Enable` (08050CB2) of the stock M7 MPU setup 08050B20 (called once from M7
 *             main 080AD1A0, MPU still disabled, before any audio object exists): adds MPU region 15 = the CODE region
 *             C1000000/128 KB, executable, Normal write-back (TEX0 C1 B1 S0, AP full = region 6's attributes, XN 0); writes
 *             the stock targets into the hook table T and resets the status line; then calls HAL_MPU_Enable with the stock
 *             argument. Regions 0..14 stay exactly stock.
 * m7c_bg    - entry of 08084CE0, the audio loop's background work (its only caller is the loop's idle call 08091EF8, so it
 *             runs between blocks, never inside a render): one loader step, then the two replaced instructions
 *             `push {r4-r7,lr}; sub sp,#0x24`, then the stock body from 08084CE4.
 * Loader    - the M4 (ext.bin) reads \Playground\m7core.bin straight into C1000000 (the M4 has no D-cache; it checks size,
 *             CRC32 and the firmware it was linked against) and posts the mailbox line. The M7 invalidates the mailbox,
 *             invalidates the image lines, sums the image, checks the header, every entry (Thumb, inside the image text or
 *             the ITCM segment), copies the ITCM segment, zeroes the bss, cleans + invalidates the D-cache over the
 *             region, invalidates the I-cache (DSB / ISB), runs init and only then writes the hook entries into T (word
 *             stores between two blocks). Any failure: T stays stock (= the device behaves like stock 1.7.1 in every hooked
 *             place), the status line keeps the code. One attempt per boot; the M4 never writes the region again.
 * Status codes: state 0 waiting, 2 loaded, 3 refused (code 1 mailbox / size, 2 header / sum / entries, 3 init refused). */
#include "m7core_api.h"
#define R32(a) (*(volatile u32*)(a))
#define MS __attribute__((minsize,noinline))
typedef struct {u32 magic,serial,src,size;} Mail;
typedef struct {u32 magic,state,code,size,sum,mask_lo,mask_hi,itcm;} Status;
extern const u32 m7c_stock[];extern const u32 m7c_count;
#define DCIMVAC 0xe000ef5cu
#define DCCMVAC 0xe000ef68u
#define DCCIMVAC 0xe000ef70u
#define ICIALLU 0xe000ef50u
MS static void dc(u32 op,u32 a,u32 n){
 __asm__ volatile("dsb":::"memory");
 if(R32(0xe000ed14u)&(1u<<16))for(u32 e=a+n,x=a&~31u;x<e;x+=32)R32(op)=x;
 __asm__ volatile("dsb":::"memory");
}
MS static void set(Status *s,u32 state,u32 code){s->state=state;s->code=code;dc(DCCMVAC,(u32)s,32);}
static inline int bad(u32 f,u32 lo,u32 size,u32 isz){
 if(!f)return 0;if(!(f&1u))return 1;f--;
 return !((f>=M7C_LOAD+lo&&f<M7C_LOAD+size)||(isz&&f>=M7C_ITCM&&f<M7C_ITCM+isz));
}
MS static void step(Status *s){
 dc(DCIMVAC,M7C_MAIL,32);
 const Mail *m=(const Mail*)M7C_MAIL;if(m->magic!=M7C_MAIL_MAGIC)return;
 u32 size=m->size,code=1;
 if(m->src==M7C_LOAD&&size>=4*M7C_HDR_WORDS&&size<=M7C_REGION&&!(size&3u)){
  dc(DCIMVAC,M7C_LOAD,size);
  /* rotate-xor sum of every word, the header's sum word counted as 0 (build_m7core.py) */
  u32 sum=0;for(u32 o=0;o<size;o+=4){u32 w=R32(M7C_LOAD+o);sum=(sum<<1|sum>>31)^(o==12u?0u:w);}
  const u32 *h=(const u32*)M7C_LOAD;code=2;
  u32 bss=h[7],cnt=h[8],ioff=h[10],isz=h[11],hdr=4*(M7C_HDR_WORDS+cnt);
  if(h[0]==M7C_MAGIC&&h[1]==M7C_FORMAT&&h[2]==size&&sum==h[3]&&h[6]==M7C_LOAD&&bss<=M7C_REGION-size&&!(bss&3u)
     &&cnt<=m7c_count&&hdr<=size&&!(ioff&3u)&&!(isz&3u)&&isz<=M7C_ITCM_MAX&&(!isz||(ioff>=hdr&&ioff<=size&&isz<=size-ioff))
     &&!bad(h[9],hdr,size,isz)){
   u32 i=0;for(;i<cnt&&!bad(h[M7C_HDR_WORDS+i],hdr,size,isz);i++);
   if(i==cnt){
    for(i=0;i<isz;i+=4)R32(M7C_ITCM+i)=R32(M7C_LOAD+ioff+i);
    for(i=0;i<bss;i+=4)R32(M7C_LOAD+size+i)=0;
    dc(DCCIMVAC,M7C_LOAD,size+bss);
    R32(ICIALLU)=0;__asm__ volatile("dsb\n isb":::"memory");code=3;
    if(!h[9]||!((u32(*)(void))h[9])()){
     u32 lo=0,hi=0;
     for(i=0;i<cnt;i++)if(h[M7C_HDR_WORDS+i]){R32(M7C_T+4*i)=h[M7C_HDR_WORDS+i];if(i<32)lo|=1u<<i;else hi|=1u<<(i-32);}
     s->size=size;s->sum=sum;s->mask_lo=lo;s->mask_hi=hi;s->itcm=isz;return set(s,2,0);
    }
   }
  }
 }
 s->size=size;set(s,3,code);
}
__attribute__((used,minsize)) void m7c_poll(void){Status *s=(Status*)M7C_STATUS;if(!s->state)step(s);}
/* ---- M7 bus-fault guard (port/171-m7bus; docs/port-1.7.1/STATUS.md "M7-Busfehler") ----
 * Hardware (exp3j/exp3k and nine 1.6.8 records): the M7 gets precise data bus errors (CFSR 8200, BFAR = a valid SDRAM
 * address), instruction bus errors (CFSR 0100, pc in SDRAM) and imprecise write errors (0400) on SDRAM it owns. The cause
 * is not proven. m7c_hf is entered from the stock HardFault entry 0804AE40 (its `bl 0804AE60` at 0804AE56) with
 * r0 = exception frame, r1 = EXC_RETURN, r2 = the r4..r11 the entry pushed. It snapshots fault, MPU, FMC, RCC and SDMMC1
 * registers into M7C_BF (cleaned to memory, survives the reset) and, ONLY for an escalated precise data bus error with
 * BFAR in SDRAM C0000000..C8000000 or an instruction bus error with pc there (and no other fault bit), waits ~4 us,
 * clears the fault bits and returns to the faulting instruction (precise faults are restartable). The same pc/address
 * failing M7C_BF_STREAK_MAX times in a row (< 1 ms apart), more than M7C_BF_EVENTS_MAX resumes, or any other fault:
 * the stock recorder 0804AE60 runs exactly as before (record + reset). Registers read only with their RCC clock on. */
#define SCB_CFSR 0xe000ed28u
#define SCB_HFSR 0xe000ed2cu
#define SCB_MMFAR 0xe000ed34u
#define SCB_BFAR 0xe000ed38u
#define SCB_ABFSR 0xe000efa8u
#define MPU_CTRL 0xe000ed94u
#define MPU_RNR 0xe000ed98u
#define MPU_RBAR 0xe000ed9cu
#define MPU_RASR 0xe000eda0u
#define DWT_CYCCNT 0xe0001004u
#define RCC_AHB3ENR 0x580244d4u
#define RCC_D1CCIPR 0x5802444cu
#define BF(i) (((volatile u32*)M7C_BF)[i])
MS static u32 bf_sum(const volatile u32 *b){u32 c=0x5a5aa5a5u;for(u32 i=2;i<M7C_BF_WORDS;i++)c=(c<<1|c>>31)^b[i];return c;}
MS static u32 mpu_hash(void){u32 h=0;for(u32 r=0;r<16;r++){R32(MPU_RNR)=r;h=(h<<5|h>>27)^R32(MPU_RBAR)^(R32(MPU_RASR)*3u);}return h;}
/* highest enabled MPU region containing a (subregions honoured): number | 0x100, RASR in *rasr; 0 = background map */
MS static u32 mpu_find(u32 a,u32 *rasr){
 for(u32 r=16;r--;){
  R32(MPU_RNR)=r;u32 s=R32(MPU_RASR),n=(s>>1)&31u;if(!(s&1u))continue;
  u32 off=a-(R32(MPU_RBAR)&~31u);if(n<31u&&off>=(2u<<n))continue;
  if(n>=7u&&(s>>(8u+(off>>(n-2u))))&1u)continue;
  *rasr=s;return r|0x100u;
 }
 *rasr=0;return 0;
}
static inline int in_sdram(u32 a){return a-0xc0000000u<0x08000000u;}
/* m7c_boot: keep the previous boot's block for the M4 (PREV), start this boot's block */
MS static void bf_boot(void){
 volatile u32 *p=(volatile u32*)M7C_BF_PREV;
 if(BF(M7C_BF_MAGICW)==M7C_BF_MAGIC&&BF(M7C_BF_CHECK)==bf_sum((volatile u32*)M7C_BF)&&BF(M7C_BF_EVENTS))
  for(u32 i=0;i<M7C_BF_WORDS;i++)p[i]=BF(i);
 for(u32 i=0;i<M7C_BF_WORDS;i++)BF(i)=0;
 BF(M7C_BF_MPUBOOT)=mpu_hash();BF(M7C_BF_MAGICW)=M7C_BF_MAGIC;BF(M7C_BF_CHECK)=bf_sum((volatile u32*)M7C_BF);
 dc(DCCMVAC,M7C_BF,256);
}
__attribute__((used,minsize)) u32 m7c_hf_c(const u32 *frame,u32 excret){
 u32 cfsr=R32(SCB_CFSR),hfsr=R32(SCB_HFSR),pc=frame[6],cyc=R32(DWT_CYCCNT);
 u32 far=cfsr&0x8000u?R32(SCB_BFAR):cfsr&0x80u?R32(SCB_MMFAR):0;
 if(BF(M7C_BF_MAGICW)!=M7C_BF_MAGIC||BF(M7C_BF_CHECK)!=bf_sum((volatile u32*)M7C_BF)){
  for(u32 i=0;i<M7C_BF_WORDS;i++)BF(i)=0;BF(M7C_BF_MAGICW)=M7C_BF_MAGIC;}
 u32 same=pc==BF(M7C_BF_PC)&&far==BF(M7C_BF_FAR)&&cyc-BF(M7C_BF_CYC)<480000u;
 u32 st=BF(M7C_BF_STATE),streak=same?(st&255u)+1u:1u;if(streak>255u)streak=255u;
 u32 mx=(st>>8)&255u;if(streak>mx)mx=streak;
 u32 n=BF(M7C_BF_EVENTS)+1u;BF(M7C_BF_EVENTS)=n;
 if(n==1u){BF(M7C_BF_F_CFSR)=cfsr;BF(M7C_BF_F_FAR)=far;BF(M7C_BF_F_PC)=pc;BF(M7C_BF_F_CYC)=cyc;}
 BF(M7C_BF_CFSR)=cfsr;BF(M7C_BF_HFSR)=hfsr;BF(M7C_BF_FAR)=far;BF(M7C_BF_ABFSR)=R32(SCB_ABFSR);
 BF(M7C_BF_PC)=pc;BF(M7C_BF_LR)=frame[5];BF(M7C_BF_XPSR)=frame[7];BF(M7C_BF_EXCRET)=excret;BF(M7C_BF_CYC)=cyc;
 BF(M7C_BF_MPUCTRL)=R32(MPU_CTRL);BF(M7C_BF_MPUNOW)=mpu_hash();
 u32 rasr;BF(M7C_BF_RGN)=mpu_find(cfsr&0x100u?pc:far,&rasr);BF(M7C_BF_RASR)=rasr;
 u32 en=R32(RCC_AHB3ENR);BF(M7C_BF_AHB3ENR)=en;BF(M7C_BF_D1CCIPR)=R32(RCC_D1CCIPR);
 int fmc=(en>>12)&1u;
 BF(M7C_BF_BCR1)=fmc?R32(0x52004000u):~0u;BF(M7C_BF_SDCR1)=fmc?R32(0x52004140u):~0u;BF(M7C_BF_SDTR1)=fmc?R32(0x52004148u):~0u;
 BF(M7C_BF_SDSR)=fmc?R32(0x52004158u):~0u;BF(M7C_BF_SDRTR)=fmc?R32(0x52004154u):~0u;
 int sd=(en>>16)&1u;BF(M7C_BF_SDSTA)=sd?R32(0x52007034u):~0u;BF(M7C_BF_SDIDMA)=sd?R32(0x52007058u):~0u;
 u32 bfsr=(cfsr>>8)&255u;
 int ok=!(cfsr&0xffff00ffu)&&(hfsr&0x40000000u)&&!(hfsr&0x80000002u)&&
        ((bfsr==0x82u&&in_sdram(far))||(bfsr==0x01u&&in_sdram(pc)));
 ok=ok&&streak<=M7C_BF_STREAK_MAX&&BF(M7C_BF_RESUMED)<M7C_BF_EVENTS_MAX;
 if(ok)BF(M7C_BF_RESUMED)=BF(M7C_BF_RESUMED)+1u;
 BF(M7C_BF_STATE)=streak|mx<<8|(ok?0u:1u<<16);
 BF(M7C_BF_CHECK)=bf_sum((volatile u32*)M7C_BF);
 dc(DCCMVAC,M7C_BF,128);
 if(!ok)return 0;
 for(volatile u32 i=0;i<500u;i++);        /* ~4 us at 480 MHz before the retry */
 R32(SCB_ABFSR)=0;R32(SCB_CFSR)=cfsr;R32(SCB_HFSR)=0x40000000u;__asm__ volatile("dsb\n isb":::"memory");
 return 1;
}
/* entered by `bl` from 0804AE56: r0 frame, r1 EXC_RETURN, r2 = sp (stock pushed r4..r11), lr = 0804AE5B */
__attribute__((naked,used)) void m7c_hf(void){
 __asm__ volatile("push {r0,r1,r2,r3,r4,r5,r6,lr}\n bl m7c_hf_c\n cmp r0,#0\n pop {r0,r1,r2,r3,r4,r5,r6,lr}\n"
  " bne 1f\n b.w BACK_0804ae60\n 1: add sp,#32\n bx r1\n");
}
/* MPU region 15 + stock hook targets + status reset, then HAL_MPU_Enable(ctl) (stock argument 4 = PRIVDEFENA) */
__attribute__((used,minsize)) void m7c_boot(u32 ctl){
 u8 r[16]={1,15,0,0, 0,0,0,0, 16,0,0,3, 0,0,1,1};      /* enable, number 15; size 2^(16+1) = 128 KB, srd 0, tex 0, AP 3;
                                                          XN 0, S 0, C 1, B 1 */
 *(u32*)(r+4)=M7C_LOAD;
 NFN(0x080447c0,void(*)(u8*))(r);
 for(u32 i=0;i<m7c_count;i++)R32(M7C_T+4*i)=m7c_stock[i];
 for(u32 i=0;i<16;i++)R32(M7C_CTX+4*i)=0;
 R32(M7C_MAIL)=0;dc(DCCIMVAC,M7C_MAIL,32);   /* exp3b fix: no mailbox from an earlier boot (AXI SRAM and SDRAM keep their contents over a reset) */
 Status *s=(Status*)M7C_STATUS;s->magic=M7C_STATUS_MAGIC;s->size=s->sum=s->mask_lo=s->mask_hi=s->itcm=0;set(s,0,0);
 bf_boot();
 NFN(0x08044860,void(*)(u32))(ctl);
}
__attribute__((naked,used)) void m7c_bg(void){
 __asm__ volatile("push {r0,r1,r2,r3,r4,r5,ip,lr}\n bl m7c_poll\n pop {r0,r1,r2,r3,r4,r5,ip,lr}\n push {r4,r5,r6,r7,lr}\n sub sp,#0x24\n"
  "ldr ip,=0x08084ce5\n bx ip\n .ltorg\n");
}
/* exp3 hardware fix (7 Dec 2026, maintainer: black display + clicks, no log): with the M7 heap end lowered to 24040000 (our
 * RAM 24040000..2404AA88) stock 1.7.1 runs out of heap during its own start ("ERROR: heap exhausted for modDelayLine
 * (624 bytes): crash", emulated: stock 1.7.1 needs about 138.5 KB of heap before the audio loop, the lowered heap has
 * 128.3 KB; 1.6.8 needed less). Overflow heap: the heap allocator 080AB918 (first-fit-from-top over the free list at
 * 24000178, blocks {next, size}) is entered through m7c_malloc; only when stock fails, a 64 KB block in SDRAM
 * (M7C_HEAP2, cacheable region 6 like the sample pool; kind-3 pool starts above it) is appended to the free list once per
 * boot and the request is repeated. free 080AB60C accepts pointers inside that block too (m7c_free_chk), so it is a normal
 * part of the heap afterwards. The flag word is zeroed by the M7 reset hook. Without overflow nothing differs from stock
 * (the AXI part is used first, exactly as before). SDRAM is up long before (FMC set up at the start of M7 main). */
#define M7C_HEAP2 0xc1020000u
#define M7C_HEAP2_SIZE 0x10000u
#define M7C_HEAP2_FLAG 0x2404a880u
#define HEAP_FREE (*(volatile u32*)0x24000178u)
void *m7c_malloc_stock(u32 n);
__attribute__((used,minsize)) void *m7c_malloc(u32 n){
 void *p=m7c_malloc_stock(n);if(p||R32(M7C_HEAP2_FLAG))return p;
 R32(M7C_HEAP2_FLAG)=1u;u32 *c=(u32*)M7C_HEAP2;c[0]=0;c[1]=M7C_HEAP2_SIZE;
 if(!HEAP_FREE)HEAP_FREE=(u32)c;else{u32 *b=(u32*)HEAP_FREE;while(b[0])b=(u32*)b[0];b[0]=(u32)c;}
 return m7c_malloc_stock(n);
}
/* ---- cpu2 (9 Dec 2026): Audio Buffer "Safe +2.7 ms", the 1.6.8 exp46/exp47 feature on 1.7.1 ----
 * m7c_ring replaces the DMA start call 08058BA6 (`bl 08058A20`, right after the audio I/O init; I/O object r0 = 2401C4DC,
 * TX buffers +448 / +44C, loop descriptor 2401F000 with the TX output pointers at +8 / +C, set before this call).
 * Request word 3800FFF0 (SRAM4, written by the M4 Settings "Restart now" just before the software reset; garbage after
 * power-on) == 'PGAS': the two TX rings become three blocks (0xC00 words each) in the reserved AXI 24050000..24056000
 * (non-cacheable MPU region 2; the M4 DMA bump allocator stops at 24056000, build_fx.py), both zeroed; the loop's
 * descriptor gets the same pointers. M7C_TXLEN (our M7 RAM) = the TX ring length the patched DMA start reads for both TX
 * streams (0x800 stock / 0xC00 Safe) and the slot picker 08052E60 tests. Else everything stays stock (stock buffers,
 * length 0x800). Then the stock DMA start. */
__attribute__((naked,used)) void m7c_ring(void){
 __asm__ volatile("ldr r3,=0x2404a884\n ldr r1,=0x3800fff0\n ldr r1,[r1]\n ldr r2,=0x50474153\n cmp r1,r2\n mov.w r1,#0x800\n bne 2f\n"
  "ldr r2,=0x24050000\n str.w r2,[r0,#0x448]\n add.w r1,r2,#0x3000\n str.w r1,[r0,#0x44c]\n"
  "ldr ip,=0x2401f000\n strd r2,r1,[ip,#8]\n"
  "movs r1,#0\n add.w ip,r2,#0x6000\n1: str r1,[r2],#4\n cmp r2,ip\n bne 1b\n mov.w r1,#0xc00\n"
  "2: str r1,[r3]\n ldr ip,=0x08058a21\n bx ip\n .ltorg\n");
}
