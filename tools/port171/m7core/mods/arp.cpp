/* m7core module arp (1.7.1): the unchanged arp_audio.cpp from the translated tree (natives: tools/port171/m7natives171.py).
 * Entries (called by module sites, m7core/sites171.py): arp_clock arp_block. GPL-3.0-or-later. */
#include "m7core_api.h"
#define arp_block arp_block_t   /* exp3o: timed by the wrapper below (mprof.c) */
#include "arp_audio.cpp"
#undef arp_block
extern "C" __attribute__((used,retain)) void arp_block(u32 n,u32 track){if(mp_block)mp_block();
 W((void*)0x240419d8u,0)=W((void*)0x2404a884u,0);if(W((void*)0x2401f358u,4)>1280000u)W((void*)0x240419dcu,0)++;   /* cpu3: blocks whose graph took more than the 128-frame budget (stock late/gap counters miss 100..150 % blocks) */   /* cpu3: audio line +24 = the TX ring length the DMA really uses (M7C_TXLEN: 0x800 Normal, 0xC00 Safe); audio_stats cleans the line */
u32 t0=mp_now();arp_block_t(n,track);if(mp_add)mp_add(MP_ARP,mp_now()-t0);}
