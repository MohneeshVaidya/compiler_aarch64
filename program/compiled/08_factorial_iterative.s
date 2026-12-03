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
    movz x0, #10
    str x0, [sp, #0]
    movz x0, #1
    str x0, [sp, #8]
    movz x0, #1
    str x0, [sp, #16]
    b .Lmain_1
.Lmain_1:
    add x0, sp, #16
    ldr x1, [x0, #0]
    mov x0, sp
    ldr x0, [x0, #0]
    cmp x1, x0
    cset w0, le
    cbz w0, .Lmain_4
.Lmain_2:
    add x2, sp, #8
    add x0, sp, #8
    ldr x1, [x0, #0]
    add x0, sp, #16
    ldr x0, [x0, #0]
    mul x0, x1, x0
    str x0, [x2, #0]
    b .Lmain_3
.Lmain_3:
    add x2, sp, #16
    add x0, sp, #16
    ldr x1, [x0, #0]
    movz x0, #1
    add x0, x1, x0
    str x0, [x2, #0]
    b .Lmain_1
.Lmain_4:
    add x0, sp, #8
    ldr x1, [x0, #0]
    movz x0, #24320
    movk x0, #55, lsl #16
    cmp x1, x0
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
    add sp, sp, #32
    ldp x29, x30, [sp], #16
    ret
.size main, .-main

.section .note.GNU-stack,"", %progbits
