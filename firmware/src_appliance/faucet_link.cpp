#include <Arduino.h>

#include "faucet_link.h"
#include "link.h"
#include "ota.h"
#include "flavor.h"
#include "identity.h"
#include "versions.h"
#include "idle.h"
#include "flavor_link_policy.h"
#include "j9_query_policy.h"
#include "lan_protocol.h"
#include "machine.h"
#include "machine_log.h"
#include "pins.h"
#include "proto_link.h"
#include "proto_msg.h"
#include "recorder.h"
#include "rtc.h"
#include "sound.h"
#include "settings.h"
#include "wifi_store.h"

namespace {

constexpr uint32_t kStateHeartbeatMs = 500;
constexpr uint32_t kCloudTelemetryDebounceMs = 1000;
constexpr uint32_t kCloudTelemetryHeartbeatMs = 30000;

ProtoLink faucet;
bool synchronized = false;
flavor_link_policy::TokenLedger handledTokens;
uint32_t lastSentRevision = 0;
uint32_t lastStatePublicationMs = 0;
uint32_t framesRx = 0;
uint32_t framesTx = 0;
uint32_t heartbeatPublications = 0;
uint32_t duplicateRequests = 0;
uint32_t invalidRequests = 0;
uint32_t lastRxMs = 0;
uint32_t connectionGeneration = 0;
bool connectionKnownUp = false;
uint32_t lastPrimeRevision = 0;
uint32_t lastPrimeStatePublicationMs = 0;
uint32_t primeStatePublications = 0;
uint32_t primeHeartbeatPublications = 0;
// A slot the faucet says is ready to carry, or 0xFF for none. Read and cleared
// by the loop, because standing the enclosure's radio up blocks.
uint8_t relayWanted = 0xFF;

// The last radio push the faucet reported, kept so a relay can wait for its own
// outcome rather than for a clock. Printing it and dropping it is what let the
// main board announce a picture the enclosure had refused.
WifiPushResultPayload pushResult{};
bool pushResultFresh = false;
// A slot the phone removed, for the loop to carry to the rest of the machine.
uint8_t eraseWanted = 0xFF;
// A faucet display that just came up renders from artwork it has not been told
// yet, so the pair is published once per connection as well as on every change.
bool artPublished = false;
// The Ratio page as the faucet's glass was last told it, and when: absolute, sent as it
// changes and again on the heartbeat, so a glass that missed a close still finds the logo.
RatioSessionStatePayload ratioSent{};
uint32_t ratioSentMs = 0;
bool ratioSentOnce = false;
// Compact alert telemetry pushed over J3 to the faucet cloud relay, plus cached
// cloud and direct-OTA status returned from the faucet.
CloudTelemetryPayload cloudTelemetrySent{};
uint32_t cloudTelemetrySentMs = 0;
bool cloudTelemetrySentOnce = false;
DirectOtaStatePayload directOtaState{};
bool haveDirectOtaState = false;
DirectOtaInfoPayload directOtaInfo{};
bool haveDirectOtaInfo = false;
CloudStatusPayload cloudStatus{};
bool haveCloudStatus = false;
FactoryResetAckPayload factoryResetAck{};
bool haveFactoryResetAck = false;
uint32_t lastRtcSyncMs = 0;
// What phones have asked, and a Prime one of them is waiting on (onBridge).
uint32_t bridgeRequests = 0;
uint32_t bridgeRefused = 0;
flavor_link_policy::TokenLedger phoneTokens;

// A phone's Prime, waiting on the enclosure's answer. One at a time: a second
// ask while one waits is told the machine is busy.
struct PrimeOpenAsk {
    bool     waiting;
    uint8_t  reqId;
    uint8_t  channel;
    uint32_t mark;
    uint32_t askedMs;
};
PrimeOpenAsk primeOpen{};

void observeConnectionEpoch() {
    const uint32_t generation = faucet.connectionGeneration();
    if (!flavor_link_policy::consumeConnectionEpoch(
            generation, connectionGeneration)) return;
    if (connectionKnownUp)
        machinePrimeSessionSourceDisconnected(MACHINE_PRIME_FAUCET);
    connectionKnownUp = faucet.isConnected();
    synchronized = false;
    artPublished = false;
    ratioSentOnce = false;
    cloudTelemetrySentOnce = false;
    directOtaState = DirectOtaStatePayload{};
    haveDirectOtaState = false;
    directOtaInfo = DirectOtaInfoPayload{};
    haveDirectOtaInfo = false;
    cloudStatus = CloudStatusPayload{};
    haveCloudStatus = false;
    handledTokens.reset();
    phoneTokens.reset();
    primeOpen.waiting = false;
}

uint8_t stateFlags() {
    return (flavorEstablished()       ? FLAVOR_STATE_F_ESTABLISHED   : 0)
         | (flavorPersisted()         ? FLAVOR_STATE_F_PERSISTED     : 0)
         | (flavorPersistenceError()  ? FLAVOR_STATE_F_PERSIST_ERROR : 0);
}

bool sendState(uint32_t token) {
    FlavorStatePayload state{flavorSelected(), stateFlags(), token};
    if (faucet.trySend(MSG_RESP_FLAVOR_STATE, &state, sizeof(state)) >= 0) {
        ++framesTx;
        lastSentRevision = flavorRevision();
        lastStatePublicationMs = millis();
        return true;
    }
    return false;
}

// The pair travels on its own message, so the six-byte flavor state keeps its
// wire layout and an older glass on either link is unaffected by it.
bool sendIdle() {
    IdlePayload idle{idleAsleep() ? (uint8_t)1 : (uint8_t)0, idleWindowMs()};
    if (faucet.trySend(MSG_RESP_IDLE, &idle, sizeof(idle)) >= 0) {
        ++framesTx;
        return true;
    }
    return false;
}

// What the faucet's glass was last told, and when. A sweep's bar moves under a hand, so a
// notice that has changed goes out without waiting for the heartbeat, and no closer to the
// one before it than kNoticeMinMs.
NoticePayload noticeSent{NOTICE_NONE, 0, 0};
uint32_t      noticeSentMs = 0;
constexpr uint32_t kNoticeMinMs = 100;

// The notice as it stands: the kind, for a sweep how far it has got, and for a move what is
// known of the tank being emptied.
NoticePayload noticeNow() {
    NoticePayload notice{machineNotice(), 0, 0};
    if (notice.kind == NOTICE_SWEEP) {
        MachineSweep sweep;
        machineSweep(sweep);
        notice.progress = sweep.percent;
        notice.flags    = sweep.flowing ? NOTICE_F_FLOWING : 0;
    } else if (notice.kind == NOTICE_SWEEP_DONE) {
        notice.progress = 100;
    } else if (notice.kind == NOTICE_MOVE) {
        MachineMove moving;
        machineMove(moving);
        notice.flags = static_cast<uint8_t>((moving.flowing ? NOTICE_F_FLOWING : 0) |
                                            (moving.belowLow ? NOTICE_F_BELOW : 0));
    }
    return notice;
}

// Why there is no soda, for the faucet's glass. Absolute and on the heartbeat, like the idle
// state above, and on its own message so a faucet built before it is unaffected.
bool sendNotice() {
    const NoticePayload notice = noticeNow();
    if (faucet.trySend(MSG_NOTICE, &notice, sizeof(notice)) >= 0) {
        ++framesTx;
        noticeSent   = notice;
        noticeSentMs = millis();
        return true;
    }
    return false;
}

bool sendArt() {
    FlavorArtPayload art{{flavorArt(0), flavorArt(1)}};
    if (faucet.trySend(MSG_RESP_FLAVOR_ART, &art, sizeof(art)) >= 0) {
        ++framesTx;
        return true;
    }
    return false;
}

bool sendRatioSession() {
    RatioSessionStatePayload state;
    flavorRatioSession(state);
    if (faucet.trySend(MSG_RESP_RATIO_SESSION, &state, sizeof(state)) < 0) return false;
    ++framesTx;
    ratioSent = state;
    ratioSentMs = millis();
    ratioSentOnce = true;
    return true;
}

void readPrimeState(PrimeSessionStatePayload &state) {
    MachinePrimeSessionState current;
    machineReadPrimeSessionState(current);
    state = PrimeSessionStatePayload{
        current.phase,
        current.channel,
        current.owner,
        current.outcome,
        current.elapsedMs,
        current.revision,
        current.sessionToken,
        current.holdToken,
    };
}

bool sendPrimeState() {
    PrimeSessionStatePayload state;
    readPrimeState(state);
    if (faucet.trySend(MSG_RESP_PRIME_SESSION, &state, sizeof(state)) >= 0) {
        ++framesTx;
        ++primeStatePublications;
        lastPrimeRevision = state.revision;
        lastPrimeStatePublicationMs = millis();
        return true;
    }
    return false;
}

// ── The phone, through the faucet ─────────────────────────────────────────
// Everything a phone may ask of the machine arrives inside MSG_BRIDGE_REQ, and
// onBridge() is the whole list of it. Each answer is the frame the same request
// gets on J9, carried back inside MSG_BRIDGE_RESP under the request's id.
bool sendBridge(uint8_t reqId, uint8_t type, const void *data, uint16_t len) {
    uint8_t frame[sizeof(BridgeHeader) + sizeof(StatusPayload)];   // also fits stamped settings
    if (len > sizeof(frame) - sizeof(BridgeHeader)) return false;
    frame[0] = reqId;
    frame[1] = type;
    if (len) memcpy(frame + sizeof(BridgeHeader), data, len);
    if (faucet.trySend(MSG_BRIDGE_RESP, frame, (uint16_t)(sizeof(BridgeHeader) + len)) < 0)
        return false;
    ++framesTx;
    return true;
}

void answerPrimeOpen(uint8_t result) {
    PrimeOpenPayload answer{primeOpen.channel, result};
    sendBridge(primeOpen.reqId, MSG_RESP_PRIME_OPEN, &answer, sizeof(answer));
    primeOpen.waiting = false;
}

void onBridge(const uint8_t *payload, uint16_t plen) {
    if (plen < sizeof(BridgeHeader)) {
        ++invalidRequests;
        return;
    }
    ++bridgeRequests;
    const uint8_t reqId = payload[0];
    const uint8_t type = payload[1];
    const uint8_t *body = payload + sizeof(BridgeHeader);
    const uint16_t blen = plen - sizeof(BridgeHeader);

    if (type == MSG_SETTING_GET || type == MSG_SETTING_SET_IF) {
        uint8_t answer[SETTING_STATE_HEADER_SIZE + SETTING_VALUE_MAX];
        const uint16_t len = settingsAnswer(type, body, blen, answer, sizeof(answer));
        sendBridge(reqId, MSG_SETTING_STATE, answer, len);
        return;
    }

    if (type == MSG_STATUS_REQ) {
        StatusPayload s;
        linkFillStatus(s);
        sendBridge(reqId, MSG_RESP_STATUS, &s, sizeof(s));
        return;
    }

    if (type == MSG_PROTECTION_REQ) {
        ProtectionPayload p;
        linkFillProtection(p);
        sendBridge(reqId, MSG_RESP_PROTECTION, &p, sizeof(p));
        return;
    }

    if (type == MSG_LEAK_CLEAR && blen >= sizeof(LeakClearPayload)) {
        LeakClearPayload req;
        memcpy(&req, body, sizeof(req));
        if (req.action == LEAK_ACT_CLEAR_SUMP) {
            Serial.printf("\n[J3] phone MSG_LEAK_CLEAR sump — %s\n",
                          machineLeakClear(false) ? "cleared" : "refused (not dry or not latched)");
        } else if (req.action == LEAK_ACT_SILENCE) {
            Serial.printf("\n[J3] phone MSG_LEAK_CLEAR silence — %s\n",
                          machineLeakSilence() ? "alarm silenced" : "no sump leak latched");
        } else if (req.action == LEAK_ACT_CLEAR_REFILL) {
            Serial.printf("\n[J3] phone MSG_LEAK_CLEAR refill — %s\n",
                          machineRefillLeakClear() ? "cleared" : "no refill leak lockout");
        } else {
            ++bridgeRefused;
            sendBridge(reqId, BRIDGE_ERR_REFUSED, nullptr, 0);
            return;
        }
        ProtectionPayload p;
        linkFillProtection(p);
        sendBridge(reqId, MSG_RESP_PROTECTION, &p, sizeof(p));
        return;
    }

    if (type == MSG_FLAVOR_QUERY) {
        FlavorStatePayload state{flavorSelected(), stateFlags(), 0};
        sendBridge(reqId, MSG_RESP_FLAVOR_STATE, &state, sizeof(state));
        return;
    }

    // The record, an entry at a time: the one asked for by number, or the newest.
    if (type == MSG_LOG_READ && blen == sizeof(LogReadPayload)) {
        static_assert(LOG_ENTRY_BYTES == machine_log::kEntryBytes,
                      "the wire carries a record entry as the ring keeps it");
        LogReadPayload ask;
        memcpy(&ask, body, sizeof(ask));
        LogEntryPayload answer = {};
        answer.nextSeq = recorderNextSeq();
        machine_log::Entry entry;
        if (recorderFind(ask.seq ? ask.seq : answer.nextSeq - 1, entry)) {
            answer.seq = entry.seq;
            machine_log::encode(entry, answer.entry);
        }
        sendBridge(reqId, MSG_RESP_LOG, &answer, sizeof(answer));
        return;
    }

    // Absolute and tokenized, like a tap on either glass: a retry selects
    // once. The heartbeat carries the result to the faucet's own logo.
    if (type == MSG_FLAVOR_SELECT && blen >= sizeof(FlavorRequestPayload)) {
        FlavorRequestPayload request;
        memcpy(&request, body, sizeof(request));
        if (request.flavor > PUMP_CHANNEL_B || request.token == 0) {
            ++bridgeRefused;
            sendBridge(reqId, BRIDGE_ERR_REFUSED, nullptr, 0);
            return;
        }
        if (!phoneTokens.duplicateOrRemember(request.token)) {
            flavorSelect(request.flavor);
            if ((request.flags & FLAVOR_REQ_F_AUDIBLE) != 0) soundPlay(SND_TICK);
            Serial.printf("\n[J3] phone selected flavor %u%s\n", flavorSelected() + 1,
                          flavorPersisted() ? "" : " — persistence pending");
        }
        FlavorStatePayload state{flavorSelected(), stateFlags(), request.token};
        sendBridge(reqId, MSG_RESP_FLAVOR_STATE, &state, sizeof(state));
        return;
    }

    if (type == MSG_RATIO_QUERY) {
        RatioPayload r{{flavorRatio(0), flavorRatio(1)}};
        sendBridge(reqId, MSG_RESP_RATIO, &r, sizeof(r));
        return;
    }

    // One channel, merged here with what the main board holds for the other.
    // An out-of-range value changes nothing, and the pair that answers says so.
    if (type == MSG_RATIO_SET_ONE && blen >= sizeof(RatioOnePayload)) {
        RatioOnePayload request;
        memcpy(&request, body, sizeof(request));
        if (request.channel > PUMP_CHANNEL_B) {
            ++bridgeRefused;
            sendBridge(reqId, BRIDGE_ERR_REFUSED, nullptr, 0);
            return;
        }
        if (settingsWrite(SETTING_RATIO, request.channel, &request.ratio, 1))
            Serial.printf("\n[J3] phone ratio 1:%u / 1:%u\n", flavorRatio(0), flavorRatio(1));
        else
            Serial.printf("\n[J3] phone ratio 1:%u for flavor %u refused — out of %u..%u\n",
                          request.ratio, request.channel + 1, FLAVOR_RATIO_MIN, FLAVOR_RATIO_MAX);
        RatioPayload r{{flavorRatio(0), flavorRatio(1)}};
        sendBridge(reqId, MSG_RESP_RATIO, &r, sizeof(r));
        return;
    }

    // The fill and the clean cycle, answered with the state the request
    // produced. The machine's own checks decide: it refuses while anything else
    // runs, with the expanders unverified, and under the gas alarm. Every phone,
    // and the enclosure, hears the change through link.cpp's announcement.
    if ((type == MSG_FILL_START && blen >= sizeof(ChannelPayload)) ||
        type == MSG_FILL_STOP || type == MSG_FILL_QUERY) {
        if (type == MSG_FILL_START) {
            Serial.printf("\n[J3] phone MSG_FILL_START ch=%u\n", body[0]);
            machineFillBegin(body[0]);
        } else if (type == MSG_FILL_STOP) {
            Serial.println("\n[J3] phone MSG_FILL_STOP");
            machineFillStop();
        }
        FillStatePayload p;
        linkReadFillState(p);
        sendBridge(reqId, MSG_RESP_FILL, &p, sizeof(p));
        return;
    }
    if ((type == MSG_CLEAN_START && blen >= sizeof(ChannelPayload)) ||
        type == MSG_CLEAN_STOP || type == MSG_CLEAN_QUERY) {
        if (type == MSG_CLEAN_START) {
            Serial.printf("\n[J3] phone MSG_CLEAN_START ch=%u\n", body[0]);
            machineCleanBegin(body[0]);
        } else if (type == MSG_CLEAN_STOP) {
            Serial.println("\n[J3] phone MSG_CLEAN_STOP");
            machineCleanStop();
        }
        CleanStatePayload p;
        linkReadCleanState(p);
        sendBridge(reqId, MSG_RESP_CLEAN, &p, sizeof(p));
        return;
    }

    if (type == MSG_SOUND_CFG_GET) {
        SoundCfgPayload c;
        linkFillSoundCfg(c);
        sendBridge(reqId, MSG_RESP_SOUND_CFG, &c, sizeof(c));
        return;
    }
    if (type == MSG_SOUND_CFG_SET && blen >= sizeof(SoundCfgPayload)) {
        SoundCfgPayload req;
        memcpy(&req, body, sizeof(req));
        sound_policy::Settings next;
        next.volume = req.volume; next.quietOn = req.quietOn != 0;
        next.quietStart = req.quietStart; next.quietEnd = req.quietEnd;
        next.quietVolume = req.quietVolume;
        soundSetSettings(next);
        Serial.printf("\n[J3] phone sound cfg: volume %u, quiet %s %02u:00-%02u:00 at %u\n",
                      req.volume, req.quietOn ? "on" : "off",
                      req.quietStart, req.quietEnd, req.quietVolume);
        SoundCfgPayload c;
        linkFillSoundCfg(c);
        sendBridge(reqId, MSG_RESP_SOUND_CFG, &c, sizeof(c));
        return;
    }

    // Prime is the enclosure's session and a finger's hold. A phone reads it,
    // opens its page, and may end it.
    if (type == MSG_PRIME_SESSION_QUERY) {
        PrimeSessionStatePayload state;
        readPrimeState(state);
        sendBridge(reqId, MSG_RESP_PRIME_SESSION, &state, sizeof(state));
        return;
    }
    if (type == MSG_PRIME_SESSION_SET && blen >= sizeof(PrimeSessionRequestPayload)) {
        PrimeSessionRequestPayload request;
        memcpy(&request, body, sizeof(request));
        if (request.action != PRIME_SESSION_CANCEL || request.channel > PUMP_CHANNEL_B ||
            request.sessionToken == 0) {
            ++bridgeRefused;
            sendBridge(reqId, BRIDGE_ERR_REFUSED, nullptr, 0);
            return;
        }
        MachinePrimeSessionState before;
        machineReadPrimeSessionState(before);
        const bool accepted = machinePrimeSessionCancel(request.sessionToken);
        MachinePrimeSessionState after;
        machineReadPrimeSessionState(after);
        if (accepted && before.phase != PRIME_SESSION_OFF &&
            after.revision != before.revision) soundPlay(SND_TICK);
        PrimeSessionStatePayload state;
        readPrimeState(state);
        sendBridge(reqId, MSG_RESP_PRIME_SESSION, &state, sizeof(state));
        return;
    }
    if (type == MSG_PRIME_OPEN && blen >= sizeof(ChannelPayload)) {
        if (body[0] > PUMP_CHANNEL_B) {
            ++bridgeRefused;
            sendBridge(reqId, BRIDGE_ERR_REFUSED, nullptr, 0);
            return;
        }
        if (primeOpen.waiting) {
            sendBridge(reqId, BRIDGE_ERR_BUSY, nullptr, 0);
            return;
        }
        Serial.printf("\n[J3] phone opens Prime for flavor %u\n", body[0] + 1);
        primeOpen = PrimeOpenAsk{true, reqId, body[0],
                                 linkUiShowAsk(UI_RAIL_PRIME, body[0], 0), millis()};
        return;
    }

    if (type == MSG_FACTORY_RESET && blen >= sizeof(FactoryResetPayload)) {
        FactoryResetPayload req;
        memcpy(&req, body, sizeof(req));
        if (req.magic != FACTORY_RESET_MAGIC) {
            ++bridgeRefused;
            sendBridge(reqId, BRIDGE_ERR_REFUSED, nullptr, 0);
            return;
        }
        if (!factoryResetRequest("phone")) {
            sendBridge(reqId, MSG_ERR_BUSY, nullptr, 0);
        } else {
            FactoryResetAckPayload ack{0, 1};
            sendBridge(reqId, MSG_FACTORY_RESET_ACK, &ack, sizeof(ack));
        }
        return;
    }

    ++bridgeRefused;
    sendBridge(reqId, BRIDGE_ERR_REFUSED, nullptr, 0);
}

void onMessage(ProtoLink *link, const uint8_t *frame, uint16_t len) {
    (void)link;
    // TinyProto reports CONNECTED before dispatching the first application
    // frame from that same RX buffer. Observe the epoch here so a valid SYNC
    // handled below cannot be erased by post-service epoch cleanup.
    observeConnectionEpoch();
    ++framesRx;
    lastRxMs = millis();

    const uint8_t type = msgType(frame);
    const uint8_t *payload = msgPayload(frame);
    const uint16_t plen = msgPayloadLen(len);

    if ((type == MSG_FLAVOR_SYNC || type == MSG_FLAVOR_SELECT) &&
        plen >= sizeof(FlavorRequestPayload)) {
        FlavorRequestPayload request;
        memcpy(&request, payload, sizeof(request));
        if (request.flavor > PUMP_CHANNEL_B || request.token == 0) {
            ++invalidRequests;
            if (faucet.trySendResponse(MSG_ERR_SLOT_INVALID, request.flavor) >= 0) ++framesTx;
            return;
        }

        synchronized = true;
        idleTouched();
        const bool duplicate = handledTokens.duplicateOrRemember(request.token);
        if (duplicate) {
            ++duplicateRequests;
            sendState(request.token);
            return;
        }

        if (type == MSG_FLAVOR_SYNC) {
            flavorSynchronize(request.flavor);
        } else {
            flavorSelect(request.flavor);
            if ((request.flags & FLAVOR_REQ_F_AUDIBLE) != 0) soundPlay(SND_TICK);
            Serial.printf("\n[J3] faucet selected flavor %u%s\n",
                          flavorSelected() + 1,
                          flavorPersisted() ? "" : " — persistence pending");
        }
        sendState(request.token);
        return;
    }

    if (type == MSG_BRIDGE_REQ) { onBridge(payload, plen); return; }

    if (type == MSG_OTA_REQ)  { otaOnRequest(OTA_TGT_FAUCET, payload, plen); return; }
    if (type == MSG_RESP_OTA) { otaOnState(OTA_TGT_FAUCET, payload, plen);   return; }

    // The faucet holds the radio, so it is also where an image arrives from.
    if (type == MSG_OTA_SRC_BEGIN) { otaOnSrcBegin(payload, plen); return; }
    if (type == MSG_OTA_SRC_DATA)  { otaOnSrcData(payload, plen);  return; }
    if (type == MSG_OTA_ABORT)     { otaOnSrcAbort();              return; }

    if (type == MSG_RTC_SET) {
        if (plen < sizeof(RtcSetPayload)) { ++invalidRequests; return; }
        RtcSetPayload p;
        memcpy(&p, payload, sizeof(p));
        if (p.year < 2024 || p.year > 2099 || p.month < 1 || p.month > 12 ||
            p.day < 1 || p.day > 31 || p.hour > 23 || p.minute > 59 || p.second > 59) {
            ++invalidRequests;
            return;
        }
        if (!rtcPresent()) return;
        const uint32_t incoming = machine_log::clockFromCivil(
            p.year, p.month, p.day, p.hour, p.minute, p.second);
        if (incoming == 0) return;
        const bool valid = rtcValid();
        const uint32_t current = valid ? rtcClock() : 0;
        const uint32_t diff = current == 0
                                  ? UINT32_MAX
                                  : (incoming >= current ? incoming - current : current - incoming);
        if (!valid || current == 0 || diff > 60u) {
            if (rtcSet(p.year, p.month, p.day, p.hour, p.minute, p.second)) {
                machineTubeSyncClock(incoming);
                const uint32_t nowMs = millis();
                lastRtcSyncMs = nowMs ? nowMs : 1;
                Serial.printf("\nrtc: synced from cloud %04u-%02u-%02u %02u:%02u:%02u\n",
                              (unsigned)p.year, (unsigned)p.month, (unsigned)p.day,
                              (unsigned)p.hour, (unsigned)p.minute, (unsigned)p.second);
            }
        }
        return;
    }

    if (type == MSG_DIRECT_OTA_STATE) {
        if (plen < sizeof(DirectOtaStatePayload)) { ++invalidRequests; return; }
        memcpy(&directOtaState, payload, sizeof(directOtaState));
        directOtaState.availVersion[sizeof(directOtaState.availVersion) - 1] = '\0';
        haveDirectOtaState = true;
        return;
    }

    if (type == MSG_DIRECT_OTA_INFO) {
        if (plen < sizeof(DirectOtaInfoPayload)) { ++invalidRequests; return; }
        DirectOtaInfoPayload info{};
        memcpy(&info, payload, sizeof(info));
        info.summary[sizeof(info.summary) - 1] = '\0';
        const bool changed = !haveDirectOtaInfo ||
                             memcmp(&info, &directOtaInfo, sizeof(info)) != 0;
        directOtaInfo = info;
        haveDirectOtaInfo = true;
        if (changed) {
            linkRelay(MSG_DIRECT_OTA_INFO, &directOtaInfo, sizeof(directOtaInfo));
        }
        return;
    }

    if (type == MSG_CLOUD_STATUS) {
        if (plen < sizeof(CloudStatusPayload)) { ++invalidRequests; return; }
        memcpy(&cloudStatus, payload, sizeof(cloudStatus));
        haveCloudStatus = true;
        return;
    }

    if (type == MSG_RESP_CLOUD_ID) {
        if (plen < sizeof(CloudIdRespPayload)) { ++invalidRequests; return; }
        CloudIdRespPayload resp{};
        memcpy(&resp, payload, sizeof(resp));
        if (resp.flags & CLOUD_ID_F_CERT_REJECTED) {
            Serial.println("\n[cloud] cert err invalid signature");
            return;
        }
        if ((resp.flags & CLOUD_ID_F_KEY_READY) == 0) {
            Serial.println("\n[cloud] id err key not ready");
            return;
        }
        char pubHex[65];
        lan_policy::formatHexLower(resp.devPub, sizeof(resp.devPub), pubHex);
        Serial.printf("\n[cloud] id dev_pub=%s provisioned=%s\n",
                      pubHex,
                      (resp.flags & CLOUD_ID_F_CERT_VALID) ? "yes" : "no");
        return;
    }

    // A trust ask showing or closing on the faucet, what forgetting found, and
    // paged trusted-phone list replies: each goes on to the enclosure.
    if (type == MSG_TRUST_SHOW || type == MSG_TRUST_CLOSE || type == MSG_RESP_TRUST_FORGET) {
        linkRelay(type, payload, (uint8_t)(plen < LINK_ANNOUNCE_MAX ? plen : LINK_ANNOUNCE_MAX));
        return;
    }

    if (type == MSG_RESP_TRUST_LIST) {
        if (plen < sizeof(TrustListRespPayload)) { ++invalidRequests; return; }
        linkRelay(MSG_RESP_TRUST_LIST, payload, sizeof(TrustListRespPayload));
        return;
    }

    if (type == MSG_FACTORY_RESET) {
        if (plen < sizeof(FactoryResetPayload)) { ++invalidRequests; return; }
        FactoryResetPayload req;
        memcpy(&req, payload, sizeof(req));
        if (req.magic != FACTORY_RESET_MAGIC) { ++invalidRequests; return; }
        if (!factoryResetRequest("faucet")) {
            if (faucet.trySendResponse(MSG_ERR_BUSY, 0) >= 0) ++framesTx;
        }
        return;
    }

    if (type == MSG_FACTORY_RESET_ACK) {
        if (plen < sizeof(FactoryResetAckPayload)) { ++invalidRequests; return; }
        memcpy(&factoryResetAck, payload, sizeof(factoryResetAck));
        haveFactoryResetAck = true;
        return;
    }

    // The faucet has no console in the appliance. This is the one it borrows.
    if (type == MSG_TEXT) {
        char text[96];
        uint16_t n = plen < sizeof(text) - 1 ? plen : (uint16_t)(sizeof(text) - 1);
        memcpy(text, payload, n);
        text[n] = '\0';
        Serial.printf("\n[J3] text: %s\n", text);
        return;
    }

    // A picture the phone removed. The faucet has already dropped its own copy;
    // the enclosure holds another and cannot be told directly, and a channel
    // may still be wearing a face that no longer exists. Both are the machine's
    // to settle, and neither can be done from inside this frame — one drives J9.
    if (type == MSG_IMAGE_ERASE && plen >= sizeof(ImageSlotPayload)) {
        ImageSlotPayload req;
        memcpy(&req, payload, sizeof(req));
        if (req.slot < FLAVOR_ART_CUSTOM) eraseWanted = req.slot;
        return;
    }

    // A picture landed on the faucet. The hop that follows blocks for seconds,
    // so it is noted here and run from the loop rather than from inside the
    // frame that asked for it.
    if (type == MSG_IMAGE_RELAY_REQ && plen >= sizeof(ImageSlotPayload)) {
        ImageSlotPayload req;
        memcpy(&req, payload, sizeof(req));
        if (req.slot < FLAVOR_ART_CUSTOM) relayWanted = req.slot;
        return;
    }

    if (type == MSG_RESP_IMAGES && plen >= sizeof(ImagesPayload)) {
        ImagesPayload im;
        memcpy(&im, payload, sizeof(im));
        imagesReport(im);
        return;
    }

    if (type == MSG_RESP_BENCH && plen >= sizeof(BenchResultPayload)) {
        BenchResultPayload r;
        memcpy(&r, payload, sizeof(r));
        const float secs = r.ms / 1000.0f;
        Serial.printf("\nJ3:BENCH %lu bytes in %lu ms — %.1f KB/s (%.0f%% of the %ld baud wire)\n",
                      (unsigned long)r.bytes, (unsigned long)r.ms,
                      secs > 0 ? (r.bytes / 1024.0f) / secs : 0.0f,
                      secs > 0 ? 100.0f * (r.bytes / secs) / (FAUCET_BAUD / 10.0f) : 0.0f,
                      FAUCET_BAUD);
        return;
    }

    // The bench run the console started, finished. Reported where it lands
    // rather than polled for: the run is seconds long and nothing waits on it.
    if (type == MSG_RESP_WIFI_PUSH && plen >= sizeof(WifiPushResultPayload)) {
        WifiPushResultPayload r;
        memcpy(&r, payload, sizeof(r));
        pushResult = r;
        pushResultFresh = true;
        if (!r.ok) {
            Serial.printf("\nWIFI:FAIL — %s\n", faucetLinkPushError(r.err));
            return;
        }
        const float kb = r.bytes / 1024.0f;
        const float secs = r.xferMs / 1000.0f;
        Serial.printf("\nWIFI:OK  %lu bytes in %lu ms — %.0f KB/s (%.1f Mbit/s)\n",
                      (unsigned long)r.bytes, (unsigned long)r.xferMs,
                      secs > 0 ? kb / secs : 0.0f,
                      secs > 0 ? (r.bytes * 8.0f / secs) / 1000000.0f : 0.0f);
        Serial.printf("     join %lu ms, socket %lu ms, RSSI %d dBm on channel %u\n",
                      (unsigned long)r.joinMs, (unsigned long)r.connectMs, r.rssi, r.channel);
        return;
    }

    if (type == MSG_RESP_WIFI_STATUS && plen >= sizeof(WifiStatusPayload)) {
        WifiStatusPayload st;
        memcpy(&st, payload, sizeof(st));
        st.ssid[WIFI_SSID_MAX] = '\0';
        wifiStoreOnRadioStatus(st);
        return;
    }

    if (type == MSG_RESP_WIFI_SCAN_ITEM && plen >= sizeof(WifiScanItemPayload)) {
        WifiScanItemPayload item;
        memcpy(&item, payload, sizeof(item));
        item.ssid[WIFI_SSID_MAX] = '\0';
        wifiStoreOnScanItem(item);
        return;
    }

    if (type == MSG_RESP_BLE_STATUS && plen >= sizeof(BleStatusPayload)) {
        BleStatusPayload st;
        memcpy(&st, payload, sizeof(st));
        Serial.printf("\nBLE  %s%s%s as '%s'\n     session target=%u owed=%u dropped=%lu\n",
                      (st.flags & BLE_ST_UP) ? "up" : "DOWN",
                      (st.flags & BLE_ST_CONNECTED) ? ", a phone is connected" : ", advertising",
                      (st.flags & BLE_ST_IDENTITY) ? "" : ", identity unanswered",
                      st.advertised, st.target, st.owed, (unsigned long)st.dropped);
        return;
    }

    // A display built before `buildEpoch` sends the core alone; its bytes are
    // taken and the epoch stands at zero, which reads as "did not say".
    if (type == MSG_RESP_VERSION && plen >= VERSION_CORE_BYTES) {
        VersionPayload v{};
        memcpy(&v, payload, plen < sizeof(v) ? plen : sizeof(v));
        v.version[FW_VERSION_MAX] = 0;
        versionsOnReport(OTA_TGT_FAUCET, v.version, v.artCrc32, v.buildEpoch);
        return;
    }
    if (type == MSG_VERSIONS_QUERY) {
        VersionsPayload all;
        versionsFill(all);
        faucet.trySend(MSG_RESP_VERSIONS, &all, sizeof(all));
        return;
    }

    if (type == MSG_IDENTITY_QUERY) {
        IdentityPayload id;
        machineIdentity(id);
        faucet.trySend(MSG_RESP_IDENTITY, &id, sizeof(id));
        return;
    }

    if (type == MSG_IDENTITY_SET) {
        // The phone's name for this machine, through the faucet's radio. Read
        // to its NUL and no further than a name may be; answered as the query
        // is, so the faucet re-advertises and tells the phone.
        char name[MACHINE_NAME_MAX + 1] = {0};
        memcpy(name, payload, plen < MACHINE_NAME_MAX ? plen : MACHINE_NAME_MAX);
        if (machineSetName(name)) identityReport();
        else Serial.println("\nIDENTITY:FAIL");
        IdentityPayload id;
        machineIdentity(id);
        faucet.trySend(MSG_RESP_IDENTITY, &id, sizeof(id));
        return;
    }

    if (type == MSG_TOUCH) {
        idleTouched();
        return;
    }

    if (type == MSG_IDLE_QUERY) {
        sendIdle();
        return;
    }

    if (type == MSG_FLAVOR_ART_QUERY) {
        sendArt();
        return;
    }

    if (type == MSG_FLAVOR_ART_SET_ONE && plen == sizeof(FlavorArtOnePayload)) {
        FlavorArtOnePayload request;
        memcpy(&request, payload, sizeof(request));
        if (!settingsWrite(SETTING_ART, request.channel, &request.art, 1)) {
            ++invalidRequests;
            if (faucet.trySendResponse(MSG_ERR_SLOT_INVALID, request.art) >= 0) ++framesTx;
            return;
        }
        idleTouched();
        sendArt();
        return;
    }

    // A step on the faucet's Ratio screen. That glass has no sounder, so its press ticks here.
    if (type == MSG_RATIO_SET_ONE && plen == sizeof(RatioOnePayload)) {
        RatioOnePayload request;
        memcpy(&request, payload, sizeof(request));
        soundPlay(SND_TICK);
        settingsWrite(SETTING_RATIO, request.channel, &request.ratio, 1);
        RatioPayload r{{flavorRatio(0), flavorRatio(1)}};
        if (faucet.trySend(MSG_RESP_RATIO, &r, sizeof(r)) >= 0) ++framesTx;
        idleTouched();
        return;
    }

    if (type == MSG_FLAVOR_ART_SET && plen >= sizeof(FlavorArtPayload)) {
        FlavorArtPayload request;
        memcpy(&request, payload, sizeof(request));
        if (!flavorArtSet(request.art[0], request.art[1])) {
            ++invalidRequests;
            if (faucet.trySendResponse(MSG_ERR_SLOT_INVALID, request.art[0]) >= 0) ++framesTx;
            return;
        }
        // Changing a face is a user action on the front's link. It is the same
        // action arriving on this one, and it changes what both glasses draw —
        // so it keeps them awake to be seen.
        idleTouched();
        sendArt();
        return;
    }

    if (type == MSG_PRIME_SESSION_QUERY &&
        plen >= sizeof(PrimeSessionQueryPayload)) {
        // J3 may ask for an immediate absolute snapshot, but only the enclosure
        // token on J9 can lease the prime-ready screen.
        sendPrimeState();
        return;
    }

    if (type == MSG_PRIME_SESSION_HOLD_START) idleTouched();

    if ((type == MSG_PRIME_SESSION_HOLD_START ||
         type == MSG_PRIME_SESSION_HOLD_TICK ||
         type == MSG_PRIME_SESSION_HOLD_STOP) &&
        plen >= sizeof(PrimeHoldPayload)) {
        PrimeHoldPayload request;
        memcpy(&request, payload, sizeof(request));
        if (request.channel > PUMP_CHANNEL_B || request.sessionToken == 0 ||
            request.holdToken == 0) {
            ++invalidRequests;
            if (faucet.trySendResponse(MSG_ERR_SLOT_INVALID, request.channel) >= 0) ++framesTx;
            return;
        }

        if (type == MSG_PRIME_SESSION_HOLD_START) {
            machinePrimeSessionHoldBegin(MACHINE_PRIME_FAUCET,
                                         request.channel,
                                         request.sessionToken,
                                         request.holdToken);
        } else if (type == MSG_PRIME_SESSION_HOLD_TICK) {
            machinePrimeSessionHoldTick(MACHINE_PRIME_FAUCET,
                                        request.channel,
                                        request.sessionToken,
                                        request.holdToken);
        } else {
            machinePrimeSessionHoldEnd(MACHINE_PRIME_FAUCET,
                                       request.channel,
                                       request.sessionToken,
                                       request.holdToken);
        }
        sendPrimeState();
        return;
    }

    ++invalidRequests;
    if (faucet.trySendResponse(MSG_ERR_UNSUPPORTED, type) >= 0) ++framesTx;
}

}  // namespace

void faucetLinkBegin() {
    Serial2.setRxBufferSize(8192);
    Serial2.begin(FAUCET_BAUD, SERIAL_8N1, PIN_FAUCET_RX, PIN_FAUCET_TX);
    faucet.onMessage = onMessage;
    faucet.begin(Serial2, "J3 faucet");
    connectionGeneration = faucet.connectionGeneration();
    connectionKnownUp = faucet.isConnected();
    lastSentRevision = flavorRevision();
    // Make established persisted truth eligible as soon as the transport
    // connects. A factory-blank main board remains protected by the
    // mainBoardEstablished gate until it adopts the faucet cache.
    lastStatePublicationMs = millis() - kStateHeartbeatMs;
    MachinePrimeSessionState prime;
    machineReadPrimeSessionState(prime);
    lastPrimeRevision = prime.revision;
    lastPrimeStatePublicationMs = millis() - kStateHeartbeatMs;
}

void faucetLinkService() {
    faucet.service();

    // Covers a generation change that carried no application frame. If the
    // first frame arrived in the same service call, onMessage() already
    // observed the epoch before establishing synchronization.
    observeConnectionEpoch();
    const bool connected = faucet.isConnected();
    if (!connected) return;

    if (primeOpen.waiting) {
        bool shown = false;
        if (linkUiShowAnswered(primeOpen.mark, shown))
            answerPrimeOpen(shown ? PRIME_OPEN_SHOWN : PRIME_OPEN_REFUSED);
        else if (millis() - primeOpen.askedMs >= j9_query_policy::kEnclosureReplyWaitMs)
            answerPrimeOpen(PRIME_OPEN_NO_ANSWER);
    }

    // Publish a revision immediately, then periodically repeat the complete
    // absolute state. trySend() only proves that TinyProto accepted a frame
    // into its local TX window; it does not prove that the sleeping faucet
    // applied it. The heartbeat closes that application-level gap and keeps
    // both UART directions exercised through TinyProto acknowledgements.
    // Same-state publications do not wake the faucet or reset its idle timer.
    const uint32_t now = millis();
    MachinePrimeSessionState prime;
    machineReadPrimeSessionState(prime);
    const bool primeRevisionPending = prime.revision != lastPrimeRevision;
    if (primeRevisionPending ||
        static_cast<uint32_t>(now - lastPrimeStatePublicationMs) >=
            kStateHeartbeatMs) {
        if (sendPrimeState() && !primeRevisionPending)
            ++primeHeartbeatPublications;
    }

    // Let TinyProto advance its one-frame window before the independent flavor
    // replica gets its turn. A RUNNING/OFF transition therefore is never held
    // behind a routine flavor heartbeat.
    faucet.service();

    // The Ratio page as it changes — opened, closed, a lapsed lease, a step from either
    // glass — and on the heartbeat.
    {
        RatioSessionStatePayload ratio;
        flavorRatioSession(ratio);
        if (!ratioSentOnce || memcmp(&ratio, &ratioSent, sizeof(ratio)) != 0 ||
            static_cast<uint32_t>(now - ratioSentMs) >= kStateHeartbeatMs) {
            if (sendRatioSession()) faucet.service();
        }
    }

    // A notice that has changed since the glass was last told.
    {
        const NoticePayload notice = noticeNow();
        if (memcmp(&notice, &noticeSent, sizeof(notice)) != 0 &&
            static_cast<uint32_t>(now - noticeSentMs) >= kNoticeMinMs) {
            sendNotice();
            faucet.service();
        }
    }

    // Compact alert telemetry for the faucet's cloud relay: immediate on a new
    // gas trip or no-water notice, 1 s debounced on any other change, and a
    // 30 s heartbeat while J3 is connected.
    {
        CloudTelemetryPayload telemetry;
        linkFillCloudTelemetry(telemetry);
        const bool changed = !cloudTelemetrySentOnce ||
                             memcmp(&telemetry, &cloudTelemetrySent, sizeof(telemetry)) != 0;
        const uint32_t elapsed = static_cast<uint32_t>(now - cloudTelemetrySentMs);
        const bool urgentGas = (telemetry.statusFlags & STATUS_F_GAS_TRIP) != 0 &&
                               (!cloudTelemetrySentOnce ||
                                (cloudTelemetrySent.statusFlags & STATUS_F_GAS_TRIP) == 0);
        const bool urgentNoWater = (telemetry.notice == NOTICE_NO_WATER) &&
                                   (!cloudTelemetrySentOnce ||
                                    cloudTelemetrySent.notice != NOTICE_NO_WATER);
        const bool nowLeak = telemetry.notice == NOTICE_LEAK ||
                             telemetry.notice == NOTICE_REFILL_LEAK ||
                             (telemetry.rtcFlags & CLOUD_TEL_F_LEAK_FAULT) != 0;
        const bool prevLeak = cloudTelemetrySentOnce &&
                              (cloudTelemetrySent.notice == NOTICE_LEAK ||
                               cloudTelemetrySent.notice == NOTICE_REFILL_LEAK ||
                               (cloudTelemetrySent.rtcFlags & CLOUD_TEL_F_LEAK_FAULT) != 0);
        const bool urgentLeak = nowLeak && !prevLeak;
        const bool due = !cloudTelemetrySentOnce ||
                         urgentGas || urgentNoWater || urgentLeak ||
                         (changed && elapsed >= kCloudTelemetryDebounceMs) ||
                         elapsed >= kCloudTelemetryHeartbeatMs;
        if (due && faucetLinkSendCloudTelemetry(telemetry)) faucet.service();
    }

    const bool revisionPending = flavorRevision() != lastSentRevision;
    if (flavor_link_policy::mainBoardStatePublicationDue(
            connected, flavorEstablished(), revisionPending,
            now, lastStatePublicationMs, kStateHeartbeatMs)) {
        if (sendState(0) && !revisionPending) ++heartbeatPublications;
        // A revision moves for a selection or for the artwork; the faucet renders
        // from both, so a bump publishes both rather than guessing which moved.
        if (revisionPending || !artPublished) {
            if (sendArt()) artPublished = true;
        }
        // Absolute, on the heartbeat, like the state above it. Published once it
        // would be a cache with no way back: a transition frame that TinyProto
        // accepted but the faucet never applied leaves that glass answering to a
        // presence the machine stopped believing in, and nothing would say so
        // again until the next transition — which is one touch away from never.
        sendIdle();
        sendNotice();
    }

    faucet.service();
}

void faucetLinkPublish(uint8_t type, const void *data, uint16_t len) {
    faucetLinkTryPublish(type, data, len);
}

bool faucetLinkTryPublish(uint8_t type, const void *data, uint16_t len) {
    return faucet.isConnected() && sendBridge(0, type, data, len);
}

// Sent here for the latency, repeated on the heartbeat for the certainty.
void faucetLinkPublishIdle() {
    sendIdle();
}

void faucetLinkReadStatus(FaucetLinkStatus &status) {
    status.connected = faucet.isConnected();
    status.synchronized = synchronized;
    status.framesRx = framesRx;
    status.framesTx = framesTx;
    status.heartbeatPublications = heartbeatPublications;
    status.duplicateRequests = duplicateRequests;
    status.invalidRequests = invalidRequests;
    status.lastRxAgoMs = lastRxMs ? millis() - lastRxMs : 0;
    status.primeStatePublications = primeStatePublications;
    status.primeHeartbeatPublications = primeHeartbeatPublications;
}

bool faucetLinkSendOta(uint8_t type, const void *data, uint16_t len) {
    return faucet.trySend(type, data, len) >= 0;
}

bool faucetLinkRelay(uint8_t type, const void *data, uint16_t len) {
    return faucet.trySend(type, data, len) >= 0;
}

// What the loop takes off this link and runs where blocking is allowed.
uint8_t faucetLinkTakeEraseRequest() {
    const uint8_t slot = eraseWanted;
    eraseWanted = 0xFF;
    return slot;
}

uint8_t faucetLinkTakeRelayRequest() {
    const uint8_t slot = relayWanted;
    relayWanted = 0xFF;
    return slot;
}

void faucetLinkForgetPushResult() { pushResultFresh = false; }

bool faucetLinkTakePushResult(WifiPushResultPayload &out) {
    if (!pushResultFresh) return false;
    out = pushResult;
    pushResultFresh = false;
    return true;
}

const char *faucetLinkPushError(uint8_t err) {
    switch (err) {
        case WIFI_BENCH_ERR_NONE:    return "none";
        case WIFI_BENCH_ERR_JOIN:    return "never joined the AP";
        case WIFI_BENCH_ERR_CONNECT: return "the sink refused the socket";
        case WIFI_BENCH_ERR_WRITE:   return "the socket died mid-transfer";
        case WIFI_BENCH_ERR_BUSY:    return "a run is already in flight";
        case WIFI_BENCH_ERR_REFUSED: return "every byte arrived and the sink kept none";
        case WIFI_BENCH_ERR_SILENT:  return "the sink never said whether it kept it";
        default:                     return "unknown";
    }
}

bool faucetLinkImageErase(uint8_t slot) {
    ImageSlotPayload req{slot};
    return faucet.trySend(MSG_IMAGE_ERASE, &req, sizeof(req)) >= 0;
}

bool faucetLinkImageRelayGo(uint8_t slot) {
    ImageSlotPayload req{slot};
    return faucet.trySend(MSG_IMAGE_RELAY_GO, &req, sizeof(req)) >= 0;
}

bool faucetLinkImageSynth(uint8_t slot) {
    ImageSlotPayload req{slot};
    return faucet.trySend(MSG_IMAGE_SYNTH, &req, sizeof(req)) >= 0;
}

bool faucetLinkImagesQuery(uint8_t verbose) {
    ImagesQueryPayload q{verbose};
    return faucet.trySend(MSG_IMAGES_QUERY, &q, sizeof(q)) >= 0;
}

// Push into TinyProto's window as fast as it will take frames, servicing the
// link whenever it is full. No flash write and no per-chunk answer: what comes
// back is what J3 carries, which is the number the OTA pull is measured against.
bool faucetLinkBenchPush(uint32_t bytes) {
    BenchBeginPayload begin{bytes};
    if (faucet.trySend(MSG_BENCH_BEGIN, &begin, sizeof(begin)) < 0) return false;

    static uint8_t chunk[BENCH_CHUNK];
    for (uint16_t i = 0; i < BENCH_CHUNK; i++) chunk[i] = (uint8_t)i;

    uint32_t sent = 0;
    const uint32_t started = millis();
    while (sent < bytes) {
        uint16_t want = (bytes - sent) > BENCH_CHUNK ? BENCH_CHUNK : (uint16_t)(bytes - sent);
        if (faucet.trySend(MSG_BENCH_DATA, chunk, want) >= 0) {
            sent += want;
        } else {
            faucet.service();   // window full: drain it and try the same chunk again
        }
        // The run is tens of seconds long and it owns the loop for all of them.
        // J9 is a half-duplex pair whose far end polls: leave it unanswered that
        // long and the enclosure gives up on the link and reinitialises it.
        linkService();
        feedLoopWDT();
        if (millis() - started > 120000) return false;
    }
    // The last frames are still in the window; keep servicing so they land and
    // the far end's report can come back.
    const uint32_t drainUntil = millis() + 3000;
    while ((long)(millis() - drainUntil) < 0) { faucet.service(); linkService(); feedLoopWDT(); delay(1); }
    return true;
}

bool faucetLinkConnected() { return faucet.isConnected(); }

uint32_t faucetLinkConnectionGeneration() { return faucet.connectionGeneration(); }

bool faucetLinkSendWifiStatusReq() {
    if (!faucet.isConnected()) return false;
    if (faucet.trySend(MSG_WIFI_STATUS_REQ, nullptr, 0) < 0) return false;
    ++framesTx;
    return true;
}

bool faucetLinkSendWifiScan() {
    if (!faucet.isConnected()) return false;
    if (faucet.trySend(MSG_WIFI_SCAN_REQ, nullptr, 0) < 0) return false;
    ++framesTx;
    return true;
}

bool faucetLinkSendWifiConnect(const WifiConnectPayload &req) {
    if (!faucet.isConnected()) return false;
    if (faucet.trySend(MSG_WIFI_CONNECT, &req, sizeof(req)) < 0) return false;
    ++framesTx;
    return true;
}

bool faucetLinkSendWifiForget(uint8_t mode) {
    if (!faucet.isConnected()) return false;
    WifiForgetPayload req{mode};
    if (faucet.trySend(MSG_WIFI_FORGET, &req, sizeof(req)) < 0) return false;
    ++framesTx;
    return true;
}

bool faucetLinkSendCloudTelemetry(const CloudTelemetryPayload &telemetry) {
    if (!faucet.isConnected()) return false;
    if (faucet.trySend(MSG_CLOUD_TELEMETRY, &telemetry, sizeof(telemetry)) < 0) return false;
    ++framesTx;
    cloudTelemetrySent = telemetry;
    cloudTelemetrySentMs = millis();
    cloudTelemetrySentOnce = true;
    return true;
}

bool faucetLinkSendCloudIdQuery() {
    if (!faucet.isConnected()) return false;
    if (faucet.trySend(MSG_CLOUD_ID_QUERY, nullptr, 0) < 0) return false;
    ++framesTx;
    return true;
}

bool faucetLinkSendCloudCertSet(const uint8_t cert[64]) {
    if (!cert || !faucet.isConnected()) return false;
    CloudCertSetPayload req{};
    memcpy(req.cert, cert, sizeof(req.cert));
    if (faucet.trySend(MSG_CLOUD_CERT_SET, &req, sizeof(req)) < 0) return false;
    ++framesTx;
    return true;
}

bool faucetLinkSendDirectOtaCmd(uint8_t action, uint8_t targetMask) {
    if (!faucet.isConnected()) return false;
    DirectOtaCmdPayload cmd{action, targetMask};
    if (faucet.trySend(MSG_DIRECT_OTA_CMD, &cmd, sizeof(cmd)) < 0) return false;
    ++framesTx;
    return true;
}

bool faucetLinkReadDirectOtaState(DirectOtaStatePayload &out) {
    if (!faucet.isConnected() || !haveDirectOtaState) {
        out = DirectOtaStatePayload{};
        return false;
    }
    out = directOtaState;
    return true;
}

bool faucetLinkReadDirectOtaInfo(DirectOtaInfoPayload &out) {
    if (!faucet.isConnected() || !haveDirectOtaInfo) {
        out = DirectOtaInfoPayload{};
        return false;
    }
    out = directOtaInfo;
    return true;
}

bool faucetLinkReadCloudStatus(CloudStatusPayload &out) {
    if (!faucet.isConnected() || !haveCloudStatus) {
        out = CloudStatusPayload{};
        return false;
    }
    out = cloudStatus;
    return true;
}

bool faucetLinkDirectOtaBusy() {
    if (!faucet.isConnected() || !haveDirectOtaState) return false;
    const uint8_t p = directOtaState.phase;
    return p == DIRECT_OTA_PHASE_CHECKING ||
           p == DIRECT_OTA_PHASE_DOWNLOADING ||
           p == DIRECT_OTA_PHASE_VERIFYING ||
           p == DIRECT_OTA_PHASE_INSTALLING ||
           p == DIRECT_OTA_PHASE_REBOOTING;
}

uint32_t faucetLinkLastRtcSyncMs() { return lastRtcSyncMs; }

const char *faucetLinkDirectOtaPhaseName(uint8_t phase) {
    switch (phase) {
        case DIRECT_OTA_PHASE_IDLE:        return "idle";
        case DIRECT_OTA_PHASE_CHECKING:    return "checking";
        case DIRECT_OTA_PHASE_DOWNLOADING: return "downloading";
        case DIRECT_OTA_PHASE_VERIFYING:   return "verifying";
        case DIRECT_OTA_PHASE_INSTALLING:  return "installing";
        case DIRECT_OTA_PHASE_REBOOTING:   return "rebooting";
        case DIRECT_OTA_PHASE_DONE:        return "done";
        case DIRECT_OTA_PHASE_FAILED:      return "failed";
        default:                           return "unknown";
    }
}

const char *faucetLinkDirectOtaErrName(uint8_t err) {
    switch (err) {
        case DIRECT_OTA_ERR_NONE:      return "none";
        case DIRECT_OTA_ERR_NO_WIFI:   return "no_wifi";
        case DIRECT_OTA_ERR_HTTP:      return "http";
        case DIRECT_OTA_ERR_VERIFY:    return "verify";
        case DIRECT_OTA_ERR_BUSY:      return "busy";
        case DIRECT_OTA_ERR_FLASH:     return "flash";
        case DIRECT_OTA_ERR_UNTRUSTED:    return "untrusted";
        case DIRECT_OTA_ERR_NO_MEM:       return "no_mem";
        case DIRECT_OTA_ERR_MACHINE_BUSY: return "machine_busy";
        default:                          return "unknown";
    }
}

bool faucetLinkSendFactoryReset() {
    if (!faucet.isConnected()) return false;
    FactoryResetPayload req{FACTORY_RESET_MAGIC};
    if (faucet.trySend(MSG_FACTORY_RESET, &req, sizeof(req)) < 0) return false;
    ++framesTx;
    return true;
}

void faucetLinkClearFactoryResetAck() {
    haveFactoryResetAck = false;
    factoryResetAck = FactoryResetAckPayload{};
}

bool faucetLinkTakeFactoryResetAck(FactoryResetAckPayload &out) {
    if (!haveFactoryResetAck) return false;
    out = factoryResetAck;
    haveFactoryResetAck = false;
    return true;
}

bool faucetLinkWifiPush(uint32_t bytes, bool quietBle) {
    WifiPushPayload req{bytes, WIFI_BENCH_CHANNEL,
                        (uint8_t)(quietBle ? WIFI_PUSH_F_QUIET_BLE : 0)};
    return faucet.trySend(MSG_WIFI_BENCH_PUSH, &req, sizeof(req)) >= 0;
}

void faucetLinkBleReport() {
    if (faucet.trySend(MSG_BLE_STATUS_REQ, nullptr, 0) < 0)
        Serial.println("\nJ3 would not take the request");
}

void faucetLinkReport() {
    FaucetLinkStatus status;
    faucetLinkReadStatus(status);
    Serial.printf("J3  IO%d TX / IO%d RX @ %ld — %s, %s, frames rx %lu / tx %lu\n",
                  PIN_FAUCET_TX, PIN_FAUCET_RX, FAUCET_BAUD,
                  status.connected ? "connected" : "disconnected",
                  status.synchronized ? "flavor synchronized" : "awaiting sync",
                  (unsigned long)status.framesRx, (unsigned long)status.framesTx);
    if (lastRxMs) Serial.printf("    last frame %lu ms ago\n", (unsigned long)status.lastRxAgoMs);
    else          Serial.println("    nothing has arrived from GPIO43 TX on the faucet");
    Serial.printf("    state heartbeats %lu, duplicate requests %lu, invalid requests %lu\n",
                  (unsigned long)status.heartbeatPublications,
                  (unsigned long)status.duplicateRequests,
                  (unsigned long)status.invalidRequests);
    Serial.printf("    prime states %lu (%lu heartbeats)\n",
                  (unsigned long)status.primeStatePublications,
                  (unsigned long)status.primeHeartbeatPublications);
    Serial.printf("    phone requests %lu, refused %lu%s\n",
                  (unsigned long)bridgeRequests, (unsigned long)bridgeRefused,
                  primeOpen.waiting ? ", a Prime waiting on the enclosure" : "");
}
