#!/usr/bin/env python3
"""Round-trip check: every .bdg decodes back to exactly the curated hits (micro offsets clamped to ±12)."""
import json, struct, sys, glob, os
ROLES = ['kick', 'snare', 'rim', 'ch', 'oh', 'tom_lo', 'tom_mid', 'tom_hi', 'crash', 'ride']

def read_bar(d, o):
    rank, loud, flags, hand, drum, n = struct.unpack_from('<BBBBBB', d, o); o += 6
    hits = []
    for _ in range(n):
        a, v, m = struct.unpack_from('<BBb', d, o); o += 3
        hits.append([a >> 4, ROLES[a & 15], v, m])
    return hits, o

def main(sd, cur):
    grooves = json.load(open(cur))['grooves']; i = 0; bad = 0
    for f in sorted(glob.glob(os.path.join(sd, '*.bdg'))):
        d = open(f, 'rb').read()
        magic, ver, _, name, G, F, foff = struct.unpack_from('<4sHH24sHHI', d, 0)
        assert magic == b'BDG1' and ver == 1
        for g in range(G):
            gname, bpm, feel, hand, flags, drum, nb, off = struct.unpack_from('<24sHBBBBHI', d, 40 + 40 * g)
            src = grooves[i]; i += 1
            assert nb == len(src['bars']) and bpm == src['bpm']
            o = off
            for b in src['bars']:
                hits, o = read_bar(d, o)
                exp = [[s, r, max(1, min(127, v)), max(-12, min(12, m))] for s, r, v, m in b['hits']]
                bad += hits != exp
        o = foff
        for _ in range(F): _, o = read_bar(d, o)
        assert o == len(d), f
    assert i == len(grooves)
    print('grooves', i, 'bar mismatches', bad)
    return bad == 0

if __name__ == '__main__':
    sys.exit(0 if main(*sys.argv[1:3]) else 1)
