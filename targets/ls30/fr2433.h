// The MSP430FR2433 registers this target uses, by address: base
// addresses from the datasheet (SLASE59, table 6-24), offsets and bits
// from the family user's guide (SLAU445). Written out here so that the
// target needs no device support files: any msp430-elf toolchain builds it.

#ifndef FR2433_H
#define FR2433_H

#include <stdint.h>

#define REG8(a)     (*(volatile uint8_t *)(a))
#define REG16(a)    (*(volatile uint16_t *)(a))

#define BIT0 0x01
#define BIT1 0x02
#define BIT2 0x04
#define BIT3 0x08
#define BIT4 0x10
#define BIT5 0x20
#define BIT6 0x40
#define BIT7 0x80

// ---- SFR (0x0100) -------------------------------------------------------
#define SFRIFG1     REG16(0x0102)
#define OFIFG       0x0002          // oscillator fault

// ---- PMM (0x0120) -------------------------------------------------------
#define PMMCTL0     REG16(0x0120)
#define PMMPW       0xA500
#define PMMSWBOR    0x0004          // software brown-out reset
#define PM5CTL0     REG16(0x0130)
#define LOCKLPM5    0x0001          // I/O pins locked (cleared at start-up)

// ---- SYS (0x0140) -------------------------------------------------------
#define SYSRSTIV    REG16(0x015E)
#define SYSCFG0     REG16(0x0160)
#define FRWPPW      0xA500          // password for SYSCFG0 writes
#define PFWP        0x0001          // program (main) FRAM write protection
#define DFWP        0x0002          // information FRAM write protection
#define SYSCFG2     REG16(0x0164)   // ADCPCTLx: bit x makes Ax analog

// ---- CS (0x0180) --------------------------------------------------------
#define CSCTL0      REG16(0x0180)
#define CSCTL1      REG16(0x0182)
#define CSCTL2      REG16(0x0184)
#define CSCTL3      REG16(0x0186)
#define CSCTL4      REG16(0x0188)
#define CSCTL6      REG16(0x018C)
#define CSCTL7      REG16(0x018E)
#define DCORSEL_3   0x0006          // DCO range 8 MHz
#define SELREF_REFO 0x0010          // FLL reference: REFO
#define SELMS_DCOCLKDIV 0x0000
#define SELA_XT1    0x0000          // ACLK: XT1, REFO if XT1 fails
#define DCOFFG      0x0001
#define XT1OFFG     0x0002
#define FLLUNLOCK   0x0300

// ---- FRCTL (0x01A0) -----------------------------------------------------
#define FRCTL0      REG16(0x01A0)
#define FRCTLPW     0xA500

// ---- WDT (0x01CC) -------------------------------------------------------
#define WDTCTL      REG16(0x01CC)
#define WDTPW       0x5A00
#define WDTHOLD     0x0080

// ---- ports (P1/P2 0x0200, P3 0x0220) ------------------------------------
#define P1IN        REG8(0x0200)
#define P2IN        REG8(0x0201)
#define P1OUT       REG8(0x0202)
#define P2OUT       REG8(0x0203)
#define P1DIR       REG8(0x0204)
#define P2DIR       REG8(0x0205)
#define P1REN       REG8(0x0206)
#define P2REN       REG8(0x0207)
#define P1SEL0      REG8(0x020A)
#define P2SEL0      REG8(0x020B)
#define P1SEL1      REG8(0x020C)
#define P2SEL1      REG8(0x020D)
#define P3OUT       REG8(0x0222)
#define P3DIR       REG8(0x0224)
#define P3REN       REG8(0x0226)

// ---- Timer0_A3 (0x0380) -------------------------------------------------
#define TA0CTL      REG16(0x0380)
#define TA0R        REG16(0x0390)
#define TASSEL_ACLK 0x0100
#define MC_CONT     0x0020
#define TACLR       0x0004

// ---- Timer1_A3 (0x03C0): software PWM on C and D (HW_PWM) ----------------
#define TA1CTL      REG16(0x03C0)
#define TA1CCTL1    REG16(0x03C4)
#define TA1CCTL2    REG16(0x03C6)
#define TA1R        REG16(0x03D0)
#define TA1CCR0     REG16(0x03D2)
#define TA1CCR1     REG16(0x03D4)
#define TA1CCR2     REG16(0x03D6)
#define TA1IV       REG16(0x03EE)
#define TASSEL_SMCLK 0x0200
#define MC_UP       0x0010
#define TAIE        0x0002
#define CCIE        0x0010

// ---- eUSCI_A1, UART (0x0520) --------------------------------------------
#define UCA1CTLW0   REG16(0x0520)
#define UCA1BRW     REG16(0x0526)
#define UCA1MCTLW   REG16(0x0528)
#define UCA1STATW   REG16(0x052A)
#define UCA1RXBUF   REG16(0x052C)
#define UCA1TXBUF   REG16(0x052E)
#define UCA1IE      REG16(0x053A)
#define UCA1IFG     REG16(0x053C)
#define UCSWRST     0x0001
#define UCSSEL_SMCLK 0x0080
#define UCRXIFG     0x0001
#define UCTXIFG     0x0002
#define UCRXIE      0x0001
#define UCBUSY      0x0001

// ---- eUSCI_B0, I2C (0x0540) ---------------------------------------------
#define UCB0CTLW0   REG16(0x0540)
#define UCB0STATW   REG16(0x0548)
#define UCB0RXBUF   REG16(0x054C)
#define UCB0TXBUF   REG16(0x054E)
#define UCB0I2COA0  REG16(0x0554)
#define UCB0I2COA1  REG16(0x0556)
#define UCB0ADDRX   REG16(0x055C)
#define UCB0IE      REG16(0x056A)
#define UCB0IFG     REG16(0x056C)
#define UCTR        0x0010          // CTLW0: transmitter (the master reads)
#define UCSYNC      0x0100
#define UCMODE_I2C  0x0600
#define UCOAEN      0x0400          // I2COAx: address enabled
#define UCRXIFG0    0x0001
#define UCTXIFG0    0x0002
#define UCSTTIFG    0x0004
#define UCSTPIFG    0x0008
#define UCBBUSY     0x0010          // STATW: bus busy

// ---- ADC (0x0700), 10 bits ----------------------------------------------
#define ADCCTL0     REG16(0x0700)
#define ADCCTL1     REG16(0x0702)
#define ADCCTL2     REG16(0x0704)
#define ADCMCTL0    REG16(0x070A)
#define ADCMEM0     REG16(0x0712)
#define ADCIFG      REG16(0x071C)
#define ADCSC       0x0001
#define ADCENC      0x0002
#define ADCON       0x0010
#define ADCSHT_16   0x0200          // 16 ADC clocks of sampling
#define ADCSHP      0x0200          // CTLW1: sampling timer
#define ADCRES_10   0x0010          // CTLW2: 10 bits
#define ADCIFG0     0x0001

// ---- the status register -----------------------------------------------
#define SCG0        0x0040          // FLL off

#endif
