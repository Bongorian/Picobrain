ENTRY(_start)
SECTIONS {
    . = 0x42000000;
    .entry : { KEEP(*(.entry)) }
    .text : { *(.text*) *(.rodata*) }
    .data : { *(.data*) . = ALIGN(4); }
    image_end = .;
    .bss (NOLOAD) : {
        . = ALIGN(64);
        bss_start = .;
        *(.bss*) *(COMMON)
        . = ALIGN(64);
        bss_end = .;
        . += 0x8000;
        stack_top = .;
    }
    ASSERT(stack_top <= 0x42400000, "firmware overlaps heap")
    /DISCARD/ : { *(.ARM.exidx*) *(.ARM.extab*) *(.comment*) }
}
