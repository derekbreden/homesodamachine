/*
 * watchdog_core.h — Frozen Hardware Pump Runaway Safety Integrator
 *
 * Target:   Microchip ATtiny202-SSNR (LCSC C615531, SOIC-8, UPDI fuse-locked)
 * Product:  Home Soda Machine Companion (ARCHITECTURE.md §4.3, DD-08)
 *
 * Safety architecture (immune to ESP32-S3 hang, CM4 crash, cloud bugs, and OTA):
 *   - Samples both Kamoer KPHM600 DRV8870 drive pairs independently:
 *       Channel A: PUMP_A_IN1 (PA6), PUMP_A_IN2 (PA7)
 *       Channel B: PUMP_B_IN1 (PA1), PUMP_B_IN2 (PA2)
 *   - Active-drive detection matches the DRV8870DDAR H-bridge truth table:
 *       (0,0) = Coast  (OFF)
 *       (1,0) = Fwd    (ON  -> integrates)
 *       (0,1) = Rev    (ON  -> integrates; prevents stuck-reverse overheating)
 *       (1,1) = Brake  (OFF -> shorting motor leads draws zero 12 V pump energy)
 *     Hence ch_on = (in1 ^ in2) works identically for both fast-decay and
 *     slow-decay 20 kHz PWM without false counts during active braking.
 *   - Boot-idle interlock (closes brown-out / WDT reset re-arm loophole):
 *       * After POR/BOD/WDT reset, MAXRUN_OK remains LOW until BOTH pump
 *         channels are continuously OFF for WD_BOOT_IDLE_DUS = 500,000 (50.0 ms).
 *       * Any active drive during startup resets the 50 ms boot-idle timer so
 *         a stuck-HIGH fault can never re-arm after an MCU or watchdog reset.
 *   - Per-channel true cumulative ON-time integration (0.1 us = 100 ns units):
 *       * Hard ceiling: WD_MAX_ON_DUS = 65,000,000 (6.50 s) -> <= 93.0 mL
 *         absolute physical maximum at 14.3 mL/s full-speed Head B flow.
 *         (ATtiny202 internal RC +/-3% tolerance -> 6.30-6.70 s effective trip.)
 *       * Independent idle reset: WD_IDLE_RESET_DUS = 30,000,000 (3.00 s) of
 *         continuous OFF on channel k resets ONLY channel k's accumulator.
 *         Any gap < 3.00 s NEVER resets the integrator (anti-cheat).
 *       * Fault latching: once either channel reaches >= 6.50 s cumulative ON,
 *         MAXRUN_OK latches LOW permanently until a full power cycle (VDD POR).
 *   - Datasheet SOA & PWM aliasing immunity (ATtiny202 5.0 MHz @ 3.3 V / 2.6 V BOD):
 *       Microchip ATtiny202 SOA guarantees 0-5 MHz across 1.8-5.5 V (covering
 *       the full 2.6 V BOD brown-out threshold with zero overclocking).
 *       main.c runs CLK_PER = 20 MHz / 4 = 5.0 MHz (0.2 us/cycle) and TCB0 at
 *       WD_AVR_TICK_DUS = 1906 (190.6 us = 953 cycles, CCMP = 952).
 *       Because 953 is prime and gcd(953, 250) = 1 (250 cycles = 50.0 us = 20 kHz),
 *       every 250 samples (47.65 ms) sweeps all 250 0.2 us phase bins once
 *       (0.4% resolution, <= +/-0.2% duty quantization error, ~7x CPU headroom).
 */

#ifndef COMPANION_WATCHDOG_CORE_H
#define COMPANION_WATCHDOG_CORE_H

#include <stdint.h>
#include <stdbool.h>

#define WD_CHANNELS          2U
#define WD_BOOT_IDLE_DUS     500000UL    /* 50.0 ms continuous both-OFF required to arm */
#define WD_MAX_ON_DUS        65000000UL  /* 6.50 s hard ceiling in 0.1 us units */
#define WD_IDLE_RESET_DUS    30000000UL  /* 3.00 s continuous OFF reset (0.1 us) */
#define WD_AVR_TICK_DUS      1906UL      /* 190.6 us = 953 cycles @ 5.0 MHz (prime vs 250) */

#define WD_FAULT_NONE        0x00U
#define WD_FAULT_CH_A        0x01U
#define WD_FAULT_CH_B        0x02U

typedef struct {
    uint32_t on_dus[WD_CHANNELS];
    uint32_t off_dus[WD_CHANNELS];
    uint32_t boot_idle_dus;
    uint8_t  fault_mask;
    bool     armed;
} wd_state_t;

static inline void wd_init(wd_state_t *st)
{
    for (uint8_t ch = 0; ch < WD_CHANNELS; ch++) {
        st->on_dus[ch] = 0UL;
        st->off_dus[ch] = 0UL;
    }
    st->boot_idle_dus = 0UL;
    st->fault_mask = WD_FAULT_NONE;
    st->armed = false;
}

static inline bool wd_is_armed(const wd_state_t *st)
{
    return st->armed;
}

static inline bool wd_is_faulted(const wd_state_t *st)
{
    return st->fault_mask != WD_FAULT_NONE;
}

static inline bool wd_is_ok(const wd_state_t *st)
{
    return st->armed && (st->fault_mask == WD_FAULT_NONE);
}

static inline void wd_update_channel(wd_state_t *st, uint8_t ch, uint32_t dt_dus, bool active)
{
    if (st->fault_mask != WD_FAULT_NONE) {
        return; /* Permanently latched LOW until clean VDD power cycle */
    }

    if (active) {
        st->off_dus[ch] = 0UL;
        if (st->on_dus[ch] >= WD_MAX_ON_DUS || (WD_MAX_ON_DUS - st->on_dus[ch]) <= dt_dus) {
            st->on_dus[ch] = WD_MAX_ON_DUS;
            st->fault_mask |= (uint8_t)(1U << ch);
        } else {
            st->on_dus[ch] += dt_dus;
        }
    } else {
        if (st->on_dus[ch] > 0UL) {
            if (st->off_dus[ch] >= WD_IDLE_RESET_DUS || (WD_IDLE_RESET_DUS - st->off_dus[ch]) <= dt_dus) {
                st->on_dus[ch] = 0UL;
                st->off_dus[ch] = 0UL;
            } else {
                st->off_dus[ch] += dt_dus;
            }
        }
    }
}

/*
 * Advance boot-idle gate and both pump channels by dt_dus (0.1 us units).
 * Returns true strictly when armed AND unfaulted (MAXRUN_OK should be HIGH).
 * Returns false while waiting for 50 ms boot-idle OR when latched in fault.
 */
static inline bool wd_step(
    wd_state_t *st,
    uint32_t dt_dus,
    bool a_in1,
    bool a_in2,
    bool b_in1,
    bool b_in2
)
{
    if (st->fault_mask != WD_FAULT_NONE) {
        return false;
    }

    const bool a_on = (a_in1 != a_in2);
    const bool b_on = (b_in1 != b_in2);

    if (!st->armed) {
        if (!a_on && !b_on) {
            if (st->boot_idle_dus >= WD_BOOT_IDLE_DUS || (WD_BOOT_IDLE_DUS - st->boot_idle_dus) <= dt_dus) {
                st->boot_idle_dus = WD_BOOT_IDLE_DUS;
                st->armed = true;
            } else {
                st->boot_idle_dus += dt_dus;
            }
        } else {
            st->boot_idle_dus = 0UL;
        }
        return st->armed;
    }

    wd_update_channel(st, 0U, dt_dus, a_on);
    wd_update_channel(st, 1U, dt_dus, b_on);
    return wd_is_ok(st);
}

#endif /* COMPANION_WATCHDOG_CORE_H */
