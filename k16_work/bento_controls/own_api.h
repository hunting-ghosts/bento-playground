/* Fixed entry points of OUR OWN code that other Playground modules call (1.6.x: bank-1 cave addresses, unchanged).
 * The 1.7.1 port (tools/port171/m7core/apisyms/own_api.h) replaces this header with link-time symbols inside
 * m7core.bin; on 1.6.x the macros expand to exactly the old constants (byte-identical builds). GPL-3.0-or-later. */
#pragma once
#define OWN_LOCK_GAIN 0x080d33c0u      /* step_locks.py gain(): int milli-dB -> linear gain bits */
#define OWN_EVAL_ORIGINAL 0x080d1f00u  /* plock_hooks.py ORIGINAL: replay of the native parameter evaluator entry */
#define OWN_KICK_PITCH 0x080d5880u     /* kick_build.py pitch adapter (WRAP+0x80) */
#define OWN_KICK_ENABLE 0x080d58f0u    /* kick_build.py b.w kick_enable (WRAP+0xF0) */
#define OWN_KICK_PROBE 0x080d58f4u     /* kick_build.py b.w kick_command_probe (WRAP+0xF4) */
#define OWN_SYNC_CLOCK 0x080d58f8u     /* kick_build.py b.w kick_sync_clock (WRAP+0xF8, Syncussion) */
