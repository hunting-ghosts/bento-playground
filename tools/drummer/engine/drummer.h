/* Bento Drummer generator engine (portable C99, firmware-ready).
 *
 * Rules this code keeps so it can run inside the Bento UI image:
 *   - no malloc, no float, no static or global mutable data (.bss/.data = 0);
 *     every bit of state lives in caller-owned structs;
 *   - no libc calls at all (not even memcpy/memset);
 *   - deterministic: same file + same state + same bar index -> same bar.
 *
 * Groove data: one .bdg image per style (tools/drummer/FORMAT.md), read in
 * place from memory. drummer_parse() validates the whole image once; every
 * later read is bounds-checked again, so a file that changes under us
 * still cannot cause an out-of-bounds read.
 *
 * Timing unit for output: Bento note ticks, 960 per 16th step. The file's
 * micro unit (1/24 step) is 40 ticks. */
#ifndef BENTO_DRUMMER_H
#define BENTO_DRUMMER_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ---- roles ---------------------------------------------------------- */
enum {
    DR_KICK = 0, DR_SNARE, DR_RIM, DR_CH, DR_OH,
    DR_TOM_LO, DR_TOM_MID, DR_TOM_HI, DR_CRASH, DR_RIDE,
    DR_PERC,            /* not in the GMD data; used by kit detection only */
    DR_NROLES
};
#define DR_NPADS        16
#define DR_PHRASE       8    /* exp31: the Drummer's own phrase, in bars */
#define DR_TICKS_STEP   960
#define DR_TICKS_MICRO  40
#define DR_TICK_MIN     (-480)   /* output tick offset window around a step */
#define DR_TICK_MAX     480

/* ---- errors --------------------------------------------------------- */
enum {
    DR_OK = 0,
    DR_E_ARG = -1, DR_E_SIZE = -2, DR_E_MAGIC = -3, DR_E_VERSION = -4,
    DR_E_TABLE = -5, DR_E_BAR = -6, DR_E_HIT = -7, DR_E_FILL = -8,
    DR_E_EMPTY = -9
};

/* ---- parsed file (a view onto the caller's buffer) ------------------ */
typedef struct {
    const uint8_t *base;
    uint32_t size;
    uint16_t groove_count;
    uint16_t fill_count;
    uint32_t fill_off;
} drummer_file;

typedef struct {
    char     name[25];      /* NUL-terminated copy */
    uint16_t bpm;
    uint8_t  feel;          /* 0 8ths, 1 16ths, 2 shuffle */
    uint8_t  power_hand;    /* 0 hats, 1 open hat, 2 ride, 3 crash */
    uint8_t  flags;         /* bit0 halftime */
    uint8_t  drummer;
    uint16_t bar_count;
} drummer_groove_info;

/* Validate a .bdg image (header, groove table, every bar and hit, fill pool).
 * Returns DR_OK and fills *f, or a negative DR_E_* code; never reads outside
 * data[0..size). */
int drummer_parse(drummer_file *f, const void *data, uint32_t size);
int drummer_groove_info_get(const drummer_file *f, unsigned groove, drummer_groove_info *out);
/* Style name (NUL-terminated copy, max 24 chars). */
void drummer_style_name(const drummer_file *f, char out[25]);

/* ---- per-clip state -------------------------------------------------- */
typedef struct {
    /* setup row */
    uint8_t  groove;        /* index into the style file */
    uint8_t  swing;         /* 50..75 %, 50 = straight (adds to the groove's own feel) */
    uint8_t  swing_8ths;    /* 0 = swing offbeat 16ths, 1 = offbeat 8ths */
    int16_t  feel;          /* -240..+240 ticks, global push/pull */
    uint8_t  humanize;      /* 0 = on grid, 100 = as recorded (exp34: the maximum; more counts as 100) */
    uint8_t  ghosts;        /* 0..100 % of played ghost velocity (exp34: 100 = as played, the maximum), 0 removes ghosts */
    int8_t   hat_open;      /* -100..+100: + closed->open probability, - open->closed */
    uint8_t  follow;        /* 0..100, stub (see drummer_follow_set); exp29: no encoder (Length took its place) */
    /* play row */
    uint8_t  complex;       /* 0..100 -> bar complexity rank */
    uint8_t  loud;          /* 0..100, 50 neutral: picks louder bars and scales velocity */
    uint8_t  fill;          /* fill interval (exp29, owner): 0 Off, 1..7 = a fill every 4, 8, 16, 32, 64, 128, 256
                               PLAYED bars (counted over playback, not per clip); default 3 = 16 */
    uint8_t  variation;     /* 0..100: 0 repeats one bar, 100 wanders freely */
    uint8_t  fill_amt;      /* exp32 (Logic's Fill Amount): fill LENGTH 0..100 %, default 50; see drummer_fill_len */
    int8_t   half_dbl;      /* -1 half-time, 0 normal, +1 double-time */
    int8_t   kick_snare;    /* -4..+4 density offset */
    int8_t   hats;          /* -4..+4 */
    int8_t   perc;          /* -4..+4 (rim, toms, perc pads) */
    /* generator */
    uint32_t seed;
    uint8_t  frozen;        /* 1: every loop pass replays frozen_pass */
    uint8_t  phrase_len;    /* unused since exp29 (fills follow the Fill interval) */
    uint16_t frozen_pass;
    int8_t   pad_of_role[DR_NROLES];  /* -1 = role not on this kit (dropped) */
    uint16_t protect[DR_NPADS];       /* per pad: bit s = step s hand-edited in the bar being generated */
    uint16_t follow_mask;             /* stub: other track's step mask for this bar */
    /* filled by drummer_next_bar for the UI / tests */
    uint16_t last_bar;      /* groove bar index used */
    int16_t  last_fill;     /* fill pool index used, -1 none */
    uint8_t  last_fill_start; /* first step replaced by the fill (16 = none) */
    uint32_t fill_done;     /* bar_index + 1 of the last bar that really got a fill (0 = none): the crash after it */
    /* exp36 (29 Nov 2026): the clip is written once and loops as it is */
    uint8_t  loop_bars;     /* 0 = exp29..35 (fills counted over played bars); n = bar_index is the bar of an n-bar clip that
                               loops: a fill every min(Fill interval, n) bars, the crash after the clip's last bar on bar 1 */
    uint8_t  dynamics;      /* 0..100, 50 = as played: spread between loud and soft hits (0 all alike, 100 twice the spread) */
    uint8_t  hand_ride;     /* 1: the closed-hat part is played on the ride (power hand) */
    uint8_t  cross_stick;   /* 1: the snare backbeats are played as rim / cross stick */
    uint8_t  crash_off;     /* 1: no crash after a fill */
} drummer_state;

typedef struct {
    uint8_t  pad;           /* 0..15 */
    uint8_t  role;          /* DR_* */
    uint8_t  step;          /* 0..15 */
    uint8_t  vel;           /* 1..127 */
    int16_t  tick;          /* DR_TICK_MIN..DR_TICK_MAX, 960 per step */
    uint16_t len;           /* note length in ticks */
    uint8_t  flags;         /* DR_HF_* */
} drummer_hit;

#define DR_HF_FILL      0x01  /* from the fill pool */
#define DR_HF_BORROWED  0x02  /* thickening (exp36): a position this groove's drummer plays, at his median velocity / timing */
#define DR_HF_GHOST     0x04
#define DR_HF_ADDED     0x08  /* crash after a fill */

/* Defaults: everything neutral, Fill every 16 bars, Fill Amount 50, Complex 50, Variation 30,
 * pad map role->pad = -1 (call drummer_kit_roles or set it). */
void drummer_state_init(drummer_state *s, uint32_t seed);
void drummer_freeze(drummer_state *s, uint32_t bar_index, uint16_t clip_bars, int on);
void drummer_reroll(drummer_state *s);

/* Follow (exp36): the firmware passes the other track's 16-step note mask for the bar being generated (0 = no
 * Follow). The kick leans toward it: up to two kicks are added where the source has notes AND this groove's drummer
 * plays kicks there (never a position he never plays), and for each one added the weakest kick off the source's notes
 * (not on step 1) goes. Nothing else changes. */
void drummer_follow_set(drummer_state *s, uint16_t step_mask);

/* exp29: bars between fills (4..256), 0 = Fill Off. */
uint32_t drummer_fill_every(const drummer_state *s);
/* The fill of the played bar with this index (0 = first bar after PLAY): the last bar of every Fill-interval group
 * of played bars, whatever the clip length. 0 none, 1 fill. exp32: no full-bar fills any more. */
int drummer_fill_kind(const drummer_state *s, uint32_t bar_index);
/* exp32: sixteenths a fill replaces at the end of the bar, from Fill Amount: 0 -> 2, 50 -> 4 (one beat), 100 -> 8 (two
 * beats), linear in between, rounded to sixteenths; never more than 8. */
int drummer_fill_len(const drummer_state *s);
/* exp31: what the played bar with this index is made of, apart from the settings: phrase class (0 = the main bar,
 * else the varied phrase position), fill kind, which fill, crash after a fill. Two bars with the same key and the
 * same settings are identical, so a caller need not write a bar again whose key did not change. */
uint32_t drummer_bar_key(const drummer_state *s, uint32_t bar_index);

/* Generate one bar. bar_index counts bars since the clip started playing. exp31: the bar comes from the Drummer's
 * own 8-bar phrase (bar_index % 8), independent of the clip length (clip_bars is only checked to be non-zero), and
 * the same settings give the same phrase every time round; Variation = how many phrase positions play another bar
 * (bars 8 and 4 first). Fills follow drummer_fill_kind; a crash on the one comes only right after a fill bar, and
 * crashes inside groove recordings are dropped.
 * fills: style file to take fills from (NULL = same file; pass a fallback
 * style when f has no fill pool). Returns the number of hits written
 * (sorted by time, at most max), or a negative DR_E_* code. */
int drummer_next_bar(drummer_state *s, const drummer_file *f, const drummer_file *fills,
                     uint32_t bar_index, uint16_t clip_bars,
                     drummer_hit *out, int max);

/* ---- kit detection --------------------------------------------------- */
/* Classify one sample name; returns DR_* role or -1. */
int drummer_name_role(const char *name);
/* Build role->pad map from the 16 pad sample names (NULL entries allowed).
 * Fallbacks: missing toms fold onto the tom pads that exist, ride->closed
 * hat, crash->ride. role_of_pad (may be NULL) receives each pad's role.
 * Returns number of pads recognised. */
int drummer_kit_roles(const char *const names[DR_NPADS], int8_t pad_of_role[DR_NROLES],
                      int8_t role_of_pad[DR_NPADS]);

#ifdef __cplusplus
}
#endif
#endif
