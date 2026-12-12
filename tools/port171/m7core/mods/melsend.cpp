/* m7core module melsend (1.7.1): the unchanged melodic_send_audio.cpp from the translated tree (natives: tools/port171/m7natives171.py).
 * Exports for the full build's resident adapters: none (called from other modules). GPL-3.0-or-later. */
#include "m7core_api.h"
#define motion_send_mix motion_send_mix_t   /* exp3o: timed by the wrapper below (mprof.c) */
#include "melodic_send_audio.cpp"
#undef motion_send_mix
extern "C" __attribute__((used,retain)) void motion_send_mix(void *control,void *input,void *bus,void *strip){u32 t0=mp_now();motion_send_mix_t(control,input,bus,strip);if(mp_add)mp_add(MP_MELSEND,mp_now()-t0);}
