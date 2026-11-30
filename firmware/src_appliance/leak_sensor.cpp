#include <Arduino.h>
#include <driver/gpio.h>
#include <driver/pulse_cnt.h>

#include "leak_sensor.h"
#include "pins.h"

namespace {

constexpr uint32_t kPeriodMs       = 500;    // measurement cycle period
constexpr uint32_t kSettleMs       = 10;     // oscillator startup after SEL toggle
constexpr uint32_t kGateUs         = 10000;  // 10 ms pulse-count gate (300 kHz -> 3000 counts)
constexpr uint32_t kMaxGateUs      = 25000;  // discard cycle if main loop stalled mid-gate
constexpr int      kPcntHighLimit  = 30000;  // below signed 16-bit max (32767)
constexpr uint32_t kGlitchFilterNs = 100;

enum class Phase : uint8_t {
    Idle = 0,
    RefSettle,
    RefGate,
    SenseSettle,
    SenseGate,
};

pcnt_unit_handle_t    pcntUnit  = nullptr;
pcnt_channel_handle_t pcntChan  = nullptr;
bool                  hwReady   = false;
Phase                 phase     = Phase::Idle;
uint32_t              lastMs    = 0;
uint32_t              phaseMs   = 0;
uint32_t              gateUs    = 0;
uint32_t              pendingRef = 0;

void startGate() {
    pcnt_unit_stop(pcntUnit);
    pcnt_unit_clear_count(pcntUnit);
    gateUs = micros();
    pcnt_unit_start(pcntUnit);
}

bool finishGate(uint32_t &hzOut) {
    pcnt_unit_stop(pcntUnit);
    const uint32_t elapsedUs = micros() - gateUs;
    int count = 0;
    pcnt_unit_get_count(pcntUnit, &count);
    if (elapsedUs == 0 || elapsedUs > kMaxGateUs) return false;
    if (count <= 0) {
        hzOut = 0;
    } else {
        hzOut = static_cast<uint32_t>((static_cast<uint64_t>(count) * 1000000ULL) / elapsedUs);
    }
    return true;
}

}  // namespace

void leakSensorBegin() {
    pinMode(PIN_LEAK_SEL, OUTPUT);
    digitalWrite(PIN_LEAK_SEL, LOW);

    if (hwReady) return;

    pcnt_unit_config_t unitCfg{};
    unitCfg.low_limit  = -1;
    unitCfg.high_limit = kPcntHighLimit;
    if (pcnt_new_unit(&unitCfg, &pcntUnit) != ESP_OK) return;

    pcnt_glitch_filter_config_t filterCfg{};
    filterCfg.max_glitch_ns = kGlitchFilterNs;
    pcnt_unit_set_glitch_filter(pcntUnit, &filterCfg);

    pcnt_chan_config_t chanCfg{};
    chanCfg.edge_gpio_num  = PIN_LEAK_FREQ;
    chanCfg.level_gpio_num = -1;
    if (pcnt_new_channel(pcntUnit, &chanCfg, &pcntChan) != ESP_OK) {
        pcnt_del_unit(pcntUnit);
        pcntUnit = nullptr;
        return;
    }

    pcnt_channel_set_edge_action(pcntChan,
                                 PCNT_CHANNEL_EDGE_ACTION_INCREASE,
                                 PCNT_CHANNEL_EDGE_ACTION_HOLD);
    pcnt_channel_set_level_action(pcntChan,
                                  PCNT_CHANNEL_LEVEL_ACTION_KEEP,
                                  PCNT_CHANNEL_LEVEL_ACTION_KEEP);

    // Pull FREQ down so an unplugged stick reads cleanly 0 Hz rather than floating.
    gpio_set_pull_mode(static_cast<gpio_num_t>(PIN_LEAK_FREQ), GPIO_PULLDOWN_ONLY);

    if (pcnt_unit_enable(pcntUnit) != ESP_OK) {
        pcnt_del_channel(pcntChan);
        pcnt_del_unit(pcntUnit);
        pcntChan = nullptr;
        pcntUnit = nullptr;
        return;
    }

    hwReady = true;
    phase   = Phase::Idle;
    lastMs  = millis() - kPeriodMs;
}

bool leakSensorReady() { return hwReady; }

bool leakSensorService(uint32_t nowMs, uint32_t &refHz, uint32_t &senseHz) {
    if (!hwReady) return false;

    switch (phase) {
        case Phase::Idle:
            if (nowMs - lastMs < kPeriodMs) return false;
            digitalWrite(PIN_LEAK_SEL, LOW);
            phaseMs = nowMs;
            phase   = Phase::RefSettle;
            return false;

        case Phase::RefSettle:
            if (nowMs - phaseMs < kSettleMs) return false;
            startGate();
            phase = Phase::RefGate;
            return false;

        case Phase::RefGate:
            if ((uint32_t)(micros() - gateUs) < kGateUs) return false;
            if (!finishGate(pendingRef)) {
                digitalWrite(PIN_LEAK_SEL, LOW);
                lastMs = nowMs;
                phase  = Phase::Idle;
                return false;
            }
            digitalWrite(PIN_LEAK_SEL, HIGH);
            phaseMs = nowMs;
            phase   = Phase::SenseSettle;
            return false;

        case Phase::SenseSettle:
            if (nowMs - phaseMs < kSettleMs) return false;
            startGate();
            phase = Phase::SenseGate;
            return false;

        case Phase::SenseGate: {
            if ((uint32_t)(micros() - gateUs) < kGateUs) return false;
            uint32_t measuredSense = 0;
            const bool ok = finishGate(measuredSense);
            digitalWrite(PIN_LEAK_SEL, LOW);
            lastMs = nowMs;
            phase  = Phase::Idle;
            if (!ok) return false;
            refHz   = pendingRef;
            senseHz = measuredSense;
            return true;
        }
    }
    return false;
}
