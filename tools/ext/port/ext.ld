/* Playground extension image: SRAM4 38000000, 64 KB, header first. exp38: the extension's zero-initialised
   working memory (.bss) lives in SDRAM: the top 64 KB of the native M4 bump heap (C7FF0000..C8000000), which init
   (playground.c xram_reserve) takes off the heap by lowering its end word (3000004C cursor, 30000048 end; the end is
   written only by the heap's own setup 08104D50 at boot and read only by the allocator 08104DB4). */
MEMORY { sram4 (rwx) : ORIGIN = 0x38000000, LENGTH = 64K - 16  /* exp28: the last 16 bytes are the Drummer's Undo gate word (port/ext_ui.c undo_gate) */
         xram (rw)   : ORIGIN = 0xC7FC0000, LENGTH = 256K   /* exp3m: 256 KB (nav2 overlay; exp54: 192 KB) (exp45: 128 KB at C7FE0000) for the growing overlay buffer */
         ovlvma (rx) : ORIGIN = 0x38000000, LENGTH = 2M }   /* exp39: the slot's addresses (inside sram4; checked by the ASSERT and build_ext.py) */
SECTIONS {
 .header : { KEEP(*(.ext_header)) } > sram4
 .text : { *(EXCLUDE_FILE(*_trackfx.o *_drumsyn.o *_chordedit.o) .text*) *(EXCLUDE_FILE(*_trackfx.o *_drumsyn.o) .rodata*) } > sram4   /* exp54: page objects -> their overlays */
 .data : { *(.data*) . = ALIGN(4); } > sram4
 __ext_end = .;
 __ext_bss_end = .;            /* nothing zeroed in SRAM4 by the loader */
 /* exp39: the overlay slot (__slot..__slot_end = 3800FFF0, set by build_ext.py): FX pictures and Stepper's view code are
    linked there, loaded from \Playground\ext_ovl.bin (ovl.c). Their load addresses are only file positions. */
 ASSERT(__ext_end <= __slot, "the resident part runs into the overlay slot")
 .ovl_fx __slot : AT (0x60000000) { *(.ovl.fx) *(.ovl.fx.*) } > ovlvma      /* both at the slot address: lld has no */
 .ovl_stp __slot : AT (0x60100000) { *(.ovl.stp) *(.ovl.stp.*) } > ovlvma   /* OVERLAY region support - linked with --no-check-sections */
 .ovl_drm __slot : AT (0x60200000) { *(.ovl.drm) *(.ovl.drm.*) } > ovlvma
 .ovl_euc __slot : AT (0x60300000) { *(.ovl.euc) *(.ovl.euc.*) } > ovlvma   /* exp43: melodic Euclid rows (eucview.c); exp44 + melodic Steps (msteps.c) */
 .ovl_chd __slot : AT (0x60400000) { *(.ovl.chd) *(.ovl.chd.*) *_chordedit.o(.text .text.*) } > ovlvma   /* exp44: the Chord view look (chordview.c); p171: + the chord editor's code (chordedit.c; its constants stay resident) */
 .ovl_arr __slot : AT (0x60500000) { *(.ovl.arr) *(.ovl.arr.*) } > ovlvma   /* exp48: the Song page Arrange view (arrange.c) */
 .ovl_arp __slot : AT (0x60600000) { *(.ovl.arp) *(.ovl.arp.*) } > ovlvma   /* exp48: its drawing */
 .ovl_msd __slot : AT (0x60700000) { *(.ovl.msd) *(.ovl.msd.*) } > ovlvma   /* exp51: Multisample dashboard graphs (msdash.c) */
 .ovl_mst __slot : AT (0x60800000) { *(.ovl.mst) *(.ovl.mst.*) } > ovlvma   /* exp52: melodic Steps (msteps.c) */
 .ovl_tfx __slot : AT (0x60900000) { *(.ovl.tfx) *(.ovl.tfx.*) *_trackfx.o(.text .text.* .rodata .rodata.*) } > ovlvma   /* exp54: the Track FX page (trackfx.c) */
 .ovl_dsy __slot : AT (0x60a00000) { *(.ovl.dsy) *(.ovl.dsy.*) *_drumsyn.o(.text .text.* .rodata .rodata.*) } > ovlvma   /* exp54: the drum synth edit page (drumsyn.c) */
 .ovl_nav __slot : AT (0x60c00000) { *(.ovl.nav) *(.ovl.nav.*) } > ovlvma   /* exp3m: nav2 (the 2:8 level, nav2.c) */
 .ovl_boot __slot : AT (__slot) { *(.ovl.boot) *(.ovl.boot.*) } > ovlvma   /* p171 Testmodus: boot-only code IN ext.bin at the slot (playground.c; empty without TESTMODUS) */
 __boot_end = __slot + SIZEOF(.ovl_boot);
 .ovl_tst __slot : AT (0x60b00000) { *(.ovl.tst) *(.ovl.tst.*) } > ovlvma   /* p171 Testmodus: the test recorder (tools/port171/testmodus/rec.c; empty without TESTMODUS) */
 .bss (NOLOAD) : { __xbss_start = .; *(.bss*) *(COMMON) . = ALIGN(4); __xbss_end = .; } > xram
 /DISCARD/ : { *(.ARM.exidx*) *(.ARM.extab*) *(.comment*) }
}
