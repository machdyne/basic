// Machdyne BASIC for the LS30 (MSP430FR2433): a Sechs module on the Zwolf
// footprint, programmed and updated through the chip's ROM bootloader on
// the Sechs pins (docs/targets.md, LS30).
//
// The FR2433 has 15KB of code FRAM, 512 bytes of information FRAM and 4KB
// of RAM. The firmware runs at 8 MHz from the DCO (FLL on REFO); ACLK is
// the 32 kHz crystal (REFO if the crystal does not run) and times delays.

#include <stdint.h>
#include <string.h>
#include "fr2433.h"
#include "../../basic.h"
#include "../../sechs/sechs.h"
#include "fstore.h"

#define ZW_MODULE       "LS30"
#define BOOT_WINDOW_MS  600     // Sechs: at least 500, at most 1000
#define RX_BUF_LEN      32      // UART receive ring (power of 2)

// ---- settings in the information FRAM (0x1800) ---------------------------
// 0xA5, the Sechs address, its complement
#define CFG             ((volatile uint8_t *)0x1800)

static void info_write(uint8_t off, const uint8_t *d, uint8_t n) {
    uint16_t s = SYSCFG0 & 0x00FF;
    SYSCFG0 = FRWPPW | (s & ~DFWP);
    while (n--) CFG[off++] = *d++;
    SYSCFG0 = FRWPPW | s;
}

// ---- the rescue window ---------------------------------------------------
//
// At every reset, before anything else, the module answers at 0x48 on A
// and B for about 300 ms, and a master that addresses it there (machprog
// msp430, waiting for a BSL) gets the ROM bootloader. This keeps the
// module programmable whatever the rest of the firmware does: the TEST
// pin is not reachable on the LS30. It runs before .data and .bss exist,
// at the clock after reset (about 1 MHz), so it uses no variables.

#define BSL_ADDR        0x48

static void __attribute__((noreturn)) to_bsl(void) {
    __asm__ volatile ("dint\n\tnop");
    UCB0CTLW0 = UCSWRST;        // the BSL sets the I2C up itself
    UCA1CTLW0 = UCSWRST;
    __asm__ volatile ("br #0x1000");
    __builtin_unreachable();
}

static void wait_bus_free(void) {
    for (uint16_t t = 0; t < 20000 && (UCB0STATW & UCBBUSY); t++) ;
}

void rescue(void) {
    PM5CTL0 &= ~LOCKLPM5;
    UCB0CTLW0 = UCSWRST;
    UCB0CTLW0 = UCSWRST | UCMODE_I2C | UCSYNC;
    UCB0I2COA0 = BSL_ADDR | UCOAEN;
    P1SEL0 |= BIT2 | BIT3;      // B = P1.2 SDA, A = P1.3 SCL
    UCB0CTLW0 &= ~UCSWRST;
    for (uint16_t ms = 0; ms < 300; ms++) {
        for (volatile uint8_t i = 0; i < 70; i++) ;     // about 1 ms
        if (UCB0IFG & UCSTTIFG) {
            if (UCB0CTLW0 & UCTR) UCB0TXBUF = 0xFF;     // a read: one byte
            wait_bus_free();
            to_bsl();
        }
    }
    UCB0CTLW0 = UCSWRST;
    P1SEL0 &= ~(BIT2 | BIT3);
}

// ---- clocks and time ------------------------------------------------------

static void clock_init(void) {
    __asm__ volatile ("bis.w %0, r2" : : "i"(SCG0));     // FLL off
    CSCTL3 = SELREF_REFO;
    CSCTL0 = 0;
    CSCTL1 = DCORSEL_3;
    CSCTL2 = 243;               // FLLD 1: 32768 x 244 = 7.99 MHz
    __asm__ volatile ("nop\n\tnop\n\tnop");
    __asm__ volatile ("bic.w %0, r2" : : "i"(SCG0));     // FLL on
    for (uint16_t t = 0; t < 30000 && (CSCTL7 & FLLUNLOCK); t++) ;
    CSCTL4 = SELMS_DCOCLKDIV | SELA_XT1;
    P2SEL0 |= BIT0 | BIT1;      // the crystal on XOUT (P2.0), XIN (P2.1)
    CSCTL7 &= ~(XT1OFFG | DCOFFG);
    SFRIFG1 &= ~OFIFG;
    // ACLK counts in Timer0_A, continuously: 32768 per second
    TA0CTL = TASSEL_ACLK | MC_CONT | TACLR;
}

// 32.768 counts a ms: 32, and one more whenever the remainder (768 a ms,
// kept from call to call) reaches 1000, so delays add up exactly
static uint16_t frac;

void hw_delay_ms(uint16_t ms) {
#ifdef LS30_SIM
    (void)ms;
    return;
#endif
    uint16_t last = TA0R;
    while (ms--) {
        uint16_t n = 32;
        frac += 768;
        if (frac >= 1000) {
            frac -= 1000;
            n++;
        }
        while ((uint16_t)(TA0R - last) < n) ;
        last += n;
    }
}

static void delay_us4(void) {
    for (volatile uint8_t i = 0; i < 4; i++) ;          // about 4 us at 8 MHz
}

// ---- Sechs I2C target on A (SCL, P1.3) and B (SDA, P1.2) -----------------

static volatile uint8_t addr_save;
static uint8_t i2c_open, i2c_read;

static void i2c_target_on(void) {
    P1SEL0 |= BIT2 | BIT3;
    P1SEL1 &= ~(BIT2 | BIT3);
}

// the eUSCI_B0 as the target at sechs.addr (also when A and B come back
// from a program that used them)
static void i2c_hw_init(void) {
    UCB0CTLW0 = UCSWRST;
    UCB0CTLW0 = UCSWRST | UCMODE_I2C | UCSYNC;
    UCB0I2COA0 = sechs.addr | UCOAEN;
    i2c_target_on();
    UCB0CTLW0 &= ~UCSWRST;
    UCB0IE = UCRXIFG0 | UCTXIFG0 | UCSTTIFG | UCSTPIFG;
}

static void i2c_target_init(void) {
    uint8_t a = CFG[1];
    sechs_init(CFG[0] == 0xA5 && CFG[2] == (uint8_t)~a ? a : 0,
               CAP_FILES | CAP_UART_CON | CAP_I2C_CON | CAP_PROGRAM);
    i2c_hw_init();
}

// Events in the order they happened: a received byte before a (repeated)
// start, a stop before a new start, and the start before the first byte
// it asks for.
void i2c_isr(void) {
    for (;;) {
        uint16_t f = UCB0IFG;
        if (f & UCRXIFG0) {
            sechs_rx((uint8_t)UCB0RXBUF);
        } else if ((f & UCSTPIFG) && (i2c_open || !(f & UCSTTIFG))) {
            UCB0IFG &= ~UCSTPIFG;
            i2c_open = 0;
            // a read prefetches one byte (UCTXIFG0 comes when a byte
            // moves to the shift register): it was never sent
            sechs_stop(i2c_read);
        } else if (f & UCSTTIFG) {
            UCB0IFG &= ~UCSTTIFG;
            i2c_open = 1;
            i2c_read = (UCB0CTLW0 & UCTR) != 0;
            sechs_start(0);
        } else if (f & UCTXIFG0) {
            // a byte for a master that reads; outside a read the flag is
            // only cleared (sechs_tx would take a byte from the module)
            if (i2c_open && i2c_read) UCB0TXBUF = sechs_tx();
            else UCB0IFG &= ~UCTXIFG0;
        } else {
            break;
        }
    }
}

// Called in the I2C interrupt, at a STOP: the new address applies at once
// (the address registers change only in reset) and is saved to the
// information FRAM by service() in the main loop.
void sechs_set_addr(uint8_t addr) {
    UCB0CTLW0 |= UCSWRST;
    UCB0I2COA0 = addr | UCOAEN;
    UCB0CTLW0 &= ~UCSWRST;
    UCB0IE = UCRXIFG0 | UCTXIFG0 | UCSTTIFG | UCSTPIFG;
    addr_save = 1;
}

uint8_t *sechs_regs(void) {
    return basic_regs;
}

static const char info_text[] =
    "fw=Machdyne BASIC\nmod=" ZW_MODULE "\nlang=basic\nflashed=0000-00-00\n";

uint8_t sechs_info(uint8_t i) {
    return i < sizeof(info_text) - 1 ? info_text[i] : 0;
}

// ---- the UART console on C (P2.5, receives) and D (P2.6, transmits) ------

static volatile uint8_t rx_buf[RX_BUF_LEN];
static volatile uint8_t rx_head;
static uint8_t rx_tail;
static uint8_t uart_awake, halted, cmd_len;

void uart_isr(void) {
    uint8_t c = (uint8_t)UCA1RXBUF;
    rx_buf[rx_head] = c;
    rx_head = (rx_head + 1) & (RX_BUF_LEN - 1);
}

static void uart_init(void) {
    UCA1CTLW0 = UCSWRST | UCSSEL_SMCLK;
    UCA1BRW = 4;                // 8 MHz, 115200: UCOS16, BRF 5, BRS 0x55
    UCA1MCTLW = 0x5551;
    P2SEL0 |= BIT5;             // C receives; D waits for the wake
    UCA1CTLW0 &= ~UCSWRST;
    UCA1IE = UCRXIE;
}

static void put_str(const char *s) {
    while (*s) hw_putc(*s++);
}

// The UART console wakes on a CR or LF on C; until then D is not driven.
static void uart_wake(void) {
    uart_awake = 1;
    P2SEL0 |= BIT6;
    put_str("///\r\n");
}

#ifdef LS30_SIM
// A build for mspdebug's simulator (test/sim_test.sh), which has the CPU
// and memory but no peripherals: the console reads sim_in (test input,
// linked in) and writes sim_out; the end is sim_done.
extern const char sim_in[];
char sim_out[1200];
uint16_t sim_out_n;
void __attribute__((noinline)) sim_done(void) {
    for (;;) __asm__ volatile ("");
}
#endif

void hw_putc(char c) {
#ifdef LS30_SIM
    if (sim_out_n < sizeof(sim_out)) sim_out[sim_out_n++] = c;
    return;
#endif
    if (uart_awake && (P2SEL0 & BIT6)) {
        while (!(UCA1IFG & UCTXIFG)) ;
        UCA1TXBUF = (uint8_t)c;
    }
    if (sechs.con_active) sechs_putc(c);
}

static void console_char(uint8_t c) {
#ifndef LS30_SIM
    hw_putc(c);     // echo
#endif
    if (c == '\r' || c == '\n') {
        if (c == '\r') hw_putc('\n');
        basic_line[cmd_len] = '\0';
        cmd_len = 0;
        basic_yield((uint8_t *)basic_line);
    } else if (cmd_len < BASIC_LINE - 1) {
        basic_line[cmd_len++] = c;
    }
}

static uint8_t uart_poll(void) {
    uint8_t woke = 0;
    while (rx_tail != rx_head) {
        uint8_t c = rx_buf[rx_tail];
        rx_tail = (rx_tail + 1) & (RX_BUF_LEN - 1);
        if (uart_awake) console_char(c);
        else if (c == '\r' || c == '\n') {
            uart_wake();
            woke = 1;
        }
    }
    return woke;
}

void sechs_wait(void) {
    hw_delay_ms(2);
}

// ---- programming: the ROM bootloader --------------------------------------
//
// BOOT at a console, or the Sechs PROGRAM command, starts the bootloader
// (after the master's transfer has ended); it answers at 0x48 on A and B
// until about 10 s pass without traffic. Then the module sleeps until it
// is powered off and on again.

void hw_prog_mode(void) {
    put_str("BSL AT 0x48\r\n");
    if (uart_awake) while (UCA1STATW & UCBUSY) ;
    wait_bus_free();
    to_bsl();
}

// Keep the Sechs registers up to date and act on CONTROL commands.
static void service(void) {
    uint8_t cmd = sechs.cmd;
    uint8_t fault = basic_prog_err == BASIC_E_BUS ? FAULT_BUS :
        basic_prog_err && basic_prog_err != BASIC_E_BREAK ? FAULT_PROGRAM : 0;
    sechs.cmd = 0;
    sechs.r[SR_FAULT] = fault;
    sechs.r[SR_STATUS] = (sechs.r[SR_STATUS] & ST_BOOT) |
        (sechs.networked ? ST_NETWORKED : 0) | (halted ? ST_HALTED : 0) |
        (basic_running ? ST_RUNNING : 0) | (fault ? ST_FAULT : 0) |
        ((uart_awake || sechs.con_active) ? ST_CONSOLE : 0);
    uint8_t s = sechs.r[SR_STATUS];
    sechs.r[SR_OK] = ~(((s >> 4) & 0x06) | ((s << 2) & 0x08) |
        (basic_cmd_err ? 0x10 : 0)) & 0x1F;
    if (addr_save) {
        uint8_t a = sechs.addr, c[3] = { 0xA5, a, (uint8_t)~a };
        addr_save = 0;
        info_write(0, c, 3);
    }
    if (cmd == CMD_RESET) PMMCTL0 = PMMPW | PMMSWBOR;
    if (cmd == CMD_PROGRAM) hw_prog_mode();
    if (cmd == CMD_HALT) halted = 1;
    if (cmd == CMD_RUN) {
        halted = 0;
        if (!basic_running) basic_yield((uint8_t *)"RUN");
    }
}

// A running program stops on Ctrl-C (UART or I2C console) or a Sechs HALT.
// On the UART, Ctrl-C must be the last character received.
int hw_break(void) {
    if (sechs.cmd == CMD_HALT || sechs.con_break) {
        sechs.con_break = 0;
        service();
        return 1;
    }
    if (sechs.cmd || addr_save) service();
    uint8_t head = rx_head;
    if (uart_awake && head != rx_tail &&
        rx_buf[(head - 1) & (RX_BUF_LEN - 1)] == 0x03) {
        rx_tail = head;
        return 1;
    }
    return 0;
}

// ---- pins -------------------------------------------------------------------
//
// 1 A P1.3, 2 B P1.2 (the Sechs bus), 3 C P2.5, 4 D P2.6 (the UART console,
// local I2C), 5 E P1.4 (A4), 6 F P1.6 (A6), 7 G P1.5 (A5), 8 H P1.7 (A7).
// C and D have no analog inputs on the FR2433; E-H do.

static const uint8_t pin_port[HW_PINS] = { 0, 0, 1, 1, 0, 0, 0, 0 };  // P1, P2
static const uint8_t pin_bit[HW_PINS] = { BIT3, BIT2, BIT5, BIT6, BIT4, BIT6, BIT5, BIT7 };
static const uint8_t adc_ch[HW_PINS] = { 0, 0, 0, 0, 4, 6, 5, 7 };
static uint8_t pin_mode[HW_PINS];

#define PIN_REG(i, off) REG8(0x0200 + (off) + pin_port[i])
#define PX_IN   0x00
#define PX_OUT  0x02
#define PX_DIR  0x04
#define PX_REN  0x06
#define PX_SEL0 0x0A
#define PX_SEL1 0x0C

static void pin_gpio(uint8_t i) {
    uint8_t b = pin_bit[i];
    PIN_REG(i, PX_SEL0) &= ~b;
    PIN_REG(i, PX_SEL1) &= ~b;
    PIN_REG(i, PX_REN) &= ~b;
    if (adc_ch[i]) SYSCFG2 &= ~(1 << adc_ch[i]);
}

// P2OUT bits are changed outside interrupts in one instruction (bis.b,
// bic.b): the PWM interrupt changes other bits of P2OUT, which a
// read-modify-write in several instructions could undo.
static inline void p2_set(uint8_t b) {
    __asm__ volatile ("bis.b %0, &0x0203" : : "r"(b) : "memory");
}
static inline void p2_clr(uint8_t b) {
    __asm__ volatile ("bic.b %0, &0x0203" : : "r"(b) : "memory");
}

#ifdef HW_PWM
// ---- PWM on C (P2.5) and D (P2.6), in software ---------------------------
//
// The FR2433 has no timer outputs on P2.5 and P2.6, so Timer1_A3 drives
// them from its interrupts: SMCLK (8 MHz), up mode, a period of 1023 x 8
// counts (977 Hz, as the hardware PWM of LS10 and LS11: about 1 kHz). At
// each event (the period's start, CCR1 for C, CCR2 for D) every running
// pin is set from the count: high while TA1R is below its duty x 8 (CCR1,
// CCR2). Taken from the count, an interrupt that comes late (after the
// I2C or UART one) shortens a pulse, never inverts it. Duty 0 and 1023 are
// plain levels with the channel's interrupt off; the timer stops when
// neither pin runs. The interrupts arrive through isr_none (start.S), so
// the vector table, the bootloader's password, is unchanged.

#define PWM_SCALE 8
static volatile uint8_t pwm_run;        // bit 0: C, bit 1: D

static void pwm_update(void) {
    uint16_t t = TA1R;
    if (pwm_run & 1) {
        if (t < TA1CCR1) P2OUT |= BIT5;
        else P2OUT &= ~BIT5;
    }
    if (pwm_run & 2) {
        if (t < TA1CCR2) P2OUT |= BIT6;
        else P2OUT &= ~BIT6;
    }
}

void hw_pwm(uint8_t pin, uint16_t duty) {
    uint8_t c = pin - 3, m = 1 << c, b = c ? BIT6 : BIT5;
    if (duty == 0 || duty >= 1023) {
        pwm_run &= ~m;                  // first: the interrupt leaves it
        (&TA1CCTL1)[c] = 0;
        if (duty) p2_set(b);
        else p2_clr(b);
    } else {
        (&TA1CCR1)[c] = duty * PWM_SCALE;
        (&TA1CCTL1)[c] = CCIE;
        pwm_run |= m;
    }
    if (!pwm_run) TA1CTL = 0;
    else if (!(TA1CTL & MC_UP)) {
        TA1CCR0 = 1023 * PWM_SCALE - 1;
        TA1CTL = TASSEL_SMCLK | MC_UP | TACLR | TAIE;
    }
}
#endif

// Interrupts without a handler of their own (start.S, isr_none).
void none_isr(void) {
#ifdef HW_PWM
    while (TA1IV) ;                     // clears TA1's flags, one per read
    pwm_update();
#endif
}

int hw_pin_mode(uint8_t pin, uint8_t mode) {
    uint8_t i = pin - 1, b = pin_bit[i];

    if (mode == PM_UART) return HW_ERR_UNSUPPORTED;
    if (mode == PM_AIN && !adc_ch[i]) return HW_ERR_UNSUPPORTED;
#ifdef HW_PWM
    if (mode == PM_PWM && i != 2 && i != 3) return HW_ERR_UNSUPPORTED;
    if (pin_mode[i] == PM_PWM) hw_pwm(pin, 0);  // leaving PWM: stopped, low
#else
    if (mode == PM_PWM) return HW_ERR_UNSUPPORTED;
#endif

    if (i < 2) {
        if (mode == PM_OD || mode == PM_PP) {
            if (sechs.networked) return HW_ERR_BUS;
            UCB0CTLW0 |= UCSWRST;               // target off
        } else {
            if (UCB0CTLW0 & UCSWRST) i2c_hw_init();
            i2c_target_on();                    // -, IN and NET: on
            pin_mode[i] = mode;
            return 0;
        }
    }

    if (i == 2 || i == 3) {
        if (mode == PM_NONE) {
            // give the pin back to the console (D only once it is awake)
            if (i == 2 || uart_awake) PIN_REG(i, PX_SEL0) |= b;
            else pin_gpio(i);
            PIN_REG(i, PX_DIR) &= ~b;
            pin_mode[i] = mode;
            return 0;
        }
        if (uart_awake) while (UCA1STATW & UCBUSY) ;
    }

    pin_mode[i] = mode;
    pin_gpio(i);
    if (mode == PM_AIN) {
        PIN_REG(i, PX_SEL0) |= b;
        PIN_REG(i, PX_SEL1) |= b;
        SYSCFG2 |= 1 << adc_ch[i];
    }
    if (mode == PM_PP || mode == PM_PWM) PIN_REG(i, PX_DIR) |= b;   // PWM starts low
    else PIN_REG(i, PX_DIR) &= ~b;
    PIN_REG(i, PX_OUT) &= ~b;           // OD and I2C: low when driven
    return 0;
}

void hw_pin_write(uint8_t pin, uint8_t level) {
    uint8_t i = pin - 1, b = pin_bit[i];
    if (pin_mode[i] == PM_PP) {
        if (level) PIN_REG(i, PX_OUT) |= b;
        else PIN_REG(i, PX_OUT) &= ~b;
    } else {                            // OD, I2C: driven low or released
        if (level) PIN_REG(i, PX_DIR) &= ~b;
        else PIN_REG(i, PX_DIR) |= b;
    }
}

uint8_t hw_pin_read(uint8_t pin) {
    uint8_t i = pin - 1;
    return (PIN_REG(i, PX_IN) & pin_bit[i]) != 0;
}

int16_t hw_adc(uint8_t pin) {
    uint8_t ch = adc_ch[pin - 1];
    if (!ch) return -1;
    ADCCTL0 = 0;                        // ENC off: the channel may change
    ADCCTL1 = ADCSHP;
    ADCCTL2 = ADCRES_10;
    ADCMCTL0 = ch;                      // reference: AVCC and AVSS
    ADCIFG = 0;
    ADCCTL0 = ADCSHT_16 | ADCON;
    ADCCTL0 |= ADCENC | ADCSC;
    while (!(ADCIFG & ADCIFG0)) ;
    return (int16_t)(ADCMEM0 & 0x3FF);
}

// The LED (P2.7): lit by a low pin.
void hw_led(uint8_t on) {
    if (on) p2_clr(BIT7);
    else p2_set(BIT7);
    P2DIR |= BIT7;
}

// ---- local I2C master on C (SCL) and D (SDA), bit-banged ------------------

#define SCL 2
#define SDA 3

static void line(uint8_t i, uint8_t high) {
    hw_pin_write(i + 1, high);
    delay_us4();
    // a device may hold SCL low (clock stretching): wait up to ~1 ms
    for (uint16_t t = 0; high && i == SCL && !hw_pin_read(SCL + 1) && t < 250; t++)
        delay_us4();
}

static uint8_t i2c_byte(uint8_t out, uint8_t ack, uint8_t *in) {
    uint8_t v = 0;
    for (uint8_t k = 0; k < 8; k++) {
        line(SDA, out & 0x80);
        out <<= 1;
        line(SCL, 1);
        v = (v << 1) | hw_pin_read(SDA + 1);
        line(SCL, 0);
    }
    line(SDA, !ack);            // ACK bit: sent when reading
    line(SCL, 1);
    uint8_t nack = hw_pin_read(SDA + 1);
    line(SCL, 0);
    line(SDA, 1);
    if (in) *in = v;
    return nack;
}

static void i2c_start(void) {
    line(SDA, 1);
    line(SCL, 1);
    line(SDA, 0);
    line(SCL, 0);
}

int hw_i2c(uint8_t addr, const uint8_t *w, uint8_t wn, uint8_t *r, uint8_t rn) {
    int res = 0;
    if (wn || !rn) {
        i2c_start();
        res = i2c_byte(addr << 1, 0, 0);
        while (!res && wn--) res = i2c_byte(*w++, 0, 0);
    }
    if (!res && rn) {
        i2c_start();
        res = i2c_byte((addr << 1) | 1, 0, 0);
        while (!res && rn--) i2c_byte(0xFF, rn != 0, r++);
    }
    line(SDA, 0);               // stop
    line(SCL, 1);
    line(SDA, 1);
    return res ? -1 : 0;
}

// ---- files: the FRAM file store (fstore.c) ---------------------------------

int hw_fopen(const char *name, uint8_t mode) { return fst_open(name, mode); }
int hw_fread(uint8_t *buf, uint16_t len) { return fst_read(buf, len); }
int hw_fwrite(const uint8_t *buf, uint16_t len) { return fst_write(buf, len); }
int hw_fclose(void) { return fst_close(); }
void hw_fabort(void) { fst_abort(); }
int hw_fdelete(const char *name) { return fst_delete(name); }
int hw_fdir(fs_dir_cb cb) { return fst_dir(cb); }
int hw_fformat(void) { return fst_format(); }

// ---- start-up ----------------------------------------------------------------

static void pins_init(void) {
    // quiet at power-on (Sechs): the pins on the contacts are inputs (WPN,
    // P1.0 on rear pin 12, pulled down); the unbonded ones (P2.2-P2.4,
    // P3.0-P3.2) driven low; the thermistor divider (P1.1) analog
    P1OUT = 0;
    P1DIR = 0;
    P1REN = BIT0;
    P2OUT = BIT7;               // LED off
    P2DIR = BIT2 | BIT3 | BIT4 | BIT7;
    P3OUT = 0;
    P3DIR = BIT0 | BIT1 | BIT2;
    P1SEL0 |= BIT1;
    P1SEL1 |= BIT1;
    SYSCFG2 |= 1 << 1;
}

int main(void) {
    pins_init();
    clock_init();
    fst_mount();
    i2c_target_init();
    uart_init();
    __asm__ volatile ("nop\n\teint\n\tnop");

    // BOOT.BAS is loaded now (so that INFO shows its PINS) and run after
    // the boot window, unless the console is woken or a master halts the
    // module.
    uint8_t loaded = basic_boot();
    sechs.r[SR_STATUS] = ST_BOOT;
    for (uint16_t t = 0; t < BOOT_WINDOW_MS && !halted; t++) {
        hw_delay_ms(1);
        service();
        if (uart_poll()) halted = 1;
    }
    sechs.r[SR_STATUS] &= ~ST_BOOT;
    if (loaded && !halted) basic_yield((uint8_t *)"RUN");
#ifdef LS30_SIM
    for (const char *p = sim_in; *p; p++) console_char((uint8_t)*p);
    sim_done();
#endif

    for (;;) {
        service();
        int c;
        while ((c = sechs_getc()) >= 0) console_char(c);
        uart_poll();
    }
}

// ---- the interrupt vectors (0xFF80-0xFFFF) ---------------------------------
//
// eUSCI_B0 at 0xFFE0, eUSCI_A1 at 0xFFE2, reset at 0xFFFE (datasheet,
// table 6-2). Every other one returns at once.

extern void _reset(void), isr_i2c(void), isr_uart(void), isr_none(void);
#define V(f) ((uint16_t)(uintptr_t)(f))

__attribute__((section(".vectors"), used))
const uint16_t vectors[64] = {
    [0 ... 47] = V(isr_none),
    [48] = V(isr_i2c),          // 0xFFE0 eUSCI_B0
    [49] = V(isr_uart),         // 0xFFE2 eUSCI_A1
    [50 ... 62] = V(isr_none),
    [63] = V(_reset),           // 0xFFFE
};
