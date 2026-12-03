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
    movz w0, #0
    str w0, [sp, #4]
    b .Lmain_1
.Lmain_1:
    mov x0, sp
    ldr w1, [x0, #0]
    movz w0, #20
    cmp w1, w0
    cset w0, lt
    cbz w0, .Lmain_3
.Lmain_2:
    mov x2, sp
    mov x0, sp
    ldr w1, [x0, #0]
    movz w0, #1
    add w0, w1, w0
    str w0, [x2, #0]
    mov x0, sp
    ldr w1, [x0, #0]
    movz w0, #3
    cmp w1, w0
    cset w0, eq
    cbz w0, .Lmain_5
.Lmain_3:
    add x0, sp, #4
    ldr w1, [x0, #0]
    movz w0, #33
    cmp w1, w0
    cset w0, eq
    cbz w0, .Lmain_11
.Lmain_4:
    b .Lmain_1
.Lmain_5:
    b .Lmain_6
.Lmain_6:
    mov x0, sp
    ldr w1, [x0, #0]
    movz w0, #9
    cmp w1, w0
    cset w0, eq
    cbz w0, .Lmain_8
.Lmain_7:
    b .Lmain_3
.Lmain_8:
    b .Lmain_9
.Lmain_9:
    add x2, sp, #4
    add x0, sp, #4
    ldr w1, [x0, #0]
    mov x0, sp
    ldr w0, [x0, #0]
    add w0, w1, w0
    str w0, [x2, #0]
    b .Lmain_1
.Lmain_10:
    movz w0, #0
    b .Lmain_epilogue
.Lmain_11:
    movz w0, #1
    b .Lmain_epilogue
.Lmain_12:
    b .Lmain_12
.Lmain_epilogue:
    add sp, sp, #16
    ldp x29, x30, [sp], #16
    ret
.size main, .-main

.section .note.GNU-stack,"", %progbits
