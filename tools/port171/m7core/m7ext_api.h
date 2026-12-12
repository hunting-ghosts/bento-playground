/* Compatibility header: the 1.6.8 M7 extension API (tools/m7ext/m7ext_api.h) on top of the 1.7.1 M7 core
 * (m7core_api.h). build_m7core.py compiles tools/m7ext sources with this header first in the include path, after
 * translating their native addresses with the verified table in maps171.py. Same shapes, new places (M7CORE.md §4).
 * GPL-3.0-or-later. */
#pragma once
#include "m7core_api.h"
#define M7_SLOPES M7C_SLOPES
#define M7_SLOPES_MAGIC 0x53464750u
#define M7_SLOPE_TRACKS 15u
typedef struct {u32 handle;u8 bits,r[3];} M7Slope;
typedef struct {volatile u32 magic,serial;volatile M7Slope e[M7_SLOPE_TRACKS];} M7Slopes;
#define M7_KEYS M7C_KEYS
#define M7_KEYS_MAGIC 0x594b4750u
#define M7_KEY_TRACKS 12u
typedef struct {u32 handle,bits[4];} M7Key;
typedef struct {volatile u32 magic,serial,count,spare;volatile M7Key e[M7_KEY_TRACKS];} M7Keys;
#define M7_SAMPLER_ROOT M7C_SAMPLER_ROOT
#define M7_PADS M7C_PADS
#define M7_PADS_MAGIC 0x46504750u
#define M7_PADS_MAX 60u
typedef struct {volatile u32 magic,serial,count,spare;volatile u32 handle[M7_PADS_MAX];} M7Pads;
#define M7_MUTES M7C_MUTES
#define M7_MUTES_MAGIC 0x554d4750u
#define M7_MUTES_MAX 60u
#define M7_DIAG M7C_DIAG
#define M7_DIAG_MAGIC 0x47444750u
#define M7_PROBE M7C_PROBE
#define M7_PROBE_MAGIC 0x42504750u
#define M7_MATCH M7C_MATCH
#define M7_MATCH_MAGIC 0x484d4750u
_Static_assert(sizeof(M7Slopes)<=128,"slopes line");_Static_assert(sizeof(M7Keys)<=256,"keys");_Static_assert(sizeof(M7Pads)<=256,"pads");
#define M7_HEADER(init,...) M7C_HEADER(init,__VA_ARGS__)
