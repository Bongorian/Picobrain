.section .rodata.boot_mark,"a"
.balign 4
.global boot_mark
.type boot_mark, STT_OBJECT
boot_mark:
.incbin "assets/boot-mark.rle565"
.size boot_mark, . - boot_mark
.global menu_mark
.type menu_mark, STT_OBJECT
menu_mark:
.incbin "assets/menu-mark.rle565"
.size menu_mark, . - menu_mark
.section .note.GNU-stack,""
