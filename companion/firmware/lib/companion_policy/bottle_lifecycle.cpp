#include "bottle_lifecycle.h"

#include <math.h>

namespace companion_policy {

BottleState::BottleState()
    : flavor(FlavorKind::DietMountainDew),
      door_closed(true),
      remaining_ml(kDefaultBottleMl),
      line_air_cleared(false),
      needs_post_idle_preprime(false),
      age_sec(0),
      idle_sec(0),
      since_rinse_sec(0),
      arrhenius_equiv_23c_sec(0.0),
      degree_c_hours(0.0),
      alert(FreshnessAlert::Fresh),
      rinse_due(false),
      low_bottle(false),
      empty_bottle(false) {}

double pepsiZeroArrheniusFactor(float bay_temp_c) {
    float t_c = bay_temp_c;
    if (t_c < 0.0f) t_c = 0.0f;
    if (t_c > 60.0f) t_c = 60.0f;
    const double t_ref_k = static_cast<double>(kPepsiZeroRefTempC) + 273.15;
    const double t_cur_k = static_cast<double>(t_c) + 273.15;
    const double exponent =
        static_cast<double>(kPepsiZeroArrheniusEaOverR) * ((1.0 / t_ref_k) - (1.0 / t_cur_k));
    return exp(exponent);
}

BottleLifecycle::BottleLifecycle() { reset(); }

int BottleLifecycle::channelIdx(PumpChannel ch) {
    if (ch == PumpChannel::A) return 0;
    if (ch == PumpChannel::B) return 1;
    return -1;
}

void BottleLifecycle::reset() {
    bottles_[0] = BottleState();
    bottles_[1] = BottleState();
    bottles_[0].flavor = FlavorKind::DietMountainDew;
    bottles_[1].flavor = FlavorKind::PepsiZeroSugar;
    doors_initialized_ = false;
    maint_action_      = MaintenanceAction::None;
    maint_channel_     = PumpChannel::None;
    maint_start_ms_    = 0;
    rinse_aborting_    = false;
    for (int i = 0; i < 2; ++i) {
        queued_air_clear_[i] = false;
        queued_reprime_[i]   = false;
        air_clear_count_[i]  = 0;
        reprime_count_[i]    = 0;
        rinse_count_[i]      = 0;
        refreshAlerts(i);
    }
}

void BottleLifecycle::installBottle(PumpChannel ch, FlavorKind flavor, float initial_ml) {
    const int idx = channelIdx(ch);
    if (idx < 0) return;
    BottleState &b = bottles_[idx];
    b.flavor                   = flavor;
    b.remaining_ml             = (initial_ml > 0.0f) ? initial_ml : kDefaultBottleMl;
    b.age_sec                  = 0;
    b.idle_sec                 = 0;
    b.since_rinse_sec          = 0;
    b.arrhenius_equiv_23c_sec  = 0.0;
    b.degree_c_hours           = 0.0;
    b.needs_post_idle_preprime = false;
    refreshAlerts(idx);
}

void BottleLifecycle::setFlavorKind(PumpChannel ch, FlavorKind flavor) {
    const int idx = channelIdx(ch);
    if (idx < 0) return;
    bottles_[idx].flavor = flavor;
    refreshAlerts(idx);
}

void BottleLifecycle::recordDispense(PumpChannel ch, float dispensed_ml) {
    const int idx = channelIdx(ch);
    if (idx < 0 || dispensed_ml <= 0.0f) return;
    BottleState &b = bottles_[idx];
    b.remaining_ml -= dispensed_ml;
    if (b.remaining_ml < 0.0f) b.remaining_ml = 0.0f;
    b.idle_sec                 = 0;
    b.line_air_cleared         = false;
    b.needs_post_idle_preprime = false;
    refreshAlerts(idx);
}

RinseStartResult BottleLifecycle::startCupRinse(PumpChannel ch, bool ble_proximity_verified,
                                                uint32_t now_ms, bool hw_safety_ok) {
    const int idx = channelIdx(ch);
    if (idx < 0) return RinseStartResult::InvalidChannel;
    if (!ble_proximity_verified) return RinseStartResult::BleProximityRequired;
    if (!hw_safety_ok) return RinseStartResult::HwFault;
    if (!bottles_[idx].door_closed) return RinseStartResult::DoorOpen;
    if (maint_action_ != MaintenanceAction::None) return RinseStartResult::Busy;

    rinse_aborting_ = false;
    startMaintenance(ch, MaintenanceAction::CupRinseForward, now_ms);
    return RinseStartResult::Started;
}

void BottleLifecycle::abortCupRinse(uint32_t now_ms) {
    if (maint_action_ == MaintenanceAction::CupRinseForward ||
        maint_action_ == MaintenanceAction::CupRinseSettlePause ||
        maint_action_ == MaintenanceAction::CupRinseAirClear) {
        rinse_aborting_ = true;
        maint_action_   = MaintenanceAction::CupRinseBrake;
        maint_start_ms_ = now_ms;
    }
}

void BottleLifecycle::startMaintenance(PumpChannel ch, MaintenanceAction action, uint32_t now_ms) {
    maint_channel_  = ch;
    maint_action_   = action;
    maint_start_ms_ = now_ms;
}

void BottleLifecycle::refreshAlerts(int idx) {
    BottleState &b = bottles_[idx];
    const float pct = (b.remaining_ml / kDefaultBottleMl) * 100.0f;
    b.low_bottle   = (pct <= kLowBottleWarnPct);
    b.empty_bottle = (b.remaining_ml <= kEmptyBottleFloorMl);

    b.alert     = FreshnessAlert::Fresh;
    b.rinse_due = false;

    const double age_days = static_cast<double>(b.age_sec) / static_cast<double>(kSecondsPerDay);
    const double rinse_days =
        static_cast<double>(b.since_rinse_sec) / static_cast<double>(kSecondsPerDay);

    switch (b.flavor) {
        case FlavorKind::DietMountainDew:
            if (age_days >= static_cast<double>(kDietMtnDewSwapDays)) {
                b.alert = FreshnessAlert::SwapRecommended;
            } else if (age_days >= static_cast<double>(kDietMtnDewAmberDays)) {
                b.alert = FreshnessAlert::AmberNudge;
            }
            break;

        case FlavorKind::PepsiZeroSugar: {
            const double equiv_days =
                b.arrhenius_equiv_23c_sec / static_cast<double>(kSecondsPerDay);
            if (equiv_days >= static_cast<double>(kPepsiZeroSwapEquivDays)) {
                b.alert = FreshnessAlert::SwapRecommended;
            } else if (equiv_days >= static_cast<double>(kPepsiZeroAmberEquivDays)) {
                b.alert = FreshnessAlert::AmberNudge;
            }
            break;
        }

        case FlavorKind::DietPepsi:
        case FlavorKind::GenericZeroSugar:
            if (age_days >= static_cast<double>(kDietPepsiFreshnessDays)) {
                b.alert = FreshnessAlert::AmberNudge;
            }
            break;

        case FlavorKind::FullSugarSyrup:
            if (rinse_days >= static_cast<double>(kFullSugarRinseDays)) {
                b.rinse_due = true;
                b.alert     = FreshnessAlert::RinseReminder;
            } else if (age_days >= static_cast<double>(kDietPepsiFreshnessDays)) {
                b.alert = FreshnessAlert::AmberNudge;
            }
            break;
    }
}

PumpCommand BottleLifecycle::tick(uint32_t now_ms, uint64_t dt_sec, bool door_a_closed,
                                  bool door_b_closed, float bay_temp_c, bool hw_safety_ok,
                                  bool v12_fault) {
    PumpCommand cmd;
    const bool doors[2] = {door_a_closed, door_b_closed};

    if (!doors_initialized_) {
        bottles_[0].door_closed = doors[0];
        bottles_[1].door_closed = doors[1];
        doors_initialized_      = true;
    }

    // 1. Advance freshness timers & detect door transitions.
    const double arrhenius_k = pepsiZeroArrheniusFactor(bay_temp_c);
    for (int i = 0; i < 2; ++i) {
        BottleState &b = bottles_[i];
        if (dt_sec > 0) {
            b.age_sec += dt_sec;
            b.idle_sec += dt_sec;
            b.since_rinse_sec += dt_sec;
            b.degree_c_hours += (static_cast<double>(bay_temp_c) * static_cast<double>(dt_sec)) / 3600.0;
            b.arrhenius_equiv_23c_sec += static_cast<double>(dt_sec) * arrhenius_k;
            refreshAlerts(i);
        }

        // Bay door Hall edge detection:
        // Open -> automatic 1.5 s reverse air-clear; Close -> automatic 0.9 s quiet re-prime.
        if (b.door_closed && !doors[i]) {
            b.door_closed        = false;
            queued_reprime_[i]   = false;
            queued_air_clear_[i] = true;
            // Abort any active Cup Rinse phase on this channel if its door opens.
            if (maint_channel_ == (i == 0 ? PumpChannel::A : PumpChannel::B) &&
                (maint_action_ == MaintenanceAction::CupRinseForward ||
                 maint_action_ == MaintenanceAction::CupRinseBrake ||
                 maint_action_ == MaintenanceAction::CupRinseSettlePause ||
                 maint_action_ == MaintenanceAction::CupRinseAirClear)) {
                rinse_aborting_ = false;
                maint_action_   = MaintenanceAction::None;
                maint_channel_  = PumpChannel::None;
            }
        } else if (!b.door_closed && doors[i]) {
            b.door_closed      = true;
            queued_reprime_[i] = true;
        }

        // 48 h stagnant-line automatic reverse air-clear (skip if already running on this channel).
        const PumpChannel ch_i = (i == 0) ? PumpChannel::A : PumpChannel::B;
        const bool already_clearing =
            (maint_channel_ == ch_i) &&
            (maint_action_ == MaintenanceAction::IdleAirClear ||
             maint_action_ == MaintenanceAction::DoorAirClear);
        if (b.door_closed && !b.line_air_cleared && !already_clearing &&
            b.idle_sec >= kStagnantIdleSec) {
            queued_air_clear_[i] = true;
        }
    }

    // 2. Hardware fault aborts any running maintenance command immediately.
    if (!hw_safety_ok || v12_fault) {
        maint_action_  = MaintenanceAction::None;
        maint_channel_ = PumpChannel::None;
        return cmd;
    }

    // 3. Service active maintenance phase.
    if (maint_action_ != MaintenanceAction::None) {
        const int idx = channelIdx(maint_channel_);
        const uint32_t elapsed = elapsedMs(now_ms, maint_start_ms_);

        switch (maint_action_) {
            case MaintenanceAction::DoorAirClear:
            case MaintenanceAction::IdleAirClear:
                if (elapsed < kAirClearReverseMs) {
                    cmd.channel  = maint_channel_;
                    cmd.action   = MotorAction::Reverse;
                    cmd.duty_pct = 100.0f;
                    return cmd;
                }
                if (idx >= 0) {
                    bottles_[idx].line_air_cleared = true;
                    queued_air_clear_[idx]         = false;
                    if (maint_action_ == MaintenanceAction::IdleAirClear) {
                        bottles_[idx].needs_post_idle_preprime = true;
                    }
                    air_clear_count_[idx]++;
                }
                maint_action_  = MaintenanceAction::None;
                maint_channel_ = PumpChannel::None;
                break;

            case MaintenanceAction::DoorReprime:
                if (idx >= 0 && !bottles_[idx].door_closed) {
                    maint_action_  = MaintenanceAction::None;
                    maint_channel_ = PumpChannel::None;
                    break;
                }
                if (elapsed < kReprimeForwardMs) {
                    cmd.channel         = maint_channel_;
                    cmd.action          = MotorAction::ForwardPwm;
                    cmd.pwm_freq_hz     = kLaminarPwmFreqHz;
                    cmd.duty_pct        = kLaminarPwmDutyNomPct;
                    cmd.flow_ml_per_sec = kLaminarRateMlPerSec;
                    return cmd;
                }
                if (idx >= 0) {
                    bottles_[idx].line_air_cleared         = false;
                    bottles_[idx].needs_post_idle_preprime = false;
                    bottles_[idx].idle_sec                 = 0;
                    reprime_count_[idx]++;
                }
                maint_action_  = MaintenanceAction::None;
                maint_channel_ = PumpChannel::None;
                break;

            case MaintenanceAction::CupRinseForward:
                if (elapsed < kRinseMaxMs) {
                    cmd.channel         = maint_channel_;
                    cmd.action          = MotorAction::ForwardPwm;
                    cmd.pwm_freq_hz     = kLaminarPwmFreqHz;
                    cmd.duty_pct        = 100.0f;
                    cmd.flow_ml_per_sec = kRinseRateMlPerSec;
                    return cmd;
                }
                maint_action_   = MaintenanceAction::CupRinseBrake;
                maint_start_ms_ = now_ms;
                cmd.channel     = maint_channel_;
                cmd.action      = MotorAction::Brake;
                return cmd;

            case MaintenanceAction::CupRinseBrake:
                if (elapsed < kBrakeMs) {
                    cmd.channel = maint_channel_;
                    cmd.action  = MotorAction::Brake;
                    return cmd;
                }
                if (rinse_aborting_) {
                    rinse_aborting_ = false;
                    maint_action_   = MaintenanceAction::None;
                    maint_channel_  = PumpChannel::None;
                    return cmd;
                }
                maint_action_   = MaintenanceAction::CupRinseSettlePause;
                maint_start_ms_ = now_ms;
                return cmd;

            case MaintenanceAction::CupRinseSettlePause:
                // Hold coast for kHwWatchdogIdleResetMs (3.0 s) so the ATtiny202
                // cumulative ON-time supervisor cleanly resets before 2.0 s reverse clear.
                if (elapsed < kHwWatchdogIdleResetMs) {
                    return cmd;
                }
                maint_action_   = MaintenanceAction::CupRinseAirClear;
                maint_start_ms_ = now_ms;
                cmd.channel     = maint_channel_;
                cmd.action      = MotorAction::Reverse;
                cmd.duty_pct    = 100.0f;
                return cmd;

            case MaintenanceAction::CupRinseAirClear:
                if (elapsed < kRinseAirClearMs) {
                    cmd.channel  = maint_channel_;
                    cmd.action   = MotorAction::Reverse;
                    cmd.duty_pct = 100.0f;
                    return cmd;
                }
                if (idx >= 0) {
                    bottles_[idx].since_rinse_sec  = 0;
                    bottles_[idx].line_air_cleared = true;
                    rinse_count_[idx]++;
                    refreshAlerts(idx);
                }
                maint_action_  = MaintenanceAction::None;
                maint_channel_ = PumpChannel::None;
                break;

            case MaintenanceAction::None:
                break;
        }
    }

    // 4. Start any queued maintenance action (air-clear has priority over re-prime).
    for (int i = 0; i < 2; ++i) {
        const PumpChannel ch = (i == 0) ? PumpChannel::A : PumpChannel::B;
        if (queued_air_clear_[i]) {
            queued_air_clear_[i] = false;
            const MaintenanceAction act =
                bottles_[i].door_closed ? MaintenanceAction::IdleAirClear
                                        : MaintenanceAction::DoorAirClear;
            startMaintenance(ch, act, now_ms);
            cmd.channel  = ch;
            cmd.action   = MotorAction::Reverse;
            cmd.duty_pct = 100.0f;
            return cmd;
        }
        if (queued_reprime_[i] && bottles_[i].door_closed) {
            queued_reprime_[i] = false;
            startMaintenance(ch, MaintenanceAction::DoorReprime, now_ms);
            cmd.channel         = ch;
            cmd.action          = MotorAction::ForwardPwm;
            cmd.pwm_freq_hz     = kLaminarPwmFreqHz;
            cmd.duty_pct        = kLaminarPwmDutyNomPct;
            cmd.flow_ml_per_sec = kLaminarRateMlPerSec;
            return cmd;
        }
    }

    return cmd;
}

const BottleState &BottleLifecycle::bottle(PumpChannel ch) const {
    const int idx = channelIdx(ch);
    return bottles_[(idx == 1) ? 1 : 0];
}

uint8_t BottleLifecycle::remainingPct(PumpChannel ch) const {
    const BottleState &b = bottle(ch);
    float pct = (b.remaining_ml / kDefaultBottleMl) * 100.0f;
    if (pct < 0.0f) pct = 0.0f;
    if (pct > 100.0f) pct = 100.0f;
    return static_cast<uint8_t>(pct + 0.5f);
}

uint32_t BottleLifecycle::airClearCount(PumpChannel ch) const {
    const int idx = channelIdx(ch);
    return (idx >= 0) ? air_clear_count_[idx] : 0;
}

uint32_t BottleLifecycle::reprimeCount(PumpChannel ch) const {
    const int idx = channelIdx(ch);
    return (idx >= 0) ? reprime_count_[idx] : 0;
}

uint32_t BottleLifecycle::rinseCount(PumpChannel ch) const {
    const int idx = channelIdx(ch);
    return (idx >= 0) ? rinse_count_[idx] : 0;
}

}  // namespace companion_policy
