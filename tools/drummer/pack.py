#!/usr/bin/env python3
"""Pack the curated groove library into Bento Drummer SD files (format: FORMAT.md).
  python3 pack.py LIBRARY_V1.json LIB.json OUT_DIR"""
import json, os, struct, sys, collections
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from curate_v3 import norm_factors   # v3: fills get the same per-recording velocity normalisation as the grooves

ROLES = ['kick', 'snare', 'rim', 'ch', 'oh', 'tom_lo', 'tom_mid', 'tom_hi', 'crash', 'ride']
FEEL = {'8ths': 0, '16ths': 1, 'Shuffle': 2, '?': 0}
HAND = {'ch': 0, 'oh': 1, 'ride': 2, 'crash': 3, '-': 0}
NICE = {'hiphop': 'Hip-hop', 'neworleans': 'New Orleans', 'afrocuban': 'Afro-Cuban', 'afrobeat': 'Afrobeat'}

def cx(t):   # complexity used for ranking inside a groove
    return (t['kick'] + t['snare']) + 0.5 * t['hats'] + 1.5 * t['ghosts'] + 6 * t['sync']

def bar_bytes(hits, tags, rank, drummer=0):
    flags = (1 if tags['fillish'] else 0) | (2 if any(h[0] == 0 and h[1] == 'crash' for h in hits) else 0)
    hs = [h for h in hits][:255]
    out = struct.pack('<BBBBBB', rank, min(255, tags['loud'] * 2), flags, HAND.get(tags['hand'], 0), drummer, len(hs))
    for s, r, v, o in hs:
        out += struct.pack('<BBb', (s << 4) | ROLES.index(r), max(1, min(127, v)), max(-12, min(12, o)))
    return out

def ranks(bars):
    order = sorted(range(len(bars)), key=lambda i: cx(bars[i]['tags']))
    r = [0] * len(bars)
    for pos, i in enumerate(order): r[i] = round(255 * pos / max(1, len(bars) - 1))
    return r

def main(cur_path, lib_path, out):
    cur = json.load(open(cur_path))['grooves']; lib = json.load(open(lib_path))['performances']
    os.makedirs(out, exist_ok=True)
    by_style = collections.OrderedDict()
    for g in cur: by_style.setdefault(g['style'], []).append(g)
    total = 0
    for n, (st, gs) in enumerate(by_style.items(), 1):
        fills = []
        for p in lib:
            if p['style'] != st or p['type'] != 'fill': continue
            f = norm_factors([h for b in p['bars'] for h in b['hits']])
            for b in p['bars']:
                if b['tags']['hits'] >= 6:
                    fills.append((int(p['drummer'][7:]), dict(b, hits=[[s_, r, max(1, min(127, round(v * f.get(r, 1.0)))), o] for s_, r, v, o in b['hits']])))
        fills = fills[:255]
        body, table = b'', b''
        head_len = 4 + 2 + 2 + 24 + 2 + 2 + 4
        table_len = 40 * len(gs)
        off = head_len + table_len
        for g in gs:
            rk = ranks(g['bars'])
            blob = b''.join(bar_bytes(b['hits'], b['tags'], r) for b, r in zip(g['bars'], rk))
            name = g['name'].encode('ascii', 'replace')[:23]
            flags = (1 if g.get('half') else 0)
            table += struct.pack('<24sHBBBBHII', name, g['bpm'], FEEL.get(g['feel'], 0), HAND.get(g['hand'], 0), flags,
                                 int(g['drummer'][7:]), len(g['bars']), off + len(body), 0)
            body += blob
        fill_off = off + len(body)
        fblob = b''.join(bar_bytes(b['hits'], dict(b['tags'], hand='-'), 255, d) for d, b in fills)
        style_name = NICE.get(st, st.title()).encode()[:23]
        head = struct.pack('<4sHH24sHHI', b'BDG1', 1, 0, style_name, len(gs), len(fills), fill_off)
        data = head + table + body + fblob
        path = os.path.join(out, f'{n:02d}_{NICE.get(st, st.title()).replace(" ", "_")}.bdg')
        open(path, 'wb').write(data); total += len(data)
        print(f'{os.path.basename(path):24s} grooves {len(gs):2d} fills {len(fills):3d} {len(data)/1024:6.1f} KB')
    open(os.path.join(out, 'CREDITS.txt'), 'w').write(
        'Grooves derived from the Groove MIDI Dataset v1.0.0 by Google LLC (Magenta),\n'
        'licensed CC BY 4.0: https://magenta.tensorflow.org/datasets/groove\n'
        'Converted (bar-cut, quantized with micro offsets, velocities normalised per recording, re-tagged) for Bento Playground Drummer.\n')
    print(f'total {total/1024:.1f} KB')

if __name__ == '__main__':
    main(*sys.argv[1:4])
