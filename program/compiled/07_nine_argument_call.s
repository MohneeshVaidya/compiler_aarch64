.arch armv8-a

.text
.p2align 2
.global sum9
.type sum9, %function
sum9:
    stp x29, x30, [sp, #-16]!
    mov x29, sp
    sub sp, sp, #80
.Lsum9_0:
    str x0, [sp, #0]
    mov x0, x1
    str x0, [sp, #8]
    mov x0, x2
    str x0, [sp, #16]
    mov x0, x3
    str x0, [sp, #24]
    mov x0, x4
    str x0, [sp, #32]
    mov x0, x5
    str x0, [sp, #40]
    mov x0, x6
    str x0, [sp, #48]
    mov x0, x7
    str x0, [sp, #56]
    ldr x0, [sp, #96]
    str x0, [sp, #64]
    mov x0, sp
    ldr x1, [x0, #0]
    add x0, sp, #8
    ldr x0, [x0, #0]
    add x1, x1, x0
    add x0, sp, #16
    ldr x0, [x0, #0]
    add x1, x1, x0
    add x0, sp, #24
    ldr x0, [x0, #0]
    add x1, x1, x0
    add x0, sp, #32
    ldr x0, [x0, #0]
    add x1, x1, x0
    add x0, sp, #40
    ldr x0, [x0, #0]
    add x1, x1, x0
    add x0, sp, #48
    ldr x0, [x0, #0]
    add x1, x1, x0
    add x0, sp, #56
    ldr x0, [x0, #0]
    add x1, x1, x0
    add x0, sp, #64
    ldr x0, [x0, #0]
    add x0, x1, x0
    b .Lsum9_epilogue
.Lsum9_epilogue:
    add sp, sp, #80
    ldp x29, x30, [sp], #16
    ret
.size sum9, .-sum9

.text
.p2align 2
.global main
.type main, %function
main:
    stp x29, x30, [sp, #-16]!
    mov x29, sp
    sub sp, sp, #16
.Lmain_0:
    movz x8, #1
    movz x7, #2
    movz x6, #3
    movz x5, #4
    movz x4, #5
    movz x3, #6
    movz x2, #7
    movz x1, #8
    movz x0, #9
    str x0, [sp, #0]
    mov x0, x8
    mov x9, x1
    mov x1, x7
    mov x7, x9
    mov x10, x2
    mov x2, x6
    mov x6, x10
    mov x11, x3
    mov x3, x5
    mov x5, x11
    bl sum9
    mov x1, x0
    movz x0, #45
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
