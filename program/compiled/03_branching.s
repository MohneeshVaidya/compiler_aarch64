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
    movz w0, #65527
    movk w0, #65535, lsl #16
    str w0, [sp, #0]
    movz w0, #0
    str w0, [sp, #4]
    mov x0, sp
    ldr w1, [x0, #0]
    movz w0, #0
    cmp w1, w0
    cset w0, lt
    cbz w0, .Lmain_2
.Lmain_1:
    add x1, sp, #4
    movz w0, #65535
    movk w0, #65535, lsl #16
    str w0, [x1, #0]
    b .Lmain_3
.Lmain_2:
    mov x0, sp
    ldr w1, [x0, #0]
    movz w0, #0
    cmp w1, w0
    cset w0, eq
    cbz w0, .Lmain_5
.Lmain_3:
    add x0, sp, #4
    ldr w1, [x0, #0]
    movz w0, #65535
    movk w0, #65535, lsl #16
    cmp w1, w0
    cset w0, eq
    cbz w0, .Lmain_8
.Lmain_4:
    add x1, sp, #4
    movz w0, #0
    str w0, [x1, #0]
    b .Lmain_6
.Lmain_5:
    add x1, sp, #4
    movz w0, #1
    str w0, [x1, #0]
    b .Lmain_6
.Lmain_6:
    b .Lmain_3
.Lmain_7:
    movz w0, #0
    b .Lmain_epilogue
.Lmain_8:
    movz w0, #1
    b .Lmain_epilogue
.Lmain_9:
    b .Lmain_9
.Lmain_epilogue:
    add sp, sp, #16
    ldp x29, x30, [sp], #16
    ret
.size main, .-main

.section .note.GNU-stack,"", %progbits
