#pragma once

#include "echo_policy.h"
#include "proto_msg.h"

#include <Arduino.h>

// ════════════════════════════════════════════════════════════
//  EchoCancel — the main board hears everything it says on J9
// ════════════════════════════════════════════════════════════
//
// U7's /RE is tied to GND on hardware/pcb/pcba/pcba.tsx, so the transceiver's
// receiver runs while its driver does and every byte the main board puts on the
// pair comes straight back on its own RX. HDLC reads a stream, not lines, so
// the echo is cancelled a layer below the protocol: this wraps the UART and
// swallows what it wrote before anything reaches the framer.
//
// The 4.3B at the other end gates its receiver off while driving and has no
// echo to cancel, which is why only this side wraps its UART.
//
// The decision — which byte is this end's own echo, and what a byte that is not
// one means — is EchoMatcher in lib/echo_policy, where `pio test -e native`
// reaches it. What is here is the Stream around it.
//
// Both ends take turns so a desync should not fire (proto_link.h, and the
// display's outbound queue). desyncs is what says otherwise: it is the count of
// collisions that reached the wire despite that discipline, and it should stay
// at zero on a healthy pair.
class EchoCancel : public Stream {
public:
    explicit EchoCancel(HardwareSerial &s) : ser(s) {}

    size_t write(uint8_t b) override { matcher.sent(&b, 1); return ser.write(b); }
    size_t write(const uint8_t *b, size_t n) override { matcher.sent(b, n); return ser.write(b, n); }

    int available() override {
        drain();
        if (pendingCount_ > 0) return (int)pendingCount_;
        return ser.available();
    }
    int read() override {
        drain();
        if (pendingCount_ == 0) refill();
        if (pendingCount_ == 0) return -1;
        const uint8_t b = pending_[pendingHead_++];
        --pendingCount_;
        if (pendingCount_ == 0) pendingHead_ = 0;
        return b;
    }
    int peek() override {
        drain();
        if (pendingCount_ == 0) refill();
        return pendingCount_ ? pending_[pendingHead_] : -1;
    }
    void flush() override    { ser.flush(); }

    size_t echoOutstanding() const { return matcher.outstanding(); }
    size_t echoSwallowed() const { return matcher.swallowed(); }
    size_t echoHighWater() const { return matcher.highWater(); }
    size_t echoDesyncs() const { return matcher.desyncs(); }   // collisions that reached the wire

private:
    // The matcher's ring holds the largest frame this pair carries, after HDLC
    // byte stuffing, which in the worst case doubles it. The assert is what
    // stops the frame size and that capacity drifting apart.
    static_assert(echo_policy::EchoMatcher::kCapacity >= 2 * (size_t)(J9_MAX_PAYLOAD + 8),
                  "a stuffed J9 frame has to fit the echo the sender must swallow");

    // Drain hardware RX in bulk chunks so a 1 KB OTA echo does not pay per-byte
    // UART driver locking and flash instruction-cache overhead. Any byte that is
    // not our echo is kept in pending_[] in arrival order for the framer.
    void drain() {
        while (matcher.expecting() && pendingCount_ > 0) {
            if (!matcher.consumeEcho(pending_[pendingHead_])) return;
            ++pendingHead_;
            --pendingCount_;
            if (pendingCount_ == 0) pendingHead_ = 0;
        }
        while (matcher.expecting() && pendingCount_ == 0) {
            const int avail = ser.available();
            if (avail <= 0) return;
            size_t want = (size_t)avail;
            if (want > matcher.outstanding()) want = matcher.outstanding();
            if (want > sizeof(pending_)) want = sizeof(pending_);
            const size_t got = ser.read(pending_, want);
            if (got == 0) return;
            for (size_t i = 0; i < got; ++i) {
                if (!matcher.consumeEcho(pending_[i])) {
                    pendingHead_ = i;
                    pendingCount_ = got - i;
                    return;
                }
            }
        }
    }

    void refill() {
        if (pendingCount_ != 0 || matcher.expecting()) return;
        const int avail = ser.available();
        if (avail <= 0) return;
        const size_t want = (size_t)avail < sizeof(pending_) ? (size_t)avail : sizeof(pending_);
        pendingHead_ = 0;
        pendingCount_ = ser.read(pending_, want);
    }

    HardwareSerial &ser;
    echo_policy::EchoMatcher matcher;
    uint8_t pending_[256] = {};
    size_t pendingHead_ = 0;
    size_t pendingCount_ = 0;
};
