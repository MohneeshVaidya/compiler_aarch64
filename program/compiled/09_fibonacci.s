.arch armv8-a

.text
.p2align 2
.global fibonacci
.type fibonacci, %function
fibonacci:
    stp x29, x30, [sp, #-16]!
    mov x29, sp
    sub sp, sp, #48
.Lfibonacci_0:
    str w0, [sp, #0]
    movz x0, #0
    str x0, [sp, #8]
    movz x0, #1
    str x0, [sp, #16]
    movz w0, #0
    str w0, [sp, #24]
    b .Lfibonacci_1
.Lfibonacci_1:
    add x0, sp, #24
    ldr w1, [x0, #0]
    mov x0, sp
    ldr w0, [x0, #0]
    cmp w1, w0
    cset w0, lt
    cbz w0, .Lfibonacci_3
.Lfibonacci_2:
    add x0, sp, #8
    ldr x1, [x0, #0]
    add x0, sp, #16
    ldr x0, [x0, #0]
    add x0, x1, x0
    str x0, [sp, #32]
    add x1, sp, #8
    add x0, sp, #16
    ldr x0, [x0, #0]
    str x0, [x1, #0]
    add x1, sp, #16
    add x0, sp, #32
    ldr x0, [x0, #0]
    str x0, [x1, #0]
    add x2, sp, #24
    add x0, sp, #24
    ldr w1, [x0, #0]
    movz w0, #1
    add w0, w1, w0
    str w0, [x2, #0]
    b .Lfibonacci_1
.Lfibonacci_3:
    add x0, sp, #8
    ldr x0, [x0, #0]
    b .Lfibonacci_epilogue
.Lfibonacci_epilogue:
    add sp, sp, #48
    ldp x29, x30, [sp], #16
    ret
.size fibonacci, .-fibonacci

.text
.p2align 2
.global main
.type main, %function
main:
    stp x29, x30, [sp, #-16]!
    mov x29, sp
.Lmain_0:
    movz w0, #20
    bl fibonacci
    mov x1, x0
    movz x0, #6765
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
    ldp x29, x30, [sp], #16
    ret
.size main, .-main

.section .note.GNU-stack,"", %progbits
