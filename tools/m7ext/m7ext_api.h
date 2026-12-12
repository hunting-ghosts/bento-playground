/* Playground M7 extension image API (format 1): code from \Playground\m7.bin, run by the audio core from ITCM 00008000.
 * Resident loader: eu4_work/integration/port/m7x_audio.cpp (M7) and tools/ext/port/m7x.c (M4). Design:
 * docs/m7ext/DESIGN.md. GPL-3.0-or-later.
 *
 * The image is linked at 00008000 (ITCM, 32 KB including its bss) and starts with this header; build_m7ext.py fills
 * size, sum (rotate-xor of every word with this field as 0; checked by the M7), crc (CRC32 of bytes 16..size; checked
 * by the M4), fw_len / fw_crc (the application image it was linked against; checked by the M4) and bss.
 * init runs once on the M7 between two audio blocks, before any hook entry is installed; nonzero = refuse (all hooks
 * stay stock). Hook i replaces the stock target of resident hook site i; the stock function stays callable by its
 * address. Everything runs on the M7 audio loop (no interrupts, no other M7 thread renders). */
#pragma once
typedef unsigned int u32;typedef unsigned char u8;typedef unsigned short u16;typedef int i32;
#define M7_MAGIC 0x374d4750u /* "PGM7" */
#define M7_FORMAT 1u
#define M7_BASE 0x00008000u
#define M7_MAX 0x2f00u          /* image bytes (the M4 staging area 2404D100..24050000) */
#define M7_ITCM_MAX 0x8000u     /* image + bss */
#define NFN(a,t) ((t)({extern char NAT_##a[];(void*)NAT_##a;}))
enum {M7_HOOK_SYNTH_FILTER=0, /* void process(void *filter, void *buffer): synth filter module (stock 0805BA00) */
      M7_HOOK_SAMPLER_FILTER=1, /* void process(void *filter, void *buffer): sampler voice filter (stock 08082400), from the
                                   postprocess site 0809389E only; its pad root is in M7_SAMPLER_ROOT */
      M7_HOOKS};
typedef struct {u32 magic,format,size,sum,fw_len,fw_crc,load,bss,count;void *init;void *hooks[M7_HOOKS];u32 crc;} M7Header;
#define M7_HEADER(init,...) __attribute__((section(".m7_header"),used)) const M7Header m7_header= \
 {M7_MAGIC,M7_FORMAT,0,0,0,0,M7_BASE,0,M7_HOOKS,(void*)(init),{__VA_ARGS__},0}
/* M4 -> M7 per-track synth filter settings (tools/ext/port/m7x.c writes; seqlock: serial odd while writing). AXI 2404CE80,
 * four cache lines the M7 only invalidates and reads. bits: 1 Filter 1 = 24 dB, 2 Filter 2 = 24 dB; r[0] / r[1] = Band
 * Pass resonance amount 0..100 of Filter 1 / 2 (0 = stock). handle = the track's model handle: the handle the native
 * model posts the synth parameters with (emulator: keys CE / D0 / D1 / 33 go to the track handle) = the M7 instrument's
 * word +0C (its key in the router's handle map, 0809F920). */
#define M7_SLOPES 0x2404ce80u
#define M7_SLOPES_MAGIC 0x53464750u /* "PGFS" */
#define M7_SLOPE_TRACKS 15u
typedef struct {u32 handle;u8 bits,r[3];} M7Slope;
typedef struct {volatile u32 magic,serial;volatile M7Slope e[M7_SLOPE_TRACKS];} M7Slopes;
/* M7 -> M4 sounding keys of the synth tracks (filters.c keys_publish; tools/ext/port/m7x.c m7x_keys reads). AXI 2404CF00,
 * 8 cache lines the M7 writes and cleans. Per track: the instrument's key-down table (+1F8, one byte per pitch, set by
 * its note-on 0807F360 path and cleared by its note-off 0807E4E0 path: sequencer, MIDI input and pads all arrive there)
 * as 128 bits, refreshed once per audio block while the track renders. serial odd while writing. */
#define M7_KEYS 0x2404cf00u
#define M7_KEYS_MAGIC 0x594b4750u /* "PGKY" */
#define M7_KEY_TRACKS 12u
typedef struct {u32 handle,bits[4];} M7Key;
typedef struct {volatile u32 magic,serial,count,spare;volatile M7Key e[M7_KEY_TRACKS];} M7Keys;
#define M7_SAMPLER_ROOT (*(volatile u32*)0x2404ce48u) /* the sampler root of the current hook 1 call (resident m7x_s1) */
/* M4 -> M7 sampler pads with a 24 dB Filter (tools/ext/port/m7x.c m7x_filter_slope_pad writes; seqlock). AXI 2404D000,
 * 8 cache lines the M7 only invalidates and reads. handle = the pad's sound object handle (sampler root +0C; on the M4
 * the same handle KickKnobs uses: pad cell object +10, the pad page view's +87BC). Listed = 24 dB, absent = 12 dB. */
#define M7_PADS 0x2404d000u
#define M7_PADS_MAGIC 0x46504750u /* "PGPF" */
#define M7_PADS_MAX 60u
typedef struct {volatile u32 magic,serial,count,spare;volatile u32 handle[M7_PADS_MAX];} M7Pads;
/* exp49c (a muted pad in the Arrange view silenced the whole kit with pad parameters): M4 -> M7 muted sampler pads
 * (tools/ext/port/arrange.c writes; seqlock, same shape as M7_PADS). AXI 2404FF00: the last 256 bytes of the staging
 * area (m7.bin stays below 2404FF00, build_m7ext.py / m7x.c M7X_STAGE_MAX). handle = the pad's sound handle (sampler
 * root +0C = the pad cell). A listed pad's voices fade to silence within one audio block; unlisted they fade back. */
#define M7_MUTES 0x2404ff00u
#define M7_MUTES_MAGIC 0x554d4750u /* "PGMU" */
#define M7_MUTES_MAX 60u
/* M7 -> M4 extension counters (filters.c diag_publish, every 256 hook calls; m7x.c logs them): magic, synth filter calls,
 * sampler filter calls, 24 dB stage runs (synth) + pad matches (sampler), Band Pass resonance runs, key-table publishes,
 * the last synth instrument handle and sampler owner handle seen. AXI 2404CE60, one line the M7 writes and cleans. */
#define M7_DIAG 0x2404ce60u
#define M7_DIAG_MAGIC 0x47444750u /* "PGDG" */
/* exp40 (exp39 on hardware: no 24 dB / Band Pass resonance, the log showed h=0 - no synth filter found its track):
 * one probe line the M7 writes and cleans, every 4096 synth filter calls that found no table entry: magic, the filter
 * object's vtable, its settings record pointer +04, the words at record -C8 / -D4 (the generic instrument's vtable when
 * the layout is as in the emulator), the offset below the record where a GENERIC_VT word was found (0 none, scan to
 * -400), the handle +0C there, the first table handle and the call count. In the M4 staging area (2404D100.., free after
 * m7.bin went to ITCM; the image never reaches 2404FF00). m7x.c logs it ("m7: probe ..."). */
#define M7_PROBE 0x2404ff00u
#define M7_PROBE_MAGIC 0x42504750u /* "PGPB" */
/* exp42: synth filter table matches per filter (Filter 1 / 2: entry found, 24 dB runs, Band Pass resonance runs) and the
   last matched handle; written with the diag line. m7x.c logs it ("m7: match ..."). */
#define M7_MATCH 0x2404ff20u
#define M7_MATCH_MAGIC 0x484d4750u /* "PGMH" */
