#include "ota.h"

#include "proto_msg.h"
#include "ota_receiver.h"
#include "link.h"
#include "faucet_link.h"
#include "machine.h"
#include "settings.h"

#include <esp_system.h>

// Each chunk plus its 4-byte offset has to fit what its link can carry, and
// the length that carries it has to be wide enough to say so.
static_assert(sizeof(OtaBeginPayload) <= LINK_ANNOUNCE_MAX,
              "OTA_BEGIN is queued in link.cpp's announcement queue");
static_assert(OTA_CHUNK_J9 + 4 <= J9_MAX_PAYLOAD,
              "a J9 chunk plus its offset has to fit one HDLC frame");
static_assert(OTA_CHUNK_J3 + 4 <= UINT16_MAX, "the send length is uint16_t");

// ── The session ───────────────────────────────────────────────────────────
static OtaTarget target = OTA_TGT_NONE;
static uint32_t  imgSize = 0;
static uint32_t  imgCrc = 0;
static uint16_t  chunk = 0;
static uint32_t  lastReported = 0;
static uint32_t  openedAtMs = 0;
static uint8_t   imgKind = OTA_KIND_APP;

// Which side of this board the image is arriving from. The console is a laptop
// on USB; J3 is the faucet display, relaying a phone.
enum : uint8_t { OTA_SRC_CONSOLE = 0, OTA_SRC_J3 };
static uint8_t   source = OTA_SRC_CONSOLE;

// The console carries every image byte, so 115200 is a ceiling on the whole
// transfer no matter how fast the links get. A session raises it and drops back
// when it ends. Nothing can be stranded at the high rate: opening this port
// resets the board, and a reset always comes up at OTA_CONSOLE_BAUD_IDLE.
static const uint32_t OTA_CONSOLE_BAUD_IDLE = 115200;
// 500000, not 921600. Measured on this board: a request for 921600 comes out
// near 1 Mbps and every byte after it is garbage to a host that believed the
// number. 500000 divides cleanly at both ends and is 4.3x the idle rate.
static const uint32_t OTA_CONSOLE_BAUD_FAST = 500000;
static bool consoleFast = false;

static void consoleBaud(uint32_t rate) {
    Serial.flush();
    Serial.updateBaudRate(rate);
    consoleFast = (rate != OTA_CONSOLE_BAUD_IDLE);
}
// Until the far end says something, BEGIN may simply have been dropped —
// opening this board's console resets it, and a link takes seconds to come
// back up. So it is offered again until a receiver answers.
static bool      sawReceiver = false;
static uint32_t  beganAtMs = 0;

// One chunk, which is the whole of what this board holds of an image.
static uint8_t   buf[OTA_CHUNK_J3];
static uint16_t  bufLen = 0;
static uint32_t  bufOffset = 0;
static bool      bufFull = false;

// Where the transfer had reached when the stall clock was last set. A session
// opens at kStallUnstarted rather than at 0, because the first chunk of every
// image is at offset 0 and would otherwise read as no movement at all.
static const uint32_t kStallUnstarted = 0xFFFFFFFFu;
static uint32_t  stallAtOffset = kStallUnstarted;
static uint32_t  stallSinceMs = 0;
// When the transfer last advanced. The clock above is reset by its own report;
// this one moves only when a chunk does.
static uint32_t  progressSinceMs = 0;

// Raw-mode state: how many bytes of the current chunk the host still owes.
static uint16_t  hostOwes = 0;
static uint16_t  hostGot = 0;
static uint32_t  askedHostAtMs = 0;

// `ota self` writes into this board's own spare slot rather than onto a link.
static OtaReceiver selfRx;

// A SELF IMAGE IS NOT INSTALLED UNTIL THIS BOARD RUNS IT. `finish()` moves the
// boot partition and changes nothing else: the spare slot holds what the next
// boot will load, and until there is a next boot this board goes on running the
// image it always was. So the restart is the last step of the update, not
// something to leave to whoever next unplugs the machine — without it a phone
// is told the update is done, the machine keeps answering as the old build, and
// the same update is offered again forever.
//
// It waits a moment first. The DONE that ends the session is what the phone is
// listening for, and on J3 that has to reach the faucet and be relayed over BLE
// before this board drops the link by restarting under it.
static const uint32_t kSelfRestartDelayMs = 1500;
static bool     selfRestartPending = false;
static uint32_t selfRestartAtMs = 0;

static const char *targetName(OtaTarget t) {
    switch (t) {
        case OTA_TGT_SELF:      return "self";
        case OTA_TGT_FAUCET:    return "faucet";
        case OTA_TGT_ENCLOSURE: return "enclosure";
        default:                return "none";
    }
}

// Volunteering a frame. J3 is full duplex and takes it now; J9 is not, so the
// enclosure's copy waits in the announcement queue for its next turn.
static bool volunteer(OtaTarget t, uint8_t type, const void *data, uint8_t len) {
    if (t == OTA_TGT_FAUCET) return faucetLinkSendOta(type, data, len);
    if (t == OTA_TGT_ENCLOSURE) { linkQueueOta(type, data, len); return true; }
    return false;
}

// Answering a request, from inside its dispatch.
// uint16_t: a J3 chunk plus its offset is 1028 bytes, and a uint8_t length
// here silently became 4 — every frame carrying an offset and no image.
static bool reply(OtaTarget t, uint8_t type, const void *data, uint16_t len) {
    if (t == OTA_TGT_FAUCET)    return faucetLinkSendOta(type, data, len);
    if (t == OTA_TGT_ENCLOSURE) return linkReplyOta(type, data, len);
    return false;
}

static void endSession(const char *how, uint8_t state, uint8_t err) {
    if (target != OTA_TGT_NONE && target != OTA_TGT_SELF && state != OTA_STATE_DONE)
        volunteer(target, MSG_OTA_ABORT, nullptr, 0);
    if (target == OTA_TGT_SELF && state != OTA_STATE_DONE) selfRx.abort();
    Serial.printf("\nOTA:%s state=%u err=%u\n", how, state, err);
    if (source == OTA_SRC_J3) {
        OtaStatePayload st{state, err, bufOffset};
        faucetLinkSendOta(MSG_OTA_SRC_END, &st, sizeof(st));
    }
    if (consoleFast) { delay(20); consoleBaud(OTA_CONSOLE_BAUD_IDLE); }
    source = OTA_SRC_CONSOLE;
    target = OTA_TGT_NONE;
    sawReceiver = false;
    hostOwes = hostGot = 0;
    bufFull = false;
    bufLen = 0;
}

// ── Asking the host for the bytes a receiver just asked us for ────────────
static void askHost(uint32_t offset) {
    uint32_t remain = imgSize - offset;
    uint16_t want = (remain < chunk) ? (uint16_t)remain : chunk;
    bufOffset = offset;
    bufLen = want;
    bufFull = false;
    hostOwes = want;
    hostGot = 0;
    askedHostAtMs = millis();
    if (source == OTA_SRC_J3) {
        OtaSrcNeedPayload need{offset, want};
        faucetLinkSendOta(MSG_OTA_SRC_NEED, &need, sizeof(need));
        return;
    }
    Serial.printf("\nOTA:NEED %lu %u\n", (unsigned long)offset, want);
}

bool otaAwaitingHostBytes() { return source == OTA_SRC_CONSOLE && hostOwes > 0; }

// The chunk is complete. Where it goes from here is the same whichever side it
// arrived on.
static void bytesHeld() {
    bufFull = true;
    if (target == OTA_TGT_SELF) {
        if (!selfRx.write(bufOffset, buf, bufLen)) {
            endSession("FAIL", selfRx.state, selfRx.err);
            return;
        }
        if (selfRx.nextOffset() < imgSize) {
            askHost(selfRx.nextOffset());
        } else if (selfRx.finish()) {
            endSession("DONE", selfRx.state, selfRx.err);
            selfRestartPending = true;
            selfRestartAtMs = millis() + kSelfRestartDelayMs;
        } else {
            endSession("FAIL", selfRx.state, selfRx.err);
        }
        return;
    }

    // The bytes are held now. On J3 they can go straight out, because both ends
    // may drive it at once. On J9 they cannot: the enclosure is polling, and the
    // frame leaves inside the turn its next request opens — otaOnRequest answers
    // it from this buffer without a further host round trip.
    if (target != OTA_TGT_FAUCET) return;

    uint8_t frame[4 + OTA_CHUNK_J3];
    memcpy(frame, &bufOffset, 4);
    memcpy(frame + 4, buf, bufLen);
    if (!faucetLinkSendOta(MSG_OTA_DATA, frame, (uint16_t)(4 + bufLen)))
        Serial.println("\nOTA:HOLD link busy");   // the receiver re-asks; bytes stay held
}

void otaFeedHostBytes() {
    while (hostOwes > 0) {
        const size_t got = Serial.read(buf + hostGot, hostOwes);
        if (got == 0) break;
        hostGot += (uint16_t)got;
        hostOwes -= (uint16_t)got;
    }
    if (hostOwes > 0 || bufFull) return;
    bytesHeld();
}

static bool otaMachineBusy() {
    if (machineState() != ST_IDLE) return true;
    const uint8_t n = machineNotice();
    if (n == NOTICE_LEAK || n == NOTICE_REFILL_LEAK) return true;
    MachineSweep sweep{};
    machineSweep(sweep);
    if (sweep.flowing) return true;
    MachineMove moving{};
    machineMove(moving);
    return moving.moving;
}

// ── A source on J3 ────────────────────────────────────────────────────────
void otaOnSrcBegin(const uint8_t *payload, uint16_t plen) {
    if (plen < sizeof(OtaSrcBeginPayload)) return;
    OtaSrcBeginPayload b;
    memcpy(&b, payload, sizeof(b));

    // A source repeating BEGIN into an open session it already opened is a
    // retry of a frame this board answered; the session it names is running.
    if (target != OTA_TGT_NONE) {
        if (source == OTA_SRC_J3 && target == b.target && imgSize == b.size) return;
        OtaStatePayload busy{OTA_STATE_FAILED, OTA_ERR_BUSY, 0};
        faucetLinkSendOta(MSG_OTA_SRC_END, &busy, sizeof(busy));
        return;
    }
    if (otaMachineBusy()) {
        Serial.printf("\nOTA:REFUSED machine busy (%s)\n", machineStateName());
        OtaStatePayload busy{OTA_STATE_FAILED, OTA_ERR_BUSY, 0};
        faucetLinkSendOta(MSG_OTA_SRC_END, &busy, sizeof(busy));
        return;
    }
    if (b.size == 0 || b.target == OTA_TGT_NONE || b.target == OTA_TGT_FAUCET) {
        // The faucet holds the radio; an image for it never crosses this board.
        OtaStatePayload no{OTA_STATE_FAILED, OTA_ERR_NONE, 0};
        faucetLinkSendOta(MSG_OTA_SRC_END, &no, sizeof(no));
        return;
    }

    source = OTA_SRC_J3;
    target = b.target;
    imgSize = b.size;
    imgCrc = b.crc32;
    imgKind = b.kind;
    chunk = (target == OTA_TGT_ENCLOSURE) ? OTA_CHUNK_J9 : OTA_CHUNK_J3;
    lastReported = 0;
    openedAtMs = beganAtMs = millis();
    sawReceiver = false;
    bufFull = false;
    bufLen = 0;
    stallAtOffset = kStallUnstarted;
    stallSinceMs = millis();
    progressSinceMs = millis();
    hostOwes = hostGot = 0;

    Serial.printf("\nOTA:BEGIN %s size=%lu crc=%08lX kind=%u via J3\n",
                  targetName(target), (unsigned long)imgSize,
                  (unsigned long)imgCrc, imgKind);

    if (target == OTA_TGT_SELF) {
        if (!selfRx.begin(imgSize, imgCrc, imgKind)) {
            endSession("FAIL", selfRx.state, selfRx.err);
            return;
        }
        askHost(0);
        return;
    }
    OtaBeginPayload begin{imgSize, imgCrc, chunk, imgKind};
    volunteer(target, MSG_OTA_BEGIN, &begin, sizeof(begin));
}

void otaOnSrcData(const uint8_t *payload, uint16_t plen) {
    if (source != OTA_SRC_J3 || target == OTA_TGT_NONE || plen < 4) return;
    uint32_t offset;
    memcpy(&offset, payload, 4);
    const uint16_t len = (uint16_t)(plen - 4);

    // A source over BLE cannot put a whole chunk in one frame — the phone's MTU
    // is a few hundred bytes and a chunk is 1 KB — so a chunk arrives as
    // several, each naming where in the image it starts. Only the next position
    // is taken: a late duplicate names one already passed, and appending it
    // would put the image out of step.
    if (hostOwes == 0 || offset != bufOffset + hostGot) return;
    if (len > hostOwes) return;
    memcpy(buf + hostGot, payload + 4, len);
    hostGot += len;
    hostOwes -= len;
    if (hostOwes > 0 || bufFull) return;
    bytesHeld();
}

void otaOnSrcAbort() {
    if (source != OTA_SRC_J3 || target == OTA_TGT_NONE) return;
    endSession("ABORT", OTA_STATE_IDLE, OTA_ERR_NONE);
}

// ── What a receiver on either link asks for ───────────────────────────────
bool otaOnRequest(OtaTarget from, const uint8_t *payload, uint16_t plen) {
    if (target == OTA_TGT_NONE || from != target) return false;
    sawReceiver = true;
    if (plen < sizeof(OtaReqPayload)) return false;

    OtaReqPayload req;
    memcpy(&req, payload, sizeof(req));
    if (req.offset > imgSize) return false;

    // Already holding exactly what it wants: answer straight from the buffer.
    if (bufFull && req.offset == bufOffset) {
        uint8_t frame[4 + OTA_CHUNK_J3];
        memcpy(frame, &bufOffset, 4);
        memcpy(frame + 4, buf, bufLen);
        const uint32_t sent = bufOffset;
        const uint16_t sentLen = bufLen;
        const bool ok = reply(target, MSG_OTA_DATA, frame, (uint16_t)(4 + bufLen));

        // Prefetch. Without this every chunk costs a full host round trip that
        // J9 cannot overlap — the receiver asks, this board has nothing, the
        // turn is spent, and the bytes only leave on the request after that.
        // Asking now means the next request finds them already here.
        if (ok && hostOwes == 0 && (uint32_t)(sent + sentLen) < imgSize)
            askHost(sent + sentLen);
        return ok;
    }

    if (hostOwes == 0) askHost(req.offset);
    return false;   // the bytes go out when the host supplies them
}

void otaOnState(OtaTarget from, const uint8_t *payload, uint16_t plen) {
    if (target == OTA_TGT_NONE || from != target) return;
    sawReceiver = true;
    if (plen < sizeof(OtaStatePayload)) return;

    OtaStatePayload st;
    memcpy(&st, payload, sizeof(st));

    if (st.state == OTA_STATE_DONE)   { endSession("DONE", st.state, st.err); return; }
    if (st.state == OTA_STATE_FAILED) { endSession("FAIL", st.state, st.err); return; }

    if (st.received >= lastReported + 65536) {
        lastReported = st.received;
        Serial.printf("\nOTA:AT %lu/%lu\n",
                      (unsigned long)st.received, (unsigned long)imgSize);
    }
}

bool otaBusy() { return target != OTA_TGT_NONE; }

void otaService() {
    // Ahead of the return below, because the session that armed this ended when
    // it did: `endSession` has already put the target back to none.
    if (selfRestartPending && (int32_t)(millis() - selfRestartAtMs) >= 0) {
        selfRestartPending = false;
        Serial.println("\nOTA:RESTART self — booting the image just taken");
        Serial.flush();
        esp_restart();
    }

    if (target == OTA_TGT_NONE) return;

    // A request the host never saw is a deadlock: it waits for a line, this
    // board waits for the bytes that line asked for, and neither speaks again.
    // The console changes rate at the start of a session, and the first request
    // is the one most likely to fall in that seam.
    //
    // Whether a part-arrived chunk may be re-asked is a property of the source.
    // Over J3 every frame names the offset it starts at and `otaOnSrcData`
    // takes only the one at `bufOffset + hostGot`, so a second ask for the
    // remainder cannot put the stream out of step: what the first send still
    // delivers either lands where it was going to, or names a position already
    // passed and is dropped by that same test. The console carries raw bytes in
    // arrival order with nothing naming where they belong, and is re-asked only
    // while none of the chunk has arrived.
    const bool resumable = (source == OTA_SRC_J3) || hostGot == 0;
    if (hostOwes > 0 && resumable && millis() - askedHostAtMs >= (source == OTA_SRC_J3 ? 400 : 1500)) {
        askedHostAtMs = millis();
        // From where this board is waiting: hostGot bytes of the chunk are
        // already held, and a frame at any other offset fails the test above.
        const uint32_t from = bufOffset + hostGot;
        if (source == OTA_SRC_J3) {
            OtaSrcNeedPayload need{from, hostOwes};
            faucetLinkSendOta(MSG_OTA_SRC_NEED, &need, sizeof(need));
        } else {
            Serial.printf("\nOTA:NEED %lu %u\n", (unsigned long)from, hostOwes);
        }
    }

    // A session that stops moving says so. While the host owes bytes the
    // console reads raw and answers nothing, so without this a stall is
    // indistinguishable from a board that has stopped existing.
    //
    // What says it is moving is bufOffset — where in the image the chunk this
    // board holds begins. It advances once per chunk on every path, including
    // `ota self`, where there is no far end to report progress at all.
    if (bufOffset != stallAtOffset) {
        stallAtOffset = bufOffset;
        stallSinceMs = millis();
        progressSinceMs = millis();
    }
    if (millis() - stallSinceMs >= 4000) {
        stallSinceMs = millis();
        Serial.printf("\nOTA:STALL owes=%u got=%u bufOff=%lu bufLen=%u full=%d seen=%d\n",
                      hostOwes, hostGot, (unsigned long)bufOffset, bufLen,
                      (int)bufFull, (int)sawReceiver);
    }

    if (!sawReceiver && target != OTA_TGT_SELF && millis() - beganAtMs >= 500) {
        beganAtMs = millis();
        OtaBeginPayload begin{imgSize, imgCrc, chunk, imgKind};
        volunteer(target, MSG_OTA_BEGIN, &begin, sizeof(begin));
    }

    // A session nobody is feeding any more. Measured from the last chunk that
    // moved rather than from the session's start: a transfer still advancing is
    // not one to give up on, however long it has taken, and a phone can go
    // quiet for minutes and come back. A BLE disconnect ends a session through
    // `bleOtaDisconnected` without waiting for this.
    if (millis() - progressSinceMs > 300000UL) endSession("FAIL", OTA_STATE_FAILED, OTA_ERR_NONE);
}

// ── Console ───────────────────────────────────────────────────────────────
void otaConsole(const String &line) {
    String rest = line.substring(3);
    rest.trim();

    if (rest.length() == 0) {
        Serial.printf("\nthis board: %s\n",
                      OtaReceiver::slotAvailable()
                          ? "a spare OTA slot is present — it can take an update"
                          : "SINGLE SLOT — no ota_1, so it cannot take an update");
        Serial.println("  ota <self|faucet|enclosure|art|logos|logos-faucet> <size> <crc32>");
        Serial.println("  ota cloud [check|install]");
        Serial.println("  ota auto [on|off]");
        if (target != OTA_TGT_NONE)
            Serial.printf("  a session to %s is open, %lu bytes\n",
                          targetName(target), (unsigned long)imgSize);
        return;
    }

    if (rest == "abort") { endSession("ABORT", OTA_STATE_IDLE, OTA_ERR_NONE); return; }

    if (rest == "auto" || rest.startsWith("auto ")) {
        String sub = rest.length() > 4 ? rest.substring(4) : String("");
        sub.trim();
        sub.toLowerCase();
        if (sub.length()) {
            if (sub != "on" && sub != "off") {
                Serial.println("\nusage: ota auto [on|off]");
                return;
            }
            const uint8_t value = (sub == "on") ? 1 : 0;
            if (!settingsWrite(SETTING_AUTO_UPDATE, SETTING_GLOBAL, &value, 1)) {
                Serial.println("\nauto-update not changed — settings storage is unavailable");
                return;
            }
        }
        Serial.printf("\nauto-update %s (%s)\n",
                      settingsAutoUpdate() ? "on" : "off",
                      settingsStorageFailed() ? "storage unavailable" : settingsDirty() ? "save pending" : "persisted");
        return;
    }

    if (rest == "cloud" || rest.startsWith("cloud ")) {
        String sub = rest.length() > 5 ? rest.substring(5) : String("");
        sub.trim();
        sub.toLowerCase();
        if (sub.length() == 0 || sub == "status") {
            if (!faucetLinkConnected()) {
                Serial.println("\nOTA:CLOUD faucet link offline");
                return;
            }
            faucetLinkSendDirectOtaCmd(DIRECT_OTA_ACT_QUERY, DIRECT_OTA_MASK_ALL);
            DirectOtaStatePayload st{};
            if (!faucetLinkReadDirectOtaState(st)) {
                Serial.println("\nOTA:CLOUD status queried — no report from faucet yet");
                return;
            }
            Serial.printf("\nOTA:CLOUD phase=%s percent=%u%% step=%u/%u wifi=%s capable=%s update=%s",
                          faucetLinkDirectOtaPhaseName(st.phase), (unsigned)st.percent,
                          (unsigned)st.stepDone, (unsigned)st.stepTotal,
                          (st.flags & DIRECT_OTA_F_WIFI_UP) ? "up" : "down",
                          (st.flags & DIRECT_OTA_F_CAPABLE) ? "yes" : "no",
                          (st.flags & DIRECT_OTA_F_UPDATE_AVAIL) ? "available" : "none");
            if (st.availVersion[0]) Serial.printf(" avail=%s", st.availVersion);
            if (st.err != DIRECT_OTA_ERR_NONE)
                Serial.printf(" err=%s", faucetLinkDirectOtaErrName(st.err));
            Serial.println();
            return;
        }
        if (sub == "check" || sub == "install") {
            if (!faucetLinkConnected()) {
                Serial.println("\nOTA:CLOUD faucet link offline");
                return;
            }
            if (sub == "install" && otaMachineBusy()) {
                Serial.printf("\nOTA:CLOUD install refused — machine is %s\n", machineStateName());
                return;
            }
            const uint8_t act = (sub == "install") ? DIRECT_OTA_ACT_INSTALL : DIRECT_OTA_ACT_CHECK;
            if (!faucetLinkSendDirectOtaCmd(act, DIRECT_OTA_MASK_ALL)) {
                Serial.println("\nOTA:CLOUD J3 would not take the request");
                return;
            }
            Serial.printf("\nOTA:CLOUD %s requested\n", sub.c_str());
            return;
        }
        Serial.println("\nusage: ota cloud [check|install]");
        return;
    }

    char who[16] = {0};
    unsigned long size = 0, crc = 0;
    if (sscanf(rest.c_str(), "%15s %lu %lu", who, &size, &crc) != 3) {
        Serial.println("\nusage: ota <self|faucet|enclosure|art> <size> <crc32>");
        return;
    }

    OtaTarget t = OTA_TGT_NONE;
    imgKind = OTA_KIND_APP;
    if (!strcmp(who, "self"))           t = OTA_TGT_SELF;
    else if (!strcmp(who, "faucet"))    t = OTA_TGT_FAUCET;
    else if (!strcmp(who, "enclosure")) t = OTA_TGT_ENCLOSURE;
    // The enclosure's art partition rides the same session; only what the
    // receiver opens at the far end differs.
    else if (!strcmp(who, "art"))     { t = OTA_TGT_ENCLOSURE; imgKind = OTA_KIND_ART; }
    // The factory logos ride it too, and go to either display's store.
    else if (!strcmp(who, "logos"))   { t = OTA_TGT_ENCLOSURE; imgKind = OTA_KIND_LOGOS; }
    else if (!strcmp(who, "logos-faucet")) { t = OTA_TGT_FAUCET; imgKind = OTA_KIND_LOGOS; }
    else {
        Serial.println("\nusage: ota <self|faucet|enclosure|art|logos|logos-faucet> <size> <crc32>");
        return;
    }

    if (target != OTA_TGT_NONE) { Serial.println("\nOTA:FAIL a session is already open"); return; }
    if (size == 0) { Serial.println("\nOTA:FAIL size is zero"); return; }

    source = OTA_SRC_CONSOLE;
    target = t;
    imgSize = size;
    imgCrc = crc;
    chunk = (t == OTA_TGT_ENCLOSURE) ? OTA_CHUNK_J9 : OTA_CHUNK_J3;
    lastReported = 0;
    openedAtMs = millis();
    beganAtMs = millis();
    sawReceiver = false;
    bufFull = false;
    bufLen = 0;
    stallAtOffset = kStallUnstarted;
    stallSinceMs = millis();
    progressSinceMs = millis();

    Serial.printf("\nOTA:BAUD %lu\n", (unsigned long)OTA_CONSOLE_BAUD_FAST);
    delay(20);
    consoleBaud(OTA_CONSOLE_BAUD_FAST);

    if (t == OTA_TGT_SELF) {
        if (!selfRx.begin(imgSize, imgCrc, imgKind)) {
            Serial.printf("\nOTA:FAIL state=%u err=%u\n", selfRx.state, selfRx.err);
            target = OTA_TGT_NONE;
            return;
        }
        Serial.printf("\nOTA:BEGIN self size=%lu crc=%lu chunk=%u\n",
                      (unsigned long)imgSize, (unsigned long)imgCrc, chunk);
        askHost(0);
        return;
    }

    OtaBeginPayload begin{imgSize, imgCrc, chunk, imgKind};
    volunteer(t, MSG_OTA_BEGIN, &begin, sizeof(begin));
    Serial.printf("\nOTA:BEGIN %s size=%lu crc=%lu chunk=%u\n",
                  targetName(t), (unsigned long)imgSize, (unsigned long)imgCrc, chunk);
}
