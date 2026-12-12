#pragma once

#include <stddef.h>
#include <stdint.h>

#include "companion_config.h"
#include "dosing_controller.h"
#include "safety_interlocks.h"

// Compact binary + CRC-16/CCITT-FALSE TinyProto-compatible frame codec between:
//   - ESP32-S3 <-> CM4102000 (UART1 @ 921,600 baud)
//   - ESP32-S3 <-> Waveshare 1.47" Display (UART2 @ 921,600 baud)
//
// Wire framing uses HDLC flag 0x7E / escape 0x7D (XOR 0x20) matching TinyProto's
// physical HDLC layer, carrying [ver, type, seq, len_lo, len_hi, payload..., crc_lo, crc_hi].
// Payload pack/unpack helpers also plug directly into TinyProto Fd payload buffers
// ([0] = MsgType, [1..N] = little-endian fields) with zero dynamic allocation.
namespace companion_policy {
namespace wire {

constexpr uint8_t  kProtoVersion   = 1;
constexpr uint8_t  kHdlcFlag       = 0x7E;
constexpr uint8_t  kHdlcEscape     = 0x7D;
constexpr uint8_t  kHdlcEscapeMask = 0x20;
constexpr uint16_t kHeaderBytes    = 5;  // ver(1) + type(1) + seq(1) + len(2)
constexpr uint16_t kCrcBytes       = 2;
constexpr uint16_t kMaxRawFrame    = kHeaderBytes + kWireMaxPayloadBytes + kCrcBytes;
constexpr uint16_t kMaxEncodedFrame = (kMaxRawFrame * 2) + 2;

enum class MsgType : uint8_t {
    PourAuthLease = 0x10,  // CM4 -> ESP32-S3: short-lived pour auth lease (<= 1500 ms)
    Telemetry     = 0x11,  // ESP32-S3 -> CM4 & Display: live sensor/pump/bottle state
    PrivacyStatus = 0x12,  // ESP32-S3 <-> CM4 & Display: shutter, 5V_CM4, ZDR, RAM ring
    SettingSetIf  = 0x13,  // Phone/Display/CM4 -> ESP32-S3: atomic CAS setting write
    SettingAck    = 0x14,  // ESP32-S3 -> Phone/Display/CM4: authoritative revision reply
    DisplayState  = 0x15,  // ESP32-S3 -> Waveshare 1.47": one-thing-at-a-time Big Blue state
    DisplayInput  = 0x16,  // Waveshare 1.47" -> ESP32-S3: touch/confirm/cycle events
    CareCommand   = 0x17,  // BLE/App -> ESP32-S3: proximity-gated rinse / swap / tare
};

// Bit flags inside PourAuthLease payload.
constexpr uint8_t kAuthFlagStreamActive      = 1u << 0;
constexpr uint8_t kAuthFlagHandHoldingVessel = 1u << 1;
constexpr uint8_t kAuthFlagBareHandOnly      = 1u << 2;
constexpr uint8_t kAuthFlagAlreadyFlavored   = 1u << 3;
constexpr uint8_t kAuthFlagFoamDetected      = 1u << 4;
constexpr uint8_t kAuthFlagModeCCandidate    = 1u << 5;

// Bit flags inside Telemetry payload.
constexpr uint8_t kTelemFlagTrayAttached  = 1u << 0;
constexpr uint8_t kTelemFlagShutterClosed = 1u << 1;
constexpr uint8_t kTelemFlagBottleAOk     = 1u << 2;
constexpr uint8_t kTelemFlagBottleBOk     = 1u << 3;
constexpr uint8_t kTelemFlagHwSafetyOk    = 1u << 4;
constexpr uint8_t kTelemFlagPogoFault     = 1u << 5;
constexpr uint8_t kTelemFlagV12Fault      = 1u << 6;
constexpr uint8_t kTelemFlagBleConnected  = 1u << 7;

enum class DisplayScreen : uint8_t {
    FlavorA       = 0,
    PlainWater    = 1,
    FlavorB       = 2,
    Pouring       = 3,
    BottleSwap    = 4,
    PrivacyClosed = 5,
    TrustAsk      = 6,
    RinseProgress = 7,
    Fault         = 8,
};

enum class DisplayEvent : uint8_t {
    TapCycle        = 0,
    SelectChannel   = 1,
    ConfirmModeC    = 2,
    ApproveTrust    = 3,
    DeclineTrust    = 4,
    ManualHoldStart = 5,
    ManualHoldStop  = 6,
    PresetShot      = 7,
};

enum class CareOp : uint8_t {
    RinseStart  = 0,
    RinseStop   = 1,
    SwapConfirm = 2,
    ScaleTare   = 3,
};

struct PourAuthFrame {
    CloudAuthLease lease;
    bool           stream_active;

    PourAuthFrame();
};

struct TelemetryFrame {
    uint32_t      uptime_ms;
    ActiveChannel active_channel;
    OperatingMode operating_mode;
    DosingState   dosing_state;
    StopReason    last_stop_reason;
    uint8_t       flags;
    uint16_t      dose_ml_x100;
    int32_t       scale_mass_g_x10;
    int16_t       bay_temp_c_x100;
    uint16_t      v12_mv;
    uint8_t       bottle_a_pct;
    uint8_t       bottle_b_pct;
    FreshnessAlert freshness_a;
    FreshnessAlert freshness_b;

    TelemetryFrame();
};

struct PrivacyStatusFrame {
    bool     shutter_closed;
    bool     cm4_powered;
    bool     cam_streaming;
    bool     cloud_paused;
    bool     zdr_zero_bytes_ok;
    uint8_t  ram_ring_count;
    uint32_t wake_counter;

    PrivacyStatusFrame();
};

struct SettingSetIfFrame {
    SettingKey   key;
    uint64_t     expected_revision;
    SettingValue value;

    SettingSetIfFrame();
};

struct SettingAckFrame {
    SettingKey    key;
    SettingResult result;
    uint64_t      current_revision;
    SettingValue  value;

    SettingAckFrame();
};

struct DisplayStateFrame {
    DisplayScreen  screen;
    ActiveChannel  active_channel;
    uint8_t        bottle_pct;
    uint16_t       pour_ml_x10;
    uint16_t       target_ml_x10;
    FreshnessAlert freshness_alert;
    uint8_t        flags;
    char           label[24];

    DisplayStateFrame();
};

struct DisplayInputFrame {
    DisplayEvent event;
    uint8_t      param;

    DisplayInputFrame();
};

struct CareCommandFrame {
    CareOp      op;
    PumpChannel channel;
    bool        ble_proximity_verified;

    CareCommandFrame();
};

struct DecodedFrame {
    uint8_t  version;
    MsgType  type;
    uint8_t  seq;
    uint16_t payload_len;
    uint8_t  payload[kWireMaxPayloadBytes];

    DecodedFrame();
};

// CRC-16/CCITT-FALSE (poly 0x1021, init 0xFFFF).
uint16_t crc16Ccitt(const uint8_t *data, size_t len);

// Generic HDLC+CRC16 frame encoder. Returns encoded byte count or 0 on overflow.
size_t encodeFrame(MsgType type, uint8_t seq, const uint8_t *payload, uint16_t payload_len,
                   uint8_t *out_buf, size_t out_capacity);

// Stateful byte-by-byte HDLC+CRC16 stream decoder (zero allocation, resyncs on corruption).
class FrameDecoder {
public:
    FrameDecoder();
    void reset();

    // Feed one UART byte. Returns true when a valid CRC-verified frame is complete in `out`.
    bool     feed(uint8_t byte, DecodedFrame &out);
    uint32_t crcErrors() const { return crc_errors_; }
    uint32_t malformedFrames() const { return malformed_frames_; }

private:
    bool     in_frame_;
    bool     escaped_;
    uint16_t len_;
    uint8_t  buf_[kMaxRawFrame];
    uint32_t crc_errors_;
    uint32_t malformed_frames_;
};

// Typed payload pack/unpack helpers (exact little-endian binary encoding).
uint16_t packPourAuth(const PourAuthFrame &in, uint8_t *out, uint16_t cap);
bool     unpackPourAuth(const uint8_t *in, uint16_t len, PourAuthFrame &out);

uint16_t packTelemetry(const TelemetryFrame &in, uint8_t *out, uint16_t cap);
bool     unpackTelemetry(const uint8_t *in, uint16_t len, TelemetryFrame &out);

uint16_t packPrivacyStatus(const PrivacyStatusFrame &in, uint8_t *out, uint16_t cap);
bool     unpackPrivacyStatus(const uint8_t *in, uint16_t len, PrivacyStatusFrame &out);

uint16_t packSettingSetIf(const SettingSetIfFrame &in, uint8_t *out, uint16_t cap);
bool     unpackSettingSetIf(const uint8_t *in, uint16_t len, SettingSetIfFrame &out);

uint16_t packSettingAck(const SettingAckFrame &in, uint8_t *out, uint16_t cap);
bool     unpackSettingAck(const uint8_t *in, uint16_t len, SettingAckFrame &out);

uint16_t packDisplayState(const DisplayStateFrame &in, uint8_t *out, uint16_t cap);
bool     unpackDisplayState(const uint8_t *in, uint16_t len, DisplayStateFrame &out);

uint16_t packDisplayInput(const DisplayInputFrame &in, uint8_t *out, uint16_t cap);
bool     unpackDisplayInput(const uint8_t *in, uint16_t len, DisplayInputFrame &out);

uint16_t packCareCommand(const CareCommandFrame &in, uint8_t *out, uint16_t cap);
bool     unpackCareCommand(const uint8_t *in, uint16_t len, CareCommandFrame &out);

}  // namespace wire
}  // namespace companion_policy
