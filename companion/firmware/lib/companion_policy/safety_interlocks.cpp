#include "safety_interlocks.h"

#include <string.h>

namespace companion_policy {

HwFaultEntry::HwFaultEntry()
    : timestamp_ms(0), kind(HwFaultKind::None), channel(PumpChannel::None), v12_mv(0) {}

SafetyInputs::SafetyInputs()
    : shutter_closed(false),
      cloud_paused(false),
      tray_hall_detected(false),
      pogo_fault_n(true),
      hw_safety_fb(true),
      v12_adc_mv(1091) {}  // 1091 mV * 11 = 12001 mV nominal

SafetyOutputs::SafetyOutputs()
    : cm4_pwr_en(false),
      cm4_rail_active(false),
      pogo_pwr_en(false),
      pogo_rail_active(false),
      wdt_heartbeat(false),
      hw_safety_ok(true),
      v12_fault(false),
      v12_mv(kV12NominalMv),
      v12_state(V12State::Nominal),
      pogo_state(PogoState::Detached) {}

uint16_t adcMvToV12Mv(uint16_t adc_mv) {
    const float mv = static_cast<float>(adc_mv) * kV12DividerRatio;
    if (mv <= 0.0f) return 0;
    if (mv >= 65535.0f) return 65535;
    return static_cast<uint16_t>(mv + 0.5f);
}

// ── SafetyInterlocks ──────────────────────────────────────────────────────

SafetyInterlocks::SafetyInterlocks() { reset(); }

void SafetyInterlocks::reset() {
    wdt_initialized_      = false;
    wdt_level_            = false;
    wdt_last_toggle_ms_   = 0;
    pogo_state_           = PogoState::Detached;
    pogo_fault_ms_        = 0;
    pogo_retry_count_     = 0;
    pogo_fault_count_     = 0;
    v12_state_            = V12State::Nominal;
    prev_hw_safety_fb_    = true;
    hw_safety_drop_count_ = 0;
    fault_head_           = 0;
    fault_count_          = 0;
    total_faults_         = 0;
    for (uint8_t i = 0; i < kHwFaultLogCapacity; ++i) {
        fault_log_[i] = HwFaultEntry();
    }
}

void SafetyInterlocks::logFault(uint32_t now_ms, HwFaultKind kind, PumpChannel ch,
                                uint16_t v12_mv) {
    HwFaultEntry entry;
    entry.timestamp_ms = now_ms;
    entry.kind         = kind;
    entry.channel      = ch;
    entry.v12_mv       = v12_mv;

    fault_log_[fault_head_] = entry;
    fault_head_             = static_cast<uint8_t>((fault_head_ + 1) % kHwFaultLogCapacity);
    if (fault_count_ < kHwFaultLogCapacity) {
        fault_count_++;
    }
    total_faults_++;
}

HwFaultEntry SafetyInterlocks::faultLogEntry(uint8_t index_newest_first) const {
    if (index_newest_first >= fault_count_) {
        return HwFaultEntry();
    }
    const int pos = (static_cast<int>(fault_head_) - 1 - static_cast<int>(index_newest_first) +
                     static_cast<int>(kHwFaultLogCapacity) * 2) %
                    static_cast<int>(kHwFaultLogCapacity);
    return fault_log_[pos];
}

bool SafetyInterlocks::serviceHeartbeat(uint32_t now_ms) {
    if (!wdt_initialized_) {
        wdt_initialized_    = true;
        wdt_last_toggle_ms_ = now_ms;
        wdt_level_          = true;
        return wdt_level_;
    }
    if (elapsedMs(now_ms, wdt_last_toggle_ms_) >= kWdtHeartbeatHalfPeriodMs) {
        wdt_level_          = !wdt_level_;
        wdt_last_toggle_ms_ = now_ms;
    }
    return wdt_level_;
}

SafetyOutputs SafetyInterlocks::tick(uint32_t now_ms, const SafetyInputs &inputs,
                                     PumpChannel active_pump) {
    SafetyOutputs out;
    out.wdt_heartbeat = serviceHeartbeat(now_ms);

    // 1. V12_DIV_ADC brownout / overvoltage guard with hysteresis.
    const uint16_t v12_mv = adcMvToV12Mv(inputs.v12_adc_mv);
    out.v12_mv            = v12_mv;
    const V12State prev_v12 = v12_state_;

    switch (v12_state_) {
        case V12State::Nominal:
            if (v12_mv < kV12BrownoutTripMv) {
                v12_state_ = V12State::Brownout;
            } else if (v12_mv > kV12OvervoltTripMv) {
                v12_state_ = V12State::Overvoltage;
            }
            break;
        case V12State::Brownout:
            if (v12_mv >= kV12BrownoutRecoverMv) {
                v12_state_ = (v12_mv > kV12OvervoltTripMv) ? V12State::Overvoltage
                                                           : V12State::Nominal;
            }
            break;
        case V12State::Overvoltage:
            if (v12_mv <= kV12OvervoltRecoverMv) {
                v12_state_ = (v12_mv < kV12BrownoutTripMv) ? V12State::Brownout
                                                           : V12State::Nominal;
            }
            break;
    }

    if (v12_state_ != prev_v12) {
        if (v12_state_ == V12State::Brownout) {
            logFault(now_ms, HwFaultKind::V12Brownout, active_pump, v12_mv);
        } else if (v12_state_ == V12State::Overvoltage) {
            logFault(now_ms, HwFaultKind::V12Overvoltage, active_pump, v12_mv);
        }
    }
    out.v12_state = v12_state_;
    out.v12_fault = (v12_state_ != V12State::Nominal);

    // 2. HW_SAFETY_FB falling-edge latch logging.
    if (prev_hw_safety_fb_ && !inputs.hw_safety_fb) {
        hw_safety_drop_count_++;
        logFault(now_ms, HwFaultKind::SafetyFbDropped, active_pump, v12_mv);
    }
    prev_hw_safety_fb_ = inputs.hw_safety_fb;
    out.hw_safety_ok   = inputs.hw_safety_fb;

    // 3. Hardware Privacy Shutter & 5V_CM4 power gating.
    // Hardware AND gate guarantees 5V_CM4 = 0.0 V whenever shutter_closed == true.
    out.cm4_pwr_en      = (!inputs.shutter_closed && !inputs.cloud_paused && !out.v12_fault);
    out.cm4_rail_active = (out.cm4_pwr_en && !inputs.shutter_closed);

    // 4. Hall-gated 0.000 V dead-rail pogo power (TRAY_HALL_DET && !POGO_FAULT_N).
    const bool pogo_short = !inputs.pogo_fault_n;
    if (!inputs.tray_hall_detected) {
        // Tray removed: strictly 0.000 V on base pads; detaching clears any wet latch.
        pogo_state_       = PogoState::Detached;
        pogo_retry_count_ = 0;
    } else if (out.v12_fault) {
        pogo_state_ = PogoState::FaultCooldown;
        pogo_fault_ms_ = now_ms;
    } else {
        switch (pogo_state_) {
            case PogoState::Detached:
                if (pogo_short) {
                    pogo_state_ = PogoState::FaultCooldown;
                    pogo_fault_ms_ = now_ms;
                    pogo_retry_count_ = 1;
                    pogo_fault_count_++;
                    logFault(now_ms, HwFaultKind::PogoShort, PumpChannel::None, v12_mv);
                } else {
                    pogo_state_ = PogoState::Powered;
                }
                break;

            case PogoState::Powered:
                if (pogo_short) {
                    pogo_fault_ms_ = now_ms;
                    pogo_retry_count_++;
                    pogo_fault_count_++;
                    logFault(now_ms, HwFaultKind::PogoShort, PumpChannel::None, v12_mv);
                    pogo_state_ = (pogo_retry_count_ >= kPogoMaxFaultRetries)
                                      ? PogoState::FaultLatched
                                      : PogoState::FaultCooldown;
                }
                break;

            case PogoState::FaultCooldown:
                if (elapsedMs(now_ms, pogo_fault_ms_) >= kPogoShortRetryDelayMs && !pogo_short) {
                    pogo_state_ = PogoState::Powered;
                }
                break;

            case PogoState::FaultLatched:
                // Remains 0.000 V until user detaches and wipes the tray.
                break;
        }
    }

    out.pogo_state       = pogo_state_;
    out.pogo_pwr_en      = (pogo_state_ == PogoState::Powered);
    out.pogo_rail_active = (out.pogo_pwr_en && inputs.tray_hall_detected && !pogo_short);
    return out;
}

// ── AttinySupervisorModel ─────────────────────────────────────────────────

AttinySupervisorModel::AttinySupervisorModel() { reset(); }

void AttinySupervisorModel::reset() {
    on_ms_[0]  = 0.0;
    on_ms_[1]  = 0.0;
    off_ms_[0] = kHwWatchdogIdleResetMs;
    off_ms_[1] = kHwWatchdogIdleResetMs;
    tripped_   = false;
}

void AttinySupervisorModel::tick(uint32_t dt_ms, const PumpCommand &cmd) {
    if (tripped_ || dt_ms == 0) return;

    const bool motor_on[2] = {
        (cmd.channel == PumpChannel::A) &&
            (cmd.action == MotorAction::ForwardPwm || cmd.action == MotorAction::Reverse),
        (cmd.channel == PumpChannel::B) &&
            (cmd.action == MotorAction::ForwardPwm || cmd.action == MotorAction::Reverse),
    };

    double duty_frac = 1.0;
    if (cmd.action == MotorAction::ForwardPwm) {
        duty_frac = static_cast<double>(cmd.duty_pct) * 0.01;
        if (duty_frac < 0.0) duty_frac = 0.0;
        if (duty_frac > 1.0) duty_frac = 1.0;
    }

    for (int i = 0; i < 2; ++i) {
        if (motor_on[i]) {
            on_ms_[i] += static_cast<double>(dt_ms) * duty_frac;
            off_ms_[i] = 0;
            if (on_ms_[i] >= static_cast<double>(kHwWatchdogCeilingMs)) {
                tripped_ = true;
            }
        } else {
            off_ms_[i] += dt_ms;
            if (off_ms_[i] >= kHwWatchdogIdleResetMs) {
                on_ms_[i]  = 0.0;
                off_ms_[i] = kHwWatchdogIdleResetMs;
            }
        }
    }
}

uint32_t AttinySupervisorModel::onTimeMs(PumpChannel ch) const {
    if (ch == PumpChannel::A) return static_cast<uint32_t>(on_ms_[0] + 0.5);
    if (ch == PumpChannel::B) return static_cast<uint32_t>(on_ms_[1] + 0.5);
    return 0;
}

uint32_t AttinySupervisorModel::offTimeMs(PumpChannel ch) const {
    if (ch == PumpChannel::A) return off_ms_[0];
    if (ch == PumpChannel::B) return off_ms_[1];
    return 0;
}

// ── SettingAuthority (SET_IF) ─────────────────────────────────────────────

SettingValue::SettingValue() : length(0) {
    memset(bytes, 0, sizeof(bytes));
}

SettingValue SettingValue::fromU8(uint8_t v) {
    SettingValue sv;
    sv.length   = 1;
    sv.bytes[0] = v;
    return sv;
}

SettingValue SettingValue::fromText(const char *str) {
    SettingValue sv;
    if (!str) return sv;
    size_t len = strlen(str);
    if (len > kSettingValueMax) len = kSettingValueMax;
    sv.length = static_cast<uint8_t>(len);
    if (len > 0) memcpy(sv.bytes, str, len);
    return sv;
}

bool SettingValue::equals(const SettingValue &other) const {
    if (length != other.length) return false;
    if (length == 0) return true;
    return memcmp(bytes, other.bytes, length) == 0;
}

SettingSnapshot::SettingSnapshot()
    : key(SettingKey::ActiveChannel),
      result(SettingResult::Ok),
      revision(0),
      value() {}

SettingAuthority::SettingAuthority() : boot_epoch_(0), dirty_(false) {
    loadDefaults();
}

int SettingAuthority::keyIdx(SettingKey key) {
    const uint8_t idx = static_cast<uint8_t>(key);
    if (idx >= static_cast<uint8_t>(SettingKey::Count)) return -1;
    return static_cast<int>(idx);
}

uint64_t SettingAuthority::makeRevision(uint32_t epoch, uint32_t counter) {
    return (static_cast<uint64_t>(epoch) << 32) | static_cast<uint64_t>(counter);
}

void SettingAuthority::loadDefaults() {
    for (uint8_t i = 0; i < static_cast<uint8_t>(SettingKey::Count); ++i) {
        counters_[i] = 1;
        values_[i]   = SettingValue();
    }
    values_[static_cast<uint8_t>(SettingKey::ActiveChannel)] =
        SettingValue::fromU8(static_cast<uint8_t>(ActiveChannel::FlavorA));
    values_[static_cast<uint8_t>(SettingKey::FlavorKindA)] =
        SettingValue::fromU8(static_cast<uint8_t>(FlavorKind::DietMountainDew));
    values_[static_cast<uint8_t>(SettingKey::FlavorKindB)] =
        SettingValue::fromU8(static_cast<uint8_t>(FlavorKind::PepsiZeroSugar));
    values_[static_cast<uint8_t>(SettingKey::MixRatioA)]   = SettingValue::fromU8(20);
    values_[static_cast<uint8_t>(SettingKey::MixRatioB)]   = SettingValue::fromU8(20);
    values_[static_cast<uint8_t>(SettingKey::FlavorNameA)] = SettingValue::fromText("Diet Mtn Dew");
    values_[static_cast<uint8_t>(SettingKey::FlavorNameB)] = SettingValue::fromText("Pepsi Zero");
    values_[static_cast<uint8_t>(SettingKey::CloudPaused)] = SettingValue::fromU8(0);
    values_[static_cast<uint8_t>(SettingKey::UnitName)]    = SettingValue::fromText("Companion");
    values_[static_cast<uint8_t>(SettingKey::SoundVolume)] = SettingValue::fromU8(50);
    values_[static_cast<uint8_t>(SettingKey::AutoUpdate)]  = SettingValue::fromU8(1);
    dirty_ = false;
}

void SettingAuthority::begin(uint32_t boot_epoch) {
    boot_epoch_ = boot_epoch;
    for (uint8_t i = 0; i < static_cast<uint8_t>(SettingKey::Count); ++i) {
        counters_[i] = 1;
    }
    dirty_ = false;
}

bool SettingAuthority::isValidValue(SettingKey key, const uint8_t *bytes, uint8_t length) {
    if (length > kSettingValueMax) return false;
    if (length > 0 && bytes == nullptr) return false;

    switch (key) {
        case SettingKey::ActiveChannel:
            return (length == 1 && bytes[0] <= static_cast<uint8_t>(ActiveChannel::FlavorB));
        case SettingKey::FlavorKindA:
        case SettingKey::FlavorKindB:
            return (length == 1 && bytes[0] <= static_cast<uint8_t>(FlavorKind::GenericZeroSugar));
        case SettingKey::MixRatioA:
        case SettingKey::MixRatioB:
            return (length == 1 && bytes[0] >= 6 && bytes[0] <= 30);
        case SettingKey::CloudPaused:
        case SettingKey::AutoUpdate:
            return (length == 1 && bytes[0] <= 1);
        case SettingKey::SoundVolume:
            return (length == 1 && bytes[0] <= 100);
        case SettingKey::FlavorNameA:
        case SettingKey::FlavorNameB:
        case SettingKey::UnitName:
            for (uint8_t i = 0; i < length; ++i) {
                if (bytes[i] == 0) return false;  // reject embedded NUL
            }
            return true;
        case SettingKey::Count:
            return false;
    }
    return false;
}

SettingSnapshot SettingAuthority::snapshot(SettingKey key, SettingResult result) const {
    SettingSnapshot snap;
    snap.key    = key;
    snap.result = result;
    const int idx = keyIdx(key);
    if (idx < 0) {
        snap.result = SettingResult::InvalidKey;
        return snap;
    }
    snap.revision = (boot_epoch_ != 0) ? makeRevision(boot_epoch_, counters_[idx]) : 0;
    snap.value    = values_[idx];
    return snap;
}

SettingSnapshot SettingAuthority::setIf(SettingKey key, uint64_t expected_revision,
                                        const uint8_t *bytes, uint8_t length) {
    const int idx = keyIdx(key);
    if (idx < 0) {
        return snapshot(key, SettingResult::InvalidKey);
    }
    if (boot_epoch_ == 0) {
        return snapshot(key, SettingResult::StorageError);
    }
    const uint64_t live_rev = makeRevision(boot_epoch_, counters_[idx]);
    if (expected_revision != live_rev) {
        return snapshot(key, SettingResult::Conflict);
    }
    if (!isValidValue(key, bytes, length)) {
        return snapshot(key, SettingResult::OutOfRange);
    }

    SettingValue next;
    next.length = length;
    if (length > 0) memcpy(next.bytes, bytes, length);
    values_[idx] = next;
    // Every mutation source advances the revision, including a write of equal bytes.
    counters_[idx]++;
    dirty_ = true;
    return snapshot(key, SettingResult::Ok);
}

SettingSnapshot SettingAuthority::setLocal(SettingKey key, const uint8_t *bytes, uint8_t length) {
    const int idx = keyIdx(key);
    if (idx < 0) {
        return snapshot(key, SettingResult::InvalidKey);
    }
    if (boot_epoch_ == 0) {
        return snapshot(key, SettingResult::StorageError);
    }
    if (!isValidValue(key, bytes, length)) {
        return snapshot(key, SettingResult::OutOfRange);
    }

    SettingValue next;
    next.length = length;
    if (length > 0) memcpy(next.bytes, bytes, length);
    values_[idx] = next;
    counters_[idx]++;
    dirty_ = true;
    return snapshot(key, SettingResult::Ok);
}

}  // namespace companion_policy
