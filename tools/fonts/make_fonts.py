#!/usr/bin/env python3
"""exp37 font sets for the Settings "Font" row: mcufont RLE v4 fonts packed as \\Playground\\fonts\\<Family>.pgf.

Pipeline per family and tier (24, bold 24, 58, 14 = the four stock Rajdhani descriptors, docs/ADDRESS_MAP.md exp30/exp36):
  mcufont import_ttf <ttf> <px>  ->  filter 32-126 160-255  ->  box normalised to the stock tier's height / baseline
  (+ width-0 glyphs for chars 0..13 as stock has)  ->  rlefont_optimize  ->  rlefont_export (.c)  ->  parsed into one
  relocatable blob (format below). The encoder is github.com/mcufont/mcufont (MIT), built from source:
  `make mcufont` in encoder/ (the unit-test target needs cxxtestgen; not needed).

Blob (little endian, 4-byte aligned, loaded by tools/ext/port/fonts.c):
  0  'PGF1'   4 format 1   8 total size   12 CRC32 of bytes 16..size   16 font count (4)   20 reloc count
  24 font offsets[4] (order: medium 24, bold 24, medium 58, medium 14 = font table slots 0, 1, 2, 3)
  40 reloc offsets[reloc count] (each: offset of a 32-bit word holding a blob offset; the loader adds the load address)
  then per font: mf_rlefont_s (48 bytes, function pointers 0: the loader copies them from the stock descriptor),
  names, dictionary data / offsets, char ranges (12 bytes each), glyph offsets / data.
Font binaries are generated files: never in Git.
"""
import argparse, binascii, re, struct, subprocess, sys, tempfile
from pathlib import Path

# stock tiers (1.6.8 font table 300000CC slots 0..3): name, height, baseline y, line height
TIERS = [('24', 26, 21, 31), ('B24', 27, 21, 31), ('58', 63, 51, 74), ('14', 15, 12, 18)]
FAMILIES = {
    # family: [(ttf, px) per tier in TIERS order]
    'Inter':  [('Inter-Regular.ttf', 21), ('Inter-SemiBold.ttf', 21), ('Inter-Regular.ttf', 51), ('Inter-Regular.ttf', 12)],
    'Barlow': [('Barlow-Regular.ttf', 23), ('Barlow-SemiBold.ttf', 23), ('Barlow-Regular.ttf', 56), ('Barlow-Regular.ttf', 13)],
    'Geist':  [('Geist-400.ttf', 21), ('Geist-600.ttf', 21), ('Geist-400.ttf', 51), ('Geist-400.ttf', 12)],
}

def load_dat(p):
    head, dicts, glyphs = {}, [], []
    for line in Path(p).read_text().splitlines():
        if line.startswith('DictEntry '): dicts.append(line)
        elif line.startswith('Glyph '):
            _, chars, width, data = line.split(' ')
            glyphs.append([[int(c) for c in chars.split(',')], int(width), data])
        elif line.strip():
            k, v = line.split(' ', 1); head[k] = v
    return head, dicts, glyphs

def save_dat(p, head, dicts, glyphs):
    out = ['Version 1'] + ['%s %s' % (k, head[k]) for k in ('FontName', 'MaxWidth', 'MaxHeight', 'BaselineX', 'BaselineY',
                                                           'LineHeight', 'Flags', 'RandomSeed')]
    out += dicts + ['Glyph %s %d %s' % (','.join(map(str, c)), w, d) for c, w, d in glyphs]
    Path(p).write_text('\n'.join(out) + '\n')

def normalise(head, glyphs, height, base_y, line_h):
    """Re-box every glyph to the stock tier's height and baseline (rows outside are cut, counted)."""
    W, H, by = int(head['MaxWidth']), int(head['MaxHeight']), int(head['BaselineY'])
    clipped = {}
    out = []
    for chars, width, data in glyphs:
        rows = [data[r * W:(r + 1) * W] for r in range(H)]
        new = []
        for r2 in range(height):
            r = r2 - base_y + by
            new.append(rows[r] if 0 <= r < H else '0' * W)
        lost = sum(1 for r in range(H) if not (0 <= r - by + base_y < height) and rows[r].strip('0'))
        if lost: clipped[''.join(chr(c) for c in chars)] = lost
        out.append([chars, width, ''.join(new)])
    out.insert(0, [list(range(14)), 0, '0' * (W * height)])   # stock: width-0 glyphs for chars 0..13
    head.update(MaxHeight=str(height), BaselineY=str(base_y), LineHeight=str(line_h))
    return out, clipped

def parse_c(text):
    """Arrays and the rlefont struct from an rlefont_export .c file."""
    arrays = {}
    for m in re.finditer(r'static const (uint8_t|uint16_t) (\w+)\[\d*\] (?:PROGMEM )?= \{(.*?)\};', text, re.S):
        vals = [int(v, 0) for v in re.findall(r'0x[0-9a-fA-F]+|\d+', re.sub(r'/\*.*?\*/', '', m.group(3), flags=re.S))]
        arrays[m.group(2)] = (m.group(1), vals)
    rng = re.search(r'char_ranges\[\] = \{(.*?)\};', text, re.S).group(1)
    ranges = [(int(a), int(b), c, d) for a, b, c, d in re.findall(r'\{(\d+), (\d+), (\w+), (\w+)\}', rng)]
    st = re.search(r'const struct mf_rlefont_s \w+ = \{(.*?)\n\};', text, re.S).group(1)
    st = re.sub(r'/\*.*?\*/', '', st)
    toks = [t.strip() for t in st.replace('{', ',').replace('}', ',').split(',') if t.strip()]
    # full, short, width, height, minadv, maxadv, bx, by, lh, flags, fallback, &w, &r, version, dd, do, rle, dict, nranges, ranges
    full, short = toks[0].strip('"'), toks[1].strip('"')
    nums = [int(t) for t in toks[2:11]]
    ver, dd, do, rle, dic, nr = int(toks[13]), toks[14], toks[15], int(toks[16]), int(toks[17]), int(toks[18])
    assert ver == 4 and nr == len(ranges)
    return dict(full=full, short=short, nums=nums, dd=arrays[dd][1], do=arrays[do][1], rle=rle, dic=dic,
                ranges=[(a, b, arrays[c][1], arrays[d][1]) for a, b, c, d in ranges])

class Blob:
    def __init__(s): s.b = bytearray(); s.relocs = []
    def align(s, n=4):
        while len(s.b) % n: s.b.append(0)
    def put(s, data, align=4):
        s.align(align); o = len(s.b); s.b += data; return o

def pack(fonts):
    hdr = 40
    blob = Blob(); blob.b = bytearray(hdr)  # header, reloc table appended at the front later
    offs = []
    for f in fonts:
        so = blob.put(bytes(48)); offs.append(so)
        fn = blob.put(f['full'].encode() + b'\0', 1); sn = blob.put(f['short'].encode() + b'\0', 1)
        dd = blob.put(bytes(f['dd']) or b'\0', 4); do = blob.put(struct.pack('<%dH' % len(f['do']), *f['do']), 4)
        rtab = blob.put(bytes(12 * len(f['ranges'])))
        for i, (first, count, go, gd) in enumerate(f['ranges']):
            goo = blob.put(struct.pack('<%dH' % len(go), *go), 4); gdo = blob.put(bytes(gd), 4)
            struct.pack_into('<HHII', blob.b, rtab + 12 * i, first, count, goo, gdo)
            blob.relocs += [rtab + 12 * i + 4, rtab + 12 * i + 8]
        n = f['nums']
        struct.pack_into('<IIBBBBbBBBHHII', blob.b, so, fn, sn, *n[:9], 0, 0, 0)
        struct.pack_into('<B3xIIBBBxI', blob.b, so + 28, 4, dd, do, f['rle'], f['dic'], len(f['ranges']), rtab)
        blob.relocs += [so, so + 4, so + 32, so + 36, so + 44]
    blob.align()
    # move everything up by the reloc table size
    shift = 4 * len(blob.relocs)
    body = bytearray(blob.b[hdr:])
    def fix(o): return o + shift
    out = bytearray(hdr + shift) + body
    for r in blob.relocs:
        v = struct.unpack_from('<I', out, fix(r))[0]
        struct.pack_into('<I', out, fix(r), fix(v))
    struct.pack_into('<4sIIIII4I', out, 0, b'PGF1', 1, len(out), 0, len(fonts), len(blob.relocs), *[fix(o) for o in offs])
    for i, r in enumerate(blob.relocs): struct.pack_into('<I', out, hdr + 4 * i, fix(r))
    struct.pack_into('<I', out, 12, binascii.crc32(bytes(out[16:])) & 0xFFFFFFFF)
    return bytes(out)

def build_family(name, mcufont, ttfdir, work, iters):
    fonts, report = [], []
    for (tier, h, by, lh), (ttf, px) in zip(TIERS, FAMILIES[name]):
        src = Path(ttfdir) / ttf
        dat = Path(work) / ('%s_%s.dat' % (name, tier))
        tmp_ttf = Path(work) / ('%s_%s.ttf' % (name, tier))
        tmp_ttf.write_bytes(src.read_bytes())
        subprocess.run([mcufont, 'import_ttf', str(tmp_ttf), str(px)], check=True, capture_output=True)
        Path(str(tmp_ttf)[:-4] + str(px) + '.dat').rename(dat)
        subprocess.run([mcufont, 'filter', str(dat), '32-126', '160-255'], check=True, capture_output=True)
        head, dicts, glyphs = load_dat(dat)
        glyphs, clipped = normalise(head, glyphs, h, by, lh)
        head['FontName'] = '%s %s %d' % (name, 'SemiBold' if tier == 'B24' else 'Regular', px)
        save_dat(dat, head, dicts, glyphs)
        subprocess.run([mcufont, 'rlefont_optimize', str(dat), str(iters)], check=True, capture_output=True)
        cfile = Path(work) / ('%s_%s.c' % (name, tier))
        subprocess.run([mcufont, 'rlefont_export', str(dat), str(cfile)], check=True, capture_output=True)
        f = parse_c(cfile.read_text())
        f['short'] = '%s_%s' % (name, tier)
        fonts.append(f)
        report.append('%s %s: %s %dpx, box %dx%d, baseline %d, clipped %s' % (name, tier, ttf, px, f['nums'][0],
                      f['nums'][1], f['nums'][5], clipped or 'none'))
    return pack(fonts), report

if __name__ == '__main__':
    ap = argparse.ArgumentParser()
    ap.add_argument('--mcufont', required=True); ap.add_argument('--ttf', required=True, help='dir with the TTFs')
    ap.add_argument('--out', required=True); ap.add_argument('--iters', type=int, default=10)
    ap.add_argument('--family', action='append')
    a = ap.parse_args()
    Path(a.out).mkdir(parents=True, exist_ok=True)
    for fam in a.family or list(FAMILIES):
        with tempfile.TemporaryDirectory() as w:
            blob, rep = build_family(fam, a.mcufont, a.ttf, w, a.iters)
        (Path(a.out) / (fam + '.pgf')).write_bytes(blob)
        print('\n'.join(rep)); print(fam, len(blob), 'bytes')
