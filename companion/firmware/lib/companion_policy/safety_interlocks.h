#pragma once

#include <stddef.h>
#include <stdint.h>

#include "companion_config.h"
#include "dosing_controller.h"

// Hardware safety interlocks, privacy shutter & CM4 power gating, Hall-gated
// 0.000 V dead-rail pogo power supervisor, 10 Hz WDT_HEARTBEAT generator,
// HW_SAFETY_FB latch logging, ATtiny202 6.50 s cumulative ON-time model,
// V12_DIV_ADC brownout/overvoltage guard, and SettingRevision (SET_IF) atomic
// compare-and-set authority matching ios/SodaMachine/EXPERIENCE.md.
namespace companion_policy {

// ── Pogo Dead-Rail Supervisor (TPS2553DDBVR + TRAY_HALL_DET) ──────────────
enum class PogoState : uint8_t {
    Detached      = 0,  // 0.000 V dead-rail on exposed flush female base pads
    Powered       = 1,  // tray seated, no fault, 3V3_POGO active & BSS138 enabled
    FaultCooldown = 2,  // TPS2553 /FAULT tripped; rail forced 0.000 V during cooldown
    FaultLatched  = 3,  // persistent wet short; locked 0.000 V until tray detached
};

enum class V12State : uint8_t {
    Nominal     = 0,
    Brownout    = 1,
    Overvoltage = 2,
};

enum class HwFaultKind : uint8_t {
    None            = 0,
    SafetyFbDropped = 1,
    V12Brownout     = 2,
    V12Overvoltage  = 3,
    PogoShort       = 4,
    AttinyCeiling   = 5,
};

struct HwFaultEntry {
    uint32_t    timestamp_ms;
    HwFaultKind kind;
    PumpChannel channel;
    uint16_t    v12_mv;

    HwFaultEntry();
};

constexpr uint8_t kHwFaultLogCapacity = 16;

struct SafetyInputs {
    bool     shutter_closed;     // GPIO43 SHUTTER_STAT (after gpio_reset_pin(43))
    bool     cloud_paused;       // user-initiated Cloud Pause in iOS Settings
    bool     tray_hall_detected; // Base Hall switch: magnet seated at Y=0
    bool     pogo_fault_n;       // GPIO2 TPS2553 /FAULT (active-LOW: false == short!)
    bool     hw_safety_fb;       // GPIO12 HW_SAFETY_OK from 74LVC1G08GW
    uint16_t v12_adc_mv;         // GPIO1 V12_DIV_ADC millivolts (100k/10k divider)

    SafetyInputs();
};

struct SafetyOutputs {
    bool      cm4_pwr_en;       // GPIO18 CM4_PWR_EN
    bool      cm4_rail_active;  // effective 5V_CM4 = cm4_pwr_en && !shutter_closed
    bool      pogo_pwr_en;      // GPIO42 POGO_PWR_EN (effective rail = pogo_pwr_en && tray_hall)
    bool      pogo_rail_active; // true iff 3V3_POGO is live and BSS138 I2C1 is enabled
    bool      wdt_heartbeat;    // GPIO11 10 Hz toggle output for TPS3823 + ATtiny202
    bool      hw_safety_ok;     // filtered hardware safety OK
    bool      v12_fault;        // true during Brownout or Overvoltage
    uint16_t  v12_mv;           // reconstructed 12 V rail in mV
    V12State  v12_state;
    PogoState pogo_state;

    SafetyOutputs();
};

// Converts V12_DIV_ADC millivolts across the 100 kOhm / 10 kOhm divider to V12 mV.
uint16_t adcMvToV12Mv(uint16_t adc_mv);

class SafetyInterlocks {
public:
    SafetyInterlocks();

    void reset();

    // Deterministic service tick; call every control cycle (<= 10 ms).
    SafetyOutputs tick(uint32_t now_ms, const SafetyInputs &inputs,
                       PumpChannel active_pump = PumpChannel::None);

    // 10 Hz WDT_HEARTBEAT square-wave generator (50 ms half-period).
    bool serviceHeartbeat(uint32_t now_ms);

    // Persistent fault ring buffer inspection.
    uint8_t      faultLogCount() const { return fault_count_; }
    uint32_t     totalFaultEvents() const { return total_faults_; }
    HwFaultEntry faultLogEntry(uint8_t index_newest_first) const;
    uint32_t     pogoFaultCount() const { return pogo_fault_count_; }
    uint32_t     hwSafetyDropCount() const { return hw_safety_drop_count_; }
    PogoState    pogoState() const { return pogo_state_; }
    V12State     v12State() const { return v12_state_; }
    bool         heartbeatLevel() const { return wdt_level_; }

private:
    void logFault(uint32_t now_ms, HwFaultKind kind, PumpChannel ch, uint16_t v12_mv);

    bool         wdt_initialized_;
    bool         wdt_level_;
    uint32_t     wdt_last_toggle_ms_;

    PogoState    pogo_state_;
    uint32_t     pogo_fault_ms_;
    uint8_t      pogo_retry_count_;
    uint32_t     pogo_fault_count_;

    V12State     v12_state_;
    bool         prev_hw_safety_fb_;
    uint32_t     hw_safety_drop_count_;

    HwFaultEntry fault_log_[kHwFaultLogCapacity];
    uint8_t      fault_head_;
    uint8_t      fault_count_;
    uint32_t     total_faults_;
};

// ── ATtiny202 Independent Hardware Safety Supervisor Model (§4.3) ─────────
// Models the frozen non-OTA 8-pin ATtiny202-SSNR: integrates cumulative motor
// ON-time per channel independently up to 6.50 s (6500 ms), resetting a channel
// after 3.00 s (3000 ms) of continuous OFF. Trips MAXRUN_OK = false on breach.
class AttinySupervisorModel {
public:
    AttinySupervisorModel();
    void     reset();
    void     tick(uint32_t dt_ms, const PumpCommand &cmd);
    bool     maxRunOk() const { return !tripped_; }
    bool     tripped() const { return tripped_; }
    uint32_t onTimeMs(PumpChannel ch) const;
    uint32_t offTimeMs(PumpChannel ch) const;

private:
    double   on_ms_[2];
    uint32_t off_ms_[2];
    bool     tripped_;
};

// ── SettingRevision (SET_IF) Atomic Authority (EXPERIENCE.md) ─────────────
enum class SettingKey : uint8_t {
    ActiveChannel = 0,
    FlavorKindA   = 1,
    FlavorKindB   = 2,
    MixRatioA     = 3,
    MixRatioB     = 4,
    FlavorNameA   = 5,
    FlavorNameB   = 6,
    CloudPaused   = 7,
    UnitName      = 8,
    SoundVolume   = 9,
    AutoUpdate    = 10,
    Count         = 11,
};

enum class SettingResult : uint8_t {
    Ok           = 0,
    Conflict     = 1,
    OutOfRange   = 2,
    StorageError = 3,
    InvalidKey   = 4,
};

constexpr uint8_t kSettingValueMax = 24;

struct SettingValue {
    uint8_t length;
    uint8_t bytes[kSettingValueMax];

    SettingValue();
    static SettingValue fromU8(uint8_t v);
    static SettingValue fromText(const char *str);
    bool                equals(const SettingValue &other) const;
};

struct SettingSnapshot {
    SettingKey    key;
    SettingResult result;
    uint64_t      revision;
    SettingValue  value;

    SettingSnapshot();
};

class SettingAuthority {
public:
    SettingAuthority();

    // Establishes a strictly newer durable boot epoch (0 = storage failure).
    void begin(uint32_t boot_epoch);
    void loadDefaults();

    bool     ready() const { return boot_epoch_ != 0; }
    bool     dirty() const { return dirty_; }
    void     clearDirty() { dirty_ = false; }
    uint32_t bootEpoch() const { return boot_epoch_; }

    SettingSnapshot snapshot(SettingKey key, SettingResult result = SettingResult::Ok) const;

    // Atomic conditional write (SET_IF): compares expected_revision against the
    // live revision; applies and advances counter (even for equal bytes) on match,
    // or returns Conflict with the current authoritative value and revision.
    SettingSnapshot setIf(SettingKey key, uint64_t expected_revision, const uint8_t *bytes,
                          uint8_t length);

    // Local device mutation (e.g., front button cycling ActiveChannel). Always
    // advances revision so phones holding an older revision receive Conflict.
    SettingSnapshot setLocal(SettingKey key, const uint8_t *bytes, uint8_t length);

    static bool isValidValue(SettingKey key, const uint8_t *bytes, uint8_t length);

private:
    static uint64_t makeRevision(uint32_t epoch, uint32_t counter);
    static int      keyIdx(SettingKey key);

    uint32_t     boot_epoch_;
    uint32_t     counters_[static_cast<uint8_t>(SettingKey::Count)];
    SettingValue values_[static_cast<uint8_t>(SettingKey::Count)];
    bool         dirty_;
};

}  // namespace companion_policy
