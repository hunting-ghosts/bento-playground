/* m7core module mellock (1.7.1): the unchanged melodic_lock_audio.cpp from the translated tree (natives: tools/port171/m7natives171.py).
 * Entries (called by module sites, m7core/sites171.py): mel_pending. GPL-3.0-or-later. */
#include "m7core_api.h"
#define mel_level mel_level_t   /* exp3o: timed by the wrapper below (mprof.c) */
#include "melodic_lock_audio.cpp"
#undef mel_level
extern "C" __attribute__((used,retain)) void mel_level(void *voice,void *buffer){u32 t0=mp_now();mel_level_t(voice,buffer);if(mp_add)mp_add(MP_MELLOCK,mp_now()-t0);}
