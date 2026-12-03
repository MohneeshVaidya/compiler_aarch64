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
    movz w0, #10
    cmp w1, w0
    cset w0, le
    cbz w0, .Lmain_4
.Lmain_2:
    mov x2, sp
    mov x0, sp
    ldr w1, [x0, #0]
    add x0, sp, #4
    ldr w0, [x0, #0]
    add w0, w1, w0
    str w0, [x2, #0]
    b .Lmain_3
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
    movz w0, #55
    cmp w1, w0
    cset w0, eq
    cbz w0, .Lmain_6
.Lmain_5:
    movz w0, #0
    b .Lmain_epilogue
.Lmain_6:
    movz w0, #1
    b .Lmain_epilogue
.Lmain_7:
    b .Lmain_7
.Lmain_epilogue:
    add sp, sp, #16
    ldp x29, x30, [sp], #16
    ret
.size main, .-main

.section .note.GNU-stack,"", %progbits
