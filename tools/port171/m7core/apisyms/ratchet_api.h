/* m7core (1.7.1): the build-generated API header of the 1.6.x full build, as link-time symbols inside m7core.bin
 * (build_m7core.py stages it over the tree copy). Never a fixed flash address. GPL-3.0-or-later. */
#pragma once
extern char m7sym_rt_live[] __asm__("rt_live");
#define RT_LIVE ((u32)m7sym_rt_live)
extern char m7sym_rt_voice[] __asm__("rt_voice");
#define RT_VOICE ((u32)m7sym_rt_voice)
extern char m7sym_rt_cond[] __asm__("rt_cond");
#define RT_COND ((u32)m7sym_rt_cond)
