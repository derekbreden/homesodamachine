#include "dosing_controller.h"

#include <math.h>

namespace companion_policy {

namespace {

bool isFiniteFloat(float v) {
    return isfinite(v) != 0;
}

float clampFloat(float v, float lo, float hi) {
    if (!isFiniteFloat(v)) return lo;
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

float absFloat(float v) {
    return (v < 0.0f) ? -v : v;
}

}  // namespace

CloudAuthLease::CloudAuthLease()
    : lease_id(0),
      issued_at_ms(0),
      ttl_ms(0),
      verdict(CloudVerdict::None),
      trap(TrapKind::None),
      is_drinkware_prob(0.0f),
      uncertainty_pct(100.0f),
      estimated_water_ml(0.0f),
      cup_multiplier(1.0f),
      tap_flow_ml_per_sec(kDefaultTapFlowMlPerSec),
      hand_holding_vessel(false),
      bare_hand_only(false),
      already_flavored(false),
      foam_detected(false),
      mode_c_candidate(false) {}

DosingInputs::DosingInputs()
    : bottle_a_ok(true),
      bottle_b_ok(true),
      shutter_closed(false),
      hw_safety_ok(true),
      v12_fault(false),
      maintenance_active(false),
      tray_attached(false),
      scale_valid(false),
      scale_mass_g(0.0f),
      magic_subscribed(false),
      vision_online(false),
      stream_active(false),
      tof_pullaway(false),
      tof_clear_glass_dropout(false),
      tof_foam_rise(false),
      live_color_dark(false),
      manual_hold(false),
      user_screen_confirm(false),
      user_confirm_target_ml(0.0f),
      cloud_auth() {}

PumpCommand::PumpCommand()
    : channel(PumpChannel::None),
      action(MotorAction::Coast),
      pwm_freq_hz(kLaminarPwmFreqHz),
      duty_pct(0.0f),
      flow_ml_per_sec(0.0f) {}

// ── ManualButtonHandler ───────────────────────────────────────────────────

ManualButtonHandler::ManualButtonHandler() { reset(); }

void ManualButtonHandler::reset() {
    raw_last_       = false;
    stable_pressed_ = false;
    holding_        = false;
    raw_changed_ms_ = 0;
    press_start_ms_ = 0;
}

ButtonEvent ManualButtonHandler::update(uint32_t now_ms, bool raw_pressed) {
    if (raw_pressed != raw_last_) {
        raw_last_       = raw_pressed;
        raw_changed_ms_ = now_ms;
    }

    if (elapsedMs(now_ms, raw_changed_ms_) >= kManualBtnDebounceMs &&
        stable_pressed_ != raw_last_) {
        stable_pressed_ = raw_last_;
        if (stable_pressed_) {
            press_start_ms_ = now_ms;
            holding_        = false;
            return ButtonEvent::None;
        }
        if (holding_) {
            holding_ = false;
            return ButtonEvent::HoldReleased;
        }
        return ButtonEvent::ShortTapCycle;
    }

    if (stable_pressed_ && !holding_ &&
        elapsedMs(now_ms, press_start_ms_) >= kManualBtnHoldThresholdMs) {
        holding_ = true;
        return ButtonEvent::HoldStarted;
    }

    return ButtonEvent::None;
}

// ── Pure Helper Equations ─────────────────────────────────────────────────

float computeIceVoidWaterMl(float gross_g, float tare_g, float phi_liq) {
    if (!isFiniteFloat(gross_g) || !isFiniteFloat(tare_g) || !isFiniteFloat(phi_liq)) return 0.0f;
    const float contents_g = gross_g - tare_g;
    if (!(contents_g > 0.0f)) return 0.0f;
    const float phi = clampFloat(phi_liq, 0.0f, 1.0f);
    const float denom = phi + (1.0f - phi) * kIceDensityGPerMl;
    if (!(denom > 0.0f)) return 0.0f;
    return (contents_g * phi) / denom;
}

float computeLaminarDutyPct(float target_ml_per_sec) {
    if (!isFiniteFloat(target_ml_per_sec) || !(target_ml_per_sec > 0.0f)) return 0.0f;
    const float ratio = target_ml_per_sec / kLaminarRateMlPerSec;
    return clampFloat(kLaminarPwmDutyNomPct * ratio, kLaminarPwmDutyMinPct, kLaminarPwmDutyMaxPct);
}

bool isCloudAuthFresh(uint32_t now_ms, const CloudAuthLease &auth) {
    if (auth.lease_id == 0 || auth.ttl_ms == 0) return false;
    const uint32_t effective_ttl = (auth.ttl_ms < kAuthTtlMs) ? auth.ttl_ms : kAuthTtlMs;
    const uint32_t age_ms        = elapsedMs(now_ms, auth.issued_at_ms);
    return age_ms <= effective_ttl;
}

bool isCloudVetoed(const CloudAuthLease &auth) {
    if (auth.trap != TrapKind::None) return true;
    if (auth.bare_hand_only) return true;
    if (auth.already_flavored) return true;
    if (auth.verdict == CloudVerdict::VetoNonDrinkware) return true;
    if (auth.verdict == CloudVerdict::VetoAlreadyFlavored) return true;
    return false;
}

// ── DosingController ──────────────────────────────────────────────────────

DosingController::DosingController() { reset(); }

void DosingController::reset() {
    active_channel_          = ActiveChannel::FlavorA;
    state_                   = DosingState::Idle;
    active_mode_             = OperatingMode::Idle;
    active_pump_             = PumpChannel::None;
    last_stop_reason_        = StopReason::None;
    has_last_tick_           = false;
    last_tick_ms_            = 0;
    state_enter_ms_          = 0;
    pour_start_ms_           = 0;
    current_pour_ml_         = 0.0f;
    last_completed_pour_ml_  = 0.0f;
    target_pour_ml_          = 0.0f;
    active_multiplier_       = 1.0f;
    pending_preset_ml_       = 0.0f;
    total_dispensed_ml_[0]   = 0.0f;
    total_dispensed_ml_[1]   = 0.0f;
    pour_count_              = 0;
    cup_seated_              = false;
    scale_prev_valid_        = false;
    scale_prev_g_            = 0.0f;
    scale_prev_water_g_      = 0.0f;
    scale_baseline_g_        = 0.0f;
    scale_peak_g_            = 0.0f;
    scale_stable_since_ms_   = 0;
    scale_last_rise_ms_      = 0;
    imp_active_              = false;
    max_eff_water_g_         = 0.0f;
    mode_b_latched_liftoff_  = false;
    mode_b_coasting_         = false;
    mode_c_cup_dosed_        = false;
    mode_c_started_on_tray_  = false;
    awaiting_user_confirm_   = false;
    mode_c_blocked_off_tray_ = false;
}

void DosingController::setActiveChannel(ActiveChannel ch) {
    active_channel_ = ch;
    if (ch == ActiveChannel::PlainWater) {
        pending_preset_ml_ = 0.0f;
    }
}

ActiveChannel DosingController::cycleActiveChannel() {
    active_channel_ = nextActiveChannel(active_channel_);
    if (active_channel_ == ActiveChannel::PlainWater) {
        pending_preset_ml_ = 0.0f;
    }
    return active_channel_;
}

bool DosingController::requestManualPresetShot(float ml) {
    if (active_channel_ == ActiveChannel::PlainWater) return false;
    if (!isFiniteFloat(ml) || !(ml > 0.0f)) return false;
    pending_preset_ml_ = clampFloat(ml, 0.5f, kSoftMaxDoseMl);
    return true;
}

void DosingController::cancelManualPresetShot() {
    pending_preset_ml_ = 0.0f;
}

void DosingController::dismissUserConfirm() {
    awaiting_user_confirm_ = false;
}

float DosingController::totalDispensedMl(PumpChannel ch) const {
    if (ch == PumpChannel::A) return total_dispensed_ml_[0];
    if (ch == PumpChannel::B) return total_dispensed_ml_[1];
    return 0.0f;
}

bool DosingController::bottleOkForPump(PumpChannel pump, const DosingInputs &inputs) {
    if (pump == PumpChannel::A) return inputs.bottle_a_ok;
    if (pump == PumpChannel::B) return inputs.bottle_b_ok;
    return false;
}

bool DosingController::selectedBottleOk(const DosingInputs &inputs) const {
    return bottleOkForPump(channelToPump(active_channel_), inputs);
}

void DosingController::addDispensed(PumpChannel ch, float ml) {
    if (!isFiniteFloat(ml) || !(ml > 0.0f)) return;
    current_pour_ml_ += ml;
    if (ch == PumpChannel::A) total_dispensed_ml_[0] += ml;
    if (ch == PumpChannel::B) total_dispensed_ml_[1] += ml;
}

void DosingController::beginPour(uint32_t now_ms, OperatingMode mode, PumpChannel pump,
                                 float target_ml, float multiplier) {
    state_                   = DosingState::Pouring;
    active_mode_             = mode;
    active_pump_             = pump;
    state_enter_ms_          = now_ms;
    pour_start_ms_           = now_ms;
    current_pour_ml_         = 0.0f;
    target_pour_ml_          = target_ml;
    active_multiplier_       = clampFloat(multiplier, kCupMultiplierMin, kCupMultiplierMax);
    mode_b_coasting_         = false;
    awaiting_user_confirm_   = false;
    mode_c_blocked_off_tray_ = false;
}

void DosingController::enterBrake(uint32_t now_ms, StopReason reason) {
    last_stop_reason_ = reason;
    if (current_pour_ml_ > 0.0f) {
        last_completed_pour_ml_ = current_pour_ml_;
        pour_count_++;
    }
    state_          = DosingState::Braking;
    state_enter_ms_ = now_ms;
    pending_preset_ml_ = 0.0f;
}

void DosingController::enterFaultCoast(StopReason reason) {
    last_stop_reason_ = reason;
    if (current_pour_ml_ > 0.0f) {
        last_completed_pour_ml_ = current_pour_ml_;
        pour_count_++;
    }
    state_             = DosingState::FaultCoast;
    active_mode_       = OperatingMode::Idle;
    active_pump_       = PumpChannel::None;
    pending_preset_ml_ = 0.0f;
    mode_b_coasting_   = false;
}

void DosingController::updateScaleTracker(uint32_t now_ms, float dt_sec, const DosingInputs &inputs,
                                          bool &lift_off_out) {
    lift_off_out = false;
    if (!inputs.tray_attached || !inputs.scale_valid || !isFiniteFloat(inputs.scale_mass_g)) {
        if (cup_seated_) {
            lift_off_out = true;
        }
        cup_seated_             = false;
        scale_prev_valid_       = false;
        scale_prev_water_g_     = 0.0f;
        scale_baseline_g_       = 0.0f;
        scale_peak_g_           = 0.0f;
        imp_active_             = false;
        max_eff_water_g_        = 0.0f;
        mode_b_latched_liftoff_ = false;
        mode_c_cup_dosed_       = false;
        return;
    }

    const float mass_g = inputs.scale_mass_g;

    if (mass_g < kScaleMinCupMassGrams * 0.5f) {
        if (cup_seated_) {
            lift_off_out = true;
        }
        cup_seated_             = false;
        scale_prev_valid_       = true;
        scale_prev_g_           = mass_g;
        scale_prev_water_g_     = 0.0f;
        scale_baseline_g_       = 0.0f;
        scale_peak_g_           = 0.0f;
        imp_active_             = false;
        max_eff_water_g_        = 0.0f;
        mode_b_latched_liftoff_ = false;
        mode_c_cup_dosed_       = false;
        return;
    }

    if (!cup_seated_) {
        if (!scale_prev_valid_) {
            scale_prev_valid_      = true;
            scale_prev_g_          = mass_g;
            scale_prev_water_g_    = 0.0f;
            scale_stable_since_ms_ = now_ms;
            return;
        }
        if (mass_g >= kScaleMinCupMassGrams && absFloat(mass_g - scale_prev_g_) <= 2.5f) {
            if (elapsedMs(now_ms, scale_stable_since_ms_) >= 36) {
                cup_seated_             = true;
                scale_baseline_g_       = mass_g;
                scale_peak_g_           = mass_g;
                scale_prev_water_g_     = 0.0f;
                scale_last_rise_ms_     = now_ms;
                imp_active_             = false;
                max_eff_water_g_        = 0.0f;
                mode_b_latched_liftoff_ = false;
                mode_c_cup_dosed_       = false;
            }
        } else {
            scale_stable_since_ms_ = now_ms;
        }
        scale_prev_g_ = mass_g;
        return;
    }

    if (mass_g > scale_peak_g_) {
        scale_peak_g_ = mass_g;
    }

    if ((scale_peak_g_ - mass_g) >= kLiftOffDropGrams) {
        lift_off_out            = true;
        mode_b_latched_liftoff_ = true;
        imp_active_             = false;
        scale_prev_g_           = mass_g;
        return;
    }

    const float own_conc_g =
        (state_ == DosingState::Pouring &&
         (active_mode_ == OperatingMode::ModeB_OfflineScale ||
          active_mode_ == OperatingMode::ModeB_VisionScale))
            ? (current_pour_ml_ * kConcentrateDensityGPerMl)
            : 0.0f;

    const float raw_water_plus_imp_g = (mass_g - scale_baseline_g_) - own_conc_g;

    // Detect active water jet impact momentum F_imp from water-only mass rate (> 5 g/s),
    // immune to our own concentrate pump addition and independent of sample period.
    const float d_water_g = raw_water_plus_imp_g - scale_prev_water_g_;
    const float water_rate_g_s = (dt_sec > 0.0005f) ? (d_water_g / dt_sec) : 0.0f;
    if (water_rate_g_s > 5.0f || d_water_g > 2.0f) {
        imp_active_         = true;
        scale_last_rise_ms_ = now_ms;
    } else if (imp_active_ &&
               absFloat(d_water_g) <= kScaleNoiseBandGrams &&
               elapsedMs(now_ms, scale_last_rise_ms_) >= kScaleSettleReleaseMs) {
        imp_active_ = false;
    }

    float water_est_g = raw_water_plus_imp_g;
    if (imp_active_) {
        water_est_g -= kImpReserveGrams;
    }
    if (water_est_g < 0.0f) water_est_g = 0.0f;

    if (water_est_g > max_eff_water_g_) {
        max_eff_water_g_ = water_est_g;
    }

    scale_prev_valid_   = true;
    scale_prev_g_       = mass_g;
    scale_prev_water_g_ = raw_water_plus_imp_g;
}

bool DosingController::canStartModeA(uint32_t now_ms, const DosingInputs &inputs) const {
    // Asymmetric Start = AND: every safety, privacy, cloud, and stream predicate must hold.
    if (active_channel_ == ActiveChannel::PlainWater) return false;
    if (!selectedBottleOk(inputs)) return false;
    if (inputs.shutter_closed) return false;
    if (!inputs.magic_subscribed || !inputs.vision_online) return false;
    if (!inputs.stream_active) return false;
    if (inputs.tof_pullaway) return false;
    if (isCloudVetoed(inputs.cloud_auth)) return false;
    if (inputs.cloud_auth.verdict != CloudVerdict::AuthorizePour) return false;
    if (!isFiniteFloat(inputs.cloud_auth.is_drinkware_prob) ||
        !(inputs.cloud_auth.is_drinkware_prob >= kCloudPreAuthProbMin)) {
        return false;
    }
    if (!isCloudAuthFresh(now_ms, inputs.cloud_auth)) return false;
    return true;
}

bool DosingController::canStartModeB(uint32_t now_ms, const DosingInputs &inputs,
                                     bool &use_magic_out, float &mult_out,
                                     bool &vetoed_out) const {
    use_magic_out = false;
    mult_out      = 1.0f;
    vetoed_out    = false;

    if (active_channel_ == ActiveChannel::PlainWater) return false;
    if (!selectedBottleOk(inputs)) return false;
    if (!inputs.tray_attached || !inputs.scale_valid || !isFiniteFloat(inputs.scale_mass_g)) {
        return false;
    }
    if (!cup_seated_ || mode_b_latched_liftoff_) return false;

    const float raw_delta_g = inputs.scale_mass_g - scale_baseline_g_;
    if (!(raw_delta_g >= kScalePourStartGrams)) return false;

    // Mode B-Magic when subscribed & vision online & shutter open; otherwise FREE Mode B-Basic.
    if (inputs.magic_subscribed && inputs.vision_online && !inputs.shutter_closed) {
        const bool auth_fresh = isCloudAuthFresh(now_ms, inputs.cloud_auth);
        if ((auth_fresh || inputs.cloud_auth.lease_id == 0) && isCloudVetoed(inputs.cloud_auth)) {
            vetoed_out = true;
            return false;
        }
        use_magic_out = true;
        // Apply learned cup multiplier strictly from a fresh lease so old cups never leak into new pours.
        if (auth_fresh && isFiniteFloat(inputs.cloud_auth.cup_multiplier) &&
            inputs.cloud_auth.cup_multiplier >= kCupMultiplierMin &&
            inputs.cloud_auth.cup_multiplier <= kCupMultiplierMax) {
            mult_out = inputs.cloud_auth.cup_multiplier;
        }
    }
    return true;
}

bool DosingController::canStartModeC(uint32_t now_ms, const DosingInputs &inputs,
                                     float &target_ml_out, bool &ask_confirm_out,
                                     bool &blocked_off_tray_out) const {
    target_ml_out        = 0.0f;
    ask_confirm_out      = false;
    blocked_off_tray_out = false;

    if (active_channel_ == ActiveChannel::PlainWater) return false;
    if (!selectedBottleOk(inputs)) return false;
    if (inputs.shutter_closed) return false;
    if (!inputs.magic_subscribed || !inputs.vision_online) return false;
    if (!inputs.cloud_auth.mode_c_candidate) return false;
    if (isCloudVetoed(inputs.cloud_auth)) return false;
    if (inputs.cloud_auth.verdict != CloudVerdict::AuthorizePour &&
        inputs.cloud_auth.verdict != CloudVerdict::AskUserConfirm) {
        return false;
    }
    if (!isCloudAuthFresh(now_ms, inputs.cloud_auth)) return false;
    if (inputs.tof_pullaway) return false;

    // HARD INTERLOCK (DD-09): Mode C NEVER auto-fires when tray_attached == false
    // unless explicit 1-tap user screen confirm flag is set!
    if (!inputs.tray_attached && !inputs.user_screen_confirm) {
        blocked_off_tray_out = true;
        return false;
    }

    if (inputs.tray_attached) {
        if (!inputs.scale_valid || !cup_seated_ || mode_b_latched_liftoff_ || mode_c_cup_dosed_) {
            return false;
        }
    }

    // ASK_USER_CONFIRM gate (S09): 0.00 mL blind fire when uncertain (>22%), NaN, or explicitly asked.
    const bool uncertainty_high =
        !isFiniteFloat(inputs.cloud_auth.uncertainty_pct) ||
        (inputs.cloud_auth.uncertainty_pct > kModeCUncertaintyAskPct);
    const bool needs_confirm =
        (inputs.cloud_auth.verdict == CloudVerdict::AskUserConfirm) || uncertainty_high;

    if (needs_confirm) {
        if (!inputs.user_screen_confirm) {
            ask_confirm_out = true;
            return false;
        }
        const float mult = clampFloat(inputs.cloud_auth.cup_multiplier, kCupMultiplierMin,
                                      kCupMultiplierMax);
        float confirmed_ml = 0.0f;
        if (isFiniteFloat(inputs.user_confirm_target_ml) && inputs.user_confirm_target_ml > 0.0f) {
            confirmed_ml = inputs.user_confirm_target_ml;
        } else if (isFiniteFloat(inputs.cloud_auth.estimated_water_ml) &&
                   inputs.cloud_auth.estimated_water_ml > 0.0f) {
            confirmed_ml = (inputs.cloud_auth.estimated_water_ml / kRatioWaterToConc) * mult;
        }
        if (!isFiniteFloat(confirmed_ml) || !(confirmed_ml > 0.0f)) {
            ask_confirm_out = true;
            return false;
        }
        target_ml_out = clampFloat(confirmed_ml, 0.5f, kSoftMaxDoseMl);
        return true;
    }

    if (inputs.cloud_auth.verdict != CloudVerdict::AuthorizePour) return false;
    if (!isFiniteFloat(inputs.cloud_auth.is_drinkware_prob) ||
        !(inputs.cloud_auth.is_drinkware_prob >= kCloudPreAuthProbMin)) {
        return false;
    }
    if (!isFiniteFloat(inputs.cloud_auth.estimated_water_ml) ||
        !(inputs.cloud_auth.estimated_water_ml > 0.0f)) {
        return false;
    }

    const float mult =
        clampFloat(inputs.cloud_auth.cup_multiplier, kCupMultiplierMin, kCupMultiplierMax);
    target_ml_out =
        clampFloat((inputs.cloud_auth.estimated_water_ml / kRatioWaterToConc) * mult, 0.5f,
                   kSoftMaxDoseMl);
    return true;
}

PumpCommand DosingController::tick(uint32_t now_ms, const DosingInputs &inputs) {
    PumpCommand cmd;

    float dt_sec = 0.0f;
    if (has_last_tick_) {
        const uint32_t dt_ms = elapsedMs(now_ms, last_tick_ms_);
        if (dt_ms <= 5000) {
            dt_sec = static_cast<float>(dt_ms) * 0.001f;
        }
    }
    has_last_tick_ = true;
    last_tick_ms_  = now_ms;

    bool lift_off = false;
    updateScaleTracker(now_ms, dt_sec, inputs, lift_off);

    // 1. Hardware safety & V12 fault -> immediate Coast (highest priority).
    if (!inputs.hw_safety_ok || inputs.v12_fault) {
        if (state_ != DosingState::FaultCoast) {
            enterFaultCoast(StopReason::HwFault);
        }
        return cmd;
    }
    if (state_ == DosingState::FaultCoast) {
        state_ = DosingState::Idle;
    }

    // 2. Maintenance preemption (BottleLifecycle air-clear / re-prime / Cup Rinse).
    if (inputs.maintenance_active) {
        if (state_ == DosingState::Pouring) {
            enterBrake(now_ms, StopReason::MaintenancePreempt);
        }
        if (state_ != DosingState::Idle) {
            state_       = DosingState::Idle;
            active_mode_ = OperatingMode::Maintenance;
            active_pump_ = PumpChannel::None;
        }
        return cmd;
    }
    if (active_mode_ == OperatingMode::Maintenance) {
        active_mode_ = OperatingMode::Idle;
    }

    // 3. Plain Water bypass: guaranteed 0.00 mL regardless of AI, stream, scale, or button.
    // Also rebase the seated cup's scale baseline while Plain Water is active so water
    // poured in Plain Water mode NEVER triggers a retroactive Mode B pour on channel cycle!
    if (active_channel_ == ActiveChannel::PlainWater) {
        pending_preset_ml_     = 0.0f;
        awaiting_user_confirm_ = false;
        if (cup_seated_ && inputs.tray_attached && inputs.scale_valid &&
            isFiniteFloat(inputs.scale_mass_g)) {
            scale_baseline_g_   = inputs.scale_mass_g;
            scale_peak_g_       = inputs.scale_mass_g;
            scale_prev_water_g_ = 0.0f;
            max_eff_water_g_    = 0.0f;
            imp_active_         = false;
        }
        if (state_ == DosingState::Pouring) {
            enterBrake(now_ms, StopReason::PlainWaterBypass);
        }
    }

    // 4. Deterministic post-stop sequence: 15 ms Brake -> 35 ms Reverse Relaxation -> Idle.
    if (state_ == DosingState::Braking) {
        if (elapsedMs(now_ms, state_enter_ms_) < kBrakeMs) {
            cmd.channel = active_pump_;
            cmd.action  = MotorAction::Brake;
            return cmd;
        }
        state_          = DosingState::RelaxReverse;
        state_enter_ms_ = now_ms;
    }

    if (state_ == DosingState::RelaxReverse) {
        if (elapsedMs(now_ms, state_enter_ms_) < kRelaxReverseMs) {
            cmd.channel  = active_pump_;
            cmd.action   = MotorAction::Reverse;
            cmd.duty_pct = 100.0f;
            return cmd;
        }
        state_       = DosingState::Idle;
        active_mode_ = OperatingMode::Idle;
        active_pump_ = PumpChannel::None;
        return cmd;
    }

    // 5. Service active pour according to its operating mode (Stop = OR).
    if (state_ == DosingState::Pouring) {
        if (!bottleOkForPump(active_pump_, inputs)) {
            enterBrake(now_ms, StopReason::BottleDoorOpen);
            cmd.channel = active_pump_;
            cmd.action  = MotorAction::Brake;
            return cmd;
        }

        // Switching flavor channels mid-pour immediately brakes the active pump.
        if (channelToPump(active_channel_) != active_pump_) {
            enterBrake(now_ms, StopReason::UserCancelled);
            cmd.channel = active_pump_;
            cmd.action  = MotorAction::Brake;
            return cmd;
        }

        if (!isFiniteFloat(current_pour_ml_) || !(current_pour_ml_ < kSoftMaxDoseMl)) {
            enterBrake(now_ms, StopReason::SoftCapReached);
            cmd.channel = active_pump_;
            cmd.action  = MotorAction::Brake;
            return cmd;
        }

        if (active_mode_ == OperatingMode::ModeD_OfflineButton) {
            // Works offline even with shutter closed; stops on button release or preset completion.
            if (target_pour_ml_ > 0.0f) {
                const float rem = target_pour_ml_ - current_pour_ml_;
                if (rem <= 0.01f) {
                    enterBrake(now_ms, StopReason::TargetDoseReached);
                    cmd.channel = active_pump_;
                    cmd.action  = MotorAction::Brake;
                    return cmd;
                }
                const float step_ml = clampFloat(kLaminarRateMlPerSec * dt_sec, 0.0f, rem);
                addDispensed(active_pump_, step_ml);
                if (current_pour_ml_ >= target_pour_ml_ - 0.01f || current_pour_ml_ >= kSoftMaxDoseMl) {
                    enterBrake(now_ms, (current_pour_ml_ >= kSoftMaxDoseMl)
                                           ? StopReason::SoftCapReached
                                           : StopReason::TargetDoseReached);
                    cmd.channel = active_pump_;
                    cmd.action  = MotorAction::Brake;
                    return cmd;
                }
            } else {
                if (!inputs.manual_hold) {
                    enterBrake(now_ms, StopReason::ButtonReleased);
                    cmd.channel = active_pump_;
                    cmd.action  = MotorAction::Brake;
                    return cmd;
                }
                const float rem_cap = kSoftMaxDoseMl - current_pour_ml_;
                addDispensed(active_pump_, clampFloat(kLaminarRateMlPerSec * dt_sec, 0.0f, rem_cap));
                if (current_pour_ml_ >= kSoftMaxDoseMl) {
                    enterBrake(now_ms, StopReason::SoftCapReached);
                    cmd.channel = active_pump_;
                    cmd.action  = MotorAction::Brake;
                    return cmd;
                }
            }
            cmd.channel         = active_pump_;
            cmd.action          = MotorAction::ForwardPwm;
            cmd.pwm_freq_hz     = kLaminarPwmFreqHz;
            cmd.duty_pct        = kLaminarPwmDutyNomPct;
            cmd.flow_ml_per_sec = kLaminarRateMlPerSec;
            return cmd;
        }

        if (active_mode_ == OperatingMode::ModeA_LiveCoDispense) {
            // Asymmetric Stop = OR. Foam head (foam_detected / tof_foam_rise / live_color_dark)
            // and 940 nm clear-glass ToF dropout NEVER trigger an early stop!
            StopReason stop = StopReason::None;
            if (inputs.shutter_closed) {
                stop = StopReason::ShutterClosed;
            } else if (!inputs.stream_active) {
                stop = StopReason::StreamEnded;
            } else if (inputs.tof_pullaway) {
                stop = StopReason::TofPullAway;
            } else if (!inputs.magic_subscribed || !inputs.vision_online) {
                stop = StopReason::AuthTtlExpired;
            } else if (isCloudVetoed(inputs.cloud_auth) ||
                       inputs.cloud_auth.verdict != CloudVerdict::AuthorizePour ||
                       !isFiniteFloat(inputs.cloud_auth.is_drinkware_prob) ||
                       !(inputs.cloud_auth.is_drinkware_prob >= kCloudPreAuthProbMin)) {
                stop = StopReason::CloudVeto;
            } else if (!isCloudAuthFresh(now_ms, inputs.cloud_auth)) {
                stop = StopReason::AuthTtlExpired;
            }

            if (stop != StopReason::None) {
                enterBrake(now_ms, stop);
                cmd.channel = active_pump_;
                cmd.action  = MotorAction::Brake;
                return cmd;
            }

            const float tap_q =
                (isFiniteFloat(inputs.cloud_auth.tap_flow_ml_per_sec) &&
                 inputs.cloud_auth.tap_flow_ml_per_sec > 5.0f)
                    ? inputs.cloud_auth.tap_flow_ml_per_sec
                    : kDefaultTapFlowMlPerSec;
            const float rate_ml_s = clampFloat(
                (tap_q / kRatioWaterToConc) * active_multiplier_, 0.5f, kLaminarRateMlPerSec * 1.25f);
            const float rem_cap = kSoftMaxDoseMl - current_pour_ml_;
            addDispensed(active_pump_, clampFloat(rate_ml_s * dt_sec, 0.0f, rem_cap));

            if (current_pour_ml_ >= kSoftMaxDoseMl) {
                enterBrake(now_ms, StopReason::SoftCapReached);
                cmd.channel = active_pump_;
                cmd.action  = MotorAction::Brake;
                return cmd;
            }

            cmd.channel         = active_pump_;
            cmd.action          = MotorAction::ForwardPwm;
            cmd.pwm_freq_hz     = kLaminarPwmFreqHz;
            cmd.duty_pct        = computeLaminarDutyPct(rate_ml_s);
            cmd.flow_ml_per_sec = rate_ml_s;
            return cmd;
        }

        if (active_mode_ == OperatingMode::ModeB_OfflineScale ||
            active_mode_ == OperatingMode::ModeB_VisionScale) {
            // Instant -15 g lift-off cutoff (< 15 ms at 80 SPS).
            if (lift_off || !inputs.tray_attached || !inputs.scale_valid) {
                enterBrake(now_ms, StopReason::ScaleLiftOff);
                cmd.channel = active_pump_;
                cmd.action  = MotorAction::Brake;
                return cmd;
            }
            if (active_mode_ == OperatingMode::ModeB_VisionScale &&
                !inputs.shutter_closed && inputs.vision_online &&
                (isCloudAuthFresh(now_ms, inputs.cloud_auth) || inputs.cloud_auth.lease_id == 0) &&
                isCloudVetoed(inputs.cloud_auth)) {
                enterBrake(now_ms, StopReason::CloudVeto);
                cmd.channel = active_pump_;
                cmd.action  = MotorAction::Brake;
                return cmd;
            }

            // Graceful fallback: if Wi-Fi/shutter closes mid-pour, Mode B-Magic drops cleanly
            // into FREE offline Mode B-Basic so the user's cup still finishes cleanly.
            if (active_mode_ == OperatingMode::ModeB_VisionScale &&
                (inputs.shutter_closed || !inputs.vision_online)) {
                active_mode_ = OperatingMode::ModeB_OfflineScale;
            }

            target_pour_ml_ = clampFloat(
                (max_eff_water_g_ / kRatioWaterToConc) * active_multiplier_, 0.0f, kSoftMaxDoseMl);
            const float deficit_ml = target_pour_ml_ - current_pour_ml_;

            if (deficit_ml <= 0.02f) {
                if (!imp_active_) {
                    // Water stream settled & F_imp released: finish cleanly and rebase scale.
                    scale_baseline_g_   = inputs.scale_mass_g;
                    scale_peak_g_       = inputs.scale_mass_g;
                    scale_prev_water_g_ = 0.0f;
                    max_eff_water_g_    = 0.0f;
                    enterBrake(now_ms, StopReason::TargetDoseReached);
                    cmd.channel = active_pump_;
                    cmd.action  = MotorAction::Brake;
                    return cmd;
                }
                mode_b_coasting_ = true;
                return cmd;
            }

            if (mode_b_coasting_ && deficit_ml < 0.08f && imp_active_) {
                return cmd;
            }
            mode_b_coasting_ = false;

            const float rate_ml_s = kLaminarRateMlPerSec;
            const float step_ml = clampFloat(rate_ml_s * dt_sec, 0.0f, deficit_ml);
            addDispensed(active_pump_, step_ml);

            if (current_pour_ml_ >= kSoftMaxDoseMl) {
                enterBrake(now_ms, StopReason::SoftCapReached);
                cmd.channel = active_pump_;
                cmd.action  = MotorAction::Brake;
                return cmd;
            }

            cmd.channel         = active_pump_;
            cmd.action          = MotorAction::ForwardPwm;
            cmd.pwm_freq_hz     = kLaminarPwmFreqHz;
            cmd.duty_pct        = computeLaminarDutyPct(rate_ml_s);
            cmd.flow_ml_per_sec = rate_ml_s;
            return cmd;
        }

        if (active_mode_ == OperatingMode::ModeC_PreFilledMagic) {
            StopReason stop = StopReason::None;
            if (inputs.shutter_closed) {
                stop = StopReason::ShutterClosed;
            } else if (mode_c_started_on_tray_ &&
                       (lift_off || !inputs.tray_attached || !inputs.scale_valid)) {
                stop = StopReason::ScaleLiftOff;
            } else if (inputs.tof_pullaway) {
                stop = StopReason::TofPullAway;
            } else if (isCloudVetoed(inputs.cloud_auth)) {
                stop = StopReason::CloudVeto;
            }

            if (stop != StopReason::None) {
                enterBrake(now_ms, stop);
                cmd.channel = active_pump_;
                cmd.action  = MotorAction::Brake;
                return cmd;
            }

            const float rem = target_pour_ml_ - current_pour_ml_;
            if (rem <= 0.01f) {
                mode_c_cup_dosed_ = true;
                enterBrake(now_ms, StopReason::TargetDoseReached);
                cmd.channel = active_pump_;
                cmd.action  = MotorAction::Brake;
                return cmd;
            }

            const float step_ml = clampFloat(kLaminarRateMlPerSec * dt_sec, 0.0f, rem);
            addDispensed(active_pump_, step_ml);

            if (current_pour_ml_ >= target_pour_ml_ - 0.01f || current_pour_ml_ >= kSoftMaxDoseMl) {
                mode_c_cup_dosed_ = true;
                enterBrake(now_ms, (current_pour_ml_ >= kSoftMaxDoseMl)
                                       ? StopReason::SoftCapReached
                                       : StopReason::TargetDoseReached);
                cmd.channel = active_pump_;
                cmd.action  = MotorAction::Brake;
                return cmd;
            }

            cmd.channel         = active_pump_;
            cmd.action          = MotorAction::ForwardPwm;
            cmd.pwm_freq_hz     = kLaminarPwmFreqHz;
            cmd.duty_pct        = kLaminarPwmDutyNomPct;
            cmd.flow_ml_per_sec = kLaminarRateMlPerSec;
            return cmd;
        }
    }

    // 6. Idle start evaluation (Plain Water already blocked from starting).
    if (state_ == DosingState::Idle && active_channel_ != ActiveChannel::PlainWater) {
        const PumpChannel pump = channelToPump(active_channel_);

        // Priority 1: Mode D (FREE Forever Offline Button & Presets — works with shutter closed).
        if (selectedBottleOk(inputs) && (inputs.manual_hold || pending_preset_ml_ > 0.0f)) {
            const float target = inputs.manual_hold ? 0.0f : pending_preset_ml_;
            pending_preset_ml_ = 0.0f;
            beginPour(now_ms, OperatingMode::ModeD_OfflineButton, pump, target, 1.0f);
            cmd.channel         = pump;
            cmd.action          = MotorAction::ForwardPwm;
            cmd.pwm_freq_hz     = kLaminarPwmFreqHz;
            cmd.duty_pct        = kLaminarPwmDutyNomPct;
            cmd.flow_ml_per_sec = kLaminarRateMlPerSec;
            return cmd;
        }

        // Priority 2: Mode A (Live Co-Dispense).
        if (canStartModeA(now_ms, inputs)) {
            const float mult = clampFloat(inputs.cloud_auth.cup_multiplier, kCupMultiplierMin,
                                          kCupMultiplierMax);
            beginPour(now_ms, OperatingMode::ModeA_LiveCoDispense, pump, 0.0f, mult);
            const float tap_q =
                (isFiniteFloat(inputs.cloud_auth.tap_flow_ml_per_sec) &&
                 inputs.cloud_auth.tap_flow_ml_per_sec > 5.0f)
                    ? inputs.cloud_auth.tap_flow_ml_per_sec
                    : kDefaultTapFlowMlPerSec;
            const float rate_ml_s = clampFloat(
                (tap_q / kRatioWaterToConc) * mult, 0.5f, kLaminarRateMlPerSec * 1.25f);
            cmd.channel         = pump;
            cmd.action          = MotorAction::ForwardPwm;
            cmd.pwm_freq_hz     = kLaminarPwmFreqHz;
            cmd.duty_pct        = computeLaminarDutyPct(rate_ml_s);
            cmd.flow_ml_per_sec = rate_ml_s;
            return cmd;
        }

        // Priority 3: Mode B (FREE Forever Offline Scale or Magic Vision+Scale).
        bool  use_magic = false;
        float mult      = 1.0f;
        bool  vetoed    = false;
        if (canStartModeB(now_ms, inputs, use_magic, mult, vetoed)) {
            beginPour(now_ms,
                      use_magic ? OperatingMode::ModeB_VisionScale
                                : OperatingMode::ModeB_OfflineScale,
                      pump, 0.0f, mult);
            cmd.channel         = pump;
            cmd.action          = MotorAction::ForwardPwm;
            cmd.pwm_freq_hz     = kLaminarPwmFreqHz;
            cmd.duty_pct        = kLaminarPwmDutyNomPct;
            cmd.flow_ml_per_sec = kLaminarRateMlPerSec;
            return cmd;
        }
        if (vetoed) {
            last_stop_reason_ = StopReason::CloudVeto;
            return cmd;
        }

        // Priority 4: Mode C (Pre-Filled Magic — NEVER auto-fires off-tray!).
        float mode_c_target  = 0.0f;
        bool  ask_confirm    = false;
        bool  blocked_off    = false;
        if (canStartModeC(now_ms, inputs, mode_c_target, ask_confirm, blocked_off)) {
            mode_c_started_on_tray_ = inputs.tray_attached;
            beginPour(now_ms, OperatingMode::ModeC_PreFilledMagic, pump, mode_c_target, 1.0f);
            cmd.channel         = pump;
            cmd.action          = MotorAction::ForwardPwm;
            cmd.pwm_freq_hz     = kLaminarPwmFreqHz;
            cmd.duty_pct        = kLaminarPwmDutyNomPct;
            cmd.flow_ml_per_sec = kLaminarRateMlPerSec;
            return cmd;
        }
        awaiting_user_confirm_   = ask_confirm;
        mode_c_blocked_off_tray_ = blocked_off;
        if (isCloudVetoed(inputs.cloud_auth) &&
            (inputs.stream_active || inputs.cloud_auth.mode_c_candidate)) {
            last_stop_reason_ = StopReason::CloudVeto;
        }
    }

    return cmd;
}

}  // namespace companion_policy
