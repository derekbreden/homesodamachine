#include "wire_protocol.h"

#include <math.h>
#include <string.h>

namespace companion_policy {
namespace wire {

namespace {

void writeU16(uint8_t *p, uint16_t v) {
    p[0] = static_cast<uint8_t>(v & 0xFFu);
    p[1] = static_cast<uint8_t>((v >> 8) & 0xFFu);
}

void writeU32(uint8_t *p, uint32_t v) {
    p[0] = static_cast<uint8_t>(v & 0xFFu);
    p[1] = static_cast<uint8_t>((v >> 8) & 0xFFu);
    p[2] = static_cast<uint8_t>((v >> 16) & 0xFFu);
    p[3] = static_cast<uint8_t>((v >> 24) & 0xFFu);
}

void writeU64(uint8_t *p, uint64_t v) {
    for (int i = 0; i < 8; ++i) {
        p[i] = static_cast<uint8_t>((v >> (i * 8)) & 0xFFu);
    }
}

uint16_t readU16(const uint8_t *p) {
    return static_cast<uint16_t>(static_cast<uint16_t>(p[0]) |
                                 (static_cast<uint16_t>(p[1]) << 8));
}

uint32_t readU32(const uint8_t *p) {
    return static_cast<uint32_t>(p[0]) |
           (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[3]) << 24);
}

uint64_t readU64(const uint8_t *p) {
    uint64_t v = 0;
    for (int i = 0; i < 8; ++i) {
        v |= static_cast<uint64_t>(p[i]) << (i * 8);
    }
    return v;
}

uint16_t floatToScaledU16(float v, float scale) {
    if (!isfinite(v) || !(v > 0.0f)) return 0;
    const float scaled = v * scale + 0.5f;
    if (!isfinite(scaled) || scaled >= 65535.0f) return 65535;
    return static_cast<uint16_t>(scaled);
}

bool emitStuffed(uint8_t b, uint8_t *out, size_t cap, size_t &pos) {
    if (b == kHdlcFlag || b == kHdlcEscape) {
        if (pos + 2 > cap) return false;
        out[pos++] = kHdlcEscape;
        out[pos++] = static_cast<uint8_t>(b ^ kHdlcEscapeMask);
    } else {
        if (pos + 1 > cap) return false;
        out[pos++] = b;
    }
    return true;
}

}  // namespace

PourAuthFrame::PourAuthFrame() : lease(), stream_active(false) {}

TelemetryFrame::TelemetryFrame()
    : uptime_ms(0),
      active_channel(ActiveChannel::FlavorA),
      operating_mode(OperatingMode::Idle),
      dosing_state(DosingState::Idle),
      last_stop_reason(StopReason::None),
      flags(0),
      dose_ml_x100(0),
      scale_mass_g_x10(0),
      bay_temp_c_x100(2300),
      v12_mv(kV12NominalMv),
      bottle_a_pct(100),
      bottle_b_pct(100),
      freshness_a(FreshnessAlert::Fresh),
      freshness_b(FreshnessAlert::Fresh) {}

PrivacyStatusFrame::PrivacyStatusFrame()
    : shutter_closed(false),
      cm4_powered(true),
      cam_streaming(false),
      cloud_paused(false),
      zdr_zero_bytes_ok(true),
      ram_ring_count(0),
      wake_counter(0) {}

SettingSetIfFrame::SettingSetIfFrame()
    : key(SettingKey::ActiveChannel), expected_revision(0), value() {}

SettingAckFrame::SettingAckFrame()
    : key(SettingKey::ActiveChannel),
      result(SettingResult::Ok),
      current_revision(0),
      value() {}

DisplayStateFrame::DisplayStateFrame()
    : screen(DisplayScreen::FlavorA),
      active_channel(ActiveChannel::FlavorA),
      bottle_pct(100),
      pour_ml_x10(0),
      target_ml_x10(0),
      freshness_alert(FreshnessAlert::Fresh),
      flags(0) {
    memset(label, 0, sizeof(label));
}

DisplayInputFrame::DisplayInputFrame() : event(DisplayEvent::TapCycle), param(0) {}

CareCommandFrame::CareCommandFrame()
    : op(CareOp::RinseStart), channel(PumpChannel::A), ble_proximity_verified(false) {}

DecodedFrame::DecodedFrame()
    : version(0), type(MsgType::Telemetry), seq(0), payload_len(0) {
    memset(payload, 0, sizeof(payload));
}

// ── CRC16 & Framing ───────────────────────────────────────────────────────

uint16_t crc16Ccitt(const uint8_t *data, size_t len) {
    uint16_t crc = 0xFFFFu;
    for (size_t i = 0; i < len; ++i) {
        crc ^= static_cast<uint16_t>(data[i]) << 8;
        for (uint8_t bit = 0; bit < 8; ++bit) {
            if (crc & 0x8000u) {
                crc = static_cast<uint16_t>((crc << 1) ^ 0x1021u);
            } else {
                crc = static_cast<uint16_t>(crc << 1);
            }
        }
    }
    return crc;
}

size_t encodeFrame(MsgType type, uint8_t seq, const uint8_t *payload, uint16_t payload_len,
                   uint8_t *out_buf, size_t out_capacity) {
    if (!out_buf || payload_len > kWireMaxPayloadBytes) return 0;
    if (payload_len > 0 && !payload) return 0;

    uint8_t raw[kMaxRawFrame];
    raw[0] = kProtoVersion;
    raw[1] = static_cast<uint8_t>(type);
    raw[2] = seq;
    writeU16(raw + 3, payload_len);
    if (payload_len > 0) {
        memcpy(raw + kHeaderBytes, payload, payload_len);
    }
    const size_t body_len = static_cast<size_t>(kHeaderBytes) + payload_len;
    const uint16_t crc    = crc16Ccitt(raw, body_len);
    writeU16(raw + body_len, crc);
    const size_t raw_len = body_len + kCrcBytes;

    size_t pos = 0;
    if (pos + 1 > out_capacity) return 0;
    out_buf[pos++] = kHdlcFlag;

    for (size_t i = 0; i < raw_len; ++i) {
        if (!emitStuffed(raw[i], out_buf, out_capacity, pos)) return 0;
    }

    if (pos + 1 > out_capacity) return 0;
    out_buf[pos++] = kHdlcFlag;
    return pos;
}

FrameDecoder::FrameDecoder()
    : in_frame_(false),
      escaped_(false),
      len_(0),
      crc_errors_(0),
      malformed_frames_(0) {
    memset(buf_, 0, sizeof(buf_));
}

void FrameDecoder::reset() {
    in_frame_ = false;
    escaped_  = false;
    len_      = 0;
}

bool FrameDecoder::feed(uint8_t byte, DecodedFrame &out) {
    if (byte == kHdlcFlag) {
        if (!in_frame_) {
            in_frame_ = true;
            escaped_  = false;
            len_      = 0;
            return false;
        }
        if (escaped_) {
            // HDLC abort sequence (0x7D immediately followed by 0x7E): discard aborted frame.
            malformed_frames_++;
            len_     = 0;
            escaped_ = false;
            return false;
        }
        if (len_ == 0) {
            // Back-to-back flag acts as start-of-frame resync.
            escaped_ = false;
            return false;
        }

        const uint16_t frame_len = len_;
        len_                     = 0;
        escaped_                 = false;
        // Stay in_frame_ = true in case a single 0x7E separates back-to-back frames.
        if (frame_len < kHeaderBytes + kCrcBytes) {
            malformed_frames_++;
            return false;
        }

        const uint16_t payload_len = readU16(buf_ + 3);
        if (payload_len > kWireMaxPayloadBytes ||
            frame_len != static_cast<uint16_t>(kHeaderBytes + payload_len + kCrcBytes)) {
            malformed_frames_++;
            return false;
        }

        const uint16_t body_len = static_cast<uint16_t>(kHeaderBytes + payload_len);
        const uint16_t want_crc = readU16(buf_ + body_len);
        const uint16_t got_crc  = crc16Ccitt(buf_, body_len);
        if (want_crc != got_crc) {
            crc_errors_++;
            return false;
        }

        if (buf_[0] != kProtoVersion) {
            malformed_frames_++;
            return false;
        }

        out.version     = buf_[0];
        out.type        = static_cast<MsgType>(buf_[1]);
        out.seq         = buf_[2];
        out.payload_len = payload_len;
        if (payload_len > 0) {
            memcpy(out.payload, buf_ + kHeaderBytes, payload_len);
        }
        // Keep in_frame_ = true so single-0x7E back-to-back HDLC frames decode cleanly
        // (and double-0x7E frames resync via the len_ == 0 path above).
        return true;
    }

    if (!in_frame_) return false;

    if (escaped_) {
        byte     = static_cast<uint8_t>(byte ^ kHdlcEscapeMask);
        escaped_ = false;
    } else if (byte == kHdlcEscape) {
        escaped_ = true;
        return false;
    }

    if (len_ >= kMaxRawFrame) {
        malformed_frames_++;
        in_frame_ = false;
        escaped_  = false;
        len_      = 0;
        return false;
    }

    buf_[len_++] = byte;
    return false;
}

// ── Typed Payload Pack / Unpack ───────────────────────────────────────────

uint16_t packPourAuth(const PourAuthFrame &in, uint8_t *out, uint16_t cap) {
    constexpr uint16_t kSize = 23;
    if (!out || cap < kSize) return 0;

    uint8_t flags = 0;
    if (in.stream_active) flags |= kAuthFlagStreamActive;
    if (in.lease.hand_holding_vessel) flags |= kAuthFlagHandHoldingVessel;
    if (in.lease.bare_hand_only) flags |= kAuthFlagBareHandOnly;
    if (in.lease.already_flavored) flags |= kAuthFlagAlreadyFlavored;
    if (in.lease.foam_detected) flags |= kAuthFlagFoamDetected;
    if (in.lease.mode_c_candidate) flags |= kAuthFlagModeCCandidate;

    writeU32(out + 0, in.lease.lease_id);
    writeU32(out + 4, in.lease.issued_at_ms);
    writeU16(out + 8, in.lease.ttl_ms);
    out[10] = static_cast<uint8_t>(in.lease.verdict);
    out[11] = static_cast<uint8_t>(in.lease.trap);
    out[12] = flags;
    writeU16(out + 13, floatToScaledU16(in.lease.is_drinkware_prob, 1000.0f));
    writeU16(out + 15, floatToScaledU16(in.lease.uncertainty_pct, 100.0f));
    writeU16(out + 17, floatToScaledU16(in.lease.estimated_water_ml, 10.0f));
    writeU16(out + 19, floatToScaledU16(in.lease.cup_multiplier, 1000.0f));
    writeU16(out + 21, floatToScaledU16(in.lease.tap_flow_ml_per_sec, 100.0f));
    return kSize;
}

bool unpackPourAuth(const uint8_t *in, uint16_t len, PourAuthFrame &out) {
    if (!in || len != 23) return false;
    if (in[10] > static_cast<uint8_t>(CloudVerdict::VetoAlreadyFlavored)) return false;
    if (in[11] > static_cast<uint8_t>(TrapKind::PitcherOrAlreadyFlavored)) return false;
    out.lease.lease_id            = readU32(in + 0);
    out.lease.issued_at_ms        = readU32(in + 4);
    out.lease.ttl_ms              = readU16(in + 8);
    out.lease.verdict             = static_cast<CloudVerdict>(in[10]);
    out.lease.trap                = static_cast<TrapKind>(in[11]);
    const uint8_t flags           = in[12];
    out.stream_active             = (flags & kAuthFlagStreamActive) != 0;
    out.lease.hand_holding_vessel = (flags & kAuthFlagHandHoldingVessel) != 0;
    out.lease.bare_hand_only      = (flags & kAuthFlagBareHandOnly) != 0;
    out.lease.already_flavored    = (flags & kAuthFlagAlreadyFlavored) != 0;
    out.lease.foam_detected       = (flags & kAuthFlagFoamDetected) != 0;
    out.lease.mode_c_candidate    = (flags & kAuthFlagModeCCandidate) != 0;
    out.lease.is_drinkware_prob   = static_cast<float>(readU16(in + 13)) * 0.001f;
    out.lease.uncertainty_pct     = static_cast<float>(readU16(in + 15)) * 0.01f;
    out.lease.estimated_water_ml  = static_cast<float>(readU16(in + 17)) * 0.1f;
    out.lease.cup_multiplier      = static_cast<float>(readU16(in + 19)) * 0.001f;
    out.lease.tap_flow_ml_per_sec = static_cast<float>(readU16(in + 21)) * 0.01f;
    return true;
}

uint16_t packTelemetry(const TelemetryFrame &in, uint8_t *out, uint16_t cap) {
    constexpr uint16_t kSize = 23;
    if (!out || cap < kSize) return 0;

    writeU32(out + 0, in.uptime_ms);
    out[4] = static_cast<uint8_t>(in.active_channel);
    out[5] = static_cast<uint8_t>(in.operating_mode);
    out[6] = static_cast<uint8_t>(in.dosing_state);
    out[7] = static_cast<uint8_t>(in.last_stop_reason);
    out[8] = in.flags;
    writeU16(out + 9, in.dose_ml_x100);
    writeU32(out + 11, static_cast<uint32_t>(in.scale_mass_g_x10));
    writeU16(out + 15, static_cast<uint16_t>(in.bay_temp_c_x100));
    writeU16(out + 17, in.v12_mv);
    out[19] = in.bottle_a_pct;
    out[20] = in.bottle_b_pct;
    out[21] = static_cast<uint8_t>(in.freshness_a);
    out[22] = static_cast<uint8_t>(in.freshness_b);
    return kSize;
}

bool unpackTelemetry(const uint8_t *in, uint16_t len, TelemetryFrame &out) {
    if (!in || len != 23) return false;
    out.uptime_ms        = readU32(in + 0);
    out.active_channel   = static_cast<ActiveChannel>(in[4]);
    out.operating_mode   = static_cast<OperatingMode>(in[5]);
    out.dosing_state     = static_cast<DosingState>(in[6]);
    out.last_stop_reason = static_cast<StopReason>(in[7]);
    out.flags            = in[8];
    out.dose_ml_x100     = readU16(in + 9);
    out.scale_mass_g_x10 = static_cast<int32_t>(readU32(in + 11));
    out.bay_temp_c_x100  = static_cast<int16_t>(readU16(in + 15));
    out.v12_mv           = readU16(in + 17);
    out.bottle_a_pct     = in[19];
    out.bottle_b_pct     = in[20];
    out.freshness_a      = static_cast<FreshnessAlert>(in[21]);
    out.freshness_b      = static_cast<FreshnessAlert>(in[22]);
    return true;
}

uint16_t packPrivacyStatus(const PrivacyStatusFrame &in, uint8_t *out, uint16_t cap) {
    constexpr uint16_t kSize = 10;
    if (!out || cap < kSize) return 0;
    out[0] = in.shutter_closed ? 1 : 0;
    out[1] = in.cm4_powered ? 1 : 0;
    out[2] = in.cam_streaming ? 1 : 0;
    out[3] = in.cloud_paused ? 1 : 0;
    out[4] = in.zdr_zero_bytes_ok ? 1 : 0;
    out[5] = in.ram_ring_count;
    writeU32(out + 6, in.wake_counter);
    return kSize;
}

bool unpackPrivacyStatus(const uint8_t *in, uint16_t len, PrivacyStatusFrame &out) {
    if (!in || len != 10) return false;
    out.shutter_closed    = (in[0] != 0);
    out.cm4_powered       = (in[1] != 0);
    out.cam_streaming     = (in[2] != 0);
    out.cloud_paused      = (in[3] != 0);
    out.zdr_zero_bytes_ok = (in[4] != 0);
    out.ram_ring_count    = in[5];
    out.wake_counter      = readU32(in + 6);
    return true;
}

uint16_t packSettingSetIf(const SettingSetIfFrame &in, uint8_t *out, uint16_t cap) {
    const uint8_t vlen = (in.value.length <= kSettingValueMax) ? in.value.length : kSettingValueMax;
    const uint16_t need = static_cast<uint16_t>(10 + vlen);
    if (!out || cap < need) return 0;
    out[0] = static_cast<uint8_t>(in.key);
    writeU64(out + 1, in.expected_revision);
    out[9] = vlen;
    if (vlen > 0) memcpy(out + 10, in.value.bytes, vlen);
    return need;
}

bool unpackSettingSetIf(const uint8_t *in, uint16_t len, SettingSetIfFrame &out) {
    if (!in || len < 10) return false;
    const uint8_t vlen = in[9];
    if (vlen > kSettingValueMax || len != static_cast<uint16_t>(10 + vlen)) return false;
    out.key               = static_cast<SettingKey>(in[0]);
    out.expected_revision = readU64(in + 1);
    out.value             = SettingValue();
    out.value.length      = vlen;
    if (vlen > 0) memcpy(out.value.bytes, in + 10, vlen);
    return true;
}

uint16_t packSettingAck(const SettingAckFrame &in, uint8_t *out, uint16_t cap) {
    const uint8_t vlen = (in.value.length <= kSettingValueMax) ? in.value.length : kSettingValueMax;
    const uint16_t need = static_cast<uint16_t>(11 + vlen);
    if (!out || cap < need) return 0;
    out[0] = static_cast<uint8_t>(in.key);
    out[1] = static_cast<uint8_t>(in.result);
    writeU64(out + 2, in.current_revision);
    out[10] = vlen;
    if (vlen > 0) memcpy(out + 11, in.value.bytes, vlen);
    return need;
}

bool unpackSettingAck(const uint8_t *in, uint16_t len, SettingAckFrame &out) {
    if (!in || len < 11) return false;
    const uint8_t vlen = in[10];
    if (vlen > kSettingValueMax || len != static_cast<uint16_t>(11 + vlen)) return false;
    out.key              = static_cast<SettingKey>(in[0]);
    out.result           = static_cast<SettingResult>(in[1]);
    out.current_revision = readU64(in + 2);
    out.value            = SettingValue();
    out.value.length     = vlen;
    if (vlen > 0) memcpy(out.value.bytes, in + 11, vlen);
    return true;
}

uint16_t packDisplayState(const DisplayStateFrame &in, uint8_t *out, uint16_t cap) {
    constexpr uint16_t kSize = 33;
    if (!out || cap < kSize) return 0;
    out[0] = static_cast<uint8_t>(in.screen);
    out[1] = static_cast<uint8_t>(in.active_channel);
    out[2] = in.bottle_pct;
    writeU16(out + 3, in.pour_ml_x10);
    writeU16(out + 5, in.target_ml_x10);
    out[7] = static_cast<uint8_t>(in.freshness_alert);
    out[8] = in.flags;
    memcpy(out + 9, in.label, 24);
    return kSize;
}

bool unpackDisplayState(const uint8_t *in, uint16_t len, DisplayStateFrame &out) {
    if (!in || len != 33) return false;
    out.screen          = static_cast<DisplayScreen>(in[0]);
    out.active_channel  = static_cast<ActiveChannel>(in[1]);
    out.bottle_pct      = in[2];
    out.pour_ml_x10     = readU16(in + 3);
    out.target_ml_x10   = readU16(in + 5);
    out.freshness_alert = static_cast<FreshnessAlert>(in[7]);
    out.flags           = in[8];
    memcpy(out.label, in + 9, 24);
    out.label[23] = '\0';
    return true;
}

uint16_t packDisplayInput(const DisplayInputFrame &in, uint8_t *out, uint16_t cap) {
    constexpr uint16_t kSize = 2;
    if (!out || cap < kSize) return 0;
    out[0] = static_cast<uint8_t>(in.event);
    out[1] = in.param;
    return kSize;
}

bool unpackDisplayInput(const uint8_t *in, uint16_t len, DisplayInputFrame &out) {
    if (!in || len != 2) return false;
    if (in[0] > static_cast<uint8_t>(DisplayEvent::PresetShot)) return false;
    out.event = static_cast<DisplayEvent>(in[0]);
    out.param = in[1];
    return true;
}

uint16_t packCareCommand(const CareCommandFrame &in, uint8_t *out, uint16_t cap) {
    constexpr uint16_t kSize = 3;
    if (!out || cap < kSize) return 0;
    out[0] = static_cast<uint8_t>(in.op);
    out[1] = static_cast<uint8_t>(in.channel);
    out[2] = in.ble_proximity_verified ? 1 : 0;
    return kSize;
}

bool unpackCareCommand(const uint8_t *in, uint16_t len, CareCommandFrame &out) {
    if (!in || len != 3) return false;
    if (in[0] > static_cast<uint8_t>(CareOp::ScaleTare)) return false;
    if (in[1] != static_cast<uint8_t>(PumpChannel::A) &&
        in[1] != static_cast<uint8_t>(PumpChannel::B) &&
        in[1] != static_cast<uint8_t>(PumpChannel::None)) {
        return false;
    }
    out.op                     = static_cast<CareOp>(in[0]);
    out.channel                = static_cast<PumpChannel>(in[1]);
    out.ble_proximity_verified = (in[2] != 0);
    return true;
}

}  // namespace wire
}  // namespace companion_policy
