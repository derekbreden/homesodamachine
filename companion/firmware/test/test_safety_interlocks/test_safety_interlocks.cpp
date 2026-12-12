#include <unity.h>

#include "safety_interlocks.h"
#include "../../src/pins.h"

using namespace companion_policy;

void setUp() {}
void tearDown() {}

namespace {

void test_pin_map_matches_architecture_and_forbids_psram_and_strapping() {
    // Verify key §4.4 assignments and compile-time forbidden pin rules.
    TEST_ASSERT_EQUAL_INT(1, companion_pins::kV12DivAdc);
    TEST_ASSERT_EQUAL_INT(2, companion_pins::kPogoFaultN);
    TEST_ASSERT_EQUAL_INT(11, companion_pins::kWdtHeartbeat);
    TEST_ASSERT_EQUAL_INT(12, companion_pins::kHwSafetyFb);
    TEST_ASSERT_EQUAL_INT(18, companion_pins::kCm4PwrEn);
    TEST_ASSERT_EQUAL_INT(21, companion_pins::kManualBtnN);
    TEST_ASSERT_EQUAL_INT(42, companion_pins::kPogoPwrEn);
    TEST_ASSERT_EQUAL_INT(43, companion_pins::kShutterStat);
    TEST_ASSERT_EQUAL_INT(44, companion_pins::kBottleBOk);
    for (int g = 33; g <= 37; ++g) {
        TEST_ASSERT_FALSE(companion_pins::isMainboardPinAllowed(g));
    }
    TEST_ASSERT_FALSE(companion_pins::isMainboardPinAllowed(45));
    TEST_ASSERT_FALSE(companion_pins::isMainboardPinAllowed(46));
}

void test_shutter_stat_kills_5v_cm4_cleanly() {
    SafetyInterlocks s;
    SafetyInputs in;
    in.shutter_closed = false;
    SafetyOutputs out = s.tick(100, in);
    TEST_ASSERT_TRUE(out.cm4_pwr_en);
    TEST_ASSERT_TRUE(out.cm4_rail_active);

    // Physical privacy shutter closed -> CM4_PWR_EN LOW, 5V_CM4 = 0.0 V.
    in.shutter_closed = true;
    out               = s.tick(110, in);
    TEST_ASSERT_FALSE(out.cm4_pwr_en);
    TEST_ASSERT_FALSE(out.cm4_rail_active);

    // Shutter reopened -> 5V_CM4 restored; Cloud Pause cuts CM4 cleanly too.
    in.shutter_closed = false;
    in.cloud_paused   = true;
    out               = s.tick(120, in);
    TEST_ASSERT_FALSE(out.cm4_pwr_en);
    TEST_ASSERT_FALSE(out.cm4_rail_active);
}

void test_hall_gated_dead_rail_pogo_short_fault_and_recovery() {
    SafetyInterlocks s;
    SafetyInputs in;

    // 1. Detached tray -> strictly 0.000 V dead-rail.
    in.tray_hall_detected = false;
    in.pogo_fault_n       = true;
    SafetyOutputs out     = s.tick(100, in);
    TEST_ASSERT_EQUAL(PogoState::Detached, out.pogo_state);
    TEST_ASSERT_FALSE(out.pogo_pwr_en);
    TEST_ASSERT_FALSE(out.pogo_rail_active);

    // 2. Tray docked -> 3V3_POGO powers up cleanly.
    in.tray_hall_detected = true;
    out                   = s.tick(200, in);
    TEST_ASSERT_EQUAL(PogoState::Powered, out.pogo_state);
    TEST_ASSERT_TRUE(out.pogo_pwr_en);
    TEST_ASSERT_TRUE(out.pogo_rail_active);

    // 3. Wet splash shorts pogo -> TPS2553 /FAULT pulls LOW -> immediate 0.000 V cutoff!
    in.pogo_fault_n = false;
    out             = s.tick(210, in);
    TEST_ASSERT_EQUAL(PogoState::FaultCooldown, out.pogo_state);
    TEST_ASSERT_FALSE(out.pogo_pwr_en);
    TEST_ASSERT_FALSE(out.pogo_rail_active);
    TEST_ASSERT_EQUAL_UINT32(1, s.pogoFaultCount());

    // 4. Short clears during cooldown; stays 0.000 V until full 2,000 ms cooldown elapses.
    in.pogo_fault_n = true;
    out             = s.tick(2209, in);
    TEST_ASSERT_EQUAL(PogoState::FaultCooldown, out.pogo_state);
    TEST_ASSERT_FALSE(out.pogo_pwr_en);

    // 5. After 2,000 ms cooldown with dry pads -> recovers cleanly to Powered!
    out = s.tick(2210, in);
    TEST_ASSERT_EQUAL(PogoState::Powered, out.pogo_state);
    TEST_ASSERT_TRUE(out.pogo_rail_active);

    // 6. Persistent short across 3 strikes -> FaultLatched until tray is detached & dried!
    in.pogo_fault_n = false;
    s.tick(2220, in);  // strike 2 -> cooldown
    in.pogo_fault_n = true;
    s.tick(4300, in);  // recovers
    in.pogo_fault_n = false;
    out             = s.tick(4310, in);  // strike 3 -> FaultLatched
    TEST_ASSERT_EQUAL(PogoState::FaultLatched, out.pogo_state);
    TEST_ASSERT_FALSE(out.pogo_pwr_en);

    in.pogo_fault_n = true;
    out             = s.tick(10000, in);  // stays latched while seated!
    TEST_ASSERT_EQUAL(PogoState::FaultLatched, out.pogo_state);

    // Detaching and wiping tray clears latch; re-docking restores clean power.
    in.tray_hall_detected = false;
    out                   = s.tick(10100, in);
    TEST_ASSERT_EQUAL(PogoState::Detached, out.pogo_state);
    in.tray_hall_detected = true;
    out                   = s.tick(10200, in);
    TEST_ASSERT_EQUAL(PogoState::Powered, out.pogo_state);
    TEST_ASSERT_TRUE(out.pogo_rail_active);
}

void test_wdt_heartbeat_10hz_square_wave_across_wraparound() {
    SafetyInterlocks s;
    uint32_t t       = 0xFFFFFF00u;
    bool     prev    = s.serviceHeartbeat(t);
    uint32_t toggles = 0;

    // 1,000 ms at 10 ms ticks -> 10 Hz square wave toggles every 50 ms = 20 edges/sec.
    for (int i = 0; i < 100; ++i) {
        t += 10;
        const bool cur = s.serviceHeartbeat(t);
        if (cur != prev) {
            toggles++;
            prev = cur;
        }
    }
    TEST_ASSERT_EQUAL_UINT32(20, toggles);
}

void test_hw_safety_fb_latch_logging_and_v12_hysteresis() {
    SafetyInterlocks s;
    SafetyInputs in;
    in.v12_adc_mv   = 1091;  // 12,001 mV nominal
    in.hw_safety_fb = true;
    SafetyOutputs out = s.tick(100, in);
    TEST_ASSERT_FALSE(out.v12_fault);
    TEST_ASSERT_EQUAL_UINT16(12001, out.v12_mv);

    // Drop below 10.2 V brownout (900 mV ADC -> 9,900 mV).
    in.v12_adc_mv = 900;
    out           = s.tick(110, in, PumpChannel::A);
    TEST_ASSERT_TRUE(out.v12_fault);
    TEST_ASSERT_EQUAL(V12State::Brownout, out.v12_state);

    // 10.5 V (955 mV ADC) is inside hysteresis band -> stays in Brownout.
    in.v12_adc_mv = 955;
    out           = s.tick(120, in);
    TEST_ASSERT_TRUE(out.v12_fault);

    // 11.0 V (1000 mV ADC) recovers cleanly to Nominal.
    in.v12_adc_mv = 1000;
    out           = s.tick(130, in);
    TEST_ASSERT_FALSE(out.v12_fault);
    TEST_ASSERT_EQUAL(V12State::Nominal, out.v12_state);

    // Surge > 14.2 V (1310 mV ADC -> 14,410 mV) trips Overvoltage.
    in.v12_adc_mv = 1310;
    out           = s.tick(140, in);
    TEST_ASSERT_TRUE(out.v12_fault);
    TEST_ASSERT_EQUAL(V12State::Overvoltage, out.v12_state);

    // HW_SAFETY_FB drops LOW -> logged persistently in fault ring buffer.
    in.hw_safety_fb = false;
    out             = s.tick(150, in, PumpChannel::B);
    TEST_ASSERT_FALSE(out.hw_safety_ok);
    TEST_ASSERT_EQUAL_UINT32(1, s.hwSafetyDropCount());
    TEST_ASSERT_EQUAL_UINT8(3, s.faultLogCount());
    TEST_ASSERT_EQUAL(HwFaultKind::SafetyFbDropped, s.faultLogEntry(0).kind);
    TEST_ASSERT_EQUAL(PumpChannel::B, s.faultLogEntry(0).channel);
    TEST_ASSERT_EQUAL(HwFaultKind::V12Overvoltage, s.faultLogEntry(1).kind);
    TEST_ASSERT_EQUAL(HwFaultKind::V12Brownout, s.faultLogEntry(2).kind);
}

void test_attiny202_6500ms_ceiling_and_independent_3000ms_reset() {
    AttinySupervisorModel attiny;
    PumpCommand cmd;
    cmd.channel  = PumpChannel::A;
    cmd.action   = MotorAction::ForwardPwm;
    cmd.duty_pct = 100.0f;

    // 6.00 s ON -> passes cleanly (< 6.50 s ceiling).
    for (int i = 0; i < 600; ++i) attiny.tick(10, cmd);
    TEST_ASSERT_TRUE(attiny.maxRunOk());
    TEST_ASSERT_EQUAL_UINT32(6000, attiny.onTimeMs(PumpChannel::A));

    // 3.00 s continuous OFF -> resets Channel A accumulator to 0 ms.
    PumpCommand coast;
    for (int i = 0; i < 300; ++i) attiny.tick(10, coast);
    TEST_ASSERT_EQUAL_UINT32(0, attiny.onTimeMs(PumpChannel::A));

    // Stuck-HIGH fault on Channel B -> trips at exactly 6,500 ms!
    cmd.channel = PumpChannel::B;
    for (int i = 0; i < 649; ++i) attiny.tick(10, cmd);
    TEST_ASSERT_TRUE(attiny.maxRunOk());
    attiny.tick(10, cmd);
    TEST_ASSERT_FALSE(attiny.maxRunOk());
    TEST_ASSERT_TRUE(attiny.tripped());
}

void test_setting_revision_set_if_conflicts_equal_bytes_and_boot_epoch() {
    SettingAuthority auth;
    auth.begin(1);
    TEST_ASSERT_TRUE(auth.ready());

    // Read baseline snapshot for MixRatioA.
    const SettingSnapshot base = auth.snapshot(SettingKey::MixRatioA);
    TEST_ASSERT_EQUAL_UINT8(20, base.value.bytes[0]);

    // 1. Atomic SET_IF with matching revision succeeds and advances revision.
    const uint8_t r18 = 18;
    const SettingSnapshot s1 = auth.setIf(SettingKey::MixRatioA, base.revision, &r18, 1);
    TEST_ASSERT_EQUAL(SettingResult::Ok, s1.result);
    TEST_ASSERT_EQUAL_UINT8(18, s1.value.bytes[0]);
    TEST_ASSERT_NOT_EQUAL(base.revision, s1.revision);

    // 2. Stale revision returns Conflict + authoritative value without applying.
    const uint8_t r15 = 15;
    const SettingSnapshot conflict = auth.setIf(SettingKey::MixRatioA, base.revision, &r15, 1);
    TEST_ASSERT_EQUAL(SettingResult::Conflict, conflict.result);
    TEST_ASSERT_EQUAL_UINT8(18, conflict.value.bytes[0]);
    TEST_ASSERT_EQUAL_UINT64(s1.revision, conflict.revision);

    // 3. Equal-bytes write STILL advances revision (EXPERIENCE.md rule!).
    const SettingSnapshot eq = auth.setIf(SettingKey::MixRatioA, s1.revision, &r18, 1);
    TEST_ASSERT_EQUAL(SettingResult::Ok, eq.result);
    TEST_ASSERT_NOT_EQUAL(s1.revision, eq.revision);

    // 4. Out-of-range value rejected without advancing revision.
    const uint8_t bad = 99;
    const SettingSnapshot oor = auth.setIf(SettingKey::MixRatioA, eq.revision, &bad, 1);
    TEST_ASSERT_EQUAL(SettingResult::OutOfRange, oor.result);
    TEST_ASSERT_EQUAL_UINT64(eq.revision, oor.revision);

    // 5. Local physical button mutation invalidates phone's cached revision.
    const SettingSnapshot ch_base = auth.snapshot(SettingKey::ActiveChannel);
    const uint8_t plain           = static_cast<uint8_t>(ActiveChannel::PlainWater);
    auth.setLocal(SettingKey::ActiveChannel, &plain, 1);
    const uint8_t flav_b = static_cast<uint8_t>(ActiveChannel::FlavorB);
    const SettingSnapshot stale_ch =
        auth.setIf(SettingKey::ActiveChannel, ch_base.revision, &flav_b, 1);
    TEST_ASSERT_EQUAL(SettingResult::Conflict, stale_ch.result);
    TEST_ASSERT_EQUAL_UINT8(plain, stale_ch.value.bytes[0]);

    // 6. Durable boot epoch prevents pre-reboot revision from ever matching after restart!
    auth.begin(2);
    const SettingSnapshot post_boot_conflict =
        auth.setIf(SettingKey::MixRatioA, eq.revision, &r15, 1);
    TEST_ASSERT_EQUAL(SettingResult::Conflict, post_boot_conflict.result);
}

}  // namespace

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_pin_map_matches_architecture_and_forbids_psram_and_strapping);
    RUN_TEST(test_shutter_stat_kills_5v_cm4_cleanly);
    RUN_TEST(test_hall_gated_dead_rail_pogo_short_fault_and_recovery);
    RUN_TEST(test_wdt_heartbeat_10hz_square_wave_across_wraparound);
    RUN_TEST(test_hw_safety_fb_latch_logging_and_v12_hysteresis);
    RUN_TEST(test_attiny202_6500ms_ceiling_and_independent_3000ms_reset);
    RUN_TEST(test_setting_revision_set_if_conflicts_equal_bytes_and_boot_epoch);
    return UNITY_END();
}
