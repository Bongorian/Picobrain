.syntax unified
.cpu arm926ej-s
.arm
.section .entry,"ax"
.global _start
_start:
    b reset
    .space 32
    .word 0x016f2818
    .word _start
    .word image_end

reset:
    msr cpsr_c, #0xd3
    ldr sp, =stack_top
    ldr r3, =bss_start
    ldr r4, =bss_end
    mov r5, #0
    bl clear_ram
    ldr r3, =dma_section_start
    ldr r4, =dma_section_end
    bl clear_ram
    /* Start with only I-cache. The optional RAM cache is set up after the splash. */
    mcr p15, 0, r5, c7, c5, 0
    mrc p15, 0, r3, c1, c0, 0
    orr r3, r3, #0x1000
    mcr p15, 0, r3, c1, c0, 0
    bl brain_main
2:  b 2b

clear_ram:
    cmp r3, r4
    strlo r5, [r3], #4
    blo clear_ram
    bx lr
