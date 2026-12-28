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
    .dma 0x42d00000 (NOLOAD) : {
        dma_section_start = .;
        *(.dma)
        . = ALIGN(64);
        dma_section_end = .;
    }
    ASSERT(dma_section_end <= 0x42f00000, "DMA buffers overlap cartridge metadata")
    /DISCARD/ : { *(.ARM.exidx*) *(.ARM.extab*) *(.comment*) }
}
