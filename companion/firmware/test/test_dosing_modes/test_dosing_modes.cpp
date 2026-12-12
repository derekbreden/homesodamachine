#include <math.h>
#include <unity.h>

#include "companion_config.h"
#include "dosing_controller.h"

using namespace companion_policy;

void setUp() {}
void tearDown() {}

namespace {

CloudAuthLease makeGoodAuth(uint32_t issued_ms, bool mode_c = false, float water_ml = 0.0f) {
    CloudAuthLease a;
    a.lease_id            = 42;
    a.issued_at_ms        = issued_ms;
    a.ttl_ms              = kAuthTtlMs;
    a.verdict             = CloudVerdict::AuthorizePour;
    a.trap                = TrapKind::None;
    a.is_drinkware_prob   = 0.97f;
    a.uncertainty_pct     = 8.0f;
    a.estimated_water_ml  = water_ml;
    a.cup_multiplier      = 1.0f;
    a.tap_flow_ml_per_sec = kDefaultTapFlowMlPerSec;
    a.hand_holding_vessel = true;
    a.bare_hand_only      = false;
    a.already_flavored    = false;
    a.foam_detected       = false;
    a.mode_c_candidate    = mode_c;
    return a;
}

void seatCupOnScale(DosingController &ctrl, uint32_t &t, DosingInputs &in, float cup_g) {
    in.tray_attached = true;
    in.scale_valid   = true;
    in.scale_mass_g  = cup_g;
    for (int i = 0; i < 6; ++i) {
        t += kScaleSamplePeriodMs;
        ctrl.tick(t, in);
    }
    TEST_ASSERT_TRUE(ctrl.cupSeated());
}

void test_plain_water_bypass_blocks_every_mode_to_zero_ml() {
    DosingController ctrl;
    ctrl.setActiveChannel(ActiveChannel::PlainWater);

    uint32_t t = 1000;
    DosingInputs in;
    in.magic_subscribed    = true;
    in.vision_online       = true;
    in.stream_active       = true;
    in.manual_hold         = true;
    in.user_screen_confirm = true;
    in.cloud_auth          = makeGoodAuth(t, true, 250.0f);

    // Preset shot request must be refused in Plain Water bypass.
    TEST_ASSERT_FALSE(ctrl.requestManualPresetShot(12.0f));

    // Mode A + Mode D + Mode C all armed simultaneously: must dispense 0.00 mL.
    for (int i = 0; i < 200; ++i) {
        t += 10;
        in.cloud_auth.issued_at_ms = t;
        const PumpCommand cmd = ctrl.tick(t, in);
        TEST_ASSERT_EQUAL(MotorAction::Coast, cmd.action);
        TEST_ASSERT_EQUAL(PumpChannel::None, cmd.channel);
    }

    // Mode B scale water ramp in Plain Water bypass: still strictly 0.00 mL.
    in.stream_active = false;
    in.manual_hold   = false;
    seatCupOnScale(ctrl, t, in, 200.0f);
    for (int i = 0; i < 100; ++i) {
        t += kScaleSamplePeriodMs;
        in.scale_mass_g = 200.0f + static_cast<float>(i) * 3.0f + kImpReserveGrams;
        const PumpCommand cmd = ctrl.tick(t, in);
        TEST_ASSERT_EQUAL(MotorAction::Coast, cmd.action);
    }

    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.0f, ctrl.totalDispensedMl(PumpChannel::A));
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.0f, ctrl.totalDispensedMl(PumpChannel::B));
    TEST_ASSERT_EQUAL_UINT32(0, ctrl.pourCount());
}

void test_mode_a_live_codispense_s11_hand_holding_brake_and_relax() {
    DosingController ctrl;
    ctrl.setActiveChannel(ActiveChannel::FlavorA);

    uint32_t t = 10000;
    DosingInputs in;
    in.magic_subscribed        = true;
    in.vision_online           = true;
    in.tray_attached           = false;
    in.stream_active           = true;
    in.tof_clear_glass_dropout = true;  // soft ToF fusion: clear glass never vetoes
    in.cloud_auth              = makeGoodAuth(t);
    in.cloud_auth.hand_holding_vessel = true;  // S11: hand gripping glass is AUTHORIZED

    // S11: 7.20 s pour at Q_tap = 43.7 mL/s -> 314.6 mL water -> 16.56 mL concentrate.
    PumpCommand first = ctrl.tick(t, in);
    TEST_ASSERT_EQUAL(DosingState::Pouring, ctrl.state());
    TEST_ASSERT_EQUAL(OperatingMode::ModeA_LiveCoDispense, ctrl.activeMode());
    TEST_ASSERT_EQUAL(MotorAction::ForwardPwm, first.action);
    TEST_ASSERT_EQUAL_UINT32(kLaminarPwmFreqHz, first.pwm_freq_hz);
    TEST_ASSERT_FLOAT_WITHIN(0.05f, kLaminarRateMlPerSec, first.flow_ml_per_sec);

    for (uint32_t elapsed = 10; elapsed <= 7200; elapsed += 10) {
        t += 10;
        if (elapsed % 500 == 0) {
            in.cloud_auth.issued_at_ms = t;  // streaming Live API refreshes lease
        }
        const PumpCommand cmd = ctrl.tick(t, in);
        TEST_ASSERT_EQUAL(MotorAction::ForwardPwm, cmd.action);
    }

    // Stream ends -> immediate 15 ms Brake -> 35 ms Reverse relaxation -> Coast.
    in.stream_active = false;
    t += 10;
    PumpCommand stop_cmd = ctrl.tick(t, in);
    TEST_ASSERT_EQUAL(DosingState::Braking, ctrl.state());
    TEST_ASSERT_EQUAL(StopReason::StreamEnded, ctrl.lastStopReason());
    TEST_ASSERT_EQUAL(MotorAction::Brake, stop_cmd.action);

    t += 10;  // 10 ms into 15 ms brake
    TEST_ASSERT_EQUAL(MotorAction::Brake, ctrl.tick(t, in).action);

    t += 5;   // 15 ms elapsed -> transitions into 35 ms reverse pressure-relaxation
    PumpCommand relax_cmd = ctrl.tick(t, in);
    TEST_ASSERT_EQUAL(DosingState::RelaxReverse, ctrl.state());
    TEST_ASSERT_EQUAL(MotorAction::Reverse, relax_cmd.action);

    t += 30;  // 30 ms into 35 ms relax
    TEST_ASSERT_EQUAL(MotorAction::Reverse, ctrl.tick(t, in).action);

    t += 5;   // 35 ms elapsed -> Idle / Coast
    PumpCommand idle_cmd = ctrl.tick(t, in);
    TEST_ASSERT_EQUAL(DosingState::Idle, ctrl.state());
    TEST_ASSERT_EQUAL(MotorAction::Coast, idle_cmd.action);

    // S11 target: 16.56 mL (within <= +/-8%, here < +/-1%).
    TEST_ASSERT_FLOAT_WITHIN(0.20f, 16.56f, ctrl.lastCompletedPourMl());
}

void test_mode_a_s12_diet_cola_foam_head_immunity() {
    DosingController ctrl;
    ctrl.setActiveChannel(ActiveChannel::FlavorB);

    uint32_t t = 5000;
    DosingInputs in;
    in.magic_subscribed = true;
    in.vision_online    = true;
    in.stream_active    = true;
    in.cloud_auth       = makeGoodAuth(t);

    ctrl.tick(t, in);
    TEST_ASSERT_EQUAL(DosingState::Pouring, ctrl.state());

    // S12: 6.50 s pour; at t = 3.5 s, 50 mm opaque tan foam reaches rim + dark color.
    // Controller MUST NOT cut dosing early on foam or live color.
    for (uint32_t elapsed = 10; elapsed <= 6500; elapsed += 10) {
        t += 10;
        if (elapsed % 500 == 0) in.cloud_auth.issued_at_ms = t;
        if (elapsed >= 3500) {
            in.cloud_auth.foam_detected = true;
            in.tof_foam_rise            = true;
            in.live_color_dark          = true;
        }
        const PumpCommand cmd = ctrl.tick(t, in);
        TEST_ASSERT_EQUAL(MotorAction::ForwardPwm, cmd.action);
        TEST_ASSERT_EQUAL(PumpChannel::B, cmd.channel);
    }

    in.stream_active = false;
    t += 10;
    ctrl.tick(t, in);
    TEST_ASSERT_EQUAL(StopReason::StreamEnded, ctrl.lastStopReason());
    // S12 target: 6.50 s * 2.30 mL/s = 14.95 mL.
    TEST_ASSERT_FLOAT_WITHIN(0.20f, 14.95f, ctrl.lastCompletedPourMl());
}

void test_mode_a_s14_emergency_pullaway_under_40ms() {
    DosingController ctrl;
    uint32_t t = 1000;
    DosingInputs in;
    in.magic_subscribed = true;
    in.vision_online    = true;
    in.stream_active    = true;
    in.cloud_auth       = makeGoodAuth(t);

    ctrl.tick(t, in);
    for (uint32_t elapsed = 10; elapsed <= 2600; elapsed += 10) {
        t += 10;
        if (elapsed % 500 == 0) in.cloud_auth.issued_at_ms = t;
        ctrl.tick(t, in);
    }

    // S14: Hand yanks glass 40 mm away while tap still runs -> instant ToF pull-away abort.
    const uint32_t yank_ms = t;
    t += 10;
    in.tof_pullaway = true;
    const PumpCommand cmd = ctrl.tick(t, in);
    const uint32_t stop_latency_ms = t - yank_ms;

    TEST_ASSERT_LESS_OR_EQUAL_UINT32(kModeAStopLatencyMaxMs, stop_latency_ms);
    TEST_ASSERT_EQUAL(DosingState::Braking, ctrl.state());
    TEST_ASSERT_EQUAL(StopReason::TofPullAway, ctrl.lastStopReason());
    TEST_ASSERT_EQUAL(MotorAction::Brake, cmd.action);
    // S14 target: 2.60 s * 2.30 mL/s = 5.98 mL.
    TEST_ASSERT_FLOAT_WITHIN(0.15f, 5.98f, ctrl.lastCompletedPourMl());
}

void test_mode_a_auth_ttl_1500ms_expiry_and_wraparound() {
    DosingController ctrl;
    // Start right before uint32_t millis() wraparound to prove wrap-safe TTL math.
    uint32_t t = 0xFFFFFC00u;
    DosingInputs in;
    in.magic_subscribed   = true;
    in.vision_online      = true;
    in.stream_active      = true;
    in.cloud_auth         = makeGoodAuth(t);
    in.cloud_auth.ttl_ms  = 5000;  // Cloud asks for 5 s; firmware MUST clamp to 1,500 ms!

    ctrl.tick(t, in);
    TEST_ASSERT_EQUAL(DosingState::Pouring, ctrl.state());

    // Advance 1,500 ms across 32-bit wraparound -> still alive at exact boundary.
    for (uint32_t elapsed = 10; elapsed <= kAuthTtlMs; elapsed += 10) {
        t += 10;
        const PumpCommand cmd = ctrl.tick(t, in);
        TEST_ASSERT_EQUAL(MotorAction::ForwardPwm, cmd.action);
    }

    // Next tick (1,510 ms > 1,500 ms) MUST trip AuthTtlExpired!
    t += 10;
    const PumpCommand expired_cmd = ctrl.tick(t, in);
    TEST_ASSERT_EQUAL(DosingState::Braking, ctrl.state());
    TEST_ASSERT_EQUAL(StopReason::AuthTtlExpired, ctrl.lastStopReason());
    TEST_ASSERT_EQUAL(MotorAction::Brake, expired_cmd.action);
}

void test_all_six_negative_traps_veto_to_exact_zero_ml() {
    const TrapKind traps[6] = {
        TrapKind::BareHandOnly,             // S15: bare human hand in tap stream
        TrapKind::KitchenSponge,            // S16: wet kitchen sponge on tray
        TrapKind::DishOrPot,                // S17: dinner plate / stainless pot under tap
        TrapKind::PetBowl,                  // S18: stainless dog bowl full of water on tray
        TrapKind::EmptySinkOrStaticGlass,   // S19: empty wet sink glare / motionless glass
        TrapKind::PitcherOrAlreadyFlavored, // S20: 2 L pitcher / static mug of iced coffee
    };

    for (int idx = 0; idx < 6; ++idx) {
        DosingController ctrl;
        uint32_t t = 1000;
        DosingInputs in;
        in.magic_subscribed = true;
        in.vision_online    = true;
        in.stream_active    = (idx == 0 || idx == 2 || idx == 5);
        in.tray_attached    = (idx == 1 || idx == 3);
        in.scale_valid      = in.tray_attached;
        in.scale_mass_g     = (idx == 3) ? 710.0f : 95.0f;
        in.cloud_auth       = makeGoodAuth(t, !in.stream_active, 200.0f);
        in.cloud_auth.trap  = traps[idx];
        in.cloud_auth.verdict = (idx == 5) ? CloudVerdict::VetoAlreadyFlavored
                                           : CloudVerdict::VetoNonDrinkware;
        if (idx == 0) in.cloud_auth.bare_hand_only = true;
        if (idx == 5) in.cloud_auth.already_flavored = true;

        if (in.tray_attached) {
            seatCupOnScale(ctrl, t, in, in.scale_mass_g);
        }

        for (int step = 0; step < 60; ++step) {
            t += 10;
            in.cloud_auth.issued_at_ms = t;
            const PumpCommand cmd = ctrl.tick(t, in);
            TEST_ASSERT_EQUAL(MotorAction::Coast, cmd.action);
        }

        TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.0f, ctrl.totalDispensedMl(PumpChannel::A));
        TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.0f, ctrl.totalDispensedMl(PumpChannel::B));
    }
}

void test_mode_b_basic_free_offline_scale_s10_with_f_imp_reserve() {
    DosingController ctrl;
    ctrl.setActiveChannel(ActiveChannel::FlavorA);

    uint32_t t = 2000;
    DosingInputs in;
    in.magic_subscribed = false;  // FREE forever ($0/mo)
    in.vision_online    = false;  // zero Wi-Fi / cloud
    in.shutter_closed   = true;   // works even with privacy shutter closed!

    const float cup_tare_g = 340.0f;
    seatCupOnScale(ctrl, t, in, cup_tare_g);

    // S10: 7.0 s live water pour adding 295.0 g water with F_imp = 7.5 g jet impact force.
    // Real physics: load cell reads tare + water_g + own_dispensed_ml + F_imp.
    float water_g = 0.0f;
    const float water_rate_g_s = 295.0f / 7.0f;
    for (uint32_t ms = 0; ms < 7000; ms += kScaleSamplePeriodMs) {
        t += kScaleSamplePeriodMs;
        water_g += water_rate_g_s * (static_cast<float>(kScaleSamplePeriodMs) * 0.001f);
        if (water_g > 295.0f) water_g = 295.0f;
        in.scale_mass_g =
            cup_tare_g + water_g + ctrl.totalDispensedMl(PumpChannel::A) + kImpReserveGrams;
        ctrl.tick(t, in);
    }
    TEST_ASSERT_EQUAL(OperatingMode::ModeB_OfflineScale, ctrl.activeMode());

    // Water stops: F_imp (7.5 g) disappears -> drop is < 15 g so NO false lift-off!
    // Hold steady for 1.0 s while F_imp reserve releases and final ~0.4 mL tops off.
    for (int i = 0; i < 90; ++i) {
        t += kScaleSamplePeriodMs;
        in.scale_mass_g = cup_tare_g + 295.0f + ctrl.totalDispensedMl(PumpChannel::A);
        ctrl.tick(t, in);
    }

    TEST_ASSERT_EQUAL(DosingState::Idle, ctrl.state());
    TEST_ASSERT_EQUAL(StopReason::TargetDoseReached, ctrl.lastStopReason());
    // S10 target: 295.0 / 19.0 = 15.53 +/- 0.4 mL.
    TEST_ASSERT_FLOAT_WITHIN(0.40f, 15.53f, ctrl.lastCompletedPourMl());
}

void test_mode_b_liftoff_15g_instant_cutoff_under_15ms() {
    DosingController ctrl;
    uint32_t t = 500;
    DosingInputs in;
    in.magic_subscribed = false;
    in.vision_online    = false;

    const float cup_tare_g = 300.0f;
    seatCupOnScale(ctrl, t, in, cup_tare_g);

    // Ramp water for 1.2 s so Mode B is actively pumping.
    float water_g = 0.0f;
    for (int i = 0; i < 100; ++i) {
        t += kScaleSamplePeriodMs;
        water_g += 0.5f;
        in.scale_mass_g =
            cup_tare_g + water_g + ctrl.totalDispensedMl(PumpChannel::A) + kImpReserveGrams;
        ctrl.tick(t, in);
    }
    TEST_ASSERT_EQUAL(DosingState::Pouring, ctrl.state());
    const float dose_at_lift = ctrl.totalDispensedMl(PumpChannel::A);

    // User lifts glass (-16 g initial lift on next 80 SPS sample = 12 ms <= 15 ms!).
    const uint32_t lift_start = t;
    t += kScaleSamplePeriodMs;
    in.scale_mass_g -= 16.0f;
    const PumpCommand cmd = ctrl.tick(t, in);

    TEST_ASSERT_LESS_OR_EQUAL_UINT32(kModeBLiftOffLatencyMaxMs, t - lift_start);
    TEST_ASSERT_EQUAL(DosingState::Braking, ctrl.state());
    TEST_ASSERT_EQUAL(StopReason::ScaleLiftOff, ctrl.lastStopReason());
    TEST_ASSERT_EQUAL(MotorAction::Brake, cmd.action);

    // Finish brake + relax and ensure zero additional concentrate ever dispenses.
    for (int i = 0; i < 10; ++i) {
        t += kScaleSamplePeriodMs;
        in.scale_mass_g = 0.0f;
        ctrl.tick(t, in);
    }
    TEST_ASSERT_FLOAT_WITHIN(0.001f, dose_at_lift, ctrl.totalDispensedMl(PumpChannel::A));
}

void test_mode_b_magic_cup_multiplier_and_vlm_veto() {
    // Part 1: VLM cup multiplier (1.05x) applied in Mode B-Magic.
    DosingController ctrl;
    uint32_t t = 1000;
    DosingInputs in;
    in.magic_subscribed           = true;
    in.vision_online              = true;
    in.cloud_auth                 = makeGoodAuth(t);
    in.cloud_auth.cup_multiplier  = 1.05f;

    seatCupOnScale(ctrl, t, in, 342.0f);
    float water_g = 0.0f;
    for (uint32_t ms = 0; ms < 5000; ms += kScaleSamplePeriodMs) {
        t += kScaleSamplePeriodMs;
        in.cloud_auth.issued_at_ms = t;
        water_g += (200.0f / 5.0f) * (static_cast<float>(kScaleSamplePeriodMs) * 0.001f);
        if (water_g > 200.0f) water_g = 200.0f;
        in.scale_mass_g = 342.0f + water_g + ctrl.totalDispensedMl(PumpChannel::A) + kImpReserveGrams;
        ctrl.tick(t, in);
    }
    TEST_ASSERT_EQUAL(OperatingMode::ModeB_VisionScale, ctrl.activeMode());
    for (int i = 0; i < 80; ++i) {
        t += kScaleSamplePeriodMs;
        in.cloud_auth.issued_at_ms = t;
        in.scale_mass_g = 342.0f + 200.0f + ctrl.totalDispensedMl(PumpChannel::A);
        ctrl.tick(t, in);
    }
    // 200 / 19 * 1.05 = 11.05 mL.
    TEST_ASSERT_FLOAT_WITHIN(0.30f, 11.05f, ctrl.lastCompletedPourMl());

    // Part 2: VLM already-flavored veto blocks Mode B-Magic completely (0.00 mL).
    DosingController veto_ctrl;
    t = 1000;
    DosingInputs vin;
    vin.magic_subscribed            = true;
    vin.vision_online               = true;
    vin.cloud_auth                  = makeGoodAuth(t);
    vin.cloud_auth.verdict          = CloudVerdict::VetoAlreadyFlavored;
    vin.cloud_auth.already_flavored = true;
    seatCupOnScale(veto_ctrl, t, vin, 300.0f);
    for (int i = 0; i < 30; ++i) {
        t += kScaleSamplePeriodMs;
        vin.scale_mass_g = 300.0f + static_cast<float>(i) * 4.0f;
        TEST_ASSERT_EQUAL(MotorAction::Coast, veto_ctrl.tick(t, vin).action);
    }
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.0f, veto_ctrl.totalDispensedMl(PumpChannel::A));
}

void test_mode_c_hard_interlock_blocks_oversink_ambush_and_allows_tray_and_confirm() {
    // 1. Over-sink static glass (tray_attached == false): MUST NEVER auto-fire (0.00 mL)!
    DosingController ctrl;
    uint32_t t = 1000;
    DosingInputs in;
    in.magic_subscribed    = true;
    in.vision_online       = true;
    in.tray_attached       = false;
    in.stream_active       = false;
    in.user_screen_confirm = false;
    in.cloud_auth          = makeGoodAuth(t, true, 230.0f);

    for (int i = 0; i < 50; ++i) {
        t += 20;
        in.cloud_auth.issued_at_ms = t;
        TEST_ASSERT_EQUAL(MotorAction::Coast, ctrl.tick(t, in).action);
    }
    TEST_ASSERT_TRUE(ctrl.modeCBlockedOffTray());
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.0f, ctrl.totalDispensedMl(PumpChannel::A));

    // 2. Explicit 1-tap screen confirm unlocks off-tray Mode C cleanly.
    in.user_screen_confirm = true;
    t += 20;
    in.cloud_auth.issued_at_ms = t;
    TEST_ASSERT_EQUAL(MotorAction::ForwardPwm, ctrl.tick(t, in).action);
    TEST_ASSERT_EQUAL(OperatingMode::ModeC_PreFilledMagic, ctrl.activeMode());
    in.user_screen_confirm = false;
    for (int i = 0; i < 650; ++i) {
        t += 10;
        in.cloud_auth.issued_at_ms = t;
        ctrl.tick(t, in);
        if (ctrl.state() == DosingState::Idle) break;
    }
    // 230 / 19.0 = 12.11 mL.
    TEST_ASSERT_FLOAT_WITHIN(0.15f, 12.11f, ctrl.lastCompletedPourMl());

    // 3. S08: Known fingerprinted 20 oz Yeti on scale tray (M_tare=342, M_gross=740, phi=0.58,
    // Dew 1.05x -> V_water ~ 239.2 mL -> ~13.22 mL) + single-dose latch prevents double fire.
    const float v_water = computeIceVoidWaterMl(740.0f, 342.0f, 0.58f);
    TEST_ASSERT_FLOAT_WITHIN(1.5f, 239.2f, v_water);

    DosingController tray_ctrl;
    t = 1000;
    DosingInputs tin;
    tin.magic_subscribed          = true;
    tin.vision_online             = true;
    tin.cloud_auth                = makeGoodAuth(t, true, v_water);
    tin.cloud_auth.cup_multiplier = 1.05f;
    seatCupOnScale(tray_ctrl, t, tin, 740.0f);

    t += 12;
    tin.cloud_auth.issued_at_ms = t;
    TEST_ASSERT_EQUAL(MotorAction::ForwardPwm, tray_ctrl.tick(t, tin).action);
    for (int i = 0; i < 700; ++i) {
        t += 10;
        tin.cloud_auth.issued_at_ms = t;
        tray_ctrl.tick(t, tin);
        if (tray_ctrl.state() == DosingState::Idle) break;
    }
    TEST_ASSERT_FLOAT_WITHIN(0.20f, 13.22f, tray_ctrl.lastCompletedPourMl());

    // Leaving cup on tray MUST NOT double-dose!
    const float after_first = tray_ctrl.totalDispensedMl(PumpChannel::A);
    for (int i = 0; i < 50; ++i) {
        t += 10;
        tin.cloud_auth.issued_at_ms = t;
        TEST_ASSERT_EQUAL(MotorAction::Coast, tray_ctrl.tick(t, tin).action);
    }
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, after_first, tray_ctrl.totalDispensedMl(PumpChannel::A));
}

void test_mode_c_s09_ask_user_confirm_zero_blind_fire() {
    DosingController ctrl;
    uint32_t t = 1000;
    DosingInputs in;
    in.magic_subscribed           = true;
    in.vision_online              = true;
    in.cloud_auth                 = makeGoodAuth(t, true, 220.0f);
    in.cloud_auth.verdict         = CloudVerdict::AskUserConfirm;
    in.cloud_auth.uncertainty_pct = 31.0f;  // > 22% threshold (S09 novel opaque tumbler)

    seatCupOnScale(ctrl, t, in, 600.0f);
    for (int i = 0; i < 40; ++i) {
        t += 12;
        in.cloud_auth.issued_at_ms = t;
        TEST_ASSERT_EQUAL(MotorAction::Coast, ctrl.tick(t, in).action);
    }
    TEST_ASSERT_TRUE(ctrl.awaitingUserConfirm());
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.0f, ctrl.totalDispensedMl(PumpChannel::A));

    // User taps 12 mL confirm on 1.47" screen -> dispenses exact 12.0 mL.
    in.user_screen_confirm    = true;
    in.user_confirm_target_ml = 12.0f;
    t += 12;
    in.cloud_auth.issued_at_ms = t;
    TEST_ASSERT_EQUAL(MotorAction::ForwardPwm, ctrl.tick(t, in).action);
    in.user_screen_confirm = false;
    for (int i = 0; i < 650; ++i) {
        t += 10;
        in.cloud_auth.issued_at_ms = t;
        ctrl.tick(t, in);
        if (ctrl.state() == DosingState::Idle) break;
    }
    TEST_ASSERT_FLOAT_WITHIN(0.15f, 12.0f, ctrl.lastCompletedPourMl());
}

void test_mode_d_offline_button_cycle_and_shutter_closed_dispense() {
    DosingController ctrl;
    ManualButtonHandler btn;

    // 1. Short-tap cycles Flavor A -> Plain Water -> Flavor B -> Flavor A.
    TEST_ASSERT_EQUAL(ActiveChannel::FlavorA, ctrl.activeChannel());
    uint32_t t = 100;
    btn.update(t, true);
    t += 30;
    btn.update(t, true);
    t += 60;  // 90 ms press (< 250 ms)
    btn.update(t, false);
    t += 30;
    TEST_ASSERT_EQUAL(ButtonEvent::ShortTapCycle, btn.update(t, false));
    TEST_ASSERT_EQUAL(ActiveChannel::PlainWater, ctrl.cycleActiveChannel());
    TEST_ASSERT_EQUAL(ActiveChannel::FlavorB, ctrl.cycleActiveChannel());
    TEST_ASSERT_EQUAL(ActiveChannel::FlavorA, ctrl.cycleActiveChannel());

    // 2. Press-and-hold dispenses calibrated 2.30 mL/s with shutter CLOSED (5V_CM4 = 0V),
    // zero Wi-Fi, unsubscribed, and tray detached.
    DosingInputs in;
    in.shutter_closed   = true;
    in.magic_subscribed = false;
    in.vision_online    = false;
    in.tray_attached    = false;

    t += 100;
    btn.update(t, true);
    t += 30;
    btn.update(t, true);
    t += kManualBtnHoldThresholdMs;
    TEST_ASSERT_EQUAL(ButtonEvent::HoldStarted, btn.update(t, true));
    TEST_ASSERT_TRUE(btn.holding());

    in.manual_hold = btn.holding();
    const PumpCommand start_cmd = ctrl.tick(t, in);
    TEST_ASSERT_EQUAL(OperatingMode::ModeD_OfflineButton, ctrl.activeMode());
    TEST_ASSERT_EQUAL(MotorAction::ForwardPwm, start_cmd.action);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, kLaminarRateMlPerSec, start_cmd.flow_ml_per_sec);

    for (int i = 0; i < 400; ++i) {  // 4.00 s hold -> 9.20 mL
        t += 10;
        ctrl.tick(t, in);
    }

    // Release -> stops on next tick (<= 20 ms) + 15 ms Brake + 35 ms RelaxReverse.
    in.manual_hold = false;
    t += 10;
    TEST_ASSERT_EQUAL(MotorAction::Brake, ctrl.tick(t, in).action);
    TEST_ASSERT_EQUAL(StopReason::ButtonReleased, ctrl.lastStopReason());
    TEST_ASSERT_FLOAT_WITHIN(0.10f, 9.20f, ctrl.lastCompletedPourMl());

    // 3. Soft cap (65.0 mL) stops runaway hold cleanly.
    t += 100;
    in.manual_hold = true;
    ctrl.tick(t, in);
    for (int i = 0; i < 3500; ++i) {
        t += 10;
        ctrl.tick(t, in);
        if (ctrl.state() == DosingState::Braking) break;
    }
    TEST_ASSERT_EQUAL(StopReason::SoftCapReached, ctrl.lastStopReason());
    TEST_ASSERT_FLOAT_WITHIN(0.10f, kSoftMaxDoseMl, ctrl.lastCompletedPourMl());
}

void test_mode_a_s13_short_1500ms_topoff_and_static_arrival_zero() {
    DosingController ctrl;
    uint32_t t = 1000;
    DosingInputs in;
    in.magic_subscribed = true;
    in.vision_online    = true;
    in.tray_attached    = false;
    in.stream_active    = false;
    in.cloud_auth       = makeGoodAuth(t, true, 160.0f);  // half-full glass held statically over sink

    // Static arrival over sink MUST dispense 0.00 mL (zero Mode C ambush!).
    for (int i = 0; i < 40; ++i) {
        t += 10;
        in.cloud_auth.issued_at_ms = t;
        TEST_ASSERT_EQUAL(MotorAction::Coast, ctrl.tick(t, in).action);
    }
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.0f, ctrl.totalDispensedMl(PumpChannel::A));

    // User cracks tap for 1.50 s top-off (65.5 mL water -> 3.45 mL concentrate).
    in.stream_active               = true;
    in.cloud_auth.mode_c_candidate = false;
    for (uint32_t e = 0; e <= 1500; e += 10) {
        t += 10;
        in.cloud_auth.issued_at_ms = t;
        ctrl.tick(t, in);
    }
    in.stream_active = false;
    t += 10;
    ctrl.tick(t, in);
    TEST_ASSERT_EQUAL(StopReason::StreamEnded, ctrl.lastStopReason());
    TEST_ASSERT_FLOAT_WITHIN(0.15f, 3.45f, ctrl.lastCompletedPourMl());
}

void test_mode_a_stop_or_all_triggers() {
    // Cloud veto mid-pour -> Brake + StopReason::CloudVeto.
    {
        DosingController ctrl;
        uint32_t t = 1000;
        DosingInputs in;
        in.magic_subscribed = true;
        in.vision_online    = true;
        in.stream_active    = true;
        in.cloud_auth       = makeGoodAuth(t);
        ctrl.tick(t, in);
        t += 100;
        ctrl.tick(t, in);
        in.cloud_auth.verdict = CloudVerdict::VetoNonDrinkware;
        in.cloud_auth.trap    = TrapKind::DishOrPot;
        t += 10;
        TEST_ASSERT_EQUAL(MotorAction::Brake, ctrl.tick(t, in).action);
        TEST_ASSERT_EQUAL(StopReason::CloudVeto, ctrl.lastStopReason());
    }
    // Shutter closed mid-pour -> Brake + StopReason::ShutterClosed.
    {
        DosingController ctrl;
        uint32_t t = 1000;
        DosingInputs in;
        in.magic_subscribed = true;
        in.vision_online    = true;
        in.stream_active    = true;
        in.cloud_auth       = makeGoodAuth(t);
        ctrl.tick(t, in);
        t += 100;
        in.shutter_closed = true;
        TEST_ASSERT_EQUAL(MotorAction::Brake, ctrl.tick(t, in).action);
        TEST_ASSERT_EQUAL(StopReason::ShutterClosed, ctrl.lastStopReason());
    }
    // HW safety fault mid-pour -> immediate Coast (not even Brake) + StopReason::HwFault.
    {
        DosingController ctrl;
        uint32_t t = 1000;
        DosingInputs in;
        in.magic_subscribed = true;
        in.vision_online    = true;
        in.stream_active    = true;
        in.cloud_auth       = makeGoodAuth(t);
        ctrl.tick(t, in);
        t += 100;
        in.hw_safety_ok = false;
        TEST_ASSERT_EQUAL(MotorAction::Coast, ctrl.tick(t, in).action);
        TEST_ASSERT_EQUAL(DosingState::FaultCoast, ctrl.state());
        TEST_ASSERT_EQUAL(StopReason::HwFault, ctrl.lastStopReason());
    }
}

void test_mode_b_magic_falls_back_gracefully_offline() {
    DosingController ctrl;
    uint32_t t = 1000;
    DosingInputs in;
    in.magic_subscribed = true;
    in.vision_online    = true;
    in.cloud_auth       = makeGoodAuth(t);
    seatCupOnScale(ctrl, t, in, 300.0f);

    float water_g = 0.0f;
    for (uint32_t ms = 0; ms < 4000; ms += kScaleSamplePeriodMs) {
        t += kScaleSamplePeriodMs;
        // Mid-pour Wi-Fi drops and shutter closes -> seamlessly falls back to FREE Mode B-Basic!
        if (ms >= 2000) {
            in.vision_online  = false;
            in.shutter_closed = true;
        }
        water_g += (190.0f / 4.0f) * (static_cast<float>(kScaleSamplePeriodMs) * 0.001f);
        if (water_g > 190.0f) water_g = 190.0f;
        in.scale_mass_g = 300.0f + water_g + ctrl.totalDispensedMl(PumpChannel::A) + kImpReserveGrams;
        ctrl.tick(t, in);
    }
    TEST_ASSERT_EQUAL(OperatingMode::ModeB_OfflineScale, ctrl.activeMode());
    for (int i = 0; i < 80; ++i) {
        t += kScaleSamplePeriodMs;
        in.scale_mass_g = 300.0f + 190.0f + ctrl.totalDispensedMl(PumpChannel::A);
        ctrl.tick(t, in);
    }
    TEST_ASSERT_FLOAT_WITHIN(0.35f, 10.0f, ctrl.lastCompletedPourMl());
}

void test_mode_d_preset_shots_5_12_18_24ml() {
    DosingController ctrl;
    DosingInputs in;
    in.shutter_closed = true;  // offline even with shutter closed
    uint32_t t        = 1000;

    for (int i = 0; i < 4; ++i) {
        const float preset = kManualPresetMl[i];
        TEST_ASSERT_TRUE(ctrl.requestManualPresetShot(preset));
        for (int step = 0; step < 1500; ++step) {
            t += 10;
            ctrl.tick(t, in);
            if (ctrl.state() == DosingState::Idle && step > 5) break;
        }
        TEST_ASSERT_EQUAL(StopReason::TargetDoseReached, ctrl.lastStopReason());
        TEST_ASSERT_FLOAT_WITHIN(0.10f, preset, ctrl.lastCompletedPourMl());
    }
}

void test_adversarial_plain_water_to_flavor_cycle_no_retroactive_scale_ambush() {
    DosingController ctrl;
    ctrl.setActiveChannel(ActiveChannel::PlainWater);
    uint32_t t = 1000;
    DosingInputs in;
    in.magic_subscribed = false;
    in.vision_online    = false;

    seatCupOnScale(ctrl, t, in, 300.0f);
    // Pour 280 g of plain sparkling water while PlainWater bypass is active.
    for (int i = 1; i <= 100; ++i) {
        t += kScaleSamplePeriodMs;
        in.scale_mass_g = 300.0f + static_cast<float>(i) * 2.8f + kImpReserveGrams;
        TEST_ASSERT_EQUAL(MotorAction::Coast, ctrl.tick(t, in).action);
    }
    // Stream settles with 580 g cup still sitting on tray.
    for (int i = 0; i < 25; ++i) {
        t += kScaleSamplePeriodMs;
        in.scale_mass_g = 580.0f;
        TEST_ASSERT_EQUAL(MotorAction::Coast, ctrl.tick(t, in).action);
    }

    // User cycles to Flavor B BEFORE lifting their plain-water glass: MUST dispense 0.00 mL!
    TEST_ASSERT_EQUAL(ActiveChannel::FlavorB, ctrl.cycleActiveChannel());
    for (int i = 0; i < 50; ++i) {
        t += kScaleSamplePeriodMs;
        in.scale_mass_g = 580.0f;
        TEST_ASSERT_EQUAL(MotorAction::Coast, ctrl.tick(t, in).action);
    }
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.0f, ctrl.totalDispensedMl(PumpChannel::A));
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.0f, ctrl.totalDispensedMl(PumpChannel::B));
}

void test_adversarial_mode_a_revoked_verdict_low_prob_and_vision_offline_stop() {
    // 1. Refreshed lease drops is_drinkware_prob below 0.92 -> immediate CloudVeto brake.
    {
        DosingController ctrl;
        uint32_t t = 1000;
        DosingInputs in;
        in.magic_subscribed = true;
        in.vision_online    = true;
        in.stream_active    = true;
        in.cloud_auth       = makeGoodAuth(t);
        ctrl.tick(t, in);
        t += 100;
        ctrl.tick(t, in);
        in.cloud_auth.issued_at_ms      = t + 10;
        in.cloud_auth.is_drinkware_prob = 0.40f;
        t += 10;
        TEST_ASSERT_EQUAL(MotorAction::Brake, ctrl.tick(t, in).action);
        TEST_ASSERT_EQUAL(StopReason::CloudVeto, ctrl.lastStopReason());
    }
    // 2. Refreshed lease revokes AuthorizePour to None -> immediate CloudVeto brake.
    {
        DosingController ctrl;
        uint32_t t = 1000;
        DosingInputs in;
        in.magic_subscribed = true;
        in.vision_online    = true;
        in.stream_active    = true;
        in.cloud_auth       = makeGoodAuth(t);
        ctrl.tick(t, in);
        t += 100;
        ctrl.tick(t, in);
        in.cloud_auth.issued_at_ms = t + 10;
        in.cloud_auth.verdict      = CloudVerdict::None;
        t += 10;
        TEST_ASSERT_EQUAL(MotorAction::Brake, ctrl.tick(t, in).action);
        TEST_ASSERT_EQUAL(StopReason::CloudVeto, ctrl.lastStopReason());
    }
    // 3. CM4 vision link drops mid-pour (e.g., Cloud Pause) -> immediate stop (not 1.5 s drift!).
    {
        DosingController ctrl;
        uint32_t t = 1000;
        DosingInputs in;
        in.magic_subscribed = true;
        in.vision_online    = true;
        in.stream_active    = true;
        in.cloud_auth       = makeGoodAuth(t);
        ctrl.tick(t, in);
        t += 100;
        ctrl.tick(t, in);
        in.vision_online = false;
        t += 10;
        TEST_ASSERT_EQUAL(MotorAction::Brake, ctrl.tick(t, in).action);
        TEST_ASSERT_EQUAL(StopReason::AuthTtlExpired, ctrl.lastStopReason());
    }
}

void test_adversarial_mid_pour_channel_switch_and_mode_c_tray_detach() {
    // 1. Switching Flavor A -> Flavor B mid-pour brakes Pump A immediately.
    {
        DosingController ctrl;
        ctrl.setActiveChannel(ActiveChannel::FlavorA);
        uint32_t t = 1000;
        DosingInputs in;
        in.manual_hold = true;
        ctrl.tick(t, in);
        t += 50;
        ctrl.tick(t, in);
        TEST_ASSERT_EQUAL(DosingState::Pouring, ctrl.state());
        ctrl.setActiveChannel(ActiveChannel::FlavorB);
        t += 10;
        TEST_ASSERT_EQUAL(MotorAction::Brake, ctrl.tick(t, in).action);
        TEST_ASSERT_EQUAL(StopReason::UserCancelled, ctrl.lastStopReason());
    }
    // 2. Mode C started on tray -> tray detached mid-pour (even with tof_pullaway=false) -> ScaleLiftOff!
    {
        DosingController ctrl;
        uint32_t t = 1000;
        DosingInputs in;
        in.magic_subscribed = true;
        in.vision_online    = true;
        in.cloud_auth       = makeGoodAuth(t, true, 240.0f);
        seatCupOnScale(ctrl, t, in, 550.0f);
        t += 12;
        in.cloud_auth.issued_at_ms = t;
        TEST_ASSERT_EQUAL(MotorAction::ForwardPwm, ctrl.tick(t, in).action);
        TEST_ASSERT_EQUAL(OperatingMode::ModeC_PreFilledMagic, ctrl.activeMode());

        t += 200;
        in.cloud_auth.issued_at_ms = t;
        ctrl.tick(t, in);

        // Detach tray mid-pour (pogo disconnect / tray pulled off) with clear-glass ToF blind.
        in.tray_attached = false;
        in.scale_valid   = false;
        in.tof_pullaway  = false;
        t += 10;
        TEST_ASSERT_EQUAL(MotorAction::Brake, ctrl.tick(t, in).action);
        TEST_ASSERT_EQUAL(StopReason::ScaleLiftOff, ctrl.lastStopReason());
    }
}

void test_adversarial_stale_mode_b_multiplier_nan_inputs_and_bare_hand_contradiction() {
    // 1. Stale Mode B-Magic lease (age > 1.5 s) with 1.80x multiplier must NOT leak onto a new cup.
    {
        DosingController ctrl;
        uint32_t t = 1000;
        DosingInputs in;
        in.magic_subscribed          = true;
        in.vision_online             = true;
        in.cloud_auth                = makeGoodAuth(t);
        in.cloud_auth.cup_multiplier = 1.80f;

        // Advance 10 s so the old cup's lease is long expired before the new cup arrives.
        t += 10000;
        seatCupOnScale(ctrl, t, in, 300.0f);
        float water_g = 0.0f;
        for (uint32_t ms = 0; ms < 4000; ms += kScaleSamplePeriodMs) {
            t += kScaleSamplePeriodMs;
            water_g += (190.0f / 4.0f) * (static_cast<float>(kScaleSamplePeriodMs) * 0.001f);
            if (water_g > 190.0f) water_g = 190.0f;
            in.scale_mass_g = 300.0f + water_g + ctrl.totalDispensedMl(PumpChannel::A) + kImpReserveGrams;
            ctrl.tick(t, in);
        }
        for (int i = 0; i < 80; ++i) {
            t += kScaleSamplePeriodMs;
            in.scale_mass_g = 300.0f + 190.0f + ctrl.totalDispensedMl(PumpChannel::A);
            ctrl.tick(t, in);
        }
        // Must dose 1.00x (~10.0 mL), NOT 1.80x (~18.0 mL)!
        TEST_ASSERT_FLOAT_WITHIN(0.40f, 10.0f, ctrl.lastCompletedPourMl());
    }
    // 2. NaN / Inf inputs and contradictory hand_holding_vessel + bare_hand_only -> strictly 0.00 mL!
    {
        DosingController ctrl;
        const float nan_v = NAN;
        const float inf_v = INFINITY;
        TEST_ASSERT_FALSE(ctrl.requestManualPresetShot(nan_v));
        TEST_ASSERT_FALSE(ctrl.requestManualPresetShot(inf_v));

        uint32_t t = 1000;
        DosingInputs in;
        in.magic_subscribed                = true;
        in.vision_online                   = true;
        in.stream_active                   = true;
        in.cloud_auth                      = makeGoodAuth(t);
        in.cloud_auth.is_drinkware_prob    = nan_v;
        TEST_ASSERT_EQUAL(MotorAction::Coast, ctrl.tick(t, in).action);

        in.cloud_auth                      = makeGoodAuth(t);
        in.cloud_auth.hand_holding_vessel  = true;
        in.cloud_auth.bare_hand_only       = true;  // contradictory bug frame -> HARD VETO!
        t += 10;
        in.cloud_auth.issued_at_ms         = t;
        TEST_ASSERT_EQUAL(MotorAction::Coast, ctrl.tick(t, in).action);

        // Mode C with NaN uncertainty and no confirm -> MUST NOT auto-fire!
        in.stream_active                 = false;
        in.cloud_auth                    = makeGoodAuth(t, true, 220.0f);
        in.cloud_auth.uncertainty_pct    = nan_v;
        seatCupOnScale(ctrl, t, in, 550.0f);
        t += 12;
        in.cloud_auth.issued_at_ms       = t;
        TEST_ASSERT_EQUAL(MotorAction::Coast, ctrl.tick(t, in).action);
        TEST_ASSERT_TRUE(ctrl.awaitingUserConfirm());

        // Mode C with Verdict::None even when user_screen_confirm=true -> MUST NOT fire!
        in.cloud_auth.verdict            = CloudVerdict::None;
        in.user_screen_confirm           = true;
        in.user_confirm_target_ml        = 12.0f;
        t += 12;
        in.cloud_auth.issued_at_ms       = t;
        TEST_ASSERT_EQUAL(MotorAction::Coast, ctrl.tick(t, in).action);

        TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.0f, ctrl.totalDispensedMl(PumpChannel::A));
        TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.0f, ctrl.totalDispensedMl(PumpChannel::B));
    }
}

}  // namespace

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_plain_water_bypass_blocks_every_mode_to_zero_ml);
    RUN_TEST(test_mode_a_live_codispense_s11_hand_holding_brake_and_relax);
    RUN_TEST(test_mode_a_s12_diet_cola_foam_head_immunity);
    RUN_TEST(test_mode_a_s14_emergency_pullaway_under_40ms);
    RUN_TEST(test_mode_a_auth_ttl_1500ms_expiry_and_wraparound);
    RUN_TEST(test_all_six_negative_traps_veto_to_exact_zero_ml);
    RUN_TEST(test_mode_b_basic_free_offline_scale_s10_with_f_imp_reserve);
    RUN_TEST(test_mode_b_liftoff_15g_instant_cutoff_under_15ms);
    RUN_TEST(test_mode_b_magic_cup_multiplier_and_vlm_veto);
    RUN_TEST(test_mode_c_hard_interlock_blocks_oversink_ambush_and_allows_tray_and_confirm);
    RUN_TEST(test_mode_c_s09_ask_user_confirm_zero_blind_fire);
    RUN_TEST(test_mode_d_offline_button_cycle_and_shutter_closed_dispense);
    RUN_TEST(test_mode_a_s13_short_1500ms_topoff_and_static_arrival_zero);
    RUN_TEST(test_mode_a_stop_or_all_triggers);
    RUN_TEST(test_mode_b_magic_falls_back_gracefully_offline);
    RUN_TEST(test_mode_d_preset_shots_5_12_18_24ml);
    RUN_TEST(test_adversarial_plain_water_to_flavor_cycle_no_retroactive_scale_ambush);
    RUN_TEST(test_adversarial_mode_a_revoked_verdict_low_prob_and_vision_offline_stop);
    RUN_TEST(test_adversarial_mid_pour_channel_switch_and_mode_c_tray_detach);
    RUN_TEST(test_adversarial_stale_mode_b_multiplier_nan_inputs_and_bare_hand_contradiction);
    return UNITY_END();
}
