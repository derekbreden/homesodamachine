#pragma once

#include <stdint.h>

#include "machine_policy.h"

// ── Peristaltic tube care & reed-to-reed wear watch ───────────────────────
// Two zero-hardware safeguards for the KPHM600 peristaltic pump tubes:
//
// 1. 48-hour idle closed-loop recirculation jog (TubeCare):
//    Tracks per-channel elapsed time since the last forward pump run, carrying
//    elapsed offline time across power cycles when the DS3231 RTC is valid.
//    Once a channel sits idle for kTubeCareIdlePeriodMs, it runs a single
//    closed-loop forward jog back to its own atmospheric reservoir (V-E+V-F
//    for A, V-H+V-I for B) with a rotating 55 / 75 / 95 ms pulse so the three
//    rollers never settle back onto the same 120-degree pinch points.
//
// 2. Reed-to-reed duration drift monitoring (TubeWearWatch):
//    Measures exact pump-on milliseconds between adjacent reservoir reed
//    crossings (R1..R4) during steady liquid pumping (dispense, prime, clean
//    water fill and clean flush). Learns a per-channel baseline over the first
//    kTubeWearBaselineSamples valid spans, maintains a smoothed rolling mean,
//    and flags a non-blocking wear warning when consecutive spans exceed
//    1.25x (>25% slowdown) baseline.
namespace machine_policy {

constexpr uint8_t  kTubeCareChannels         = 2;
constexpr uint32_t kTubeCareIdlePeriodS      = 48UL * 3600UL;
constexpr uint32_t kTubeCareIdlePeriodMs     = kTubeCareIdlePeriodS * 1000UL;
constexpr uint32_t kTubeCareBootGraceMs      = 30000UL;  // let boot reeds & leak stick settle
constexpr uint32_t kTubeCareValveLeadMs      = 40UL;     // valves open before pump starts
constexpr uint32_t kTubeCareValveSettleMs    = 40UL;     // valves stay open after pump stops
constexpr uint32_t kTubeCarePersistGapS      = 3600UL;   // throttle routine activity timestamp saves

constexpr uint8_t  kTubeCareJogPatternLen    = 3;
constexpr uint32_t kTubeCareJogDurationsMs[kTubeCareJogPatternLen] = {55UL, 75UL, 95UL};

constexpr uint8_t  kTubeWearBaselineSamples  = 3;
constexpr uint8_t  kTubeWearRollingWindow    = 3;
constexpr uint8_t  kTubeWearConfirmCount     = 2;
constexpr uint16_t kTubeWearDriftPct         = 125;      // >1.25x (>25% slower than baseline)
constexpr uint16_t kTubeWearRecoverPct       = 115;      // <=1.15x smoothed recovers
constexpr uint32_t kTubeWearMinSpanMs        = 2000UL;
constexpr uint32_t kTubeWearMaxSpanMs        = 300000UL;

enum class TubeWearStatus : uint8_t {
    Calibrating = 0,
    Healthy,
    Worn,
};

const char *tubeWearStatusName(TubeWearStatus s);

struct TubeRecircSnapshot {
    uint8_t  jogIndex;
    uint32_t jogCount;
    uint32_t lastActivityClockS;

    TubeRecircSnapshot();
};

struct TubeWearSnapshot {
    uint32_t baselineMs;
    uint32_t smoothedMs;
    uint16_t sampleCount;
    uint8_t  slowStreak;
    bool     worn;

    TubeWearSnapshot();
};

struct TubeCareSnapshot {
    TubeRecircSnapshot recirc[kTubeCareChannels];
    TubeWearSnapshot   wear[kTubeCareChannels];
};

class TubeCare {
public:
    TubeCare();

    // Reset runtime monotonic timers at boot (persisted fields are loaded separately).
    void reset(uint32_t now_ms);

    // Restore persisted jog sequence, count and last-activity RTC timestamp for one channel.
    void loadChannel(uint8_t channel, const TubeRecircSnapshot &snap);
    void snapshotChannel(uint8_t channel, TubeRecircSnapshot &out) const;

    // Apply offline wall-clock time once a valid DS3231 reading is available.
    void syncClock(uint32_t clock_s);

    // Advance monotonic idle clocks (rollover-safe).
    void tick(uint32_t now_ms);

    // Reset a channel's idle clock after normal pumping activity.
    void noteActivity(uint8_t channel, uint32_t clock_s);

    // Record completion of a recirculation jog; advances the 55 -> 75 -> 95 ms
    // rotation, resets idle time, and returns the pulse duration that ran.
    uint32_t completeJog(uint8_t channel, uint32_t clock_s);

    bool     due(uint8_t channel) const;
    int8_t   nextDueChannel() const;
    uint32_t idleMs(uint8_t channel) const;
    uint32_t nextPulseMs(uint8_t channel) const;
    uint8_t  jogIndex(uint8_t channel) const;
    uint32_t jogCount(uint8_t channel) const;
    uint32_t lastActivityClockS(uint8_t channel) const;

    bool dirty() const;
    void markSaved();

private:
    struct Channel {
        uint32_t idle_ms;
        uint32_t last_clock_s;
        uint32_t saved_clock_s;
        uint32_t jog_count;
        uint8_t  jog_index;
        bool     rtc_seeded;
    };

    Channel  ch_[kTubeCareChannels];
    uint32_t last_tick_ms_;
    uint32_t uptime_ms_;
    bool     dirty_;
};

class TubeWearWatch {
public:
    TubeWearWatch();

    void load(const TubeWearSnapshot &snap);
    void snapshot(TubeWearSnapshot &out) const;

    // Accumulate exact pump-on duration while pumping liquid in `dir`.
    void addPumpOnMs(uint32_t dt_ms, LevelMotion dir);

    // Observe the 4-bit reservoir closed-reed mask (bit 0 empty .. bit 3 full).
    // Returns true if an adjacent reed-to-reed span just completed and was accepted.
    bool observeReeds(uint8_t closed_mask, LevelMotion dir);

    // Directly record one measured reed-to-reed pump-on duration.
    bool recordSpan(uint32_t span_ms);

    // Cancel any in-progress partial span without discarding baseline/history.
    void onDisturbance();

    // Clear learned baseline and wear warning (e.g. after tube replacement).
    void reset();

    TubeWearStatus status() const;
    const char    *statusName() const;
    bool           calibrated() const;
    bool           worn() const;

    uint32_t baselineMs() const;
    uint32_t smoothedMs() const;
    uint32_t lastSpanMs() const;
    float    ratio() const;
    uint16_t ratioX100() const;
    uint16_t sampleCount() const;
    uint8_t  slowStreak() const;
    uint8_t  anchorReed() const;
    uint32_t accumPumpMs() const;

    bool dirty() const;
    void markSaved();

private:
    uint32_t    baseline_ms_;
    uint64_t    baseline_sum_;
    uint32_t    smoothed_ms_;
    uint32_t    last_span_ms_;
    uint32_t    ring_[kTubeWearRollingWindow];
    uint8_t     ring_count_;
    uint8_t     ring_head_;
    uint16_t    sample_count_;
    uint8_t     slow_streak_;
    bool        worn_;

    uint8_t     anchor_reed_;
    LevelMotion anchor_dir_;
    uint32_t    accum_pump_ms_;
    bool        dirty_;
};

}  // namespace machine_policy
