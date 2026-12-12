/*
 * main.c — Frozen Bare-Metal Firmware for ATtiny202-SSNR Hardware Pump Watchdog
 *
 * Target:     ATtiny202-SSNR (SOIC-8, LCSC C615531), 5.0 MHz CLK_PER (20 MHz / 4) + WDT
 *             5.0 MHz is 100% within Microchip ATtiny202 SOA across 1.8-5.5 V
 *             (guaranteed all the way down to the 2.6 V BOD threshold).
 * Build:      avr-gcc -mmcu=attiny202 -Os -DF_CPU=5000000UL -Wall -Wextra -Werror
 * Lock:       Program via UPDI (J12), verify flash, then lock LOCKBIT (and
 *             optionally disable UPDI via SYSCFG0.RSTPINCFG on final production
 *             units) so NO OTA or field bus can modify it.
 *
 * Pinout (matches companion-mainboard.tsx U3 ATtiny202-SSNR verbatim):
 *   Pin 1  VDD   <- 3V3_SYS (0.1 uF C6 bypass)
 *   Pin 2  PA6   <- PUMP_A_IN1 (ESP32 GPIO4, 100 kOhm PD at gate)
 *   Pin 3  PA7   <- PUMP_A_IN2 (ESP32 GPIO5, 100 kOhm PD at gate)
 *   Pin 4  PA1   <- PUMP_B_IN1 (ESP32 GPIO6, 100 kOhm PD at gate)
 *   Pin 5  PA2   <- PUMP_B_IN2 (ESP32 GPIO7, 100 kOhm PD at gate)
 *   Pin 6  PA0   <- UPDI (J12 factory prog header)
 *   Pin 7  PA3   -> MAXRUN_OK (push-pull -> U5 74LVC1G08GW.A; 100 kOhm PD R7)
 *   Pin 8  GND   <- GND
 *
 * Hardware fail-safe behavior:
 *   - On reset/brown-out (BOD 2.6 V), PA3 defaults to Hi-Z -> external 100 kOhm
 *     pull-down R7 holds MAXRUN_OK LOW (all 4 DRV8870 inputs coast-off).
 *   - After clock setup (5.0 MHz) and internal WDT enable (256 ms), PA3 stays
 *     driven LOW until BOTH pump channels are observed continuously idle
 *     (a_in1 == a_in2 && b_in1 == b_in2) for 50.0 ms (WD_BOOT_IDLE_DUS),
 *     closing any brown-out or WDT-reset re-arm loophole while a channel is stuck.
 *   - TCB0 periodic flag fires every 190.6 us (953 cycles @ 5.0 MHz, CCMP = 952;
 *     gcd(953, 250) = 1 against 50.0 us / 20 kHz DRV8870 PWM period).
 *     Worst-case AVR -Os loop execution (~135 cycles for 2x 32-bit channel updates
 *     + GPIO + WDR) uses < 15% of the 953-cycle budget (~7x headroom, zero overrun).
 *   - On fault (>= 6.50 s cumulative ON, +/-3% internal RC -> 6.30-6.70 s), PA3
 *     drives LOW immediately (< 200 us latency) and latches LOW permanently in
 *     an infinite WDT-fed hold loop until VDD is power-cycled.
 */

#include <avr/io.h>
#include <avr/wdt.h>
#include <stdint.h>
#include <stdbool.h>
#include "watchdog_core.h"

#define PIN_PUMP_B_IN1  PIN1_bm   /* PA1 (SOIC-8 pin 4) */
#define PIN_PUMP_B_IN2  PIN2_bm   /* PA2 (SOIC-8 pin 5) */
#define PIN_MAXRUN_OK   PIN3_bm   /* PA3 (SOIC-8 pin 7) */
#define PIN_PUMP_A_IN1  PIN6_bm   /* PA6 (SOIC-8 pin 2) */
#define PIN_PUMP_A_IN2  PIN7_bm   /* PA7 (SOIC-8 pin 3) */

/* 20 MHz / 4 = 5.0 MHz (0.2 us/cycle) -> 190.6 us = 953 cycles -> CCMP = 952 */
#define TCB0_TOP_190_6US 952U

static inline void clock_init_5mhz(void)
{
    /* Prescale 20 MHz internal RC by 4 -> 5.0 MHz (SOA-legal across 1.8-5.5 V) */
    _PROTECTED_WRITE(CLKCTRL.MCLKCTRLB, CLKCTRL_PDIV_4X_gc | CLKCTRL_PEN_bm);
}

static inline void wdt_init_256ms(void)
{
    while (WDT.STATUS & WDT_SYNCBUSY_bm) {
        /* wait for WDT sync */
    }
    _PROTECTED_WRITE(WDT.CTRLA, WDT_PERIOD_256CLK_gc);
}

static inline void tcb0_init_190_6us(void)
{
    TCB0.CTRLA = 0x00U;
    TCB0.CTRLB = TCB_CNTMODE_INT_gc;
    TCB0.CCMP  = TCB0_TOP_190_6US;
    TCB0.CNT   = 0U;
    TCB0.INTFLAGS = TCB_CAPT_bm;
    TCB0.CTRLA = TCB_CLKSEL_CLKDIV1_gc | TCB_ENABLE_bm;
}

static inline void gpio_init(void)
{
    /* Drive MAXRUN_OK LOW first, then configure PA3 as output */
    VPORTA.OUT &= (uint8_t)(~PIN_MAXRUN_OK);
    VPORTA.DIR  = PIN_MAXRUN_OK; /* PA1, PA2, PA6, PA7 inputs; PA3 output */

    /* Disable pull-ups on inputs (external 100 kOhm PDs hold lines LOW) */
    PORTA.PIN1CTRL = 0x00U;
    PORTA.PIN2CTRL = 0x00U;
    PORTA.PIN6CTRL = 0x00U;
    PORTA.PIN7CTRL = 0x00U;
}

int main(void)
{
    wd_state_t st;

    clock_init_5mhz();
    gpio_init();
    wdt_init_256ms();
    tcb0_init_190_6us();
    wd_init(&st);

    /*
     * PA3 stays LOW until wd_step() verifies 50.0 ms continuous both-channels-idle.
     * WDT is fed on every 190.6 us tick while waiting and while running.
     */
    for (;;) {
        /* Wait for exact 190.6 us hardware tick */
        while ((TCB0.INTFLAGS & TCB_CAPT_bm) == 0U) {
            /* deterministic poll; zero ISR jitter */
        }
        TCB0.INTFLAGS = TCB_CAPT_bm;

        const uint8_t in = VPORTA.IN;
        const bool a_in1 = (in & PIN_PUMP_A_IN1) != 0U;
        const bool a_in2 = (in & PIN_PUMP_A_IN2) != 0U;
        const bool b_in1 = (in & PIN_PUMP_B_IN1) != 0U;
        const bool b_in2 = (in & PIN_PUMP_B_IN2) != 0U;

        const bool ok = wd_step(&st, WD_AVR_TICK_DUS, a_in1, a_in2, b_in1, b_in2);

        if (wd_is_faulted(&st)) {
            /* Immediately drive MAXRUN_OK LOW and latch permanently until VDD POR */
            VPORTA.OUT &= (uint8_t)(~PIN_MAXRUN_OK);
            for (;;) {
                wdt_reset();
            }
        }

        if (ok) {
            VPORTA.OUT |= PIN_MAXRUN_OK;
        } else {
            VPORTA.OUT &= (uint8_t)(~PIN_MAXRUN_OK);
        }

        wdt_reset();
    }
}
