/* m7core (1.7.1): the build-generated API header of the 1.6.x full build, as link-time symbols inside m7core.bin
 * (build_m7core.py stages it over the tree copy). Never a fixed flash address. GPL-3.0-or-later. */
#pragma once
extern char m7sym_mel_pending[] __asm__("mel_pending");
#define MEL_PENDING ((u32)m7sym_mel_pending)
extern char m7sym_mel_pending_clear[] __asm__("mel_pending_clear");
#define MEL_PENDING_CLEAR ((u32)m7sym_mel_pending_clear)
