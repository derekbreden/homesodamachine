#include "tube_care_policy.h"

namespace machine_policy {
namespace {

uint32_t saturatingAdd(uint32_t base, uint32_t add, uint32_t cap) {
    if (base >= cap) return cap;
    const uint32_t room = cap - base;
    return add >= room ? cap : static_cast<uint32_t>(base + add);
}

uint8_t leadingReedFor(uint8_t closed_mask, LevelMotion dir) {
    if (dir == LevelMotion::Rising) {
        for (int8_t k = static_cast<int8_t>(kLevelReeds) - 1; k >= 0; --k) {
            if ((closed_mask & (1u << k)) != 0) return static_cast<uint8_t>(k);
        }
    } else if (dir == LevelMotion::Falling) {
        for (uint8_t k = 0; k < kLevelReeds; ++k) {
            if ((closed_mask & (1u << k)) != 0) return k;
        }
    }
    return 0xFF;
}

}  // namespace

const char *tubeWearStatusName(TubeWearStatus s) {
    switch (s) {
        case TubeWearStatus::Calibrating: return "calibrating";
        case TubeWearStatus::Healthy:     return "healthy";
        case TubeWearStatus::Worn:        return "worn";
    }
    return "?";
}

TubeRecircSnapshot::TubeRecircSnapshot()
    : jogIndex(0), jogCount(0), lastActivityClockS(0) {}

TubeWearSnapshot::TubeWearSnapshot()
    : baselineMs(0), smoothedMs(0), sampleCount(0), slowStreak(0), worn(false) {}

TubeCare::TubeCare() : ch_(), last_tick_ms_(0), uptime_ms_(0), dirty_(false) {
    reset(0);
}

void TubeCare::reset(uint32_t now_ms) {
    for (uint8_t i = 0; i < kTubeCareChannels; ++i) {
        ch_[i].idle_ms       = 0;
        ch_[i].last_clock_s  = 0;
        ch_[i].saved_clock_s = 0;
        ch_[i].jog_count     = 0;
        ch_[i].jog_index     = 0;
        ch_[i].rtc_seeded    = false;
    }
    last_tick_ms_ = now_ms;
    uptime_ms_    = 0;
    dirty_        = false;
}

void TubeCare::loadChannel(uint8_t channel, const TubeRecircSnapshot &snap) {
    if (channel >= kTubeCareChannels) return;
    Channel &c = ch_[channel];
    c.jog_index     = static_cast<uint8_t>(snap.jogIndex % kTubeCareJogPatternLen);
    c.jog_count     = snap.jogCount;
    c.last_clock_s  = snap.lastActivityClockS;
    c.saved_clock_s = snap.lastActivityClockS;
    c.rtc_seeded    = false;
}

void TubeCare::snapshotChannel(uint8_t channel, TubeRecircSnapshot &out) const {
    out = TubeRecircSnapshot();
    if (channel >= kTubeCareChannels) return;
    const Channel &c = ch_[channel];
    out.jogIndex           = c.jog_index;
    out.jogCount           = c.jog_count;
    out.lastActivityClockS = c.last_clock_s;
}

void TubeCare::syncClock(uint32_t clock_s) {
    if (clock_s == 0) return;
    for (uint8_t i = 0; i < kTubeCareChannels; ++i) {
        Channel &c = ch_[i];
        if (c.rtc_seeded) continue;
        c.rtc_seeded = true;
        if (c.last_clock_s == 0) continue;
        if (clock_s > c.last_clock_s) {
            const uint32_t offline_s = clock_s - c.last_clock_s;
            const uint32_t clamped_s = offline_s >= kTubeCareIdlePeriodS
                                           ? kTubeCareIdlePeriodS
                                           : offline_s;
            c.idle_ms = saturatingAdd(c.idle_ms, clamped_s * 1000UL, kTubeCareIdlePeriodMs);
        } else {
            // Clock moved backwards (e.g. manual RTC correction); do not fabricate idle time.
            c.last_clock_s = clock_s;
        }
    }
}

void TubeCare::tick(uint32_t now_ms) {
    const uint32_t dt = now_ms - last_tick_ms_;
    last_tick_ms_ = now_ms;
    if (dt == 0) return;
    uptime_ms_ = saturatingAdd(uptime_ms_, dt, kTubeCareBootGraceMs);
    for (uint8_t i = 0; i < kTubeCareChannels; ++i) {
        ch_[i].idle_ms = saturatingAdd(ch_[i].idle_ms, dt, kTubeCareIdlePeriodMs);
    }
}

void TubeCare::noteActivity(uint8_t channel, uint32_t clock_s) {
    if (channel >= kTubeCareChannels) return;
    Channel &c = ch_[channel];
    c.idle_ms = 0;
    if (clock_s != 0) {
        c.last_clock_s = clock_s;
        c.rtc_seeded   = true;
        if (c.saved_clock_s == 0 ||
            clock_s < c.saved_clock_s ||
            (clock_s - c.saved_clock_s) >= kTubeCarePersistGapS) {
            dirty_ = true;
        }
    }
}

uint32_t TubeCare::completeJog(uint8_t channel, uint32_t clock_s) {
    if (channel >= kTubeCareChannels) return kTubeCareJogDurationsMs[0];
    Channel &c = ch_[channel];
    const uint32_t ran_ms = kTubeCareJogDurationsMs[c.jog_index % kTubeCareJogPatternLen];
    c.jog_index = static_cast<uint8_t>((c.jog_index + 1u) % kTubeCareJogPatternLen);
    c.jog_count++;
    c.idle_ms = 0;
    if (clock_s != 0) {
        c.last_clock_s = clock_s;
        c.rtc_seeded   = true;
    }
    dirty_ = true;
    return ran_ms;
}

bool TubeCare::due(uint8_t channel) const {
    if (channel >= kTubeCareChannels) return false;
    return uptime_ms_ >= kTubeCareBootGraceMs && ch_[channel].idle_ms >= kTubeCareIdlePeriodMs;
}

int8_t TubeCare::nextDueChannel() const {
    for (uint8_t i = 0; i < kTubeCareChannels; ++i) {
        if (due(i)) return static_cast<int8_t>(i);
    }
    return -1;
}

uint32_t TubeCare::idleMs(uint8_t channel) const {
    return channel < kTubeCareChannels ? ch_[channel].idle_ms : 0;
}

uint32_t TubeCare::nextPulseMs(uint8_t channel) const {
    if (channel >= kTubeCareChannels) return kTubeCareJogDurationsMs[0];
    return kTubeCareJogDurationsMs[ch_[channel].jog_index % kTubeCareJogPatternLen];
}

uint8_t TubeCare::jogIndex(uint8_t channel) const {
    return channel < kTubeCareChannels ? ch_[channel].jog_index : 0;
}

uint32_t TubeCare::jogCount(uint8_t channel) const {
    return channel < kTubeCareChannels ? ch_[channel].jog_count : 0;
}

uint32_t TubeCare::lastActivityClockS(uint8_t channel) const {
    return channel < kTubeCareChannels ? ch_[channel].last_clock_s : 0;
}

bool TubeCare::dirty() const { return dirty_; }

void TubeCare::markSaved() {
    for (uint8_t i = 0; i < kTubeCareChannels; ++i) {
        ch_[i].saved_clock_s = ch_[i].last_clock_s;
    }
    dirty_ = false;
}

// ── TubeWearWatch ─────────────────────────────────────────────────────────

TubeWearWatch::TubeWearWatch()
    : baseline_ms_(0),
      baseline_sum_(0),
      smoothed_ms_(0),
      last_span_ms_(0),
      ring_(),
      ring_count_(0),
      ring_head_(0),
      sample_count_(0),
      slow_streak_(0),
      worn_(false),
      anchor_reed_(0xFF),
      anchor_dir_(LevelMotion::Still),
      accum_pump_ms_(0),
      dirty_(false) {}

void TubeWearWatch::load(const TubeWearSnapshot &snap) {
    reset();
    dirty_ = false;
    if (snap.sampleCount == 0 || snap.baselineMs == 0) return;

    sample_count_ = snap.sampleCount;
    baseline_ms_  = snap.baselineMs;
    smoothed_ms_  = snap.smoothedMs > 0 ? snap.smoothedMs : snap.baselineMs;
    last_span_ms_ = smoothed_ms_;
    slow_streak_  = snap.slowStreak;
    worn_         = snap.worn && (sample_count_ >= kTubeWearBaselineSamples);

    if (sample_count_ < kTubeWearBaselineSamples) {
        baseline_sum_ = static_cast<uint64_t>(baseline_ms_) * static_cast<uint64_t>(sample_count_);
    } else {
        baseline_sum_ = static_cast<uint64_t>(baseline_ms_) *
                        static_cast<uint64_t>(kTubeWearBaselineSamples);
    }

    const uint8_t fill = sample_count_ < kTubeWearRollingWindow
                             ? static_cast<uint8_t>(sample_count_)
                             : kTubeWearRollingWindow;
    for (uint8_t i = 0; i < fill; ++i) ring_[i] = smoothed_ms_;
    ring_count_ = fill;
    ring_head_  = static_cast<uint8_t>(fill % kTubeWearRollingWindow);
}

void TubeWearWatch::snapshot(TubeWearSnapshot &out) const {
    out.baselineMs  = baseline_ms_;
    out.smoothedMs  = smoothed_ms_;
    out.sampleCount = sample_count_;
    out.slowStreak  = slow_streak_;
    out.worn        = worn_;
}

void TubeWearWatch::addPumpOnMs(uint32_t dt_ms, LevelMotion dir) {
    if (dir == LevelMotion::Still || dt_ms == 0) return;
    if (anchor_reed_ == 0xFF) return;
    if (dir != anchor_dir_) {
        onDisturbance();
        return;
    }
    accum_pump_ms_ = saturatingAdd(accum_pump_ms_, dt_ms, kTubeWearMaxSpanMs + 1UL);
}

bool TubeWearWatch::observeReeds(uint8_t closed_mask, LevelMotion dir) {
    closed_mask = static_cast<uint8_t>(closed_mask & ((1u << kLevelReeds) - 1u));
    if (dir == LevelMotion::Still || closed_mask == 0) return false;

    const uint8_t reed = leadingReedFor(closed_mask, dir);
    if (reed >= kLevelReeds) return false;

    if (anchor_reed_ == 0xFF || anchor_dir_ != dir) {
        anchor_reed_   = reed;
        anchor_dir_    = dir;
        accum_pump_ms_ = 0;
        return false;
    }

    if (reed == anchor_reed_) return false;

    const bool adjacent =
        (dir == LevelMotion::Rising && reed == static_cast<uint8_t>(anchor_reed_ + 1u)) ||
        (dir == LevelMotion::Falling && anchor_reed_ > 0 &&
         reed == static_cast<uint8_t>(anchor_reed_ - 1u));

    const uint32_t span_ms = accum_pump_ms_;
    anchor_reed_   = reed;
    anchor_dir_    = dir;
    accum_pump_ms_ = 0;

    if (!adjacent) return false;
    return recordSpan(span_ms);
}

bool TubeWearWatch::recordSpan(uint32_t span_ms) {
    if (span_ms < kTubeWearMinSpanMs || span_ms > kTubeWearMaxSpanMs) return false;

    last_span_ms_ = span_ms;
    ring_[ring_head_] = span_ms;
    ring_head_ = static_cast<uint8_t>((ring_head_ + 1u) % kTubeWearRollingWindow);
    if (ring_count_ < kTubeWearRollingWindow) ring_count_++;

    uint64_t sum = 0;
    for (uint8_t i = 0; i < ring_count_; ++i) sum += ring_[i];
    smoothed_ms_ = static_cast<uint32_t>((sum + ring_count_ / 2u) / ring_count_);

    if (sample_count_ < UINT16_MAX) sample_count_++;

    if (sample_count_ <= kTubeWearBaselineSamples) {
        baseline_sum_ += span_ms;
        baseline_ms_ = static_cast<uint32_t>((baseline_sum_ + sample_count_ / 2u) / sample_count_);
        slow_streak_ = 0;
        worn_        = false;
    } else if (baseline_ms_ > 0) {
        const bool slow = static_cast<uint64_t>(span_ms) * 100ULL >
                          static_cast<uint64_t>(baseline_ms_) * static_cast<uint64_t>(kTubeWearDriftPct);
        if (slow) {
            if (slow_streak_ < 255) slow_streak_++;
            if (slow_streak_ >= kTubeWearConfirmCount) worn_ = true;
        } else {
            slow_streak_ = 0;
            if (worn_ &&
                static_cast<uint64_t>(smoothed_ms_) * 100ULL <=
                    static_cast<uint64_t>(baseline_ms_) * static_cast<uint64_t>(kTubeWearRecoverPct)) {
                worn_ = false;
            }
        }
    }

    dirty_ = true;
    return true;
}

void TubeWearWatch::onDisturbance() {
    anchor_reed_   = 0xFF;
    anchor_dir_    = LevelMotion::Still;
    accum_pump_ms_ = 0;
}

void TubeWearWatch::reset() {
    const bool had_data = (sample_count_ != 0) || worn_ || (baseline_ms_ != 0);
    baseline_ms_   = 0;
    baseline_sum_  = 0;
    smoothed_ms_   = 0;
    last_span_ms_  = 0;
    for (uint8_t i = 0; i < kTubeWearRollingWindow; ++i) ring_[i] = 0;
    ring_count_    = 0;
    ring_head_     = 0;
    sample_count_  = 0;
    slow_streak_   = 0;
    worn_          = false;
    anchor_reed_   = 0xFF;
    anchor_dir_    = LevelMotion::Still;
    accum_pump_ms_ = 0;
    if (had_data) dirty_ = true;
}

TubeWearStatus TubeWearWatch::status() const {
    if (sample_count_ < kTubeWearBaselineSamples || baseline_ms_ == 0) {
        return TubeWearStatus::Calibrating;
    }
    return worn_ ? TubeWearStatus::Worn : TubeWearStatus::Healthy;
}

const char *TubeWearWatch::statusName() const { return tubeWearStatusName(status()); }
bool        TubeWearWatch::calibrated() const { return status() != TubeWearStatus::Calibrating; }
bool        TubeWearWatch::worn() const       { return status() == TubeWearStatus::Worn; }

uint32_t TubeWearWatch::baselineMs() const  { return baseline_ms_; }
uint32_t TubeWearWatch::smoothedMs() const  { return smoothed_ms_; }
uint32_t TubeWearWatch::lastSpanMs() const  { return last_span_ms_; }

float TubeWearWatch::ratio() const {
    if (baseline_ms_ == 0 || smoothed_ms_ == 0) return 0.0f;
    return static_cast<float>(smoothed_ms_) / static_cast<float>(baseline_ms_);
}

uint16_t TubeWearWatch::ratioX100() const {
    if (baseline_ms_ == 0 || smoothed_ms_ == 0) return 0;
    const uint64_t scaled = (static_cast<uint64_t>(smoothed_ms_) * 100ULL + baseline_ms_ / 2ULL) /
                            static_cast<uint64_t>(baseline_ms_);
    return scaled > UINT16_MAX ? UINT16_MAX : static_cast<uint16_t>(scaled);
}

uint16_t TubeWearWatch::sampleCount() const { return sample_count_; }
uint8_t  TubeWearWatch::slowStreak() const  { return slow_streak_; }
uint8_t  TubeWearWatch::anchorReed() const  { return anchor_reed_; }
uint32_t TubeWearWatch::accumPumpMs() const { return accum_pump_ms_; }

bool TubeWearWatch::dirty() const { return dirty_; }
void TubeWearWatch::markSaved()   { dirty_ = false; }

}  // namespace machine_policy
