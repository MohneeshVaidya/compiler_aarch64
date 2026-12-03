.arch armv8-a

.text
.p2align 2
.global main
.type main, %function
main:
    stp x29, x30, [sp, #-16]!
    mov x29, sp
    sub sp, sp, #32
.Lmain_0:
    movz w0, #20
    str w0, [sp, #0]
    movz w0, #6
    str w0, [sp, #4]
    mov x0, sp
    ldr w1, [x0, #0]
    add x0, sp, #4
    ldr w0, [x0, #0]
    add w0, w1, w0
    str w0, [sp, #8]
    mov x0, sp
    ldr w1, [x0, #0]
    add x0, sp, #4
    ldr w0, [x0, #0]
    sub w0, w1, w0
    str w0, [sp, #12]
    mov x0, sp
    ldr w1, [x0, #0]
    add x0, sp, #4
    ldr w0, [x0, #0]
    mul w0, w1, w0
    str w0, [sp, #16]
    mov x0, sp
    ldr w1, [x0, #0]
    add x0, sp, #4
    ldr w0, [x0, #0]
    sdiv w0, w1, w0
    str w0, [sp, #20]
    mov x0, sp
    ldr w2, [x0, #0]
    add x0, sp, #4
    ldr w1, [x0, #0]
    sdiv w0, w2, w1
    msub w0, w0, w1, w2
    str w0, [sp, #24]
    add x0, sp, #8
    ldr w1, [x0, #0]
    add x0, sp, #12
    ldr w0, [x0, #0]
    add w1, w1, w0
    add x0, sp, #16
    ldr w0, [x0, #0]
    add w1, w1, w0
    add x0, sp, #20
    ldr w0, [x0, #0]
    add w1, w1, w0
    add x0, sp, #24
    ldr w0, [x0, #0]
    add w0, w1, w0
    str w0, [sp, #28]
    add x0, sp, #28
    ldr w1, [x0, #0]
    movz w0, #165
    cmp w1, w0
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
    add sp, sp, #32
    ldp x29, x30, [sp], #16
    ret
.size main, .-main

.section .note.GNU-stack,"", %progbits
