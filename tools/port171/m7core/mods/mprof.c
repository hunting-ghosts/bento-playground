/* exp3o (performance, 70-80 % CPU): per-module M7 time for BENTO_DIAG.log (m7core_api.h M7C_MPROF). Module entries
 * are wrapped in their mods/ files (MP_WRAP / mp_add); arp_block, once per audio block, calls mp_block first. The DWT cycle
 * counter is switched on at init (stock 1.7.1 may leave it off; reading it changes nothing else). Window: 375 blocks
 * (128 samples at 48 kHz = 2.67 ms each, about one second). Cost: two counter reads and one add per wrapped call, one
 * pass over MP_N words per block. GPL-3.0-or-later. */
#include "m7core_api.h"
#define R32(a) (*(volatile u32*)(a))
/* cpu4: the first 8 modules keep the old layout (an older ext.bin reads it unchanged); MP_DRN and later follow as sum/peak pairs */
#define MP_OLD 8u
typedef struct {u32 magic,serial,blocks,sum[MP_OLD],peak[MP_OLD],more[2*(MP_N-MP_OLD)];} MpPub;
static u32 cur[MP_N],sum[MP_N],peak[MP_N],blocks;
void mp_add(u32 id,u32 cycles){if(id<MP_N)cur[id]+=cycles;}
void mp_block(void){
 for(u32 i=0;i<MP_N;i++){u32 c=cur[i];cur[i]=0;sum[i]+=c;if(c>peak[i])peak[i]=c;}
 if(++blocks<375u)return;
 volatile MpPub *p=(volatile MpPub*)M7C_MPROF;u32 s=p->magic==M7C_MPROF_MAGIC?p->serial+1u:1u;
 p->blocks=blocks;for(u32 i=0;i<MP_N;i++){if(i<MP_OLD){p->sum[i]=sum[i];p->peak[i]=peak[i];}else{p->more[2*(i-MP_OLD)]=sum[i];p->more[2*(i-MP_OLD)+1]=peak[i];}sum[i]=peak[i]=0;}blocks=0;
 p->serial=s;p->magic=M7C_MPROF_MAGIC;
 __asm__ volatile("dsb":::"memory");
 if(R32(0xe000ed14u)&(1u<<16))for(u32 a=M7C_MPROF;a<M7C_MPROF+sizeof(MpPub);a+=32)R32(0xe000ef68u)=a;   /* DCCMVAC */
 __asm__ volatile("dsb":::"memory");
}
static u32 m7i_mprof(void){
 R32(0xe000edfcu)|=1u<<24;          /* DEMCR TRCENA */
 R32(0xe0001fb0u)=0xc5acce55u;      /* DWT lock access (M7) */
 R32(0xe0001000u)|=1u;              /* CYCCNTENA */
 for(u32 i=0;i<MP_N;i++)cur[i]=sum[i]=peak[i]=0;blocks=0;return 0;
}
M7C_INIT(m7i_mprof)
