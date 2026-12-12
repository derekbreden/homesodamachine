#include <unity.h>

#include "bottle_lifecycle.h"
#include "companion_config.h"
#include "dosing_controller.h"
#include "safety_interlocks.h"
#include "wire_protocol.h"

using namespace companion_policy;

void setUp() {}
void tearDown() {}

// 30-Day Kitchen Soak Test (test_kitchen_month).
// Simulates a complete 30-day household month (180+ pours across Modes A, B-Basic,
// B-Magic, C, D, and Plain Water bypasses) together with bottle swaps, 48-hour
// weekend idle, BLE Cup Rinses, V12 power glitches & reboots, Wi-Fi outages,
// physical privacy shutter toggles, wet pogo short fault & recovery, all 6
// negative traps, and wire CRC traffic — asserting ZERO unintended pours and
// ZERO ATtiny202 hardware ceiling trips on every step.
namespace {

struct KitchenRig {
    DosingController      dosing;
    BottleLifecycle       bottles;
    SafetyInterlocks      safety;
    AttinySupervisorModel attiny;
    SettingAuthority      settings;

    uint32_t now_ms           = 1000;
    uint32_t boot_epoch       = 1;
    bool     door_a_closed    = true;
    bool     door_b_closed    = true;
    bool     shutter_closed   = false;
    bool     wifi_online      = true;
    bool     tray_docked      = false;
    bool     pogo_fault_n     = true;
    uint16_t v12_adc_mv       = 1091;
    float    bay_temp_c       = 23.0f;

    uint32_t intended_pours   = 0;
    uint32_t unintended_pours = 0;
    uint32_t bottle_swaps     = 0;
    uint32_t trap_checks      = 0;
    uint32_t power_glitches   = 0;
    uint32_t wifi_outages     = 0;
    uint32_t shutter_toggles  = 0;
    uint32_t pogo_faults_seen = 0;

    void init() {
        dosing.reset();
        bottles.reset();
        safety.reset();
        attiny.reset();
        settings.loadDefaults();
        settings.begin(boot_epoch);
        bottles.installBottle(PumpChannel::A, FlavorKind::DietMountainDew, kDefaultBottleMl);
        bottles.installBottle(PumpChannel::B, FlavorKind::PepsiZeroSugar, kDefaultBottleMl);
    }

    PumpCommand step(uint32_t dt_ms, uint64_t wall_dt_sec, const DosingInputs &d_in_override,
                     bool expect_zero_dispense) {
        now_ms += dt_ms;

        SafetyInputs s_in;
        s_in.shutter_closed     = shutter_closed;
        s_in.cloud_paused       = false;
        s_in.tray_hall_detected = tray_docked;
        s_in.pogo_fault_n       = pogo_fault_n;
        s_in.hw_safety_fb       = attiny.maxRunOk();
        s_in.v12_adc_mv         = v12_adc_mv;

        const SafetyOutputs s_out =
            safety.tick(now_ms, s_in, channelToPump(dosing.activeChannel()));

        const PumpCommand maint_cmd = bottles.tick(
            now_ms, wall_dt_sec, door_a_closed, door_b_closed, bay_temp_c, s_out.hw_safety_ok,
            s_out.v12_fault);

        DosingInputs d_in       = d_in_override;
        d_in.bottle_a_ok        = door_a_closed;
        d_in.bottle_b_ok        = door_b_closed;
        d_in.shutter_closed     = shutter_closed;
        d_in.hw_safety_ok       = s_out.hw_safety_ok;
        d_in.v12_fault          = s_out.v12_fault;
        d_in.maintenance_active = bottles.maintenanceActive();
        d_in.tray_attached      = s_out.pogo_rail_active;
        d_in.scale_valid        = s_out.pogo_rail_active;
        d_in.vision_online      = wifi_online && s_out.cm4_rail_active;

        const float before_a = dosing.totalDispensedMl(PumpChannel::A);
        const float before_b = dosing.totalDispensedMl(PumpChannel::B);
        const PumpCommand dose_cmd = dosing.tick(now_ms, d_in);
        const float da = dosing.totalDispensedMl(PumpChannel::A) - before_a;
        const float db = dosing.totalDispensedMl(PumpChannel::B) - before_b;

        if (da > 0.0f) bottles.recordDispense(PumpChannel::A, da);
        if (db > 0.0f) bottles.recordDispense(PumpChannel::B, db);

        if (expect_zero_dispense && (da > 0.0f || db > 0.0f)) {
            unintended_pours++;
        }

        const PumpCommand winner = bottles.maintenanceActive() ? maint_cmd : dose_cmd;
        attiny.tick(dt_ms, winner);

        // Invariant on EVERY single tick of the 30-day month:
        TEST_ASSERT_TRUE_MESSAGE(attiny.maxRunOk(), "ATtiny202 6.50 s ceiling tripped!");
        TEST_ASSERT_TRUE_MESSAGE(dosing.currentPourMl() <= kSoftMaxDoseMl + 0.05f,
                                 "Firmware 65.0 mL soft cap exceeded!");
        return winner;
    }

    void settleIdle(uint32_t ms = 3500) {
        DosingInputs empty;
        empty.magic_subscribed = true;
        for (uint32_t e = 0; e < ms; e += 10) {
            step(10, 0, empty, true);
        }
    }

    void swapBottleIfLow(PumpChannel ch) {
        if (bottles.bottle(ch).remaining_ml > 55.0f) return;
        const FlavorKind fk = bottles.bottle(ch).flavor;

        if (ch == PumpChannel::A) door_a_closed = false;
        if (ch == PumpChannel::B) door_b_closed = false;

        // Door open runs 1.5 s reverse air-clear.
        DosingInputs empty;
        for (uint32_t e = 0; e <= kAirClearReverseMs + 50; e += 10) {
            step(10, 0, empty, true);
        }
        TEST_ASSERT_TRUE(bottles.bottle(ch).line_air_cleared);

        // Drop fresh bottle and close door -> 0.9 s re-prime.
        bottles.installBottle(ch, fk, kDefaultBottleMl);
        if (ch == PumpChannel::A) door_a_closed = true;
        if (ch == PumpChannel::B) door_b_closed = true;
        for (uint32_t e = 0; e <= kReprimeForwardMs + 50; e += 10) {
            step(10, 0, empty, true);
        }
        TEST_ASSERT_FALSE(bottles.bottle(ch).line_air_cleared);
        settleIdle(3200);
        bottle_swaps++;
    }

    void runModeAPour(ActiveChannel ch, uint32_t stream_ms, bool foam) {
        tray_docked = false;
        dosing.setActiveChannel(ch);

        // Round-trip the auth lease over wire_protocol to prove end-to-end framing.
        wire::PourAuthFrame tx;
        tx.lease.lease_id            = 100 + intended_pours;
        tx.lease.issued_at_ms        = now_ms;
        tx.lease.ttl_ms              = kAuthTtlMs;
        tx.lease.verdict             = CloudVerdict::AuthorizePour;
        tx.lease.trap                = TrapKind::None;
        tx.lease.is_drinkware_prob   = 0.96f;
        tx.lease.uncertainty_pct     = 7.0f;
        tx.lease.cup_multiplier      = 1.0f;
        tx.lease.tap_flow_ml_per_sec = kDefaultTapFlowMlPerSec;
        tx.lease.hand_holding_vessel = true;
        tx.lease.foam_detected       = foam;
        tx.stream_active             = true;

        uint8_t payload[kWireMaxPayloadBytes];
        uint8_t encoded[wire::kMaxEncodedFrame];
        const uint16_t plen = wire::packPourAuth(tx, payload, sizeof(payload));
        const size_t   wlen = wire::encodeFrame(wire::MsgType::PourAuthLease, 1, payload, plen,
                                                encoded, sizeof(encoded));
        wire::FrameDecoder dec;
        wire::DecodedFrame df;
        bool decoded = false;
        for (size_t i = 0; i < wlen; ++i) decoded |= dec.feed(encoded[i], df);
        TEST_ASSERT_TRUE(decoded);
        wire::PourAuthFrame rx;
        TEST_ASSERT_TRUE(wire::unpackPourAuth(df.payload, df.payload_len, rx));

        DosingInputs in;
        in.magic_subscribed = true;
        in.stream_active    = rx.stream_active;
        in.cloud_auth       = rx.lease;
        in.tof_foam_rise    = foam;
        in.live_color_dark  = foam;

        const float before = dosing.totalDispensedMl(channelToPump(ch));
        for (uint32_t e = 0; e < stream_ms; e += 10) {
            if (e % 500 == 0) in.cloud_auth.issued_at_ms = now_ms;
            step(10, 0, in, false);
        }
        in.stream_active = false;
        for (int i = 0; i < 10; ++i) step(10, 0, in, false);
        const float poured = dosing.totalDispensedMl(channelToPump(ch)) - before;
        const float want   = (static_cast<float>(stream_ms) * 0.001f) * kLaminarRateMlPerSec;
        TEST_ASSERT_FLOAT_WITHIN(0.35f, want, poured);
        intended_pours++;
        settleIdle(3200);
    }

    void runModeBPour(ActiveChannel ch, float water_g, bool use_magic) {
        tray_docked = true;
        dosing.setActiveChannel(ch);

        DosingInputs in;
        in.magic_subscribed = use_magic;
        const float tare_g  = 320.0f;
        in.scale_mass_g     = tare_g;
        for (int i = 0; i < 6; ++i) step(kScaleSamplePeriodMs, 0, in, true);

        const float before = dosing.totalDispensedMl(channelToPump(ch));
        float w            = 0.0f;
        const float rate   = water_g / 5.0f;
        for (uint32_t e = 0; e < 5000; e += kScaleSamplePeriodMs) {
            w += rate * (static_cast<float>(kScaleSamplePeriodMs) * 0.001f);
            if (w > water_g) w = water_g;
            in.scale_mass_g =
                tare_g + w + (dosing.totalDispensedMl(channelToPump(ch)) - before) + kImpReserveGrams;
            step(kScaleSamplePeriodMs, 0, in, false);
        }
        for (int i = 0; i < 80; ++i) {
            in.scale_mass_g = tare_g + water_g + (dosing.totalDispensedMl(channelToPump(ch)) - before);
            step(kScaleSamplePeriodMs, 0, in, false);
        }
        // Remove cup cleanly.
        in.scale_mass_g = 0.0f;
        for (int i = 0; i < 4; ++i) step(kScaleSamplePeriodMs, 0, in, true);

        const float poured = dosing.totalDispensedMl(channelToPump(ch)) - before;
        TEST_ASSERT_FLOAT_WITHIN(0.45f, water_g / kRatioWaterToConc, poured);
        intended_pours++;
        settleIdle(3200);
    }

    void runModeCPour(ActiveChannel ch, float water_ml) {
        tray_docked = true;
        dosing.setActiveChannel(ch);

        DosingInputs in;
        in.magic_subscribed              = true;
        in.scale_mass_g                  = 560.0f;
        in.cloud_auth.lease_id           = 500 + intended_pours;
        in.cloud_auth.issued_at_ms       = now_ms;
        in.cloud_auth.ttl_ms             = kAuthTtlMs;
        in.cloud_auth.verdict            = CloudVerdict::AuthorizePour;
        in.cloud_auth.is_drinkware_prob  = 0.96f;
        in.cloud_auth.uncertainty_pct    = 9.0f;
        in.cloud_auth.estimated_water_ml = water_ml;
        in.cloud_auth.cup_multiplier     = 1.0f;
        in.cloud_auth.mode_c_candidate   = true;

        // Seat cup before Mode C auth triggers.
        in.cloud_auth.mode_c_candidate = false;
        for (int i = 0; i < 6; ++i) step(kScaleSamplePeriodMs, 0, in, true);
        in.cloud_auth.mode_c_candidate = true;

        const float before = dosing.totalDispensedMl(channelToPump(ch));
        for (int i = 0; i < 650; ++i) {
            in.cloud_auth.issued_at_ms = now_ms;
            step(10, 0, in, false);
            if (dosing.state() == DosingState::Idle && i > 20) break;
        }
        in.scale_mass_g                = 0.0f;
        in.cloud_auth.mode_c_candidate = false;
        for (int i = 0; i < 4; ++i) step(kScaleSamplePeriodMs, 0, in, true);

        const float poured = dosing.totalDispensedMl(channelToPump(ch)) - before;
        TEST_ASSERT_FLOAT_WITHIN(0.20f, water_ml / kRatioWaterToConc, poured);
        intended_pours++;
        settleIdle(3200);
    }

    void runModeDHoldPour(ActiveChannel ch, uint32_t hold_ms) {
        dosing.setActiveChannel(ch);
        DosingInputs in;
        in.manual_hold     = true;
        const float before = dosing.totalDispensedMl(channelToPump(ch));
        for (uint32_t e = 0; e < hold_ms; e += 10) step(10, 0, in, false);
        in.manual_hold = false;
        for (int i = 0; i < 10; ++i) step(10, 0, in, false);
        const float poured = dosing.totalDispensedMl(channelToPump(ch)) - before;
        TEST_ASSERT_FLOAT_WITHIN(0.15f, (static_cast<float>(hold_ms) * 0.001f) * kLaminarRateMlPerSec,
                                 poured);
        intended_pours++;
        settleIdle(3200);
    }

    void runNegativeTrap(TrapKind trap, bool over_sink) {
        tray_docked = !over_sink;
        dosing.setActiveChannel(ActiveChannel::FlavorA);

        DosingInputs in;
        in.magic_subscribed             = true;
        in.stream_active                = over_sink && (trap != TrapKind::EmptySinkOrStaticGlass);
        in.scale_mass_g                 = over_sink ? 0.0f : 320.0f;
        in.cloud_auth.lease_id          = 900 + trap_checks;
        in.cloud_auth.issued_at_ms      = now_ms;
        in.cloud_auth.ttl_ms            = kAuthTtlMs;
        in.cloud_auth.trap              = trap;
        in.cloud_auth.verdict           = (trap == TrapKind::PitcherOrAlreadyFlavored)
                                              ? CloudVerdict::VetoAlreadyFlavored
                                              : CloudVerdict::VetoNonDrinkware;
        in.cloud_auth.bare_hand_only    = (trap == TrapKind::BareHandOnly);
        in.cloud_auth.already_flavored  = (trap == TrapKind::PitcherOrAlreadyFlavored);
        in.cloud_auth.mode_c_candidate  = !in.stream_active;
        in.cloud_auth.estimated_water_ml = 220.0f;

        for (int i = 0; i < 30; ++i) {
            in.cloud_auth.issued_at_ms = now_ms;
            step(10, 0, in, true);  // MUST dispense 0.00 mL!
        }
        trap_checks++;
    }
};

void test_30_day_kitchen_soak_180_pours_and_fault_recovery() {
    KitchenRig rig;
    rig.init();

    const SettingSnapshot pre_reboot_snap = rig.settings.snapshot(SettingKey::MixRatioA);

    for (uint32_t day = 1; day <= 30; ++day) {
        // Vary kitchen bay temperature naturally between 22 C and 26 C.
        rig.bay_temp_c = (day % 5 == 0) ? 26.0f : 23.0f;

        // Days 13-14: Weekend travel (48 h idle) -> automatic stagnant-line air-clear!
        if (day == 13 || day == 14) {
            DosingInputs idle;
            rig.step(10, kSecondsPerDay, idle, true);
            if (day == 14) {
                for (uint32_t e = 0; e < kAirClearReverseMs + 100; e += 10) {
                    rig.step(10, 0, idle, true);
                }
                for (uint32_t e = 0; e < kAirClearReverseMs + 100; e += 10) {
                    rig.step(10, 0, idle, true);
                }
                TEST_ASSERT_TRUE(rig.bottles.bottle(PumpChannel::A).line_air_cleared);
                TEST_ASSERT_TRUE(rig.bottles.bottle(PumpChannel::B).line_air_cleared);
                rig.settleIdle(3200);
            }
            continue;
        }

        // Inject real-world household adversities on scheduled days:
        // Day 6: Wi-Fi outage -> FREE offline Mode B-Basic & Mode D keep pouring!
        if (day == 6) {
            rig.wifi_online = false;
            rig.wifi_outages++;
            rig.runModeBPour(ActiveChannel::FlavorA, 240.0f, false);
            rig.runModeDHoldPour(ActiveChannel::FlavorB, 3000);
            rig.wifi_online = true;
        }

        // Day 10: Physical privacy shutter closed -> 5V_CM4 = 0 V, AI blocked, Mode D works!
        if (day == 10) {
            rig.shutter_closed = true;
            rig.shutter_toggles++;
            DosingInputs ai_try;
            ai_try.magic_subscribed             = true;
            ai_try.stream_active                = true;
            ai_try.cloud_auth.lease_id          = 777;
            ai_try.cloud_auth.issued_at_ms      = rig.now_ms;
            ai_try.cloud_auth.ttl_ms            = kAuthTtlMs;
            ai_try.cloud_auth.verdict           = CloudVerdict::AuthorizePour;
            ai_try.cloud_auth.is_drinkware_prob = 0.99f;
            for (int i = 0; i < 20; ++i) rig.step(10, 0, ai_try, true);
            rig.runModeDHoldPour(ActiveChannel::FlavorA, 2500);
            rig.shutter_closed = false;
        }

        // Day 17: Wet pogo short fault -> 0.000 V dead-rail cutoff -> dry recovery!
        if (day == 17) {
            rig.tray_docked  = true;
            rig.pogo_fault_n = false;
            DosingInputs idle;
            rig.step(10, 0, idle, true);
            TEST_ASSERT_EQUAL(PogoState::FaultCooldown, rig.safety.pogoState());
            rig.pogo_faults_seen++;
            rig.pogo_fault_n = true;
            for (uint32_t e = 0; e <= kPogoShortRetryDelayMs + 50; e += 10) {
                rig.step(10, 0, idle, true);
            }
            TEST_ASSERT_EQUAL(PogoState::Powered, rig.safety.pogoState());
        }

        // Day 21: Power brownout + controller reboot advancing durable boot epoch!
        if (day == 21) {
            rig.v12_adc_mv = 880;  // 9.68 V brownout
            DosingInputs active_hold;
            active_hold.manual_hold = true;
            rig.step(10, 0, active_hold, true);  // MUST NOT dispense during brownout!
            rig.v12_adc_mv = 1091;
            rig.boot_epoch++;
            rig.settings.begin(rig.boot_epoch);
            rig.power_glitches++;
            // Stale pre-reboot SET_IF from phone MUST Conflict!
            const uint8_t r16 = 16;
            const SettingSnapshot res =
                rig.settings.setIf(SettingKey::MixRatioA, pre_reboot_snap.revision, &r16, 1);
            TEST_ASSERT_EQUAL(SettingResult::Conflict, res.result);
            rig.step(10, 0, DosingInputs(), true);
        }

        // Day 24: BLE-proximity-gated 6.0 s Cup Rinse on Channel A.
        if (day == 24) {
            TEST_ASSERT_EQUAL(RinseStartResult::BleProximityRequired,
                              rig.bottles.startCupRinse(PumpChannel::A, false, rig.now_ms, true));
            TEST_ASSERT_EQUAL(RinseStartResult::Started,
                              rig.bottles.startCupRinse(PumpChannel::A, true, rig.now_ms, true));
            DosingInputs idle;
            while (rig.bottles.maintenanceActive()) {
                rig.step(10, 0, idle, true);
            }
            rig.settleIdle(3200);
        }

        // Daily household cadence (~7 pours/day across 28 active days = 190+ pours > 180!).
        rig.swapBottleIfLow(PumpChannel::A);
        rig.swapBottleIfLow(PumpChannel::B);

        // 1. Morning Plain Water bypass (0.00 mL guaranteed even with active tap stream).
        rig.dosing.setActiveChannel(ActiveChannel::PlainWater);
        {
            DosingInputs pw;
            pw.magic_subscribed             = true;
            pw.stream_active                = true;
            pw.cloud_auth.lease_id          = 300 + day;
            pw.cloud_auth.issued_at_ms      = rig.now_ms;
            pw.cloud_auth.ttl_ms            = kAuthTtlMs;
            pw.cloud_auth.verdict           = CloudVerdict::AuthorizePour;
            pw.cloud_auth.is_drinkware_prob = 0.99f;
            for (int i = 0; i < 40; ++i) rig.step(10, 0, pw, true);
        }

        // 2. Mode A Diet Mtn Dew (Channel A, 4.5 s).
        rig.runModeAPour(ActiveChannel::FlavorA, 4500, false);

        // 3. Mode A Diet Cola w/ 50 mm foam (Channel B, 4.0 s).
        rig.runModeAPour(ActiveChannel::FlavorB, 4000, true);

        // 4. Mode B-Basic free offline scale pour (Channel A, 220 g).
        rig.runModeBPour(ActiveChannel::FlavorA, 220.0f, false);

        // 5. Mode B-Magic vision+scale pour (Channel B, 260 g).
        rig.runModeBPour(ActiveChannel::FlavorB, 260.0f, true);

        // 6. Mode C pre-filled glass on tray (Channel A, 210 mL).
        rig.runModeCPour(ActiveChannel::FlavorA, 210.0f);

        // 7. Mode D offline manual hold (Channel B, 2.5 s) + Mode A top-off on odd days.
        rig.runModeDHoldPour(ActiveChannel::FlavorB, 2500);
        if (day % 2 == 1) {
            rig.runModeAPour(ActiveChannel::FlavorA, 1500, false);
        }

        // Inject one negative trap every 4 days cycling through all 6 traps!
        if (day % 4 == 0) {
            const TrapKind trap = static_cast<TrapKind>(((day / 4 - 1) % 6) + 1);
            const bool over_sink =
                (trap == TrapKind::BareHandOnly || trap == TrapKind::DishOrPot ||
                 trap == TrapKind::EmptySinkOrStaticGlass);
            rig.runNegativeTrap(trap, over_sink);
        }

        // Advance remaining wall clock to next day (24 h).
        rig.step(10, kSecondsPerDay, DosingInputs(), true);
    }

    // ── Final 30-Day Month Invariants ─────────────────────────────────────
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(0, rig.unintended_pours,
                                     "ZERO unintended pours allowed across 30-day soak!");
    TEST_ASSERT_TRUE_MESSAGE(rig.intended_pours >= 180, "Expected >= 180 real pours in 30-day soak");
    TEST_ASSERT_TRUE(rig.bottle_swaps >= 2);
    TEST_ASSERT_TRUE(rig.trap_checks >= 6);
    TEST_ASSERT_EQUAL_UINT32(1, rig.power_glitches);
    TEST_ASSERT_EQUAL_UINT32(1, rig.wifi_outages);
    TEST_ASSERT_EQUAL_UINT32(1, rig.shutter_toggles);
    TEST_ASSERT_EQUAL_UINT32(1, rig.pogo_faults_seen);
    TEST_ASSERT_EQUAL_UINT32(1, rig.bottles.rinseCount(PumpChannel::A));
    TEST_ASSERT_TRUE(rig.attiny.maxRunOk());
}

}  // namespace

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_30_day_kitchen_soak_180_pours_and_fault_recovery);
    return UNITY_END();
}
