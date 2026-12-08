/* m7core (1.7.1): the build-generated API header of the 1.6.x full build, as link-time symbols inside m7core.bin
 * (build_m7core.py stages it over the tree copy). Never a fixed flash address. GPL-3.0-or-later. */
#pragma once
extern char m7sym_lock_pending[] __asm__("lock_pending");
#define LIVE_LOCK_PENDING ((u32)m7sym_lock_pending)
extern char m7sym_lock_route[] __asm__("lock_route");
#define LIVE_LOCK_ROUTE ((u32)m7sym_lock_route)
extern char m7sym_lock_queue[] __asm__("lock_queue");
#define LIVE_LOCK_QUEUE ((u32)m7sym_lock_queue)
extern char m7sym_sends_begin[] __asm__("sends_begin");
#define NATIVE_SENDS_BEGIN ((u32)m7sym_sends_begin)
extern char m7sym_sends_end[] __asm__("sends_end");
#define NATIVE_SENDS_END ((u32)m7sym_sends_end)
