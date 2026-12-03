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
    movz w0, #12
    strb w0, [sp, #0]
    movz w0, #300
    strh w0, [sp, #2]
    movz w0, #4464
    movk w0, #1, lsl #16
    str w0, [sp, #4]
    movz x0, #48032
    movk x0, #13, lsl #16
    str x0, [sp, #8]
    mov x0, sp
    ldrsb w1, [x0, #0]
    movz w0, #12
    cmp w1, w0
    cset w0, eq
    cbz w0, .Lmain_2
.Lmain_1:
    add x0, sp, #2
    ldrsh w1, [x0, #0]
    movz w0, #300
    cmp w1, w0
    cset w0, eq
    cbz w0, .Lmain_5
.Lmain_2:
    b .Lmain_3
.Lmain_3:
    movz w0, #1
    b .Lmain_epilogue
.Lmain_4:
    add x0, sp, #4
    ldr w1, [x0, #0]
    movz w0, #4464
    movk w0, #1, lsl #16
    cmp w1, w0
    cset w0, eq
    cbz w0, .Lmain_8
.Lmain_5:
    b .Lmain_6
.Lmain_6:
    b .Lmain_3
.Lmain_7:
    add x0, sp, #8
    ldr x1, [x0, #0]
    movz x0, #48032
    movk x0, #13, lsl #16
    cmp x1, x0
    cset w0, eq
    cbz w0, .Lmain_11
.Lmain_8:
    b .Lmain_9
.Lmain_9:
    b .Lmain_6
.Lmain_10:
    movz w0, #0
    b .Lmain_epilogue
.Lmain_11:
    b .Lmain_12
.Lmain_12:
    b .Lmain_9
.Lmain_epilogue:
    add sp, sp, #16
    ldp x29, x30, [sp], #16
    ret
.size main, .-main

.section .note.GNU-stack,"", %progbits
