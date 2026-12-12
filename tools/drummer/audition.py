#!/usr/bin/env python3
"""One audition reel per style: every shortlisted groove, in Groove-encoder order, 4 typical bars each
(at its own tempo), with a short gap between grooves. Order = numbers in shortlist_v2.md.
  python3 audition.py LIBRARY.json KIT_DIR OUT_DIR"""
import json, os, subprocess, sys
import numpy as np
from scipy.io import wavfile
sys.path.insert(0, os.path.dirname(__file__))
import preview as pv

def bars_audio(bars, bpm, samples):
    pv_path = '/tmp/_aud'
    pv.render(bars, bpm, samples, pv_path)                     # writes mp3; decode back to float
    raw = subprocess.run(['ffmpeg', '-loglevel', 'error', '-i', pv_path + '.mp3', '-f', 's16le', '-ac', '2', '-ar', str(pv.SR), '-'],
                         capture_output=True, check=True).stdout
    x = np.frombuffer(raw, np.int16).reshape(-1, 2).astype(np.float32) / 32768
    return x[: int((len(bars) * 4 * 60 / bpm + 0.6) * pv.SR)]   # cut the 3 s render tail to 0.6 s

def main(lib_path, kit, out):
    gs = json.load(open(lib_path))['grooves']
    samples = {r: pv.load(os.path.join(kit, f + '.wav'), 1.3 if r == 'tom_hi' else 1.0) for r, f in pv.KIT.items()}
    os.makedirs(out, exist_ok=True)
    styles = []
    for g in gs:
        if g['style'] not in styles: styles.append(g['style'])
    for n, st in enumerate(styles, 1):
        parts = []
        for g in [g for g in gs if g['style'] == st]:
            steady = [b for b in g['bars'] if not b['tags']['fillish']]
            mid = len(steady) // 2
            bars = [[list(h) for h in b['hits']] for b in steady[max(0, mid - 2): mid + 2]]
            parts += [bars_audio(bars, g['bpm'], samples), np.zeros((int(0.8 * pv.SR), 2), np.float32)]
        mix = np.concatenate(parts); mix *= 0.89 / max(1e-6, np.abs(mix).max())
        base = os.path.join(out, f'{n:02d}_{pv.STYLES and st}_reel')
        wavfile.write(base + '.wav', pv.SR, (mix * 32767).astype(np.int16))
        subprocess.run(['ffmpeg', '-loglevel', 'error', '-y', '-i', base + '.wav', '-b:a', '160k', base + '.mp3'], check=True)
        os.remove(base + '.wav')
        print(os.path.basename(base), f'{len(mix)/pv.SR:.0f}s')

if __name__ == '__main__':
    main(*sys.argv[1:4])
