.section .rodata.boot_mark,"a"
.balign 4
.global boot_mark
.type boot_mark, STT_OBJECT
boot_mark:
.incbin "assets/boot-mark.rgb565"
.size boot_mark, . - boot_mark
.section .note.GNU-stack,""
