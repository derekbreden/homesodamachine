#pragma once

#include <stdint.h>

// Canonical locked constants and shared enums for Home Soda Machine Companion.
// Single source of truth across companion_policy, ESP32-S3 firmware, 1.47" UI,
// and host integration/soak tests. Mirrors companion/ARCHITECTURE.md §§0, 2.5, 3, 4, 5.
namespace companion_policy {

// ── Mix Ratio & Fluidics (ARCHITECTURE.md §§0, 3.1, 5.1) ──────────────────
constexpr float    kRatioWaterToConc          = 19.0f;   // 1:19 water-to-concentrate (1:20 beverage)
constexpr float    kDefaultTapFlowMlPerSec    = 43.7f;   // calibrated Touch-Flo / Lillium water rate
constexpr float    kLaminarRateMlPerSec       = 2.30f;   // 20 kHz PWM gentle laminar rate (0.90 m/s)
constexpr float    kFullSpeedRateMlPerSec     = 14.30f;  // 100% duty KPHM600 rate (~93 mL in 6.5 s)
constexpr float    kRinseRateMlPerSec         = 13.33f;  // ~80 mL warm-water rinse in 6.0 s
constexpr uint32_t kLaminarPwmFreqHz          = 20000;   // 20 kHz silent DRV8870 LEDC PWM
constexpr float    kLaminarPwmDutyMinPct      = 35.0f;
constexpr float    kLaminarPwmDutyNomPct      = 40.0f;
constexpr float    kLaminarPwmDutyMaxPct      = 45.0f;
constexpr float    kConcentrateDensityGPerMl  = 1.00f;   // nominal diet concentrate density for scale subtraction
constexpr float    kIceDensityGPerMl          = 0.917f;  // solid water ice density for Mode C ice-void eq.
constexpr float    kLineStandingVolumeMl      = 7.8f;    // wetted PTFE + BPT + LLDPE per channel

// ── Safety Ceilings & Watchdogs (ARCHITECTURE.md §4.3) ────────────────────
constexpr float    kSoftMaxDoseMl             = 65.0f;   // firmware soft cap per pour
constexpr float    kHwMaxDoseMl               = 93.0f;   // ATtiny202 absolute physical ceiling
constexpr float    kHwWatchdogCeilingSec      = 6.50f;   // ATtiny202 cumulative ON-time limit per channel
constexpr uint32_t kHwWatchdogCeilingMs       = 6500;
constexpr uint32_t kHwWatchdogIdleResetMs     = 3000;    // continuous OFF required to reset channel timer
constexpr uint32_t kMcuWdtTimeoutMs           = 1600;    // TPS3823-33DBVR freeze supervisor timeout
constexpr uint32_t kWdtHeartbeatHz            = 10;      // GPIO11 WDT_HEARTBEAT frequency
constexpr uint32_t kWdtHeartbeatPeriodMs      = 100;
constexpr uint32_t kWdtHeartbeatHalfPeriodMs  = 50;

// ── Anti-Drip & Maintenance Timing (ARCHITECTURE.md §§2.1, 3.1) ───────────
constexpr uint32_t kBrakeMs                   = 15;      // DRV8870 active brake (IN1=1, IN2=1)
constexpr uint32_t kRelaxReverseMs            = 35;      // DRV8870 pressure-relaxation pulse (IN1=0, IN2=1)
constexpr uint32_t kAirClearReverseMs         = 1500;    // automatic reverse air-clear (door open / 48 h idle)
constexpr uint32_t kReprimeForwardMs          = 900;     // automatic quiet re-prime on bay door close
constexpr uint32_t kPostIdlePreprimeMs        = 700;     // pre-prime on next pour after stagnant air-clear
constexpr uint32_t kRinseMaxMs                = 6000;    // BLE-gated Cup Rinse forward phase (< 6.5 s HW cap)
constexpr uint32_t kRinseAirClearMs           = 2000;    // post-rinse air-clear reverse phase
constexpr uint32_t kStagnantIdleHours         = 48;      // idle threshold for automatic stagnant air-clear
constexpr uint64_t kStagnantIdleSec           = 48ULL * 3600ULL;

// ── Vision Auth Lease & Latency Budgets (ARCHITECTURE.md §§5.1, 5.2) ──────
constexpr uint32_t kAuthTtlMs                 = 1500;    // max cloud pre-auth lease lifetime
constexpr float    kCloudPreAuthProbMin       = 0.92f;   // minimum is_drinkware_prob for Start=AND
constexpr float    kModeCUncertaintyAskPct    = 22.0f;   // sigma > 22% forces ASK_USER_CONFIRM (0.00 mL blind)
constexpr uint32_t kModeAStartLatencyMaxMs    = 65;
constexpr uint32_t kModeAStopLatencyMaxMs     = 40;
constexpr uint32_t kModeBLiftOffLatencyMaxMs  = 15;
constexpr uint32_t kModeDPressLatencyMaxMs    = 20;
constexpr uint32_t kModeCSettleMs             = 800;

// ── Gravimetric Scale Tray (NAU7802 @ 80 SPS, ARCHITECTURE.md §§2.4, 5.1) ─
constexpr uint32_t kScaleSampleRateHz         = 80;
constexpr uint32_t kScaleSamplePeriodMs       = 12;      // ~12.5 ms per sample at 80 SPS
constexpr float    kImpReserveGrams           = 7.5f;    // F_imp jet momentum reserve during active stream
constexpr float    kLiftOffDropGrams          = 15.0f;   // instant cutoff on -15 g cup lift-off
constexpr float    kScaleMinCupMassGrams      = 40.0f;   // minimum cup weight seated on tray
constexpr float    kScalePourStartGrams       = 10.0f;   // raw delta above baseline to start Mode B pour
constexpr uint32_t kScaleSettleReleaseMs      = 200;     // quiet window after water stops to release F_imp
constexpr float    kScaleNoiseBandGrams       = 1.2f;    // quiet delta band for settling detection

// ── Manual Tactile Control (ARCHITECTURE.md §§2.5, 5.1) ───────────────────
constexpr uint32_t kManualBtnDebounceMs       = 25;
constexpr uint32_t kManualBtnHoldThresholdMs  = 250;     // <250 ms short-tap cycles; >=250 ms holds Mode D
constexpr float    kManualPresetMl[4]         = {5.0f, 12.0f, 18.0f, 24.0f};
constexpr float    kCupMultiplierMin          = 0.50f;
constexpr float    kCupMultiplierMax          = 2.00f;

// ── Bottle Capacity & Freshness Chemistry (ARCHITECTURE.md §3.2) ──────────
constexpr float    kDefaultBottleMl           = 440.0f;
constexpr float    kLowBottleWarnPct          = 15.0f;
constexpr float    kEmptyBottleFloorMl        = 5.0f;
constexpr uint32_t kSecondsPerDay             = 86400UL;
constexpr uint32_t kDietMtnDewAmberDays       = 14;
constexpr uint32_t kDietMtnDewSwapDays        = 21;
constexpr float    kPepsiZeroRefTempC         = 23.0f;
constexpr float    kPepsiZeroAmberEquivDays   = 21.0f;
constexpr float    kPepsiZeroSwapEquivDays    = 35.0f;
constexpr float    kPepsiZeroArrheniusEaOverR = 9000.0f; // aspartame hydrolysis Ea/R (K)
constexpr uint32_t kDietPepsiFreshnessDays    = 60;
constexpr uint32_t kFullSugarRinseDays        = 7;

// ── Power & Dead-Rail Protection (ARCHITECTURE.md §§4.2, 4.4) ─────────────
constexpr uint16_t kV12NominalMv              = 12000;
constexpr uint16_t kV12BrownoutTripMv         = 10200;
constexpr uint16_t kV12BrownoutRecoverMv      = 10800;
constexpr uint16_t kV12OvervoltTripMv         = 14200;
constexpr uint16_t kV12OvervoltRecoverMv      = 13600;
constexpr float    kV12DividerRatio           = 11.0f;   // 100 kOhm / 10 kOhm
constexpr uint32_t kPogoShortRetryDelayMs     = 2000;
constexpr uint8_t  kPogoMaxFaultRetries       = 3;

// ── UART Links & Wire Limits (ARCHITECTURE.md §4.4) ───────────────────────
constexpr uint32_t kCm4UartBaud               = 921600;
constexpr uint32_t kDisplayUartBaud           = 921600;
constexpr uint16_t kWireMaxPayloadBytes       = 128;

// ── Shared Domain Enums ───────────────────────────────────────────────────
enum class ActiveChannel : uint8_t {
    FlavorA    = 0,
    PlainWater = 1,
    FlavorB    = 2,
};

enum class PumpChannel : uint8_t {
    A    = 0,
    B    = 1,
    None = 255,
};

enum class OperatingMode : uint8_t {
    Idle                  = 0,
    ModeA_LiveCoDispense  = 1,
    ModeB_OfflineScale    = 2,
    ModeB_VisionScale     = 3,
    ModeC_PreFilledMagic  = 4,
    ModeD_OfflineButton   = 5,
    Maintenance           = 6,
};

enum class MotorAction : uint8_t {
    Coast      = 0,  // IN1=0, IN2=0
    ForwardPwm = 1,  // IN1=20kHz PWM, IN2=0
    Brake      = 2,  // IN1=1, IN2=1 (15 ms)
    Reverse    = 3,  // IN1=0, IN2=PWM/1 (35 ms relaxation or air-clear)
};

enum class CloudVerdict : uint8_t {
    None                = 0,
    AuthorizePour       = 1,
    AskUserConfirm      = 2,
    VetoNonDrinkware    = 3,
    VetoAlreadyFlavored = 4,
};

// All 6 adversarial negative traps from ARCHITECTURE.md §5.3 (S15–S20).
enum class TrapKind : uint8_t {
    None                     = 0,
    BareHandOnly             = 1,  // S15
    KitchenSponge            = 2,  // S16
    DishOrPot                = 3,  // S17
    PetBowl                  = 4,  // S18
    EmptySinkOrStaticGlass   = 5,  // S19
    PitcherOrAlreadyFlavored = 6,  // S20
};

enum class FlavorKind : uint8_t {
    DietMountainDew  = 0,
    PepsiZeroSugar   = 1,
    DietPepsi        = 2,
    FullSugarSyrup   = 3,
    GenericZeroSugar = 4,
};

enum class FreshnessAlert : uint8_t {
    Fresh           = 0,
    AmberNudge      = 1,
    SwapRecommended = 2,
    RinseReminder   = 3,
};

inline PumpChannel channelToPump(ActiveChannel ch) {
    if (ch == ActiveChannel::FlavorA) return PumpChannel::A;
    if (ch == ActiveChannel::FlavorB) return PumpChannel::B;
    return PumpChannel::None;
}

inline ActiveChannel nextActiveChannel(ActiveChannel ch) {
    switch (ch) {
        case ActiveChannel::FlavorA:    return ActiveChannel::PlainWater;
        case ActiveChannel::PlainWater: return ActiveChannel::FlavorB;
        case ActiveChannel::FlavorB:    return ActiveChannel::FlavorA;
    }
    return ActiveChannel::PlainWater;
}

inline uint32_t elapsedMs(uint32_t now_ms, uint32_t since_ms) {
    return static_cast<uint32_t>(now_ms - since_ms);
}

}  // namespace companion_policy
