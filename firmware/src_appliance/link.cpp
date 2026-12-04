#include <Arduino.h>

#include "link.h"
#include "ota.h"
#include "versions.h"
#include "flavor.h"
#include "faucet_link.h"
#include "idle.h"
#include "flavor_link_policy.h"
#include "j9_query_policy.h"
#include "machine.h"
#include "pins.h"
#include "rtc.h"
#include "proto_link.h"
#include "rs485_echo.h"
#include "sound.h"
#include "settings.h"
#include "wifi_store.h"

// The wire ids in proto_msg.h and the SoundId enum in lib/sound are two halves of
// one contract, and this is the seam that translates between them. Asserting the
// pairs here means a sound added to the vocabulary without a wire number — or
// renumbered on one side only — fails the build rather than playing the wrong
// sound on a customer's machine.
static_assert(SND_WIRE_TICK   == SND_TICK,   "sound wire id drift: tick");
static_assert(SND_WIRE_ACK    == SND_ACK,    "sound wire id drift: ack");
static_assert(SND_WIRE_CHIME  == SND_CHIME,  "sound wire id drift: chime");
static_assert(SND_WIRE_REFUSE == SND_REFUSE, "sound wire id drift: refuse");
static_assert(SND_WIRE_WELCOME == SND_WELCOME, "sound wire id drift: welcome");
static_assert(SND_WIRE_FAULT  == SND_FAULT,  "sound wire id drift: fault");
static_assert(SND_WIRE_ALARM  == SND_ALARM,  "sound wire id drift: alarm");

static EchoCancel j9Stream(Serial1);
static HdlcLink   j9;
static bool displayUsbReattachAck = false;
static bool testScreenAck = false;
static bool uiShowAck = false;
static bool uiShown = false;
static uint32_t uiShowAnswers = 0;   // every answer, for an ask that does not wait
static bool wifiApAck = false;
static WifiApStatePayload wifiApState{};
static flavor_link_policy::TokenLedger enclosureFlavorTokens;
static uint32_t enclosureFlavorDuplicates = 0;
static uint32_t enclosureFlavorInvalid = 0;
static uint32_t enclosurePrimeSessionLastSentRevision = 0;
static bool enclosurePrimeSessionStateSent = false;
static j9_query_policy::PrimeQueryReplies primeQueryReplies;
static uint8_t j9TurnReplyHighWater = 0;
static uint32_t j9TurnReplyOverruns = 0;

// A probe reading as StatusPayload carries it: tenths of a degree, rounded away
// from zero, kept off TEMP_UNREAD so a reading never reads as the absence of one.
static int16_t tenthsC(float c) {
    long t = lroundf(c * 10.0f);
    if (t <= (long)TEMP_UNREAD) t = (long)TEMP_UNREAD + 1;
    if (t > (long)INT16_MAX)    t = (long)INT16_MAX;
    return (int16_t)t;
}

static uint8_t flavorStateFlags() {
    return (flavorEstablished()       ? FLAVOR_STATE_F_ESTABLISHED    : 0)
         | (flavorPersisted()         ? FLAVOR_STATE_F_PERSISTED      : 0)
         | (flavorPersistenceError()  ? FLAVOR_STATE_F_PERSIST_ERROR : 0);
}

static void sendFlavorState(HdlcLink *link, uint32_t token) {
    FlavorStatePayload state{flavorSelected(), flavorStateFlags(), token};
    link->send(MSG_RESP_FLAVOR_STATE, &state, sizeof(state));
}

static void sendPrimeSessionState(HdlcLink *link) {
    MachinePrimeSessionState current;
    machineReadPrimeSessionState(current);
    PrimeSessionStatePayload state{
        current.phase,
        current.channel,
        current.owner,
        current.outcome,
        current.elapsedMs,
        current.revision,
        current.sessionToken,
        current.holdToken,
    };
    link->send(MSG_RESP_PRIME_SESSION, &state, sizeof(state));
    enclosurePrimeSessionLastSentRevision = current.revision;
    enclosurePrimeSessionStateSent = true;
}

// J9 cannot be driven asynchronously. Revisions therefore coalesce here: when
// any enclosure display frame gives the main board a safe turn, only the newest
// absolute state is sent. A query/action response calls sendPrimeSessionState()
// directly and consumes the same revision, avoiding a duplicate snapshot.
static void sendChangedPrimeSessionState(HdlcLink *link) {
    MachinePrimeSessionState current;
    machineReadPrimeSessionState(current);
    // Revision zero is also the main board's authoritative OFF after boot. It
    // still has to cross J9 once so a display that survived this main board's
    // reset cannot retain an old READY/RUNNING snapshot indefinitely.
    if (enclosurePrimeSessionStateSent &&
        current.revision == enclosurePrimeSessionLastSentRevision) return;
    sendPrimeSessionState(link);
}

// What the main board currently holds, as the glass reads it.
void linkFillSoundCfg(SoundCfgPayload &c) {
    c.volume      = soundVolume();
    c.quietOn     = soundQuietOn() ? 1 : 0;
    c.quietStart  = soundQuietStart();
    c.quietEnd    = soundQuietEnd();
    c.quietVolume = soundQuietVolume();
    c.flags       = (rtcValid()          ? SOUND_CFG_F_CLOCK_OK  : 0)
                  | (soundInQuietHours() ? SOUND_CFG_F_QUIET_NOW : 0);
}

// ── What the machine announces, going out on the pair ─────────────────────
// The main board answers; it does not interrupt. A prime that timed out and a bounded
// run that finished both come from machineService(), on a clock of their own, and
// putting them straight on the wire means driving it while the glass may already
// be mid-frame — which collides, destroys the main board's own echo, and costs
// whichever frame the glass was sending (rs485_echo.h).
//
// So an announcement waits for a turn. It is held here and goes out inside the
// window right after a frame arrives, when the glass is known to be listening
// rather than talking. The glass polls on an interval for exactly this reason,
// so the wait is bounded by that poll and not by whether anyone touches anything.
// Every question the console puts to the glass waits here too — askEnclosure()
// below posts it and then watches for the answer — so the only frames this file
// puts on the pair without a turn are linkPing's, which is a bench command with
// nobody expected to answer it.
// A complete identity is 25 bytes. Air, clean, fill and the other ordinary
// announcements share this queue with it; stamped setting snapshots fit too.
struct Announce { uint8_t type; uint8_t len; uint8_t data[LINK_ANNOUNCE_MAX]; };
static_assert(sizeof(FillStatePayload) <= LINK_ANNOUNCE_MAX,
              "a fill state must fit an announcement");
static_assert(sizeof(CleanStatePayload) <= LINK_ANNOUNCE_MAX,
              "a clean state must fit an announcement");
static_assert(sizeof(AirStatePayload) <= LINK_ANNOUNCE_MAX,
              "an air state must fit an announcement");
static_assert(sizeof(IdlePayload) <= LINK_ANNOUNCE_MAX,
              "an idle state must fit an announcement");
static_assert(sizeof(FlavorArtPayload) <= LINK_ANNOUNCE_MAX,
              "a flavor art pair must fit an announcement");
static_assert(sizeof(ProtectionPayload) <= LINK_ANNOUNCE_MAX,
              "a protection snapshot must fit an announcement");
static_assert(sizeof(TrustListRespPayload) <= LINK_ANNOUNCE_MAX,
              "a trust list page must fit an announcement");
static_assert(sizeof(DirectOtaInfoPayload) <= LINK_ANNOUNCE_MAX,
              "direct ota info must fit an announcement");
static_assert(sizeof(FactoryResetPayload) <= LINK_ANNOUNCE_MAX,
              "factory reset must fit an announcement");
static const uint8_t ANN_DEPTH = 4;
static Announce annQ[ANN_DEPTH];
static uint8_t  annHead = 0, annTail = 0, annCount = 0;
static uint32_t annDropped = 0;
static bool     factoryResetFlushed = false;

static void announceQueue(uint8_t type, const void *data, uint8_t len) {
    if (len > sizeof(annQ[0].data)) len = sizeof(annQ[0].data);
    if (annCount >= ANN_DEPTH) {
        annTail = (uint8_t)((annTail + 1) % ANN_DEPTH);
        annCount--;
        annDropped++;
    }
    Announce &a = annQ[annHead];
    a.type = type;
    a.len  = len;
    if (len && data) memcpy(a.data, data, len);
    annHead = (uint8_t)((annHead + 1) % ANN_DEPTH);
    annCount++;
}

// Drained only from inside onMessage, which is the one moment the far end is
// certainly not driving the pair.
static void announceFlushOne() {
    if (!annCount) return;
    Announce &a = annQ[annTail];
    j9.send(a.type, a.len ? a.data : nullptr, a.len);
    if (a.type == MSG_FACTORY_RESET) factoryResetFlushed = true;
    annTail = (uint8_t)((annTail + 1) % ANN_DEPTH);
    annCount--;
}

static void onPrimeState(uint8_t state, uint8_t channel, uint32_t ms) {
    if (machinePrimeEventIsSessionOwned()) return;
    PrimeStatePayload st{state, channel, ms};
    announceQueue(MSG_RESP_PRIME, &st, sizeof(st));
}

static void onPumpDone(uint8_t channel) {
    ResponsePayload r{channel};
    announceQueue(MSG_RESP_PUMP_DONE, &r, sizeof(r));
}

// The funnel fill's state, as one frame. START and STOP are answered with the
// state they produced inside the turn that asked, so the announcement the
// machine makes at that moment is held back; everything it decides on its own
// — the planned draw ending, the reservoir filling, a fault — is queued for the
// enclosure's next turn.
static bool fillReplyDirect = false;

static void fillPayload(const MachineFillState &st, FillStatePayload &p) {
    p.phase     = st.phase;
    p.channel   = st.channel;
    p.outcome   = st.outcome;
    p.elapsedMs = st.elapsedMs;
    p.plannedMs = st.plannedMs;
    p.reeds     = st.reeds;
}

// Every phone hears every change too, whoever asked for it.
static void onFillState(const MachineFillState &st) {
    FillStatePayload p;
    fillPayload(st, p);
    faucetLinkPublish(MSG_RESP_FILL, &p, sizeof(p));
    if (fillReplyDirect) return;
    announceQueue(MSG_RESP_FILL, &p, sizeof(p));
}

void linkReadFillState(FillStatePayload &p) {
    MachineFillState st;
    machineReadFillState(st);
    fillPayload(st, p);
}

static void sendFillState(HdlcLink *link) {
    FillStatePayload p;
    linkReadFillState(p);
    link->send(MSG_RESP_FILL, &p, sizeof(p));
}

// The clean cycle's state, the same way: START and STOP answered inside their
// turn, every step the machine moves to and every ending queued for the next.
static bool cleanReplyDirect = false;

static void cleanPayload(const MachineCleanState &st, CleanStatePayload &p) {
    p.phase         = st.phase;
    p.channel       = st.channel;
    p.outcome       = st.outcome;
    p.step          = st.step;
    p.round         = st.round;
    p.rounds        = st.rounds;
    p.stepElapsedMs = st.stepElapsedMs;
    p.stepPlannedMs = st.stepPlannedMs;
    p.cycleLeftMs   = st.cycleLeftMs;
    p.reeds         = st.reeds;
}

static void onCleanState(const MachineCleanState &st) {
    CleanStatePayload p;
    cleanPayload(st, p);
    faucetLinkPublish(MSG_RESP_CLEAN, &p, sizeof(p));
    if (cleanReplyDirect) return;
    announceQueue(MSG_RESP_CLEAN, &p, sizeof(p));
}

void linkReadCleanState(CleanStatePayload &p) {
    MachineCleanState st;
    machineReadCleanState(st);
    cleanPayload(st, p);
}

static void sendCleanState(HdlcLink *link) {
    CleanStatePayload p;
    linkReadCleanState(p);
    link->send(MSG_RESP_CLEAN, &p, sizeof(p));
}

// The air cycles, the same way.
static bool airReplyDirect = false;

static void airPayload(const MachineAirState &st, AirStatePayload &p) {
    p.phase         = st.phase;
    p.mode          = st.mode;
    p.channel       = st.channel;
    p.outcome       = st.outcome;
    p.step          = st.step;
    p.stepIndex     = st.stepIndex;
    p.steps         = st.steps;
    p.stepElapsedMs = st.stepElapsedMs;
    p.stepPlannedMs = st.stepPlannedMs;
    p.cycleLeftMs   = st.cycleLeftMs;
    p.reeds         = st.reeds;
}

static void onAirState(const MachineAirState &st) {
    if (airReplyDirect) return;
    AirStatePayload p;
    airPayload(st, p);
    announceQueue(MSG_RESP_AIR, &p, sizeof(p));
}

static void sendAirState(HdlcLink *link) {
    MachineAirState st;
    machineReadAirState(st);
    AirStatePayload p;
    airPayload(st, p);
    link->send(MSG_RESP_AIR, &p, sizeof(p));
}

// A frame that only a finger could have produced. The glass sends no separate
// click for these — one press is one frame on J9 — so the tick is made here, off
// the command itself. A prime TICK is the same finger still held rather than a
// new press, and a status poll is nobody's finger at all; neither sounds.
// MSG_PRIME_START is deliberately not here. A hold is answered by the machine
// itself with SND_ENGAGE when the pad takes, or SND_REFUSE when it does not —
// both of which say more than a tick, and a tick underneath them would only be a
// click getting cut off by the sweep that follows it.
static bool isUserAction(uint8_t type) {
    return type == MSG_PUMP_RUN || type == MSG_CLEAN_START || type == MSG_FILL_START ||
           type == MSG_FILL_STOP || type == MSG_CLEAN_STOP || type == MSG_AIR_START ||
           type == MSG_AIR_STOP || type == MSG_SOUND_CFG_SET || type == MSG_FLAVOR_ART_SET ||
           type == MSG_FLAVOR_ART_SET_ONE || type == MSG_RATIO_SET_ONE ||
           type == MSG_RATIO_SET || type == MSG_SETTING_SET_IF || type == MSG_PRIME_SESSION_SET ||
           type == MSG_TRUST_ANSWER || type == MSG_TRUST_FORGET || type == MSG_TRUST_REVOKE_ONE ||
           type == MSG_FACTORY_RESET || type == MSG_REFILL_RETRY ||
           type == MSG_SWEEP_SKIP || type == MSG_MOVE_BEGIN || type == MSG_MOVE_CANCEL ||
           type == MSG_LEAK_CLEAR;
}

// What the main board reads about itself, as either link carries it.
void linkFillStatus(StatusPayload &s) {
    s = StatusPayload{};
    s.uptimeS      = millis() / 1000;
    s.freeHeap     = ESP.getFreeHeap();
    s.framesRx     = j9.framesRx;
    s.framesTx     = j9.framesTx;
    s.gasMv        = (uint16_t)analogReadMilliVolts(PIN_GAS_AOUT);
    s.flags        = (machineGasTripped()  ? STATUS_F_GAS_TRIP : 0)
                   | (machineIsPriming()   ? STATUS_F_PRIMING  : 0)
                   | (machineIsFilling()   ? STATUS_F_FILLING  : 0)
                   | (machineIsCleaning()  ? STATUS_F_CLEANING : 0)
                   | (machineIsAiring()    ? STATUS_F_AIRING   : 0)
                   | (machineIsPouring()   ? STATUS_F_POURING  : 0);
    s.primeChannel = machinePumpChannel();
    s.j9ReplyHighWater = j9TurnReplyHighWater;
    s.j9ReplyOverruns = j9TurnReplyOverruns;
    MachineThermal th;
    machineThermal(th);
    MachineLevels lv;
    machineLevels(lv);
    s.reeds[0] = lv.reeds[0];
    s.reeds[1] = lv.reeds[1];
    s.level[0] = lv.level[0];
    s.level[1] = lv.level[1];
    s.levelFlags = (lv.valid    ? LEVEL_F_VALID     : 0)
                 | (lv.carbLow  ? LEVEL_F_CARB_LOW  : 0)
                 | (lv.carbHigh ? LEVEL_F_CARB_HIGH : 0)
                 | (lv.carbBelow ? LEVEL_F_CARB_BELOW : 0)
                 | (th.simulated ? LEVEL_F_SIMULATED  : 0);
    s.ratio[0] = flavorRatio(0);
    s.ratio[1] = flavorRatio(1);
    s.tankCx10    = th.tankValid ? tenthsC(th.tankC) : TEMP_UNREAD;
    s.coilCx10    = th.coilValid ? tenthsC(th.coilC) : TEMP_UNREAD;
    s.coldState   = th.coldState;
    s.refillState = th.refillState;
    s.probeCount  = th.probeCount;
    s.notice      = machineNotice();
    s.startupCoolingS = th.startupCoolingS;
    s.flags |= (th.compressorRelay ? STATUS_F_COMPRESSOR : 0)
             | (th.refillRelay     ? STATUS_F_REFILL     : 0);
}

void linkFillCloudTelemetry(CloudTelemetryPayload &t) {
    t = CloudTelemetryPayload{};
    t.statusFlags = (machineGasTripped()  ? STATUS_F_GAS_TRIP : 0)
                  | (machineIsPriming()   ? STATUS_F_PRIMING  : 0)
                  | (machineIsFilling()   ? STATUS_F_FILLING  : 0)
                  | (machineIsCleaning()  ? STATUS_F_CLEANING : 0)
                  | (machineIsAiring()    ? STATUS_F_AIRING   : 0)
                  | (machineIsPouring()   ? STATUS_F_POURING  : 0);
    MachineThermal th;
    machineThermal(th);
    MachineLevels lv;
    machineLevels(lv);
    t.refillState     = th.refillState;
    t.coldState       = th.coldState;
    t.notice          = machineNotice();
    t.tankCx10        = th.tankValid ? tenthsC(th.tankC) : TEMP_UNREAD;
    t.startupCoolingS = th.startupCoolingS;
    t.level[0]        = lv.level[0];
    t.level[1]        = lv.level[1];
    t.levelFlags      = (lv.valid     ? LEVEL_F_VALID      : 0)
                      | (lv.carbLow   ? LEVEL_F_CARB_LOW   : 0)
                      | (lv.carbHigh  ? LEVEL_F_CARB_HIGH  : 0)
                      | (lv.carbBelow ? LEVEL_F_CARB_BELOW : 0)
                      | (th.simulated ? LEVEL_F_SIMULATED  : 0);
    t.statusFlags    |= (th.compressorRelay ? STATUS_F_COMPRESSOR : 0)
                      | (th.refillRelay     ? STATUS_F_REFILL     : 0);
    t.rtcFlags        = (rtcValid()            ? CLOUD_TEL_F_RTC_VALID     : 0)
                      | (soundInQuietHours()   ? CLOUD_TEL_F_QUIET_NOW     : 0)
                      | (idleAsleep()          ? CLOUD_TEL_F_IDLE_ASLEEP   : 0)
                      | (machineFoamDegraded() ? CLOUD_TEL_F_FOAM_DEGRADED : 0)
                      | ((machineLeakTripped() || machineRefillLeakLocked())
                             ? CLOUD_TEL_F_LEAK_FAULT : 0)
                      | (machineTubeWearWarning(0) ? CLOUD_TEL_F_TUBE_WEAR_A : 0)
                      | (machineTubeWearWarning(1) ? CLOUD_TEL_F_TUBE_WEAR_B : 0);
}

void linkFillProtection(ProtectionPayload &p) {
    p = ProtectionPayload{};
    MachineProtection mp;
    machineProtection(mp);
    p.leakState        = mp.leakState;
    p.flags            = (mp.leakLatched   ? PROT_F_LEAK_LATCHED  : 0)
                       | (mp.leakLiveDry   ? PROT_F_LEAK_LIVE_DRY : 0)
                       | (mp.leakSilenced  ? PROT_F_LEAK_SILENCED : 0)
                       | (mp.refillLocked  ? PROT_F_REFILL_LOCKED : 0)
                       | (mp.leakSimulated ? PROT_F_LEAK_SIM      : 0)
                       | (mp.foamSimulated ? PROT_F_FOAM_SIM      : 0)
                       | (mp.foamTracking  ? PROT_F_FOAM_TRACKING : 0)
                       | (mp.refillArmed   ? PROT_F_REFILL_ARMED  : 0);
    p.leakRatioX1000   = mp.leakRatioX1000;
    p.leakRefHz        = mp.leakRefHz;
    p.leakSenseHz      = mp.leakSenseHz;
    p.unexplainedCount = mp.unexplainedCount;
    p.foamStatus       = mp.foamStatus;
    p.dispensedMl      = mp.dispensedMl > UINT16_MAX ? UINT16_MAX : static_cast<uint16_t>(mp.dispensedMl);
    p.foamBaselineX100 = mp.foamBaselineX100;
    p.foamCurrentX100  = mp.foamCurrentX100;
    p.foamRatioX100    = mp.foamRatioX100;
    p.foamSamples      = mp.foamSamples;
    const uint32_t offMin = mp.foamLastOffS / 60UL;
    p.foamLastOffMin   = offMin > UINT16_MAX ? UINT16_MAX : static_cast<uint16_t>(offMin);
}

static void dispatch(HdlcLink *link, const uint8_t *frame, uint16_t len);

// The turn. A frame has landed, so the glass is listening rather than driving:
// this is the only window in which the main board puts anything on the pair.
// Exactly one reply may leave in a turn. The enclosure releases its own
// transmit guard after the first complete frame, so following that frame with
// another would let its next request collide with our tail. Direct command
// replies win; otherwise the latest prime truth wins; otherwise one queued
// machine announcement gets the turn. Anything deferred remains eligible on
// the next enclosure poll.
static void onMessage(HdlcLink *link, const uint8_t *frame, uint16_t len) {
    const uint32_t framesBefore = link->framesTx;
    struct TurnReplyAudit {
        HdlcLink *link;
        uint32_t before;
        ~TurnReplyAudit() {
            const uint32_t replies = link->framesTx - before;
            if (replies > j9TurnReplyHighWater)
                j9TurnReplyHighWater = replies > UINT8_MAX
                    ? UINT8_MAX : static_cast<uint8_t>(replies);
            if (replies > 1) ++j9TurnReplyOverruns;
        }
    } audit{link, framesBefore};

    // Routine snapshots are also the glass's polling clock. If machine news is
    // waiting, use this turn for that news and let the routine query retry on
    // its normal cadence. Otherwise a status/flavor reply on every poll would
    // starve an asynchronous pump completion or a prime transition forever.
    const uint8_t type = msgType(frame);
    struct PrimeQueryEndpoint {
        HdlcLink *link;
        bool renewSession(uint32_t token) {
            return machinePrimeSessionQuery(token);
        }
        bool sendChangedState() {
            const uint32_t before = link->framesTx;
            sendChangedPrimeSessionState(link);
            return link->framesTx != before;
        }
        bool sendAnnouncement() {
            if (!annCount) return false;
            announceFlushOne();
            return true;
        }
        void sendState() { sendPrimeSessionState(link); }
    } primeEndpoint{link};
    if (primeQueryReplies.handle(type, msgPayload(frame), msgPayloadLen(len),
                                 primeEndpoint)) return;

    if (type == MSG_FLAVOR_QUERY || type == MSG_STATUS_REQ) {
        sendChangedPrimeSessionState(link);
        if (link->framesTx != framesBefore) return;
        announceFlushOne();
        if (link->framesTx != framesBefore) return;
    }

    dispatch(link, frame, len);
    if (link->framesTx != framesBefore) return;
    sendChangedPrimeSessionState(link);
    if (link->framesTx != framesBefore) return;
    announceFlushOne();
}

// ── What arrives on the pair, becoming an intent ──────────────────────────
static void dispatch(HdlcLink *link, const uint8_t *frame, uint16_t len) {
    uint8_t        type    = msgType(frame);
    const uint8_t *payload = msgPayload(frame);
    uint16_t       plen    = msgPayloadLen(len);

    // Ahead of the dispatch, so the click lands under the finger rather than
    // after whatever the command sets in motion. Anything the machine decides
    // next — a refusal, a chime — outranks PRIO_UI and pre-empts it.
    if (isUserAction(type)) soundPlay(SND_TICK);
    // A press is presence whether or not it also asked for something.
    if (isUserAction(type) || type == MSG_SOUND_PLAY || type == MSG_TOUCH ||
        type == MSG_WIFI_SCAN_REQ || type == MSG_WIFI_CONNECT || type == MSG_WIFI_FORGET)
        idleTouched();

    if (type == MSG_WIFI_STATUS_REQ) {
        WifiStatusPayload st{};
        wifiStoreFillStatus(st);
        link->send(MSG_RESP_WIFI_STATUS, &st, sizeof(st));
        return;
    }

    if (type == MSG_WIFI_SCAN_REQ) {
        wifiStoreRequestScan();
        WifiStatusPayload st{};
        wifiStoreFillStatus(st);
        link->send(MSG_RESP_WIFI_STATUS, &st, sizeof(st));
        return;
    }

    if (type == MSG_WIFI_SCAN_GET && plen >= sizeof(WifiScanGetPayload)) {
        WifiScanGetPayload req;
        memcpy(&req, payload, sizeof(req));
        WifiScanItemPayload item{};
        wifiStoreGetScanItem(req.index, item);
        link->send(MSG_RESP_WIFI_SCAN_ITEM, &item, sizeof(item));
        return;
    }

    if (type == MSG_WIFI_CONNECT && plen >= sizeof(WifiConnectPayload)) {
        WifiConnectPayload req;
        memcpy(&req, payload, sizeof(req));
        req.ssid[WIFI_SSID_MAX] = '\0';
        req.pass[WIFI_PASS_MAX] = '\0';
        wifiStoreConnect(req);
        WifiStatusPayload st{};
        wifiStoreFillStatus(st);
        link->send(MSG_RESP_WIFI_STATUS, &st, sizeof(st));
        return;
    }

    if (type == MSG_WIFI_FORGET && plen >= sizeof(WifiForgetPayload)) {
        WifiForgetPayload req;
        memcpy(&req, payload, sizeof(req));
        wifiStoreForget(req.mode);
        WifiStatusPayload st{};
        wifiStoreFillStatus(st);
        link->send(MSG_RESP_WIFI_STATUS, &st, sizeof(st));
        return;
    }

    if (type == MSG_DIRECT_OTA_CMD && plen >= sizeof(DirectOtaCmdPayload)) {
        DirectOtaCmdPayload req;
        memcpy(&req, payload, sizeof(req));
        DirectOtaStatePayload st{};
        if (req.action == DIRECT_OTA_ACT_QUERY) {
            faucetLinkReadDirectOtaState(st);
            if (faucetLinkConnected()) {
                const uint8_t mask = req.targetMask ? req.targetMask : DIRECT_OTA_MASK_ALL;
                faucetLinkSendDirectOtaCmd(DIRECT_OTA_ACT_QUERY, mask);
            }
            link->send(MSG_DIRECT_OTA_STATE, &st, sizeof(st));
            return;
        }
        if (req.action == DIRECT_OTA_ACT_CHECK || req.action == DIRECT_OTA_ACT_INSTALL) {
            idleTouched();
            if (req.action == DIRECT_OTA_ACT_INSTALL) {
                MachineSweep sweep{};
                machineSweep(sweep);
                MachineMove moving{};
                machineMove(moving);
                if (machineState() != ST_IDLE || sweep.flowing || moving.moving) {
                    faucetLinkReadDirectOtaState(st);
                    st.phase = DIRECT_OTA_PHASE_FAILED;
                    st.err = DIRECT_OTA_ERR_MACHINE_BUSY;
                    link->send(MSG_DIRECT_OTA_STATE, &st, sizeof(st));
                    return;
                }
            }
            const uint8_t mask = req.targetMask ? req.targetMask : DIRECT_OTA_MASK_ALL;
            if (!faucetLinkConnected() || !faucetLinkSendDirectOtaCmd(req.action, mask)) {
                st.phase = DIRECT_OTA_PHASE_FAILED;
                st.err = DIRECT_OTA_ERR_NO_WIFI;
                link->send(MSG_DIRECT_OTA_STATE, &st, sizeof(st));
                return;
            }
            faucetLinkReadDirectOtaState(st);
            link->send(MSG_DIRECT_OTA_STATE, &st, sizeof(st));
            return;
        }
        link->sendResponse(MSG_ERR_SLOT_INVALID, req.action);
        return;
    }

    if (type == MSG_DIRECT_OTA_INFO) {
        DirectOtaInfoPayload info{};
        if (!faucetLinkReadDirectOtaInfo(info)) {
            info.autoUpdate = settingsAutoUpdate() ? 1 : 0;
        }
        link->send(MSG_DIRECT_OTA_INFO, &info, sizeof(info));
        return;
    }

    if (type == MSG_CLOUD_STATUS) {
        CloudStatusPayload st{};
        faucetLinkReadCloudStatus(st);
        link->send(MSG_CLOUD_STATUS, &st, sizeof(st));
        return;
    }

    if (type == MSG_SETTING_GET || type == MSG_SETTING_SET_IF) {
        uint8_t answer[SETTING_STATE_HEADER_SIZE + SETTING_VALUE_MAX];
        const uint16_t length = settingsAnswer(type, payload, plen, answer, sizeof(answer));
        link->send(MSG_SETTING_STATE, answer, length);
        return;
    }

    if (type == MSG_RESP_IMAGES && plen >= sizeof(ImagesPayload)) {
        ImagesPayload im;
        memcpy(&im, payload, sizeof(im));
        imagesReport(im);
        return;
    }

    if (type == MSG_RESP_WIFI_AP && plen >= sizeof(WifiApStatePayload)) {
        memcpy(&wifiApState, payload, sizeof(wifiApState));
        wifiApAck = true;
        return;
    }

    if (type == MSG_RESP_DISPLAY_USB_REATTACH) {
        displayUsbReattachAck = true;
        return;
    }

    if (type == MSG_RESP_TEST_SCREEN) {
        testScreenAck = true;
        return;
    }

    if (type == MSG_RESP_UI_SHOW) {
        uiShowAck = true;
        uiShown = plen >= 1 && payload[0] != 0;
        ++uiShowAnswers;
        return;
    }

    // The enclosure display has no authoritative flavor cache. It asks for
    // main board truth at boot and on a short cadence, including while dark,
    // which gives the main board a collision-free turn to publish a faucet
    // selection. A selection is absolute and tokenized so an HDLC/application
    // retry cannot turn one press into two sounds or state changes.
    if (type == MSG_FLAVOR_QUERY) {
        sendFlavorState(link, 0);
        return;
    }

    // A display built before `buildEpoch` sends the core alone; its bytes are
    // taken and the epoch stands at zero, which reads as "did not say".
    if (type == MSG_RESP_VERSION && plen >= VERSION_CORE_BYTES) {
        VersionPayload v{};
        memcpy(&v, payload, plen < sizeof(v) ? plen : sizeof(v));
        v.version[FW_VERSION_MAX] = 0;
        versionsOnReport(OTA_TGT_ENCLOSURE, v.version, v.artCrc32, v.buildEpoch);
        return;
    }
    // Firmware for this display. A request is answered from the held chunk if
    // the main board has it; otherwise this turn passes and the host is asked,
    // and the enclosure's next poll gets the bytes.
    if (type == MSG_OTA_REQ)  { otaOnRequest(OTA_TGT_ENCLOSURE, payload, plen); return; }
    if (type == MSG_RESP_OTA) { otaOnState(OTA_TGT_ENCLOSURE, payload, plen);   return; }

    if (type == MSG_TOUCH) return;   // presence only; nothing to answer

    // A tap on the trust ask, and the settings forgetting/listing/revoking
    // trusted phones: the faucet keeps them, so each goes on to it.
    if (type == MSG_TRUST_ANSWER || type == MSG_TRUST_FORGET) {
        faucetLinkRelay(type, payload, plen);
        return;
    }
    if (type == MSG_TRUST_LIST_REQ && plen >= sizeof(TrustListReqPayload)) {
        TrustListReqPayload req;
        memcpy(&req, payload, sizeof(req));
        if (!faucetLinkConnected() || !faucetLinkRelay(type, &req, sizeof(req))) {
            TrustListRespPayload empty{};
            empty.offset = req.offset;
            link->send(MSG_RESP_TRUST_LIST, &empty, sizeof(empty));
        }
        return;
    }
    if (type == MSG_TRUST_REVOKE_ONE && plen >= sizeof(TrustRevokeOnePayload)) {
        faucetLinkRelay(type, payload, sizeof(TrustRevokeOnePayload));
        return;
    }
    if (type == MSG_FACTORY_RESET && plen >= sizeof(FactoryResetPayload)) {
        FactoryResetPayload req;
        memcpy(&req, payload, sizeof(req));
        if (req.magic != FACTORY_RESET_MAGIC) {
            link->sendResponse(MSG_ERR_SLOT_INVALID, 0);
            return;
        }
        if (!factoryResetRequest("enclosure")) {
            link->sendResponse(MSG_ERR_BUSY, 0);
        }
        return;
    }

    if (type == MSG_IDLE_QUERY) {
        IdlePayload idle{idleAsleep() ? (uint8_t)1 : (uint8_t)0, idleWindowMs()};
        link->send(MSG_RESP_IDLE, &idle, sizeof(idle));
        return;
    }

    // The logo a channel wears is main-board-owned like the selection, so the
    // enclosure states the pair and reads back what the main board now holds.
    if (type == MSG_FLAVOR_ART_QUERY) {
        FlavorArtPayload art{{flavorArt(0), flavorArt(1)}};
        link->send(MSG_RESP_FLAVOR_ART, &art, sizeof(art));
        return;
    }

    if (type == MSG_FLAVOR_ART_SET_ONE && plen == sizeof(FlavorArtOnePayload)) {
        FlavorArtOnePayload request;
        memcpy(&request, payload, sizeof(request));
        if (!settingsWrite(SETTING_ART, request.channel, &request.art, 1)) {
            link->sendResponse(MSG_ERR_SLOT_INVALID, request.art);
            return;
        }
        FlavorArtPayload art{{flavorArt(0), flavorArt(1)}};
        link->send(MSG_RESP_FLAVOR_ART, &art, sizeof(art));
        return;
    }

    if (type == MSG_FLAVOR_ART_SET && plen >= sizeof(FlavorArtPayload)) {
        FlavorArtPayload request;
        memcpy(&request, payload, sizeof(request));
        if (!flavorArtSet(request.art[0], request.art[1])) {
            link->sendResponse(MSG_ERR_SLOT_INVALID, request.art[0]);
            return;
        }
        Serial.printf("\n[J9] artwork %u/%u\n", flavorArt(0), flavorArt(1));
        FlavorArtPayload art{{flavorArt(0), flavorArt(1)}};
        link->send(MSG_RESP_FLAVOR_ART, &art, sizeof(art));
        return;
    }

    if (type == MSG_FLAVOR_SELECT && plen >= sizeof(FlavorRequestPayload)) {
        FlavorRequestPayload request;
        memcpy(&request, payload, sizeof(request));
        if (request.flavor > PUMP_CHANNEL_B || request.token == 0) {
            enclosureFlavorInvalid++;
            link->sendResponse(MSG_ERR_SLOT_INVALID, request.flavor);
            return;
        }

        const bool duplicate = enclosureFlavorTokens.duplicateOrRemember(request.token);
        if (duplicate) {
            enclosureFlavorDuplicates++;
        } else {
            flavorSelect(request.flavor);
            if (request.flags & FLAVOR_REQ_F_AUDIBLE) soundPlay(SND_TICK);
            Serial.printf("\n[J9] enclosure selected flavor %u%s\n",
                          flavorSelected() + 1,
                          flavorPersisted() ? "" : " — persistence pending");
        }
        sendFlavorState(link, request.token);
        return;
    }

    if (type == MSG_PRIME_SESSION_SET &&
        plen >= sizeof(PrimeSessionRequestPayload)) {
        PrimeSessionRequestPayload request;
        memcpy(&request, payload, sizeof(request));
        if (request.channel > PUMP_CHANNEL_B || request.sessionToken == 0 ||
            (request.action != PRIME_SESSION_ACTIVATE &&
             request.action != PRIME_SESSION_CANCEL)) {
            link->sendResponse(MSG_ERR_SLOT_INVALID, request.channel);
            return;
        }

        bool accepted = false;
        if (request.action == PRIME_SESSION_ACTIVATE) {
            MachinePrimeSessionState before;
            machineReadPrimeSessionState(before);
            accepted = machinePrimeSessionActivate(
                request.channel, request.sessionToken);
            MachinePrimeSessionState after;
            machineReadPrimeSessionState(after);
            if (accepted && after.revision != before.revision)
                soundPlay(SND_TICK);
        } else {
            MachinePrimeSessionState before;
            machineReadPrimeSessionState(before);
            accepted = machinePrimeSessionCancel(request.sessionToken, true);
            MachinePrimeSessionState after;
            machineReadPrimeSessionState(after);
            // Only a physical exit of a live session clicks. An idempotent
            // retry or an OFF-state tombstone used to retire an in-flight
            // ACTIVATE is silent.
            if (accepted && before.phase != PRIME_SESSION_OFF &&
                after.revision != before.revision) soundPlay(SND_TICK);
        }
        sendPrimeSessionState(link);
        return;
    }

    if ((type == MSG_PRIME_SESSION_HOLD_START ||
         type == MSG_PRIME_SESSION_HOLD_TICK ||
         type == MSG_PRIME_SESSION_HOLD_STOP) &&
        plen >= sizeof(PrimeHoldPayload)) {
        PrimeHoldPayload request;
        memcpy(&request, payload, sizeof(request));
        if (request.channel > PUMP_CHANNEL_B || request.sessionToken == 0 ||
            request.holdToken == 0) {
            link->sendResponse(MSG_ERR_SLOT_INVALID, request.channel);
            return;
        }

        if (type == MSG_PRIME_SESSION_HOLD_START) {
            machinePrimeSessionHoldBegin(MACHINE_PRIME_ENCLOSURE,
                                         request.channel,
                                         request.sessionToken,
                                         request.holdToken);
        } else if (type == MSG_PRIME_SESSION_HOLD_TICK) {
            machinePrimeSessionHoldTick(MACHINE_PRIME_ENCLOSURE,
                                        request.channel,
                                        request.sessionToken,
                                        request.holdToken);
        } else {
            machinePrimeSessionHoldEnd(MACHINE_PRIME_ENCLOSURE,
                                       request.channel,
                                       request.sessionToken,
                                       request.holdToken);
        }
        sendPrimeSessionState(link);
        return;
    }

    // A hold: START on finger down, TICK every PRIME_TICK_MS while it stays down,
    // STOP on lift. The machine announces all three, and a refusal.
    if (type == MSG_PRIME_START && plen >= sizeof(ChannelPayload)) {
        machinePrimeBegin(payload[0]);
        return;
    }
    if (type == MSG_PRIME_TICK && plen >= sizeof(ChannelPayload)) {
        machinePrimeTick(payload[0]);
        return;
    }
    if (type == MSG_PRIME_STOP && plen >= sizeof(ChannelPayload)) {
        machinePrimeEnd();
        return;
    }

    // A bounded run. MSG_RESP_PUMP_DONE goes out from onPumpDone(), with the head
    // already stopped.
    if (type == MSG_PUMP_RUN && plen >= sizeof(PumpRunPayload)) {
        PumpRunPayload req;
        memcpy(&req, payload, sizeof(req));
        Serial.printf("\n[J9] MSG_PUMP_RUN ch=%u ms=%u\n", req.channel, req.ms);
        if (!machinePumpRun(req.channel, req.ms))
            link->sendResponse(machineState() == ST_IDLE ? MSG_ERR_SLOT_INVALID : MSG_ERR_BUSY,
                               req.channel);
        return;
    }

    // A click from the glass. Neither display carries a sounder, so this frame is
    // the entire path from a finger on the panel to a sound in the room — which is
    // why the glass sends it on touch-down rather than on the click, and why
    // nothing is sent back: an ack would double the traffic to acknowledge a tick.
    if (type == MSG_SOUND_PLAY && plen >= sizeof(SoundPlayPayload)) {
        soundPlay((SoundId)payload[0]);
        return;
    }

    if (type == MSG_SOUND_CFG_GET) {
        SoundCfgPayload c;
        linkFillSoundCfg(c);
        link->send(MSG_RESP_SOUND_CFG, &c, sizeof(c));
        return;
    }

    // The main board owns these and persists them; the answer is what it now
    // holds, not an echo of what was asked for, so a value it clamped comes back
    // clamped and the glass shows the truth.
    if (type == MSG_SOUND_CFG_SET && plen >= sizeof(SoundCfgPayload)) {
        SoundCfgPayload req;
        memcpy(&req, payload, sizeof(req));
        sound_policy::Settings next;
        next.volume = req.volume; next.quietOn = req.quietOn != 0;
        next.quietStart = req.quietStart; next.quietEnd = req.quietEnd;
        next.quietVolume = req.quietVolume;
        soundSetSettings(next);
        Serial.printf("\n[J9] sound cfg: volume %u, quiet %s %02u:00-%02u:00 at %u\n",
                      req.volume, req.quietOn ? "on" : "off",
                      req.quietStart, req.quietEnd, req.quietVolume);
        SoundCfgPayload c;
        linkFillSoundCfg(c);
        link->send(MSG_RESP_SOUND_CFG, &c, sizeof(c));
        return;
    }

    if (type == MSG_STATUS_REQ) {
        StatusPayload s;
        linkFillStatus(s);
        link->send(MSG_RESP_STATUS, &s, sizeof(s));
        return;
    }

    if (type == MSG_PROTECTION_REQ) {
        ProtectionPayload p;
        linkFillProtection(p);
        link->send(MSG_RESP_PROTECTION, &p, sizeof(p));
        return;
    }

    if (type == MSG_LEAK_CLEAR && plen >= sizeof(LeakClearPayload)) {
        LeakClearPayload req;
        memcpy(&req, payload, sizeof(req));
        if (req.action == LEAK_ACT_CLEAR_SUMP) {
            Serial.printf("\n[J9] MSG_LEAK_CLEAR sump — %s\n",
                          machineLeakClear(false) ? "cleared" : "refused (not dry or not latched)");
        } else if (req.action == LEAK_ACT_SILENCE) {
            Serial.printf("\n[J9] MSG_LEAK_CLEAR silence — %s\n",
                          machineLeakSilence() ? "alarm silenced" : "no sump leak latched");
        } else if (req.action == LEAK_ACT_CLEAR_REFILL) {
            Serial.printf("\n[J9] MSG_LEAK_CLEAR refill — %s\n",
                          machineRefillLeakClear() ? "cleared" : "no refill leak lockout");
        }
        ProtectionPayload p;
        linkFillProtection(p);
        link->send(MSG_RESP_PROTECTION, &p, sizeof(p));
        return;
    }

    // Try again, pressed on the machine's own display by someone it has just told what to
    // check: the one way a glass grants a latched refill another pumping ceiling. Answered
    // with the status that shows what it did.
    if (type == MSG_REFILL_RETRY) {
        Serial.printf("\n[J9] MSG_REFILL_RETRY — %s\n",
                      machineRefillRetry() ? "trying the water again" : "no refill stands latched");
        StatusPayload s;
        linkFillStatus(s);
        link->send(MSG_RESP_STATUS, &s, sizeof(s));
        return;
    }

    // Skip, confirmed on the machine's own display: the sweep is given up and the first fill
    // is asked for without it, once the lever is let go. Answered with the status that shows
    // what it did.
    if (type == MSG_SWEEP_SKIP) {
        const bool owed = machineSweepSkip();
        MachineSweep sweep;
        machineSweep(sweep);
        Serial.printf("\n[J9] MSG_SWEEP_SKIP — %s\n",
                      !owed        ? "no sweep is owed"
                      : sweep.owed ? "the sweep is given up; the first fill waits for the lever to be let go"
                                   : "the sweep is given up and the first fill asked for");
        StatusPayload s;
        linkFillStatus(s);
        link->send(MSG_RESP_STATUS, &s, sizeof(s));
        return;
    }

    // Move the machine, confirmed on its own display: from here until the power goes it starts
    // no refill and opens no pour, and the start after that owes a sweep. Answered with the
    // status, whose notice says whether it took.
    if (type == MSG_MOVE_BEGIN) {
        Serial.printf("\n[J9] MSG_MOVE_BEGIN — %s\n",
                      machineMoveBegin() ? "the machine is moving; the next start owes a sweep"
                                         : "refused: something has the manifold");
        StatusPayload s;
        linkFillStatus(s);
        link->send(MSG_RESP_STATUS, &s, sizeof(s));
        return;
    }

    // Cancel, on the move's screen: the machine pours and refills again.
    if (type == MSG_MOVE_CANCEL) {
        Serial.printf("\n[J9] MSG_MOVE_CANCEL — %s\n",
                      machineMoveCancel() ? "the move is called off" : "the machine was not moving");
        StatusPayload s;
        linkFillStatus(s);
        link->send(MSG_RESP_STATUS, &s, sizeof(s));
        return;
    }

    // What a channel pours at: owned here, stated by a glass as a pair, and
    // answered with what is now held.
    if (type == MSG_RATIO_QUERY) {
        RatioPayload r{{flavorRatio(0), flavorRatio(1)}};
        link->send(MSG_RESP_RATIO, &r, sizeof(r));
        return;
    }
    if (type == MSG_RATIO_SET_ONE && plen == sizeof(RatioOnePayload)) {
        RatioOnePayload request;
        memcpy(&request, payload, sizeof(request));
        settingsWrite(SETTING_RATIO, request.channel, &request.ratio, 1);
        RatioPayload r{{flavorRatio(0), flavorRatio(1)}};
        link->send(MSG_RESP_RATIO, &r, sizeof(r));
        return;
    }
    if (type == MSG_RATIO_SET && plen >= sizeof(RatioPayload)) {
        RatioPayload request;
        memcpy(&request, payload, sizeof(request));
        if (flavorRatioSet(request.ratio[0], request.ratio[1]))
            Serial.printf("\n[J9] ratio 1:%u / 1:%u\n", flavorRatio(0), flavorRatio(1));
        else
            Serial.printf("\n[J9] ratio %u/%u refused — out of %u..%u\n", request.ratio[0],
                          request.ratio[1], FLAVOR_RATIO_MIN, FLAVOR_RATIO_MAX);
        RatioPayload r{{flavorRatio(0), flavorRatio(1)}};
        link->send(MSG_RESP_RATIO, &r, sizeof(r));
        return;
    }

    // The Ratio page, stated on every poll while it stands, and closed when it goes. The
    // answer is the visit as it stands, with what each channel pours at.
    if (type == MSG_RATIO_SESSION_SET && plen >= sizeof(RatioSessionRequestPayload)) {
        RatioSessionRequestPayload request;
        memcpy(&request, payload, sizeof(request));
        if (request.action == RATIO_SESSION_OPEN) {
            if (flavorRatioSessionOpen(request.channel, request.token))
                Serial.printf("\n[J9] Ratio open for flavor %u on both displays\n", request.channel + 1);
        } else if (flavorRatioSessionClose(request.token)) {
            Serial.println("\n[J9] Ratio closed at the machine display");
        }
        RatioSessionStatePayload state;
        flavorRatioSession(state);
        link->send(MSG_RESP_RATIO_SESSION, &state, sizeof(state));
        return;
    }

    // The funnel fill. START and STOP are answered with the state they produced;
    // QUERY with the state as it stands. Either way the answer is the machine's
    // complete fill truth, so a glass never has to infer one from an error code.
    if (type == MSG_FILL_START && plen >= sizeof(ChannelPayload)) {
        Serial.printf("\n[J9] MSG_FILL_START ch=%u\n", payload[0]);
        fillReplyDirect = true;
        machineFillBegin(payload[0]);
        fillReplyDirect = false;
        sendFillState(link);
        return;
    }
    if (type == MSG_FILL_STOP) {
        Serial.println("\n[J9] MSG_FILL_STOP");
        machineFillStop();
        sendFillState(link);
        return;
    }
    if (type == MSG_FILL_QUERY) {
        sendFillState(link);
        return;
    }

    // The clean cycle, answered the way the fill is: START and STOP with the
    // state they produced, QUERY with the state as it stands.
    if (type == MSG_CLEAN_START && plen >= sizeof(ChannelPayload)) {
        Serial.printf("\n[J9] MSG_CLEAN_START ch=%u\n", payload[0]);
        cleanReplyDirect = true;
        machineCleanBegin(payload[0]);
        cleanReplyDirect = false;
        sendCleanState(link);
        return;
    }
    if (type == MSG_CLEAN_STOP) {
        Serial.println("\n[J9] MSG_CLEAN_STOP");
        machineCleanStop();
        sendCleanState(link);
        return;
    }
    if (type == MSG_CLEAN_QUERY) {
        sendCleanState(link);
        return;
    }

    // The air cycles, the same way.
    if (type == MSG_AIR_START && plen >= sizeof(AirRequestPayload)) {
        Serial.printf("\n[J9] MSG_AIR_START mode=%u ch=%u\n", payload[0], payload[1]);
        airReplyDirect = true;
        machineAirBegin(payload[0], payload[1]);
        airReplyDirect = false;
        sendAirState(link);
        return;
    }
    if (type == MSG_AIR_STOP) {
        Serial.println("\n[J9] MSG_AIR_STOP");
        machineAirStop();
        sendAirState(link);
        return;
    }
    if (type == MSG_AIR_QUERY) {
        sendAirState(link);
        return;
    }

    if (type == MSG_TEXT) {
        char text[96];
        uint16_t n = plen < sizeof(text) - 1 ? plen : sizeof(text) - 1;
        memcpy(text, payload, n);
        text[n] = '\0';
        Serial.printf("\n[J9] text: %s\n", text);
        return;
    }

    Serial.printf("\n[J9] type 0x%02X, %u byte(s), raw", type, plen);
    for (uint16_t i = 0; i < len && i < 16; i++) Serial.printf(" %02X", frame[i]);
    Serial.println();
}

// The enclosure cannot be driven asynchronously, so a change waits for the turn
// its next poll gives us.
void linkPublishIdle() {
    IdlePayload idle{idleAsleep() ? (uint8_t)1 : (uint8_t)0, idleWindowMs()};
    announceQueue(MSG_RESP_IDLE, &idle, sizeof(idle));
}

void linkBegin() {
    machineOnPrimeState = onPrimeState;
    machineOnPumpDone   = onPumpDone;
    machineOnFillState  = onFillState;
    machineOnCleanState = onCleanState;
    machineOnAirState   = onAirState;

    // 8 KB, because the loop does not always come back quickly: a flash sector
    // erase inside esp_ota_write blocks for tens of milliseconds, and at these
    // rates that is thousands of bytes arriving with nobody draining them. The
    // default 256-byte ring overflows and the frame is simply lost — which
    // looks exactly like a link that has stopped talking.
    Serial1.setRxBufferSize(8192);
    Serial1.begin(RS485_BAUD, SERIAL_8N1, PIN_485_RO, PIN_485_DI);
    j9.onMessage = onMessage;
    j9.begin(j9Stream, "J9");
}

// Volunteered, so it waits for a turn exactly like every other announcement.
void linkRelay(uint8_t type, const void *data, uint8_t len) {
    announceQueue(type, data, len);
}

void linkQueueFactoryReset() {
    factoryResetFlushed = false;
    FactoryResetPayload req{FACTORY_RESET_MAGIC};
    announceQueue(MSG_FACTORY_RESET, &req, sizeof(req));
}

bool linkFactoryResetFlushed() {
    return factoryResetFlushed;
}

void linkQueueOta(uint8_t type, const void *data, uint8_t len) {
    announceQueue(type, data, len);
}

// A reply, sent from inside the dispatch of the request it answers. This is
// the one place OTA bytes may go straight onto the pair.
bool linkReplyOta(uint8_t type, const void *data, uint16_t len) {
    return j9.send(type, data, len) >= 0;
}

// The enclosure asks which logo each channel wears exactly once per link
// session, on the stated understanding that the main board republishes every
// change. It did so only for a change the enclosure itself made — one arriving
// from the faucet, which is where a phone puts one, reached J3 and stopped
// there. So the glass kept the face it was told about at boot and the two
// displays disagreed until something rebooted.
//
// Volunteered, so it waits for a turn like everything else the machine says.
static uint8_t publishedArt[2] = {0xFF, 0xFF};

void linkService() {
    const uint8_t now0 = flavorArt(0), now1 = flavorArt(1);
    if (now0 != publishedArt[0] || now1 != publishedArt[1]) {
        publishedArt[0] = now0;
        publishedArt[1] = now1;
        FlavorArtPayload art{{now0, now1}};
        announceQueue(MSG_RESP_FLAVOR_ART, &art, sizeof(art));
    }
    j9.service();
}

// A question the console puts to the enclosure. The main board does not
// interrupt the pair, so this waits in the announcement queue like everything
// else the machine volunteers and leaves inside the turn the display's next
// poll opens. That poll is 250 ms while lit and 500 ms while dark, and the reply
// alternates queued news with snapshots during a prime session. Four queued
// announcements therefore need at most eight dark polls, plus reply time.
static bool askEnclosure(uint8_t type, const void *data, uint8_t len,
                         const bool &ack,
                         uint32_t waitMs = j9_query_policy::kEnclosureReplyWaitMs) {
    announceQueue(type, data, len);
    const unsigned long until = millis() + waitMs;
    while ((long)(millis() - until) < 0 && !ack) {
        // Console waits retain the main loop's deadline-before-input order.
        // A buffered hold tick cannot revive an expired run, and neither
        // display's Stop nor the sound sequencer waits for this timeout.
        machineService();
        j9.service();
        faucetLinkService();
        soundService();
        feedLoopWDT();
        delay(2);
    }
    return ack;
}

bool linkTestScreen(uint16_t seconds) {
    testScreenAck = false;
    TestScreenPayload req{seconds};
    return askEnclosure(MSG_TEST_SCREEN, &req, sizeof(req), testScreenAck);
}

bool linkUiShow(uint8_t rail, uint8_t channel, uint8_t act) {
    uiShowAck = false;
    uiShown = false;
    UiShowPayload req{rail, channel, act};
    return askEnclosure(MSG_UI_SHOW, &req, sizeof(req), uiShowAck) && uiShown;
}

uint32_t linkUiShowAsk(uint8_t rail, uint8_t channel, uint8_t act) {
    UiShowPayload req{rail, channel, act};
    announceQueue(MSG_UI_SHOW, &req, sizeof(req));
    return uiShowAnswers;
}

bool linkUiShowAnswered(uint32_t askedAt, bool &shown) {
    if (uiShowAnswers == askedAt) return false;
    shown = uiShown;
    return true;
}

bool linkDisplayUsbReattach() {
    displayUsbReattachAck = false;
    if (askEnclosure(MSG_DISPLAY_USB_REATTACH, nullptr, 0, displayUsbReattachAck)) {
        Serial.println("\nDISPLAY_USB:APP accepted — USB PHY will detach and timer-wake");
        return true;
    }

    Serial.println("\nDISPLAY_USB:UNREACHABLE — the display application did not answer");
    return false;
}

// Told, not asked: the enclosure answers a query with its own state on its own
// turn, and nothing here waits for it. Both run unattended — the image
// reconcile asks every thirty seconds on an idle machine — so both queue.
// Take a picture back off the enclosure, and ask what it is holding.
void linkImageErase(uint8_t slot) {
    ImageSlotPayload req{slot};
    announceQueue(MSG_IMAGE_ERASE, &req, sizeof(req));
}

void linkImagesQuery(uint8_t verbose) {
    ImagesQueryPayload q{verbose};
    announceQueue(MSG_IMAGES_QUERY, &q, sizeof(q));
}

// 0 drops the radio, 1 raises it, 2 only asks, 3 raises it with the panel left
// running, 4 raises it for a picture. All of them are answered the same way.
static bool linkWifiAsk(uint8_t what) {
    wifiApAck = false;
    WifiApPayload req{what, WIFI_BENCH_CHANNEL};
    return askEnclosure(MSG_WIFI_BENCH_AP, &req, sizeof(req), wifiApAck);
}

bool linkWifiAp(bool on) { return linkWifiApMode(on ? 1 : 0); }

bool linkWifiApMode(uint8_t mode) {
    const bool on = (mode != 0);
    // The display raises its radio on a task of its own and answers this frame
    // at once, so the answer to the request is not the answer to the question.
    // Ask, then poll `up` until it moves. Asking twice is free at that end.
    if (!linkWifiAsk(mode)) {
        Serial.println("\nWIFI:AP UNREACHABLE — the enclosure display did not answer");
        return false;
    }

    const unsigned long deadline = millis() + (on ? 12000UL : 8000UL);
    while ((long)(millis() - deadline) < 0) {
        unsigned long until = millis() + 400;
        while ((long)(millis() - until) < 0) { j9.service(); delay(2); }
        feedLoopWDT();
        if (!linkWifiAsk(2)) {
            // Taking the radio away is what ends in a reboot on that board,
            // because its panel only comes back on one. So a display that has
            // stopped answering is not running an AP — waiting for it to say so
            // is waiting for a board that is in its bootloader, and calling that
            // a stuck radio is a false alarm on the one console anybody reads.
            if (!on) {
                Serial.println("\nWIFI:AP down — the display is restarting, which is how it comes back");
                return true;
            }
            continue;
        }
        if ((bool)wifiApState.up == on) {
            Serial.printf("\nWIFI:AP %s\n",
                          on ? "up as '" WIFI_BENCH_SSID "', channel 6, sinking on port 5001"
                             : "down");
            return true;
        }
    }

    Serial.printf("\nWIFI:AP did not come %s — the display answered but its radio did not move\n",
                  on ? "up" : "down");
    return false;
}

// What the sink counted, asked for after a run so the two ends can be compared.
bool linkWifiApState(WifiApStatePayload &out) {
    if (!linkWifiAsk(2)) return false;
    out = wifiApState;
    return true;
}

// The one thing here that speaks unprompted, and it is a bench command: it exists
// to prove the main board's half of the pair carries, with nobody expected to answer.
void linkPing() {
    size_t before = j9Stream.echoSwallowed();
    uint32_t rxBefore = j9.framesRx;
    const char *msg = "ping";
    j9.send(MSG_TEXT, msg, strlen(msg));

    unsigned long t0 = millis();
    while (millis() - t0 < 1000) { j9.service(); delay(2); }

    size_t echoed = j9Stream.echoSwallowed() - before;
    Serial.printf("\nping — %u byte(s) went out and came back through U7\n", (unsigned)echoed);
    if (!echoed)
        Serial.println("  the frame did not return: IO32, U7, the pair, or R6");
    else if (j9.framesRx > rxBefore)
        Serial.println("  and the display answered");
    else
        Serial.println("  the main board's half carries; nothing answered from the far end");
}

void linkReport() {
    Serial.printf("\nJ9  IO%d DI / IO%d RO @ %ld — frames rx %lu / tx %lu, bytes rx %lu / tx %lu\n",
                  PIN_485_DI, PIN_485_RO, RS485_BAUD,
                  (unsigned long)j9.framesRx, (unsigned long)j9.framesTx,
                  (unsigned long)j9.bytesRx, (unsigned long)j9.bytesTx);
    if (j9.lastRxMs)
        Serial.printf("    last frame %lu ms ago\n", millis() - j9.lastRxMs);
    else
        Serial.println("    nothing has arrived — the display is unpowered, unflashed, or A/B is swapped");
    Serial.printf("    announcements held %u, dropped %lu\n",
                  (unsigned)annCount, (unsigned long)annDropped);
    Serial.printf("    replies per received turn high-water %u, overruns %lu\n",
                  (unsigned)j9TurnReplyHighWater,
                  (unsigned long)j9TurnReplyOverruns);
    Serial.printf("    flavor duplicate requests %lu, invalid requests %lu\n",
                  (unsigned long)enclosureFlavorDuplicates,
                  (unsigned long)enclosureFlavorInvalid);
    Serial.printf("    echo swallowed %u, outstanding %u, high-water %u, desyncs %u\n",
                  (unsigned)j9Stream.echoSwallowed(), (unsigned)j9Stream.echoOutstanding(),
                  (unsigned)j9Stream.echoHighWater(), (unsigned)j9Stream.echoDesyncs());
    if (j9Stream.echoDesyncs())
        Serial.println("    a desync is a frame both ends talked over — the count rising under load\n"
                       "    is the pair colliding, not the framer");
}
