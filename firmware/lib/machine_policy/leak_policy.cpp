#include "leak_policy.h"

namespace machine_policy {

float leakRatio(uint32_t fRefHz, uint32_t fSenseHz) {
    if (fRefHz == 0) return 0.0f;
    return static_cast<float>(fSenseHz) / static_cast<float>(fRefHz);
}

LeakSampleKind classifyLeakSample(uint32_t fRefHz, uint32_t fSenseHz) {
    if (fRefHz == 0 || fRefHz > kLeakMaxValidHz) return LeakSampleKind::SensorFault;
    if (fRefHz < kLeakRefFloodFloorHz) return LeakSampleKind::DeepFlood;
    if (fSenseHz == 0 || fSenseHz > kLeakMaxValidHz) return LeakSampleKind::SensorFault;

    const float r = leakRatio(fRefHz, fSenseHz);
    if (r < kLeakRatioWetMax) return LeakSampleKind::Wet;
    if (r > kLeakRatioFaultMin) return LeakSampleKind::SensorFault;
    if (r >= kLeakRatioDryMin && r <= kLeakRatioDryMax) return LeakSampleKind::Dry;
    return LeakSampleKind::Marginal;
}

const char *leakStateName(LeakState s) {
    switch (s) {
        case LeakState::Unknown:     return "unknown";
        case LeakState::Dry:         return "dry";
        case LeakState::Leak:        return "leak";
        case LeakState::DeepFlood:   return "deep-flood";
        case LeakState::SensorFault: return "sensor-fault";
    }
    return "?";
}

const char *leakSampleName(LeakSampleKind k) {
    switch (k) {
        case LeakSampleKind::Dry:         return "dry";
        case LeakSampleKind::Marginal:    return "marginal";
        case LeakSampleKind::Wet:         return "wet";
        case LeakSampleKind::DeepFlood:   return "deep-flood";
        case LeakSampleKind::SensorFault: return "sensor-fault";
    }
    return "?";
}

LeakMonitor::LeakMonitor()
    : state_(LeakState::Unknown),
      last_sample_(LeakSampleKind::SensorFault),
      latched_(false),
      live_dry_(false),
      live_wet_(false),
      last_ref_hz_(0),
      last_sense_hz_(0),
      wet_streak_(0),
      dry_streak_(0),
      fault_streak_(0) {}

void LeakMonitor::sample(uint32_t fRefHz, uint32_t fSenseHz) {
    last_ref_hz_   = fRefHz;
    last_sense_hz_ = fSenseHz;
    last_sample_   = classifyLeakSample(fRefHz, fSenseHz);

    switch (last_sample_) {
        case LeakSampleKind::Dry:
            if (dry_streak_ < 255) dry_streak_++;
            wet_streak_   = 0;
            fault_streak_ = 0;
            live_wet_     = false;
            if (dry_streak_ >= kLeakDryConfirmSamples) live_dry_ = true;
            break;

        case LeakSampleKind::Wet:
        case LeakSampleKind::DeepFlood:
            if (wet_streak_ < 255) wet_streak_++;
            dry_streak_   = 0;
            fault_streak_ = 0;
            live_dry_     = false;
            if (wet_streak_ >= kLeakConfirmSamples) live_wet_ = true;
            break;

        case LeakSampleKind::SensorFault:
            if (fault_streak_ < 255) fault_streak_++;
            wet_streak_ = 0;
            dry_streak_ = 0;
            live_dry_   = false;
            live_wet_   = false;
            break;

        case LeakSampleKind::Marginal:
            wet_streak_   = 0;
            dry_streak_   = 0;
            fault_streak_ = 0;
            live_dry_     = false;
            break;
    }

    if (wet_streak_ >= kLeakConfirmSamples) {
        latched_ = true;
        if (last_sample_ == LeakSampleKind::DeepFlood) {
            state_ = LeakState::DeepFlood;
        } else if (state_ != LeakState::DeepFlood) {
            state_ = LeakState::Leak;
        }
    } else if (!latched_) {
        if (dry_streak_ >= kLeakDryConfirmSamples) {
            state_ = LeakState::Dry;
        } else if (fault_streak_ >= kLeakFaultConfirmSamples) {
            state_ = LeakState::SensorFault;
        }
    }
}

bool LeakMonitor::clear(bool force) {
    if (!latched_) return false;
    if (!force && !live_dry_) return false;

    latched_    = false;
    wet_streak_ = 0;
    live_wet_   = false;
    if (live_dry_) {
        state_ = LeakState::Dry;
    } else if (fault_streak_ >= kLeakFaultConfirmSamples) {
        state_ = LeakState::SensorFault;
    } else {
        state_ = LeakState::Unknown;
    }
    return true;
}

void LeakMonitor::restoreLatch(LeakState latchedState) {
    if (latchedState != LeakState::Leak && latchedState != LeakState::DeepFlood) return;
    state_        = latchedState;
    latched_      = true;
    live_dry_     = false;
    live_wet_     = false;
    wet_streak_   = 0;
    dry_streak_   = 0;
    fault_streak_ = 0;
}

void LeakMonitor::reset() {
    state_         = LeakState::Unknown;
    last_sample_   = LeakSampleKind::SensorFault;
    latched_       = false;
    live_dry_      = false;
    live_wet_      = false;
    last_ref_hz_   = 0;
    last_sense_hz_ = 0;
    wet_streak_    = 0;
    dry_streak_    = 0;
    fault_streak_  = 0;
}

LeakState      LeakMonitor::state() const      { return state_; }
LeakSampleKind LeakMonitor::lastSample() const { return last_sample_; }
const char    *LeakMonitor::stateName() const  { return leakStateName(state_); }
const char    *LeakMonitor::sampleName() const { return leakSampleName(last_sample_); }

bool     LeakMonitor::tripped() const     { return latched_; }
bool     LeakMonitor::sensorFault() const { return !latched_ && state_ == LeakState::SensorFault; }
bool     LeakMonitor::liveDry() const     { return live_dry_; }
bool     LeakMonitor::liveWet() const     { return live_wet_; }
bool     LeakMonitor::liveFault() const   { return fault_streak_ >= kLeakFaultConfirmSamples; }

uint32_t LeakMonitor::lastRefHz() const   { return last_ref_hz_; }
uint32_t LeakMonitor::lastSenseHz() const { return last_sense_hz_; }
float    LeakMonitor::ratio() const       { return leakRatio(last_ref_hz_, last_sense_hz_); }

uint16_t LeakMonitor::ratioX1000() const {
    if (last_ref_hz_ == 0) return 0;
    const uint64_t scaled = (static_cast<uint64_t>(last_sense_hz_) * 1000ULL + last_ref_hz_ / 2ULL) /
                            static_cast<uint64_t>(last_ref_hz_);
    return scaled > UINT16_MAX ? UINT16_MAX : static_cast<uint16_t>(scaled);
}

uint8_t LeakMonitor::wetStreak() const   { return wet_streak_; }
uint8_t LeakMonitor::dryStreak() const   { return dry_streak_; }
uint8_t LeakMonitor::faultStreak() const { return fault_streak_; }

}  // namespace machine_policy
