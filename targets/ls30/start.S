; Start-up for the LS30 (MSP430FR2433), small memory model: the reset
; vector, the rescue window, .data and .bss, main; and the interrupt
; entries, which save the registers a C function may change (R11-R15)
; and call the C handlers. GNU assembler syntax, MSP430 instructions only
; (no MSP430X): msp430-elf-as and clang both take it.

        .section .text.reset, "ax"
        .global _reset
_reset:
        mov     #__stack, r1
        mov     #0x5a80, &0x01cc        ; WDTCTL = WDTPW | WDTHOLD
        call    #rescue                 ; ls30.c: may jump to the BSL
        mov     #__data_load, r12       ; .data from its image in FRAM
        mov     #__data_start, r13
        mov     #__data_end, r14
1:      cmp     r14, r13
        jhs     2f
        mov     @r12+, r15
        mov     r15, 0(r13)
        incd    r13
        jmp     1b
2:      mov     #__bss_start, r13       ; .bss: zeros
        mov     #__bss_end, r14
3:      cmp     r14, r13
        jhs     4f
        clr     0(r13)
        incd    r13
        jmp     3b
4:      call    #main
5:      jmp     5b

; The interrupt entries stay in this section, right after the start-up
; code, which the linker places first: their addresses, and so the vector
; table, are the same in every build. The vectors are the bootloader's
; password, so any LS30 BASIC image unlocks any LS30 running BASIC.
        .global isr_i2c, isr_uart, isr_none
isr_i2c:
        push    r15
        push    r14
        push    r13
        push    r12
        push    r11
        call    #i2c_isr
        pop     r11
        pop     r12
        pop     r13
        pop     r14
        pop     r15
        reti

isr_uart:
        push    r15
        push    r14
        push    r13
        push    r12
        push    r11
        call    #uart_isr
        pop     r11
        pop     r12
        pop     r13
        pop     r14
        pop     r15
        reti

; Every other interrupt (with HW_PWM, Timer1_A3's: software PWM). Its
; address is unchanged; only what follows it may grow.
isr_none:
        push    r15
        push    r14
        push    r13
        push    r12
        push    r11
        call    #none_isr
        pop     r11
        pop     r12
        pop     r13
        pop     r14
        pop     r15
        reti
