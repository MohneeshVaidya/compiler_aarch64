.arch armv8-a

.text
.p2align 2
.global weighted_sum
.type weighted_sum, %function
weighted_sum:
    stp x29, x30, [sp, #-16]!
    mov x29, sp
    sub sp, sp, #96
.Lweighted_sum_0:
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
    mov x0, sp
    ldr x1, [x0, #0]
    movz x0, #2
    mul x0, x1, x0
    str x0, [sp, #48]
    add x0, sp, #8
    ldr x1, [x0, #0]
    movz x0, #3
    mul x0, x1, x0
    str x0, [sp, #56]
    add x0, sp, #16
    ldr x1, [x0, #0]
    movz x0, #5
    mul x0, x1, x0
    str x0, [sp, #64]
    add x0, sp, #24
    ldr x1, [x0, #0]
    movz x0, #7
    mul x0, x1, x0
    str x0, [sp, #72]
    add x0, sp, #32
    ldr x1, [x0, #0]
    movz x0, #11
    mul x0, x1, x0
    str x0, [sp, #80]
    add x0, sp, #40
    ldr x1, [x0, #0]
    movz x0, #13
    mul x0, x1, x0
    str x0, [sp, #88]
    add x0, sp, #48
    ldr x1, [x0, #0]
    add x0, sp, #56
    ldr x0, [x0, #0]
    add x1, x1, x0
    add x0, sp, #64
    ldr x0, [x0, #0]
    add x1, x1, x0
    add x0, sp, #72
    ldr x0, [x0, #0]
    add x1, x1, x0
    add x0, sp, #80
    ldr x0, [x0, #0]
    add x1, x1, x0
    add x0, sp, #88
    ldr x0, [x0, #0]
    add x0, x1, x0
    b .Lweighted_sum_epilogue
.Lweighted_sum_epilogue:
    add sp, sp, #96
    ldp x29, x30, [sp], #16
    ret
.size weighted_sum, .-weighted_sum

.text
.p2align 2
.global main
.type main, %function
main:
    stp x29, x30, [sp, #-16]!
    mov x29, sp
.Lmain_0:
    movz x5, #1
    movz x4, #1
    movz x3, #1
    movz x2, #1
    movz x1, #1
    movz x0, #1
    mov x8, x0
    mov x0, x5
    mov x5, x8
    mov x9, x1
    mov x1, x4
    mov x4, x9
    mov x10, x2
    mov x2, x3
    mov x3, x10
    bl weighted_sum
    mov x1, x0
    movz x0, #41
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
