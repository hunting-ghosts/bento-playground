#!/usr/bin/env python3
"""Groove library v3 (v2 + per-recording velocity normalisation): align bars, tag power hand / feel, score and shortlist grooves per style.
  python3 curate.py LIB.json OUT_DIR
Writes OUT_DIR/library_v2.json (shortlisted grooves, aligned) and OUT_DIR/shortlist.md."""
import collections, json, os, sys

BACKBEAT = {'rock', 'funk', 'hiphop', 'soul', 'pop', 'punk', 'dance'}
STYLES = ['rock', 'funk', 'latin', 'jazz', 'hiphop', 'soul', 'neworleans', 'afrobeat', 'afrocuban', 'pop', 'reggae', 'punk', 'dance']
NICE = {'hiphop': 'Hip-hop', 'neworleans': 'New Orleans', 'afrocuban': 'Afro-Cuban', 'afrobeat': 'Afrobeat'}
MAX_PER_STYLE = 15
# Grooves the maintainer rejected by ear (id: reason)
REJECTED = {'drummer2/session1/1': 'decided 23 Nov: rock preview did not work (23-min jam, off the bar grid, crash riding)'}
_NM = json.load(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'names_v3.json')))
REJECTED.update(_NM['drop']); NAMES = _NM['names']
# Typical tempo ranges per style (BPM) for "usable in a song" scoring.
TEMPO = {'rock': (80, 160), 'funk': (85, 115), 'latin': (85, 130), 'jazz': (100, 220), 'hiphop': (75, 100),
         'soul': (70, 130), 'neworleans': (80, 120), 'afrobeat': (95, 125), 'afrocuban': (90, 130),
         'pop': (85, 130), 'reggae': (65, 90), 'punk': (150, 200), 'dance': (110, 130)}

def core(bar):
    return frozenset((h[0], h[1]) for h in bar if h[1] in ('kick', 'snare') and h[2] >= 50)

def jacc(a, b):
    return len(a & b) / len(a | b) if a | b else 1.0

def usefulness(st, bars, tags, bpm):
    """Musical usefulness proxy: a recognisable core groove (loop), mostly steady bars, enough
    variation for Complex/Variation (range), a tempo that fits the style, enough material (length)."""
    steady_bars = [b for b, t in zip(bars, tags) if not t['fillish']]
    cores = collections.Counter(core(b) for b in steady_bars)
    mode = cores.most_common(1)[0][0] if cores else frozenset()
    loop = sum(jacc(core(b), mode) for b in steady_bars) / max(1, len(steady_bars))
    steady = len(steady_bars) / len(bars)
    cx = sorted((t['kick'] + t['snare']) + 0.5 * t['hats'] + 1.5 * t['ghosts'] + 6 * t['sync'] for t in tags if not t['fillish'])
    spread = (cx[int(len(cx) * .9) - 1] - cx[int(len(cx) * .1)]) if len(cx) >= 5 else 0
    rng = max(0.0, 1 - abs(spread - 6) / 6)            # some variation is good, chaos is not
    lo, hi = TEMPO.get(st, (60, 200))
    tempo = 1.0 if lo <= bpm <= hi else max(0.0, 1 - min(abs(bpm - lo), abs(bpm - hi)) / 30)
    length = min(1.0, len(bars) / 32)
    u = 0.35 * loop + 0.2 * steady + 0.2 * rng + 0.15 * tempo + 0.1 * length
    return round(u, 3), dict(loop=round(loop, 2), steady=round(steady, 2), range=round(rng, 2), tempo=round(tempo, 2), length=round(length, 2))

# v3: the TD-11 recorded the kick (and for a few takes the snare) very softly for some drummers:
# drummer5 all takes, drummer7 and drummer1 many (kick p90 velocity 20-40). Played as recorded the kick
# is almost inaudible and every velocity rule (ghost < 50, "main" >= 50) misreads those grooves.
# Each recording is scaled per role group so its loud hits (90th percentile) land on a common target;
# relative dynamics inside the recording stay as played.
NORM = {'kick': ('kick',), 'snare': ('snare',), 'rim': ('rim',), 'hats': ('ch', 'oh', 'ride'),
        'toms': ('tom_lo', 'tom_mid', 'tom_hi'), 'crash': ('crash',)}
TARGET = {'kick': 112, 'snare': 112, 'rim': 100, 'hats': 96, 'toms': 106, 'crash': 112}

def norm_factors(hits):
    f = {}
    for g, roles in NORM.items():
        v = sorted(h[2] for h in hits if h[1] in roles)
        if len(v) < 8: continue
        p90 = v[int(len(v) * .9) - 1]
        k = min(4.0, max(0.8, TARGET[g] / max(1, p90)))
        for r in roles: f[r] = k
    return f

def all_hits(p):
    raw = [(bi * 16 + s, r, v, o) for bi, b in enumerate(p['bars']) for s, r, v, o in b['hits']]
    f = norm_factors(raw)
    return [(t, r, max(1, min(127, int(round(v * f.get(r, 1.0))))), o) for t, r, v, o in raw]

def backbeat(hits, rot):
    c = n = 0
    for t, r, v, o in hits:
        if v >= 50 and r in ('kick', 'snare'):
            n += 1; c += ((t - rot) % 16) in ((0, 8) if r == 'kick' else (4, 12))
    return c / max(1, n)

def halftime(hits, rot):
    c = n = 0
    for t, r, v, o in hits:
        if v >= 50 and r in ('kick', 'snare'):
            n += 1; c += ((t - rot) % 16) in ((0,) if r == 'kick' else (8,))
    return c / max(1, n)

def rebar(hits, rot):
    bars = collections.defaultdict(list)
    for t, r, v, o in hits:
        t -= rot
        if t >= 0: bars[t // 16].append([t % 16, r, v, o])
    return [sorted(bars[i]) for i in range(max(bars) + 1)] if bars else []

SNARE_STYLES = {'neworleans', 'punk'}   # street beats / skank beats: many snares per bar is the groove, not a fill

def bar_tags(bar, style=''):
    main = [h for h in bar if h[1] in ('kick', 'snare') and h[2] >= 50]
    cnt = collections.Counter(h[1] for h in bar)
    hand = max(('ch', 'oh', 'ride', 'crash'), key=lambda r: cnt[r]) if any(cnt[r] for r in ('ch', 'oh', 'ride', 'crash')) else '-'
    return {'hits': len(bar), 'kick': cnt['kick'], 'snare': sum(h[1] == 'snare' and h[2] >= 50 for h in bar),
            'ghosts': sum(h[1] == 'snare' and h[2] < 50 for h in bar), 'hats': cnt['ch'] + cnt['oh'] + cnt['ride'],
            'open': cnt['oh'], 'crash': cnt['crash'], 'toms': cnt['tom_lo'] + cnt['tom_mid'] + cnt['tom_hi'],
            'sync': round(sum(h[0] % 4 != 0 for h in main) / max(1, len(main)), 2),
            'loud': round(sum(h[2] for h in main) / max(1, len(main))), 'hand': 'crash' if cnt['crash'] >= 4 else hand,
            'fillish': cnt['tom_lo'] + cnt['tom_mid'] + cnt['tom_hi'] >= 3 or (cnt['snare'] >= 8 and style not in SNARE_STYLES)}

def feel(bars):
    hat = [h for b in bars for h in b if h[1] in ('ch', 'oh', 'ride')]
    if not hat: return '?'
    odd16 = sum(h[0] % 2 == 1 for h in hat) / len(hat)
    off8 = [h[3] for h in hat if h[0] % 4 == 2]
    late = sum(off8) / len(off8) if off8 else 0
    if late >= 5: return 'Shuffle'
    return '16ths' if odd16 > 0.25 else '8ths'

def main(lib_path, out):
    lib = json.load(open(lib_path))['performances']
    os.makedirs(out, exist_ok=True)
    result, md = [], ['# Groove shortlist v3 (velocity-normalised; proposed names)', '',
                      'Picked for musical usefulness, not grid lock: Score = 0.35 loop (recognisable core kick/snare pattern) + 0.2 steady (few fill bars) + 0.2 range (some, not chaotic, variation between bars) + 0.15 tempo (fits the style) + 0.1 length; then chosen for variety (feel, power hand, tempo, sub-style, drummer). Grid lock is only a floor against jams cut across the bar line. "Fixed" = bar line moved by n 16ths.', '']
    stats = collections.Counter()
    for st in STYLES:
        cands = []
        for p in lib:
            if p['style'] != st or p['type'] != 'beat' or len(p['bars']) < 8 or p['id'] in REJECTED: continue
            hits = all_hits(p); rot = 0
            if st in BACKBEAT:
                best = max(range(16), key=lambda k: backbeat(hits, k))
                if backbeat(hits, best) - backbeat(hits, 0) > 0.2 and backbeat(hits, best) >= 0.5:
                    rot = best; stats['realigned'] += 1
            bars = [b for b in rebar(hits, rot) if b]
            tags = [bar_tags(b, st) for b in bars]
            steady = sum(not t['fillish'] for t in tags) / len(tags)
            crash_ride = sum(t['hand'] == 'crash' for t in tags) / len(tags)
            ht = st in BACKBEAT and halftime(hits, rot) > backbeat(hits, rot)
            clar = max(backbeat(hits, rot), halftime(hits, rot) * 1.6) if st in BACKBEAT else 1.0
            # grid lock is only a sanity floor now (catches jams cut across the bar line)
            if len(bars) < 8 or (st != 'punk' and clar < (0.5 if rot else 0.35)) or crash_ride >= 0.5: stats['rejected'] += 1; continue
            # v3: a groove whose bars mostly have no kick and no snare is a hat/ride exercise, not a drummer groove
            if sum(t['kick'] == 0 and t['snare'] == 0 for t in tags) / len(tags) > 0.4: stats['no_core'] += 1; continue
            score, parts = usefulness(st, bars, tags, p['bpm'])
            hands = collections.Counter(t['hand'] for t in tags if t['hand'] != '-')
            hand = hands.most_common(1)[0][0] if hands else '-'
            evalg = p['sub'] if p['id'].split('/')[1] == 'eval_session' else None
            cands.append(dict(parts=parts, evalg=evalg, half=ht, id=p['id'], drummer=p['drummer'], style=st, sub=p['sub'], bpm=p['bpm'], rot=rot,
                              score=round(score, 2), feel=feel(bars), hand=hand, n=len(bars),
                              bars=[{'hits': b, 'tags': t} for b, t in zip(bars, tags)]))
        floor = 0.65 if sum(c['score'] >= 0.65 for c in cands) >= 3 else 0.5   # variety never buys a weak groove in
        pick, pool = [], [c for c in cands if c['score'] >= floor]
        def bonus(c):                                    # reward what the set does not cover yet
            have = lambda f: {f(x) for x in pick}
            return (0.15 * (c['feel'] not in have(lambda x: x['feel'])) + 0.1 * (c['hand'] not in have(lambda x: x['hand']))
                    + 0.1 * (c['bpm'] // 20 not in have(lambda x: x['bpm'] // 20)) + 0.1 * (c['sub'] not in have(lambda x: x['sub']))
                    + 0.05 * (c['drummer'] not in have(lambda x: x['drummer'])) + 0.1 * (c['half'] and not any(x['half'] for x in pick)))
        while pool and len(pick) < MAX_PER_STYLE:
            c = max(pool, key=lambda c: c['score'] + bonus(c)); pool.remove(c)
            if c['evalg'] and any(x['evalg'] == c['evalg'] for x in pick): continue        # same eval groove, other drummer
            if any(x['drummer'] == c['drummer'] and x['sub'] == c['sub'] and abs(x['bpm'] - c['bpm']) <= 5 for x in pick): continue
            pick.append(c)
        pick.sort(key=lambda c: c['bpm'])                 # Groove encoder runs slow -> fast
        # proposed names: sub-style / feel / power hand / tempo, numbered when repeated
        names = collections.Counter()
        for c in pick:
            base = (c['sub'].replace('-', ' ').title() if c['sub'] and not c['sub'].startswith('groove') else c['feel'])
            hand = {'ride': 'Ride', 'crash': 'Crash', 'oh': 'Open Hat'}.get(c['hand'], '')
            nm = ' '.join(x for x in (base, 'Halftime' if c['half'] and 'Halftime' not in base else '', hand) if x); names[nm] += 1
            c['name'] = NAMES.get(c['id']) or (f"{nm} {names[nm]}" if names[nm] > 1 else nm)
            assert len(c['name']) <= 14, c['name']
        result += pick
        md += [f"## {NICE.get(st, st.title())}: {len(pick)} of {len(cands)} usable", '',
               '| # | Name | BPM | Feel | Hand | Bars | Score | loop/steady/range/tempo | Source | Fixed |', '|---|---|---|---|---|---|---|---|---|---|']
        md += [f"| {k} | {c['name']} | {c['bpm']} | {c['feel']} | {c['hand']} | {c['n']} | {c['score']} | {c['parts']['loop']}/{c['parts']['steady']}/{c['parts']['range']}/{c['parts']['tempo']} | {c['id']} | {c['rot'] or ''} |" for k, c in enumerate(pick, 1)]
        md.append('')
    json.dump({'source': 'Groove MIDI Dataset v1.0.0, Google Magenta, CC BY 4.0', 'grooves': result},
              open(os.path.join(out, 'library_v3.json'), 'w'))
    open(os.path.join(out, 'shortlist.md'), 'w').write('\n'.join(md) + '\n')
    print(dict(stats), 'shortlisted', len(result))

if __name__ == '__main__':
    main(*sys.argv[1:3])
