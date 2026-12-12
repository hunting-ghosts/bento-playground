/* m7core module kick (1.7.1): the drum engines eu4_work/drums/kick.cpp (DaisySP kick/snare/hihat/clap, 909 snare,
 * analog, Syncussion) from the translated tree. Its entries (kick_render, kick_voice, kick_enable, kick_command_probe,
 * kick_route, kick_analog_enter/osc, kick_sync_clock) are reached through the full build's adapters (kick_build.py WRAP
 * table -> 'sym' hooks, package 3 item 3); inside m7core other modules call them by symbol (own_api.h).
 * GPL-3.0-or-later. */
#include "m7core_api.h"
#define BENTO_NO_ANALOG 1   /* exp3n (8 Dec): no Analog mode on 1.7.1 - kick_analog_enter/osc are not built, the Wavetable vtables stay stock */
#define kick_render kick_render_t   /* exp3o: timed by the wrapper below (mprof.c) */
static u32 kick_native_cyc;   /* cpu4: the native postprocessor apart (MP_DRUMS = ours only, MP_DRN = native) */
#define KICK_NATIVE_POST(call) do{u32 kn0_=mp_now();call;kick_native_cyc+=mp_now()-kn0_;}while(0)
#include "kick.cpp"
#undef kick_render
extern "C" __attribute__((used)) int kick_render(void *root,void *voice,void *temp,void *output){u32 t0=mp_now();kick_native_cyc=0;int r=kick_render_t(root,voice,temp,output);u32 all=mp_now()-t0,nat=kick_native_cyc<all?kick_native_cyc:all;if(mp_add){mp_add(MP_DRUMS,all-nat);mp_add(MP_DRN,nat);}return r;}
