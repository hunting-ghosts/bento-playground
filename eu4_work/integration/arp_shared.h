#pragma once
/* P28 arpeggiator, shared between the Performance page (M4) and the audio core
 * (M7). One block, allocated by M4 from the native bump heap; its address is
 * EuBank.reserved[3] (reserved[0] MelAudio, [1]/[2] motion). The first cache
 * line is written only by M4 under an odd/even serial; everything after it is
 * written only by M7. */
#include "live_shared.h"
#define ARP_MAGIC 0x50524141u
#define ARP_RATES 8u
#define ARP_MODES 5u /* Up, Down, Up/Down, As played, Random */
typedef struct {u32 serial,magic,on,track,mode,rate,octaves,gate,bpm,spare[7];} ArpMail; /* on: 0 off, 1 on, 2 latch */
/* p171 arphold (6 Dec: "a drone-mode after latch on the arpeggiator that holds a note indefinitly", named "Hold"):
 * on = 3 Hold, 1.7.1 only. Latched like Latch, but every held note (with its chord tones) sounds at once and stays on
 * until the next group of presses replaces it or the arp leaves Hold (Off, On, Latch, another track). ARP_LATCHED: the
 * modes that keep notes after letting go. The Hold bookkeeping (ArpState hold/ndr/dr) sits in the 24 bytes of padding
 * that were already before the profiler line, so ArpBlock keeps its size and every offset (static asserts below). */
#if defined(BENTO_FW)&&BENTO_FW==171
#define ARP_HOLD 1
#define ARP_LATCHED(on) ((on)>=2u)
#else
#define ARP_LATCHED(on) ((on)==2u)
#endif
/* R4: spare[0]=1 is a background latch (another track is selected): keep
 * playing the held notes but leave new pad presses to the selected track. */
typedef struct {u8 root,n,vel,down;u8 tone[6];u8 pad[2];} ArpRoot;
typedef struct {
 u32 diag[8]; /* P29, M7 writes, M4 reads (cleaned to memory): blocks, presses, notes on, notes off, held, running, synced, spare */
 u32 track,router[2],handle[2];
 u32 nroots,wait,running,step,sounding,sound_slots,block,clock_block,rnd,seen_serial,last_track;
 i64 pos,next,off_at,clock_pos,frac;
 ArpMail cfg;
 ArpRoot roots[16];
#ifdef ARP_HOLD
 u8 hold,ndr,dr[21]; /* hold: 1 while the arp ran in Hold; dr[0..ndr): the pitches Hold has switched on (M7 only) */
 u8 played; /* 1 while the transport ran last block (the adapter's song-position call came): its stop clears the arp */
#endif
} ArpState;
/* perf1 profiler (CPU Log): one record per native node class, keyed by the node's vtable. The M4 owns two words of
 * the mail line: spare[2] = PROF_ON while the CPU Log is on (M7 then times every node of the native graph), spare[1]
 * = reset serial (bumped after each logged summary). Everything in ArpProf is written only by the M7 and cleaned
 * to memory every 64 blocks. Slot = (vtable>>5)&63 (collision-free for all 1.6.8 node classes); a different class
 * hashing to a taken slot goes to slot 0. cycles: DWT cycle counter, 480 per microsecond, 1,280,000 = one block. */
#define PROF_ON 0x464f5250u
#define PROF_SLOTS 64u
typedef struct {u32 reset_seen,blocks,max,on;unsigned long long graph;unsigned long long cyc[PROF_SLOTS];u32 vt[PROF_SLOTS];} ArpProf;
typedef struct {ArpMail mail;ArpState state;ArpProf prof __attribute__((aligned(32)));} ArpBlock;
_Static_assert(__builtin_offsetof(ArpBlock,prof)%32==0,"profiler starts on its own cache line");
_Static_assert(__builtin_offsetof(ArpProf,graph)==16&&__builtin_offsetof(ArpProf,cyc)==24&&__builtin_offsetof(ArpProf,vt)==536,"blackbox_ui.c reads these word offsets");
_Static_assert(sizeof(ArpMail)==64,"arp mail is one cache line pair");
#ifdef ARP_HOLD
_Static_assert(sizeof(ArpBlock)==1280&&__builtin_offsetof(ArpBlock,prof)==480,"Hold keeps the arp block layout");
#endif
/* Ticks per quarter note are 960 (native clock); rates in ticks. */
static const unsigned short arp_rate_ticks[ARP_RATES]={960,640,480,320,240,160,120,80};
