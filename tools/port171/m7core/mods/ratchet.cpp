/* m7core module ratchet (1.7.1): the unchanged ratchet_audio.cpp from the translated tree (natives: tools/port171/m7natives171.py).
 * Entries (called by module sites, m7core/sites171.py): rt_note rt_block. GPL-3.0-or-later. */
#include "m7core_api.h"
#define rt_block rt_block_t   /* exp3o: timed by the wrapper below (mprof.c) */
#include "ratchet_audio.cpp"
#undef rt_block
extern "C" __attribute__((used,retain)) void rt_block(void *s,void *clock,u32 offset,u32 frames,void *router){u32 t0=mp_now();rt_block_t(s,clock,offset,frames,router);if(mp_add)mp_add(MP_RATCHET,mp_now()-t0);}
