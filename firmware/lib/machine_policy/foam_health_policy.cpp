#include "foam_health_policy.h"

namespace machine_policy {

const char *foamStatusName(FoamStatus s) {
    switch (s) {
        case FoamStatus::Calibrating: return "calibrating";
        case FoamStatus::Healthy:     return "healthy";
        case FoamStatus::Degraded:    return "degraded";
    }
    return "?";
}

FoamSnapshot::FoamSnapshot()
    : baselineRateCPerHr(0.0f),
      currentRateCPerHr(0.0f),
      sampleCount(0),
      degradedStreak(0),
      degraded(false),
      lastOffS(0) {}

FoamHealth::FoamHealth()
    : baseline_rate_(0.0f),
      baseline_sum_(0.0f),
      current_rate_(0.0f),
      last_rate_(0.0f),
      ring_(),
      ring_count_(0),
      ring_head_(0),
      sample_count_(0),
      degraded_streak_(0),
      degraded_(false),
      last_off_s_(0),
      tracking_(false),
      start_ms_(0),
      start_c_(0.0f),
      dirty_(false) {}

void FoamHealth::load(const FoamSnapshot &snap) {
    reset();
    dirty_ = false;
    if (snap.sampleCount == 0) return;

    sample_count_    = snap.sampleCount;
    baseline_rate_   = snap.baselineRateCPerHr > 0.0f ? snap.baselineRateCPerHr : 0.0f;
    current_rate_    = snap.currentRateCPerHr > 0.0f ? snap.currentRateCPerHr : 0.0f;
    last_rate_       = current_rate_;
    degraded_streak_ = snap.degradedStreak;
    degraded_        = snap.degraded && (sample_count_ >= kFoamBaselineSamples) && (baseline_rate_ > 0.0f);
    last_off_s_      = snap.lastOffS;

    if (sample_count_ < kFoamBaselineSamples) {
        baseline_sum_ = baseline_rate_ * static_cast<float>(sample_count_);
        if (current_rate_ <= 0.0f) current_rate_ = baseline_rate_;
    }

    if (current_rate_ > 0.0f) {
        const uint8_t fill = sample_count_ < kFoamRollingWindow
                                 ? static_cast<uint8_t>(sample_count_)
                                 : kFoamRollingWindow;
        for (uint8_t i = 0; i < fill; i++) ring_[i] = current_rate_;
        ring_count_ = fill;
        ring_head_  = fill % kFoamRollingWindow;
    }
}

void FoamHealth::snapshot(FoamSnapshot &out) const {
    out.baselineRateCPerHr = baseline_rate_;
    out.currentRateCPerHr  = current_rate_;
    out.sampleCount        = sample_count_;
    out.degradedStreak     = degraded_streak_;
    out.degraded           = degraded_;
    out.lastOffS           = last_off_s_;
}

void FoamHealth::onCompressorOff(uint32_t now_ms, float tankC, bool tankValid) {
    tracking_ = false;
    if (!tankValid) return;
    if (tankC > kCompOffC + kFoamStartMarginC) return;

    tracking_ = true;
    start_ms_ = now_ms;
    start_c_  = tankC;
}

bool FoamHealth::onTankReading(uint32_t now_ms, float tankC, bool tankValid) {
    if (!tracking_) return false;
    if (!tankValid) {
        tracking_ = false;
        return false;
    }

    // While still at or below the compressor-off setpoint (including brief
    // post-shutdown evaporator undershoot), keep the start anchor fresh at the
    // moment passive warm-up begins from kCompOffC.
    if (tankC <= kCompOffC) {
        start_ms_ = now_ms;
        start_c_  = tankC;
        return false;
    }

    const uint32_t elapsedMs = now_ms - start_ms_;
    if (elapsedMs > kFoamMaxIntervalMs) {
        tracking_ = false;
        return false;
    }

    if (tankC < kCompOnC) return false;

    tracking_ = false;
    if (elapsedMs < kFoamMinIntervalMs) return false;

    const float deltaC = tankC - start_c_;
    if (deltaC < kFoamMinDeltaC) return false;

    const float rateCPerHr = deltaC * 3600000.0f / static_cast<float>(elapsedMs);
    return recordCleanCycle(rateCPerHr, elapsedMs / 1000UL);
}

void FoamHealth::onDisturbance() {
    tracking_ = false;
}

bool FoamHealth::recordCleanCycle(float rateCPerHr, uint32_t offSeconds) {
    if (rateCPerHr < kFoamMinRateCPerHr || rateCPerHr > kFoamMaxRateCPerHr) return false;

    last_rate_  = rateCPerHr;
    last_off_s_ = offSeconds;

    ring_[ring_head_] = rateCPerHr;
    ring_head_ = static_cast<uint8_t>((ring_head_ + 1) % kFoamRollingWindow);
    if (ring_count_ < kFoamRollingWindow) ring_count_++;

    float sum = 0.0f;
    for (uint8_t i = 0; i < ring_count_; i++) sum += ring_[i];
    current_rate_ = sum / static_cast<float>(ring_count_);

    if (sample_count_ < UINT16_MAX) sample_count_++;

    if (sample_count_ <= kFoamBaselineSamples) {
        baseline_sum_  += rateCPerHr;
        baseline_rate_  = baseline_sum_ / static_cast<float>(sample_count_);
        degraded_streak_ = 0;
        degraded_        = false;
    } else if (baseline_rate_ > 0.0f) {
        const float r = current_rate_ / baseline_rate_;
        if (r >= kFoamDegradedRatio) {
            if (degraded_streak_ < 255) degraded_streak_++;
            if (degraded_streak_ >= kFoamDegradedConfirm) degraded_ = true;
        } else {
            degraded_streak_ = 0;
            if (degraded_ && r <= kFoamRecoverRatio) degraded_ = false;
        }
    }

    dirty_ = true;
    return true;
}

void FoamHealth::reset() {
    const bool hadData = (sample_count_ != 0) || degraded_ || (baseline_rate_ > 0.0f);
    baseline_rate_   = 0.0f;
    baseline_sum_    = 0.0f;
    current_rate_    = 0.0f;
    last_rate_       = 0.0f;
    for (uint8_t i = 0; i < kFoamRollingWindow; i++) ring_[i] = 0.0f;
    ring_count_      = 0;
    ring_head_       = 0;
    sample_count_    = 0;
    degraded_streak_ = 0;
    degraded_        = false;
    last_off_s_      = 0;
    tracking_        = false;
    start_ms_        = 0;
    start_c_         = 0.0f;
    if (hadData) dirty_ = true;
}

FoamStatus FoamHealth::status() const {
    if (sample_count_ < kFoamBaselineSamples || baseline_rate_ <= 0.0f) {
        return FoamStatus::Calibrating;
    }
    return degraded_ ? FoamStatus::Degraded : FoamStatus::Healthy;
}

const char *FoamHealth::statusName() const { return foamStatusName(status()); }
bool        FoamHealth::calibrated() const { return status() != FoamStatus::Calibrating; }
bool        FoamHealth::degraded() const   { return status() == FoamStatus::Degraded; }

float FoamHealth::baselineRate() const { return baseline_rate_; }
float FoamHealth::currentRate() const  { return current_rate_; }
float FoamHealth::lastRate() const     { return last_rate_; }

float FoamHealth::ratio() const {
    if (baseline_rate_ <= 0.0f || current_rate_ <= 0.0f) return 0.0f;
    return current_rate_ / baseline_rate_;
}

uint16_t FoamHealth::toX100(float v) {
    if (v <= 0.0f) return 0;
    const float scaled = v * 100.0f + 0.5f;
    if (scaled >= static_cast<float>(UINT16_MAX)) return UINT16_MAX;
    return static_cast<uint16_t>(scaled);
}

uint16_t FoamHealth::baselineRateX100() const { return toX100(baseline_rate_); }
uint16_t FoamHealth::currentRateX100() const  { return toX100(current_rate_); }
uint16_t FoamHealth::ratioX100() const        { return toX100(ratio()); }

uint16_t FoamHealth::sampleCount() const    { return sample_count_; }
uint8_t  FoamHealth::degradedStreak() const { return degraded_streak_; }
uint32_t FoamHealth::lastOffS() const       { return last_off_s_; }

bool FoamHealth::tracking() const { return tracking_; }

uint32_t FoamHealth::trackingElapsedS(uint32_t now_ms) const {
    if (!tracking_) return 0;
    return (now_ms - start_ms_) / 1000UL;
}

float FoamHealth::trackingStartC() const { return start_c_; }

bool FoamHealth::dirty() const { return dirty_; }
void FoamHealth::markSaved()   { dirty_ = false; }

}  // namespace machine_policy
