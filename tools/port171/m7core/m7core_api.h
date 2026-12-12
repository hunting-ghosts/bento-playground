/* Playground M7 core for stock 1.7.1 (format 2): our audio-core (M7) code from \Playground\m7core.bin, executed from a
 * dedicated SDRAM region. Resident part: m7core_res.c (+ generated veneers), patches: tools/port171/m7core171.py.
 * Design: docs/port-1.7.1/M7CORE.md. GPL-3.0-or-later.
 *
 * Memory (1.7.1, read from the stock image, see M7CORE.md section 1):
 *   C1000000..C1020000  CODE region, 128 KB: image (header first) + bss. The M7 MPU gets ONE extra region (15) for exactly
 *                       this range: executable, Normal write-back (same attributes as the surrounding region 6). The M7 SDRAM
 *                       pool (allocator 080A5B80 kind 3, .data 24000164 / 24000160) starts at C1020000 instead of C1000000,
 *                       so no allocation can ever land here.
 *   00008000..00010000  ITCM, 32 KB: optional hot segment of the image (copied there by the loader). Stock never uses ITCM.
 *   2404A000..2404A880  AXI (inside our M7 RAM reservation 24040000..2404AA88, below the M7 stack 2404AA88..2404EA88;
 *                       no stock literal points into it): module mailboxes (2404A000..2404A700), loader mailbox, status,
 *                       hook table T and hook contexts.
 * The image is linked at C1000000 and starts with M7CoreHeader; build_m7core.py fills size, sum, crc, fw_len/fw_crc, bss,
 * itcm_off/itcm_size. init runs once on the M7 between two audio blocks, before any hook is installed; nonzero = refuse
 * (all hooks stay stock). Hook i replaces the stock target of resident hook site i; the stock function stays callable by
 * its address. */
#pragma once
typedef unsigned int u32;typedef unsigned char u8;typedef unsigned short u16;typedef int i32;
#define M7C_MAGIC 0x374d4750u        /* "PGM7" */
#define M7C_FORMAT 2u
#define M7C_LOAD 0xc1000000u
#define M7C_REGION 0x20000u          /* image + bss */
#define M7C_ITCM 0x00008000u
#define M7C_ITCM_MAX 0x8000u
#define M7C_HOOKS_MAX 64u
/* loader RAM (AXI) */
#define M7C_MAIL 0x2404a700u         /* M4 writes, M7 invalidates + reads: {magic "M7DL", serial, src = M7C_LOAD, size} */
#define M7C_STATUS 0x2404a720u       /* M7 writes + cleans: {magic "M7ST", state, code, size, sum, hooks mask lo, hi, itcm} */
#define M7C_T 0x2404a740u            /* hook table, M7 only: 64 Thumb entries */
#define M7C_CTX 0x2404a840u          /* hook contexts, M7 only: 16 words (the object a context veneer saw) */
#define M7C_MAIL_MAGIC 0x4c44374du   /* "M7DL" */
#define M7C_STATUS_MAGIC 0x5453374du /* "M7ST" */
/* module mailboxes (one writer per cache line; same shapes as the 1.6.8 m7ext, tools/m7ext/m7ext_api.h) */
#define M7C_SLOPES 0x2404a000u       /* M4 -> M7, 128 B */
#define M7C_DIAG 0x2404a080u         /* M7 -> M4, 32 B */
#define M7C_MATCH 0x2404a0a0u        /* M7 -> M4, 32 B */
#define M7C_PROBE 0x2404a0c0u        /* M7 -> M4, 32 B */
#define M7C_KEYS 0x2404a100u         /* M7 -> M4, 256 B */
#define M7C_PADS 0x2404a200u         /* M4 -> M7, 256 B */
#define M7C_MUTES 0x2404a300u        /* M4 -> M7, 256 B */
/* exp3o (performance): per-module M7 time (mods/mprof.c). Each wrapped module entry adds its DWT cycles to its slot;
   arp_block (once per audio block) closes the block. About once a second (375 blocks) the M7 publishes per slot the sum
   of the window and the heaviest single block, cleaned to memory: M7C_MPROF {magic "MPR1", serial, blocks, sum[MP_N],
   peak[MP_N]} (M7 writes, the M4 ext reads: tools/ext/port/mprof.c). 2404A600..2404A700 was unused. */
#define M7C_MPROF 0x2404a600u
#define M7C_MPROF_MAGIC 0x3152504du
enum {MP_TF,MP_LADDER,MP_DRUMS,MP_MELLOCK,MP_MELSEND,MP_ARP,MP_LIVE,MP_RATCHET,MP_DRN,MP_N};   /* cpu4: MP_DRN = native postprocessing of our drum voices */
static inline u32 mp_now(void){return *(volatile u32*)0xe0001004u;}
#ifdef __cplusplus
extern "C" {
#endif
void mp_add(u32 id,u32 cycles) __attribute__((weak));
void mp_block(void) __attribute__((weak));
#ifdef __cplusplus
}
#endif
#define MP_WRAP(id,call) do{u32 mp_t0_=mp_now();call;if(mp_add)mp_add((id),mp_now()-mp_t0_);}while(0)
/* M7 bus-fault guard (port/171-m7bus, docs/port-1.7.1/STATUS.md "M7-Busfehler"): resident HardFault pre-hook. Two blocks
   of 32 words in our RAM (not cleared at reset, no stock literal): BF = this boot (M7 writes + cleans the lines, M4 reads),
   BF_PREV = the BF block of the previous boot (m7c_boot copies it there; the M4 logs it once and sets magic "M7Bf").
   Word 1 = check (rotate-xor of words 2..31 from 0x5A5AA5A5). Layout: enum M7C_BF_* below. */
#define M7C_BF 0x2404a900u
#define M7C_BF_PREV 0x2404a980u
#define M7C_BF_MAGIC 0x4642374du     /* "M7BF" */
#define M7C_BF_LOGGED 0x6642374du    /* "M7Bf" (M4: PREV logged) */
#define M7C_BF_STREAK_MAX 16u        /* consecutive faults at the same pc/address (< 1 ms apart) before giving up */
#define M7C_BF_EVENTS_MAX 4096u      /* resumes per boot before giving up */
enum {M7C_BF_MAGICW,M7C_BF_CHECK,M7C_BF_EVENTS,M7C_BF_RESUMED,M7C_BF_STATE /* streak | max streak<<8 | gave up<<16 */,
      M7C_BF_MPUBOOT /* MPU region hash at boot */,M7C_BF_F_CFSR,M7C_BF_F_FAR,M7C_BF_F_PC,M7C_BF_F_CYC /* first event */,
      M7C_BF_CFSR,M7C_BF_HFSR,M7C_BF_FAR /* BFAR if BFARVALID, else MMFAR if MMARVALID, else 0 */,M7C_BF_ABFSR,
      M7C_BF_PC,M7C_BF_LR,M7C_BF_XPSR,M7C_BF_EXCRET,M7C_BF_CYC /* DWT CYCCNT */,M7C_BF_MPUCTRL,M7C_BF_MPUNOW,
      M7C_BF_RGN /* MPU region of FAR (or of pc for IBUSERR): number | 0x100 found */,M7C_BF_RASR /* its RASR */,
      M7C_BF_BCR1,M7C_BF_SDCR1,M7C_BF_SDTR1,M7C_BF_SDSR,M7C_BF_SDRTR /* FMC; all ~0 if RCC FMCEN = 0 */,
      M7C_BF_AHB3ENR,M7C_BF_D1CCIPR,M7C_BF_SDSTA,M7C_BF_SDIDMA /* SDMMC1 STA / IDMABASE0, ~0 if SDMMC1EN = 0 */,
      M7C_BF_WORDS};
#define NFN(a,t) ((t)({extern char NAT_##a[];(void*)NAT_##a;}))
typedef struct {u32 magic,format,size,sum,fw_len,fw_crc,load,bss,count;void *init;u32 itcm_off,itcm_size,crc;void *hooks[];} M7CoreHeader;
#define M7C_HDR_WORDS 13u
/* Hook indices: tools/port171/m7core171.py HOOKS (the resident veneers and stock targets are generated from that list). */
enum {M7C_HOOK_SYNTH_FILTER=0, /* void process(void *filter, void *buffer): synth filter module (stock 0805D600) */
      M7C_HOOK_SAMPLER_FILTER=1, /* void process(void *filter, void *buffer): sampler voice filter (stock 08085140); its
                                    owner object (pad root or instrument) is in M7C_CTX word 0 */
      M7C_HOOK_TF2=2, /* adapter (no stock target, T starts at m7c_nop): void fx_audio(void *mixer, void *buffer, u32 track,
                         void *strip) once per mixer strip after the native Level, before pan and sends (080A66F0) */
      M7C_HOOK_TR_NOTE_PITCH=3, /* adapter: u32 f(void *seq, u32 pitch) -> pitch, native note-on entry 08061920 */
      M7C_HOOK_TR_OFF_PITCH=4,  /* adapter: u32 f(void *seq, u32 pitch) -> pitch, native note-off entry 08061E80 */
      M7C_HOOK_TR_PRESS=5,      /* sym: int f(void *router, u32 *rec, u32 pad, u32 slot), 1 = kept (default 0) */
      M7C_HOOK_TR_RELEASE=6,    /* sym: int f(void *router, u32 *rec, u32 slot), 1 = kept (default 0) */
      M7C_HOOK_ARP=7, /* bl 080596ee: P28 arp (1.6.1 08057D26 bl 080654A0): function 08059680 same shape, r8 */
      M7C_HOOK_RT_SEG=8, /* bl 080622e8: R6.13 ratchet hits after each segment (1.6.1 080601E8): renderer 08062 */
      M7C_HOOK_LIVE_RENDER=9, /* jmp 080629a0: EU10 timed-note renderer entry (1.6.1 08060820): 258/260 instructions  */
      M7C_HOOK_NOTE_GATE=10, /* jmp 08062ce4: EU10 live_skip + exp5 note_condition, then T2 condition_decide (1.6.1  */
      M7C_HOOK_ACCEPTED=11, /* jmp 08062d1a: accepted native hit (1.6.1 08060B9A/9E): EU10 locks_native_filter/rt_n */
      M7C_HOOK_LOCK_SEQUENCE=12, /* jmp 080631c0: L3 plock sequence (1.6.1 08061040): window 12/12 both sides */
      M7C_HOOK_RESTART=13, /* jmp 080638c0: EU10 live_restart + T2 condition_loop (1.6.1 08061740): window 12/12 */
      M7C_HOOK_QUEUE=14, /* jmp 080678a0: L3 lock_queue + P14 mel_queue (1.6.1 08065600): function 60/60 */
      M7C_HOOK_P15_BEGIN=15, /* jmp 0807cf88: P15 begin isolated note sends (1.6.1 0807A7C8): window 12/12 */
      M7C_HOOK_P14_CTX=16, /* bl 0807cfce: P14 bind per-voice evaluation context (1.6.1 0807A80E bl 0807B000 -> 0 */
      M7C_HOOK_P14_LEAVE=17, /* jmp 0807cfd2: P14 leave per-voice context (1.6.1 0807A812 `b 0807A7E0` -> 0807CFD2 ` */
      M7C_HOOK_SENDS_AD=18, /* bl 0807d280: native A-D send routes on generic instrument tracks (1.6.1 0807AAC0 bl */
      M7C_HOOK_P15_PUBLISH=19, /* jmp 0807d320: P15 publish isolated send submixes (1.6.1 0807AB60): window 12/12; cbz */
      M7C_HOOK_P14_GAIN=20, /* jmp 0807d964: P14 voice gain before native pan/mix (1.6.1 0807B1A4): window 12/12 */
      M7C_HOOK_P14_CAPTURE=21, /* jmp 0807e876: P14 capture locks on an initialized melodic voice (1.6.1 0807C0F6, cal */
      M7C_HOOK_P14_NOTE=22, /* jmp 08081360: P14 generic melodic note capture (1.6.1 0807EBE0): window 12/12 */
      M7C_HOOK_CH6_PRESS=23, /* bl 080880fe: CH6 chord pad audition via transpose (1.6.1 08084918): post 080A41A0 ( */
      M7C_HOOK_CH6_PRESS_LAYER=24, /* bl 08088134: CH6 chord pad audition via transpose (1.6.1 0808494E): post 080A41A0 ( */
      M7C_HOOK_CH6_RELEASE=25, /* bl 08087946: CH6 chord pad audition via transpose (1.6.1 0808414A): post 080A41A0 ( */
      M7C_HOOK_CH6_RELEASE_LAYER=26, /* bl 0808797c: CH6 chord pad audition via transpose (1.6.1 08084180): post 080A41A0 ( */
      M7C_HOOK_PERF_PRESS=27, /* bl 08088fd6: P1 fixed velocity (1.6.1 080857D6 bl 08084760 -> 08087F40 28/30: pad o */
      M7C_HOOK_P15_ENV7=28, /* bl 0808af3a: P15 envelope phase entry (1.6.1 0808773A bl 0809FD80): window 12/12 */
      M7C_HOOK_P15_ENV9=29, /* bl 0808b2ae: P15 envelope phase entry (1.6.1 08087AAE bl 0809FD80): window 12/12 */
      M7C_HOOK_PLAY_BANK=30, /* jmp 08090dfc: W22 PLAY-bank transitions (1.6.1 0808D0DC `movw r7,#0x141a`): raw-pack */
      M7C_HOOK_PAD_INPUT=31, /* jmp 08090f1e: K16 hold controls input.s (1.6.1 0808D1FE): loop identical (r4 new, r3 */
      M7C_HOOK_LOCK_NOTE=32, /* jmp 08092950: L3 lock_note (1.6.1 0808E9F0): message function 08092900 prologue iden */
      M7C_HOOK_ROUTE=33, /* bl 080932ee: CH11 synth destinations in the 0x3F route command (1.6.1 0808F38E): co */
      M7C_HOOK_LOCK_COMMAND=34, /* jmp 080932fc: L3 plock command (1.6.1 0808F39C, used -> loop 0808E9E0 = 08092940): s */
      M7C_HOOK_SENDS_END_A=35, /* jmp 08092c82: L3 sends_end via Pad Send Motion (1.6.1 0808ED22): window after 12/12 */
      M7C_HOOK_SENDS_BEGIN=36, /* jmp 08093ba0: L3 sends_begin (1.6.1 0808FC40 `addw r8,r5,#0xe1c` = target of the bne */
      M7C_HOOK_SENDS_END_B=37, /* jmp 08093c40: L3 sends_end after the track loop (1.6.1 0808FCC2 after bl 08093780 -> */
      M7C_HOOK_KICK_RENDER=38, /* jmp 080957c0: K7 per-voice render entry (1.6.1 08091820): 60/60; both callers 08093C */
      M7C_HOOK_LOCK_VOICE_A=39, /* jmp 08097c7a: L3 lock_voice + R6.16 rt_voice + K7 kick_voice (1.6.1 08093CDA): windo */
      M7C_HOOK_LOCK_VOICE_B=40, /* jmp 08098a7e: L3 lock_voice + R6.16 rt_voice + K7 kick_voice (1.6.1 08094ADE): windo */
      M7C_HOOK_EVALUATE=41, /* jmp 080a5f60: parameter evaluator entry (1.6.1 0809FD80, 40/40): P14 per-voice filte */
      M7C_HOOK_P15_PREPARE=42, /* bl 080a66ec: P15 track gain snapshot (1.6.1 080A050C bl 0805BC40 -> 0805D800 30/30) */
      M7C_HOOK_P15_DUCK=43, /* bl 080a6706: P15 duck snapshot (1.6.1 080A0526 bl 080635E0 -> 08065880 30/30) */
      M7C_HOOK_P15_MIX=44, /* bl 080a6712: P15 per-note send bus mix (1.6.1 080A0532) */
      /* exp3n: 45/46 ANALOG_ENTER / ANALOG_OSC removed (no Analog mode on 1.7.1) */
      M7C_HOOK_WT_ENTER=45, /* vt 080b54a0: exp3p Wavetable voice render (080A0340): voice + Off mask (kick.cpp wt_enter) */
      M7C_HOOK_WT_GAIN_OSC=46, /* bl 08084a4a: exp3p WT oscillator level -> gain (bl 08050180), r4 = oscillator */
      M7C_HOOK_WT_GAIN_SUB=47, /* bl 080a63cc: exp3p sub oscillator level -> gain (bl 08050180), r4 = sub */
      M7C_HOOKS};
#define M7C_SAMPLER_ROOT (*(volatile u32*)(M7C_CTX+0))
#define M7C_HEADER(init,...) __attribute__((section(".m7_header"),used)) const struct {u32 w[M7C_HDR_WORDS];void *hooks[M7C_HOOKS];} m7_header= \
 {{M7C_MAGIC,M7C_FORMAT,0,0,0,0,M7C_LOAD,0,M7C_HOOKS,(u32)(init),0,0,0},{__VA_ARGS__}}
/* Several modules in one m7core.bin (build_m7core.py --multi, -DM7C_MULTI): build_m7core generates the header; a module
 * names its entries with M7C_HOOK(NAME, fn) (NAME as in the enum, without M7C_HOOK_) and its init with M7C_INIT(fn)
 * (u32 fn(void), 0 = ok; all inits run in link order, any nonzero refuses the whole file). A legacy M7C_HEADER(init, a, b)
 * (probe.c, tools/m7ext/filters.c) registers init and the positional entries 0 (synth_filter) and 1 (sampler_filter). */
#ifdef __cplusplus
#define M7C_EXTERN_C extern "C"
#else
#define M7C_EXTERN_C
#endif
#define M7C_HOOK(name,fn) M7C_EXTERN_C void m7h_##name(void) __attribute__((alias(#fn)));
#define M7C_INIT(fn) __attribute__((section(".m7init"),used)) static u32 (*const m7c_init_##fn)(void)=fn;
#ifdef M7C_MULTI
#undef M7C_HEADER
#define M7C_POS1(a) M7C_HOOK(synth_filter,a)
#define M7C_POS2(a,b) M7C_HOOK(synth_filter,a) M7C_HOOK(sampler_filter,b)
#define M7C_POSN(_1,_2,N,...) N
#define M7C_HEADER(init,...) M7C_INIT(init) M7C_POSN(__VA_ARGS__,M7C_POS2,M7C_POS1)(__VA_ARGS__)
#endif

