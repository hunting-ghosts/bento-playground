"""Verified 1.6.8 -> 1.7.1 address tables for M7 module sources compiled into m7core.bin (build_m7core.py translates the
source text with them; any other address-like token refuses the build unless it is in KEEP). GPL-3.0-or-later.
Evidence per entry (6 Dec 2026): H = map168 'high' (containing function identical modulo relocation), S = side-by-side
disassembly (tools/port171/sbs.py) identical over the shown span, V = vtable: all 8 slots map consistently and the
vtable word has exactly one reference in both images, L = identical literal-load context in both audio loops."""
FILTERS={
 0x0804e5e0:0x0804e660,  # S biquad designer (tbh over 7 types, identical)
 0x0804f2e0:0x08050100,  # S biquad process (map168 'low': short context; the body is identical)
 0x0804f7e0:0x08050600,  # S resonance map (7.5 x, table index, identical)
 0x080516a0:0x080527e0,  # H cutoff map
 0x08052500:0x08053ee0,  # H buffer L/R getter
 0x08052ec0:0x080548a0,  # H mono buffer
 0x08052f20:0x08054900,  # H silent check
 0x08052f40:0x08054920,  # H stereo buffers
 0x0805ba01:0x0805d601,  # H synth filter process (= m7core HOOKS stock 0)
 0x0805bb58:0x0805d758,  # H its 48000.0 literal (value checked)
 0x08082401:0x08085141,  # H sampler filter process (= m7core HOOKS stock 1)
 0x080a09a0:0x080a5f60,  # H smoother step
 0x080a2500:0x080a7ac0,  # S frames getter (5 instructions identical)
 0x080acb00:0x080b4ff0,  # V generic instrument vtable
 0x080ace3c:0x080b532c,  # V sampler root vtable
 0x080acec4:0x080b53b4,  # V third sample-instrument vtable
 0x2401d9d8:0x2401f6b8,  # L stock render counter (loaded into sb at 0808EA12 / 08091E72, same instruction context)
}
# bounds and hardware registers used as plain ranges / registers (not native objects)
KEEP={0x08040000,0x081e0000,0x20000400,0x20020000,0x24000400,0x24080000,0xc0000400,0xc8000000,0xe000ed14,0xe000ef5c,0xe000ef68,0xffffffff}
MAPS={'filters.c':FILTERS}
