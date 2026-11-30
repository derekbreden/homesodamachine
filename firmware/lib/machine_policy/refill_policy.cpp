#include "refill_policy.h"

namespace machine_policy {

RefillReading::RefillReading() : lowClosed(false), highClosed(false), valid(false) {}

RefillContext::RefillContext() : dispenseOpen(false), machineIdle(false) {}

Refill::Refill()
    : state_(RefillState::Idle),
      pump_on_(false),
      last_(),
      low_seen_(false),
      low_since_ms_(0),
      pumped_ms_(0),
      kept_ms_(0),
      filling_since_ms_(0) {}

void Refill::reading(const RefillReading &r, uint32_t now_ms) {
    if (r.valid && r.lowClosed && !r.highClosed) {
        if (!low_seen_) {
            low_seen_     = true;
            low_since_ms_ = now_ms;
        }
    } else {
        low_seen_ = false;
    }
    last_ = r;
}

void Refill::enter(RefillState s, uint32_t now_ms) {
    state_           = s;
    filling_since_ms_ = now_ms;
}

bool Refill::clear(uint32_t now_ms) {
    if (state_ != RefillState::Timeout && state_ != RefillState::Fault) return false;
    pumped_ms_ = 0;
    kept_ms_   = 0;
    enter(RefillState::Queued, now_ms);
    return true;
}

void Refill::resume(uint32_t now_ms, uint32_t spent_ms) {
    if (state_ != RefillState::Idle) return;
    pumped_ms_ = spent_ms;
    kept_ms_   = spent_ms;
    enter(spent_ms >= kRefillCeilingMs ? RefillState::Timeout : RefillState::Queued, now_ms);
}

bool Refill::owed() const { return state_ != RefillState::Idle; }

void Refill::reset(uint32_t now_ms) {
    state_            = RefillState::Idle;
    pump_on_          = false;
    last_             = RefillReading();
    low_seen_         = false;
    low_since_ms_     = 0;
    pumped_ms_        = 0;
    kept_ms_          = 0;
    filling_since_ms_ = now_ms;
}

RefillAction Refill::service(uint32_t now_ms, const RefillContext &ctx) {
    const bool was_on = pump_on_;

    // The draw's own clock runs only while the relay is closed.
    if (state_ == RefillState::Filling) {
        pumped_ms_ += now_ms - filling_since_ms_;
        filling_since_ms_ = now_ms;
    }

    // One transition per pass, until the state stands still. A debounced ask
    // with nothing else holding the actuators is the path that takes two.
    for (int guard = 0; guard < 4; guard++) {
        const RefillState before = state_;

        // RC62 activation windows may overlap. A valid high reed inhibits
        // refill even while the low reed remains closed. Preserve a latched timeout.
        if (last_.valid && last_.highClosed) {
            if (state_ != RefillState::Timeout && state_ != RefillState::Fault)
                enter(RefillState::Idle, now_ms);
        } else {
            switch (state_) {
                case RefillState::Idle:
                    if (low_seen_ && now_ms - low_since_ms_ >= kRefillDebounceMs) {
                        pumped_ms_ = 0;
                        kept_ms_   = 0;
                        enter(RefillState::Queued, now_ms);
                    }
                    break;

                case RefillState::Queued:
                    // Reeds that cannot be read start nothing and end nothing: the ask
                    // waits for a reading.
                    if (last_.valid && !ctx.dispenseOpen && ctx.machineIdle)
                        enter(RefillState::Filling, now_ms);
                    break;

                case RefillState::Filling:
                    if (ctx.dispenseOpen || !ctx.machineIdle || !last_.valid)
                        enter(RefillState::Queued, now_ms);
                    else if (last_.highClosed)                    enter(RefillState::Idle, now_ms);
                    else if (pumped_ms_ >= kRefillCeilingMs)      enter(RefillState::Timeout, now_ms);
                    break;

                case RefillState::Timeout:
                case RefillState::Fault:
                    break;
            }
        }

        if (state_ == before) break;
    }

    pump_on_ = (state_ == RefillState::Filling);

    // What a restart is to find. It moves ahead of the pump, to the end of the step being
    // pumped, and never back while the refill is owed: a pour that takes the pump down
    // leaves it where it stands.
    if (state_ == RefillState::Idle) {
        kept_ms_ = 0;
    } else if (state_ == RefillState::Timeout || state_ == RefillState::Fault) {
        kept_ms_ = kRefillCeilingMs;
    } else if (state_ == RefillState::Filling) {
        uint32_t ahead = (pumped_ms_ / kRefillKeepStepMs + 1) * kRefillKeepStepMs;
        if (ahead > kRefillCeilingMs) ahead = kRefillCeilingMs;
        if (ahead > kept_ms_) kept_ms_ = ahead;
    }

    if (pump_on_ && !was_on) return RefillAction::Start;
    if (!pump_on_ && was_on) return RefillAction::Stop;
    return RefillAction::None;
}

RefillState Refill::state() const { return state_; }
bool        Refill::pumpOn() const { return pump_on_; }

const char *Refill::stateName() const {
    switch (state_) {
        case RefillState::Idle:    return "idle";
        case RefillState::Queued:  return "queued";
        case RefillState::Filling: return "filling";
        case RefillState::Timeout: return "timeout";
        case RefillState::Fault:   return "fault";
    }
    return "?";
}

uint32_t Refill::pumpedMs(uint32_t now_ms) const {
    if (state_ != RefillState::Filling) return pumped_ms_;
    return pumped_ms_ + (now_ms - filling_since_ms_);
}

uint32_t Refill::keptMs() const { return kept_ms_; }

// ── Unexplained refill watch ──────────────────────────────────────────────

uint32_t flowPulsesToMl(uint32_t pulses) {
    return static_cast<uint32_t>((static_cast<uint64_t>(pulses) * 1000ULL) / kFlowPulsesPerLitre);
}

UnexplainedRefillWatch::UnexplainedRefillWatch()
    : armed_(false),
      locked_(false),
      campaign_evaluated_(false),
      dirty_(false),
      unexplained_count_(0),
      dispensed_pulses_(0) {}

void UnexplainedRefillWatch::load(uint8_t unexplainedCount, bool locked, bool armed) {
    unexplained_count_  = unexplainedCount;
    locked_             = locked || (unexplained_count_ >= kUnexplainedRefillLimit);
    armed_              = armed || (unexplained_count_ > 0) || locked_;
    campaign_evaluated_ = false;
    dispensed_pulses_   = 0;
    dirty_              = false;
}

void UnexplainedRefillWatch::onDispensePulses(uint32_t pulses) {
    if (pulses == 0) return;
    if (UINT32_MAX - dispensed_pulses_ < pulses) {
        dispensed_pulses_ = UINT32_MAX;
    } else {
        dispensed_pulses_ += pulses;
    }
}

bool UnexplainedRefillWatch::onRefillStarting(bool cloTriggered) {
    if (locked_) return true;
    if (!cloTriggered || !armed_ || campaign_evaluated_) return false;

    campaign_evaluated_ = true;
    if (dispensed_pulses_ >= kUnexplainedRefillMinPulses) {
        if (unexplained_count_ != 0) {
            unexplained_count_ = 0;
            dirty_             = true;
        }
        return false;
    }

    if (unexplained_count_ < 255) unexplained_count_++;
    if (unexplained_count_ >= kUnexplainedRefillLimit) locked_ = true;
    dirty_ = true;
    return locked_;
}

void UnexplainedRefillWatch::onRefillCompleted() {
    armed_              = true;
    campaign_evaluated_ = false;
    dispensed_pulses_   = 0;
}

void UnexplainedRefillWatch::disarm() {
    armed_              = false;
    campaign_evaluated_ = false;
    dispensed_pulses_   = 0;
}

bool UnexplainedRefillWatch::clearLockout() {
    const bool hadAny = locked_ || unexplained_count_ != 0;
    locked_             = false;
    unexplained_count_  = 0;
    campaign_evaluated_ = false;
    dispensed_pulses_   = 0;
    if (hadAny) dirty_ = true;
    return hadAny;
}

bool UnexplainedRefillWatch::simulateUnexplained() {
    armed_              = true;
    campaign_evaluated_ = false;
    dispensed_pulses_   = 0;
    const bool tripped  = onRefillStarting(true);
    if (!tripped) {
        // Prepare for the next simulated cycle as if that refill reached CHI.
        campaign_evaluated_ = false;
    }
    return tripped;
}

bool     UnexplainedRefillWatch::armed() const            { return armed_; }
bool     UnexplainedRefillWatch::locked() const           { return locked_; }
uint8_t  UnexplainedRefillWatch::unexplainedCount() const { return unexplained_count_; }
uint32_t UnexplainedRefillWatch::dispensedPulses() const  { return dispensed_pulses_; }
uint32_t UnexplainedRefillWatch::dispensedMl() const      { return flowPulsesToMl(dispensed_pulses_); }
bool     UnexplainedRefillWatch::dirty() const            { return dirty_; }
void     UnexplainedRefillWatch::markSaved()              { dirty_ = false; }

}  // namespace machine_policy
