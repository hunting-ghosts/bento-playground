/* m7core (1.7.1): the build-generated API header of the 1.6.x full build, as link-time symbols inside m7core.bin
 * (build_m7core.py stages it over the tree copy). Never a fixed flash address. GPL-3.0-or-later. */
#pragma once
extern char m7sym_tr_press[] __asm__("tr_press");
#define TR_PRESS ((u32)m7sym_tr_press)
extern char m7sym_tr_release[] __asm__("tr_release");
#define TR_RELEASE ((u32)m7sym_tr_release)
extern char m7sym_tr_note_pitch[] __asm__("tr_note_pitch");
#define TR_NOTE_PITCH ((u32)m7sym_tr_note_pitch)
extern char m7sym_tr_off_pitch[] __asm__("tr_off_pitch");
#define TR_OFF_PITCH ((u32)m7sym_tr_off_pitch)
