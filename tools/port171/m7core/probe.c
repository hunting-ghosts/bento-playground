/* m7core probe module (first m7core.bin for 1.7.1): proves the SDRAM + ITCM execution path without changing any sound.
 * Hook 0 (synth filter, wrapper in ITCM) and hook 1 (sampler filter, wrapper in the SDRAM CODE region) count their calls
 * and call the stock function with the same arguments (bit-identical audio). Every 256 calls the counters go to the
 * diag line M7C_DIAG {magic "PGDG", synth calls, sampler calls, last sampler owner, bss check, 0, 0, serial} (cleaned
 * for the M4; ext.bin logs it). GPL-3.0-or-later. */
#include "m7core_api.h"
#define R32(a) (*(volatile u32*)(a))
static u32 n_synth,n_sampler,serial,bss_ok;
static void publish(void){
 volatile u32 *d=(volatile u32*)M7C_DIAG;d[0]=0x47444750u;d[1]=n_synth;d[2]=n_sampler;d[3]=M7C_SAMPLER_ROOT;d[4]=bss_ok;d[5]=0;d[6]=0;d[7]=++serial;
 __asm__ volatile("dsb":::"memory");
 if(R32(0xe000ed14u)&(1u<<16))R32(0xe000ef68u)=M7C_DIAG;
 __asm__ volatile("dsb":::"memory");
}
static u32 init(void){bss_ok=n_synth==0&&n_sampler==0&&serial==0?0x4f4b4f4bu:0;publish();return 0;}
__attribute__((section(".itcm.synth"),noinline)) void probe_synth(void *f,void *b){
 if(!(++n_synth&255u))publish();
 NFN(0x0805d600,void(*)(void*,void*))(f,b);
}
__attribute__((noinline)) void probe_sampler(void *f,void *b){
 if(!(++n_sampler&255u))publish();
 NFN(0x08085140,void(*)(void*,void*))(f,b);
}
M7C_HEADER(init,(void*)probe_synth,(void*)probe_sampler);
