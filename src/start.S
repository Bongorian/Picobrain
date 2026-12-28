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
    mov r6, #0
    mov r7, #0
    mov r8, #0
    mov r9, #0
    mov r10, #0
    mov r11, #0
    mov r12, #0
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
    /* Both regions start and end on 64-byte boundaries. */
    cmp r3, r4
    stmialo r3!, {r5-r12}
    blo clear_ram
    bx lr
