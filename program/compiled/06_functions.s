.arch armv8-a

.text
.p2align 2
.global add
.type add, %function
add:
    stp x29, x30, [sp, #-16]!
    mov x29, sp
    sub sp, sp, #16
.Ladd_0:
    str x0, [sp, #0]
    mov x0, x1
    str x0, [sp, #8]
    mov x0, sp
    ldr x1, [x0, #0]
    add x0, sp, #8
    ldr x0, [x0, #0]
    add x0, x1, x0
    b .Ladd_epilogue
.Ladd_epilogue:
    add sp, sp, #16
    ldp x29, x30, [sp], #16
    ret
.size add, .-add

.text
.p2align 2
.global multiply_add
.type multiply_add, %function
multiply_add:
    stp x29, x30, [sp, #-16]!
    mov x29, sp
    sub sp, sp, #32
.Lmultiply_add_0:
    str x0, [sp, #0]
    mov x0, x1
    str x0, [sp, #8]
    mov x0, x2
    str x0, [sp, #16]
    mov x0, sp
    ldr x1, [x0, #0]
    add x0, sp, #8
    ldr x0, [x0, #0]
    mul x1, x1, x0
    add x0, sp, #16
    ldr x0, [x0, #0]
    mov x8, x0
    mov x0, x1
    mov x1, x8
    bl add
    b .Lmultiply_add_epilogue
.Lmultiply_add_epilogue:
    add sp, sp, #32
    ldp x29, x30, [sp], #16
    ret
.size multiply_add, .-multiply_add

.text
.p2align 2
.global main
.type main, %function
main:
    stp x29, x30, [sp, #-16]!
    mov x29, sp
.Lmain_0:
    movz x2, #6
    movz x1, #7
    movz x0, #2
    mov x8, x0
    mov x0, x2
    mov x2, x8
    bl multiply_add
    mov x1, x0
    movz x0, #44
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
