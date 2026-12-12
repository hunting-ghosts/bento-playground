#!/usr/bin/env python3
"""Bento Drummer groove library builder (offline tool, no firmware).

Reads the Groove MIDI Dataset (Magenta, CC BY 4.0) and writes a bar library:
every 4/4 bar of every performance as hits (16th step, role, velocity, micro
offset), tagged for density, syncopation, intensity and fill.

  python3 gmd_convert.py GMD_DIR OUT.json
GMD_DIR holds info.csv and the drummerN/ folders.
"""
import csv, json, os, sys
import mido

TPB_STEP = 4                      # 16ths per beat
MICRO = 24                        # micro offset units per 16th step
ROLE_OF = {                       # TD-11 notes -> Bento roles (Gillick et al. 2019 classes, rim kept apart)
    36: 'kick', 38: 'snare', 40: 'snare', 37: 'rim',
    42: 'ch', 22: 'ch', 44: 'ch', 46: 'oh', 26: 'oh',
    43: 'tom_lo', 58: 'tom_lo', 47: 'tom_mid', 45: 'tom_mid', 50: 'tom_hi', 48: 'tom_hi',
    49: 'crash', 55: 'crash', 57: 'crash', 52: 'crash', 51: 'ride', 59: 'ride', 53: 'ride'}
ROLES = ['kick', 'snare', 'rim', 'ch', 'oh', 'tom_lo', 'tom_mid', 'tom_hi', 'crash', 'ride']
GHOST_VEL = 50

def hits_of(path):
    m = mido.MidiFile(path)
    per16 = m.ticks_per_beat / TPB_STEP
    out, t = [], 0
    for e in mido.merge_tracks(m.tracks):
        t += e.time
        if e.type == 'note_on' and e.velocity > 0 and e.note in ROLE_OF:
            pos = t / per16
            step = int(round(pos))
            off = int(round((pos - step) * MICRO))
            out.append((step, ROLE_OF[e.note], e.velocity, off))
    return out

def bars_of(hits):
    bars = {}
    for step, role, vel, off in hits:
        b, s = divmod(step, 16)
        cell = bars.setdefault(b, {})
        key = (s, role)
        if key not in cell or cell[key][0] < vel:      # flams/double hits: keep the loudest
            cell[key] = (vel, off)
    return [sorted((s, r, v, o) for (s, r), (v, o) in bars.get(b, {}).items())
            for b in range(max(bars) + 1)] if bars else []

def tags(bar):
    ks = [h for h in bar if h[1] in ('kick', 'snare')]
    main = [h for h in ks if h[2] >= GHOST_VEL]
    toms = sum(h[1].startswith('tom') for h in bar)
    sync = sum(h[0] % 4 != 0 for h in main) / max(1, len(main))
    return {
        'hits': len(bar),
        'kick': sum(h[1] == 'kick' for h in bar),
        'snare': sum(h[1] == 'snare' and h[2] >= GHOST_VEL for h in bar),
        'ghosts': sum(h[1] == 'snare' and h[2] < GHOST_VEL for h in bar),
        'hats': sum(h[1] in ('ch', 'oh', 'ride') for h in bar),
        'open': sum(h[1] == 'oh' for h in bar),
        'crash': sum(h[1] == 'crash' for h in bar),
        'toms': toms,
        'sync': round(sync, 2),
        'loud': round(sum(h[2] for h in main) / max(1, len(main))),
        'fillish': toms >= 3 or sum(h[1] == 'snare' for h in bar) >= 8,
    }

def main(gmd, out):
    lib = []
    for r in csv.DictReader(open(os.path.join(gmd, 'info.csv'))):
        if r['time_signature'] != '4-4':
            continue
        bars = bars_of(hits_of(os.path.join(gmd, r['midi_filename'])))
        bars = [b for b in bars if b]                       # drop empty lead-in/out bars
        if not bars:
            continue
        style, _, sub = r['style'].partition('/')
        lib.append({'id': r['id'], 'drummer': r['drummer'], 'style': style, 'sub': sub,
                    'bpm': int(r['bpm']), 'type': r['beat_type'],
                    'bars': [{'hits': b, 'tags': tags(b)} for b in bars]})
    json.dump({'source': 'Groove MIDI Dataset v1.0.0, Google Magenta, CC BY 4.0',
               'grid': '16th steps, micro offset in 1/%d step' % MICRO, 'roles': ROLES,
               'performances': lib}, open(out, 'w'))
    nb = sum(len(p['bars']) for p in lib); nh = sum(len(b['hits']) for p in lib for b in p['bars'])
    print('performances', len(lib), 'bars', nb, 'hits', nh, 'packed ~%d KB at 3 B/hit + 4 B/bar' % ((nh * 3 + nb * 4) // 1024))

if __name__ == '__main__':
    main(sys.argv[1], sys.argv[2])
