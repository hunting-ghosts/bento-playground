/* m7core (1.7.1): our own entry points (1.6.x own_api.h = fixed bank-1 cave addresses) as link-time symbols.
 * lock_gain / kick_pitch: mods/k16glue.c; kick_*: the drum-engine module; m7c_eval_original: the RESIDENT stock replay of
 * the native parameter evaluator entry (m7core171.py, provided to the module link as RES_m7c_eval_original).
 * GPL-3.0-or-later. */
#pragma once
extern char m7sym_lock_gain[] __asm__("lock_gain");
#define OWN_LOCK_GAIN ((u32)m7sym_lock_gain)
extern char m7sym_eval_original[] __asm__("RES_m7c_eval_original");
#define OWN_EVAL_ORIGINAL ((u32)m7sym_eval_original)
extern char m7sym_kick_pitch[] __asm__("kick_pitch");
#define OWN_KICK_PITCH ((u32)m7sym_kick_pitch)
extern char m7sym_kick_enable[] __asm__("kick_enable");
#define OWN_KICK_ENABLE ((u32)m7sym_kick_enable)
extern char m7sym_kick_probe[] __asm__("kick_command_probe");
#define OWN_KICK_PROBE ((u32)m7sym_kick_probe)
extern char m7sym_sync_clock[] __asm__("kick_sync_clock");
#define OWN_SYNC_CLOCK ((u32)m7sym_sync_clock)
