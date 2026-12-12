/* Bento Drummer generator engine. See drummer.h for the rules this file keeps
 * (no static/global mutable data, no libc, no float, deterministic). */
#include "drummer.h"

#define HDR_SIZE    40u
#define GRV_SIZE    40u
#define BAR_HEAD    6u
#define HIT_SIZE    3u
#define NOTE_LEN    240         /* proposal: a quarter step; one-shots ignore it */
#define GHOST_VEL   50          /* played velocity below this on snare/rim = ghost */
#define WIN_MAX     12

/* ---------------------------------------------------------------- bytes */
static uint32_t rd16(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8); }
static uint32_t rd32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
/* 1 if [off, off+len) lies inside the image */
static int in_file(const drummer_file *f, uint32_t off, uint32_t len)
{
    return off <= f->size && len <= f->size - off;
}

/* ------------------------------------------------------------- hashing */
static uint32_t mix(uint32_t x)
{
    x ^= x >> 16; x *= 0x7feb352dU;
    x ^= x >> 15; x *= 0x846ca68bU;
    x ^= x >> 16;
    return x;
}
static uint32_t h4(uint32_t seed, uint32_t a, uint32_t b, uint32_t c)
{
    return mix(mix(mix(mix(seed ^ 0x9e3779b9U) + a) + b) + c);
}

/* -------------------------------------------------------------- parsing */
/* Walk one bar record at *off; checks bounds and hit fields; advances *off. */
static int check_bar(const drummer_file *f, uint32_t *off)
{
    uint32_t o = *off, n, i;
    if (!in_file(f, o, BAR_HEAD)) return DR_E_BAR;
    n = f->base[o + 5];
    if (!in_file(f, o + BAR_HEAD, n * HIT_SIZE)) return DR_E_BAR;
    for (i = 0; i < n; i++) {
        const uint8_t *h = f->base + o + BAR_HEAD + i * HIT_SIZE;
        int8_t micro = (int8_t)h[2];
        if ((h[0] & 15) > DR_RIDE) return DR_E_HIT;
        if (h[1] < 1 || h[1] > 127) return DR_E_HIT;
        if (micro < -12 || micro > 12) return DR_E_HIT;
    }
    *off = o + BAR_HEAD + n * HIT_SIZE;
    return DR_OK;
}

int drummer_parse(drummer_file *out, const void *data, uint32_t size)
{
    drummer_file f;
    const uint8_t *p = (const uint8_t *)data;
    uint32_t g, b, off;
    int r;
    if (!out || !data) return DR_E_ARG;
    out->base = 0; out->size = 0; out->groove_count = 0; out->fill_count = 0; out->fill_off = 0;
    if (size < HDR_SIZE) return DR_E_SIZE;
    if (p[0] != 'B' || p[1] != 'D' || p[2] != 'G' || p[3] != '1') return DR_E_MAGIC;
    if (rd16(p + 4) != 1) return DR_E_VERSION;
    f.base = p; f.size = size;
    f.groove_count = (uint16_t)rd16(p + 32);
    f.fill_count = (uint16_t)rd16(p + 34);
    f.fill_off = rd32(p + 36);
    if (f.groove_count == 0) return DR_E_EMPTY;
    if (!in_file(&f, HDR_SIZE, (uint32_t)f.groove_count * GRV_SIZE)) return DR_E_TABLE;
    for (g = 0; g < f.groove_count; g++) {
        const uint8_t *t = p + HDR_SIZE + g * GRV_SIZE;
        uint32_t bars = rd16(t + 30);
        if (bars == 0) return DR_E_TABLE;
        off = rd32(t + 32);
        for (b = 0; b < bars; b++)
            if ((r = check_bar(&f, &off)) != DR_OK) return r;
    }
    off = f.fill_off;
    if (f.fill_count && !in_file(&f, off, 0)) return DR_E_FILL;
    for (b = 0; b < f.fill_count; b++)
        if (check_bar(&f, &off) != DR_OK) return DR_E_FILL;
    out->base = f.base; out->size = f.size; out->groove_count = f.groove_count;
    out->fill_count = f.fill_count; out->fill_off = f.fill_off;
    return DR_OK;
}

static void copy_name(const uint8_t *src, char out[25])
{
    int i;
    for (i = 0; i < 24 && src[i]; i++) out[i] = (char)src[i];
    for (; i < 25; i++) out[i] = 0;
}

void drummer_style_name(const drummer_file *f, char out[25])
{
    if (!f || !f->base || f->size < HDR_SIZE) { out[0] = 0; return; }
    copy_name(f->base + 8, out);
}

int drummer_groove_info_get(const drummer_file *f, unsigned g, drummer_groove_info *o)
{
    const uint8_t *t;
    if (!f || !f->base || !o || g >= f->groove_count) return DR_E_ARG;
    if (!in_file(f, HDR_SIZE + g * GRV_SIZE, GRV_SIZE)) return DR_E_TABLE;
    t = f->base + HDR_SIZE + g * GRV_SIZE;
    copy_name(t, o->name);
    o->bpm = (uint16_t)rd16(t + 24);
    o->feel = t[26]; o->power_hand = t[27]; o->flags = t[28]; o->drummer = t[29];
    o->bar_count = (uint16_t)rd16(t + 30);
    return DR_OK;
}

/* Offset of bar k (counting from the record at 'first'); 0 on failure.
 * (Offset 0 is the header, never a valid bar.) */
static uint32_t bar_at(const drummer_file *f, uint32_t first, uint32_t k)
{
    uint32_t o = first, i;
    for (i = 0; i < k; i++) {
        if (!in_file(f, o, BAR_HEAD)) return 0;
        o += BAR_HEAD + (uint32_t)f->base[o + 5] * HIT_SIZE;
    }
    if (!in_file(f, o, BAR_HEAD)) return 0;
    if (!in_file(f, o + BAR_HEAD, (uint32_t)f->base[o + 5] * HIT_SIZE)) return 0;
    return o;
}
static uint32_t bar_len(const drummer_file *f, uint32_t o)
{
    return BAR_HEAD + (uint32_t)f->base[o + 5] * HIT_SIZE;
}

/* ---------------------------------------------------------------- state */
void drummer_state_init(drummer_state *s, uint32_t seed)
{
    int i;
    s->groove = 0; s->swing = 50; s->swing_8ths = 0; s->feel = 0; s->humanize = 100;
    s->ghosts = 100; s->hat_open = 0; s->follow = 0;
    s->complex = 50; s->loud = 50; s->fill = 3; s->fill_amt = 50; s->variation = 30; s->half_dbl = 0;
    s->kick_snare = 0; s->hats = 0; s->perc = 0;
    s->seed = seed; s->frozen = 0; s->phrase_len = 16; s->frozen_pass = 0;
    for (i = 0; i < DR_NROLES; i++) s->pad_of_role[i] = -1;
    for (i = 0; i < DR_NPADS; i++) s->protect[i] = 0;
    s->follow_mask = 0;
    s->last_bar = 0; s->last_fill = -1; s->last_fill_start = 16; s->fill_done = 0;
    s->loop_bars = 0; s->dynamics = 50; s->hand_ride = 0; s->cross_stick = 0; s->crash_off = 0;
}

void drummer_freeze(drummer_state *s, uint32_t bar_index, uint16_t clip_bars, int on)
{
    (void)bar_index; (void)clip_bars;   /* exp31: the phrase no longer changes from pass to pass */
    s->frozen = on ? 1 : 0;
}

void drummer_reroll(drummer_state *s) { s->seed = mix(s->seed + 0x6d2b79f5U); }

void drummer_follow_set(drummer_state *s, uint16_t m) { s->follow_mask = m; }

uint32_t drummer_fill_every(const drummer_state *s)
{
    return s && s->fill >= 1 && s->fill <= 7 ? 4u << (s->fill - 1) : 0;
}

/* exp32: a fill at every Fill interval, its length from Fill Amount; no full-bar fills. 0 = no fill, 1 = fill. */
int drummer_fill_kind(const drummer_state *s, uint32_t bar_index)
{
    uint32_t n = drummer_fill_every(s);
    /* exp36: in a looping clip of loop_bars bars a fill every min(interval, clip) bars, so the clip's last bar always
       gets one (the clip is written once and then stays as it is) */
    if (n && s->loop_bars && n > s->loop_bars) n = s->loop_bars;
    return n && !((bar_index + 1) % n);
}
/* exp36: the bar played before this one (a looping clip: bar 1 follows its last bar); -1 = none */
static int32_t prev_bar(const drummer_state *s, uint32_t bar_index)
{
    if (s->loop_bars) return (int32_t)((bar_index + s->loop_bars - 1) % s->loop_bars);
    return bar_index ? (int32_t)bar_index - 1 : -1;
}

int drummer_fill_len(const drummer_state *s)
{
    int a = s->fill_amt > 100 ? 100 : s->fill_amt;
    return a <= 50 ? 2 + (a * 2 + 25) / 50 : 4 + ((a - 50) * 4 + 25) / 50;
}

/* exp31: the Drummer's own 8-bar phrase. Which phrase positions play another bar than the first grows with
 * Variation: bars 8, 4, 6, 2, 7, 3, 5 in that order (0 = every bar the same). A position that does not vary has
 * class 0, a varied one its phrase position; everything random in a bar is seeded by the class, so the same
 * settings always give the same phrase. */
static const uint8_t phrase_rank[DR_PHRASE] = { 255, 3, 5, 1, 6, 2, 4, 0 };
static uint32_t bar_class(const drummer_state *s, uint32_t bar_index)
{
    uint32_t pp = bar_index % DR_PHRASE, nvar = ((uint32_t)(s->variation > 100 ? 100 : s->variation) * 7 + 50) / 100;
    return phrase_rank[pp] < nvar ? pp : 0;
}

uint32_t drummer_bar_key(const drummer_state *s, uint32_t bar_index)
{
    uint32_t n, kind, k = 0;
    int32_t pb;
    if (!s) return 0;
    n = drummer_fill_every(s);
    if (n && s->loop_bars && n > s->loop_bars) n = s->loop_bars;
    kind = (uint32_t)drummer_fill_kind(s, bar_index);
    if (kind) k = ((bar_index + 1) / n) & 3;
    pb = prev_bar(s, bar_index);
    return bar_class(s, bar_index) | kind << 3 | k << 5 |
           (uint32_t)(!s->crash_off && pb >= 0 && drummer_fill_kind(s, (uint32_t)pb)) << 7;
}

/* -------------------------------------------------------------- helpers */
static int group_of(int role)
{
    switch (role) {
    case DR_KICK: case DR_SNARE: return 0;
    case DR_CH: case DR_OH: case DR_RIDE: return 1;
    case DR_RIM: case DR_TOM_LO: case DR_TOM_MID: case DR_TOM_HI: case DR_PERC: return 2;
    default: return -1;
    }
}
static int iabs(int x) { return x < 0 ? -x : x; }
static int clampi(int x, int lo, int hi) { return x < lo ? lo : x > hi ? hi : x; }

static void put(drummer_hit *h, int role, int step, int vel, int tick, int flags)
{
    h->pad = 0; h->role = (uint8_t)role; h->step = (uint8_t)step; h->vel = (uint8_t)vel;
    h->tick = (int16_t)tick; h->len = NOTE_LEN; h->flags = (uint8_t)flags;
}

/* Append the hits of bar record o with step >= from. Returns new count. */
static int load_bar(const drummer_file *f, uint32_t o, drummer_hit *out, int n, int max,
                    int from, int flags)
{
    uint32_t i, cnt = f->base[o + 5];
    for (i = 0; i < cnt && n < max; i++) {
        const uint8_t *h = f->base + o + BAR_HEAD + i * HIT_SIZE;
        int step = h[0] >> 4;
        if (step < from) continue;
        put(&out[n++], h[0] & 15, step, h[1], (int8_t)h[2] * DR_TICKS_MICRO, flags);
    }
    return n;
}

/* field-wise copy: a struct assignment would make the compiler call memcpy */
static void cp(drummer_hit *d, const drummer_hit *s)
{
    d->pad = s->pad; d->role = s->role; d->step = s->step; d->vel = s->vel;
    d->tick = s->tick; d->len = s->len; d->flags = s->flags;
}

static void remove_at(drummer_hit *out, int *n, int i)
{
    int j;
    for (j = i; j + 1 < *n; j++) cp(&out[j], &out[j + 1]);
    (*n)--;
}

static int find_hit(const drummer_hit *out, int n, int role, int step)
{
    int i;
    for (i = 0; i < n; i++) if (out[i].role == role && out[i].step == step) return i;
    return -1;
}

/* Thinning: drop the k weakest hits of group g (ties: later step goes first). */
static void thin(drummer_hit *out, int *n, int g, int amount)
{
    int i, cnt = 0, k;
    for (i = 0; i < *n; i++) if (group_of(out[i].role) == g) cnt++;
    k = (cnt * amount + 4) / 5;
    while (k-- > 0) {
        int w = -1;
        for (i = 0; i < *n; i++) {
            if (group_of(out[i].role) != g) continue;
            if (w < 0 || out[i].vel < out[w].vel ||
                (out[i].vel == out[w].vel && (out[i].step > out[w].step ||
                 (out[i].step == out[w].step && out[i].role > out[w].role)))) w = i;
        }
        if (w < 0) break;
        remove_at(out, n, w);
    }
}

/* exp36 (29 Nov 2026: "+" must add what this drummer plays, not borrow from the neighbouring bars): over every
 * bar of the groove (the whole recording), how often the drummer plays role r on each sixteenth. */
static void role_counts(const drummer_file *f, uint32_t first, uint32_t bars, int role, uint8_t cnt[16])
{
    uint32_t o = first, b, x;
    for (x = 0; x < 16; x++) cnt[x] = 0;
    for (b = 0; b < bars; b++) {
        uint32_t hc, seen = 0;
        if (!in_file(f, o, BAR_HEAD)) return;
        hc = f->base[o + 5];
        if (!in_file(f, o + BAR_HEAD, hc * HIT_SIZE)) return;
        for (x = 0; x < hc; x++) {
            const uint8_t *h = f->base + o + BAR_HEAD + x * HIT_SIZE;
            if ((h[0] & 15) == role) seen |= 1u << (h[0] >> 4);
        }
        for (x = 0; x < 16; x++) if ((seen >> x & 1) && cnt[x] < 255) cnt[x]++;
        o += bar_len(f, o);
    }
}
/* the drummer's typical velocity and timing of role r on step st: the medians over every bar that has it */
static void role_median(const drummer_file *f, uint32_t first, uint32_t bars, int role, int st, int *vel, int *micro)
{
    uint8_t v[64];
    int8_t m[64];
    uint32_t o = first, b, x;
    int n = 0, i, j;
    for (b = 0; b < bars && n < 64; b++) {
        uint32_t hc;
        if (!in_file(f, o, BAR_HEAD)) break;
        hc = f->base[o + 5];
        if (!in_file(f, o + BAR_HEAD, hc * HIT_SIZE)) break;
        for (x = 0; x < hc; x++) {
            const uint8_t *h = f->base + o + BAR_HEAD + x * HIT_SIZE;
            if ((h[0] & 15) == role && (h[0] >> 4) == st) { v[n] = h[1]; m[n] = (int8_t)h[2]; n++; break; }
        }
        o += bar_len(f, o);
    }
    *vel = 90; *micro = 0;
    if (!n) return;
    for (i = 1; i < n; i++) {                   /* two small insertion sorts */
        uint8_t a = v[i]; int8_t c = m[i];
        for (j = i; j > 0 && v[j - 1] > a; j--) v[j] = v[j - 1];
        v[j] = a;
        for (j = i; j > 0 && m[j - 1] > c; j--) m[j] = m[j - 1];
        m[j] = c;
    }
    *vel = v[n / 2]; *micro = m[n / 2];
}
/* exp36 safety rules for an added hit: never within half a step of a hit of the same drum (no flams), never a kick on a
 * step that has a (non-ghost) snare backbeat */
static int may_add(const drummer_hit *out, int n, int role, int st, int tick)
{
    int i;
    for (i = 0; i < n; i++) {
        int d;
        if (out[i].role == DR_SNARE && role == DR_KICK && out[i].step == st && out[i].vel >= GHOST_VEL) return 0;
        if (out[i].role != role) continue;
        d = ((int)out[i].step - st) * DR_TICKS_STEP + out[i].tick - tick;
        if (d > -DR_TICKS_STEP / 2 && d < DR_TICKS_STEP / 2) return 0;
    }
    return 1;
}
/* Thickening (exp36): +n adds ceil(count * n / 5) hits to group g (n when the group has none): the positions this groove's
 * drummer plays most often over the whole recording that this bar lacks (his syncopations come first - a position he
 * plays in more bars wins; ties: the earlier step), each at his median velocity and timing there. Never a position he
 * never plays (so there may be fewer), never a flam, never a kick on the snare backbeat. mask (Follow): only steps in
 * the mask, 0 = any; g < 0: role -g - 1 only. Returns the number added. */
static int thicken(const drummer_file *f, uint32_t first, uint32_t bars, drummer_hit *out, int *n, int max,
                   int g, int k, uint16_t mask)
{
    uint8_t cnt[DR_NROLES][16];
    int r, added = 0;
    for (r = 0; r < DR_NROLES; r++) {
        if (g >= 0 ? group_of(r) == g && r != DR_CRASH : r == -g - 1) role_counts(f, first, bars, r, cnt[r]);
        else { int x; for (x = 0; x < 16; x++) cnt[r][x] = 0; }
    }
    while (k > 0 && *n < max) {
        int br = -1, bs = 0, bc = 0, vel, micro, st;
        for (r = 0; r < DR_NROLES; r++)
            for (st = 0; st < 16; st++)
                if (cnt[r][st] > bc && (!mask || (mask >> st & 1)) && find_hit(out, *n, r, st) < 0) {
                    bc = cnt[r][st]; br = r; bs = st;
                }
        if (br < 0) break;
        cnt[br][bs] = 0;
        role_median(f, first, bars, br, bs, &vel, &micro);
        if (!may_add(out, *n, br, bs, micro * DR_TICKS_MICRO)) continue;
        put(&out[(*n)++], br, bs, vel, micro * DR_TICKS_MICRO, DR_HF_BORROWED);
        k--; added++;
    }
    return added;
}

/* Pick the groove bar of a phrase class (exp31): class 0 = the bar that fits Complex / Loud best; a varied phrase
 * position takes another of the K best bars, always the same one for the same settings. */
static uint32_t pick_bar(const drummer_state *s, const drummer_file *f, uint32_t first, uint32_t bars,
                         uint32_t cls, uint32_t *index)
{
    uint16_t widx[WIN_MAX];
    uint16_t wsc[WIN_MAX];
    uint32_t o = first, b, minl = 255, maxl = 0, K, tc, tl, pick, lw = (uint32_t)iabs((int)(s->loud > 100 ? 100 : s->loud) - 50);
    int wn = 0, i;
    for (b = 0; b < bars; b++) {
        if (!in_file(f, o, BAR_HEAD)) return 0;
        if (f->base[o + 1] < minl) minl = f->base[o + 1];
        if (f->base[o + 1] > maxl) maxl = f->base[o + 1];
        o += bar_len(f, o);
    }
    K = 2 + (uint32_t)(s->variation > 100 ? 100 : s->variation) * (WIN_MAX - 2) / 100;
    if (K > bars) K = bars;
    tc = (uint32_t)(s->complex > 100 ? 100 : s->complex) * 255 / 100;
    tl = (uint32_t)(s->loud > 100 ? 100 : s->loud) * 255 / 100;
    o = first;
    for (b = 0; b < bars; b++) {
        uint32_t ln = maxl > minl ? (f->base[o + 1] - minl) * 255 / (maxl - minl) : tl;
        /* v4: Complex decides; Loud only pulls once it is moved from 50 (at 50 it used to drag every pick toward the
           middle loudness, which fought the complexity rank) */
        uint32_t sc = 4 * (uint32_t)iabs((int)f->base[o] - (int)tc) + (uint32_t)iabs((int)ln - (int)tl) * lw / 50;
        /* insert into the K best, best first (stable: earlier bar wins ties) */
        if (wn < (int)K || sc < wsc[wn - 1]) {
            if (wn < (int)K) wn++;
            for (i = wn - 1; i > 0 && wsc[i - 1] > sc; i--) { wsc[i] = wsc[i - 1]; widx[i] = widx[i - 1]; }
            wsc[i] = (uint16_t)sc; widx[i] = (uint16_t)b;
        }
        o += bar_len(f, o);
    }
    /* v4: a varied phrase position takes its own bar of the window: the varied positions step through widx[1..wn-1] with a
       seeded stride coprime to wn-1, so no two positions share a bar while the window has enough bars (Variation 100 =
       eight different bars, all within the K bars nearest the Complex target = same groove, same complexity region) */
    if (cls && wn > 1) {
        uint32_t m = (uint32_t)(wn - 1), stp = 1 + h4(s->seed, 0, 7, 0) % m, a, c2, t2;
        for (;; stp = stp % m + 1) {            /* gcd(stp, m) == 1 */
            for (a = stp, c2 = m; c2; ) { t2 = a % c2; a = c2; c2 = t2; }
            if (a == 1) break;
        }
        pick = widx[1 + ((uint32_t)phrase_rank[cls] * stp + h4(s->seed, 0, 8, 0)) % m];   /* phrase_rank < nvar <= m: distinct */
    } else pick = widx[0];
    *index = pick;
    return bar_at(f, first, pick);
}

/* Choose a fill bar: one of the groove drummer's own fill recordings when there are any, else any; seeded by the
 * fill's number in a cycle of four (exp31: the same fills come round again). Returns offset, 0 = none. */
static uint32_t pick_fill(const drummer_state *s, const drummer_file *ff, int drummer, uint32_t number,
                          int from, int16_t *index)
{
    uint32_t o, b, best = 0, bestsc = 0xffffffffU, x;
    int same = 0, need;
    for (b = 0, o = ff->fill_off; b < ff->fill_count; b++) {
        if (!in_file(ff, o, BAR_HEAD)) return 0;
        if (ff->base[o + 4] == drummer) { same = 1; break; }
        o += bar_len(ff, o);
    }
    /* exp31/32: the fill is the tail of the recording (from step `from`), so a recording with (nearly) nothing in that
       tail is passed over; if no recording has three hits there, any one will do */
    for (need = 3; need >= 0 && !best; need -= 3) {
        for (b = 0, o = ff->fill_off; b < ff->fill_count; b++) {
            uint32_t hc, sc;
            int tail = 0;
            if (!in_file(ff, o, BAR_HEAD)) return 0;
            hc = ff->base[o + 5];
            if (!in_file(ff, o + BAR_HEAD, hc * HIT_SIZE)) return 0;
            for (x = 0; x < hc; x++) if ((ff->base[o + BAR_HEAD + x * HIT_SIZE] >> 4) >= from) tail++;
            if (hc && tail >= need && (!same || ff->base[o + 4] == drummer)) {
                sc = h4(s->seed, number, 0x51, 0x1000 + b);
                if (sc < bestsc) { bestsc = sc; best = o; *index = (int16_t)b; }
            }
            o += bar_len(ff, o);
        }
    }
    return best;
}

/* --------------------------------------------------------- the generator */
int drummer_next_bar(drummer_state *s, const drummer_file *f, const drummer_file *ff,
                     uint32_t bar_index, uint16_t clip_bars, drummer_hit *out, int max)
{
    const uint8_t *t;
    uint32_t first, bars, cls, bi = 0, o, fb, fk;
    int32_t pb;
    int n = 0, i, j, kind, from = 16, gain, drum, power;
    const int8_t dens[3] = { s->kick_snare, s->hats, s->perc };

    if (!s || !f || !f->base || !out || max <= 0 || clip_bars == 0) return DR_E_ARG;
    if (s->groove >= f->groove_count) return DR_E_ARG;
    if (!ff || !ff->base) ff = f;
    if (!in_file(f, HDR_SIZE + (uint32_t)s->groove * GRV_SIZE, GRV_SIZE)) return DR_E_TABLE;
    t = f->base + HDR_SIZE + (uint32_t)s->groove * GRV_SIZE;
    bars = rd16(t + 30); first = rd32(t + 32); drum = t[29]; power = t[27];
    if (!bars) return DR_E_TABLE;
    cls = bar_class(s, bar_index);
    s->last_fill = -1; s->last_fill_start = 16;

    /* 1. groove bar of this phrase position (exp31: the Drummer's own 8-bar phrase, whatever the clip length) */
    o = pick_bar(s, f, first, bars, cls, &bi);
    if (!o) return DR_E_BAR;
    s->last_bar = (uint16_t)bi;
    n = load_bar(f, o, out, 0, max, 0, 0);
    /* exp31: crashes recorded inside a groove go (a crash-riding groove keeps them as its ride) */
    for (i = 0; i < n; ) {
        if (out[i].role != DR_CRASH) { i++; continue; }
        if (power == 3 && find_hit(out, n, DR_RIDE, out[i].step) < 0) { out[i].role = DR_RIDE; i++; }
        else remove_at(out, &n, i);
    }

    /* 2. density per role group (thin weakest / add the drummer's own most played positions, exp36) */
    /* v4: Complex no longer thins/thickens here. The v4 library carries the range itself (every groove holds simple
       -> busy bars, derived from its own bars, in even steps), so Complex = which bar is picked. The hack made
       Complex 0 strip 40 % of every group, which destroyed soft grooves (2 hits a bar). Kick/Snare, Hats, Perc stay. */
    for (j = 0; j < 3; j++) {
        int d = clampi(dens[j], -4, 4);
        if (d < 0) thin(out, &n, j, -d);
        else if (d > 0) {
            int i2, cnt = 0;
            for (i2 = 0; i2 < n; i2++) if (group_of(out[i2].role) == j) cnt++;
            thicken(f, first, bars, out, &n, max, j, cnt ? (cnt * d + 4) / 5 : d, 0);
        }
    }
    /* Follow (exp36): the kick leans toward the source track's notes, inside the drummer's own kick positions */
    if (s->follow_mask) {
        int a = thicken(f, first, bars, out, &n, max, -1 - DR_KICK, 2, s->follow_mask);
        while (a-- > 0) {
            int w = -1;
            for (i = 0; i < n; i++)
                if (out[i].role == DR_KICK && out[i].step && !(s->follow_mask >> out[i].step & 1) &&
                    !(out[i].flags & DR_HF_BORROWED) && (w < 0 || out[i].vel < out[w].vel)) w = i;
            if (w < 0) break;
            remove_at(out, &n, w);
        }
    }

    /* 3. half / double time reading */
    if (s->half_dbl < 0) {
        for (i = 0; i < n; ) {
            if (out[i].step >= 8) { remove_at(out, &n, i); continue; }
            out[i].step = (uint8_t)(out[i].step * 2); out[i].tick = (int16_t)(out[i].tick * 2); i++;
        }
    } else if (s->half_dbl > 0) {
        int m = n;
        for (i = 0; i < m; ) {
            if (out[i].step & 1) { remove_at(out, &n, i); m--; continue; }
            out[i].step = (uint8_t)(out[i].step / 2); out[i].tick = (int16_t)(out[i].tick / 2);
            if (n < max) { cp(&out[n], &out[i]); out[n].step = (uint8_t)(out[i].step + 8); n++; }
            i++;
        }
    }

    /* 4. exp32: every N played bars the last Fill Amount sixteenths (2..8) of the bar are the tail of a fill
     *    recording; a crash on the one only in the bar right after a fill */
    fb = bar_index;
    kind = drummer_fill_kind(s, fb);
    if (kind && ff->fill_count) {
        int16_t fi = -1;
        uint32_t fo;
        fk = ((fb + 1) / drummer_fill_every(s)) & 3;
        from = 16 - drummer_fill_len(s);
        fo = pick_fill(s, ff, drum, fk, from, &fi);
        if (fo) {
            for (i = 0; i < n; ) { if (out[i].step >= from) remove_at(out, &n, i); else i++; }
            j = n;
            n = load_bar(ff, fo, out, n, max, from, DR_HF_FILL);
            for (i = j; i < n; ) { if (out[i].role == DR_CRASH && out[i].step < 12) remove_at(out, &n, i); else i++; }
            s->last_fill = fi; s->last_fill_start = (uint8_t)from;
            s->fill_done = fb + 1;
        }
    }
    pb = prev_bar(s, fb);
    if (!s->crash_off && pb >= 0 && drummer_fill_kind(s, (uint32_t)pb) && ff->fill_count && find_hit(out, n, DR_CRASH, 0) < 0 && n < max)
        put(&out[n++], DR_CRASH, 0, 110, 0, DR_HF_ADDED);

    /* 5. ghosts, hat open, loudness */
    gain = 192 + (s->loud > 100 ? 100 : s->loud) * 128 / 100;   /* 0.75 .. 1.25, 50 = 1.0 */
    for (i = 0; i < n; ) {
        drummer_hit *h = &out[i];
        int v = h->vel;
        if ((h->role == DR_SNARE || h->role == DR_RIM) && v < GHOST_VEL) {
            if (!s->ghosts) { remove_at(out, &n, i); continue; }
            v = v * (s->ghosts > 100 ? 100 : s->ghosts) / 100;   /* exp34: 0..100 %, 100 = as played */
            h->flags |= DR_HF_GHOST;
        }
        if (s->hat_open && (h->role == DR_CH || h->role == DR_OH)) {
            int p = iabs(s->hat_open);
            uint32_t r = h4(s->seed, cls, kind, 0x2000 + h->step) % 300;
            if ((h->step & 3) == 2) p *= 3;               /* offbeat 8ths change first */
            if ((int)r < p) {
                if (s->hat_open > 0 && h->role == DR_CH) h->role = DR_OH;
                else if (s->hat_open < 0 && h->role == DR_OH) h->role = DR_CH;
            }
        }
        /* exp36 switches: Cross Stick (the snare backbeats on the rim), Hand = Ride (the closed-hat part on the ride) */
        if (s->cross_stick && h->role == DR_SNARE && !(h->flags & (DR_HF_FILL | DR_HF_GHOST)) &&
            (s->half_dbl < 0 ? h->step == 8 : (h->step & 7) == 4)) h->role = DR_RIM;
        if (s->hand_ride && h->role == DR_CH) h->role = DR_RIDE;
        h->vel = (uint8_t)clampi(v * gain / 256, 1, 127);
        i++;
    }
    /* exp36 Dynamics: the spread between loud and soft hits around the bar's mean (50 = as played) */
    if (n && s->dynamics != 50) {
        int sum = 0, mean, dy = s->dynamics > 100 ? 100 : s->dynamics;
        for (i = 0; i < n; i++) sum += out[i].vel;
        mean = sum / n;
        for (i = 0; i < n; i++) out[i].vel = (uint8_t)clampi(mean + ((int)out[i].vel - mean) * dy / 50, 1, 127);
    }

    /* 6. timing: swing, feel, humanize; keep tick inside the step window */
    for (i = 0; i < n; i++) {
        drummer_hit *h = &out[i];
        /* Humanize (exp34, owner): 0 = on the grid, 100 = exactly as recorded - never more (exp28..33 went up to 200 =
           recorded drift doubled plus random wobble, far off the grid); a larger stored value counts as 100 */
        int hz = s->humanize > 100 ? 100 : s->humanize;
        int tk = h->tick * hz / 100, st = h->step;
        int sw = clampi(s->swing, 50, 75) - 50;
        if (sw) {
            if (s->swing_8ths) { if ((st & 3) == 2) tk += sw * 2 * DR_TICKS_STEP / 50; }
            else if (st & 1) tk += sw * DR_TICKS_STEP / 50;
        }
        tk += clampi(s->feel, -240, 240);
        while (tk > DR_TICK_MAX && st < 15) { tk -= DR_TICKS_STEP; st++; }
        while (tk < DR_TICK_MIN && st > 0) { tk += DR_TICKS_STEP; st--; }
        h->tick = (int16_t)clampi(tk, DR_TICK_MIN, DR_TICK_MAX);
        h->step = (uint8_t)st;
    }

    /* 7. pads: drop unmapped roles and protected steps, one hit per pad+step */
    for (i = 0; i < n; ) {
        int pad = out[i].role < DR_NROLES ? s->pad_of_role[out[i].role] : -1;
        if (pad < 0 || pad >= DR_NPADS || (s->protect[pad] >> out[i].step) & 1) { remove_at(out, &n, i); continue; }
        out[i].pad = (uint8_t)pad;
        for (j = 0; j < i; j++) if (out[j].pad == pad && out[j].step == out[i].step) break;
        if (j < i) {
            if (out[i].vel > out[j].vel) cp(&out[j], &out[i]);
            remove_at(out, &n, i);
            continue;
        }
        i++;
    }

    /* 8. time order */
    for (i = 1; i < n; i++) {
        drummer_hit x;
        int32_t tx;
        cp(&x, &out[i]);
        tx = (int32_t)x.step * DR_TICKS_STEP + x.tick;
        for (j = i; j > 0; j--) {
            int32_t tj = (int32_t)out[j - 1].step * DR_TICKS_STEP + out[j - 1].tick;
            if (tj < tx || (tj == tx && out[j - 1].pad <= x.pad)) break;
            cp(&out[j], &out[j - 1]);
        }
        cp(&out[j], &x);
    }
    return n;
}

/* ------------------------------------------------------- kit detection */
static int lc(int c) { return (c >= 'A' && c <= 'Z') ? c + 32 : c; }
static int isalpha_(int c) { c = lc(c); return c >= 'a' && c <= 'z'; }

/* word lists are single comma-separated strings: no pointer tables, so the
 * code stays position independent when copied into a firmware cave */
static int word_eq(const char *s, int i, const char *w, int wl, int whole)
{
    int j;
    for (j = 0; j < wl; j++) if (!s[i + j] || lc(s[i + j]) != w[j]) return 0;
    return !whole || !isalpha_(s[i + wl]);
}
static int any_word(const char *s, const char *list, int as_token)
{
    while (*list) {
        int wl = 0, i;
        while (list[wl] && list[wl] != ',') wl++;
        for (i = 0; s[i]; i++) {
            if (as_token && (!isalpha_(s[i]) || (i > 0 && isalpha_(s[i - 1])))) continue;
            if (word_eq(s, i, list, wl, as_token)) return 1;
        }
        list += wl;
        if (*list == ',') list++;
    }
    return 0;
}
#define any_tok(n, l) any_word(n, l, 1)
#define any_has(n, l) any_word(n, l, 0)

int drummer_name_role(const char *n)
{
    if (!n || !n[0]) return -1;
    if (any_tok(n, "oh,ohh,ohat,hho,op") || any_has(n, "open")) return DR_OH;
    if (any_has(n, "ride") || any_tok(n, "rd,rc")) return DR_RIDE;
    if (any_has(n, "crash,cymbal,splash,china") || any_tok(n, "cy,cr,cym")) return DR_CRASH;
    if (any_has(n, "tom") || any_tok(n, "mt")) {
        if (any_has(n, "floor,ftom,lotom,lowtom") || any_tok(n, "lt,ft,lo,low")) return DR_TOM_LO;
        if (any_has(n, "hitom,hightom") || any_tok(n, "ht,hi,high")) return DR_TOM_HI;
        return DR_TOM_MID;          /* mid, rack, RTom or unnamed */
    }
    if (any_tok(n, "lt,ft")) return DR_TOM_LO;
    if (any_tok(n, "ht")) return DR_TOM_HI;
    /* exp34 (1010 Bento Kit "TambHat" = a tambourine): CH / CHH / Closed are the closed hat; a name that merely
       contains "hat" is one only when it is not a tambourine */
    if (any_tok(n, "ch,chh,hh,hat,hats,chat,hhc,cl") || any_has(n, "hihat,hi_hat,hi-hat,closed")) return DR_CH;
    if (any_has(n, "hat") && !any_has(n, "tamb")) return DR_CH;
    if (any_has(n, "rim,stick") || any_tok(n, "rs,ss")) return DR_RIM;
    if (any_has(n, "kick,bassdrum,bass drum,bass_drum") || any_tok(n, "bd,kd,bass,kik")) return DR_KICK;
    if (any_has(n, "snare") || any_tok(n, "sd,sn,snr")) return DR_SNARE;
    if (any_has(n, "clap,snap,shak,cowbell,bell,tamb,perc,conga,bongo,clave,block,cabasa,guiro,maraca,agogo,timbal,triangle,click") || any_tok(n, "cp,cb,sh,shk,tb,cg")) return DR_PERC;
    return -1;
}

/* exp34 (with numbered samples the Drummer took "Kick 2" / "Snare 2" instead of "Kick 1" / "Snare 1"; 1010
   Bento Kit: Kick_02 on pad 1, Kick_01 on pad 9): the number in a sample name is its LAST run of digits ("01 Kick_02" ->
   2, "Kick_1_LoFi" -> 1); a name without a number counts as 1. Among several pads of one role the lowest number wins,
   then the lowest pad. Capped so a long digit run cannot overflow. */
static int name_number(const char *n)
{
    int v = 1, cur = 0, in = 0;
    for (; n && *n; n++) {
        if (*n >= '0' && *n <= '9') { if (!in) cur = 0; in = 1; if (cur < 100000) cur = cur * 10 + (*n - '0'); }
        else if (in) { in = 0; v = cur; }
    }
    return in ? cur : v;
}

int drummer_kit_roles(const char *const names[DR_NPADS], int8_t por[DR_NROLES], int8_t rop[DR_NPADS])
{
    int p, r, found = 0, toms[DR_NPADS], nt = 0, generic = 1, rank[DR_NROLES];
    for (r = 0; r < DR_NROLES; r++) { por[r] = -1; rank[r] = 0; }
    for (p = 0; p < DR_NPADS; p++) {
        r = names ? drummer_name_role(names[p]) : -1;
        if (rop) rop[p] = (int8_t)r;
        if (r < 0) continue;
        found++;
        if (r >= DR_TOM_LO && r <= DR_TOM_HI) { toms[nt++] = p; if (r != DR_TOM_MID) generic = 0; }
        { int k = name_number(names[p]); if (por[r] < 0 || k < rank[r]) { por[r] = (int8_t)p; rank[r] = k; } }
    }
    /* unnamed toms only ("Tom 1", "Tom 2"): pad order low -> high (proposal) */
    if (nt >= 2 && generic) {
        por[DR_TOM_LO] = (int8_t)toms[0];
        por[DR_TOM_HI] = (int8_t)toms[nt - 1];
        por[DR_TOM_MID] = (int8_t)toms[nt >= 3 ? 1 : nt - 1];
    }
    /* fold missing toms onto the tom pads that exist */
    if (por[DR_TOM_MID] < 0) por[DR_TOM_MID] = por[DR_TOM_HI] >= 0 ? por[DR_TOM_HI] : por[DR_TOM_LO];
    if (por[DR_TOM_LO] < 0) por[DR_TOM_LO] = por[DR_TOM_MID];
    if (por[DR_TOM_HI] < 0) por[DR_TOM_HI] = por[DR_TOM_MID];
    /* cymbal fallbacks (proposal): crash -> ride, ride -> closed hat, open -> closed */
    if (por[DR_CRASH] < 0) por[DR_CRASH] = por[DR_RIDE];
    if (por[DR_RIDE] < 0) por[DR_RIDE] = por[DR_CH];
    if (por[DR_OH] < 0) por[DR_OH] = por[DR_CH];
    return found;
}
