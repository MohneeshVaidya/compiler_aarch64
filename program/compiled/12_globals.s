.arch armv8-a

.data
.balign 8
.global global_counter
.type global_counter, %object
global_counter:
    .quad 40
.size global_counter, 8

.rodata
.balign 8
.global global_offset
.type global_offset, %object
global_offset:
    .quad 2
.size global_offset, 8

.text
.p2align 2
.global increment_global
.type increment_global, %function
increment_global:
    stp x29, x30, [sp, #-16]!
    mov x29, sp
.Lincrement_global_0:
    adrp x2, global_counter
    add x2, x2, :lo12:global_counter
    adrp x0, global_counter
    add x0, x0, :lo12:global_counter
    ldr x1, [x0, #0]
    movz x0, #1
    add x0, x1, x0
    str x0, [x2, #0]
    adrp x0, global_counter
    add x0, x0, :lo12:global_counter
    ldr x0, [x0, #0]
    b .Lincrement_global_epilogue
.Lincrement_global_epilogue:
    ldp x29, x30, [sp], #16
    ret
.size increment_global, .-increment_global

.text
.p2align 2
.global main
.type main, %function
main:
    stp x29, x30, [sp, #-16]!
    mov x29, sp
    sub sp, sp, #16
.Lmain_0:
    bl increment_global
    str x0, [sp, #0]
    mov x0, sp
    ldr x2, [x0, #0]
    adrp x0, global_offset
    add x0, x0, :lo12:global_offset
    ldr x1, [x0, #0]
    movz x0, #39
    add x0, x1, x0
    cmp x2, x0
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
