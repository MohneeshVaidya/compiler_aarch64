.arch armv8-a

.text
.p2align 2
.global gcd
.type gcd, %function
gcd:
    stp x29, x30, [sp, #-16]!
    mov x29, sp
    sub sp, sp, #48
.Lgcd_0:
    str x0, [sp, #0]
    mov x0, x1
    str x0, [sp, #8]
    mov x0, sp
    ldr x0, [x0, #0]
    str x0, [sp, #16]
    add x0, sp, #8
    ldr x0, [x0, #0]
    str x0, [sp, #24]
    b .Lgcd_1
.Lgcd_1:
    add x0, sp, #24
    ldr x1, [x0, #0]
    movz x0, #0
    cmp x1, x0
    cset w0, ne
    cbz w0, .Lgcd_3
.Lgcd_2:
    add x0, sp, #16
    ldr x2, [x0, #0]
    add x0, sp, #24
    ldr x1, [x0, #0]
    sdiv x0, x2, x1
    msub x0, x0, x1, x2
    str x0, [sp, #32]
    add x1, sp, #16
    add x0, sp, #24
    ldr x0, [x0, #0]
    str x0, [x1, #0]
    add x1, sp, #24
    add x0, sp, #32
    ldr x0, [x0, #0]
    str x0, [x1, #0]
    b .Lgcd_1
.Lgcd_3:
    add x0, sp, #16
    ldr x0, [x0, #0]
    b .Lgcd_epilogue
.Lgcd_epilogue:
    add sp, sp, #48
    ldp x29, x30, [sp], #16
    ret
.size gcd, .-gcd

.text
.p2align 2
.global main
.type main, %function
main:
    stp x29, x30, [sp, #-16]!
    mov x29, sp
.Lmain_0:
    movz x1, #252
    movz x0, #105
    mov x8, x0
    mov x0, x1
    mov x1, x8
    bl gcd
    mov x1, x0
    movz x0, #21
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
