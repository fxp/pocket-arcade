.section .rodata.assets,"a"
.balign 4
.global scenes, palette, glyphs
scenes:
.incbin "build/scene0.bin"
.incbin "build/scene1.bin"
.incbin "build/scene2.bin"
.incbin "build/scene3.bin"
palette:
.incbin "build/palette.bin"
glyphs:
.incbin "build/font.bin"

.section .note.GNU-stack,"",%progbits
