#pragma once

#include <stdint.h>

// ── Sump leak stick (HSM-0589 on SIG-13) ──────────────────────────────────
// Differential sealed-capacitive leak blade on J4.IO23 (SEL) and J4.IO27 (FREQ).
// U1B runs the upper dry reference comb when SEL is LOW (~250-400 kHz dry);
// U1A runs the lower sump comb when SEL is HIGH (~0.67 * f_ref dry, from R2/R1 = 200k/300k).
//
// Ratio comparison cancels temperature and humidity drift; f_ref itself catches
// an unplugged stick (0 Hz) or a deep flood that submerges both combs (< 120 kHz).
// Three consecutive wet or deep-flood samples confirm and latch a leak. The latch
// holds until cleared once dry (or force-cleared from the bench console).
// An unconnected or faulted stick reports SensorFault without tripping the leak
// latch, matching how missing 1-wire probes behave on bench units.
namespace machine_policy {

constexpr uint32_t kLeakRefFloodFloorHz    = 120000;   // below this while > 0: deep flood
constexpr uint32_t kLeakMaxValidHz         = 2000000;  // above 2 MHz: invalid / noise
constexpr float    kLeakRatioDryMin        = 0.60f;
constexpr float    kLeakRatioDryMax        = 0.74f;
constexpr float    kLeakRatioWetMax        = 0.55f;
constexpr float    kLeakRatioFaultMin      = 0.85f;

constexpr uint8_t  kLeakConfirmSamples      = 3;
constexpr uint8_t  kLeakFaultConfirmSamples = 3;
constexpr uint8_t  kLeakDryConfirmSamples   = 3;

enum class LeakSampleKind : uint8_t {
    Dry = 0,
    Marginal,     // between dry and wet/fault thresholds; neither confirms nor clears
    Wet,          // ratio < 0.55
    DeepFlood,    // 0 < f_ref < 120 kHz
    SensorFault,  // f_ref == 0, f_sense == 0, out of range, or ratio > 0.85 (SEL stuck)
};

enum class LeakState : uint8_t {
    Unknown = 0,
    Dry,
    Leak,         // latched sump leak
    DeepFlood,    // latched deep flood (reference comb submerged)
    SensorFault,  // unplugged, open wire, or SEL stuck
};

float          leakRatio(uint32_t fRefHz, uint32_t fSenseHz);
LeakSampleKind classifyLeakSample(uint32_t fRefHz, uint32_t fSenseHz);
const char    *leakStateName(LeakState s);
const char    *leakSampleName(LeakSampleKind k);

class LeakMonitor {
public:
    LeakMonitor();

    // Feed one complete SEL=LOW / SEL=HIGH frequency measurement pair.
    void sample(uint32_t fRefHz, uint32_t fSenseHz);

    // Clear a latched leak. Refuses unless force is true or live readings are
    // confirmed dry (kLeakDryConfirmSamples consecutive Dry samples).
    bool clear(bool force = false);

    // Restore a persisted Leak or DeepFlood latch at boot; live dry confirmation
    // is still required before clear(false) succeeds.
    void restoreLatch(LeakState latchedState);

    void reset();

    LeakState      state() const;
    LeakSampleKind lastSample() const;
    const char    *stateName() const;
    const char    *sampleName() const;

    bool tripped() const;      // latched Leak or DeepFlood
    bool sensorFault() const;  // unlatched SensorFault
    bool liveDry() const;      // recent samples confirmed Dry
    bool liveWet() const;      // recent samples confirmed Wet or DeepFlood
    bool liveFault() const;    // recent samples confirmed SensorFault

    uint32_t lastRefHz() const;
    uint32_t lastSenseHz() const;
    float    ratio() const;
    uint16_t ratioX1000() const;

    uint8_t  wetStreak() const;
    uint8_t  dryStreak() const;
    uint8_t  faultStreak() const;

private:
    LeakState      state_;
    LeakSampleKind last_sample_;
    bool           latched_;
    bool           live_dry_;
    bool           live_wet_;
    uint32_t       last_ref_hz_;
    uint32_t       last_sense_hz_;
    uint8_t        wet_streak_;
    uint8_t        dry_streak_;
    uint8_t        fault_streak_;
};

}  // namespace machine_policy
