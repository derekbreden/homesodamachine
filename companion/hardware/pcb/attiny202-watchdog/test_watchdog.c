/*
 * test_watchdog.c — Host Verification Suite for ATtiny202-SSNR Hardware Pump Watchdog
 *
 * Build & Run:
 *   clang -std=c11 -Wall -Wextra -Werror -pedantic -O2 test_watchdog.c -o test_watchdog && ./test_watchdog
 *
 * Verifies every safety invariant of watchdog_core.h against ARCHITECTURE.md §4.3
 * and DD-08 (at exact 5.0 MHz / 190.6 us TCB0 sampling):
 *   1. Brio 32 oz pour verification & duty-cycle mathematical audit:
 *        (a) 38 s Brio 32 oz pour at 25% PWM burst-paced (1.2 s @ 25% PWM / 0.8 s
 *            pause -> 15% net = 5.70 s ON, gaps < 3.0 s so integrator never resets) PASSES.
 *        (b) 25.0 s Brio 20 oz pour at continuous 25% 20 kHz PWM (6.25 s ON) PASSES.
 *        (c) 38.0 s Brio 32 oz pour at continuous 16% 20 kHz PWM (6.08 s ON) PASSES.
 *        (d) Mathematical safety audit: continuous 25% PWM for 38 s = 9.50 s ON > 6.50 s
 *            MUST trip at 26.00 s (+/- 0.8% quantization across 0.2 us phase bins),
 *            proving zero low-duty runaway loophole!
 *   2. Back-to-back 6.0 s Channel A -> 6.0 s Channel B rinses PASS (0 ms gap) and
 *      6.0 s Channel A -> 3.0 s continuous OFF -> 6.0 s Channel A PASSES.
 *   3. Stuck HIGH (100% duty) trips MAXRUN_OK = LOW strictly at 6.500 s and stays
 *      latched LOW permanently until clean VDD power cycle.
 *   4. Stuck 50% 20 kHz PWM runaway trips strictly at 13.000 s wall-clock
 *      (6.500 s cumulative ON), verified at BOTH 0.1 us exact and 190.6 us AVR TCB0 tick.
 *   5. Rapid pulsing (< 3.0 s OFF gaps) CANNOT cheat the integrator.
 *   6. Active braking (1,1) accumulates 0 us; stuck reverse (0,1) trips at 6.500 s.
 *   7. Boot-idle interlock: PA3 stays LOW indefinitely if either pump is stuck HIGH
 *      at boot/reset, resets on glitchy < 50 ms idle, and arms strictly after 50.0 ms
 *      of continuous both-channels-idle.
 */

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
#include <inttypes.h>
#include "watchdog_core.h"

static int g_failures = 0;

#define CHECK(cond, ...)                                                        \
    do {                                                                        \
        if (!(cond)) {                                                          \
            fprintf(stderr, "FAIL [%s:%d]: ", __FILE__, __LINE__);              \
            fprintf(stderr, __VA_ARGS__);                                       \
            fprintf(stderr, "\n");                                              \
            g_failures++;                                                       \
        }                                                                       \
    } while (0)

/*
 * Cleanly initialize and arm the watchdog through its mandatory 50.0 ms
 * both-channels-idle startup window.
 */
static void wd_init_and_arm(wd_state_t *st)
{
    wd_init(st);
    CHECK(!wd_is_armed(st) && !wd_is_ok(st), "Watchdog must start disarmed (MAXRUN_OK LOW)");
    for (uint32_t ms = 0U; ms < 50U; ms++) {
        (void)wd_step(st, 10000UL, false, false, false, false);
    }
    CHECK(wd_is_armed(st) && wd_is_ok(st), "Watchdog must arm after 50.0 ms continuous idle");
}

/*
 * Simulate channel ch driven by 20.000 kHz PWM (50.0 us = 500 dus period) with
 * duty_pct (0..100) for duration_ms milliseconds using the exact ATtiny202 5 MHz
 * TCB0 tick (190.6 us = 1906 dus).
 * Returns wall-clock time in dus (0.1 us) when fault tripped, or 0 if OK.
 */
static uint64_t sim_20khz_pwm_avr_tick(
    wd_state_t *st,
    uint8_t ch,
    uint32_t duration_ms,
    uint32_t duty_pct,
    bool reverse
)
{
    const uint64_t total_dus = (uint64_t)duration_ms * 10000ULL;
    const uint32_t period_dus = 500U;
    const uint32_t high_dus = (period_dus * duty_pct) / 100U;
    uint64_t t_dus = 0ULL;

    while (t_dus < total_dus) {
        const uint32_t phase_dus = (uint32_t)(t_dus % period_dus);
        const bool active = (phase_dus < high_dus);
        const bool a1 = (ch == 0U) && active && !reverse;
        const bool a2 = (ch == 0U) && active && reverse;
        const bool b1 = (ch == 1U) && active && !reverse;
        const bool b2 = (ch == 1U) && active && reverse;

        t_dus += WD_AVR_TICK_DUS;
        if (!wd_step(st, WD_AVR_TICK_DUS, a1, a2, b1, b2)) {
            return t_dus;
        }
    }
    return 0ULL;
}

static void test_brio_32oz_pour_and_duty_audit(void)
{
    /* 1a. 38 s Brio 32 oz pour at 25% PWM burst-paced (1.2 s @ 25% / 0.8 s OFF -> ~5.70 s ON) */
    wd_state_t st;
    wd_init_and_arm(&st);
    for (uint32_t burst = 0U; burst < 19U; burst++) {
        uint64_t trip = sim_20khz_pwm_avr_tick(&st, 0U, 1200U, 25U, false);
        CHECK(trip == 0ULL, "Brio 32 oz burst %u unexpectedly tripped", burst);
        trip = sim_20khz_pwm_avr_tick(&st, 0U, 800U, 0U, false);
        CHECK(trip == 0ULL, "Brio 32 oz pause %u unexpectedly tripped", burst);
    }
    const uint32_t brio32_on_dus = st.on_dus[0];
    CHECK(wd_is_ok(&st), "38 s Brio 32 oz pour (25%% PWM burst-paced, ~5.70 s ON) must PASS");
    CHECK(brio32_on_dus >= 56500000UL && brio32_on_dus <= 58000000UL,
          "Expected ~5.70 s cumulative ON (+/-1%%), got %.6f s", (double)brio32_on_dus / 1e7);

    /* 1b. 25.0 s Brio 20 oz pour at continuous 25% 20 kHz PWM (~6.25 s ON < 6.50 s) */
    wd_init_and_arm(&st);
    uint64_t trip20 = sim_20khz_pwm_avr_tick(&st, 0U, 25000U, 25U, false);
    CHECK(trip20 == 0ULL && wd_is_ok(&st),
          "25.0 s 20 oz Brio pour at continuous 25%% PWM (~6.25 s ON) must PASS");

    /* 1c. 38.0 s Brio 32 oz pour at continuous 16% 20 kHz PWM (6.080 s ON < 6.50 s) */
    wd_init_and_arm(&st);
    uint64_t trip38_16 = sim_20khz_pwm_avr_tick(&st, 0U, 38000U, 16U, false);
    CHECK(trip38_16 == 0ULL && wd_is_ok(&st),
          "38 s Brio 32 oz pour at continuous 16%% PWM (6.080 s ON) must PASS");

    /*
     * 1d. Safety audit: continuous 25.0% PWM for 38.0 s = 9.50 s cumulative ON > 6.50 s.
     *     An uncheatable 6.50 s cumulative integrator MUST trip at ~26.00 s
     *     (6.50 s / 0.25 = 26.00 s; at 5 MHz / 0.2 us phase bins, 63/250 = 25.2% -> 25.79 s).
     */
    wd_init_and_arm(&st);
    uint64_t trip25_runaway = sim_20khz_pwm_avr_tick(&st, 0U, 38000U, 25U, false);
    CHECK(!wd_is_ok(&st) && wd_is_faulted(&st) &&
          trip25_runaway >= 257500000ULL && trip25_runaway <= 262500000ULL,
          "Continuous 25%% PWM runaway must trip within 25.75-26.25 s, got %.6f s",
          (double)trip25_runaway / 1e7);

    printf("PASS: test_brio_32oz_pour_and_duty_audit "
           "(38s burst-25%% PASS [%.3fs ON]; 25.0s cont-25%% PASS; "
           "38s cont-16%% PASS; cont-25%% runaway tripped at %.6fs)\n",
           (double)brio32_on_dus / 1e7, (double)trip25_runaway / 1e7);
}

static void test_back_to_back_rinses(void)
{
    wd_state_t st;
    wd_init_and_arm(&st);

    /* 6.00 s full-power Channel A rinse */
    uint64_t trip_a = sim_20khz_pwm_avr_tick(&st, 0U, 6000U, 100U, false);
    CHECK(trip_a == 0ULL && wd_is_ok(&st), "6.0 s Channel A rinse must PASS");

    /* 0 ms gap -> immediate 6.00 s full-power Channel B rinse */
    uint64_t trip_b = sim_20khz_pwm_avr_tick(&st, 1U, 6000U, 100U, false);
    CHECK(trip_b == 0ULL && wd_is_ok(&st), "Immediate 6.0 s Channel B rinse must PASS");

    /* During Channel B's 6.0 s rinse, Channel A was OFF for >= 3.0 s -> Channel A reset */
    CHECK(st.on_dus[0] == 0UL, "Channel A must independently reset after 3.0 s OFF (got %" PRIu32 ")", st.on_dus[0]);
    CHECK(st.on_dus[1] >= 59990000UL && st.on_dus[1] <= 60010000UL,
          "Channel B should hold ~6.000 s ON (got %.6f s)", (double)st.on_dus[1] / 1e7);

    /* Immediate second 6.0 s Channel A rinse must also PASS now that A reset */
    uint64_t trip_a2 = sim_20khz_pwm_avr_tick(&st, 0U, 6000U, 100U, false);
    CHECK(trip_a2 == 0ULL && wd_is_ok(&st), "Post-reset 6.0 s Channel A rinse must PASS");

    printf("PASS: test_back_to_back_rinses (6.0s Ch A -> 0ms -> 6.0s Ch B -> 0ms -> 6.0s Ch A)\n");
}

static void test_stuck_high_strict_6_50s_and_latch(void)
{
    wd_state_t st;
    wd_init_and_arm(&st);

    /* Exact 1 ms (10,000 dus) steps: HIGH at 6,499 ms, tripped LOW at 6,500 ms */
    for (uint32_t ms = 1U; ms <= 6499U; ms++) {
        bool ok = wd_step(&st, 10000UL, true, false, false, false);
        CHECK(ok, "Stuck HIGH tripped early at %u ms", ms);
    }
    bool ok_at_6500 = wd_step(&st, 10000UL, true, false, false, false);
    CHECK(!ok_at_6500 && wd_is_faulted(&st), "Stuck HIGH must trip strictly at 6.500 s");
    CHECK(st.fault_mask == WD_FAULT_CH_A, "Expected CH_A fault mask, got 0x%02x", st.fault_mask);

    /* Verify permanent latch: 60 s of continuous OFF must NOT clear MAXRUN_OK */
    for (uint32_t s = 0U; s < 60U; s++) {
        bool ok = wd_step(&st, 10000000UL, false, false, false, false);
        CHECK(!ok && !wd_is_ok(&st) && wd_is_faulted(&st), "Fault unlatched during idle at %u s!", s);
    }

    /* Verify AVR 190.6 us tick accuracy on Channel B stuck HIGH */
    wd_init_and_arm(&st);
    uint64_t trip_avr = sim_20khz_pwm_avr_tick(&st, 1U, 7000U, 100U, false);
    CHECK(!wd_is_ok(&st) && trip_avr >= 65000000ULL && trip_avr <= 65002000ULL,
          "AVR 190.6us tick Ch B stuck HIGH must trip at 6.500 s (+0/+190.6 us), got %.6f s",
          (double)trip_avr / 1e7);

    printf("PASS: test_stuck_high_strict_6_50s_and_latch (exact 6.500 s, AVR 190.6us tick %.6f s, permanently latched)\n",
           (double)trip_avr / 1e7);
}

static void test_stuck_50pct_pwm_strict_13_00s(void)
{
    /* Exact 1 us (10 dus) resolution: 20 kHz 50% PWM (25 us ON, 25 us OFF) */
    wd_state_t st;
    wd_init_and_arm(&st);
    uint64_t t_dus = 0ULL;
    uint64_t trip_exact = 0ULL;
    while (t_dus < 150000000ULL) {
        const bool active = ((t_dus % 500ULL) < 250ULL);
        t_dus += 10ULL;
        if (!wd_step(&st, 10UL, active, false, false, false)) {
            trip_exact = t_dus;
            break;
        }
    }
    CHECK(!wd_is_ok(&st) && trip_exact >= 129999700ULL && trip_exact <= 130000000ULL,
          "50%% 20 kHz PWM must trip at 13.000 s wall-clock, got %.6f s", (double)trip_exact / 1e7);
    CHECK(st.on_dus[0] == WD_MAX_ON_DUS, "Cumulative ON must equal 6.500 s, got %" PRIu32, st.on_dus[0]);

    /* Verify AVR 190.6 us co-prime sampling on 50% 20 kHz PWM (125/250 = exact 50.00%) */
    wd_init_and_arm(&st);
    uint64_t trip_avr = sim_20khz_pwm_avr_tick(&st, 0U, 15000U, 50U, false);
    CHECK(!wd_is_ok(&st) && trip_avr >= 129950000ULL && trip_avr <= 130050000ULL,
          "AVR 190.6us tick 50%% 20 kHz PWM must trip at 13.000 s (+/-5 ms), got %.6f s",
          (double)trip_avr / 1e7);

    printf("PASS: test_stuck_50pct_pwm_strict_13_00s (exact %.6f s, AVR 190.6us tick %.6f s)\n",
           (double)trip_exact / 1e7, (double)trip_avr / 1e7);
}

static void test_rapid_pulsing_cannot_cheat(void)
{
    /* Pattern 1: 2.0 s ON / 2.999 s OFF repeated (1 ms shy of 3.000 s reset!) */
    wd_state_t st;
    wd_init_and_arm(&st);
    uint64_t cum_on_ms = 0ULL;
    uint64_t wall_ms = 0ULL;
    bool tripped = false;

    for (uint32_t cycle = 0U; cycle < 10U && !tripped; cycle++) {
        for (uint32_t ms = 0U; ms < 2000U; ms++) {
            wall_ms++;
            cum_on_ms++;
            if (!wd_step(&st, 10000UL, true, false, false, false)) {
                tripped = true;
                break;
            }
        }
        if (tripped) {
            break;
        }
        for (uint32_t ms = 0U; ms < 2999U; ms++) {
            wall_ms++;
            bool ok = wd_step(&st, 10000UL, false, false, false, false);
            CHECK(ok, "Should not trip during OFF gap");
        }
    }
    CHECK(tripped && cum_on_ms == 6500ULL && wall_ms == 15497ULL,
          "2.0s ON / 2.999s OFF cheated integrator! tripped=%d cum_on=%" PRIu64 " ms wall=%" PRIu64 " ms",
          tripped, cum_on_ms, wall_ms);

    /* Pattern 2: Rapid 100 ms ON / 2500 ms OFF pulsing */
    wd_init_and_arm(&st);
    cum_on_ms = 0ULL;
    tripped = false;
    for (uint32_t cycle = 0U; cycle < 100U && !tripped; cycle++) {
        for (uint32_t ms = 0U; ms < 100U; ms++) {
            cum_on_ms++;
            if (!wd_step(&st, 10000UL, false, false, true, false)) {
                tripped = true;
                break;
            }
        }
        if (tripped) {
            break;
        }
        for (uint32_t ms = 0U; ms < 2500U; ms++) {
            wd_step(&st, 10000UL, false, false, false, false);
        }
    }
    CHECK(tripped && cum_on_ms == 6500ULL,
          "100ms ON / 2.5s OFF cheated integrator! tripped=%d cum_on=%" PRIu64 " ms",
          tripped, cum_on_ms);

    printf("PASS: test_rapid_pulsing_cannot_cheat (2.0s/2.999s & 0.1s/2.5s both tripped at exact 6.500 s ON)\n");
}

static void test_brake_and_reverse_drive(void)
{
    wd_state_t st;
    wd_init_and_arm(&st);

    /* Active brake (IN1=1, IN2=1) must NOT accumulate motor ON-time */
    for (uint32_t ms = 0U; ms < 10000U; ms++) {
        bool ok = wd_step(&st, 10000UL, true, true, true, true);
        CHECK(ok, "Active brake (1,1) should not trip watchdog");
    }
    CHECK(st.on_dus[0] == 0UL && st.on_dus[1] == 0UL, "Brake state must accumulate 0 us");

    /* Reverse drive (IN1=0, IN2=1) MUST integrate and trip at 6.500 s */
    uint64_t trip_rev = sim_20khz_pwm_avr_tick(&st, 0U, 7000U, 100U, true);
    CHECK(!wd_is_ok(&st) && trip_rev >= 65000000ULL && trip_rev <= 65002000ULL,
          "Stuck reverse (0,1) must trip at 6.500 s (+0/+190.6 us), got %.6f s", (double)trip_rev / 1e7);

    printf("PASS: test_brake_and_reverse_drive (brake=0 us, stuck reverse tripped at %.6f s)\n",
           (double)trip_rev / 1e7);
}

static void test_boot_idle_interlock(void)
{
    wd_state_t st;
    wd_init(&st);

    /* 7a. Stuck HIGH on Channel A at boot must NEVER arm (closes brown-out re-arm loophole) */
    for (uint32_t ms = 0U; ms < 10000U; ms++) {
        bool ok = wd_step(&st, 10000UL, true, false, false, false);
        CHECK(!ok && !wd_is_armed(&st) && !wd_is_faulted(&st),
              "Stuck-HIGH at boot armed prematurely at %u ms!", ms);
    }

    /* 7b. Glitchy startup: 49 ms idle then 1 ms Channel B active must reset boot-idle timer */
    for (uint32_t ms = 0U; ms < 49U; ms++) {
        bool ok = wd_step(&st, 10000UL, false, false, false, false);
        CHECK(!ok && !wd_is_armed(&st), "Armed before 50 ms idle at %u ms!", ms);
    }
    bool glitch = wd_step(&st, 10000UL, false, false, true, false);
    CHECK(!glitch && !wd_is_armed(&st) && st.boot_idle_dus == 0UL,
          "Active glitch during boot did not reset boot_idle_dus!");

    /* 7c. Continuous 50.0 ms both-channels-idle (including brake (1,1) = OFF) arms cleanly */
    for (uint32_t ms = 0U; ms < 49U; ms++) {
        bool ok = wd_step(&st, 10000UL, false, false, true, true);
        CHECK(!ok && !wd_is_armed(&st), "Armed early at %u ms!", ms);
    }
    bool armed_now = wd_step(&st, 10000UL, false, false, false, false);
    CHECK(armed_now && wd_is_armed(&st) && wd_is_ok(&st),
          "Failed to arm strictly at 50.0 ms continuous idle!");

    /* 7d. Once armed, stuck-HIGH trips normally at 6.500 s */
    uint64_t trip = sim_20khz_pwm_avr_tick(&st, 0U, 7000U, 100U, false);
    CHECK(!wd_is_ok(&st) && wd_is_faulted(&st) && trip >= 65000000ULL && trip <= 65002000ULL,
          "Post-arm stuck HIGH must trip at 6.500 s, got %.6f s", (double)trip / 1e7);

    printf("PASS: test_boot_idle_interlock (10s stuck-HIGH blocked, 49ms glitch reset, armed at 50.0ms, tripped at %.6fs)\n",
           (double)trip / 1e7);
}

int main(void)
{
    printf("=== ATtiny202-SSNR Hardware Pump Watchdog Host Verification (5.0 MHz / 190.6 us) ===\n");
    test_brio_32oz_pour_and_duty_audit();
    test_back_to_back_rinses();
    test_stuck_high_strict_6_50s_and_latch();
    test_stuck_50pct_pwm_strict_13_00s();
    test_rapid_pulsing_cannot_cheat();
    test_brake_and_reverse_drive();
    test_boot_idle_interlock();

    if (g_failures > 0) {
        fprintf(stderr, "FAILED: %d assertion(s) failed.\n", g_failures);
        return EXIT_FAILURE;
    }
    printf("ALL 7 WATCHDOG TEST SUITES PASSED (0 failures).\n");
    return EXIT_SUCCESS;
}
