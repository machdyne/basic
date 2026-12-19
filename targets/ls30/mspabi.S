; Multiplication and division for clang builds (make TOOLCHAIN=clang):
; clang calls these MSP430 EABI helpers, which msp430-elf-gcc takes from
; libgcc. Arguments in R12 (R13:R12) and R13 (R15:R14), the result in R12
; (R13:R12); R11-R15 may change, R4-R10 are kept. Shift and add or
; subtract, one bit at a time. A division by zero gives all ones (BASIC
; never divides by zero: DIV BY 0). Tested on mspdebug's simulator
; (test/mspabi_test.sh).

        .text

; R12 / R13 unsigned: quotient in R12, remainder in R14 (R15: count)
udivmodhi:
        clr     r14
        mov     #16, r15
1:      rla     r12                     ; the dividend's top bit into the
        rlc     r14                     ; remainder; its bit 0 takes the quotient
        jc      3f                      ; 17 bits: more than any divisor
        cmp     r13, r14
        jlo     2f
3:      sub     r13, r14
        bis     #1, r12
2:      dec     r15
        jnz     1b
        ret

; R13:R12 / R15:R14 unsigned: quotient in R13:R12, remainder in R11:R10
; (R9: count; the callers keep R9 and R10)
udivmodsi:
        clr     r10
        clr     r11
        mov     #32, r9
1:      rla     r12
        rlc     r13
        rlc     r10
        rlc     r11
        jc      3f
        cmp     r15, r11
        jlo     2f
        jne     3f
        cmp     r14, r10
        jlo     2f
3:      sub     r14, r10
        subc    r15, r11
        bis     #1, r12
2:      dec     r9
        jnz     1b
        ret

; |R12| and |R13|
abs2:
        tst     r12
        jge     1f
        inv     r12
        inc     r12
1:      tst     r13
        jge     2f
        inv     r13
        inc     r13
2:      ret

        .global __mspabi_divu, __mspabi_remu, __mspabi_divi, __mspabi_remi
        .global __mspabi_divul, __mspabi_remul, __mspabi_mpyi, __mspabi_mpyl

__mspabi_divu:
        call    #udivmodhi
        ret

__mspabi_remu:
        call    #udivmodhi
        mov     r14, r12
        ret

__mspabi_divi:
        mov     r12, r11                ; the quotient's sign: bit 15 of n ^ d
        xor     r13, r11
        call    #abs2
        call    #udivmodhi
        tst     r11
        jge     1f
        inv     r12
        inc     r12
1:      ret

__mspabi_remi:
        mov     r12, r11                ; the remainder's sign: the dividend's
        call    #abs2
        call    #udivmodhi
        mov     r14, r12
        tst     r11
        jge     1f
        inv     r12
        inc     r12
1:      ret

__mspabi_divul:
        push    r9
        push    r10
        call    #udivmodsi
        pop     r10
        pop     r9
        ret

__mspabi_remul:
        push    r9
        push    r10
        call    #udivmodsi
        mov     r10, r12
        mov     r11, r13
        pop     r10
        pop     r9
        ret

; R12 * R13: the low 16 bits in R12
__mspabi_mpyi:
        clr     r14
1:      tst     r13
        jz      2f
        bit     #1, r13
        jz      3f
        add     r12, r14
3:      rla     r12
        clrc
        rrc     r13
        jmp     1b
2:      mov     r14, r12
        ret

; R13:R12 * R15:R14: the low 32 bits in R13:R12
__mspabi_mpyl:
        push    r10
        clr     r10
        clr     r11
1:      tst     r14
        jnz     4f
        tst     r15
        jz      2f
4:      bit     #1, r14
        jz      3f
        add     r12, r10
        addc    r13, r11
3:      rla     r12
        rlc     r13
        clrc
        rrc     r15
        rrc     r14
        jmp     1b
2:      mov     r10, r12
        mov     r11, r13
        pop     r10
        ret
