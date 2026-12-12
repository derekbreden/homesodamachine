#include <unity.h>

#include "bottle_lifecycle.h"
#include "safety_interlocks.h"

using namespace companion_policy;

void setUp() {}
void tearDown() {}

namespace {

void test_door_open_1500ms_air_clear_and_close_900ms_reprime() {
    BottleLifecycle lc;
    uint32_t t = 1000;

    // Establish initial closed doors.
    PumpCommand cmd = lc.tick(t, 0, true, true, 23.0f, true, false);
    TEST_ASSERT_EQUAL(MotorAction::Coast, cmd.action);
    TEST_ASSERT_FALSE(lc.maintenanceActive());

    // Bay A door opens -> immediate 1.5 s reverse air-clear.
    t += 10;
    cmd = lc.tick(t, 0, false, true, 23.0f, true, false);
    TEST_ASSERT_TRUE(lc.maintenanceActive());
    TEST_ASSERT_EQUAL(MaintenanceAction::DoorAirClear, lc.activeMaintenance());
    TEST_ASSERT_EQUAL(PumpChannel::A, cmd.channel);
    TEST_ASSERT_EQUAL(MotorAction::Reverse, cmd.action);

    for (uint32_t ms = 10; ms < kAirClearReverseMs; ms += 10) {
        t += 10;
        cmd = lc.tick(t, 0, false, true, 23.0f, true, false);
        TEST_ASSERT_EQUAL(MotorAction::Reverse, cmd.action);
    }

    // At 1500 ms -> reverse air-clear finishes cleanly.
    t += 10;
    cmd = lc.tick(t, 0, false, true, 23.0f, true, false);
    TEST_ASSERT_EQUAL(MotorAction::Coast, cmd.action);
    TEST_ASSERT_FALSE(lc.maintenanceActive());
    TEST_ASSERT_TRUE(lc.bottle(PumpChannel::A).line_air_cleared);
    TEST_ASSERT_EQUAL_UINT32(1, lc.airClearCount(PumpChannel::A));

    // User drops in fresh bottle and closes Bay A door -> 0.9 s quiet forward re-prime.
    lc.installBottle(PumpChannel::A, FlavorKind::DietMountainDew, kDefaultBottleMl);
    t += 500;
    cmd = lc.tick(t, 0, true, true, 23.0f, true, false);
    TEST_ASSERT_EQUAL(MaintenanceAction::DoorReprime, lc.activeMaintenance());
    TEST_ASSERT_EQUAL(PumpChannel::A, cmd.channel);
    TEST_ASSERT_EQUAL(MotorAction::ForwardPwm, cmd.action);

    for (uint32_t ms = 10; ms < kReprimeForwardMs; ms += 10) {
        t += 10;
        cmd = lc.tick(t, 0, true, true, 23.0f, true, false);
        TEST_ASSERT_EQUAL(MotorAction::ForwardPwm, cmd.action);
    }

    t += 10;
    cmd = lc.tick(t, 0, true, true, 23.0f, true, false);
    TEST_ASSERT_EQUAL(MotorAction::Coast, cmd.action);
    TEST_ASSERT_FALSE(lc.maintenanceActive());
    TEST_ASSERT_FALSE(lc.bottle(PumpChannel::A).line_air_cleared);
    TEST_ASSERT_EQUAL_UINT32(1, lc.reprimeCount(PumpChannel::A));
}

void test_48h_stagnant_idle_triggers_automatic_air_clear() {
    BottleLifecycle lc;
    uint32_t t = 1000;
    lc.tick(t, 0, true, true, 23.0f, true, false);

    // Advance 47 hours: no air-clear yet.
    t += 100;
    PumpCommand cmd = lc.tick(t, 47ULL * 3600ULL, true, true, 23.0f, true, false);
    TEST_ASSERT_EQUAL(MotorAction::Coast, cmd.action);
    TEST_ASSERT_FALSE(lc.maintenanceActive());

    // Advance +1 hour (48 h total idle): Channel A runs 1.5 s reverse stagnant-line clear.
    t += 100;
    cmd = lc.tick(t, 3600ULL, true, true, 23.0f, true, false);
    TEST_ASSERT_EQUAL(MaintenanceAction::IdleAirClear, lc.activeMaintenance());
    TEST_ASSERT_EQUAL(PumpChannel::A, cmd.channel);
    TEST_ASSERT_EQUAL(MotorAction::Reverse, cmd.action);

    for (uint32_t ms = 0; ms < kAirClearReverseMs; ms += 50) {
        t += 50;
        lc.tick(t, 0, true, true, 23.0f, true, false);
    }
    TEST_ASSERT_TRUE(lc.bottle(PumpChannel::A).line_air_cleared);
    TEST_ASSERT_TRUE(lc.bottle(PumpChannel::A).needs_post_idle_preprime);

    // Channel B also runs its queued 48 h stagnant-line clear next.
    t += 50;
    cmd = lc.tick(t, 0, true, true, 23.0f, true, false);
    TEST_ASSERT_EQUAL(PumpChannel::B, cmd.channel);
    TEST_ASSERT_EQUAL(MotorAction::Reverse, cmd.action);
    for (uint32_t ms = 0; ms <= kAirClearReverseMs; ms += 50) {
        t += 50;
        lc.tick(t, 0, true, true, 23.0f, true, false);
    }
    TEST_ASSERT_TRUE(lc.bottle(PumpChannel::B).line_air_cleared);
    TEST_ASSERT_EQUAL_UINT32(1, lc.airClearCount(PumpChannel::A));
    TEST_ASSERT_EQUAL_UINT32(1, lc.airClearCount(PumpChannel::B));
}

void test_ble_gated_6s_cup_rinse_clears_attiny202_and_blocks_remote() {
    BottleLifecycle lc;
    AttinySupervisorModel attiny;
    uint32_t t = 1000;
    lc.tick(t, 0, true, true, 23.0f, true, false);

    // Remote LAN/Cloud attempt without BLE proximity MUST be rejected!
    TEST_ASSERT_EQUAL(RinseStartResult::BleProximityRequired,
                      lc.startCupRinse(PumpChannel::A, false, t, true));
    TEST_ASSERT_FALSE(lc.maintenanceActive());

    // BLE proximity verified: starts 6.0 s forward rinse (< 6.5 s ATtiny202 ceiling!).
    TEST_ASSERT_EQUAL(RinseStartResult::Started,
                      lc.startCupRinse(PumpChannel::A, true, t, true));

    uint32_t fwd_ms = 0;
    uint32_t rev_ms = 0;
    while (lc.maintenanceActive()) {
        const PumpCommand cmd = lc.tick(t, 0, true, true, 23.0f, attiny.maxRunOk(), false);
        attiny.tick(10, cmd);
        TEST_ASSERT_TRUE_MESSAGE(attiny.maxRunOk(), "Cup Rinse must never trip 6.50 s ATtiny202!");
        if (cmd.action == MotorAction::ForwardPwm) fwd_ms += 10;
        if (cmd.action == MotorAction::Reverse) rev_ms += 10;
        t += 10;
    }

    TEST_ASSERT_UINT32_WITHIN(20, kRinseMaxMs, fwd_ms);
    TEST_ASSERT_UINT32_WITHIN(20, kRinseAirClearMs, rev_ms);
    TEST_ASSERT_EQUAL_UINT32(1, lc.rinseCount(PumpChannel::A));

    // Immediately run Cup Rinse on Channel B: independent ATtiny202 timer passes cleanly!
    TEST_ASSERT_EQUAL(RinseStartResult::Started,
                      lc.startCupRinse(PumpChannel::B, true, t, true));
    while (lc.maintenanceActive()) {
        const PumpCommand cmd = lc.tick(t, 0, true, true, 23.0f, attiny.maxRunOk(), false);
        attiny.tick(10, cmd);
        TEST_ASSERT_TRUE(attiny.maxRunOk());
        t += 10;
    }
    TEST_ASSERT_EQUAL_UINT32(1, lc.rinseCount(PumpChannel::B));
}

void test_diet_mtn_dew_14d_amber_and_21d_swap_alerts() {
    BottleLifecycle lc;
    lc.installBottle(PumpChannel::A, FlavorKind::DietMountainDew, kDefaultBottleMl);
    uint32_t t = 0;
    lc.tick(t, 0, true, true, 23.0f, true, false);

    // Day 13: Fresh.
    lc.tick(t + 10, 13ULL * kSecondsPerDay, true, true, 23.0f, true, false);
    TEST_ASSERT_EQUAL(FreshnessAlert::Fresh, lc.bottle(PumpChannel::A).alert);

    // Day 14: Amber nudge.
    lc.tick(t + 20, 1ULL * kSecondsPerDay, true, true, 23.0f, true, false);
    TEST_ASSERT_EQUAL(FreshnessAlert::AmberNudge, lc.bottle(PumpChannel::A).alert);

    // Day 21: Swap recommended (honest disclosure, zero lockout).
    lc.tick(t + 30, 7ULL * kSecondsPerDay, true, true, 23.0f, true, false);
    TEST_ASSERT_EQUAL(FreshnessAlert::SwapRecommended, lc.bottle(PumpChannel::A).alert);
}

void test_pepsi_zero_arrhenius_23c_vs_28c_degradation() {
    // At 23.0 C reference: Arrhenius factor == 1.000 -> 21 d amber, 35 d swap.
    TEST_ASSERT_FLOAT_WITHIN(0.005f, 1.0f, static_cast<float>(pepsiZeroArrheniusFactor(23.0f)));
    // At 28.0 C warm kitchen: Arrhenius factor ~ 1.656x faster aspartame hydrolysis!
    const double k28 = pepsiZeroArrheniusFactor(28.0f);
    TEST_ASSERT_TRUE(k28 > 1.55 && k28 < 1.75);

    BottleLifecycle lc_23;
    BottleLifecycle lc_28;
    lc_23.installBottle(PumpChannel::B, FlavorKind::PepsiZeroSugar, kDefaultBottleMl);
    lc_28.installBottle(PumpChannel::B, FlavorKind::PepsiZeroSugar, kDefaultBottleMl);
    lc_23.tick(0, 0, true, true, 23.0f, true, false);
    lc_28.tick(0, 0, true, true, 28.0f, true, false);

    // After 14 calendar days: 23 C is still Fresh, while 28 C already crossed 21 equiv-days!
    lc_23.tick(100, 14ULL * kSecondsPerDay, true, true, 23.0f, true, false);
    lc_28.tick(100, 14ULL * kSecondsPerDay, true, true, 28.0f, true, false);
    TEST_ASSERT_EQUAL(FreshnessAlert::Fresh, lc_23.bottle(PumpChannel::B).alert);
    TEST_ASSERT_EQUAL(FreshnessAlert::AmberNudge, lc_28.bottle(PumpChannel::B).alert);

    // After 22 calendar days: 23 C hits AmberNudge (22 >= 21), while 28 C already hits Swap (>35 equiv-d)!
    lc_23.tick(200, 8ULL * kSecondsPerDay, true, true, 23.0f, true, false);
    lc_28.tick(200, 8ULL * kSecondsPerDay, true, true, 28.0f, true, false);
    TEST_ASSERT_EQUAL(FreshnessAlert::AmberNudge, lc_23.bottle(PumpChannel::B).alert);
    TEST_ASSERT_EQUAL(FreshnessAlert::SwapRecommended, lc_28.bottle(PumpChannel::B).alert);

    // After 35 calendar days at 23 C: hits SwapRecommended.
    lc_23.tick(300, 13ULL * kSecondsPerDay, true, true, 23.0f, true, false);
    TEST_ASSERT_EQUAL(FreshnessAlert::SwapRecommended, lc_23.bottle(PumpChannel::B).alert);
}

void test_diet_pepsi_60d_and_full_sugar_weekly_rinse_and_remaining_ml() {
    BottleLifecycle lc;
    lc.installBottle(PumpChannel::A, FlavorKind::DietPepsi, kDefaultBottleMl);
    lc.installBottle(PumpChannel::B, FlavorKind::FullSugarSyrup, kDefaultBottleMl);
    lc.tick(0, 0, true, true, 23.0f, true, false);

    // Remaining mL tracking: dispense 380 mL from 440 mL -> 60 mL (13.6% <= 15% low warning).
    lc.recordDispense(PumpChannel::A, 380.0f);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 60.0f, lc.bottle(PumpChannel::A).remaining_ml);
    TEST_ASSERT_TRUE(lc.bottle(PumpChannel::A).low_bottle);
    TEST_ASSERT_FALSE(lc.bottle(PumpChannel::A).empty_bottle);
    TEST_ASSERT_EQUAL_UINT8(14, lc.remainingPct(PumpChannel::A));

    // Day 7: Full-sugar syrup triggers weekly 6.0 s Cup Rinse reminder; Diet Pepsi still Fresh.
    lc.tick(100, 7ULL * kSecondsPerDay, true, true, 23.0f, true, false);
    TEST_ASSERT_EQUAL(FreshnessAlert::Fresh, lc.bottle(PumpChannel::A).alert);
    TEST_ASSERT_EQUAL(FreshnessAlert::RinseReminder, lc.bottle(PumpChannel::B).alert);
    TEST_ASSERT_TRUE(lc.bottle(PumpChannel::B).rinse_due);

    // Day 60: Diet Pepsi triggers 60-day freshness check.
    lc.tick(200, 53ULL * kSecondsPerDay, true, true, 23.0f, true, false);
    TEST_ASSERT_EQUAL(FreshnessAlert::AmberNudge, lc.bottle(PumpChannel::A).alert);
}

void test_cup_rinse_abort_stops_without_air_clear_and_fridge_slows_arrhenius() {
    BottleLifecycle lc;
    uint32_t t = 1000;
    lc.tick(t, 0, true, true, 23.0f, true, false);
    TEST_ASSERT_EQUAL(RinseStartResult::Started, lc.startCupRinse(PumpChannel::A, true, t, true));
    t += 500;
    TEST_ASSERT_EQUAL(MotorAction::ForwardPwm, lc.tick(t, 0, true, true, 23.0f, true, false).action);

    // Explicit user Stop aborts rinse -> 15 ms brake -> Idle (no 2.0 s air-clear).
    lc.abortCupRinse(t);
    TEST_ASSERT_EQUAL(MotorAction::Brake, lc.tick(t + 5, 0, true, true, 23.0f, true, false).action);
    TEST_ASSERT_EQUAL(MotorAction::Coast, lc.tick(t + kBrakeMs, 0, true, true, 23.0f, true, false).action);
    TEST_ASSERT_FALSE(lc.maintenanceActive());
    TEST_ASSERT_EQUAL_UINT32(0, lc.rinseCount(PumpChannel::A));

    // 4 C refrigerator stash slows Pepsi Zero Sugar hydrolysis by ~8x vs 23 C.
    const double k4 = pepsiZeroArrheniusFactor(4.0f);
    TEST_ASSERT_TRUE(k4 > 0.08 && k4 < 0.18);
}

void test_cup_rinse_door_open_during_settle_pause_aborts_cleanly() {
    BottleLifecycle lc;
    uint32_t t = 1000;
    lc.tick(t, 0, true, true, 23.0f, true, false);
    TEST_ASSERT_EQUAL(RinseStartResult::Started, lc.startCupRinse(PumpChannel::A, true, t, true));

    // Advance past 6.0 s forward rinse + 15 ms brake into CupRinseSettlePause.
    t += kRinseMaxMs;
    lc.tick(t, 0, true, true, 23.0f, true, false);
    t += kBrakeMs;
    lc.tick(t, 0, true, true, 23.0f, true, false);
    TEST_ASSERT_EQUAL(MaintenanceAction::CupRinseSettlePause, lc.activeMaintenance());

    // User opens Bay A door mid-pause -> aborts rinse and runs only DoorAirClear (1.5 s), never CupRinseAirClear!
    t += 500;
    const PumpCommand cmd = lc.tick(t, 0, false, true, 23.0f, true, false);
    TEST_ASSERT_EQUAL(MaintenanceAction::DoorAirClear, lc.activeMaintenance());
    TEST_ASSERT_EQUAL(MotorAction::Reverse, cmd.action);

    for (uint32_t ms = 10; ms <= kAirClearReverseMs + 50; ms += 10) {
        t += 10;
        lc.tick(t, 0, false, true, 23.0f, true, false);
    }
    TEST_ASSERT_FALSE(lc.maintenanceActive());
    TEST_ASSERT_EQUAL_UINT32(0, lc.rinseCount(PumpChannel::A));
    TEST_ASSERT_EQUAL_UINT32(1, lc.airClearCount(PumpChannel::A));
}

}  // namespace

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_door_open_1500ms_air_clear_and_close_900ms_reprime);
    RUN_TEST(test_48h_stagnant_idle_triggers_automatic_air_clear);
    RUN_TEST(test_ble_gated_6s_cup_rinse_clears_attiny202_and_blocks_remote);
    RUN_TEST(test_diet_mtn_dew_14d_amber_and_21d_swap_alerts);
    RUN_TEST(test_pepsi_zero_arrhenius_23c_vs_28c_degradation);
    RUN_TEST(test_diet_pepsi_60d_and_full_sugar_weekly_rinse_and_remaining_ml);
    RUN_TEST(test_cup_rinse_abort_stops_without_air_clear_and_fridge_slows_arrhenius);
    RUN_TEST(test_cup_rinse_door_open_during_settle_pause_aborts_cleanly);
    return UNITY_END();
}
