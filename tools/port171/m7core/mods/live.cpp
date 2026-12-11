/* m7core module live (1.7.1): the unchanged live_audio.cpp from the translated tree (natives: tools/port171/m7natives171.py).
 * Entries (called by module sites, m7core/sites171.py): live_render live_skip note_condition live_restart locks_native_filter chord_press chord_release perf_press. GPL-3.0-or-later. */
#include "m7core_api.h"
#define live_render live_render_t   /* exp3o: timed by the wrapper below (mprof.c) */
#include "live_audio.cpp"
#undef live_render
extern "C" __attribute__((used,retain)) void live_render(void *s,void *clock,u32 offset,u32 frames,void *router){u32 t0=mp_now();live_render_t(s,clock,offset,frames,router);if(mp_add)mp_add(MP_LIVE,mp_now()-t0);}
