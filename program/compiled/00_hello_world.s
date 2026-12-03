.arch armv8-a

.text
.p2align 2
.global main
.type main, %function
main:
    stp x29, x30, [sp, #-16]!
    mov x29, sp
.Lmain_0:
    movz w0, #0
    b .Lmain_epilogue
.Lmain_epilogue:
    ldp x29, x30, [sp], #16
    ret
.size main, .-main

.section .note.GNU-stack,"", %progbits
