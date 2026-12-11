/* Offline tests for the Drummer engine.
 *   cc -std=c99 -O1 -g -fsanitize=address,undefined test_engine.c drummer.c -o test_engine
 *   ./test_engine SD_DIR          (SD_DIR holds 01_Rock.bdg ... 13_Dance.bdg) */
#include "drummer.h"
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails = 0, checks = 0;
#define CHECK(c, ...) do { checks++; if (!(c)) { if (fails++ < 30) { printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } } while (0)

typedef struct { char name[256]; uint8_t *buf; uint32_t size; drummer_file f; } style_t;
static style_t st[32];
static int nst = 0, funk = -1;

static uint8_t *load(const char *p, uint32_t *size)
{
    FILE *fp = fopen(p, "rb"); long n; uint8_t *b;
    if (!fp) return 0;
    fseek(fp, 0, SEEK_END); n = ftell(fp); fseek(fp, 0, SEEK_SET);
    b = malloc((size_t)n ? (size_t)n : 1);
    if (fread(b, 1, (size_t)n, fp) != (size_t)n) { fclose(fp); free(b); return 0; }
    fclose(fp); *size = (uint32_t)n; return b;
}

/* raw access for checks (independent of the engine) */
static uint32_t r32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static const uint8_t *raw_bar(const style_t *s, int g, int k)
{
    const uint8_t *t = s->buf + 40 + 40 * g;
    uint32_t o = r32(t + 32);
    while (k--) o += 6 + 3 * s->buf[o + 5];
    return s->buf + o;
}

static void ident_map(drummer_state *s) { int r; for (r = 0; r < DR_NROLES; r++) s->pad_of_role[r] = (int8_t)r; }

typedef struct { const char *name; int cx, ld, fl, var, hd, ks, ht, pc, gh, ho, sw, s8, fe, hu, fa; } cfg_t;
static const cfg_t cfgs[] = {
    { "neutral",  50, 50,  3, 30,  0,  0,  0,  0, 100,    0, 50, 0,    0, 100, 50 },
    { "minimal",   0,  0,  0,  0,  0, -4, -4, -4,   0,    0, 50, 0,    0,   0,   0 },
    { "busy",    100,100,  1,100,  0,  4,  4,  4, 200,  100, 75, 0,  240, 200, 100 },
    { "half",     30, 40,  2, 60, -1,  2, -2,  1,  60,  -60, 60, 1, -240,  50, 25 },
    { "double",   70, 60,  4, 10,  1, -1,  1, -1, 150,   40, 66, 0,  100, 150, 75 },
    { "fillmax",  50, 50,  1, 50,  0,  0,  0,  0, 100,    0, 50, 0,    0, 100, 100 },
};

static void apply(drummer_state *s, const cfg_t *c)
{
    s->complex = c->cx; s->loud = c->ld; s->fill = c->fl; s->variation = c->var; s->half_dbl = c->hd;
    s->kick_snare = c->ks; s->hats = c->ht; s->perc = c->pc; s->ghosts = c->gh; s->hat_open = c->ho;
    s->swing = c->sw; s->swing_8ths = c->s8; s->feel = c->fe; s->humanize = c->hu; s->fill_amt = (uint8_t)c->fa;
}

static const drummer_file *fills_for(int i)
{
    return st[i].f.fill_count ? &st[i].f : (funk >= 0 ? &st[funk].f : 0);
}

static void check_bar_sane(const drummer_hit *h, int n, int max, const char *ctx)
{
    int i;
    CHECK(n >= 0 && n <= max, "%s: n=%d", ctx, n);
    for (i = 0; i < n; i++) {
        CHECK(h[i].step <= 15, "%s: step %d", ctx, h[i].step);
        CHECK(h[i].vel >= 1 && h[i].vel <= 127, "%s: vel %d", ctx, h[i].vel);
        CHECK(h[i].tick >= DR_TICK_MIN && h[i].tick <= DR_TICK_MAX, "%s: tick %d", ctx, h[i].tick);
        CHECK(h[i].pad < DR_NPADS && h[i].role < DR_NROLES, "%s: pad/role", ctx);
        if (i) CHECK(h[i - 1].step * 960 + h[i - 1].tick <= h[i].step * 960 + h[i].tick, "%s: order", ctx);
    }
}

static int same(const drummer_hit *a, int na, const drummer_hit *b, int nb)
{
    int i;
    if (na != nb) return 0;
    for (i = 0; i < na; i++)
        if (a[i].pad != b[i].pad || a[i].role != b[i].role || a[i].step != b[i].step || a[i].vel != b[i].vel ||
            a[i].tick != b[i].tick || a[i].len != b[i].len || a[i].flags != b[i].flags) return 0;
    return 1;
}

static void test_library(void)
{
    drummer_hit h[128], h2[128];
    int i, g, c, b, n, n2, total_bars = 0;
    for (i = 0; i < nst; i++) {
        for (g = 0; g < st[i].f.groove_count; g++) {
            for (c = 0; c < (int)(sizeof cfgs / sizeof cfgs[0]); c++) {
                static const int clips[3] = { 64, 8, 24 };
                int k;
                for (k = 0; k < 3; k++) {
                    int clip = clips[k];
                    drummer_state s, s2;
                    char ctx[160];
                    drummer_state_init(&s, 1234u + (uint32_t)g * 7u + (uint32_t)c); ident_map(&s);
                    s.groove = (uint8_t)g; apply(&s, &cfgs[c]);
                    for (b = 0; b < 64; b++) {
                        int kind = drummer_fill_kind(&s, (uint32_t)b);
                        uint32_t done = s.fill_done;
                        snprintf(ctx, sizeof ctx, "%s g%d %s clip%d bar%d", st[i].name, g, cfgs[c].name, clip, b);
                        n = drummer_next_bar(&s, &st[i].f, fills_for(i), (uint32_t)b, (uint16_t)clip, h, 128);
                        check_bar_sane(h, n, 128, ctx);
                        total_bars++;
                        /* exp29: fills every N PLAYED bars (any clip length). exp32: never a full bar - the last Fill Amount
                           sixteenths (2..8) of the bar, no fill hit before them; a crash only right after a fill bar, and
                           no crash from a groove recording anywhere else */
                        {
                            int every = cfgs[c].fl > 0 ? 4 << (cfgs[c].fl - 1) : 0, k2, crash = 0;
                            int want = every && (b + 1) % every == 0, len = drummer_fill_len(&s);
                            int after = every && b > 0 && b % every == 0 && fills_for(i);
                            (void)done;
                            CHECK(kind == want, "%s: fill kind %d want %d", ctx, kind, want);
                            if (fills_for(i)) CHECK((s.last_fill >= 0) == (want != 0), "%s: fill used %d", ctx, s.last_fill);
                            if (s.last_fill >= 0) CHECK(s.last_fill_start == 16 - len && len >= 2 && len <= 8,
                                                        "%s: fill of amount %d starts at step %d", ctx, s.fill_amt, s.last_fill_start);
                            for (k2 = 0; k2 < n; k2++) {
                                if (h[k2].flags & DR_HF_ADDED) crash = 1;
                                if (h[k2].role == DR_CRASH)
                                    CHECK(h[k2].flags & (DR_HF_ADDED | DR_HF_FILL), "%s: a groove crash stayed (step %d)", ctx, h[k2].step);
                                if (h[k2].role == DR_CRASH && (h[k2].flags & DR_HF_FILL) && !(h[k2].flags & DR_HF_ADDED))
                                    CHECK(h[k2].step >= 7, "%s: early crash inside a fill (step %d)", ctx, h[k2].step);
                                if (h[k2].flags & DR_HF_FILL)   /* exp32: no fill longer than 8 sixteenths, length = Amount (Feel /
                                                                   Humanize may push its first hit into the end of the step before) */
                                    CHECK(want && h[k2].step * 960 + h[k2].tick >= (16 - len) * 960 - 960 && h[k2].step >= 7,
                                          "%s: fill hit at step %d tick %d (amount %d)", ctx, h[k2].step, h[k2].tick, s.fill_amt);
                            }
                            if (crash) CHECK(after, "%s: crash without a fill before", ctx);
                            if (after && n < 128) {   /* right after a fill bar: crash on the one (room left) */
                                int has = 0;
                                for (k2 = 0; k2 < n; k2++) if (h[k2].role == DR_CRASH && h[k2].step * 960 + h[k2].tick < 960) has = 1;   /* on the one (late feel allowed) */
                                CHECK(has, "%s: no crash after the fill", ctx);
                            }
                        }
                        /* determinism: fresh state, same settings */
                        s2 = s;
                        n2 = drummer_next_bar(&s2, &st[i].f, fills_for(i), (uint32_t)b, (uint16_t)clip, h2, 128);
                        CHECK(same(h, n, h2, n2), "%s: not deterministic", ctx);
                    }
                }
            }
        }
    }
    printf("library: %d styles, %d bars generated\n", nst, total_bars);
}

/* exp32: Fill Amount = fill length, 0 -> 2, 50 -> 4, 100 -> 8 sixteenths, continuous, never more than 8; every
   amount on every style: the fill replaces exactly the last `len` steps, the groove before it stays as without a fill,
   and the crash comes only on the one right after the fill bar */
static void test_fill_amount(void)
{
    drummer_hit a[128], z[128];
    int i, g, amt, k, na, nz, last = 0;
    drummer_state s;
    drummer_state_init(&s, 1u);
    CHECK(s.fill_amt == 50 && drummer_fill_len(&s) == 4, "default Fill Amount %d len %d", s.fill_amt, drummer_fill_len(&s));
    for (amt = 0; amt <= 255; amt++) {
        int len;
        s.fill_amt = (uint8_t)amt; len = drummer_fill_len(&s);
        CHECK(len >= 2 && len <= 8 && len >= last, "amount %d -> len %d (prev %d)", amt, len, last);
        if (amt <= 100) last = len;
    }
    s.fill_amt = 0; CHECK(drummer_fill_len(&s) == 2, "amount 0");
    s.fill_amt = 100; CHECK(drummer_fill_len(&s) == 8, "amount 100");
    s.fill_amt = 75; CHECK(drummer_fill_len(&s) == 6, "amount 75");
    s.fill_amt = 25; CHECK(drummer_fill_len(&s) == 3, "amount 25");
    for (i = 0; i < nst; i++) {
        if (!fills_for(i)) continue;
        for (g = 0; g < st[i].f.groove_count; g++)
            for (amt = 0; amt <= 100; amt += 5) {
                drummer_state f;
                int len, b;
                drummer_state_init(&f, 99u + (uint32_t)g); ident_map(&f); f.groove = (uint8_t)g; f.fill = 1; f.fill_amt = (uint8_t)amt;
                f.variation = 0; f.humanize = 0;
                len = drummer_fill_len(&f);
                for (b = 0; b < 16; b++) {
                    na = drummer_next_bar(&f, &st[i].f, fills_for(i), (uint32_t)b, 1, a, 128);
                    CHECK(drummer_fill_kind(&f, (uint32_t)b) == ((b + 1) % 4 == 0), "%s g%d: fill kind bar %d", st[i].name, g, b);
                    if ((b + 1) % 4) continue;
                    CHECK(f.last_fill >= 0 && f.last_fill_start == 16 - len, "%s g%d a%d: fill starts %d want %d", st[i].name, g, amt, f.last_fill_start, 16 - len);
                    /* the same bar without a fill (Fill Off): every hit before the fill is the same */
                    {
                        drummer_state o = f;
                        int x, y, before = 0, before0 = 0;
                        o.fill = 0;
                        nz = drummer_next_bar(&o, &st[i].f, fills_for(i), (uint32_t)b, 1, z, 128);
                        for (x = 0; x < na; x++) {
                            if (a[x].flags & DR_HF_FILL) { CHECK(a[x].step >= 16 - len, "%s g%d a%d: fill hit at %d", st[i].name, g, amt, a[x].step); continue; }
                            if (a[x].flags & DR_HF_ADDED) continue;
                            CHECK(a[x].step < 16 - len, "%s g%d a%d: groove hit inside the fill at %d", st[i].name, g, amt, a[x].step);
                            before++;
                        }
                        for (y = 0; y < nz; y++) if (z[y].step < 16 - len && !(z[y].flags & DR_HF_ADDED)) before0++;
                        CHECK(before == before0, "%s g%d a%d: groove before the fill changed (%d vs %d)", st[i].name, g, amt, before, before0);
                    }
                    /* the next bar has the crash on the one, the one after that none */
                    {
                        drummer_state o = f;
                        int x, c1 = 0, c2 = 0;
                        nz = drummer_next_bar(&o, &st[i].f, fills_for(i), (uint32_t)b + 1, 1, z, 128);
                        for (x = 0; x < nz; x++) c1 |= z[x].role == DR_CRASH && z[x].step == 0;
                        nz = drummer_next_bar(&o, &st[i].f, fills_for(i), (uint32_t)b + 2, 1, z, 128);
                        for (x = 0; x < nz; x++) c2 |= z[x].role == DR_CRASH;
                        CHECK(c1 && !c2, "%s g%d a%d: crash after the fill %d, a bar later %d", st[i].name, g, amt, c1, c2);
                    }
                }
            }
        (void)k;
    }
}

/* exp31: the Drummer's own 8-bar phrase, stable; Variation = how many phrase positions differ */

/* exp36 (29 Nov 2026): "+" adds only positions the groove's drummer plays (most played first) at his median
 * velocity / timing, no flams, no kick on the snare backbeat; the looping clip (fills every min(interval, clip) bars, the
 * crash after the clip's last bar on bar 1); Crash after fill Off; Hand = Ride; Cross Stick; Dynamics; Follow. */
static void test_exp36(void)
{
    static drummer_hit a[96], b[96];
    int i, g, bar, x, y, added = 0, bars_seen = 0;
    for (i = 0; i < nst; i++) {
        for (g = 0; g < st[i].f.groove_count; g++) {
            drummer_groove_info gi;
            uint8_t played[DR_NROLES][16];
            drummer_groove_info_get(&st[i].f, (unsigned)g, &gi);
            for (x = 0; x < DR_NROLES; x++) for (y = 0; y < 16; y++) played[x][y] = 0;
            for (bar = 0; bar < gi.bar_count; bar++) {
                const uint8_t *r = raw_bar(&st[i], g, bar);
                for (x = 0; x < r[5]; x++) played[r[6 + 3 * x] & 15][r[6 + 3 * x] >> 4] = 1;
            }
            for (bar = 0; bar < 8; bar++) {
                drummer_state s0, s1;
                int n0, n1, k;
                drummer_state_init(&s0, 77u + (uint32_t)g); ident_map(&s0); s0.fill = 0; s0.humanize = 100; s0.swing = 50; s0.groove = (uint8_t)g;
                s0.loop_bars = 8;
                s1 = s0; s1.kick_snare = 4; s1.hats = 4; s1.perc = 4;
                n0 = drummer_next_bar(&s0, &st[i].f, 0, (uint32_t)bar, 8, a, 96);
                n1 = drummer_next_bar(&s1, &st[i].f, 0, (uint32_t)bar, 8, b, 96);
                check_bar_sane(b, n1, 96, "exp36 plus");
                bars_seen++;
                for (k = 0; k < n1; k++) {
                    int st2 = b[k].step, rl = b[k].role, found = 0;
                    for (x = 0; x < n0; x++) if (a[x].role == b[k].role && a[x].step == b[k].step) found = 1;
                    if (found) continue;
                    added++;
                    CHECK(b[k].flags & DR_HF_BORROWED, "%s g%d bar %d: new hit without the flag", st[i].name, g, bar);
                    CHECK(played[rl][st2], "%s g%d bar %d: added role %d on step %d, which the drummer never plays",
                          st[i].name, g, bar, rl, st2);
                    for (x = 0; x < n1; x++) {
                        int d;
                        if (x == k || b[x].role != rl) continue;
                        d = (b[x].step - st2) * 960 + b[x].tick - b[k].tick;
                        CHECK(d <= -480 || d >= 480, "%s g%d bar %d: flam role %d step %d", st[i].name, g, bar, rl, st2);
                    }
                    if (rl == DR_KICK)   /* the bar's own snare steps (a snare added by "+" may join a kick) */
                        for (x = 0; x < n0; x++)
                            CHECK(!(a[x].role == DR_SNARE && a[x].step == st2 && a[x].vel >= 50),
                                  "%s g%d bar %d: kick added on the backbeat step %d", st[i].name, g, bar, st2);
                }
            }
        }
    }
    CHECK(added > bars_seen, "plus added only %d hits in %d bars", added, bars_seen);
    /* the looping clip */
    {
        drummer_state s;
        drummer_state_init(&s, 5); ident_map(&s); s.loop_bars = 8; s.fill = 3; /* 16 bars > 8: the last bar */
        for (bar = 0; bar < 8; bar++) CHECK(drummer_fill_kind(&s, (uint32_t)bar) == (bar == 7), "loop fill bar %d", bar);
        s.fill = 1; /* 4 */
        for (bar = 0; bar < 8; bar++) CHECK(drummer_fill_kind(&s, (uint32_t)bar) == (bar == 3 || bar == 7), "loop fill 4 bar %d", bar);
        s.loop_bars = 1; s.fill = 2;
        CHECK(drummer_fill_kind(&s, 0), "one-bar loop: its bar is the fill");
        s.loop_bars = 8; s.fill = 2;
        CHECK(drummer_bar_key(&s, 0) >> 7 & 1, "bar 1 of a loop follows the fill of bar 8 (crash)");
        s.crash_off = 1;
        CHECK(!(drummer_bar_key(&s, 0) >> 7 & 1), "Crash after fill Off: no crash bit");
    }
    for (i = 0; i < nst; i++) {
        int crash_on = 0, crash_off = 0, rim = 0, ride = 0, ch = 0, spread0 = 0, spread50 = 0, spread100 = 0;
        for (g = 0; g < st[i].f.groove_count; g++) {
            drummer_state s;
            int n, k, lo, hi;
            drummer_state_init(&s, 9); ident_map(&s); s.loop_bars = 8; s.fill = 2; s.groove = (uint8_t)g;
            n = drummer_next_bar(&s, &st[i].f, 0, 0, 8, a, 96);
            for (k = 0; k < n; k++) crash_on += a[k].role == DR_CRASH && a[k].step == 0 && (a[k].flags & DR_HF_ADDED);
            s.crash_off = 1; n = drummer_next_bar(&s, &st[i].f, 0, 0, 8, a, 96);
            for (k = 0; k < n; k++) crash_off += (a[k].flags & DR_HF_ADDED) != 0;
            s.crash_off = 0; s.cross_stick = 1; s.hand_ride = 1; n = drummer_next_bar(&s, &st[i].f, 0, 2, 8, a, 96);
            for (k = 0; k < n; k++) {
                rim += a[k].role == DR_RIM && (a[k].step & 7) == 4; ch += a[k].role == DR_CH;
                ride += a[k].role == DR_RIDE;
                CHECK(!(a[k].role == DR_SNARE && (a[k].step & 7) == 4 && !(a[k].flags & (DR_HF_FILL | DR_HF_GHOST))),
                      "%s g%d: Cross Stick left a snare backbeat", st[i].name, g);
            }
            for (k = 0; k <= 100; k += 50) {
                int sp;
                drummer_state_init(&s, 9); ident_map(&s); s.loop_bars = 8; s.fill = 0; s.dynamics = (uint8_t)k; s.groove = (uint8_t)g;
                n = drummer_next_bar(&s, &st[i].f, 0, 2, 8, a, 96);
                lo = 127; hi = 0;
                for (x = 0; x < n; x++) { if (a[x].vel < lo) lo = a[x].vel; if (a[x].vel > hi) hi = a[x].vel; }
                sp = n ? hi - lo : 0;
                if (k == 0) spread0 += sp; else if (k == 50) spread50 += sp; else spread100 += sp;
            }
        }
        CHECK(crash_on == st[i].f.groove_count, "%s: crash on bar 1 after the loop's fill %d", st[i].name, crash_on);
        CHECK(crash_off == 0, "%s: Crash after fill Off still adds %d", st[i].name, crash_off);
        CHECK(rim > 0 && ch == 0 && ride > 0, "%s: Cross Stick rim %d, Hand Ride ch %d ride %d", st[i].name, rim, ch, ride);
        CHECK(spread0 < spread50 / 4 && spread100 > spread50, "%s: Dynamics spreads %d %d %d", st[i].name, spread0, spread50, spread100);
    }
    /* Follow: kicks only move toward the mask, inside the drummer's own kick positions */
    for (i = 0; i < nst; i++) {
        int moved = 0;
        for (g = 0; g < st[i].f.groove_count; g++) {
            drummer_state s;
            int n0, n1, k;
            uint16_t mask = 0x2222;   /* the "e" of every beat */
            drummer_state_init(&s, 3); ident_map(&s); s.loop_bars = 8; s.fill = 0; s.groove = (uint8_t)g;
            n0 = drummer_next_bar(&s, &st[i].f, 0, 1, 8, a, 96);
            s.follow_mask = mask;
            n1 = drummer_next_bar(&s, &st[i].f, 0, 1, 8, b, 96);
            check_bar_sane(b, n1, 96, "follow");
            for (k = 0; k < n1; k++) if (b[k].role == DR_KICK && (b[k].flags & DR_HF_BORROWED)) {
                CHECK(mask >> b[k].step & 1, "%s g%d: Follow kick off the mask (step %d)", st[i].name, g, b[k].step);
                moved++;
            }
            (void)n0;
        }
        printf("follow %s: %d kicks moved to the source's notes\n", st[i].name, moved);
    }
    printf("exp36: plus added %d hits in %d bars (only played positions, no flams, no backbeat kicks)\n", added, bars_seen);
}

static void test_phrase(void)
{
    drummer_hit a[128], b[128], z[128];
    int i, g, bar, na, nb, nz, varied30 = 0, varied100 = 0, grooves = 0;
    for (i = 0; i < nst; i++)
        for (g = 0; g < st[i].f.groove_count; g++) {
            drummer_state s;
            int clip, d30 = 0, d100 = 0;
            grooves++;
            drummer_state_init(&s, 4711u + (uint32_t)g); ident_map(&s); s.groove = (uint8_t)g;
            /* Variation 0, Fill Off: every bar is the same, whatever the clip length and however long it plays */
            s.variation = 0; s.fill = 0; s.humanize = 200; s.hat_open = 50;
            nz = drummer_next_bar(&s, &st[i].f, fills_for(i), 0, 1, z, 128);
            for (bar = 1; bar < 40; bar++) {
                na = drummer_next_bar(&s, &st[i].f, fills_for(i), (uint32_t)bar, (uint16_t)(1 + bar % 5), a, 128);
                CHECK(same(z, nz, a, na), "%s g%d: Variation 0 bar %d differs", st[i].name, g, bar);
            }
            /* the clip length never matters; the same key is the same bar (stable from pass to pass) */
            s.variation = 60; s.fill = 1;
            for (bar = 0; bar < 64; bar++) {
                na = drummer_next_bar(&s, &st[i].f, fills_for(i), (uint32_t)bar, 1, a, 128);
                for (clip = 2; clip <= 16; clip *= 2) {
                    nb = drummer_next_bar(&s, &st[i].f, fills_for(i), (uint32_t)bar, (uint16_t)clip, b, 128);
                    CHECK(same(a, na, b, nb), "%s g%d: bar %d depends on the clip length %d", st[i].name, g, bar, clip);
                }
                for (clip = bar + 8; clip < 200; clip += 8)
                    if (drummer_bar_key(&s, (uint32_t)bar) == drummer_bar_key(&s, (uint32_t)clip)) {
                        nb = drummer_next_bar(&s, &st[i].f, fills_for(i), (uint32_t)clip, 1, b, 128);
                        CHECK(same(a, na, b, nb), "%s g%d: bars %d and %d have one key but differ", st[i].name, g, bar, clip);
                    }
            }
            /* a fill bar really has a fill: at least three hits of the recording in its tail (neutral settings) */
            if (fills_for(i)) {
                drummer_state n; int k2, fh;
                drummer_state_init(&n, 4711u + (uint32_t)g); ident_map(&n); n.groove = (uint8_t)g; n.fill = 1;
                for (bar = 3; bar < 32; bar += 4) {
                    na = drummer_next_bar(&n, &st[i].f, fills_for(i), (uint32_t)bar, 1, a, 128);
                    for (k2 = 0, fh = 0; k2 < na; k2++) fh += (a[k2].flags & DR_HF_FILL) != 0;
                    CHECK(n.last_fill >= 0 && fh >= 3, "%s g%d: fill bar %d has %d fill hits", st[i].name, g, bar, fh);
                }
            }
            /* Variation 30 (default): only bars 4 and 8 of the phrase may differ from bar 1; 100: all but bar 1 may */
            s.fill = 0; s.variation = 30;
            nz = drummer_next_bar(&s, &st[i].f, fills_for(i), 0, 1, z, 128);
            for (bar = 1; bar < 8; bar++) {
                na = drummer_next_bar(&s, &st[i].f, fills_for(i), (uint32_t)bar, 1, a, 128);
                if (bar != 3 && bar != 7) CHECK(same(z, nz, a, na), "%s g%d: Variation 30 changes bar %d", st[i].name, g, bar + 1);
                else d30 += !same(z, nz, a, na);
            }
            s.variation = 100;
            nz = drummer_next_bar(&s, &st[i].f, fills_for(i), 0, 1, z, 128);
            for (bar = 1; bar < 8; bar++) {
                na = drummer_next_bar(&s, &st[i].f, fills_for(i), (uint32_t)bar, 1, a, 128);
                d100 += !same(z, nz, a, na);
            }
            varied30 += d30 > 0; varied100 += d100 > 0;
        }
    CHECK(varied30 * 2 > grooves, "Variation 30 varies bars 4/8 in only %d of %d grooves", varied30, grooves);
    CHECK(varied100 * 2 > grooves, "Variation 100 varies only %d of %d grooves", varied100, grooves);
    printf("phrase: %d grooves; bars 4/8 vary at Variation 30 in %d, some bar varies at 100 in %d\n", grooves, varied30, varied100);
}

static void test_freeze_reroll_protect(void)
{
    drummer_hit a[128], b[128];
    int i, g, bar, na, nb, diff_unfrozen = 0, diff_reroll = 0, prot_hits = 0;
    for (i = 0; i < nst; i++)
        for (g = 0; g < st[i].f.groove_count; g++) {
            drummer_state s;
            drummer_state_init(&s, 99u + (uint32_t)g); ident_map(&s); s.groove = (uint8_t)g;
            s.variation = 80; s.humanize = 60; s.fill = 2;
            /* exp31: the phrase is stable - a later pass of the same phrase position (same key) is the same bar */
            for (bar = 0; bar < 8; bar++) {
                na = drummer_next_bar(&s, &st[i].f, fills_for(i), (uint32_t)bar, 8, a, 128);
                nb = drummer_next_bar(&s, &st[i].f, fills_for(i), (uint32_t)bar + 32, 8, b, 128);
                if (drummer_bar_key(&s, (uint32_t)bar) == drummer_bar_key(&s, (uint32_t)bar + 32))
                    CHECK(same(a, na, b, nb), "%s g%d: bar %d changed on a later pass", st[i].name, g, bar);
                else diff_unfrozen++;
            }
            /* Freeze is the writer's business now (it stops writing); the generator gives the same bars */
            for (bar = 0; bar < 8; bar++) {
                na = drummer_next_bar(&s, &st[i].f, fills_for(i), (uint32_t)bar, 8, a, 128);
                drummer_freeze(&s, 3, 8, 1);
                nb = drummer_next_bar(&s, &st[i].f, fills_for(i), (uint32_t)bar, 8, b, 128);
                drummer_freeze(&s, 0, 8, 0);
                CHECK(same(a, na, b, nb), "%s g%d: freeze bar %d differs", st[i].name, g, bar);
            }
            /* reroll changes the result somewhere */
            {
                drummer_state r = s;
                drummer_reroll(&r);
                for (bar = 0; bar < 8; bar++) {
                    na = drummer_next_bar(&s, &st[i].f, fills_for(i), (uint32_t)bar, 8, a, 128);
                    nb = drummer_next_bar(&r, &st[i].f, fills_for(i), (uint32_t)bar, 8, b, 128);
                    diff_reroll += !same(a, na, b, nb);
                }
            }
            /* protected steps: never written */
            for (bar = 0; bar < 16; bar++) {
                int p, k;
                for (p = 0; p < DR_NPADS; p++) s.protect[p] = (uint16_t)(0x9249u << ((bar + p) % 3));
                na = drummer_next_bar(&s, &st[i].f, fills_for(i), (uint32_t)bar, 16, a, 128);
                for (k = 0; k < na; k++) {
                    CHECK(!((s.protect[a[k].pad] >> a[k].step) & 1), "%s g%d: protected step written", st[i].name, g);
                    prot_hits++;
                }
            }
        }
    (void)diff_unfrozen;
    CHECK(diff_reroll > 0, "reroll never changes anything");
    printf("freeze/reroll/protect: rerolled bars differing %d, %d hits checked against masks\n", diff_reroll, prot_hits);
}

/* thinning monotonic + timing preserved in the neutral setting */
static void test_thin_and_timing(void)
{
    drummer_hit h[128];
    int i, g, bar, lvl, grp, n, k, x, timing_hits = 0, quant_hits = 0;
    for (i = 0; i < nst; i++)
        for (g = 0; g < st[i].f.groove_count; g++)
            for (bar = 0; bar < 32; bar++) {
                for (grp = 0; grp < 3; grp++) {
                    uint32_t prev[DR_NROLES] = { 0 };
                    int prevcount = 1 << 30;
                    for (lvl = 0; lvl >= -4; lvl--) {
                        drummer_state s;
                        uint32_t cur[DR_NROLES] = { 0 };
                        int cnt = 0;
                        drummer_state_init(&s, 7u); ident_map(&s); s.groove = (uint8_t)g; s.fill = 0;
                        if (grp == 0) s.kick_snare = (int8_t)lvl; else if (grp == 1) s.hats = (int8_t)lvl; else s.perc = (int8_t)lvl;
                        n = drummer_next_bar(&s, &st[i].f, 0, (uint32_t)bar, 32, h, 128);
                        for (k = 0; k < n; k++) cur[h[k].role] |= 1u << h[k].step;
                        {
                            static const int roles[3][4] = { { DR_KICK, DR_SNARE, -1, -1 }, { DR_CH, DR_OH, DR_RIDE, -1 },
                                                             { DR_RIM, DR_TOM_LO, DR_TOM_MID, DR_TOM_HI } };
                            for (x = 0; x < 4; x++) {
                                int r = roles[grp][x];
                                if (r < 0) continue;
                                if (lvl < 0) CHECK((cur[r] & ~prev[r]) == 0, "%s g%d bar%d: thinning grp%d lvl%d adds hits", st[i].name, g, bar, grp, lvl);
                                cnt += __builtin_popcount(cur[r]);
                            }
                        }
                        CHECK(cnt <= prevcount, "thinning not monotonic");
                        prevcount = cnt;
                        memcpy(prev, cur, sizeof prev);
                    }
                }
                /* neutral timing: output == the selected bar's hits, micro*40 ticks, same velocity */
                {
                    drummer_state s;
                    const uint8_t *rb;
                    int nraw;
                    drummer_state_init(&s, 11u + (uint32_t)bar); ident_map(&s); s.groove = (uint8_t)g; s.fill = 0;
                    s.variation = 100; s.complex = (uint8_t)(38 + bar % 25);   /* exp34: Complex 38..62 = density as played */
                    n = drummer_next_bar(&s, &st[i].f, 0, (uint32_t)bar, 32, h, 128);
                    rb = raw_bar(&st[i], g, s.last_bar);
                    nraw = rb[5];
                    for (k = 0; k < n; k++) {
                        int found = 0;
                        for (x = 0; x < nraw; x++) {
                            const uint8_t *r = rb + 6 + 3 * x;
                            if (((r[0] & 15) == h[k].role || ((r[0] & 15) == DR_CRASH && h[k].role == DR_RIDE)) && (r[0] >> 4) == h[k].step && (int8_t)r[2] * 40 == h[k].tick && r[1] == h[k].vel) found = 1;
                        }
                        CHECK(found, "%s g%d bar%d: hit not in source bar / timing moved", st[i].name, g, bar);
                        timing_hits++;
                    }
                    { int nc = 0; for (x = 0; x < nraw; x++) nc += (rb[6 + 3 * x] & 15) == DR_CRASH; CHECK(n > 0 || nraw == nc, "empty bar"); }
                    CHECK(n <= nraw, "more hits than source");
                }
                /* Humanize 0: same hits and velocities, every tick on the grid */
                {
                    drummer_state s;
                    const uint8_t *rb;
                    int nraw;
                    drummer_state_init(&s, 11u + (uint32_t)bar); ident_map(&s); s.groove = (uint8_t)g; s.fill = 0;
                    s.variation = 100; s.complex = (uint8_t)(38 + bar % 25); s.humanize = 0;
                    n = drummer_next_bar(&s, &st[i].f, 0, (uint32_t)bar, 32, h, 128);
                    rb = raw_bar(&st[i], g, s.last_bar);
                    nraw = rb[5];
                    for (k = 0; k < n; k++) {
                        int found = 0;
                        CHECK(h[k].tick == 0, "%s g%d bar%d: humanize 0 tick %d", st[i].name, g, bar, h[k].tick);
                        for (x = 0; x < nraw; x++) {
                            const uint8_t *r = rb + 6 + 3 * x;
                            if (((r[0] & 15) == h[k].role || ((r[0] & 15) == DR_CRASH && h[k].role == DR_RIDE)) && (r[0] >> 4) == h[k].step && r[1] == h[k].vel) found = 1;
                        }
                        CHECK(found, "%s g%d bar%d: humanize 0 hit not in source", st[i].name, g, bar);
                        quant_hits++;
                    }
                }
            }
    printf("thinning/timing: %d neutral hits matched the source bar exactly\n", timing_hits);
    {   /* exp34: Complex is clearly audible: 0 -> 100 at least 40 % more hits over every groove */
        long lo = 0, hi = 0;
        for (i = 0; i < nst; i++)
            for (g = 0; g < st[i].f.groove_count; g++)
                for (bar = 0; bar < 8; bar++) {
                    drummer_state s;
                    drummer_state_init(&s, 5u); ident_map(&s); s.groove = (uint8_t)g; s.fill = 0; s.complex = 0;
                    lo += drummer_next_bar(&s, &st[i].f, 0, (uint32_t)bar, 8, h, 128);
                    drummer_state_init(&s, 5u); ident_map(&s); s.groove = (uint8_t)g; s.fill = 0; s.complex = 100;
                    hi += drummer_next_bar(&s, &st[i].f, 0, (uint32_t)bar, 8, h, 128);
                }
        CHECK(hi * 10 >= lo * 14, "Complex 0 -> 100: %ld -> %ld hits", lo, hi);
        printf("complex: 0 -> %ld hits, 100 -> %ld hits\n", lo, hi);
    }
    printf("humanize 0: %d hits on the grid with source velocity\n", quant_hits);
}

/* corrupt files: truncations and byte flips must never crash or read out of bounds */
static uint32_t rng = 12345;
static uint32_t rnd(void) { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng; }

static void run_some(const drummer_file *f)
{
    drummer_hit h[64];
    int c, b, g;
    for (c = 0; c < 3; c++) {
        drummer_state s;
        drummer_state_init(&s, rnd()); ident_map(&s); apply(&s, &cfgs[c * 2 % 6]);
        g = f->groove_count ? (int)(rnd() % f->groove_count) : 0;
        s.groove = (uint8_t)g;
        for (b = 0; b < 16; b++) {
            int n = drummer_next_bar(&s, f, f, (uint32_t)b, 16, h, 64);
            check_bar_sane(h, n < 0 ? 0 : n, 64, "fuzz");
        }
    }
}

static void test_fuzz(int rounds)
{
    int i, r, ok = 0, rej = 0;
    for (i = 0; i < nst; i++) {
        uint32_t len;
        for (len = 0; len < st[i].size; len += 1 + len / 7) {
            uint8_t *b = malloc(len ? len : 1);
            drummer_file f;
            memcpy(b, st[i].buf, len);
            if (drummer_parse(&f, b, len) == DR_OK) { ok++; run_some(&f); } else rej++;
            free(b);
        }
        for (r = 0; r < rounds; r++) {
            uint8_t *b = malloc(st[i].size);
            drummer_file f;
            int k, flips = 1 + (int)(rnd() % 8);
            memcpy(b, st[i].buf, st[i].size);
            for (k = 0; k < flips; k++) {
                uint32_t pos = rnd() % st[i].size;
                if (rnd() & 1) pos %= 64 + 40 * st[i].f.groove_count;   /* hit header/table often */
                b[pos] ^= (uint8_t)(1u << (rnd() % 8));
            }
            if (drummer_parse(&f, b, st[i].size) == DR_OK) { ok++; run_some(&f); } else rej++;
            free(b);
        }
    }
    /* garbage state: every field random (out-of-range encoder values must stay safe) */
    for (r = 0; r < rounds * 4; r++) {
        drummer_state s; drummer_hit h[96];
        uint8_t *p = (uint8_t *)&s; size_t k;
        int n, b2;
        for (k = 0; k < sizeof s; k++) p[k] = (uint8_t)rnd();
        i = (int)(rnd() % (uint32_t)nst);
        s.groove = (uint8_t)(s.groove % st[i].f.groove_count);
        for (b2 = 0; b2 < 4; b2++) {
            uint16_t clip = (uint16_t)(1 + rnd() % 300);
            n = drummer_next_bar(&s, &st[i].f, fills_for(i), rnd(), clip, h, 1 + (int)(rnd() % 96));
            CHECK(n >= 0, "garbage state rejected %d", n);
            {   int q; for (q = 0; q < n; q++) CHECK(h[q].step <= 15 && h[q].vel >= 1 && h[q].vel <= 127 &&
                    h[q].tick >= DR_TICK_MIN && h[q].tick <= DR_TICK_MAX && h[q].pad < DR_NPADS, "garbage state output"); }
        }
    }
    /* null/garbage arguments */
    {
        drummer_file f; drummer_state s; drummer_hit h[4];
        CHECK(drummer_parse(&f, 0, 0) == DR_E_ARG, "null parse");
        CHECK(drummer_parse(&f, "BDG1", 4) == DR_E_SIZE, "short parse");
        drummer_state_init(&s, 1); ident_map(&s); s.groove = 200;
        CHECK(drummer_next_bar(&s, &st[0].f, 0, 0, 16, h, 4) == DR_E_ARG, "bad groove");
        s.groove = 0;
        CHECK(drummer_next_bar(&s, &st[0].f, 0, 0, 0, h, 4) == DR_E_ARG, "clip 0");
        CHECK(drummer_next_bar(&s, &st[0].f, 0, 0, 16, h, 0) == DR_E_ARG, "max 0");
        CHECK(drummer_next_bar(&s, &st[0].f, 0, 15, 16, h, 4) <= 4, "small max");
    }
    printf("fuzz: %d corrupt images accepted and run, %d rejected\n", ok, rej);
}

/* kit detection over stock kit sample names */
static void test_kits(void)
{
    static const char *lofi[16] = { "Kick_2_LoFi", "Snare_2_LoFi", "Rim_2_LoFi", "Snap_2_LoFi", "CH_2_LoFi", "Snap_1_LoFi",
        "Shaker_1_LoFi", "Shaker_2_LoFi", "Kick_1_LoFi", "Snare_1_LoFi", "Rim_1_LoFi", "Clap_LoFi", "CH_1_LoFi", "OH_LoFi",
        "Ride_LoFi", "Shaker_3_LoFi" };
    static const int lofi_roles[16] = { DR_KICK, DR_SNARE, DR_RIM, DR_PERC, DR_CH, DR_PERC, DR_PERC, DR_PERC, DR_KICK,
        DR_SNARE, DR_RIM, DR_PERC, DR_CH, DR_OH, DR_RIDE, DR_PERC };
    static const char *studio[16] = { "Kick_1_Studio", "Kick_2_Studio", "Snare_1_Studio", "Snare_2_Studio",
        "Side_Stick_1_Studio", "Side_Stick_2_Studio", "Clap_Studio", "Tamb_Studio", "CH_1_Studio", "CH_2_Studio",
        "OH_1_Studio", "OH_2_Studio", "Crash_Studio", "Ride_Studio", "FTom_Studio", "RTom_Studio" };
    static const int studio_roles[16] = { DR_KICK, DR_KICK, DR_SNARE, DR_SNARE, DR_RIM, DR_RIM, DR_PERC, DR_PERC, DR_CH,
        DR_CH, DR_OH, DR_OH, DR_CRASH, DR_RIDE, DR_TOM_LO, DR_TOM_MID };
    static const char *gm[16] = { "BD 808", "RS 808", "SD 808", "CP 808", "LT 808", "MT 808", "CH 808", "HT 808",
        "Cowbell 808", "Conga 808", "OH 808", "Cymbal 808", "Clave", "Maracas", "Hi Tom", "Low Tom" };
    static const int gm_roles[16] = { DR_KICK, DR_RIM, DR_SNARE, DR_PERC, DR_TOM_LO, DR_TOM_MID, DR_CH, DR_TOM_HI,
        DR_PERC, DR_PERC, DR_OH, DR_CRASH, DR_PERC, DR_PERC, DR_TOM_HI, DR_TOM_LO };
    static const struct { const char *n; int r; } misc[] = {
        { "Open Hat", DR_OH }, { "TambHat", DR_PERC }, { "CHH", DR_CH }, { "Closed", DR_CH }, { "HiHat Closed", DR_CH }, { "Hi-Hat", DR_CH }, { "Floor Tom", DR_TOM_LO },
        { "Rack Tom", DR_TOM_MID }, { "Sidestick", DR_RIM }, { "Bass Drum 1", DR_KICK }, { "Snr_Tight", DR_SNARE },
        { "Splash", DR_CRASH }, { "Shaker", DR_PERC }, { "Guitar Chord", -1 }, { "Pad 1", -1 }, { "", -1 },
        { "Vox_Hey", -1 }, { "Crunch", -1 },
    };
    const char *const *kits[3] = { lofi, studio, gm };
    const int *want[3] = { lofi_roles, studio_roles, gm_roles };
    const char *kn[3] = { "LoFi Kit", "Studio Kit", "808-style names" };
    int k, p, i;
    for (k = 0; k < 3; k++) {
        int8_t por[DR_NROLES], rop[DR_NPADS];
        drummer_kit_roles(kits[k], por, rop);
        for (p = 0; p < 16; p++) CHECK(rop[p] == want[k][p], "%s pad %d '%s': role %d want %d", kn[k], p + 1, kits[k][p], rop[p], want[k][p]);
        printf("kit %-16s:", kn[k]);
        for (i = 0; i < DR_NROLES; i++) printf(" %d", por[i] < 0 ? 0 : por[i] + 1);
        printf("   (pad per role: kick snare rim ch oh tomL tomM tomH crash ride perc)\n");
    }
    {   /* LoFi: no crash/toms -> crash folds to ride, toms unmapped */
        int8_t por[DR_NROLES];
        drummer_kit_roles(lofi, por, 0);
        /* exp34: "Kick_1" (pad 9) before "Kick_2" (pad 1), likewise snare, rim and closed hat */
        CHECK(por[DR_KICK] == 8 && por[DR_SNARE] == 9 && por[DR_RIM] == 10 && por[DR_CH] == 12 && por[DR_CRASH] == 14 && por[DR_TOM_LO] < 0, "LoFi map");
        drummer_kit_roles(studio, por, 0);
        CHECK(por[DR_TOM_LO] == 14 && por[DR_TOM_MID] == 15 && por[DR_TOM_HI] == 15, "Studio tom fold");
    }
    {   /* exp34: numbered names in any pad order: the plain name or the lowest number, then the lowest pad */
        static const char *a[16] = { "Kick 2", "Snare 2", "Kick 1", "Snare 1" }, *b[16] = { "Kick 1", "Kick 2", "Snare 1", "Snare 2" },
            *c[16] = { "Snare 2", "Kick 2", 0, "Kick", "Snare", "Snare 1" }, *e[16] = { "Kick 3", "Kick 2", "Snare 3", "Snare 2" };
        int8_t por[DR_NROLES];
        drummer_kit_roles(a, por, 0); CHECK(por[DR_KICK] == 2 && por[DR_SNARE] == 3, "Kick 2, Snare 2, Kick 1, Snare 1");
        drummer_kit_roles(b, por, 0); CHECK(por[DR_KICK] == 0 && por[DR_SNARE] == 2, "Kick 1, Kick 2, Snare 1, Snare 2");
        drummer_kit_roles(c, por, 0); CHECK(por[DR_KICK] == 3 && por[DR_SNARE] == 4, "plain names first");
        drummer_kit_roles(e, por, 0); CHECK(por[DR_KICK] == 1 && por[DR_SNARE] == 3, "lowest number");
    }
    {   /* exp34 (owner's video): the 1010 Bento Kit, pads 1..16 */
        static const char *bk[16] = { "Kick_02", "Snare_02", "Block", "TambHat", "CH_02", "OH_02", "Crash", "RTom", "Kick_01",
            "Snare_01", "Stick", "Snare_Low_Tamb", "CH_01", "OH_01", "Ride", "FTom" };
        int8_t por[DR_NROLES], rop[DR_NPADS];
        drummer_kit_roles(bk, por, rop);
        CHECK(por[DR_KICK] == 8 && por[DR_SNARE] == 9 && por[DR_RIM] == 10 && por[DR_CH] == 12 && por[DR_OH] == 13 &&
              por[DR_RIDE] == 14 && por[DR_CRASH] == 6 && por[DR_PERC] == 2, "Bento Kit: Kick_01 9, Snare_01 10, Stick 11, CH_01 13, OH_01 14, Ride 15, Crash 7, Block 3");
        CHECK(por[DR_TOM_LO] == 15 && por[DR_TOM_MID] == 7 && por[DR_TOM_HI] == 7, "Bento Kit toms: FTom low, RTom mid / high");
        CHECK(rop[3] == DR_PERC && rop[11] == DR_SNARE, "TambHat is a tambourine, Snare_Low_Tamb a snare");
    }
    for (i = 0; i < (int)(sizeof misc / sizeof misc[0]); i++)
        CHECK(drummer_name_role(misc[i].n) == misc[i].r, "name '%s' -> %d want %d", misc[i].n, drummer_name_role(misc[i].n), misc[i].r);
    CHECK(drummer_name_role(0) == -1, "null name");
}

static int cmp(const void *a, const void *b) { return strcmp(((const style_t *)a)->name, ((const style_t *)b)->name); }

int main(int argc, char **argv)
{
    DIR *d;
    struct dirent *e;
    int rounds = argc > 2 ? atoi(argv[2]) : 3000;
    if (argc < 2) { fprintf(stderr, "usage: %s SD_DIR [fuzz_rounds]\n", argv[0]); return 2; }
    d = opendir(argv[1]);
    if (!d) { perror(argv[1]); return 2; }
    while ((e = readdir(d)) && nst < 32) {
        char p[600];
        size_t l = strlen(e->d_name);
        if (l < 5 || strcmp(e->d_name + l - 4, ".bdg")) continue;
        snprintf(p, sizeof p, "%s/%s", argv[1], e->d_name);
        snprintf(st[nst].name, sizeof st[nst].name, "%s", e->d_name);
        st[nst].buf = load(p, &st[nst].size);
        if (!st[nst].buf) continue;
        nst++;
    }
    closedir(d);
    qsort(st, (size_t)nst, sizeof st[0], cmp);
    for (int i = 0; i < nst; i++) {
        int r = drummer_parse(&st[i].f, st[i].buf, st[i].size);
        CHECK(r == DR_OK, "%s parse %d", st[i].name, r);
        if (strstr(st[i].name, "Funk")) funk = i;
    }
    CHECK(nst > 0, "no .bdg files");
    test_kits();
    test_library();
    test_fill_amount();
    test_phrase();
    test_exp36();
    test_freeze_reroll_protect();
    test_thin_and_timing();
    test_fuzz(rounds);
    printf("%d checks, %d failures\n", checks, fails);
    return fails ? 1 : 0;
}
