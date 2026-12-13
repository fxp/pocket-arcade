.syntax unified
.cpu arm7tdmi
.arm
.section .text.boot,"ax"
.global _start
_start:
    b reset
    .space 188
reset:
    ldr sp, =0x03007e00
    bl main
    b .

.section .note.GNU-stack,"",%progbits
