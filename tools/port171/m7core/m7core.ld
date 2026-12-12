/* Playground M7 core image (format 2): linked at C1000000 (the CODE region, 128 KB incl. bss), header first; an optional
   hot segment (.itcm* input sections) runs from ITCM 00008000 and is stored in the image right after .data
   (the loader copies it). Design: docs/port-1.7.1/M7CORE.md. */
MEMORY { code (rwx) : ORIGIN = 0xC1000000, LENGTH = 128K
         itcm (rwx) : ORIGIN = 0x00008000, LENGTH = 32K }
SECTIONS {
 .header : { KEEP(*(.m7_header)) } > code
 .text : { *(.text*) *(.entry*) *(.rt2code*) *(.sync_process*) *(.sync_control*) *(.rodata*) . = ALIGN(4); __m7init_start = .; KEEP(*(.m7init)) __m7init_end = .; KEEP(*(.m7test)) } > code
 .data : { *(.data*) . = ALIGN(4); } > code
 .itcm : { *(.itcm*) . = ALIGN(4); } > itcm AT > code
 __itcm_lma = LOADADDR(.itcm);
 __itcm_size = SIZEOF(.itcm);
 __m7_end = LOADADDR(.itcm) + SIZEOF(.itcm);
 .bss __m7_end (NOLOAD) : { *(.bss*) *(COMMON) . = ALIGN(4); } > code
 __m7_bss_end = .;
 /DISCARD/ : { *(.ARM.exidx*) *(.ARM.extab*) *(.comment*) }
}
