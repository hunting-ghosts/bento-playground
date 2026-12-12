"""Run 15 item C step 1 (13 Nov 2026): the shared native SectionGroup and footer tab in the Clean look.

Constant-only patches found by the shared-blocks study (docs/port-1.6.8/SHARED_BLOCKS_STUDY.md,
research/display_emulator/shared_blocks/clean_patch.py), plus the bottom separator (no dividing lines).
Same offsets and stock halfwords on 1.6.1 and 1.6.8; this directory is not translated by make_tree, so both
versions' function addresses are listed here. Every site is checked against its stock halfword (hash guard of the
build: exact stock and K16 reversal), one Thumb-16 halfword each, reversible.
Pages: every SectionGroup page (Settings and the other GenericProperties pages 23/24, 03, 12, 1C, 1D, 1E, 26, 2C);
the footer tab change reaches every footer."""
FN={161:dict(tick=0x0816FABC,sg_ctor=0x08170964,sg_setrect=0x081706C4,tab_paint=0x08180790,sg_vt=0x081B2884,walk=0x0816F9E8),
    168:dict(tick=0x08171C1C,sg_ctor=0x08172AC4,sg_setrect=0x08172824,tab_paint=0x081829CC,sg_vt=0x081B5764,walk=0x08171B48)}
SITES=[ # (function, offset, stock halfword, new halfword, what)
 ('sg_ctor',0xD0,0x23F2,0x23A6,'section selection frame colour F2 (white) -> A6 (frame A; run 18: the owner\'s lighter ~(110,118,120) instead of F3 (59,65,66))'),
 ('sg_ctor',0xDE,0x2302,0x2301,'section selection frame width 2 -> 1 (path A)'),
 ('sg_ctor',0x17E,0x2302,0x2301,'section selection frame width 2 -> 1 (path B)'),
 ('sg_ctor',0x106,0x25F3,0x25F1,'section title box fill/border and title label ground F3 -> F1 (no grey title bar)'),
 ('sg_setrect',0xFC,0x2300,0x2301,'bottom separator Box (+358) stays hidden (+388 = 1; owner: no dividing lines)'),
 ('tab_paint',0xDC,0x3B04,0x3B01,'selected footer tab: upper bar offset 4 -> 1'),
 ('tab_paint',0xE8,0x2304,0x2301,'selected footer tab: bar height 4 -> 1'),
]
# Run 20 (14 Nov; docs/port-1.6.8/RUN20_COORDINATOR.md): the Tracks footer was crammed since it has the view
# toggles "Tracks | Track FX" (slots 4/5 from x 799), which covered the native "Sample Pool: n CPU: n%" label.
# Maintainer: Sample Pool moves to the Settings page (playground_ui.c pg_sg_walk), the footer keeps "CPU: n%" (one space),
# and name / key / CPU / the "Tracks" toggle stand at equal gaps (fx_ui.c tracks_footer_layout moves the labels from
# their rendered text widths). 1.6.8 only (1.6.1 has no toggles there). The native footer label 2 is written only by
# the Tracks view (0816282C: snprintf(buf, 32, fmt, pool, cpu)); the format string has no other reference.
# (address, stock bytes, new bytes, what); constants only, each exactly reversible.
FOOTER168=[
 (0x0818F1B4,b'Sample Pool: %d CPU: %2d%%\0'.hex(),b'CPU: %d%%'.ljust(27,b'\0').hex(),
  'Tracks footer readout format "Sample Pool: %d CPU: %2d%%" -> "CPU: %d%%" (the pool moves to Settings)'),
 (0x08162920,'2b46','0346','Tracks footer readout: the CPU value is the first argument (mov r3,r5 -> mov r3,r0; r0 = CPU, also at [sp])'),
 (0x08181CE0,'c7f5a073','c7f1f503','Tracks footer title width cap 0x140+1-x -> 0xF5+1-x (315 -> 240; header apply 08181C7C)'),
]
# 1.7.1 (6 Dec, package 1): SectionGroup setrect (vtable slot 8, 08179F14) grew; the bottom separator store
# (movs r3,#0; strb.w r3,[r5,#0x388]) sits at +0x10A instead of +0xFC (side-by-side 08172916 / 0817A014).
SITE_OFFSET_FIX={171:{('sg_setrect',0xFC):0x10A}}
def m4(fw,base,BASE,put,uu):
    import struct
    if fw>=168:
        for at,old,new,what in FOOTER168:
            assert base[at-BASE:at-BASE+len(old)//2].hex()==old,'%08X: stock %s expected'%(at,old)
            put(at,bytes.fromhex(new),'Run 20: '+what)
    a=FN[168 if fw>=168 else fw] # 1.7.1: the translated tree holds the 1.7.1 addresses in the 168 entry (map168)
    for fn,off,old,new,what in SITES:
        at=a[fn]+SITE_OFFSET_FIX.get(fw,{}).get((fn,off),off)
        assert struct.unpack_from('<H',base,at-BASE)[0]==old,'%s+%X: stock %04X expected'%(fn,off,old)
        put(at,struct.pack('<H',new),'Run 15 Clean SectionGroup/footer: '+what)
    # Step 2: the SectionGroup tick (slot 0) and walk (slot 2, default = the shared tree walker) go through
    # pg_sg_tick / pg_sg_walk (playground_ui.c), which chain to the native functions.
    for n,native,fn,what in ((0,a['tick'],'pg_sg_tick','small upper-case titles, small dim labels'),(2,a['walk'],'pg_sg_walk','switch pills')):
        slot=a['sg_vt']+n*4
        assert struct.unpack_from('<I',base,slot-BASE)[0]==native|1,'SectionGroup slot %d'%n
        put(slot,struct.pack('<I',uu[fn]|1),'Run 15 Clean SectionGroup: '+fn+' ('+what+')')
    if fw>=168:
        # Run 20: slot 1 (paint: the generic paint of the children, 08171C4C) through pg_sg_paint, which chains to it and
        # then draws the Settings page's Sample Pool readout (playground_ui.c). Slot 2 (walk) is not part of a paint pass.
        slot=a['sg_vt']+4
        assert struct.unpack_from('<I',base,slot-BASE)[0]==0x08171C4C|1,'SectionGroup slot 1'
        put(slot,struct.pack('<I',uu['pg_sg_paint']|1),'Run 20: SectionGroup paint -> pg_sg_paint (Settings: Sample Pool readout)')
