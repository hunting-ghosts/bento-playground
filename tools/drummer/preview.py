#!/usr/bin/env python3
"""Listening previews for the Bento Drummer (offline, no firmware).
For each style: A = 16 bars of the original performance, B = 16 bars picked by a
simple drummer simulation (Complex rises low -> mid -> high, fills in bars 8 and 16,
crash after each fill), rendered with a stock Bento one-shot kit.
  python3 preview.py LIB.json KIT_DIR OUT_DIR"""
import json, os, random, subprocess, sys
import numpy as np
from scipy.io import wavfile
from scipy.signal import resample

SR = 44100
KIT = {'kick': 'Kick_1_Studio', 'snare': 'Snare_1_Studio', 'rim': 'Side_Stick_1_Studio', 'ch': 'CH_1_Studio',
       'oh': 'OH_1_Studio', 'tom_lo': 'FTom_Studio', 'tom_mid': 'RTom_Studio', 'tom_hi': 'RTom_Studio',
       'crash': 'Crash_Studio', 'ride': 'Ride_Studio'}
STYLES = ['rock', 'funk', 'latin', 'jazz', 'hiphop', 'soul']

def load(path, pitch=1.0):
    sr, x = wavfile.read(path)
    x = x.astype(np.float32)
    x /= {np.dtype('int16'): 32768.0, np.dtype('int32'): 2147483648.0}.get(wavfile.read(path)[1].dtype, 1.0)
    if x.ndim == 1: x = np.stack([x, x], 1)
    n = int(len(x) * SR / sr / pitch)
    if n != len(x): x = resample(x, n).astype(np.float32)
    return x[: SR * 3]

def clarity(p):
    """Share of main kick/snare hits on 1/3 (kick) and 2/4 (snare): low = misaligned bars or a free jam."""
    c = n = 0
    for b in p['bars']:
        for s, r, v, o in b['hits']:
            if v >= 50 and r in ('kick', 'snare'):
                n += 1; c += s in ((0, 8) if r == 'kick' else (4, 12))
    return c / max(1, n)

def crash_rate(p):
    return sum(b['tags']['crash'] for b in p['bars']) / len(p['bars'])

def complexity(b):
    t = b['tags']
    return (t['kick'] + t['snare']) + 0.5 * t['hats'] + 1.5 * t['ghosts'] + 6 * t['sync']

def render(bars, bpm, samples, path):
    step = 60.0 / bpm / 4
    total = int((len(bars) * 16 * step + 3) * SR)
    mix = np.zeros((total, 2), np.float32)
    hat_end = None
    events = sorted((bi * 16 + s + o / 24.0, r, v) for bi, bar in enumerate(bars) for s, r, v, o in bar)
    for pos, role, vel in events:
        i = max(0, int(pos * step * SR)); x = samples[role] * (vel / 127.0) ** 1.6
        if role in ('ch', 'oh'):
            if hat_end and hat_end[0] > i:            # choke the ringing hat
                a, e = i, min(hat_end[0], i + 441)
                mix[a:hat_end[0]] -= hat_end[1][a - hat_end[2]: hat_end[0] - hat_end[2]] * np.linspace(0, 1, hat_end[0] - a)[:, None]
            hat_end = (min(total, i + len(x)), x, i)
        j = min(total, i + len(x)); mix[i:j] += x[: j - i]
    mix *= 0.89 / max(1e-6, np.abs(mix).max())
    wavfile.write(path + '.wav', SR, (mix * 32767).astype(np.int16))
    subprocess.run(['ffmpeg', '-loglevel', 'error', '-y', '-i', path + '.wav', '-b:a', '192k', path + '.mp3'], check=True)
    os.remove(path + '.wav')

def main(lib_path, kit, out, only=None):
    lib = json.load(open(lib_path))['performances']
    samples = {r: load(os.path.join(kit, f + '.wav'), 1.3 if r == 'tom_hi' else 1.0) for r, f in KIT.items()}
    os.makedirs(out, exist_ok=True); rnd = random.Random(7); notes = []
    picks = [(p['style'], p) for p in lib if p['id'] in only] if only else []
    if not only:
        for st in STYLES:
            beats = [p for p in lib if p['style'] == st and p['type'] == 'beat' and len(p['bars']) >= 32 and crash_rate(p) < 1]
            picks.append((st, max(beats, key=clarity)))      # clearest groove, not the longest jam
    for st, g in picks:
        pool = [b for b in g['bars'][1:-1] if not b['tags']['fillish']]
        pool.sort(key=complexity); n = len(pool); bands = [pool[: n // 3], pool[n // 3: 2 * n // 3], pool[2 * n // 3:]]
        fills = [b for p in lib if p['style'] == st and p['type'] == 'fill' for b in p['bars'] if b['tags']['hits'] >= 6]
        same = [b for p in lib if p['style'] == st and p['type'] == 'fill' and p['drummer'] == g['drummer'] for b in p['bars'] if b['tags']['hits'] >= 6]
        fills = same or fills
        plan = [0] * 4 + [1] * 3 + ['F'] + [2] * 7 + ['F']
        seq, last = [], None
        for k, slot in enumerate(plan):
            if slot == 'F':
                b = max(rnd.sample(fills, min(6, len(fills))), key=lambda b: b['tags']['toms'] + b['tags']['snare'])
            else:
                b = rnd.choice([x for x in bands[slot] if x is not last] or bands[slot])
            hits = [list(h) for h in b['hits']]
            if k in (8,) and not any(h[1] == 'crash' and h[0] == 0 for h in hits):
                hits.append([0, 'crash', 100, 0])      # crash on the one after a fill
            if slot == 0: hits = [[s, r, int(v * 0.85), o] for s, r, v, o in hits]
            seq.append(hits); last = b
        orig = [[list(h) for h in b['hits']] for b in g['bars'][:16]]
        name = f"{st}_{g['sub'] or 'groove'}_{g['bpm']}bpm_{g['drummer']}"
        render(orig, g['bpm'], samples, os.path.join(out, f'{name}_A_original'))
        render(seq, g['bpm'], samples, os.path.join(out, f'{name}_B_drummer'))
        notes.append(f"{name}: {g['drummer']}, {len(g['bars'])} bars in groove, fills from {'same drummer' if same else 'style pool'}")
    open(os.path.join(out, 'README.txt'), 'w').write(
        'A = original performance (first 16 bars). B = drummer simulation: bars 1-4 low Complex (softer), 5-7 mid, 8 fill, 9-15 high, 16 fill, crash on bar 9.\n'
        'Kit: Bento stock Studio Kit. Grooves: Groove MIDI Dataset (Google Magenta, CC BY 4.0).\n\n' + '\n'.join(notes) + '\n')
    print('\n'.join(notes))

if __name__ == '__main__':
    main(*sys.argv[1:4], only=sys.argv[4:] or None)
