/* Playground M7 extension image: ITCM 00008000, 32 KB including bss (the low 32 KB of ITCM stay unused). Header first. */
MEMORY { itcm (rwx) : ORIGIN = 0x00008000, LENGTH = 32K }
SECTIONS {
 .header : { KEEP(*(.m7_header)) } > itcm
 .text : { *(.text*) *(.rodata*) } > itcm
 .data : { *(.data*) . = ALIGN(4); } > itcm
 __m7_end = .;
 .bss (NOLOAD) : { *(.bss*) *(COMMON) . = ALIGN(4); } > itcm
 __m7_bss_end = .;
 /DISCARD/ : { *(.ARM.exidx*) *(.ARM.extab*) *(.comment*) }
}
