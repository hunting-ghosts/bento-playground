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
 NFN(0x08044860,void(*)(u32))(ctl);
}
__attribute__((naked,used)) void m7c_bg(void){
 __asm__ volatile("push {r0,r1,r2,r3,r4,r5,ip,lr}\n bl m7c_poll\n pop {r0,r1,r2,r3,r4,r5,ip,lr}\n push {r4,r5,r6,r7,lr}\n sub sp,#0x24\n"
  "ldr ip,=0x08084ce5\n bx ip\n .ltorg\n");
}
/* exp3 hardware fix (7 Dec 2026, : black display + clicks, no log): with the M7 heap end lowered to 24040000 (our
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
