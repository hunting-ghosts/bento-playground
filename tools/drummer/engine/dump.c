/* Command-line front end for render.py and quick inspection:
 *   dump STYLE.bdg [fills=FILE.bdg] [bars=N] [clip=N] [seed=N] [kit=NAME1,...,NAME16] [key=value ...]
 * keys: groove swing swing8 feel humanize ghosts hatopen complex loud fill (0 Off, 1..7 = every 4..256 bars)
 *       variation halfdbl kicksnare hats perc phrase freeze
 * Prints "bar pad role step tick vel flags" per hit (pad map: kit= names
 * through drummer_kit_roles, else role N -> pad N). */
#include "drummer.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint8_t *load(const char *p, uint32_t *n)
{
    FILE *f = fopen(p, "rb"); long l; uint8_t *b;
    if (!f) { perror(p); exit(2); }
    fseek(f, 0, SEEK_END); l = ftell(f); fseek(f, 0, SEEK_SET);
    b = malloc((size_t)l + 1);
    if (fread(b, 1, (size_t)l, f) != (size_t)l) exit(2);
    fclose(f); *n = (uint32_t)l; return b;
}

int main(int argc, char **argv)
{
    drummer_file f, ff; drummer_state s; drummer_hit h[160];
    uint32_t n, nf, b; int i, bars = 16, clip = 16, have_ff = 0, freeze = 0;
    uint8_t *buf, *fbuf;
    if (argc < 2) { fprintf(stderr, "usage: dump STYLE.bdg [key=value ...]\n"); return 2; }
    buf = load(argv[1], &n);
    if ((i = drummer_parse(&f, buf, n)) != DR_OK) { fprintf(stderr, "parse error %d\n", i); return 1; }
    drummer_state_init(&s, 1);
    for (i = 0; i < DR_NROLES; i++) s.pad_of_role[i] = (int8_t)i;
    for (i = 2; i < argc; i++) {
        char *eq = strchr(argv[i], '='), *k = argv[i], *v;
        long x;
        if (!eq) continue;
        *eq = 0; v = eq + 1; x = strtol(v, 0, 0);
        if (!strcmp(k, "fills")) {
            fbuf = load(v, &nf);
            if (drummer_parse(&ff, fbuf, nf) != DR_OK) { fprintf(stderr, "fills parse error\n"); return 1; }
            have_ff = 1;
        } else if (!strcmp(k, "kit")) {
            const char *names[DR_NPADS] = { 0 }; char *p = v; int pad = 0;
            while (p && pad < DR_NPADS) { char *c = strchr(p, ','); if (c) *c = 0; names[pad++] = p; p = c ? c + 1 : 0; }
            drummer_kit_roles(names, s.pad_of_role, 0);
        }
        else if (!strcmp(k, "bars")) bars = (int)x;
        else if (!strcmp(k, "clip")) clip = (int)x;
        else if (!strcmp(k, "seed")) s.seed = (uint32_t)x;
        else if (!strcmp(k, "groove")) s.groove = (uint8_t)x;
        else if (!strcmp(k, "swing")) s.swing = (uint8_t)x;
        else if (!strcmp(k, "swing8")) s.swing_8ths = (uint8_t)x;
        else if (!strcmp(k, "feel")) s.feel = (int16_t)x;
        else if (!strcmp(k, "humanize")) s.humanize = (uint8_t)x;
        else if (!strcmp(k, "ghosts")) s.ghosts = (uint8_t)x;
        else if (!strcmp(k, "hatopen")) s.hat_open = (int8_t)x;
        else if (!strcmp(k, "complex")) s.complex = (uint8_t)x;
        else if (!strcmp(k, "loud")) s.loud = (uint8_t)x;
        else if (!strcmp(k, "fill")) s.fill = (uint8_t)x;
        else if (!strcmp(k, "fillamt")) s.fill_amt = (uint8_t)x;
        else if (!strcmp(k, "variation")) s.variation = (uint8_t)x;
        else if (!strcmp(k, "halfdbl")) s.half_dbl = (int8_t)x;
        else if (!strcmp(k, "kicksnare")) s.kick_snare = (int8_t)x;
        else if (!strcmp(k, "hats")) s.hats = (int8_t)x;
        else if (!strcmp(k, "perc")) s.perc = (int8_t)x;
        else if (!strcmp(k, "phrase")) s.phrase_len = (uint8_t)x;
        else if (!strcmp(k, "freeze")) freeze = (int)x;
        else { fprintf(stderr, "unknown key %s\n", k); return 2; }
    }
    if (s.groove >= f.groove_count) { fprintf(stderr, "groove out of range (%u)\n", f.groove_count); return 2; }
    if (freeze) drummer_freeze(&s, 0, (uint16_t)clip, 1);
    {
        drummer_groove_info gi; char style[25];
        drummer_groove_info_get(&f, s.groove, &gi); drummer_style_name(&f, style);
        printf("# style %s groove %u %s bpm %u bars %u fills %u\n", style, s.groove, gi.name, gi.bpm, gi.bar_count,
               have_ff ? ff.fill_count : f.fill_count);
        printf("# padmap");
        for (i = 0; i < DR_NROLES; i++) printf(" %d", s.pad_of_role[i]);
        printf("\n");
    }
    for (b = 0; b < (uint32_t)bars; b++) {
        int k, cnt = drummer_next_bar(&s, &f, have_ff ? &ff : 0, b, (uint16_t)clip, h, 160);
        if (cnt < 0) { fprintf(stderr, "error %d\n", cnt); return 1; }
        printf("# bar %u groovebar %u fill %d from %u\n", b, s.last_bar, s.last_fill, s.last_fill_start);
        for (k = 0; k < cnt; k++)
            printf("%u %u %u %u %d %u %u\n", b, h[k].pad, h[k].role, h[k].step, h[k].tick, h[k].vel, h[k].flags);
    }
    return 0;
}
