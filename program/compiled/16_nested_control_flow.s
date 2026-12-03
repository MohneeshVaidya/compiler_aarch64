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
    movz w0, #0
    str w0, [sp, #0]
    movz w0, #1
    str w0, [sp, #4]
    b .Lmain_1
.Lmain_1:
    add x0, sp, #4
    ldr w1, [x0, #0]
    movz w0, #3
    cmp w1, w0
    cset w0, le
    cbz w0, .Lmain_4
.Lmain_2:
    movz w0, #1
    str w0, [sp, #8]
    b .Lmain_5
.Lmain_3:
    add x2, sp, #4
    add x0, sp, #4
    ldr w1, [x0, #0]
    movz w0, #1
    add w0, w1, w0
    str w0, [x2, #0]
    b .Lmain_1
.Lmain_4:
    mov x0, sp
    ldr w1, [x0, #0]
    movz w0, #28
    cmp w1, w0
    cset w0, eq
    cbz w0, .Lmain_13
.Lmain_5:
    add x0, sp, #8
    ldr w1, [x0, #0]
    movz w0, #4
    cmp w1, w0
    cset w0, le
    cbz w0, .Lmain_8
.Lmain_6:
    add x0, sp, #4
    ldr w1, [x0, #0]
    add x0, sp, #8
    ldr w0, [x0, #0]
    add w2, w1, w0
    movz w1, #2
    sdiv w0, w2, w1
    msub w1, w0, w1, w2
    movz w0, #0
    cmp w1, w0
    cset w0, eq
    cbz w0, .Lmain_10
.Lmain_7:
    add x2, sp, #8
    add x0, sp, #8
    ldr w1, [x0, #0]
    movz w0, #1
    add w0, w1, w0
    str w0, [x2, #0]
    b .Lmain_5
.Lmain_8:
    b .Lmain_3
.Lmain_9:
    mov x3, sp
    mov x0, sp
    ldr w2, [x0, #0]
    add x0, sp, #4
    ldr w1, [x0, #0]
    add x0, sp, #8
    ldr w0, [x0, #0]
    mul w0, w1, w0
    add w0, w2, w0
    str w0, [x3, #0]
    b .Lmain_11
.Lmain_10:
    b .Lmain_11
.Lmain_11:
    b .Lmain_7
.Lmain_12:
    movz w0, #0
    b .Lmain_epilogue
.Lmain_13:
    movz w0, #1
    b .Lmain_epilogue
.Lmain_14:
    b .Lmain_14
.Lmain_epilogue:
    add sp, sp, #16
    ldp x29, x30, [sp], #16
    ret
.size main, .-main

.section .note.GNU-stack,"", %progbits
