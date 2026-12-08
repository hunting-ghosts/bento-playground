/* Playground extension image API (format 1). Shared by tools/ext sources; the resident loader is
 * eu4_work/integration/port/ext_ui.c, the design docs/ext/DESIGN.md. GPL-3.0-or-later.
 *
 * The image is linked at 38000000 (SRAM4, 64 KB including its bss) and starts with this header. tools/ext/port/build_ext.py
 * fills size, crc, fw_len, fw_crc and bss after the link. Every entry is 0 (absent) or a function in the image.
 * Firmware calls: NFN(0x<1.6.8 address>, type) for native functions, our UI functions by name (their addresses come
 * from the firmware's ui.elf). The image is used only with the exact firmware image it was linked against. */
#pragma once
typedef unsigned int u32;typedef unsigned char u8;typedef unsigned short u16;
#define EXT_MAGIC 0x31584750u /* "PGX1" */
#define EXT_FORMAT 1u
#define EXT_BASE 0x38000000u
/* p171 exp3e: model/view event codes of the extension sources are 1.6.8 numbers; build with EXT_DEFINES="... EXT_FW171"
   for 1.7.1 (codes from 0x26 +2, from 0x113 +3). native_ids.h (page sources) defines the same macro. */
#ifndef EV171
#ifdef EXT_FW171
#define EV171(c) ((c)<0x26u?(c):(c)<0x113u?(c)+2u:(c)+3u)
#else
#define EV171(c) (c)
#endif
#endif
#define NFN(a,t) ((t)({extern char NAT_##a[];(void*)NAT_##a;}))
/* Hook numbers (resident callers in port/ext_ui.c). */
enum {EXT_HOOK_TITLE=0, /* void title(char *text, u32 capacity = 32): Settings footer text (the firmware label), perf_ui.c -> ext_title */
      EXT_HOOK_SETTINGS_ROWS=1, /* exp26: void rows(void *header_record): after perf_header built the Settings rows */
      EXT_HOOK_SETTINGS_GET=2,  /* exp26: int get(u32 key, void *out): 1 = the extension owns the key, value in *out */
      EXT_HOOK_SETTINGS_SET=3,  /* exp26: int set(u32 key, int value): 1 = handled (perf_ui refreshes the page), 2 = handled and the rows changed (perf_ui rebuilds the page) */
      EXT_HOOK_FILE_POLL=4,     /* exp26: void poll(void): file thread, every idle pass after the load (card work only here) */
      EXT_HOOK_FX_PICTURE=5,    /* exp28: void fx_picture(void *section_group, void *paint_ctx, u32 mod): FX view pictures (port/fxv_ui.c) */
      EXT_HOOK_DRUM=6,          /* exp28: int drum(u32 op, u32 a, u32 b): the Drummer (ops in port/ext_ui.c ext_drum) */
      EXT_HOOK_UI30=7,          /* exp30: int ui30(u32 op, u32 a, u32 b, u32 c, u32 d): merged Seq view, held-step marks (seqview.c) */
      EXT_HOOK_PAGES=8,         /* exp54: int pages(u32 op, u32 a, u32 b, u32 c, u32 d): the Track FX page (ops 0..31, trackfx.c) and the
                                   drum synth edit page (ops 32.., drumsyn.c), moved out of the image (port/ext_ui.c ext_pg; ovl.c) */
      EXT_HOOKS};
typedef struct {u32 magic,format,size,crc,fw_len,fw_crc,load,bss,count;void *init;void *hooks[EXT_HOOKS];} ExtHeader;
#define EXT_HEADER(init,...) __attribute__((section(".ext_header"),used)) const ExtHeader ext_header= \
 {EXT_MAGIC,EXT_FORMAT,0,0,0,0,EXT_BASE,0,EXT_HOOKS,(void*)(init),{__VA_ARGS__}}
