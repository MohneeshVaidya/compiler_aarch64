.arch armv8-a

.text
.p2align 2
.global main
.type main, %function
main:
    stp x29, x30, [sp, #-16]!
    mov x29, sp
    sub sp, sp, #16
.Lmain_0:
    mov x0, sp
    mov x1, x0
    movz x0, #20
    str x0, [x1, #0]
    mov x0, sp
    add x1, x0, #8
    movz x0, #22
    str x0, [x1, #0]
    mov x0, sp
    ldr x1, [x0, #0]
    mov x0, sp
    add x0, x0, #8
    ldr x0, [x0, #0]
    add x1, x1, x0
    movz x0, #42
    cmp x1, x0
    cset w0, eq
    cbz w0, .Lmain_2
.Lmain_1:
    movz w0, #0
    b .Lmain_epilogue
.Lmain_2:
    movz w0, #1
    b .Lmain_epilogue
.Lmain_3:
    b .Lmain_3
.Lmain_epilogue:
    add sp, sp, #16
    ldp x29, x30, [sp], #16
    ret
.size main, .-main

.section .note.GNU-stack,"", %progbits
