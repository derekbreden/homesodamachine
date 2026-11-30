#pragma once

#include <stdint.h>

#include "cold_policy.h"

// ── Idle foam-health / waterlogging watch ─────────────────────────────────
// Closed-cell foam around the cold core loses thermal resistance if moisture
// enters it. Measuring passive warm-up across quiet idle cycles — compressor
// OFF, carbonator wall warming from kCompOffC (2 C) to kCompOnC (4 C), with
// zero pours and zero refills — detects insulation degradation with no extra
// hardware.
//
// The first kFoamBaselineSamples clean idle cycles establish a unit-specific
// baseline dT/dt (C/hr), persisted in NVS. Subsequent clean cycles update a
// rolling average; when the rolling warm-up rate exceeds kFoamDegradedRatio
// (2.0x) of baseline across kFoamDegradedConfirm consecutive clean cycles, the
// policy flags FoamStatus::Degraded.
namespace machine_policy {

constexpr uint8_t  kFoamBaselineSamples = 5;
constexpr uint8_t  kFoamRollingWindow   = 5;
constexpr float    kFoamDegradedRatio   = 2.0f;
constexpr float    kFoamRecoverRatio    = 1.6f;
constexpr uint8_t  kFoamDegradedConfirm = 2;

constexpr uint32_t kFoamMinIntervalMs   = 60000;            // 1 minute minimum clean rise
constexpr uint32_t kFoamMaxIntervalMs   = 48UL * 3600000UL; // 48 hours maximum
constexpr float    kFoamMinDeltaC       = 1.5f;
constexpr float    kFoamStartMarginC    = 0.5f;             // compressor-off tankC <= kCompOffC + 0.5 C
constexpr float    kFoamMinRateCPerHr   = 0.01f;
constexpr float    kFoamMaxRateCPerHr   = 50.0f;

enum class FoamStatus : uint8_t {
    Calibrating = 0,
    Healthy,
    Degraded,
};

const char *foamStatusName(FoamStatus s);

struct FoamSnapshot {
    float    baselineRateCPerHr;
    float    currentRateCPerHr;
    uint16_t sampleCount;
    uint8_t  degradedStreak;
    bool     degraded;
    uint32_t lastOffS;

    FoamSnapshot();
};

class FoamHealth {
public:
    FoamHealth();

    // Restore persisted calibration and rolling state at boot.
    void load(const FoamSnapshot &snap);
    void snapshot(FoamSnapshot &out) const;

    // Called when the compressor transitions to normal ColdState::Off.
    void onCompressorOff(uint32_t now_ms, float tankC, bool tankValid);

    // Called on each 1-wire tank probe reading while compressor is OFF.
    // Returns true if a clean passive warm-up cycle just completed.
    bool onTankReading(uint32_t now_ms, float tankC, bool tankValid);

    // Called on any pour, refill, valve/pump operation, compressor restart,
    // or cold fault: taints and cancels any in-progress idle measurement.
    void onDisturbance();

    // Directly record one clean idle warm-up cycle (rate in C/hr, off duration in s).
    // Returns true if accepted (within sanity bounds).
    bool recordCleanCycle(float rateCPerHr, uint32_t offSeconds);

    // Clear calibration and history so the next kFoamBaselineSamples clean
    // cycles establish a fresh baseline.
    void reset();

    FoamStatus  status() const;
    const char *statusName() const;
    bool        calibrated() const;
    bool        degraded() const;

    float    baselineRate() const;    // C/hr; 0 before calibration
    float    currentRate() const;     // rolling average C/hr; 0 before first sample
    float    lastRate() const;        // most recent clean cycle C/hr
    float    ratio() const;           // currentRate / baselineRate; 0 before calibration
    uint16_t baselineRateX100() const;
    uint16_t currentRateX100() const;
    uint16_t ratioX100() const;

    uint16_t sampleCount() const;
    uint8_t  degradedStreak() const;
    uint32_t lastOffS() const;

    bool     tracking() const;
    uint32_t trackingElapsedS(uint32_t now_ms) const;
    float    trackingStartC() const;

    bool dirty() const;
    void markSaved();

private:
    static uint16_t toX100(float v);

    float    baseline_rate_;
    float    baseline_sum_;
    float    current_rate_;
    float    last_rate_;
    float    ring_[kFoamRollingWindow];
    uint8_t  ring_count_;
    uint8_t  ring_head_;
    uint16_t sample_count_;
    uint8_t  degraded_streak_;
    bool     degraded_;
    uint32_t last_off_s_;

    bool     tracking_;
    uint32_t start_ms_;
    float    start_c_;

    bool     dirty_;
};

}  // namespace machine_policy
