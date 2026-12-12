#include <Arduino.h>
#include <Preferences.h>
#include <Wire.h>
#include <driver/gpio.h>
#include <driver/i2s_std.h>
#include <math.h>
#include <string.h>

#include <NimBLEDevice.h>

#include "bottle_lifecycle.h"
#include "companion_config.h"
#include "dosing_controller.h"
#include "pins.h"
#include "safety_interlocks.h"
#include "wire_protocol.h"

// Production ESP32-S3-WROOM-1-N16R8 mainboard controller for Home Soda Machine Companion.
// Integrates all pure C++11 companion_policy modules with real hardware drivers:
//   - LEDC 20 kHz DRV8870 PWM (Pump A/B) + 20 kHz CRI-90 fill ring + 4 kHz buzzer
//   - I2C0 (400 kHz): VL53L5CX (0x29), VEML7700 (0x10), LM75A bay temp (0x48)
//   - I2C1 (100 kHz behind BSS138 dead-rail): NAU7802 80 SPS load-cell ADC (0x2A)
//   - I2S0 (16 kHz/24-bit): MSM261S4030H0R local-RAM-only Goertzel splash onset (zero upload!)
//   - UART1 (921.6k): CM4102000 vision link via wire_protocol (TinyProto-compatible)
//   - UART2 (921.6k): Waveshare 1.47" Big Blue UI link via wire_protocol
//   - NimBLE GATT bridge: atomic SettingRevision (SET_IF) + BLE-proximity Cup Rinse

using namespace companion_policy;

namespace {

// ── LEDC PWM channels (ESP32-S3 Arduino 3.x ledcAttach) ───────────────────
constexpr uint8_t  kPumpPwmResBits   = 10;
constexpr uint32_t kPumpPwmMaxDuty   = (1u << kPumpPwmResBits) - 1u;
constexpr uint32_t kBuzzerFreqHz     = 4000;
constexpr uint32_t kControlTickMs    = 10;   // 100 Hz deterministic main control loop
constexpr uint32_t kScalePollMs      = 12;   // ~80 SPS NAU7802 poll cadence
constexpr uint32_t kTempPollMs       = 1000; // 1 Hz LM75A + VEML7700 poll
constexpr uint32_t kTelemetryTxMs    = 50;   // 20 Hz telemetry to CM4 & 1.47" display
constexpr uint32_t kNvsFlushDelayMs      = 2000; // deferred flash persistence in quiet loop
constexpr uint32_t kPogoReprobeWindowMs  = 60;   // post-cooldown grace window to re-probe NAU7802

// ── BLE Nordic UART Service (matches ios/SodaMachine BLEManager.swift & CompanionWireCodec) ─
constexpr const char *kBleNusServiceUuid = "6E400001-B5A3-F393-E0A9-E50E24DCCA9E";
constexpr const char *kBleNusRxCharUuid  = "6E400002-B5A3-F393-E0A9-E50E24DCCA9E";
constexpr const char *kBleNusTxCharUuid  = "6E400003-B5A3-F393-E0A9-E50E24DCCA9E";

// ── Policy Engines ────────────────────────────────────────────────────────
DosingController    g_dosing;
BottleLifecycle     g_bottles;
SafetyInterlocks    g_safety;
SettingAuthority    g_settings;
ManualButtonHandler g_manual_btn;

wire::FrameDecoder  g_cm4_rx;
wire::FrameDecoder  g_disp_rx;
wire::FrameDecoder  g_ble_rx;

// ── Peripheral Buses & Persistent Storage ─────────────────────────────────
TwoWire     g_i2c0(0);
TwoWire     g_i2c1(1);
HardwareSerial g_cm4_uart(1);
HardwareSerial g_disp_uart(2);
Preferences g_prefs;

i2s_chan_handle_t g_mic_rx_chan = nullptr;

// ── Live Sensor & Link State ──────────────────────────────────────────────
volatile bool g_tof_irq_pending = false;

bool     g_ble_connected         = false;
bool     g_magic_subscribed      = true;
bool     g_cloud_paused          = false;
bool     g_cm4_link_alive        = false;
uint32_t g_cm4_last_rx_ms        = 0;
uint32_t g_wake_counter          = 0;
uint8_t  g_cm4_ram_ring_count    = 0;
bool     g_cm4_cam_streaming     = false;

wire::PourAuthFrame g_latest_auth;
bool     g_user_screen_confirm   = false;
float    g_user_confirm_ml       = 0.0f;

float    g_bay_temp_c            = 23.0f;
float    g_ambient_lux           = 200.0f;
bool     g_tof_pullaway          = false;
bool     g_tof_clear_dropout     = false;
bool     g_scale_ready           = false;
float    g_scale_mass_g          = 0.0f;
int32_t  g_scale_zero_offset     = 0;
int32_t  g_scale_last_raw_counts = 0;
float    g_scale_counts_per_g    = 420.0f;
uint32_t g_pogo_reprobe_until_ms = 0;
PogoState g_prev_pogo_state      = PogoState::Detached;

bool     g_acoustic_splash_onset = false;
uint8_t  g_tx_seq                = 0;
uint32_t g_last_control_ms       = 0;
uint32_t g_last_scale_ms         = 0;
uint32_t g_last_env_ms           = 0;
uint32_t g_last_telem_ms         = 0;
uint32_t g_last_sec_ms           = 0;
uint32_t g_last_dirty_ms         = 0;

NimBLECharacteristic *g_ble_nus_tx_char = nullptr;

void IRAM_ATTR onTofIntFalling() {
    g_tof_irq_pending = true;
}

// ── Hardware Drivers (Local-Only, Zero Audio Upload) ──────────────────────

void applyPumpHardware(const PumpCommand &cmd) {
    // Default both channels to safe coast (0, 0).
    ledcWrite(companion_pins::kPumpAIn1, 0);
    ledcWrite(companion_pins::kPumpAIn2, 0);
    ledcWrite(companion_pins::kPumpBIn1, 0);
    ledcWrite(companion_pins::kPumpBIn2, 0);

    if (cmd.channel == PumpChannel::None || cmd.action == MotorAction::Coast) {
        return;
    }

    const int in1 = (cmd.channel == PumpChannel::A) ? companion_pins::kPumpAIn1
                                                    : companion_pins::kPumpBIn1;
    const int in2 = (cmd.channel == PumpChannel::A) ? companion_pins::kPumpAIn2
                                                    : companion_pins::kPumpBIn2;

    if (cmd.action == MotorAction::Brake) {
        ledcWrite(in1, kPumpPwmMaxDuty);
        ledcWrite(in2, kPumpPwmMaxDuty);
        return;
    }

    float duty = cmd.duty_pct;
    if (duty < 0.0f) duty = 0.0f;
    if (duty > 100.0f) duty = 100.0f;
    const uint32_t counts = static_cast<uint32_t>((duty * 0.01f) * kPumpPwmMaxDuty + 0.5f);

    if (cmd.action == MotorAction::ForwardPwm) {
        ledcWrite(in1, counts);
        ledcWrite(in2, 0);
    } else if (cmd.action == MotorAction::Reverse) {
        ledcWrite(in1, 0);
        ledcWrite(in2, counts);
    }
}

void updateFillRingPwm(bool cup_present, float lux, bool shutter_closed) {
    if (shutter_closed || !cup_present || lux > 120.0f) {
        ledcWrite(companion_pins::kFillLedPwm, 0);
        return;
    }
    // Boost 4000K CRI-90 20 kHz fill ring in dim evening kitchens (< 120 lux).
    float pct = (120.0f - lux) / 120.0f;
    if (pct < 0.15f) pct = 0.15f;
    if (pct > 0.85f) pct = 0.85f;
    ledcWrite(companion_pins::kFillLedPwm, static_cast<uint32_t>(pct * kPumpPwmMaxDuty));
}

bool readLm75aTempC(float &temp_c_out) {
    g_i2c0.beginTransmission(companion_pins::kAddrLm75a);
    g_i2c0.write(0x00);
    if (g_i2c0.endTransmission(false) != 0) return false;
    if (g_i2c0.requestFrom(companion_pins::kAddrLm75a, static_cast<uint8_t>(2)) != 2) return false;
    const uint8_t msb = g_i2c0.read();
    const uint8_t lsb = g_i2c0.read();
    const int16_t raw = static_cast<int16_t>((static_cast<uint16_t>(msb) << 8) | lsb) >> 5;
    temp_c_out        = static_cast<float>(raw) * 0.125f;
    return true;
}

bool readVeml7700Lux(float &lux_out) {
    g_i2c0.beginTransmission(companion_pins::kAddrVeml7700);
    g_i2c0.write(0x04);  // ALS data register
    if (g_i2c0.endTransmission(false) != 0) return false;
    if (g_i2c0.requestFrom(companion_pins::kAddrVeml7700, static_cast<uint8_t>(2)) != 2) return false;
    const uint16_t raw = static_cast<uint16_t>(g_i2c0.read()) |
                         (static_cast<uint16_t>(g_i2c0.read()) << 8);
    lux_out = static_cast<float>(raw) * 0.0576f;
    return true;
}

bool nau7802WriteReg(uint8_t reg, uint8_t val) {
    g_i2c1.beginTransmission(companion_pins::kAddrNau7802);
    g_i2c1.write(reg);
    g_i2c1.write(val);
    return g_i2c1.endTransmission(true) == 0;
}

bool nau7802ReadReg(uint8_t reg, uint8_t &val) {
    g_i2c1.beginTransmission(companion_pins::kAddrNau7802);
    g_i2c1.write(reg);
    if (g_i2c1.endTransmission(false) != 0) return false;
    if (g_i2c1.requestFrom(companion_pins::kAddrNau7802, static_cast<uint8_t>(1)) != 1) return false;
    val = g_i2c1.read();
    return true;
}

bool initNau7802() {
    // Reset, power up digital/analog, set 128x PGA and 80 SPS conversion rate.
    if (!nau7802WriteReg(0x00, 0x01)) return false;
    delay(2);
    if (!nau7802WriteReg(0x00, 0x06)) return false;
    delay(5);
    if (!nau7802WriteReg(0x01, 0x37)) return false;  // LDO 3.0 V, 128x PGA
    if (!nau7802WriteReg(0x02, 0x30)) return false;  // CRS = 011 (80 SPS)
    return true;
}

bool readNau7802Grams(float &mass_g_out) {
    uint8_t status = 0;
    if (!nau7802ReadReg(0x00, status)) return false;
    if ((status & 0x20u) == 0) return true;  // conversion in progress, keep last valid mass

    g_i2c1.beginTransmission(companion_pins::kAddrNau7802);
    g_i2c1.write(0x12);  // ADCO_B2
    if (g_i2c1.endTransmission(false) != 0) return false;
    if (g_i2c1.requestFrom(companion_pins::kAddrNau7802, static_cast<uint8_t>(3)) != 3) return false;

    uint32_t raw = (static_cast<uint32_t>(g_i2c1.read()) << 16) |
                   (static_cast<uint32_t>(g_i2c1.read()) << 8) |
                   static_cast<uint32_t>(g_i2c1.read());
    if (raw & 0x00800000u) raw |= 0xFF000000u;
    const int32_t signed_counts = static_cast<int32_t>(raw);
    g_scale_last_raw_counts     = signed_counts;
    mass_g_out = static_cast<float>(signed_counts - g_scale_zero_offset) / g_scale_counts_per_g;
    return true;
}

// Local-RAM-only Goertzel splash-band (2.4 kHz) energy detector on MSM261S4030H0R.
// Audio samples NEVER leave local stack RAM (zero UART/BLE/Wi-Fi transmission) and
// are blanked whenever either KPHM600 motor is active.
void initLocalMicI2s() {
    i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    if (i2s_new_channel(&chan_cfg, nullptr, &g_mic_rx_chan) != ESP_OK) return;

    i2s_std_config_t std_cfg = {};
    std_cfg.clk_cfg  = I2S_STD_CLK_DEFAULT_CONFIG(16000);
    std_cfg.slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_32BIT,
                                                           I2S_SLOT_MODE_MONO);
    std_cfg.gpio_cfg.mclk = I2S_GPIO_UNUSED;
    std_cfg.gpio_cfg.bclk = static_cast<gpio_num_t>(companion_pins::kMicSck);
    std_cfg.gpio_cfg.ws   = static_cast<gpio_num_t>(companion_pins::kMicWs);
    std_cfg.gpio_cfg.dout = I2S_GPIO_UNUSED;
    std_cfg.gpio_cfg.din  = static_cast<gpio_num_t>(companion_pins::kMicSd);

    if (i2s_channel_init_std_mode(g_mic_rx_chan, &std_cfg) == ESP_OK) {
        i2s_channel_enable(g_mic_rx_chan);
    }
}

void sampleLocalMicOnset(bool pump_running) {
    if (!g_mic_rx_chan || pump_running) {
        g_acoustic_splash_onset = false;
        return;
    }

    int32_t samples[64];
    size_t  bytes_read = 0;
    if (i2s_channel_read(g_mic_rx_chan, samples, sizeof(samples), &bytes_read, 0) != ESP_OK ||
        bytes_read < sizeof(samples)) {
        return;
    }

    // Single-bin Goertzel filter at 2.4 kHz (Fs = 16 kHz) strictly inside local stack RAM.
    constexpr float kCoeff = 1.1755705f;  // 2 * cos(2*pi*2400/16000)
    float s1 = 0.0f;
    float s2 = 0.0f;
    for (size_t i = 0; i < 64; ++i) {
        const float x  = static_cast<float>(samples[i] >> 14) * (1.0f / 32768.0f);
        const float s0 = x + kCoeff * s1 - s2;
        s2             = s1;
        s1             = s0;
    }
    const float power       = s1 * s1 + s2 * s2 - kCoeff * s1 * s2;
    g_acoustic_splash_onset = (power > 0.08f);
    memset(samples, 0, sizeof(samples));  // scrub volatile audio buffer immediately
}

// ── Wire Protocol Dispatch (UART1 CM4 & UART2 1.47" Display) ──────────────

void sendWireFrame(HardwareSerial &port, wire::MsgType type, const uint8_t *payload,
                   uint16_t payload_len) {
    uint8_t encoded[wire::kMaxEncodedFrame];
    const size_t n = wire::encodeFrame(type, g_tx_seq++, payload, payload_len, encoded,
                                       sizeof(encoded));
    if (n > 0) {
        port.write(encoded, n);
    }
}

void sendBleWireFrame(NimBLECharacteristic *tx_char, wire::MsgType type, const uint8_t *payload,
                      uint16_t payload_len) {
    if (!tx_char) return;
    uint8_t encoded[wire::kMaxEncodedFrame];
    const size_t n = wire::encodeFrame(type, g_tx_seq++, payload, payload_len, encoded,
                                       sizeof(encoded));
    if (n > 0) {
        tx_char->setValue(encoded, n);
        tx_char->notify();
    }
}

void applySettingToRuntime(SettingKey key, const SettingValue &val) {
    if (val.length < 1) return;
    switch (key) {
        case SettingKey::ActiveChannel:
            g_dosing.setActiveChannel(static_cast<ActiveChannel>(val.bytes[0]));
            break;
        case SettingKey::FlavorKindA:
            g_bottles.setFlavorKind(PumpChannel::A, static_cast<FlavorKind>(val.bytes[0]));
            break;
        case SettingKey::FlavorKindB:
            g_bottles.setFlavorKind(PumpChannel::B, static_cast<FlavorKind>(val.bytes[0]));
            break;
        case SettingKey::CloudPaused:
            g_cloud_paused = (val.bytes[0] != 0);
            break;
        default:
            break;
    }
}

void handleSetIfFrame(const wire::SettingSetIfFrame &req, HardwareSerial *reply_port,
                      NimBLECharacteristic *ble_reply_char) {
    const SettingSnapshot snap =
        g_settings.setIf(req.key, req.expected_revision, req.value.bytes, req.value.length);
    if (snap.result == SettingResult::Ok) {
        applySettingToRuntime(req.key, snap.value);
        g_last_dirty_ms = millis();
    }

    wire::SettingAckFrame ack;
    ack.key              = snap.key;
    ack.result           = snap.result;
    ack.current_revision = snap.revision;
    ack.value            = snap.value;

    uint8_t payload[kWireMaxPayloadBytes];
    const uint16_t plen = wire::packSettingAck(ack, payload, sizeof(payload));
    if (plen > 0) {
        if (reply_port) {
            sendWireFrame(*reply_port, wire::MsgType::SettingAck, payload, plen);
        }
        if (ble_reply_char) {
            sendBleWireFrame(ble_reply_char, wire::MsgType::SettingAck, payload, plen);
        }
    }
}

void serviceCm4Uart(uint32_t now_ms) {
    wire::DecodedFrame frame;
    while (g_cm4_uart.available() > 0) {
        const uint8_t b = static_cast<uint8_t>(g_cm4_uart.read());
        if (!g_cm4_rx.feed(b, frame)) continue;

        g_cm4_link_alive = true;
        g_cm4_last_rx_ms = now_ms;

        if (frame.type == wire::MsgType::PourAuthLease) {
            wire::PourAuthFrame auth;
            if (wire::unpackPourAuth(frame.payload, frame.payload_len, auth)) {
                auth.lease.issued_at_ms = now_ms;
                g_latest_auth           = auth;
            }
        } else if (frame.type == wire::MsgType::PrivacyStatus) {
            wire::PrivacyStatusFrame priv;
            if (wire::unpackPrivacyStatus(frame.payload, frame.payload_len, priv)) {
                g_cm4_cam_streaming  = priv.cam_streaming;
                g_cm4_ram_ring_count = priv.ram_ring_count;
                g_wake_counter       = priv.wake_counter;
            }
        } else if (frame.type == wire::MsgType::SettingSetIf) {
            wire::SettingSetIfFrame req;
            if (wire::unpackSettingSetIf(frame.payload, frame.payload_len, req)) {
                handleSetIfFrame(req, &g_cm4_uart, nullptr);
            }
        }
    }
    if (g_cm4_link_alive && elapsedMs(now_ms, g_cm4_last_rx_ms) > 3000) {
        g_cm4_link_alive = false;
        g_latest_auth    = wire::PourAuthFrame();
    }
}

void serviceDisplayUart(uint32_t now_ms) {
    (void)now_ms;
    wire::DecodedFrame frame;
    while (g_disp_uart.available() > 0) {
        const uint8_t b = static_cast<uint8_t>(g_disp_uart.read());
        if (!g_disp_rx.feed(b, frame)) continue;

        if (frame.type == wire::MsgType::DisplayInput) {
            wire::DisplayInputFrame ev;
            if (!wire::unpackDisplayInput(frame.payload, frame.payload_len, ev)) continue;
            switch (ev.event) {
                case wire::DisplayEvent::TapCycle: {
                    const ActiveChannel ch = g_dosing.cycleActiveChannel();
                    const uint8_t raw      = static_cast<uint8_t>(ch);
                    g_settings.setLocal(SettingKey::ActiveChannel, &raw, 1);
                    g_last_dirty_ms = millis();
                    break;
                }
                case wire::DisplayEvent::SelectChannel: {
                    if (ev.param <= static_cast<uint8_t>(ActiveChannel::FlavorB)) {
                        const ActiveChannel ch = static_cast<ActiveChannel>(ev.param);
                        g_dosing.setActiveChannel(ch);
                        g_settings.setLocal(SettingKey::ActiveChannel, &ev.param, 1);
                        g_last_dirty_ms = millis();
                    }
                    break;
                }
                case wire::DisplayEvent::ConfirmModeC:
                case wire::DisplayEvent::ApproveTrust:
                    g_user_screen_confirm = true;
                    g_user_confirm_ml     = (ev.param > 0) ? static_cast<float>(ev.param) : 0.0f;
                    break;
                case wire::DisplayEvent::DeclineTrust:
                    g_user_screen_confirm = false;
                    g_dosing.dismissUserConfirm();
                    break;
                case wire::DisplayEvent::PresetShot:
                    if (ev.param < 4) {
                        g_dosing.requestManualPresetShot(kManualPresetMl[ev.param]);
                    }
                    break;
                default:
                    break;
            }
        }
    }
}

// ── NimBLE GATT Callbacks ─────────────────────────────────────────────────

class CompanionBleServerCb : public NimBLEServerCallbacks {
    void onConnect(NimBLEServer *server, NimBLEConnInfo &info) override {
        (void)server;
        (void)info;
        g_ble_connected = true;
    }
    void onDisconnect(NimBLEServer *server, NimBLEConnInfo &info, int reason) override {
        (void)server;
        (void)info;
        (void)reason;
        g_ble_connected = false;
        g_ble_rx.reset();
        NimBLEDevice::startAdvertising();
    }
};

class NusRxCharCb : public NimBLECharacteristicCallbacks {
    void onWrite(NimBLECharacteristic *chr, NimBLEConnInfo &info) override {
        (void)info;
        const std::string val = chr->getValue();
        wire::DecodedFrame frame;
        for (size_t i = 0; i < val.size(); ++i) {
            if (!g_ble_rx.feed(static_cast<uint8_t>(val[i]), frame)) continue;

            if (frame.type == wire::MsgType::SettingSetIf) {
                wire::SettingSetIfFrame req;
                if (wire::unpackSettingSetIf(frame.payload, frame.payload_len, req)) {
                    handleSetIfFrame(req, nullptr, g_ble_nus_tx_char);
                }
            } else if (frame.type == wire::MsgType::CareCommand) {
                wire::CareCommandFrame cmd;
                if (!wire::unpackCareCommand(frame.payload, frame.payload_len, cmd)) continue;
                const uint32_t now_ms = millis();
                // BLE NUS write on a live direct BLE connection proves physical proximity.
                const bool ble_prox = g_ble_connected && cmd.ble_proximity_verified;
                if (cmd.op == wire::CareOp::RinseStart) {
                    g_bottles.startCupRinse(cmd.channel, ble_prox, now_ms,
                                            digitalRead(companion_pins::kHwSafetyFb) == HIGH);
                } else if (cmd.op == wire::CareOp::RinseStop) {
                    g_bottles.abortCupRinse(now_ms);
                } else if (cmd.op == wire::CareOp::SwapConfirm) {
                    const FlavorKind fk = g_bottles.bottle(cmd.channel).flavor;
                    g_bottles.installBottle(cmd.channel, fk, kDefaultBottleMl);
                } else if (cmd.op == wire::CareOp::ScaleTare && ble_prox && g_scale_ready) {
                    g_scale_zero_offset = g_scale_last_raw_counts;
                    g_scale_mass_g      = 0.0f;
                }
            }
        }
    }
};

void initBleGatt() {
    NimBLEDevice::init("HSM-Companion");
    NimBLEServer *server = NimBLEDevice::createServer();
    server->setCallbacks(new CompanionBleServerCb());

    NimBLEService *svc = server->createService(kBleNusServiceUuid);
    NimBLECharacteristic *rx_chr = svc->createCharacteristic(
        kBleNusRxCharUuid, NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_NR);
    rx_chr->setCallbacks(new NusRxCharCb());

    g_ble_nus_tx_char = svc->createCharacteristic(
        kBleNusTxCharUuid, NIMBLE_PROPERTY::NOTIFY);

    svc->start();
    NimBLEAdvertising *adv = NimBLEDevice::getAdvertising();
    adv->addServiceUUID(kBleNusServiceUuid);
    adv->start();
}

void publishTelemetryAndDisplay(uint32_t now_ms, const SafetyOutputs &safety,
                                bool bottle_a_ok, bool bottle_b_ok) {
    wire::TelemetryFrame telem;
    telem.uptime_ms        = now_ms;
    telem.active_channel   = g_dosing.activeChannel();
    telem.operating_mode   = g_dosing.activeMode();
    telem.dosing_state     = g_dosing.state();
    telem.last_stop_reason = g_dosing.lastStopReason();
    telem.flags            = 0;
    if (safety.pogo_rail_active) telem.flags |= wire::kTelemFlagTrayAttached;
    if (!safety.cm4_rail_active) telem.flags |= wire::kTelemFlagShutterClosed;
    if (bottle_a_ok) telem.flags |= wire::kTelemFlagBottleAOk;
    if (bottle_b_ok) telem.flags |= wire::kTelemFlagBottleBOk;
    if (safety.hw_safety_ok) telem.flags |= wire::kTelemFlagHwSafetyOk;
    if (safety.pogo_state == PogoState::FaultCooldown ||
        safety.pogo_state == PogoState::FaultLatched) {
        telem.flags |= wire::kTelemFlagPogoFault;
    }
    if (safety.v12_fault) telem.flags |= wire::kTelemFlagV12Fault;
    if (g_ble_connected) telem.flags |= wire::kTelemFlagBleConnected;
    telem.dose_ml_x100     = static_cast<uint16_t>(g_dosing.currentPourMl() * 100.0f + 0.5f);
    telem.scale_mass_g_x10 = static_cast<int32_t>(g_scale_mass_g * 10.0f);
    telem.bay_temp_c_x100  = static_cast<int16_t>(g_bay_temp_c * 100.0f);
    telem.v12_mv           = safety.v12_mv;
    telem.bottle_a_pct     = g_bottles.remainingPct(PumpChannel::A);
    telem.bottle_b_pct     = g_bottles.remainingPct(PumpChannel::B);
    telem.freshness_a      = g_bottles.bottle(PumpChannel::A).alert;
    telem.freshness_b      = g_bottles.bottle(PumpChannel::B).alert;

    uint8_t buf[kWireMaxPayloadBytes];
    const uint16_t tlen = wire::packTelemetry(telem, buf, sizeof(buf));
    if (tlen > 0) {
        if (safety.cm4_rail_active) {
            sendWireFrame(g_cm4_uart, wire::MsgType::Telemetry, buf, tlen);
        }
        if (g_ble_connected && g_ble_nus_tx_char) {
            sendBleWireFrame(g_ble_nus_tx_char, wire::MsgType::Telemetry, buf, tlen);
        }
    }

    // Build one-thing-at-a-time Big Blue state for Waveshare 1.47" display.
    wire::DisplayStateFrame disp;
    disp.active_channel = g_dosing.activeChannel();
    const PumpChannel active_pump = channelToPump(disp.active_channel);
    disp.bottle_pct = (active_pump != PumpChannel::None)
                          ? g_bottles.remainingPct(active_pump)
                          : 100;
    disp.freshness_alert = (active_pump != PumpChannel::None)
                               ? g_bottles.bottle(active_pump).alert
                               : FreshnessAlert::Fresh;
    disp.pour_ml_x10   = static_cast<uint16_t>(g_dosing.currentPourMl() * 10.0f + 0.5f);
    disp.target_ml_x10 = static_cast<uint16_t>(g_dosing.targetPourMl() * 10.0f + 0.5f);

    if (!safety.hw_safety_ok || safety.v12_fault) {
        disp.screen = wire::DisplayScreen::Fault;
        strncpy(disp.label, "SAFETY STOP", sizeof(disp.label) - 1);
    } else if (g_bottles.maintenanceActive()) {
        const MaintenanceAction m = g_bottles.activeMaintenance();
        if (m == MaintenanceAction::CupRinseForward || m == MaintenanceAction::CupRinseSettlePause ||
            m == MaintenanceAction::CupRinseAirClear) {
            disp.screen = wire::DisplayScreen::RinseProgress;
            strncpy(disp.label, "CUP RINSE", sizeof(disp.label) - 1);
        } else {
            disp.screen = wire::DisplayScreen::BottleSwap;
            strncpy(disp.label, "BOTTLE SWAP", sizeof(disp.label) - 1);
        }
    } else if (g_dosing.state() == DosingState::Pouring) {
        disp.screen = wire::DisplayScreen::Pouring;
        strncpy(disp.label, "POURING", sizeof(disp.label) - 1);
    } else if (g_dosing.awaitingUserConfirm()) {
        disp.screen = wire::DisplayScreen::TrustAsk;
        strncpy(disp.label, "TAP TO DOSE", sizeof(disp.label) - 1);
    } else if (!safety.cm4_rail_active && g_dosing.activeChannel() != ActiveChannel::PlainWater) {
        disp.screen = wire::DisplayScreen::PrivacyClosed;
        strncpy(disp.label, "PRIVACY CLOSED", sizeof(disp.label) - 1);
    } else if (g_dosing.activeChannel() == ActiveChannel::PlainWater) {
        disp.screen = wire::DisplayScreen::PlainWater;
        strncpy(disp.label, "PLAIN WATER", sizeof(disp.label) - 1);
    } else if (g_dosing.activeChannel() == ActiveChannel::FlavorA) {
        disp.screen = wire::DisplayScreen::FlavorA;
        const SettingSnapshot name = g_settings.snapshot(SettingKey::FlavorNameA);
        const size_t n = (name.value.length < sizeof(disp.label) - 1) ? name.value.length
                                                                      : (sizeof(disp.label) - 1);
        memcpy(disp.label, name.value.bytes, n);
        disp.label[n] = '\0';
    } else {
        disp.screen = wire::DisplayScreen::FlavorB;
        const SettingSnapshot name = g_settings.snapshot(SettingKey::FlavorNameB);
        const size_t n = (name.value.length < sizeof(disp.label) - 1) ? name.value.length
                                                                      : (sizeof(disp.label) - 1);
        memcpy(disp.label, name.value.bytes, n);
        disp.label[n] = '\0';
    }

    const uint16_t dlen = wire::packDisplayState(disp, buf, sizeof(buf));
    if (dlen > 0) {
        sendWireFrame(g_disp_uart, wire::MsgType::DisplayState, buf, dlen);
    }
}

void flushDirtySettingsQuietly(uint32_t now_ms) {
    if (!g_settings.dirty()) return;
    if (g_dosing.state() != DosingState::Idle || g_bottles.maintenanceActive()) return;
    if (elapsedMs(now_ms, g_last_dirty_ms) < kNvsFlushDelayMs) return;

    const SettingSnapshot ch = g_settings.snapshot(SettingKey::ActiveChannel);
    if (ch.value.length == 1) {
        g_prefs.putUChar("active_ch", ch.value.bytes[0]);
    }
    g_settings.clearDirty();
}

}  // namespace

void setup() {
    // CRITICAL (ARCHITECTURE.md §4.4): Release ROM UART0 from GPIO43/44 at boot
    // before reading SHUTTER_STAT (GPIO43) or BOTTLE_B_OK (GPIO44).
    companion_pins::initBootSafePins();

    pinMode(companion_pins::kShutterStat, INPUT);
    pinMode(companion_pins::kBottleAOk, INPUT);
    pinMode(companion_pins::kBottleBOk, INPUT);
    pinMode(companion_pins::kPogoFaultN, INPUT);
    pinMode(companion_pins::kHwSafetyFb, INPUT);
    pinMode(companion_pins::kManualBtnN, INPUT_PULLUP);
    pinMode(companion_pins::kTofIntN, INPUT_PULLUP);
    attachInterrupt(companion_pins::kTofIntN, onTofIntFalling, FALLING);

    pinMode(companion_pins::kWdtHeartbeat, OUTPUT);
    pinMode(companion_pins::kCm4PwrEn, OUTPUT);
    pinMode(companion_pins::kPogoPwrEn, OUTPUT);
    digitalWrite(companion_pins::kCm4PwrEn, LOW);
    digitalWrite(companion_pins::kPogoPwrEn, LOW);

    // Configure 20 kHz DRV8870 pump PWM and immediately hold safe coast (0, 0).
    ledcAttach(companion_pins::kPumpAIn1, kLaminarPwmFreqHz, kPumpPwmResBits);
    ledcAttach(companion_pins::kPumpAIn2, kLaminarPwmFreqHz, kPumpPwmResBits);
    ledcAttach(companion_pins::kPumpBIn1, kLaminarPwmFreqHz, kPumpPwmResBits);
    ledcAttach(companion_pins::kPumpBIn2, kLaminarPwmFreqHz, kPumpPwmResBits);
    ledcAttach(companion_pins::kFillLedPwm, kLaminarPwmFreqHz, kPumpPwmResBits);
    ledcAttach(companion_pins::kBuzzerPwm, kBuzzerFreqHz, 8);
    applyPumpHardware(PumpCommand());

    analogReadResolution(12);

    // Persistent durable boot epoch for SettingRevision (SET_IF).
    g_prefs.begin("companion", false);
    const uint32_t prev_epoch = g_prefs.getULong("boot_epoch", 0);
    const uint32_t next_epoch = prev_epoch + 1u;
    g_prefs.putULong("boot_epoch", next_epoch);
    g_settings.loadDefaults();
    g_settings.begin(next_epoch);
    const uint8_t saved_ch = g_prefs.getUChar("active_ch", 0);
    if (saved_ch <= static_cast<uint8_t>(ActiveChannel::FlavorB)) {
        g_dosing.setActiveChannel(static_cast<ActiveChannel>(saved_ch));
    }

    // Buses: I2C0 (canopy sensors), I2C1 (dead-rail NAU7802), I2S0 (local RAM mic), UART1/2.
    g_i2c0.begin(companion_pins::kI2c0Sda, companion_pins::kI2c0Scl, 400000);
    g_i2c1.begin(companion_pins::kPogoSda, companion_pins::kPogoScl, 100000);
    initLocalMicI2s();

    g_cm4_uart.begin(kCm4UartBaud, SERIAL_8N1, companion_pins::kCm4UartRx,
                     companion_pins::kCm4UartTx);
    g_disp_uart.begin(kDisplayUartBaud, SERIAL_8N1, companion_pins::kDispUartRx,
                      companion_pins::kDispUartTx);

    initBleGatt();

    const uint32_t now_ms = millis();
    g_last_control_ms     = now_ms;
    g_last_scale_ms       = now_ms;
    g_last_env_ms         = now_ms;
    g_last_telem_ms       = now_ms;
    g_last_sec_ms         = now_ms;
}

void loop() {
    const uint32_t now_ms = millis();

    // 1. Drain UART1 (CM4) & UART2 (1.47" display) without blocking.
    serviceCm4Uart(now_ms);
    serviceDisplayUart(now_ms);

    // 2. Poll environmental I2C0 sensors at 1 Hz (LM75A bay temp + VEML7700 lux).
    if (elapsedMs(now_ms, g_last_env_ms) >= kTempPollMs) {
        g_last_env_ms = now_ms;
        readLm75aTempC(g_bay_temp_c);
        readVeml7700Lux(g_ambient_lux);
    }

    // 3. Probe NAU7802 (0x2A) at 80 SPS behind BSS138. Hardware AND gate
    // (POGO_PWR_EN AND TRAY_HALL_DET) holds detached base pads at 0.000 V;
    // I2C1 ACK at 0x2A proves tray presence + healthy 3V3_POGO rail.
    if (g_safety.pogoState() != PogoState::FaultCooldown &&
        g_safety.pogoState() != PogoState::FaultLatched &&
        elapsedMs(now_ms, g_last_scale_ms) >= kScalePollMs) {
        g_last_scale_ms = now_ms;
        if (!g_scale_ready) {
            g_scale_ready = initNau7802();
        }
        if (g_scale_ready) {
            if (!readNau7802Grams(g_scale_mass_g)) {
                g_scale_ready = false;
            }
        }
    } else if (g_safety.pogoState() == PogoState::FaultCooldown ||
               g_safety.pogoState() == PogoState::FaultLatched) {
        g_scale_ready = false;
    }

    // 4. Deterministic 100 Hz (10 ms) safety, lifecycle, and dosing control tick.
    if (elapsedMs(now_ms, g_last_control_ms) < kControlTickMs) {
        return;
    }
    g_last_control_ms = now_ms;

    uint64_t dt_sec = 0;
    if (elapsedMs(now_ms, g_last_sec_ms) >= 1000) {
        dt_sec = elapsedMs(now_ms, g_last_sec_ms) / 1000;
        g_last_sec_ms += static_cast<uint32_t>(dt_sec * 1000);
    }

    // Hardware inputs (polarities verified against companion-mainboard.tsx):
    //   - SHUTTER_STAT (GPIO43) connects via D11 (1N4148W, A->K) + R30 (1 kOhm) +
    //     R62 (100 kOhm PD) to U10.B (SHUTTER_OPEN, 74LVC1G08 AND gate driving
    //     TPS54302 EN with 10 kOhm pull-down R29 to GND): HIGH = shutter OPEN
    //     (5V_CM4 enabled), LOW = shutter CLOSED or cable unplugged (fail-safe 0 V!).
    //   - TRAY_HALL_DET gates TPS2553 EN in hardware via U11 (0.000 V dead-rail
    //     whenever detached). During FaultCooldown / FaultLatched, POGO_PWR_EN is
    //     held LOW which deasserts TPS2553 /FAULT HIGH; keep tray_hall_detected true
    //     through cooldown/latch (and a 60 ms post-cooldown re-probe window) so the
    //     2,000 ms cooldown & 3-strike latch are NEVER bypassed at 50 Hz!
    const bool pogo_fault_active = (digitalRead(companion_pins::kPogoFaultN) == LOW);
    const PogoState cur_pogo     = g_safety.pogoState();
    const bool in_pogo_fault     = (cur_pogo == PogoState::FaultCooldown ||
                                    cur_pogo == PogoState::FaultLatched);
    const bool in_reprobe_window =
        (g_pogo_reprobe_until_ms != 0 && static_cast<int32_t>(g_pogo_reprobe_until_ms - now_ms) > 0);

    SafetyInputs s_in;
    s_in.shutter_closed     = (digitalRead(companion_pins::kShutterStat) == LOW);
    s_in.cloud_paused       = g_cloud_paused;
    s_in.tray_hall_detected = g_scale_ready || pogo_fault_active || in_pogo_fault || in_reprobe_window;
    s_in.pogo_fault_n       = !pogo_fault_active;
    s_in.hw_safety_fb       = (digitalRead(companion_pins::kHwSafetyFb) == HIGH);
    s_in.v12_adc_mv         = static_cast<uint16_t>(analogReadMilliVolts(companion_pins::kV12DivAdc));

    const PumpChannel active_pump = channelToPump(g_dosing.activeChannel());
    const SafetyOutputs safety    = g_safety.tick(now_ms, s_in, active_pump);

    if (g_prev_pogo_state == PogoState::FaultCooldown && safety.pogo_state == PogoState::Powered) {
        g_pogo_reprobe_until_ms = now_ms + kPogoReprobeWindowMs;
    } else if (safety.pogo_state != PogoState::Powered) {
        g_pogo_reprobe_until_ms = 0;
    }
    g_prev_pogo_state = safety.pogo_state;

    if (!safety.cm4_rail_active) {
        g_latest_auth = wire::PourAuthFrame();
    }

    // Drive hardware safety outputs immediately.
    // POGO_PWR_EN stays HIGH when no fault is latched so TRAY_HALL_DET can bring
    // up 3V3_POGO on tray dock; forced LOW immediately on any TPS2553 /FAULT!
    const bool allow_pogo_en = (safety.pogo_state != PogoState::FaultCooldown &&
                                safety.pogo_state != PogoState::FaultLatched &&
                                !safety.v12_fault);
    digitalWrite(companion_pins::kWdtHeartbeat, safety.wdt_heartbeat ? HIGH : LOW);
    digitalWrite(companion_pins::kCm4PwrEn, safety.cm4_pwr_en ? HIGH : LOW);
    digitalWrite(companion_pins::kPogoPwrEn, allow_pogo_en ? HIGH : LOW);

    // Physical front tactile button (GPIO21, active-LOW).
    const bool raw_btn = (digitalRead(companion_pins::kManualBtnN) == LOW);
    const ButtonEvent btn_ev = g_manual_btn.update(now_ms, raw_btn);
    if (btn_ev == ButtonEvent::ShortTapCycle) {
        const ActiveChannel next_ch = g_dosing.cycleActiveChannel();
        const uint8_t       raw_ch  = static_cast<uint8_t>(next_ch);
        g_settings.setLocal(SettingKey::ActiveChannel, &raw_ch, 1);
        g_last_dirty_ms = now_ms;
    }

    // Bottle Hall sensors: TI DRV5032FADBZR is open-drain active-LOW with 10k PU
    // (R57/R59 on companion-mainboard.tsx): LOW = magnet seated (door closed),
    // HIGH = door open or harness unplugged (fail-safe open!).
    const bool bottle_a_ok = (digitalRead(companion_pins::kBottleAOk) == LOW);
    const bool bottle_b_ok = (digitalRead(companion_pins::kBottleBOk) == LOW);

    // Tick BottleLifecycle (door air-clear, door re-prime, 48 h stagnant clear, Cup Rinse).
    const PumpCommand maint_cmd = g_bottles.tick(
        now_ms, dt_sec, bottle_a_ok, bottle_b_ok, g_bay_temp_c, safety.hw_safety_ok,
        safety.v12_fault);

    // Tick DosingController (all 5 modes + Plain Water bypass).
    DosingInputs d_in;
    d_in.bottle_a_ok             = bottle_a_ok;
    d_in.bottle_b_ok             = bottle_b_ok;
    d_in.shutter_closed          = s_in.shutter_closed;
    d_in.hw_safety_ok            = safety.hw_safety_ok;
    d_in.v12_fault               = safety.v12_fault;
    d_in.maintenance_active      = g_bottles.maintenanceActive();
    d_in.tray_attached           = safety.pogo_rail_active;
    d_in.scale_valid             = g_scale_ready;
    d_in.scale_mass_g            = g_scale_mass_g;
    d_in.magic_subscribed        = g_magic_subscribed;
    d_in.vision_online           = g_cm4_link_alive && safety.cm4_rail_active;
    d_in.stream_active           = g_latest_auth.stream_active;
    d_in.tof_pullaway            = g_tof_pullaway;
    d_in.tof_clear_glass_dropout = g_tof_clear_dropout;
    d_in.manual_hold             = g_manual_btn.holding();
    d_in.user_screen_confirm     = g_user_screen_confirm;
    d_in.user_confirm_target_ml  = g_user_confirm_ml;
    d_in.cloud_auth              = g_latest_auth.lease;

    const float prev_total_a = g_dosing.totalDispensedMl(PumpChannel::A);
    const float prev_total_b = g_dosing.totalDispensedMl(PumpChannel::B);

    const PumpCommand dose_cmd = g_dosing.tick(now_ms, d_in);
    g_user_screen_confirm      = false;

    // Deduct dispensed concentrate into BottleLifecycle remaining mL tracker.
    const float delta_a = g_dosing.totalDispensedMl(PumpChannel::A) - prev_total_a;
    const float delta_b = g_dosing.totalDispensedMl(PumpChannel::B) - prev_total_b;
    if (delta_a > 0.0f) g_bottles.recordDispense(PumpChannel::A, delta_a);
    if (delta_b > 0.0f) g_bottles.recordDispense(PumpChannel::B, delta_b);

    // Apply winning pump command (Maintenance preempts Dosing cleanly).
    const PumpCommand final_cmd = g_bottles.maintenanceActive() ? maint_cmd : dose_cmd;
    applyPumpHardware(final_cmd);

    // Sample local-RAM-only mic onset while pump is quiet (pump-blanked!).
    const bool pump_running = (final_cmd.action == MotorAction::ForwardPwm ||
                               final_cmd.action == MotorAction::Reverse);
    sampleLocalMicOnset(pump_running);

    updateFillRingPwm(g_dosing.cupSeated() || g_latest_auth.stream_active, g_ambient_lux,
                      s_in.shutter_closed);

    // Periodic telemetry & 1.47" display frame broadcast.
    if (elapsedMs(now_ms, g_last_telem_ms) >= kTelemetryTxMs) {
        g_last_telem_ms = now_ms;
        publishTelemetryAndDisplay(now_ms, safety, bottle_a_ok, bottle_b_ok);
    }

    flushDirtySettingsQuietly(now_ms);
}
