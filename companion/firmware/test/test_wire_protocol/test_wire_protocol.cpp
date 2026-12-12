#include <string.h>
#include <unity.h>

#include "wire_protocol.h"

using namespace companion_policy;
using namespace companion_policy::wire;

void setUp() {}
void tearDown() {}

namespace {

void test_pour_auth_and_hdlc_escaping_roundtrip() {
    PourAuthFrame tx;
    // Include 0x7E and 0x7D bytes inside lease_id to stress HDLC byte-stuffing!
    tx.lease.lease_id            = 0x7E7D7E01u;
    tx.lease.issued_at_ms        = 0x12345678u;
    tx.lease.ttl_ms              = kAuthTtlMs;
    tx.lease.verdict             = CloudVerdict::AuthorizePour;
    tx.lease.trap                = TrapKind::None;
    tx.lease.is_drinkware_prob   = 0.964f;
    tx.lease.uncertainty_pct     = 7.25f;
    tx.lease.estimated_water_ml  = 240.0f;
    tx.lease.cup_multiplier      = 1.050f;
    tx.lease.tap_flow_ml_per_sec = 43.70f;
    tx.lease.hand_holding_vessel = true;
    tx.lease.foam_detected       = true;
    tx.stream_active             = true;

    uint8_t payload[kWireMaxPayloadBytes];
    const uint16_t plen = packPourAuth(tx, payload, sizeof(payload));
    TEST_ASSERT_EQUAL_UINT16(23, plen);

    uint8_t wire_buf[kMaxEncodedFrame];
    const size_t wlen =
        encodeFrame(MsgType::PourAuthLease, 7, payload, plen, wire_buf, sizeof(wire_buf));
    TEST_ASSERT_TRUE(wlen > plen + 7);  // includes flags + escapes + CRC

    FrameDecoder dec;
    DecodedFrame frame;
    bool got = false;
    for (size_t i = 0; i < wlen; ++i) {
        if (dec.feed(wire_buf[i], frame)) got = true;
    }
    TEST_ASSERT_TRUE(got);
    TEST_ASSERT_EQUAL(MsgType::PourAuthLease, frame.type);
    TEST_ASSERT_EQUAL_UINT8(7, frame.seq);
    TEST_ASSERT_EQUAL_UINT32(0, dec.crcErrors());

    PourAuthFrame rx;
    TEST_ASSERT_TRUE(unpackPourAuth(frame.payload, frame.payload_len, rx));
    TEST_ASSERT_EQUAL_UINT32(tx.lease.lease_id, rx.lease.lease_id);
    TEST_ASSERT_EQUAL_UINT16(kAuthTtlMs, rx.lease.ttl_ms);
    TEST_ASSERT_TRUE(rx.stream_active);
    TEST_ASSERT_TRUE(rx.lease.hand_holding_vessel);
    TEST_ASSERT_TRUE(rx.lease.foam_detected);
    TEST_ASSERT_FLOAT_WITHIN(0.002f, 0.964f, rx.lease.is_drinkware_prob);
    TEST_ASSERT_FLOAT_WITHIN(0.002f, 1.050f, rx.lease.cup_multiplier);
    TEST_ASSERT_FLOAT_WITHIN(0.02f, 43.70f, rx.lease.tap_flow_ml_per_sec);
}

void test_telemetry_privacy_settings_and_display_roundtrip() {
    uint8_t payload[kWireMaxPayloadBytes];
    uint8_t wire_buf[kMaxEncodedFrame];
    FrameDecoder dec;
    DecodedFrame frame;

    // 1. Telemetry
    TelemetryFrame t_tx;
    t_tx.uptime_ms        = 987654u;
    t_tx.active_channel   = ActiveChannel::FlavorB;
    t_tx.operating_mode   = OperatingMode::ModeB_OfflineScale;
    t_tx.dosing_state     = DosingState::Pouring;
    t_tx.flags            = kTelemFlagTrayAttached | kTelemFlagHwSafetyOk;
    t_tx.dose_ml_x100     = 1553;
    t_tx.scale_mass_g_x10 = -125;  // negative tare drift sanity check
    t_tx.bay_temp_c_x100  = 2415;
    t_tx.v12_mv           = 12040;
    t_tx.bottle_a_pct     = 82;
    t_tx.bottle_b_pct     = 47;
    t_tx.freshness_a      = FreshnessAlert::AmberNudge;
    t_tx.freshness_b      = FreshnessAlert::Fresh;

    uint16_t plen = packTelemetry(t_tx, payload, sizeof(payload));
    size_t   wlen = encodeFrame(MsgType::Telemetry, 1, payload, plen, wire_buf, sizeof(wire_buf));
    bool     got  = false;
    for (size_t i = 0; i < wlen; ++i) got |= dec.feed(wire_buf[i], frame);
    TEST_ASSERT_TRUE(got);
    TelemetryFrame t_rx;
    TEST_ASSERT_TRUE(unpackTelemetry(frame.payload, frame.payload_len, t_rx));
    TEST_ASSERT_EQUAL_INT32(-125, t_rx.scale_mass_g_x10);
    TEST_ASSERT_EQUAL_UINT16(1553, t_rx.dose_ml_x100);
    TEST_ASSERT_EQUAL(FreshnessAlert::AmberNudge, t_rx.freshness_a);

    // 2. PrivacyStatus
    PrivacyStatusFrame p_tx;
    p_tx.shutter_closed    = true;
    p_tx.cm4_powered       = false;
    p_tx.zdr_zero_bytes_ok = true;
    p_tx.ram_ring_count    = 10;
    p_tx.wake_counter      = 412;
    plen = packPrivacyStatus(p_tx, payload, sizeof(payload));
    wlen = encodeFrame(MsgType::PrivacyStatus, 2, payload, plen, wire_buf, sizeof(wire_buf));
    got  = false;
    for (size_t i = 0; i < wlen; ++i) got |= dec.feed(wire_buf[i], frame);
    TEST_ASSERT_TRUE(got);
    PrivacyStatusFrame p_rx;
    TEST_ASSERT_TRUE(unpackPrivacyStatus(frame.payload, frame.payload_len, p_rx));
    TEST_ASSERT_TRUE(p_rx.shutter_closed);
    TEST_ASSERT_FALSE(p_rx.cm4_powered);
    TEST_ASSERT_EQUAL_UINT32(412, p_rx.wake_counter);

    // 3. SettingSetIf + SettingAck
    SettingSetIfFrame s_tx;
    s_tx.key               = SettingKey::FlavorNameA;
    s_tx.expected_revision = (3ULL << 32) | 17ULL;
    s_tx.value             = SettingValue::fromText("Diet Mtn Dew");
    plen = packSettingSetIf(s_tx, payload, sizeof(payload));
    wlen = encodeFrame(MsgType::SettingSetIf, 3, payload, plen, wire_buf, sizeof(wire_buf));
    got  = false;
    for (size_t i = 0; i < wlen; ++i) got |= dec.feed(wire_buf[i], frame);
    TEST_ASSERT_TRUE(got);
    SettingSetIfFrame s_rx;
    TEST_ASSERT_TRUE(unpackSettingSetIf(frame.payload, frame.payload_len, s_rx));
    TEST_ASSERT_EQUAL_UINT64(s_tx.expected_revision, s_rx.expected_revision);
    TEST_ASSERT_TRUE(s_tx.value.equals(s_rx.value));

    SettingAckFrame a_tx;
    a_tx.key              = SettingKey::FlavorNameA;
    a_tx.result           = SettingResult::Conflict;
    a_tx.current_revision = (3ULL << 32) | 18ULL;
    a_tx.value            = SettingValue::fromText("Pepsi Zero");
    plen = packSettingAck(a_tx, payload, sizeof(payload));
    SettingAckFrame a_rx;
    TEST_ASSERT_TRUE(unpackSettingAck(payload, plen, a_rx));
    TEST_ASSERT_EQUAL(SettingResult::Conflict, a_rx.result);
    TEST_ASSERT_EQUAL_UINT64(a_tx.current_revision, a_rx.current_revision);
    TEST_ASSERT_TRUE(a_tx.value.equals(a_rx.value));

    // 4. DisplayState + DisplayInput + CareCommand
    DisplayStateFrame d_tx;
    d_tx.screen         = DisplayScreen::PrivacyClosed;
    d_tx.active_channel = ActiveChannel::PlainWater;
    d_tx.bottle_pct     = 64;
    strncpy(d_tx.label, "PRIVACY CLOSED", sizeof(d_tx.label) - 1);
    plen = packDisplayState(d_tx, payload, sizeof(payload));
    DisplayStateFrame d_rx;
    TEST_ASSERT_TRUE(unpackDisplayState(payload, plen, d_rx));
    TEST_ASSERT_EQUAL(DisplayScreen::PrivacyClosed, d_rx.screen);
    TEST_ASSERT_EQUAL_STRING("PRIVACY CLOSED", d_rx.label);

    DisplayInputFrame di_tx;
    di_tx.event = DisplayEvent::ConfirmModeC;
    di_tx.param = 12;
    plen        = packDisplayInput(di_tx, payload, sizeof(payload));
    DisplayInputFrame di_rx;
    TEST_ASSERT_TRUE(unpackDisplayInput(payload, plen, di_rx));
    TEST_ASSERT_EQUAL(DisplayEvent::ConfirmModeC, di_rx.event);
    TEST_ASSERT_EQUAL_UINT8(12, di_rx.param);

    CareCommandFrame c_tx;
    c_tx.op                     = CareOp::RinseStart;
    c_tx.channel                = PumpChannel::B;
    c_tx.ble_proximity_verified = true;
    plen                        = packCareCommand(c_tx, payload, sizeof(payload));
    CareCommandFrame c_rx;
    TEST_ASSERT_TRUE(unpackCareCommand(payload, plen, c_rx));
    TEST_ASSERT_EQUAL(CareOp::RinseStart, c_rx.op);
    TEST_ASSERT_EQUAL(PumpChannel::B, c_rx.channel);
    TEST_ASSERT_TRUE(c_rx.ble_proximity_verified);
}

void test_crc_corruption_rejected_and_stream_resyncs() {
    PrivacyStatusFrame tx;
    tx.wake_counter = 99;
    uint8_t payload[16];
    const uint16_t plen = packPrivacyStatus(tx, payload, sizeof(payload));

    uint8_t bad_frame[kMaxEncodedFrame];
    uint8_t good_frame[kMaxEncodedFrame];
    const size_t blen = encodeFrame(MsgType::PrivacyStatus, 1, payload, plen, bad_frame, sizeof(bad_frame));
    const size_t glen = encodeFrame(MsgType::PrivacyStatus, 2, payload, plen, good_frame, sizeof(good_frame));

    // Flip 1 bit inside the payload of bad_frame.
    bad_frame[blen / 2] ^= 0x04u;

    FrameDecoder dec;
    DecodedFrame out;
    bool got_bad = false;
    for (size_t i = 0; i < blen; ++i) {
        if (dec.feed(bad_frame[i], out)) got_bad = true;
    }
    TEST_ASSERT_FALSE(got_bad);
    TEST_ASSERT_EQUAL_UINT32(1, dec.crcErrors());

    // Immediately stream a valid frame: decoder MUST resync and accept it!
    bool got_good = false;
    for (size_t i = 0; i < glen; ++i) {
        if (dec.feed(good_frame[i], out)) got_good = true;
    }
    TEST_ASSERT_TRUE(got_good);
    TEST_ASSERT_EQUAL_UINT8(2, out.seq);
}

void test_malformed_truncated_and_oversized_frames_rejected() {
    uint8_t tiny[4];
    uint8_t payload[8] = {1, 2, 3, 4, 5, 6, 7, 8};
    // Output buffer too small -> returns 0 cleanly without overflow.
    TEST_ASSERT_EQUAL_UINT(0, encodeFrame(MsgType::DisplayInput, 1, payload, 2, tiny, sizeof(tiny)));
    // Payload exceeds kWireMaxPayloadBytes -> returns 0.
    uint8_t big[kMaxEncodedFrame];
    TEST_ASSERT_EQUAL_UINT(0, encodeFrame(MsgType::Telemetry, 1, payload, kWireMaxPayloadBytes + 1,
                                          big, sizeof(big)));

    // Truncated frame (less than header + CRC) rejected cleanly.
    FrameDecoder dec;
    DecodedFrame out;
    const uint8_t trunc[] = {kHdlcFlag, 0x01, 0x10, 0x00, kHdlcFlag};
    for (size_t i = 0; i < sizeof(trunc); ++i) {
        TEST_ASSERT_FALSE(dec.feed(trunc[i], out));
    }
    TEST_ASSERT_EQUAL_UINT32(1, dec.malformedFrames());
}

void test_single_flag_back_to_back_hdlc_abort_and_invalid_enum_rejected() {
    DisplayInputFrame d1;
    d1.event = DisplayEvent::TapCycle;
    d1.param = 1;
    DisplayInputFrame d2;
    d2.event = DisplayEvent::ConfirmModeC;
    d2.param = 12;

    uint8_t p1[4], p2[4];
    uint8_t w1[kMaxEncodedFrame], w2[kMaxEncodedFrame];
    const uint16_t pl1 = packDisplayInput(d1, p1, sizeof(p1));
    const uint16_t pl2 = packDisplayInput(d2, p2, sizeof(p2));
    const size_t   wl1 = encodeFrame(MsgType::DisplayInput, 10, p1, pl1, w1, sizeof(w1));
    const size_t   wl2 = encodeFrame(MsgType::DisplayInput, 11, p2, pl2, w2, sizeof(w2));

    // Concatenate sharing ONE 0x7E flag between frames (skip leading 0x7E of w2).
    FrameDecoder dec;
    DecodedFrame out;
    int decoded_count = 0;
    for (size_t i = 0; i < wl1; ++i) {
        if (dec.feed(w1[i], out)) {
            decoded_count++;
            TEST_ASSERT_EQUAL_UINT8(10, out.seq);
        }
    }
    for (size_t i = 1; i < wl2; ++i) {
        if (dec.feed(w2[i], out)) {
            decoded_count++;
            TEST_ASSERT_EQUAL_UINT8(11, out.seq);
        }
    }
    TEST_ASSERT_EQUAL_INT(2, decoded_count);

    // HDLC abort (0x7D immediately followed by 0x7E) increments malformedFrames cleanly.
    const uint32_t before_bad = dec.malformedFrames();
    const uint8_t abort_seq[] = {kHdlcFlag, 0x01, 0x10, kHdlcEscape, kHdlcFlag};
    for (size_t i = 0; i < sizeof(abort_seq); ++i) {
        TEST_ASSERT_FALSE(dec.feed(abort_seq[i], out));
    }
    TEST_ASSERT_EQUAL_UINT32(before_bad + 1, dec.malformedFrames());

    // Out-of-range enum bytes rejected cleanly by unpackers.
    uint8_t bad_auth[23];
    memset(bad_auth, 0, sizeof(bad_auth));
    bad_auth[10] = 99;  // invalid CloudVerdict
    PourAuthFrame rx_auth;
    TEST_ASSERT_FALSE(unpackPourAuth(bad_auth, sizeof(bad_auth), rx_auth));

    uint8_t bad_care[3] = {99, 0, 1};
    CareCommandFrame rx_care;
    TEST_ASSERT_FALSE(unpackCareCommand(bad_care, sizeof(bad_care), rx_care));
}

}  // namespace

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_pour_auth_and_hdlc_escaping_roundtrip);
    RUN_TEST(test_telemetry_privacy_settings_and_display_roundtrip);
    RUN_TEST(test_crc_corruption_rejected_and_stream_resyncs);
    RUN_TEST(test_malformed_truncated_and_oversized_frames_rejected);
    RUN_TEST(test_single_flag_back_to_back_hdlc_abort_and_invalid_enum_rejected);
    return UNITY_END();
}
