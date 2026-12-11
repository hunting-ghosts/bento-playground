/* m7core module Transpose (R6.6, 1.7.1): the unchanged seqfx_audio.cpp from the translated tree. Entries: the two
 * adapter hooks at the native note-on / note-off entries (pitch in r1 := return value) and tr_press / tr_release for the
 * full build's CH6 keyboard-pad adapters (veneers m7c_s_tr_press / m7c_s_tr_release). Native data used: the sequence
 * object's owner handle at +12 (W(s,12)), as in 1.6.x. GPL-3.0-or-later. */
#include "m7core_api.h"
#include "seqfx_audio.cpp"
/* Playground 1.1 Ladder: the note-on entry also restarts the track's Ladder envelope (tf2 module, fx_audio.cpp
   tf_ladder_note) with the pitch that sounds; weak, so seqfx alone links and behaves exactly as before. */
extern "C" void tf_ladder_note(void*,u32) __attribute__((weak));
extern "C" __attribute__((used)) u32 tr_note_ladder(void *s,u32 pitch){
 u32 q=tr_note_pitch(s,pitch);if(tf_ladder_note&&s&&q&&q<128)tf_ladder_note(s,q);return q;
}
M7C_HOOK(tr_note_pitch,tr_note_ladder)
M7C_HOOK(tr_off_pitch,tr_off_pitch)
M7C_HOOK(tr_press,tr_press)
M7C_HOOK(tr_release,tr_release)
/* layout constants for the Unicorn test (not referenced by the loader) */
extern "C" __attribute__((used,section(".m7test"))) const u32 m7t_seqfx_layout[]={sizeof(EuBank),__builtin_offsetof(EuBank,reserved),sizeof(ArpBlock),
 __builtin_offsetof(ArpBlock,mail),__builtin_offsetof(ArpMail,spare),sizeof(TrBlock),__builtin_offsetof(TrBlock,on),__builtin_offsetof(TrBlock,mode),
 __builtin_offsetof(TrBlock,base),__builtin_offsetof(TrBlock,off),__builtin_offsetof(TrBlock,map),__builtin_offsetof(EuBank,serial)};
