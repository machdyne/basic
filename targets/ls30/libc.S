; The C library functions BASIC uses (the LS30 links no C library):
; memcpy, memmove, memset, strlen. Each in its own section, so that the
; linker keeps only those called. Arguments in R12, R13, R14; the result
; in R12; R11-R15 may change. (Indirect source to indexed destination is
; written through R11: clang's assembler does not take it in one move.)

        .section .text.memcpy, "ax"
        .global memcpy
memcpy:                                 ; (dst, src, n): dst
        mov     r12, r15
1:      tst     r14
        jz      2f
        mov.b   @r13+, r11
        mov.b   r11, 0(r15)
        inc     r15
        dec     r14
        jmp     1b
2:      ret

        .section .text.memmove, "ax"
        .global memmove
memmove:                                ; (dst, src, n): dst
        cmp     r13, r12
        jlo     memcpy                  ; dst below src: forwards
        add     r14, r13                ; else backwards, from the end
        mov     r12, r15
        add     r14, r15
1:      tst     r14
        jz      2f
        dec     r13
        dec     r15
        mov.b   @r13, r11
        mov.b   r11, 0(r15)
        dec     r14
        jmp     1b
2:      ret

        .section .text.memset, "ax"
        .global memset
memset:                                 ; (dst, c, n): dst
        mov     r12, r15
1:      tst     r14
        jz      2f
        mov.b   r13, 0(r15)
        inc     r15
        dec     r14
        jmp     1b
2:      ret

        .section .text.strlen, "ax"
        .global strlen
strlen:                                 ; (s): its length
        mov     r12, r13
1:      tst.b   0(r13)
        jz      2f
        inc     r13
        jmp     1b
2:      sub     r12, r13
        mov     r13, r12
        ret
