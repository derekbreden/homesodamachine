#pragma once

#include <stdint.h>

#include "companion_config.h"

// Deterministic real-time dosing state machine for Home Soda Machine Companion.
// Pure C++11 with zero Arduino dependencies. Enforces Plain Water bypass,
// Mode A (Start=AND / Stop=OR, foam immunity), Mode B-Basic (free offline scale
// with F_imp reserve & -15 g lift-off), Mode B-Magic (vision + scale), Mode C
// (hard tray-only interlock & ASK_USER_CONFIRM gate), Mode D (free offline
// physical button even with privacy shutter closed), and 15 ms brake + 35 ms
// reverse pressure-relaxation cutoff.
namespace companion_policy {

enum class DosingState : uint8_t {
    Idle         = 0,
    Pouring      = 1,
    Braking      = 2,  // 15 ms DRV8870 active brake (IN1=1, IN2=1)
    RelaxReverse = 3,  // 35 ms DRV8870 elastic pressure-relaxation pulse (IN1=0, IN2=1)
    FaultCoast   = 4,  // Immediate coast-off on hardware safety / V12 fault
};

enum class StopReason : uint8_t {
    None               = 0,
    StreamEnded        = 1,
    TofPullAway        = 2,
    ScaleLiftOff       = 3,
    CloudVeto          = 4,
    AuthTtlExpired     = 5,
    SoftCapReached     = 6,
    HwFault            = 7,
    ShutterClosed      = 8,
    BottleDoorOpen     = 9,
    PlainWaterBypass   = 10,
    TargetDoseReached  = 11,
    ButtonReleased     = 12,
    UserCancelled      = 13,
    MaintenancePreempt = 14,
};

struct CloudAuthLease {
    uint32_t     lease_id;
    uint32_t     issued_at_ms;
    uint16_t     ttl_ms;
    CloudVerdict verdict;
    TrapKind     trap;
    float        is_drinkware_prob;
    float        uncertainty_pct;
    float        estimated_water_ml;
    float        cup_multiplier;
    float        tap_flow_ml_per_sec;
    bool         hand_holding_vessel;
    bool         bare_hand_only;
    bool         already_flavored;
    bool         foam_detected;
    bool         mode_c_candidate;

    CloudAuthLease();
};

struct DosingInputs {
    bool           bottle_a_ok;
    bool           bottle_b_ok;
    bool           shutter_closed;
    bool           hw_safety_ok;
    bool           v12_fault;
    bool           maintenance_active;
    bool           tray_attached;
    bool           scale_valid;
    float          scale_mass_g;
    bool           magic_subscribed;
    bool           vision_online;
    bool           stream_active;
    bool           tof_pullaway;
    bool           tof_clear_glass_dropout;
    bool           tof_foam_rise;
    bool           live_color_dark;
    bool           manual_hold;
    bool           user_screen_confirm;
    float          user_confirm_target_ml;
    CloudAuthLease cloud_auth;

    DosingInputs();
};

struct PumpCommand {
    PumpChannel channel;
    MotorAction action;
    uint32_t    pwm_freq_hz;
    float       duty_pct;
    float       flow_ml_per_sec;

    PumpCommand();
};

enum class ButtonEvent : uint8_t {
    None          = 0,
    ShortTapCycle = 1,
    HoldStarted   = 2,
    HoldReleased  = 3,
};

// Debounces the physical front tactile switch (GPIO21) and separates short tap
// (<250 ms: cycles Flavor A -> Plain Water -> Flavor B) from press-and-hold
// (>=250 ms: Mode D offline dispense).
class ManualButtonHandler {
public:
    ManualButtonHandler();
    void        reset();
    ButtonEvent update(uint32_t now_ms, bool raw_pressed);
    bool        pressed() const { return stable_pressed_; }
    bool        holding() const { return holding_; }

private:
    bool     raw_last_;
    bool     stable_pressed_;
    bool     holding_;
    uint32_t raw_changed_ms_;
    uint32_t press_start_ms_;
};

// Mode C ice-void water volume equation:
// V_water = (M_gross - M_tare) * phi_liq / (phi_liq + (1 - phi_liq) * rho_ice)
float computeIceVoidWaterMl(float gross_g, float tare_g, float phi_liq);

// Computes laminar 20 kHz PWM duty cycle for a target concentrate flow rate.
float computeLaminarDutyPct(float target_ml_per_sec);

// Returns true iff the cloud auth lease is within TTL (clamped to <= kAuthTtlMs).
bool isCloudAuthFresh(uint32_t now_ms, const CloudAuthLease &auth);

// Returns true iff the cloud lease explicitly carries a negative trap or veto.
bool isCloudVetoed(const CloudAuthLease &auth);

class DosingController {
public:
    DosingController();

    void reset();

    // Channel selection (Plain Water guarantees 0.00 mL across all modes).
    void          setActiveChannel(ActiveChannel ch);
    ActiveChannel cycleActiveChannel();
    ActiveChannel activeChannel() const { return active_channel_; }

    // Manual Mode D preset shot (5 / 12 / 18 / 24 mL, clamped to kSoftMaxDoseMl).
    bool requestManualPresetShot(float ml);
    void cancelManualPresetShot();

    // Clears a pending Mode C ASK_USER_CONFIRM prompt (e.g., user tapped Cancel).
    void dismissUserConfirm();

    // Advances the deterministic state machine and returns the pump command.
    PumpCommand tick(uint32_t now_ms, const DosingInputs &inputs);

    // State inspection for telemetry, display rendering, and host verification.
    DosingState   state() const { return state_; }
    OperatingMode activeMode() const { return active_mode_; }
    StopReason    lastStopReason() const { return last_stop_reason_; }
    float         currentPourMl() const { return current_pour_ml_; }
    float         lastCompletedPourMl() const { return last_completed_pour_ml_; }
    float         targetPourMl() const { return target_pour_ml_; }
    float         totalDispensedMl(PumpChannel ch) const;
    uint32_t      pourCount() const { return pour_count_; }
    bool          awaitingUserConfirm() const { return awaiting_user_confirm_; }
    bool          modeCBlockedOffTray() const { return mode_c_blocked_off_tray_; }
    bool          cupSeated() const { return cup_seated_; }
    float         scaleBaselineG() const { return scale_baseline_g_; }
    float         scaleEffectiveWaterG() const { return max_eff_water_g_; }

private:
    bool selectedBottleOk(const DosingInputs &inputs) const;
    static bool bottleOkForPump(PumpChannel pump, const DosingInputs &inputs);
    bool canStartModeA(uint32_t now_ms, const DosingInputs &inputs) const;
    bool canStartModeB(uint32_t now_ms, const DosingInputs &inputs, bool &use_magic_out,
                       float &mult_out, bool &vetoed_out) const;
    bool canStartModeC(uint32_t now_ms, const DosingInputs &inputs, float &target_ml_out,
                       bool &ask_confirm_out, bool &blocked_off_tray_out) const;
    void updateScaleTracker(uint32_t now_ms, float dt_sec, const DosingInputs &inputs,
                            bool &lift_off_out);
    void beginPour(uint32_t now_ms, OperatingMode mode, PumpChannel pump, float target_ml,
                   float multiplier);
    void enterBrake(uint32_t now_ms, StopReason reason);
    void enterFaultCoast(StopReason reason);
    void addDispensed(PumpChannel ch, float ml);

    ActiveChannel active_channel_;
    DosingState   state_;
    OperatingMode active_mode_;
    PumpChannel   active_pump_;
    StopReason    last_stop_reason_;

    bool     has_last_tick_;
    uint32_t last_tick_ms_;
    uint32_t state_enter_ms_;
    uint32_t pour_start_ms_;

    float    current_pour_ml_;
    float    last_completed_pour_ml_;
    float    target_pour_ml_;
    float    active_multiplier_;
    float    pending_preset_ml_;
    float    total_dispensed_ml_[2];
    uint32_t pour_count_;

    // Scale tray state (Mode B & Mode C lift-off / F_imp tracking).
    bool     cup_seated_;
    bool     scale_prev_valid_;
    float    scale_prev_g_;
    float    scale_prev_water_g_;
    float    scale_baseline_g_;
    float    scale_peak_g_;
    uint32_t scale_stable_since_ms_;
    uint32_t scale_last_rise_ms_;
    bool     imp_active_;
    float    max_eff_water_g_;
    bool     mode_b_latched_liftoff_;
    bool     mode_b_coasting_;

    // Mode C interlock flags.
    bool     mode_c_cup_dosed_;
    bool     mode_c_started_on_tray_;
    bool     awaiting_user_confirm_;
    bool     mode_c_blocked_off_tray_;
};

}  // namespace companion_policy
