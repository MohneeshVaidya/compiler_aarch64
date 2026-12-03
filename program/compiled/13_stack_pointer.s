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
    movz x0, #41
    str x0, [sp, #0]
    mov x0, sp
    str x0, [sp, #8]
    add x0, sp, #8
    ldr x2, [x0, #0]
    add x0, sp, #8
    ldr x0, [x0, #0]
    ldr x1, [x0, #0]
    movz x0, #1
    add x0, x1, x0
    str x0, [x2, #0]
    mov x0, sp
    ldr x1, [x0, #0]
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
