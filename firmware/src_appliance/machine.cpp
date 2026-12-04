#include <Arduino.h>

#include "flavor.h"
#include "foam_health_policy.h"
#include "foam_store.h"
#include "leak_policy.h"
#include "leak_sensor.h"
#include "leak_store.h"
#include "machine.h"
#include "cold_policy.h"
#include "machine_policy.h"
#include "onewire.h"
#include "pcba_expanders.h"
#include "pins.h"
#include "pour_policy.h"
#include "recorder.h"
#include "refill_policy.h"
#include "refill_store.h"
#include "rtc.h"
#include "move_policy.h"
#include "sweep_policy.h"
#include "sweep_store.h"
#include "tube_care_policy.h"
#include "tube_care_store.h"
#include "proto_msg.h"
#include "sound.h"

void (*machineOnPrimeState)(uint8_t, uint8_t, uint32_t) = nullptr;
void (*machineOnPumpDone)(uint8_t) = nullptr;
void (*machineOnFillState)(const MachineFillState &) = nullptr;
void (*machineOnCleanState)(const MachineCleanState &) = nullptr;
void (*machineOnAirState)(const MachineAirState &) = nullptr;

static_assert(PRIME_TICK_MS == machine_policy::kPrimeTickPeriodMs,
              "prime tick period must match machine policy");
static_assert(PRIME_TICK_GRACE_MS == machine_policy::kPrimeTickGraceMs,
              "prime tick grace must match machine policy");
static_assert(PRIME_MAX_MS == machine_policy::kPumpRunCeilingMs,
              "pump ceiling must match machine policy");
static_assert(PRIME_SESSION_OFF == static_cast<uint8_t>(machine_policy::PrimeSessionPhase::Off),
              "prime session phase drift: off");
static_assert(PRIME_SESSION_READY == static_cast<uint8_t>(machine_policy::PrimeSessionPhase::Ready),
              "prime session phase drift: ready");
static_assert(PRIME_SESSION_RUNNING == static_cast<uint8_t>(machine_policy::PrimeSessionPhase::Running),
              "prime session phase drift: running");
static_assert(PRIME_OWNER_NONE == static_cast<uint8_t>(machine_policy::PrimeSessionOwner::None),
              "prime session owner drift: none");
static_assert(PRIME_OWNER_ENCLOSURE ==
                  static_cast<uint8_t>(machine_policy::PrimeSessionOwner::Enclosure),
              "prime session owner drift: enclosure");
static_assert(PRIME_OWNER_FAUCET == static_cast<uint8_t>(machine_policy::PrimeSessionOwner::Faucet),
              "prime session owner drift: faucet");
static_assert(PRIME_OUTCOME_CANCELED ==
                  static_cast<uint8_t>(machine_policy::PrimeSessionOutcome::Canceled),
              "prime session outcome drift: canceled");
static_assert(PRIME_OUTCOME_LEASE_EXPIRED ==
                  static_cast<uint8_t>(machine_policy::PrimeSessionOutcome::LeaseExpired),
              "prime session outcome drift: lease expired");
static_assert(LEAK_ST_UNKNOWN == static_cast<uint8_t>(machine_policy::LeakState::Unknown),
              "leak state drift: unknown");
static_assert(LEAK_ST_DRY == static_cast<uint8_t>(machine_policy::LeakState::Dry),
              "leak state drift: dry");
static_assert(LEAK_ST_LEAK == static_cast<uint8_t>(machine_policy::LeakState::Leak),
              "leak state drift: leak");
static_assert(LEAK_ST_DEEP_FLOOD == static_cast<uint8_t>(machine_policy::LeakState::DeepFlood),
              "leak state drift: deep flood");
static_assert(LEAK_ST_SENSOR_FAULT == static_cast<uint8_t>(machine_policy::LeakState::SensorFault),
              "leak state drift: sensor fault");
static_assert(FOAM_ST_CALIBRATING == static_cast<uint8_t>(machine_policy::FoamStatus::Calibrating),
              "foam status drift: calibrating");
static_assert(FOAM_ST_HEALTHY == static_cast<uint8_t>(machine_policy::FoamStatus::Healthy),
              "foam status drift: healthy");
static_assert(FOAM_ST_DEGRADED == static_cast<uint8_t>(machine_policy::FoamStatus::Degraded),
              "foam status drift: degraded");

// ── The two flavor pumps ──────────────────────────────────────────────────
struct PumpChannel { const char *who; int pin; const char *driver; const char *j13; };
static const PumpChannel kPump[2] = {
    {"A", PIN_PUMP_A, "U11", "AM1 + AM2 (the two WEST pins)"},
    {"B", PIN_PUMP_B, "U12", "BM1 + BM2 (the two EAST pins)"},
};

// The move (machine_policy::Move) stands with the sweep, further down. While the machine is
// moving nothing that would move liquid begins, and the level it reports says what the move
// has seen of the carbonator's float.
static bool movingNow();
static bool movingBelowLow();

// ── State ─────────────────────────────────────────────────────────────────
static MachineState  state       = ST_IDLE;
static PumpHold      hold        = HOLD_PRIME;
static uint8_t       channelNow  = 0;
static machine_policy::PumpTimer pumpTimer;
static machine_policy::PrimeSession primeSession;
static bool primeRunUsesSession = false;
static bool primeEventUsesSession = false;
static bool primeIoFaulted = false;
static uint32_t primeFaultElapsedMs = 0;
static uint32_t primeLastReedMs = 0;

static uint32_t pumpingElapsedNow(uint32_t now) {
    return hold == HOLD_PRIME && primeIoFaulted
        ? primeFaultElapsedMs : pumpTimer.elapsedMs(now);
}

// Everything that reaches a load. Parked as inputs, which is dark: a DRV8870
// IN1 coasts on the driver's own pull-down and a Teyleten opto with no drive
// holds its relay open. The park survives a brownout reset, so a board that
// resets mid-pour comes back with nothing energized.
//
// IO13 is not in this list. It reaches a load too — U8's ~100 mA coil through
// Q1 — but a sound is a sequence in time rather than a level, so it needs a
// service loop of its own; lib/sound owns that pin end to end and is the only
// thing that writes it. soundBegin() below parks it before anything else runs.
static const int kActuators[] = {
    PIN_RELAY_COMPRESSOR, PIN_RELAY_REFILL, PIN_PUMP_A, PIN_PUMP_B,
};

// ── One write to the expanders, carrying the fan ──────────────────────────
// MANIFOLD B's condenser-fan bit shares its write with every valve, and
// `apply` is absolute: a plan that leaves the fan out turns it off. The cold
// loop owns the fan and every other operation writes its valves through here,
// so a valve change during a compressor run does not stop the condenser.
static bool condenserFanOn = false;

static bool applyOutputs(machine_policy::ValveMask valves) {
    const bool fan = condenserFanOn && !machineLeakTripped();
    return pcba::expanders().apply(pcba::ExpanderOutputs(valves, fan));
}

// Readings injected from the console. The loops below run for real against
// them; only the reading at the top is invented.
static bool  simThermalOn = false;
static float simTankC = 0.0f, simCoilC = 0.0f;
static bool  simTankValid = false, simCoilValid = false;
static bool  simReedsOn = false;
static bool  simCarbLow = false, simCarbHigh = false;

static void refillStop(const char *why, machine_log::RefillEnd end, uint32_t now);
static bool leakAlarmSounding();
static void foamNoteDisturbance();
static void foamObserveCold(uint32_t now, machine_policy::ColdState prev,
                            machine_policy::ColdState next, float tankC, bool tankValid);
static void unexplainedOnDispense(uint32_t pulses);
static bool unexplainedOnRefillStart(bool cloTriggered, uint32_t now);
static void unexplainedOnRefillComplete();
static void unexplainedDisarm();
static void leakService(uint32_t now);
static void recircBeforeFaultPark();
static void recircAbortImmediate(uint32_t now);
static void tubeCareNoteActivity(uint8_t channel);
static void tubeWearFlush(uint8_t channel, uint32_t now);
static void tubeWearObserve(uint8_t channel, uint8_t closedMask, machine_policy::LevelMotion dir);
static void tubeWearOnReeds(uint8_t channel, uint8_t closedMask, uint32_t now);
static void tubeWearDisturb(uint8_t channel);
static void tubeCarePersist();
static void tubeCareService(uint32_t now);

// ── Indicators ────────────────────────────────────────────────────────────
// ERR hangs off 3V3, so LOW lights it; RUN and ACT run to GND and light HIGH.
static void led(int pin, bool on) { digitalWrite(pin, pin == PIN_LED_ERR ? !on : on); }

// RUN is a boot strap, so it lives parked on its internal pull-down and each
// beat is a brief excursion out and straight back — a reset landing between
// beats finds MTDI already where the 3.3 V flash setting wants it.
static const unsigned long BEAT_ON_MS     = 30;
static const unsigned long BEAT_PERIOD_MS = 2000;

// ── The sound of a hold ───────────────────────────────────────────────────
// A prime is the one thing in this machine a person does by holding still, and
// the pump is loud enough that "is it running" answers itself. What the noise
// does NOT answer is how long you have been holding — and the pad has a ceiling,
// so that is the thing worth hearing.
//
// So the pitch is the progress bar. Once a second the hold speaks a short note,
// low at the start and climbing toward SOUND_RESONANCE_HZ as the ceiling nears —
// which is also where this diaphragm is loudest, so it grows more present as well
// as higher without anything having to get faster or louder to say so. It stays a
// tick rather than a tone: a tone held under a running pump for a minute is a
// thing people learn to hate, and it would mask the pump's own note besides.
static const unsigned long HOLD_NOTE_MS     = 1000;   // one reading per second
static const int           HOLD_NOTE_LEN_MS = 18;
static const int           HOLD_NOTE_DUTY   = 12;     // ~9 dB under the alarm; under the pump too
static const int           HOLD_HZ_LO       = 2200;
static const int           HOLD_HZ_HI       = 4200;

static unsigned long lastHoldNoteMs = 0;

static void holdNote(unsigned long elapsedMs) {
    uint32_t span = PRIME_MAX_MS ? PRIME_MAX_MS : 1;
    if (elapsedMs > span) elapsedMs = span;
    int hz = HOLD_HZ_LO + (int)((int64_t)(HOLD_HZ_HI - HOLD_HZ_LO) * elapsedMs / span);
    soundPlayNote((uint16_t)hz, HOLD_NOTE_LEN_MS, HOLD_NOTE_DUTY);
}

static void parkStraps() {
    pinMode(PIN_LED_RUN, INPUT_PULLDOWN);
    pinMode(PIN_LED_ERR, INPUT_PULLUP);
}

static void heartbeat() {
    static unsigned long lastBeat = 0, beatEnds = 0;
    if (beatEnds) {
        if (millis() >= beatEnds) { pinMode(PIN_LED_RUN, INPUT_PULLDOWN); beatEnds = 0; }
    } else if (millis() - lastBeat >= BEAT_PERIOD_MS) {
        lastBeat = millis();
        pinMode(PIN_LED_RUN, OUTPUT);
        led(PIN_LED_RUN, true);
        beatEnds = lastBeat + BEAT_ON_MS;
    }
}

// ── The record ────────────────────────────────────────────────────────────
// Every ending below is noted to recorder.h as it happens: what ran, for how long and how
// it ended. A temperature goes into an entry as tenths of a degree.
static int16_t tenths(float c, bool valid) {
    if (!valid) return machine_log::kNoTemp;
    const float t = c * 10.0f;
    return (int16_t)(t < 0 ? t - 0.5f : t + 0.5f);
}

static uint8_t opEnd(machine_log::OpEnd end) { return static_cast<uint8_t>(end); }

// A condition that can chatter — a comparator sitting on its threshold, a probe that answers
// every other time — is noted when it first changes and then no oftener than this, each
// entry carrying how many changes it stands for. The ring keeps months only while a bad
// sensor cannot fill it in a day.
static const uint32_t kNoteGapMs = 10UL * 60UL * 1000UL;

struct NoteGate {
    bool     noted;
    uint32_t notedMs;
    uint32_t changes;
};

static bool noteDue(NoteGate &gate, uint32_t now) {
    if (!gate.changes) return false;
    if (gate.noted && now - gate.notedMs < kNoteGapMs) return false;
    gate.noted   = true;
    gate.notedMs = now;
    return true;
}

// ── The gas watch ─────────────────────────────────────────────────────────
// U15 already holds the compressor off a gas trip in hardware, with no firmware
// in the path — that interlock is the safety, and this is not it. This is the
// part a person needs: the trip made audible, so a leak in an empty kitchen is
// heard from another room.
//
// The MQ-6's LM393 output arrives divided to ~3.0 V through R3/R4. A trip has to
// hold GAS_SETTLE_MS to count, which keeps a comparator sitting on its threshold
// from chattering the alarm; clearing is held the same way. With no sensor fitted
// the divider reads near zero and nothing ever asserts.
static const int      GAS_TRIP_MV   = 1500;
static const uint32_t GAS_SETTLE_MS = 500;

static bool          gasTrip     = false;
static bool          gasRaw      = false;
static unsigned long gasChanged  = 0;
static NoteGate      gasGate     = {};

static void gasService() {
    bool raw = analogReadMilliVolts(PIN_GAS_DOUT) > GAS_TRIP_MV;
    if (raw != gasRaw) { gasRaw = raw; gasChanged = millis(); }
    if (raw != gasTrip && millis() - gasChanged >= GAS_SETTLE_MS) {
        gasTrip = raw;
        gasGate.changes++;
        if (gasTrip) {
            Serial.println("\n[machine] GAS TRIP — MQ-6 comparator asserted, alarm sounding");
            soundPlay(SND_ALARM);
        } else {
            Serial.println("\n[machine] gas clear");
            if (soundPlaying() == SND_ALARM && !leakAlarmSounding()) soundStop();
        }
    }
    // The alarm loops forever, so re-asserting it costs nothing and covers a
    // soundStop() from anywhere else while the condition still stands.
    if (gasTrip) soundPlay(SND_ALARM);
    if (noteDue(gasGate, millis())) {
        recorderNote(machine_log::Kind::Gas, gasTrip ? 1 : 0, gasGate.changes);
        gasGate.changes = 0;
    }
}

bool machineGasTripped() { return gasTrip; }

bool machineIoReady() {
    return pcba::expanders().initialized();
}

const char *machineIoFaultName(uint8_t fault) {
    switch (static_cast<pcba::Fault>(fault)) {
        case pcba::Fault::None:              return "none";
        case pcba::Fault::NotInitialized:    return "not initialized";
        case pcba::Fault::InvalidOutputPlan: return "invalid output plan";
        case pcba::Fault::BusBeginFailed:    return "bus begin";
        case pcba::Fault::BusWriteFailed:    return "bus write";
        case pcba::Fault::BusReadFailed:     return "bus read";
        case pcba::Fault::RegisterMismatch:  return "register mismatch";
        default:                             return "unknown";
    }
}

bool machineReadIoStatus(MachineIoStatus &status) {
    status = {};

    pcba::Health health;
    const bool healthOk = pcba::expanders().readHealth(health);
    status.initialized = health.initialized;
    status.configurationVerified = health.configurationVerified;
    status.outputsMatchPlan = health.outputsMatchPlan;
    status.outputsKnownParked = health.outputsKnownParked;
    status.fault = static_cast<uint8_t>(health.lastFault);
    status.faultAddress = health.faultAddress;
    status.faultRegister = health.faultRegister;
    status.outputLatchA20 = health.devices[0].olatA;
    status.outputLatchA21 = health.devices[1].olatA;
    status.pullupsB20 = health.devices[0].gppuB;
    status.pullupsB21 = health.devices[1].gppuB;
    if (!healthOk) return false;

    pcba::ReedSnapshot reeds;
    if (!pcba::expanders().readReeds(reeds)) {
        status.initialized = pcba::expanders().initialized();
        status.outputsKnownParked = pcba::expanders().outputsKnownParked();
        status.fault = static_cast<uint8_t>(pcba::expanders().lastFault());
        status.faultAddress = pcba::expanders().lastFaultAddress();
        status.faultRegister = pcba::expanders().lastFaultRegister();
        return false;
    }

    status.reedsValid = true;
    status.rawReedsA = reeds.rawReservoirAPortB;
    status.rawReedsB = reeds.rawReservoirBPortB;
    status.reservoirAClosedMask = reeds.reservoirAClosedMask;
    status.reservoirBClosedMask = reeds.reservoirBClosedMask;
    status.carbonatorLowClosed = reeds.carbonatorLowClosed;
    status.carbonatorHighClosed = reeds.carbonatorHighClosed;
    return true;
}

// ── The reeds, and the level they say ─────────────────────────────────────
// One read of both expanders serves everything that wants a reed: the fill,
// the clean and air cycles read through here every quarter second while they
// run, and the idle machine reads once a second so the glasses' gauges are
// never older than that. Each reading feeds the two level trackers with what
// the machine is doing to that reservoir at the time.
static const uint32_t kIdleReedPeriodMs = 1000;
static const uint32_t kReedFreshMs      = 5000;
static pcba::ReedSnapshot reedCache;
static bool     reedCacheValid = false;
static uint32_t reedCacheMs    = 0;
static uint32_t reedIdleMs     = 0;
static machine_policy::ReservoirLevel reservoirLevel[2];

static machine_policy::LevelMotion levelMotionFor(uint8_t channel);

static bool readReeds() {
    pcba::ReedSnapshot reeds;
    if (!pcba::expanders().readReeds(reeds)) {
        reedCacheValid = false;
        return false;
    }
    reedCache      = reeds;
    reedCacheValid = true;
    reedCacheMs    = millis();
    reservoirLevel[0].observe(reeds.reservoirAClosedMask, levelMotionFor(0));
    reservoirLevel[1].observe(reeds.reservoirBClosedMask, levelMotionFor(1));
    for (uint8_t ch = 0; ch < machine_policy::kTubeCareChannels; ++ch) {
        tubeWearOnReeds(ch, ch == 0 ? reeds.reservoirAClosedMask : reeds.reservoirBClosedMask, reedCacheMs);
    }
    return true;
}

static uint8_t reedMaskFor(uint8_t channel) {
    return channel == PUMP_CHANNEL_A ? reedCache.reservoirAClosedMask : reedCache.reservoirBClosedMask;
}

static void reedIdleService(uint32_t now) {
    if ((state != ST_IDLE && state != ST_POURING) || !pcba::expanders().initialized()) return;
    if (now - reedIdleMs < kIdleReedPeriodMs) return;
    reedIdleMs = now;
    readReeds();
}

void machineLevels(MachineLevels &l) {
    l.valid    = reedCacheValid && (uint32_t)(millis() - reedCacheMs) < kReedFreshMs;
    if (simReedsOn) l.valid = true;
    l.reeds[0] = reedCache.reservoirAClosedMask;
    l.reeds[1] = reedCache.reservoirBClosedMask;
    l.level[0] = reservoirLevel[0].segments();
    l.level[1] = reservoirLevel[1].segments();
    l.carbLow  = simReedsOn ? simCarbLow  : reedCache.carbonatorLowClosed;
    l.carbHigh = simReedsOn ? simCarbHigh : reedCache.carbonatorHighClosed;
    l.carbBelow = movingBelowLow();
}

// ── The pump, driven from nowhere but here ────────────────────────────────
// A pour parks its pump between bursts and again as its path closes, so a park often finds
// the pin already parked. LEDC is asked to let go only of a pin it holds.
static bool pumpAttached[2] = {false, false};
static machine_policy::LevelMotion pumpWearDir[2] = {
    machine_policy::LevelMotion::Still,
    machine_policy::LevelMotion::Still,
};
static uint32_t pumpWearStartMs[2] = {0, 0};

static bool pumpDrive(uint8_t channel,
                      machine_policy::LevelMotion wearDir = machine_policy::LevelMotion::Still) {
    const uint8_t ch = channel & 1;
    if (!ledcAttach(kPump[ch].pin, PUMP_PWM_HZ, PUMP_PWM_BITS)) {
        pumpAttached[ch] = false;
        pumpWearDir[ch]  = machine_policy::LevelMotion::Still;
        pinMode(kPump[ch].pin, INPUT);   // back to the park
        return false;
    }
    pumpAttached[ch]    = true;
    pumpWearDir[ch]     = wearDir;
    pumpWearStartMs[ch] = millis();
    ledcWrite(kPump[ch].pin, 255);       // full duty
    if (state != ST_RECIRC) tubeCareNoteActivity(ch);
    if (wearDir != machine_policy::LevelMotion::Still && reedCacheValid) {
        tubeWearObserve(ch, reedMaskFor(ch), wearDir);
    }
    return true;
}

static void pumpPark(uint8_t channel) {
    const uint8_t ch = channel & 1;
    tubeWearFlush(ch, millis());
    pumpWearDir[ch] = machine_policy::LevelMotion::Still;
    if (pumpAttached[ch]) {
        ledcWrite(kPump[ch].pin, 0);
        ledcDetach(kPump[ch].pin);
        pumpAttached[ch] = false;
    }
    pinMode(kPump[ch].pin, INPUT);       // back to the boot parking
}

static void cleanBeforeFaultPark();

// Expander faults park valves inside the driver, including faults discovered
// by a console health read or the cold loop. Stop Prime, cleaning, and
// recirculation motors first, without another bus call; machineService publishes the ending.
static void wetPumpBeforeFaultPark() {
    cleanBeforeFaultPark();
    recircBeforeFaultPark();
    if (state != ST_PUMPING || hold != HOLD_PRIME) return;
    if (!primeIoFaulted) primeFaultElapsedMs = pumpTimer.elapsedMs(millis());
    primeIoFaulted = true;
    pumpPark(channelNow);
}

static const char *primeStateName(uint8_t s) {
    switch (s) {
        case PRIME_RUNNING: return "running";
        case PRIME_STOPPED: return "stopped";
        case PRIME_TIMEOUT: return "tick timeout";
        case PRIME_LIMIT:   return "ceiling";
        default:            return "refused";
    }
}

static machine_policy::PrimeSessionOwner primeOwner(MachinePrimeSource source) {
    return source == MACHINE_PRIME_FAUCET
        ? machine_policy::PrimeSessionOwner::Faucet
        : machine_policy::PrimeSessionOwner::Enclosure;
}

static machine_policy::PrimeSessionOutcome primeOutcome(uint8_t state) {
    switch (state) {
        case PRIME_STOPPED: return machine_policy::PrimeSessionOutcome::Stopped;
        case PRIME_TIMEOUT: return machine_policy::PrimeSessionOutcome::Timeout;
        case PRIME_LIMIT:   return machine_policy::PrimeSessionOutcome::Limit;
        default:            return machine_policy::PrimeSessionOutcome::Refused;
    }
}

static machine_log::OpEnd primeEnd(uint8_t state) {
    switch (state) {
        case PRIME_STOPPED: return machine_log::OpEnd::Stopped;
        case PRIME_TIMEOUT: return machine_log::OpEnd::Timeout;
        case PRIME_LIMIT:   return machine_log::OpEnd::Limit;
        default:            return machine_log::OpEnd::Refused;
    }
}

static void announce(uint8_t primeState, uint8_t channel, uint32_t ms) {
    Serial.printf("\n[machine] pump %s %s after %lu ms\n",
                  kPump[channel & 1].who, primeStateName(primeState), (unsigned long)ms);
    if (machineOnPrimeState) machineOnPrimeState(primeState, channel, ms);
}

// Every exit from ST_PUMPING runs through here. A timer service consumes its
// terminal event, so that path supplies the elapsed time captured just before
// service; an explicit stop captures it here.
static void endPumping(uint8_t primeState, uint32_t ran) {
    if (state != ST_PUMPING) return;
    uint8_t  ch  = channelNow;
    PumpHold why = hold;
    const bool sessionRun = primeRunUsesSession;
    if (why == HOLD_PRIME && primeIoFaulted) ran = primeFaultElapsedMs;

    pumpTimer.stop();
    pumpPark(ch);
    if (why == HOLD_PRIME) {
        // A fault has already stopped the pump and attempted its valve park.
        // Preserve that driver's fault details when its park was verified.
        if (primeIoFaulted || !pcba::expanders().initialized()) {
            primeState = PRIME_REFUSED;
            if (!pcba::expanders().outputsKnownParked()) pcba::expanders().parkAll();
        } else if (!applyOutputs(0)) {
            primeState = PRIME_REFUSED;
            if (!pcba::expanders().outputsKnownParked()) pcba::expanders().parkAll();
        }
        primeIoFaulted = false;
    }
    led(PIN_LED_ACT, false);
    state = ST_IDLE;
    recorderNote(machine_log::Kind::Prime,
                 machine_log::detailOf(ch, opEnd(why == HOLD_PRIME ? primeEnd(primeState)
                                                                   : machine_log::OpEnd::Done)),
                 ran);

    if (why == HOLD_PRIME) {
        primeSession.pumpStopped(primeOutcome(primeState), ran);
        // The mirror of the engage. A finger that MEANT to lift already knows, but
        // one that slid off the pad does not — PRESS_LOST ends a hold exactly as a
        // lift does, and a pump spinning down sounds the same either way.
        // Machine-decided endings get the fault pattern: the display stopped
        // answering, the ceiling arrived, or the run became unsafe.
        if (primeState == PRIME_TIMEOUT || primeState == PRIME_LIMIT ||
            primeState == PRIME_REFUSED) soundPlay(SND_FAULT);
        else                                                          soundPlay(SND_RELEASE);
        primeEventUsesSession = sessionRun;
        announce(primeState, ch, ran);
        primeEventUsesSession = false;
        primeRunUsesSession = false;
    } else {
        Serial.printf("\n[machine] pump %s done after %lu ms\n", kPump[ch].who, (unsigned long)ran);
        soundPlay(SND_CHIME);
        if (machineOnPumpDone) machineOnPumpDone(ch);
    }
}

static void endPumping(uint8_t primeState) {
    endPumping(primeState, pumpingElapsedNow(millis()));
}

static void primeSafetyService(uint32_t now) {
    if (state != ST_PUMPING || hold != HOLD_PRIME) return;
    if (primeIoFaulted || machineGasTripped() || machineLeakTripped() ||
        !pcba::expanders().initialized()) {
        endPumping(PRIME_REFUSED);
        return;
    }
    // Prime draws from a reservoir, so refresh its level and exercise the
    // same reed/I/O fault path as the other operations that move a level.
    if (now - primeLastReedMs >= machine_policy::kFillReedPeriodMs) {
        primeLastReedMs = now;
        if (!readReeds()) endPumping(PRIME_REFUSED);
    }
}

// ── The funnel fill ───────────────────────────────────────────────────────
// Three valves and one pump: the channel's funnel path, held open while its
// head draws what was poured down into the reservoir. The plan is the
// topology's own (machine_policy::fillOperation), the clock and the reservoir's
// reeds decide the end (machine_policy::fillShouldEnd), and the pump stops a
// dwell before its valves close.
static uint8_t  fillChannel    = 0;
static uint8_t  fillOutcome    = FILL_OUTCOME_NONE;
static uint8_t  fillReeds      = 0xFF;
static uint32_t fillStartMs    = 0;
static uint32_t fillPlannedMs  = machine_policy::kFillPlannedMs;
static uint32_t fillElapsedMs  = 0;   // final, once the draw has ended
static uint32_t fillLastReedMs = 0;
static uint32_t fillParkAtMs   = 0;   // nonzero: the pump is off and the valves close then
static bool     fillDrawing    = false;

static uint32_t fillElapsedNow(uint32_t now) {
    return fillDrawing ? now - fillStartMs : fillElapsedMs;
}

static void fillAnnounce(uint32_t now) {
    MachineFillState st;
    st.phase     = state == ST_FILLING ? FILL_PHASE_RUNNING : FILL_PHASE_OFF;
    st.channel   = fillChannel;
    st.outcome   = state == ST_FILLING ? FILL_OUTCOME_NONE : fillOutcome;
    st.elapsedMs = fillElapsedNow(now);
    st.plannedMs = fillPlannedMs;
    st.reeds     = fillReeds;
    if (machineOnFillState) machineOnFillState(st);
}

static const char *fillOutcomeName(uint8_t outcome) {
    switch (outcome) {
        case FILL_OUTCOME_DONE:    return "drew its planned time";
        case FILL_OUTCOME_FULL:    return "the reservoir is full";
        case FILL_OUTCOME_STOPPED: return "stopped on request";
        case FILL_OUTCOME_BUSY:    return "refused — busy";
        case FILL_OUTCOME_NO_IO:   return "refused — expanders unverified";
        case FILL_OUTCOME_FAULT:   return "fault — everything parked";
        case FILL_OUTCOME_GAS:     return "gas alarm";
        default:                   return "none";
    }
}

// "B C F", off a logical mask.
static const char *valveNames(uint16_t mask, char *buf, size_t n) {
    size_t at = 0;
    for (uint8_t v = 0; v < machine_policy::kValveCount && at + 2 < n; v++) {
        if (!(mask & (1u << v))) continue;
        if (at) buf[at++] = ' ';
        buf[at++] = (char)('A' + v);
    }
    buf[at] = '\0';
    return at ? buf : "none";
}

static bool fillReadReeds() {
    if (!readReeds()) return false;
    fillReeds = reedMaskFor(fillChannel);
    return true;
}

// The pump stops now; the valves close after the dwell, from fillService().
static void fillEnd(uint8_t outcome, uint32_t now) {
    if (state != ST_FILLING || fillParkAtMs) return;
    fillElapsedMs = fillElapsedNow(now);
    if (fillDrawing) pumpPark(fillChannel);
    fillDrawing  = false;
    fillOutcome  = outcome;
    fillParkAtMs = now + machine_policy::kFillParkDwellMs;
    if (!fillParkAtMs) fillParkAtMs = 1;
}

// Everything off. The ending is announced from here, once nothing is energised.
static void fillParked() {
    // A fault has already parked the expanders and invalidated them; asking
    // again is harmless and keeps the one exit.
    if (!applyOutputs(0)) pcba::expanders().parkAll();
    fillParkAtMs = 0;
    led(PIN_LED_ACT, false);
    state = ST_IDLE;
    Serial.printf("\n[machine] fill %s: %s after %lu ms — valves closed\n",
                  kPump[fillChannel & 1].who, fillOutcomeName(fillOutcome),
                  (unsigned long)fillElapsedMs);
    machine_log::OpEnd end = machine_log::OpEnd::Other;
    switch (fillOutcome) {
        case FILL_OUTCOME_DONE:    end = machine_log::OpEnd::Done;    break;
        case FILL_OUTCOME_FULL:    end = machine_log::OpEnd::Full;    break;
        case FILL_OUTCOME_STOPPED: end = machine_log::OpEnd::Stopped; break;
        case FILL_OUTCOME_FAULT:   end = machine_log::OpEnd::Fault;   break;
        case FILL_OUTCOME_GAS:     end = machine_log::OpEnd::Gas;     break;
        default: break;
    }
    recorderNote(machine_log::Kind::Fill, machine_log::detailOf(fillChannel & 1, opEnd(end)),
                 fillElapsedMs);
    switch (fillOutcome) {
        case FILL_OUTCOME_DONE:
        case FILL_OUTCOME_FULL:    soundPlay(SND_CHIME); break;
        case FILL_OUTCOME_STOPPED: soundPlay(SND_ACK);   break;
        default:                   soundPlay(SND_FAULT); break;
    }
    fillAnnounce(millis());
}

static void fillService(uint32_t now) {
    if (state != ST_FILLING) return;
    if (fillParkAtMs) {
        if ((int32_t)(now - fillParkAtMs) >= 0) fillParked();
        return;
    }
    if (machineGasTripped()) { fillEnd(FILL_OUTCOME_GAS, now); return; }
    if (machineLeakTripped()) { fillEnd(FILL_OUTCOME_FAULT, now); return; }
    if (now - fillLastReedMs >= machine_policy::kFillReedPeriodMs) {
        fillLastReedMs = now;
        if (!fillReadReeds()) { fillEnd(FILL_OUTCOME_FAULT, now); return; }
    }
    switch (machine_policy::fillShouldEnd(fillElapsedNow(now), fillPlannedMs, fillReeds)) {
        case machine_policy::FillEnd::Full:    fillEnd(FILL_OUTCOME_FULL, now); break;
        case machine_policy::FillEnd::Planned: fillEnd(FILL_OUTCOME_DONE, now); break;
        case machine_policy::FillEnd::None:    break;
    }
}

bool machineFillBegin(uint8_t channel, uint32_t plannedMs) {
    const uint32_t now = millis();
    // A fill already drawing answers with itself; its channel is the refusal.
    if (state == ST_FILLING) { soundPlay(SND_REFUSE); fillAnnounce(now); return false; }

    uint8_t refusal = FILL_OUTCOME_NONE;
    if (channel > 1 || state != ST_IDLE || movingNow()) refusal = FILL_OUTCOME_BUSY;
    else if (machineGasTripped())                       refusal = FILL_OUTCOME_GAS;
    else if (machineLeakTripped())                      refusal = FILL_OUTCOME_FAULT;
    else if (!pcba::expanders().initialized())          refusal = FILL_OUTCOME_NO_IO;
    fillChannel   = channel & 1;
    fillPlannedMs = plannedMs ? plannedMs : machine_policy::kFillPlannedMs;
    fillElapsedMs = 0;
    fillReeds     = 0xFF;
    fillDrawing   = false;
    fillParkAtMs  = 0;
    if (refusal == FILL_OUTCOME_NONE && !fillReadReeds()) refusal = FILL_OUTCOME_FAULT;
    if (refusal == FILL_OUTCOME_NONE && (fillReeds & machine_policy::kReservoirReedFull))
        refusal = FILL_OUTCOME_FULL;   // nothing to draw into
    if (refusal != FILL_OUTCOME_NONE) {
        fillOutcome = refusal;
        Serial.printf("\n[machine] fill %s: %s\n", kPump[fillChannel].who, fillOutcomeName(refusal));
        soundPlay(SND_REFUSE);
        fillAnnounce(now);
        return false;
    }

    const machine_policy::ActuatorPlan plan =
        machine_policy::canonicalPlan(machine_policy::fillOperation(fillChannel));
    if (!machine_policy::isPlanSafe(plan, machine_policy::SafetyContext{false}) ||
        !applyOutputs(plan.valves)) {
        fillOutcome = FILL_OUTCOME_FAULT;
        Serial.printf("\n[machine] fill %s: the valves could not be opened — parked\n",
                      kPump[fillChannel].who);
        soundPlay(SND_FAULT);
        fillAnnounce(now);
        return false;
    }
    if (!pumpDrive(fillChannel)) {
        applyOutputs(0);
        fillOutcome = FILL_OUTCOME_BUSY;   // no LEDC channel free
        soundPlay(SND_REFUSE);
        fillAnnounce(now);
        return false;
    }

    fillStartMs    = now;
    fillLastReedMs = now;
    fillDrawing    = true;
    fillOutcome    = FILL_OUTCOME_NONE;
    state          = ST_FILLING;
    tubeWearDisturb(fillChannel);
    foamNoteDisturbance();
    led(PIN_LED_ACT, true);
    char names[24];
    Serial.printf("\n[machine] fill %s: valves %s open, pump %s drawing for %lu ms "
                  "(IO%d -> %s.IN1 -> J13.%s), reeds %02X\n",
                  kPump[fillChannel].who, valveNames(plan.valves, names, sizeof(names)),
                  kPump[fillChannel].who, (unsigned long)fillPlannedMs, kPump[fillChannel].pin,
                  kPump[fillChannel].driver, kPump[fillChannel].j13, fillReeds);
    soundPlay(SND_ACK);
    fillAnnounce(now);
    return true;
}

void machineFillStop() {
    if (state == ST_FILLING) fillEnd(FILL_OUTCOME_STOPPED, millis());
}

bool machineIsFilling() { return state == ST_FILLING; }

void machineReadFillState(MachineFillState &st) {
    const uint32_t now = millis();
    st.phase     = state == ST_FILLING ? FILL_PHASE_RUNNING : FILL_PHASE_OFF;
    st.channel   = fillChannel;
    st.outcome   = state == ST_FILLING ? FILL_OUTCOME_NONE : fillOutcome;
    st.elapsedMs = fillElapsedNow(now);
    st.plannedMs = fillPlannedMs;
    st.reeds     = fillReeds;
}

uint16_t machineValvesOpen() { return pcba::expanders().currentOutputs().valves; }

// ── The clean cycle ───────────────────────────────────────────────────────
// One topology state at a time. First the funnel — V-B, the channel's select
// and its flavor tube open, pump on — for its planned time; then, kCleanRounds
// times over, the channel's tap-water fill — V-A, its select and its return
// open, pump on — until the full reed closes, then its flush — its draw and
// its flavor tube open, pump on — until the empty reed has closed and the tail
// has drawn the line clear. Every step ends at its planned time as well
// (machine_policy::clean*ShouldEnd). Between steps the pump stops,
// the tap inlet closes immediately, and the other valves close after
// kCleanSettleMs lets the head coast down with its outlet open.
static uint8_t  cleanChannel        = 0;
static uint8_t  cleanOutcome        = CLEAN_OUTCOME_NONE;
static uint8_t  cleanRounds         = machine_policy::kCleanRounds;
static uint8_t  cleanStepIndex      = 0;      // machine_policy::cleanStepAt's count: 0 the funnel
static uint8_t  cleanReeds          = 0xFF;
static uint32_t cleanFunnelPlannedMs = machine_policy::kCleanFunnelPlannedMs;
static uint32_t cleanWaterPlannedMs = machine_policy::kCleanWaterFillPlannedMs;
static uint32_t cleanFlushPlannedMs = machine_policy::kCleanFlushPlannedMs;
static uint32_t cleanStepStartMs    = 0;
static uint32_t cleanStepPlannedMs  = 0;
static uint32_t cleanStepElapsedMs  = 0;      // final, once the step has ended
static uint32_t cleanLastReedMs     = 0;
static uint32_t cleanSettleAtMs     = 0;      // nonzero: the step is over, the valves close then
static uint8_t  cleanEndAfterSettle = CLEAN_OUTCOME_NONE;   // NONE: the next step follows the settle
static bool     cleanStepRunning    = false;
static bool     cleanPumpOn         = false;
static bool     cleanIoFaulted      = false;
static bool     cleanFillTimedOut   = false;
static uint32_t cleanEmptyClosedAtMs = UINT32_MAX;   // elapsed when the empty reed was first seen closed

static machine_policy::CleanStep cleanStepOf(uint8_t index) {
    return machine_policy::cleanStepAt(index);
}

static uint32_t cleanStepElapsedNow(uint32_t now) {
    return cleanStepRunning ? now - cleanStepStartMs : cleanStepElapsedMs;
}

static void cleanBeforeFaultPark() {
    if (state != ST_CLEANING) return;
    cleanStepElapsedMs = cleanStepElapsedNow(millis());
    cleanStepRunning = false;
    cleanIoFaulted = true;
    if (cleanPumpOn) pumpPark(cleanChannel);
    cleanPumpOn = false;
}

static void cleanFill(MachineCleanState &st, uint32_t now) {
    const bool running = state == ST_CLEANING;
    st.phase         = running ? CLEAN_PHASE_RUNNING : CLEAN_PHASE_OFF;
    st.channel       = cleanChannel;
    st.outcome       = running ? CLEAN_OUTCOME_NONE : cleanOutcome;
    st.step          = static_cast<uint8_t>(cleanStepOf(cleanStepIndex));
    st.round         = machine_policy::cleanRoundAt(cleanStepIndex);
    st.rounds        = cleanRounds;
    st.stepElapsedMs = cleanStepElapsedNow(now);
    st.stepPlannedMs = cleanStepPlannedMs;
    st.cycleLeftMs   = running
        ? machine_policy::cleanCycleLeftMs(cleanStepIndex, cleanRounds, st.stepElapsedMs,
                                           cleanStepPlannedMs, cleanWaterPlannedMs,
                                           cleanFlushPlannedMs)
        : 0;
    st.reeds         = cleanReeds;
}

static void cleanAnnounce(uint32_t now) {
    MachineCleanState st;
    cleanFill(st, now);
    if (machineOnCleanState) machineOnCleanState(st);
}

static const char *cleanOutcomeName(uint8_t outcome) {
    switch (outcome) {
        case CLEAN_OUTCOME_DONE:    return "every round ran";
        case CLEAN_OUTCOME_STOPPED: return "stopped on request";
        case CLEAN_OUTCOME_BUSY:    return "refused — busy";
        case CLEAN_OUTCOME_NO_IO:   return "refused — expanders unverified";
        case CLEAN_OUTCOME_FAULT:   return "fault — everything parked";
        case CLEAN_OUTCOME_GAS:     return "gas alarm";
        default:                    return "none";
    }
}

static const char *cleanStepName(uint8_t index) {
    switch (cleanStepOf(index)) {
        case machine_policy::CleanStep::Funnel: return "funnel";
        case machine_policy::CleanStep::Flush:  return "flush";
        default:                                return "water fill";
    }
}

// "the funnel", or "round 2 of 3, flush".
static const char *cleanStepWhere(uint8_t index, char *buf, size_t len) {
    if (cleanStepOf(index) == machine_policy::CleanStep::Funnel) return "the funnel";
    snprintf(buf, len, "round %u of %u, %s", (unsigned)machine_policy::cleanRoundAt(index),
             (unsigned)cleanRounds, cleanStepName(index));
    return buf;
}

static bool cleanReadReeds() {
    if (!readReeds()) return false;
    cleanReeds = reedMaskFor(cleanChannel);
    return true;
}

// Stop the pump and cut tap pressure now; leave the outlet open for coast-down.
// The remaining valves close after the settle, from cleanService().
// NONE ends only the step; anything else ends the cycle once the settle is over.
static void cleanStepEnd(uint8_t cycleOutcome, uint32_t now) {
    if (state != ST_CLEANING) return;
    if (cleanSettleAtMs) {
        // Already settling between steps: the cycle ends there instead of going on.
        if (cleanEndAfterSettle == CLEAN_OUTCOME_NONE) cleanEndAfterSettle = cycleOutcome;
        return;
    }
    cleanStepElapsedMs = cleanStepElapsedNow(now);
    if (cleanPumpOn) pumpPark(cleanChannel);
    cleanPumpOn        = false;
    cleanStepRunning   = false;
    if (!cleanIoFaulted && (machineValvesOpen() & machine_policy::valveBit(machine_policy::Valve::A)))
        applyOutputs(machineValvesOpen() & ~machine_policy::valveBit(machine_policy::Valve::A));
    cleanEndAfterSettle = cleanIoFaulted ? CLEAN_OUTCOME_FAULT : cycleOutcome;
    cleanSettleAtMs    = now + machine_policy::kCleanSettleMs;
    if (!cleanSettleAtMs) cleanSettleAtMs = 1;
}

// Everything off. The ending is announced from here, once nothing is energised.
static void cleanParked(uint8_t outcome) {
    cleanStepElapsedMs = cleanStepElapsedNow(millis());
    if (cleanPumpOn) pumpPark(cleanChannel);
    cleanPumpOn = false;
    cleanStepRunning = false;
    // Keep the original I/O fault when its emergency park was verified.
    if (cleanIoFaulted || !pcba::expanders().initialized()) {
        outcome = CLEAN_OUTCOME_FAULT;
        if (!pcba::expanders().outputsKnownParked()) pcba::expanders().parkAll();
    } else if (!applyOutputs(0)) {
        outcome = CLEAN_OUTCOME_FAULT;
        if (!pcba::expanders().outputsKnownParked()) pcba::expanders().parkAll();
    }
    cleanSettleAtMs = 0;
    cleanOutcome    = outcome;
    led(PIN_LED_ACT, false);
    state = ST_IDLE;
    char where[32];
    Serial.printf("\n[machine] clean %s: %s in %s — valves closed\n",
                  kPump[cleanChannel & 1].who, cleanOutcomeName(outcome),
                  cleanStepWhere(cleanStepIndex, where, sizeof(where)));
    machine_log::OpEnd end = machine_log::OpEnd::Other;
    switch (outcome) {
        case CLEAN_OUTCOME_DONE:    end = machine_log::OpEnd::Done;    break;
        case CLEAN_OUTCOME_STOPPED: end = machine_log::OpEnd::Stopped; break;
        case CLEAN_OUTCOME_FAULT:
            end = cleanFillTimedOut ? machine_log::OpEnd::Timeout : machine_log::OpEnd::Fault;
            break;
        case CLEAN_OUTCOME_GAS:     end = machine_log::OpEnd::Gas;     break;
        default: break;
    }
    cleanFillTimedOut = false;
    recorderNote(machine_log::Kind::Clean, machine_log::detailOf(cleanChannel & 1, opEnd(end)),
                 cleanStepIndex);
    switch (outcome) {
        case CLEAN_OUTCOME_DONE:    soundPlay(SND_CHIME); break;
        case CLEAN_OUTCOME_STOPPED: soundPlay(SND_ACK);   break;
        default:                    soundPlay(SND_FAULT); break;
    }
    cleanAnnounce(millis());
}

// The next step's valves open, then the selected channel's pump starts.
// False parks everything and ends the cycle as a fault.
static bool cleanStepBegin(uint32_t now) {
    const machine_policy::CleanStep step = cleanStepOf(cleanStepIndex);
    const machine_policy::ActuatorPlan plan =
        machine_policy::canonicalPlan(machine_policy::cleanOperation(cleanChannel, step));
    cleanStepPlannedMs   = step == machine_policy::CleanStep::Funnel ? cleanFunnelPlannedMs
                         : step == machine_policy::CleanStep::Flush  ? cleanFlushPlannedMs
                                                                     : cleanWaterPlannedMs;
    cleanStepStartMs     = now;
    cleanStepElapsedMs   = 0;
    cleanLastReedMs      = now;
    if (cleanIoFaulted || !pcba::expanders().initialized()) {
        cleanParked(CLEAN_OUTCOME_FAULT);
        return false;
    }
    if (machineGasTripped()) {
        cleanParked(CLEAN_OUTCOME_GAS);
        return false;
    }
    if (machineLeakTripped()) {
        cleanParked(CLEAN_OUTCOME_FAULT);
        return false;
    }
    if (step == machine_policy::CleanStep::WaterFill) {
        if (!cleanReadReeds()) { cleanParked(CLEAN_OUTCOME_FAULT); return false; }
        if (cleanReeds & machine_policy::kReservoirReedFull) {
            Serial.printf("\n[machine] clean %s: reservoir already full — skipping water fill\n",
                          kPump[cleanChannel].who);
            cleanStepRunning = true;
            cleanStepEnd(CLEAN_OUTCOME_NONE, now);
            cleanAnnounce(now);
            return true;
        }
    }
    if (!machine_policy::isPlanSafe(plan, machine_policy::SafetyContext{false}) ||
        !applyOutputs(plan.valves)) {
        Serial.printf("\n[machine] clean %s: the %s valves could not be opened — parked\n",
                      kPump[cleanChannel].who, cleanStepName(cleanStepIndex));
        cleanParked(CLEAN_OUTCOME_FAULT);
        return false;
    }
    const machine_policy::LevelMotion wearDir =
        step == machine_policy::CleanStep::WaterFill ? machine_policy::LevelMotion::Rising
        : step == machine_policy::CleanStep::Flush   ? machine_policy::LevelMotion::Falling
                                                     : machine_policy::LevelMotion::Still;
    if (plan.flavor_pumps && !pumpDrive(cleanChannel, wearDir)) {
        Serial.printf("\n[machine] clean %s: pump %s would not start — parked\n",
                      kPump[cleanChannel].who, kPump[cleanChannel].who);
        cleanParked(CLEAN_OUTCOME_FAULT);
        return false;
    }
    cleanPumpOn          = plan.flavor_pumps != 0;
    cleanStepRunning     = true;
    cleanEmptyClosedAtMs = (cleanReeds != 0xFF) && (cleanReeds & machine_policy::kReservoirReedEmpty)
                               ? 0 : UINT32_MAX;
    char names[24], where[32];
    Serial.printf("\n[machine] clean %s: %s — valves %s open, pump %s, "
                  "for %lu ms, reeds %02X\n",
                  kPump[cleanChannel].who, cleanStepWhere(cleanStepIndex, where, sizeof(where)),
                  valveNames(plan.valves, names, sizeof(names)),
                  cleanPumpOn ? "on" : "off", (unsigned long)cleanStepPlannedMs, cleanReeds);
    cleanAnnounce(now);
    return true;
}

// The settle is over: every valve closes, and the cycle ends or the next step
// begins.
static void cleanSettled(uint32_t now) {
    cleanSettleAtMs = 0;
    if (!applyOutputs(0)) {
        cleanParked(CLEAN_OUTCOME_FAULT);
        return;
    }
    if (cleanEndAfterSettle != CLEAN_OUTCOME_NONE) { cleanParked(cleanEndAfterSettle); return; }
    Serial.printf("\n[machine] clean %s: %s ended after %lu ms — valves closed\n",
                  kPump[cleanChannel].who, cleanStepName(cleanStepIndex),
                  (unsigned long)cleanStepElapsedMs);
    if (cleanStepIndex + 1 >= machine_policy::cleanSteps(cleanRounds)) {
        cleanParked(CLEAN_OUTCOME_DONE);
        return;
    }
    cleanStepIndex++;
    cleanStepBegin(now);
}

static void cleanService(uint32_t now) {
    if (state != ST_CLEANING) return;
    if (cleanIoFaulted || !pcba::expanders().initialized()) {
        cleanParked(CLEAN_OUTCOME_FAULT);
        return;
    }
    if (machineGasTripped()) cleanStepEnd(CLEAN_OUTCOME_GAS, now);
    else if (machineLeakTripped()) cleanStepEnd(CLEAN_OUTCOME_FAULT, now);
    if (cleanSettleAtMs) {
        if ((int32_t)(now - cleanSettleAtMs) >= 0) cleanSettled(now);
        return;
    }
    if (!cleanStepRunning) return;
    const uint32_t elapsed = cleanStepElapsedNow(now);
    if (now - cleanLastReedMs >= machine_policy::kCleanReedPeriodMs) {
        cleanLastReedMs = now;
        if (!cleanReadReeds()) { cleanParked(CLEAN_OUTCOME_FAULT); return; }
        if ((cleanReeds & machine_policy::kReservoirReedEmpty) && cleanEmptyClosedAtMs == UINT32_MAX)
            cleanEmptyClosedAtMs = elapsed;
    }
    machine_policy::CleanEnd end = machine_policy::CleanEnd::None;
    const machine_policy::CleanStep step = cleanStepOf(cleanStepIndex);
    if (step == machine_policy::CleanStep::Flush) {
        end = machine_policy::cleanFlushShouldEnd(elapsed, cleanStepPlannedMs, cleanEmptyClosedAtMs);
    } else if (step == machine_policy::CleanStep::WaterFill) {
        end = machine_policy::cleanWaterFillShouldEnd(elapsed, cleanStepPlannedMs, cleanReeds);
    } else if (elapsed >= cleanStepPlannedMs) {
        end = machine_policy::CleanEnd::Planned;
    }
    if (end != machine_policy::CleanEnd::None) {
        if (end == machine_policy::CleanEnd::Timeout) {
            cleanFillTimedOut = true;
            Serial.printf("\n[machine] clean %s: %s timed out after %lu ms without full reed — aborting cycle\n",
                          kPump[cleanChannel].who, cleanStepName(cleanStepIndex),
                          (unsigned long)elapsed);
            cleanStepEnd(CLEAN_OUTCOME_FAULT, now);
        } else {
            Serial.printf("\n[machine] clean %s: %s %s\n", kPump[cleanChannel].who,
                          cleanStepName(cleanStepIndex),
                          end == machine_policy::CleanEnd::Reed ? "ended on its reed"
                                                                : "ran its planned time");
            cleanStepEnd(CLEAN_OUTCOME_NONE, now);
        }
    }
}

bool machineCleanBegin(uint8_t channel, uint8_t rounds, uint32_t stepPlannedMs) {
    const uint32_t now = millis();
    // A cycle already running answers with itself; its channel is the refusal.
    if (state == ST_CLEANING) { soundPlay(SND_REFUSE); cleanAnnounce(now); return false; }

    uint8_t refusal = CLEAN_OUTCOME_NONE;
    if (channel > 1 || state != ST_IDLE || movingNow()) refusal = CLEAN_OUTCOME_BUSY;
    else if (machineGasTripped())                       refusal = CLEAN_OUTCOME_GAS;
    else if (machineLeakTripped())                      refusal = CLEAN_OUTCOME_FAULT;
    else if (!pcba::expanders().initialized())          refusal = CLEAN_OUTCOME_NO_IO;
    cleanChannel        = channel & 1;
    cleanRounds         = rounds ? rounds : machine_policy::kCleanRounds;
    cleanFunnelPlannedMs = stepPlannedMs ? stepPlannedMs : machine_policy::kCleanFunnelPlannedMs;
    cleanWaterPlannedMs = stepPlannedMs ? stepPlannedMs : machine_policy::kCleanWaterFillPlannedMs;
    cleanFlushPlannedMs = stepPlannedMs ? stepPlannedMs : machine_policy::kCleanFlushPlannedMs;
    cleanStepIndex      = 0;
    cleanStepPlannedMs  = cleanFunnelPlannedMs;
    cleanStepElapsedMs  = 0;
    cleanReeds          = 0xFF;
    cleanStepRunning    = false;
    cleanPumpOn         = false;
    cleanIoFaulted      = false;
    cleanFillTimedOut   = false;
    cleanSettleAtMs     = 0;
    cleanEndAfterSettle = CLEAN_OUTCOME_NONE;
    if (refusal == CLEAN_OUTCOME_NONE && !cleanReadReeds()) refusal = CLEAN_OUTCOME_FAULT;
    if (refusal != CLEAN_OUTCOME_NONE) {
        cleanOutcome = refusal;
        Serial.printf("\n[machine] clean %s: %s\n", kPump[cleanChannel].who, cleanOutcomeName(refusal));
        soundPlay(SND_REFUSE);
        cleanAnnounce(now);
        return false;
    }

    state = ST_CLEANING;
    foamNoteDisturbance();
    led(PIN_LED_ACT, true);
    cleanOutcome = CLEAN_OUTCOME_NONE;
    Serial.printf("\n[machine] clean %s: the funnel for %lu ms, then %u round%s, water fill %lu ms "
                  "and flush %lu ms each\n",
                  kPump[cleanChannel].who, (unsigned long)cleanFunnelPlannedMs,
                  (unsigned)cleanRounds, cleanRounds == 1 ? "" : "s",
                  (unsigned long)cleanWaterPlannedMs, (unsigned long)cleanFlushPlannedMs);
    if (!cleanStepBegin(now)) return false;
    soundPlay(SND_ACK);
    return true;
}

void machineCleanStop() {
    if (state == ST_CLEANING) cleanStepEnd(CLEAN_OUTCOME_STOPPED, millis());
}

bool machineIsCleaning() { return state == ST_CLEANING; }

void machineReadCleanState(MachineCleanState &st) { cleanFill(st, millis()); }

// ── The air cycles ────────────────────────────────────────────────────────
// The funnel open to air and a pump carrying it along the path, one topology
// state at a time (machine_policy::airOperation): Dry is In then Through on
// each channel in turn; Purge is In then Out on one. Every step runs its
// planned time; Out also ends on the empty reed plus the tail, the way a
// clean flush does. Between steps the pump stops and every valve is closed
// for kCleanSettleMs.
static uint8_t  airMode          = AIR_MODE_DRY;
static uint8_t  airChannel       = 0;     // the channel named on the request
static uint8_t  airOutcome       = AIR_OUTCOME_NONE;
static uint8_t  airStepIndex     = 0;
static uint8_t  airReeds         = 0xFF;
static uint32_t airStepCapMs     = 0;     // nonzero: the console's cap on every step
static uint32_t airStepStartMs   = 0;
static uint32_t airStepPlannedMs = 0;
static uint32_t airStepElapsedMs = 0;
static uint32_t airLastReedMs    = 0;
static uint32_t airSettleAtMs    = 0;
static uint8_t  airEndAfterSettle = AIR_OUTCOME_NONE;
static bool     airStepRunning   = false;
static bool     airPumpOn        = false;
static uint32_t airEmptyClosedAtMs = UINT32_MAX;

static machine_policy::AirMode airModeOf(uint8_t mode) {
    return mode == AIR_MODE_PURGE ? machine_policy::AirMode::Purge : machine_policy::AirMode::Dry;
}

static uint8_t airStepKind(uint8_t mode, uint8_t index) {
    if ((index & 1) == 0) return AIR_STEP_IN;
    return mode == AIR_MODE_PURGE ? AIR_STEP_OUT : AIR_STEP_THROUGH;
}

static const char *airStepName(uint8_t kind) {
    switch (kind) {
        case AIR_STEP_IN:      return "air in";
        case AIR_STEP_THROUGH: return "air through";
        default:               return "air out";
    }
}

static uint8_t airStepChannelNow() {
    return machine_policy::airStepChannel(airModeOf(airMode), airChannel, airStepIndex);
}

static uint32_t airStepElapsedNow(uint32_t now) {
    return airStepRunning ? now - airStepStartMs : airStepElapsedMs;
}

static uint32_t airPlannedFor(uint8_t index) {
    const uint32_t planned = machine_policy::airStepPlannedMs(airModeOf(airMode), index);
    return airStepCapMs && airStepCapMs < planned ? airStepCapMs : planned;
}

static void airFill(MachineAirState &st, uint32_t now) {
    const bool running = state == ST_AIRING;
    const machine_policy::AirMode m = airModeOf(airMode);
    st.phase         = running ? AIR_PHASE_RUNNING : AIR_PHASE_OFF;
    st.mode          = airMode;
    st.channel       = airStepChannelNow();
    st.outcome       = running ? AIR_OUTCOME_NONE : airOutcome;
    st.step          = airStepKind(airMode, airStepIndex);
    st.stepIndex     = airStepIndex;
    st.steps         = machine_policy::airSteps(m);
    st.stepElapsedMs = airStepElapsedNow(now);
    st.stepPlannedMs = airStepPlannedMs;
    // What is left counts every later step at its own planned time — capped
    // the way the running one is when the console named a cap.
    uint32_t left = 0;
    if (running) {
        left = st.stepElapsedMs >= airStepPlannedMs ? 0 : airStepPlannedMs - st.stepElapsedMs;
        for (uint8_t i = (uint8_t)(airStepIndex + 1); i < st.steps; i++) left += airPlannedFor(i);
    }
    st.cycleLeftMs   = left;
    st.reeds         = airReeds;
}

static void airAnnounce(uint32_t now) {
    MachineAirState st;
    airFill(st, now);
    if (machineOnAirState) machineOnAirState(st);
}

static const char *airOutcomeName(uint8_t outcome) {
    switch (outcome) {
        case AIR_OUTCOME_DONE:    return "every step ran";
        case AIR_OUTCOME_STOPPED: return "stopped on request";
        case AIR_OUTCOME_BUSY:    return "refused — busy";
        case AIR_OUTCOME_NO_IO:   return "refused — expanders unverified";
        case AIR_OUTCOME_FAULT:   return "fault — everything parked";
        case AIR_OUTCOME_GAS:     return "gas alarm";
        default:                  return "none";
    }
}

static bool airReadReeds() {
    if (!readReeds()) return false;
    airReeds = reedMaskFor(airStepChannelNow());
    return true;
}

static void airStepEnd(uint8_t cycleOutcome, uint32_t now) {
    if (state != ST_AIRING) return;
    if (airSettleAtMs) {
        if (airEndAfterSettle == AIR_OUTCOME_NONE) airEndAfterSettle = cycleOutcome;
        return;
    }
    airStepElapsedMs = airStepElapsedNow(now);
    if (airPumpOn) pumpPark(airStepChannelNow());
    airPumpOn         = false;
    airStepRunning    = false;
    airEndAfterSettle = cycleOutcome;
    airSettleAtMs     = now + machine_policy::kCleanSettleMs;
    if (!airSettleAtMs) airSettleAtMs = 1;
}

static void airParked(uint8_t outcome) {
    if (!applyOutputs(0)) pcba::expanders().parkAll();
    airSettleAtMs = 0;
    airOutcome    = outcome;
    led(PIN_LED_ACT, false);
    state = ST_IDLE;
    Serial.printf("\n[machine] %s: %s at step %u of %u, %s — valves closed\n",
                  airMode == AIR_MODE_PURGE ? "purge" : "dry", airOutcomeName(outcome),
                  (unsigned)(airStepIndex + 1),
                  (unsigned)machine_policy::airSteps(airModeOf(airMode)),
                  airStepName(airStepKind(airMode, airStepIndex)));
    machine_log::OpEnd end = machine_log::OpEnd::Other;
    switch (outcome) {
        case AIR_OUTCOME_DONE:    end = machine_log::OpEnd::Done;    break;
        case AIR_OUTCOME_STOPPED: end = machine_log::OpEnd::Stopped; break;
        case AIR_OUTCOME_FAULT:   end = machine_log::OpEnd::Fault;   break;
        case AIR_OUTCOME_GAS:     end = machine_log::OpEnd::Gas;     break;
        default: break;
    }
    recorderNote(machine_log::Kind::Air,
                 machine_log::detailOf(airMode == AIR_MODE_PURGE ? 1 : 0, opEnd(end)),
                 airStepIndex);
    switch (outcome) {
        case AIR_OUTCOME_DONE:    soundPlay(SND_CHIME); break;
        case AIR_OUTCOME_STOPPED: soundPlay(SND_ACK);   break;
        default:                  soundPlay(SND_FAULT); break;
    }
    airAnnounce(millis());
}

static bool airStepBegin(uint32_t now) {
    const machine_policy::AirMode m = airModeOf(airMode);
    const uint8_t ch = airStepChannelNow();
    const machine_policy::ActuatorPlan plan =
        machine_policy::canonicalPlan(machine_policy::airOperation(m, airChannel, airStepIndex));
    if (!machine_policy::isPlanSafe(plan, machine_policy::SafetyContext{false}) ||
        !applyOutputs(plan.valves)) {
        Serial.printf("\n[machine] %s: the valves could not be opened — parked\n",
                      airMode == AIR_MODE_PURGE ? "purge" : "dry");
        airParked(AIR_OUTCOME_FAULT);
        return false;
    }
    if (!pumpDrive(ch)) {
        Serial.printf("\n[machine] %s: pump %s would not start — parked\n",
                      airMode == AIR_MODE_PURGE ? "purge" : "dry", kPump[ch].who);
        airParked(AIR_OUTCOME_FAULT);
        return false;
    }
    tubeWearDisturb(ch);
    airPumpOn          = true;
    airStepPlannedMs   = airPlannedFor(airStepIndex);
    airStepStartMs     = now;
    airStepElapsedMs   = 0;
    airLastReedMs      = now;
    airStepRunning     = true;
    airEmptyClosedAtMs = (airReeds != 0xFF) && (airReeds & machine_policy::kReservoirReedEmpty)
                             ? 0 : UINT32_MAX;
    char names[24];
    Serial.printf("\n[machine] %s: step %u of %u, %s on %s — valves %s open, pump %s on, for %lu ms, reeds %02X\n",
                  airMode == AIR_MODE_PURGE ? "purge" : "dry", (unsigned)(airStepIndex + 1),
                  (unsigned)machine_policy::airSteps(m), airStepName(airStepKind(airMode, airStepIndex)),
                  kPump[ch].who, valveNames(plan.valves, names, sizeof(names)), kPump[ch].who,
                  (unsigned long)airStepPlannedMs, airReeds);
    airAnnounce(now);
    return true;
}

static void airSettled(uint32_t now) {
    airSettleAtMs = 0;
    if (!applyOutputs(0)) {
        pcba::expanders().parkAll();
        airParked(AIR_OUTCOME_FAULT);
        return;
    }
    if (airEndAfterSettle != AIR_OUTCOME_NONE) { airParked(airEndAfterSettle); return; }
    Serial.printf("\n[machine] %s: %s ended after %lu ms — valves closed\n",
                  airMode == AIR_MODE_PURGE ? "purge" : "dry",
                  airStepName(airStepKind(airMode, airStepIndex)), (unsigned long)airStepElapsedMs);
    if (airStepIndex + 1 >= machine_policy::airSteps(airModeOf(airMode))) {
        airParked(AIR_OUTCOME_DONE);
        return;
    }
    airStepIndex++;
    airReeds = 0xFF;   // the next step may be the other channel's reservoir
    if (!airReadReeds()) { airParked(AIR_OUTCOME_FAULT); return; }
    airStepBegin(now);
}

static void airService(uint32_t now) {
    if (state != ST_AIRING) return;
    if (airSettleAtMs) {
        if ((int32_t)(now - airSettleAtMs) >= 0) airSettled(now);
        return;
    }
    if (!airStepRunning) return;
    if (machineGasTripped()) { airStepEnd(AIR_OUTCOME_GAS, now); return; }
    if (machineLeakTripped()) { airStepEnd(AIR_OUTCOME_FAULT, now); return; }
    const uint32_t elapsed = airStepElapsedNow(now);
    if (now - airLastReedMs >= machine_policy::kCleanReedPeriodMs) {
        airLastReedMs = now;
        if (!airReadReeds()) { airStepEnd(AIR_OUTCOME_FAULT, now); return; }
        if ((airReeds & machine_policy::kReservoirReedEmpty) && airEmptyClosedAtMs == UINT32_MAX)
            airEmptyClosedAtMs = elapsed;
    }
    machine_policy::CleanEnd end = machine_policy::CleanEnd::None;
    if (machine_policy::airStepDrawsReservoir(airModeOf(airMode), airStepIndex)) {
        end = machine_policy::cleanFlushShouldEnd(elapsed, airStepPlannedMs, airEmptyClosedAtMs);
    } else if (elapsed >= airStepPlannedMs) {
        end = machine_policy::CleanEnd::Planned;
    }
    if (end != machine_policy::CleanEnd::None) {
        Serial.printf("\n[machine] %s: %s %s\n", airMode == AIR_MODE_PURGE ? "purge" : "dry",
                      airStepName(airStepKind(airMode, airStepIndex)),
                      end == machine_policy::CleanEnd::Reed ? "ended on its reed"
                                                            : "ran its planned time");
        airStepEnd(AIR_OUTCOME_NONE, now);
    }
}

bool machineAirBegin(uint8_t mode, uint8_t channel, uint32_t stepPlannedMs) {
    const uint32_t now = millis();
    if (state == ST_AIRING) { soundPlay(SND_REFUSE); airAnnounce(now); return false; }

    uint8_t refusal = AIR_OUTCOME_NONE;
    if (mode > AIR_MODE_PURGE || channel > 1 || state != ST_IDLE || movingNow())
        refusal = AIR_OUTCOME_BUSY;
    else if (machineGasTripped())              refusal = AIR_OUTCOME_GAS;
    else if (machineLeakTripped())             refusal = AIR_OUTCOME_FAULT;
    else if (!pcba::expanders().initialized()) refusal = AIR_OUTCOME_NO_IO;
    airMode           = mode > AIR_MODE_PURGE ? AIR_MODE_DRY : mode;
    airChannel        = channel & 1;
    airStepCapMs      = stepPlannedMs;
    airStepIndex      = 0;
    airStepPlannedMs  = airPlannedFor(0);
    airStepElapsedMs  = 0;
    airReeds          = 0xFF;
    airStepRunning    = false;
    airPumpOn         = false;
    airSettleAtMs     = 0;
    airEndAfterSettle = AIR_OUTCOME_NONE;
    if (refusal == AIR_OUTCOME_NONE && !airReadReeds()) refusal = AIR_OUTCOME_FAULT;
    if (refusal != AIR_OUTCOME_NONE) {
        airOutcome = refusal;
        Serial.printf("\n[machine] %s: %s\n", airMode == AIR_MODE_PURGE ? "purge" : "dry",
                      airOutcomeName(refusal));
        soundPlay(SND_REFUSE);
        airAnnounce(now);
        return false;
    }

    state = ST_AIRING;
    foamNoteDisturbance();
    led(PIN_LED_ACT, true);
    airOutcome = AIR_OUTCOME_NONE;
    Serial.printf("\n[machine] %s: %u steps, the funnel dry and open to air\n",
                  airMode == AIR_MODE_PURGE ? "purge" : "dry",
                  (unsigned)machine_policy::airSteps(airModeOf(airMode)));
    if (!airStepBegin(now)) return false;
    soundPlay(SND_ACK);
    return true;
}

void machineAirStop() {
    if (state == ST_AIRING) airStepEnd(AIR_OUTCOME_STOPPED, millis());
}

bool machineIsAiring() { return state == ST_AIRING; }

void machineReadAirState(MachineAirState &st) { airFill(st, millis()); }

// The carbonator's two reeds as the refill and the sweep read them: the console's, or the
// cache while it is fresh.
static machine_policy::RefillReading carbonatorReading() {
    machine_policy::RefillReading rd;
    if (simReedsOn) {
        rd.lowClosed  = simCarbLow;
        rd.highClosed = simCarbHigh;
        rd.valid      = true;
    } else {
        // Against the clock as it stands, not a pass's `now`: a read made in that pass took
        // time, so its stamp is later than `now`, and the difference the other way round is
        // not a small number.
        rd.valid      = reedCacheValid && (uint32_t)(millis() - reedCacheMs) < kReedFreshMs;
        rd.lowClosed  = reedCache.carbonatorLowClosed;
        rd.highClosed = reedCache.carbonatorHighClosed;
    }
    return rd;
}

// ── The sweep ─────────────────────────────────────────────────────────────
// A carbonator that was drained and opened owes a sweep before it is filled
// (machine_policy::Sweep). The sweep drives no load, so it stands beside `state` the way
// the cold loop does. While it is owed the refill's gate is shut and the meter's pulses
// are gas: pourService() hands each flow reading here and opens no pour on them.
static machine_policy::Sweep sweep;
static bool     sweepOwedKept = false;   // what the flash holds of sweep.owed()
static uint32_t sweepBeganMs  = 0;       // the first gas of the sweep that is owed; 0 before any
static uint32_t sweepDoneMs   = 0;       // when the glasses began saying Done; 0 once they have stopped
static uint32_t sweepNoteMs   = 0;
static bool     sweepNoFill   = false;   // forgotten with the lever down: its let-go asks for nothing

// How long both glasses go on saying a sweep is done after the lever is let go.
static const uint32_t kSweepDoneNoticeMs = 6000;

static void sweepKeep(bool owed) {
    if (owed == sweepOwedKept) return;
    sweepOwedKept = owed;
    sweepOwedSave(owed);
}

static void sweepRecord(machine_log::SweepEnd end, uint32_t now) {
    recorderNote(machine_log::Kind::Sweep, static_cast<uint8_t>(end),
                 sweepBeganMs ? now - sweepBeganMs : 0, sweep.pulses());
    sweepBeganMs = 0;
}

static void sweepSample(uint32_t pulses, uint32_t now) {
    if (sweepDoneMs && !sweep.owed() && now - sweepDoneMs >= kSweepDoneNoticeMs) sweepDoneMs = 0;
    if (!sweep.owed()) return;

    switch (sweep.sample(pulses)) {
        case machine_policy::SweepAction::Began:
            if (!sweepBeganMs) sweepBeganMs = now ? now : 1;
            sweepNoteMs = now;
            soundPlay(SND_ENGAGE);
            Serial.printf("\n[machine] sweep: gas is moving, from %u %%\n", (unsigned)sweep.percent());
            break;
        case machine_policy::SweepAction::Paused:
            soundPlay(SND_RELEASE);
            Serial.printf("\n[machine] sweep: the gas stopped at %u %% — still owed\n",
                          (unsigned)sweep.percent());
            break;
        case machine_policy::SweepAction::Done:
            Serial.printf("\n[machine] sweep done: %lu pulses — the first fill waits for the lever\n",
                          (unsigned long)sweep.pulses());
            sweepRecord(machine_log::SweepEnd::Done, now);
            sweepDoneMs = now ? now : 1;
            soundPlay(SND_CHIME);
            break;
        case machine_policy::SweepAction::Released:
            sweepKeep(false);
            if (sweepNoFill) {
                sweepNoFill = false;
                Serial.println("\n[machine] sweep: the lever is let go — nothing is asked for");
                break;
            }
            sweepDoneMs = now ? now : 1;
            Serial.println("\n[machine] sweep: the lever is let go — the first fill is asked for");
            machineRefillRequest();
            break;
        case machine_policy::SweepAction::None:
            break;
    }

    // The pitch is the progress bar, as it is for a hold.
    if (sweep.flowing() && now - sweepNoteMs >= HOLD_NOTE_MS) {
        sweepNoteMs = now;
        soundPlayNote((uint16_t)(HOLD_HZ_LO + (HOLD_HZ_HI - HOLD_HZ_LO) * (int)sweep.percent() / 100),
                      HOLD_NOTE_LEN_MS, HOLD_NOTE_DUTY);
    }
}

// ── The move ──────────────────────────────────────────────────────────────
// A machine that is to be moved is told so before its plug comes out
// (machine_policy::Move): its tank is emptied at the faucet, and the board cannot see that
// done with the power off. Like the sweep it drives no load and stands beside `state`.
// While it stands the refill's gate is shut, the meter's pulses open no pour, and no fill,
// cycle, prime or pump check begins. That it stands is kept in flash, and machineBegin()
// turns a move it finds kept into a sweep that is owed.
static machine_policy::Move moveMode;
static bool moveKept = false;   // what the flash holds of moveMode.moving()

static bool movingNow() { return moveMode.moving(); }
static bool movingBelowLow() { return moveMode.moving() && moveMode.belowLow(); }

static void moveKeep(bool moving) {
    if (moving == moveKept) return;
    moveKept = moving;
    sweepMovingSave(moving);
}

// ── The pour ──────────────────────────────────────────────────────────────
// The meter's falling edges are counted on IO25; every kFlowSampleMs the
// count is a flow reading for machine_policy::Pour, which says when the
// selected channel's dispense path opens, when its pump bursts, and when the
// path closes again. The bench can pretend a reading for a while.
static volatile uint32_t flowEdges = 0;
static uint32_t flowSampleMs   = 0;
static uint32_t flowTotal      = 0;
static uint32_t flowSimPulses  = 0;
static uint32_t flowSimUntilMs = 0;
static machine_policy::Pour pour;
static uint8_t  pourChannel = 0;
static uint32_t pourCycles  = 0;
static uint32_t pourStartMs = 0;
static uint32_t pourStartPulses = 0;   // flowTotal when the path opened

static void IRAM_ATTR flowIsr() { flowEdges = flowEdges + 1; }

static void pourClose(const char *how, machine_log::PourEnd end) {
    if (pour.pumpOn() || state == ST_POURING) pumpPark(pourChannel);
    if (!applyOutputs(0)) pcba::expanders().parkAll();
    led(PIN_LED_ACT, false);
    state = ST_IDLE;
    Serial.printf("\n[machine] pour %s: %s after %lu ms, %lu bursts — valves closed\n",
                  kPump[pourChannel].who, how, (unsigned long)(millis() - pourStartMs),
                  (unsigned long)pourCycles);
    recorderNote(machine_log::Kind::Pour,
                 machine_log::detailOf(pourChannel, static_cast<uint8_t>(end)),
                 millis() - pourStartMs, flowTotal - pourStartPulses,
                 (int16_t)(pourCycles > (uint32_t)INT16_MAX ? INT16_MAX : pourCycles),
                 (int16_t)flavorRatio(pourChannel));
}

static void pourService(uint32_t now) {
    if (now - flowSampleMs >= machine_policy::kFlowSampleMs) {
        flowSampleMs = now;
        noInterrupts();
        uint32_t n = flowEdges;
        flowEdges = 0;
        interrupts();
        flowTotal += n;
        if (flowSimUntilMs) {
            if ((int32_t)(now - flowSimUntilMs) < 0) n = flowSimPulses;
            else flowSimUntilMs = 0;
        }
        pour.sample(n);
        // A machine that is moving leaves a sweep where it stands: what leaves the tank now is
        // being emptied out, and is no part of the count.
        if (moveMode.moving()) moveMode.sample(n, carbonatorReading());
        else sweepSample(n, now);
        if (n > 0 && !sweep.owed() && !moveMode.moving()) {
            unexplainedOnDispense(n);
            foamNoteDisturbance();
        }
    }
    // A sweep that is owed has the meter: its pulses are gas, and no flavor follows them. A
    // machine that is moving has it too: what leaves goes down the sink.
    if (sweep.owed() || moveMode.moving()) {
        if (state == ST_POURING)
            pourClose(moveMode.moving() ? "the machine is moving" : "a sweep is owed",
                      machine_log::PourEnd::Stopped);
        pour.reset();
        return;
    }
    if (state != ST_IDLE && state != ST_POURING && state != ST_REFILLING) { pour.reset(); return; }
    if (state == ST_IDLE &&
        (machineGasTripped() || machineLeakTripped() || !pcba::expanders().initialized())) {
        pour.reset();
        return;
    }
    if (state == ST_POURING && (machineGasTripped() || machineLeakTripped())) {
        pour.reset();
        pourClose(machineGasTripped() ? "gas alarm" : "sump leak",
                  machineGasTripped() ? machine_log::PourEnd::Gas : machine_log::PourEnd::Stopped);
        return;
    }
    const uint8_t ratio = flavorRatio(state == ST_POURING ? pourChannel : flavorSelected());
    const machine_policy::PourAction action = pour.service(now, ratio);
    switch (action) {
        case machine_policy::PourAction::Start: {
            // The 5 A comes off the rail before the dispense path opens.
            if (state == ST_REFILLING) refillStop("a pour began", machine_log::RefillEnd::Pour, now);
            pourChannel = flavorSelected() & 1;
            const machine_policy::ActuatorPlan plan = machine_policy::canonicalPlan(
                pourChannel == 0 ? machine_policy::Operation::DispenseA
                                 : machine_policy::Operation::DispenseB);
            if (!machine_policy::isPlanSafe(plan, machine_policy::SafetyContext{false}) ||
                !applyOutputs(plan.valves) ||
                !pumpDrive(pourChannel, machine_policy::LevelMotion::Falling)) {
                applyOutputs(0);
                pour.reset();
                Serial.printf("\n[machine] pour %s: the path could not be opened — parked\n",
                              kPump[pourChannel].who);
                recorderNote(machine_log::Kind::Pour,
                             machine_log::detailOf(pourChannel, static_cast<uint8_t>(
                                                       machine_log::PourEnd::PathFault)),
                             0, 0, 0, (int16_t)ratio);
                soundPlay(SND_FAULT);
                return;
            }
            pourStartMs = now;
            pourStartPulses = flowTotal;
            pourCycles  = 1;
            state = ST_POURING;
            led(PIN_LED_ACT, true);
            char names[24];
            Serial.printf("\n[machine] pour %s at 1:%u: valves %s open, pump %s bursting %lu on / %lu off\n",
                          kPump[pourChannel].who, ratio, valveNames(plan.valves, names, sizeof(names)),
                          kPump[pourChannel].who, (unsigned long)pour.onMs(), (unsigned long)pour.offMs());
            break;
        }
        case machine_policy::PourAction::PumpOn:
            if (state != ST_POURING) { pour.reset(); return; }
            if (!pumpDrive(pourChannel, machine_policy::LevelMotion::Falling)) {
                pour.reset();
                pourClose("the pump would not start", machine_log::PourEnd::PumpFault);
                return;
            }
            pourCycles++;
            break;
        case machine_policy::PourAction::PumpOff:
            if (state == ST_POURING) pumpPark(pourChannel);
            break;
        case machine_policy::PourAction::Stop:
            if (state == ST_POURING) pourClose("flow stopped", machine_log::PourEnd::FlowStopped);
            break;
        case machine_policy::PourAction::Ceiling:
            if (state == ST_POURING) {
                pourClose("the meter never stopped", machine_log::PourEnd::Ceiling);
                soundPlay(SND_FAULT);
            }
            break;
        case machine_policy::PourAction::None:
            break;
    }
}

bool machineIsPouring()          { return state == ST_POURING; }
bool machineDispenseWindowOpen() {
    return state == ST_POURING || (state == ST_PUMPING && hold == HOLD_PRIME);
}
uint32_t machinePourCycles()     { return pourCycles; }
uint32_t machineFlowPulsesTotal() { return flowTotal; }

// ── The cold loop, beside the state machine ───────────────────────────────
// The compressor runs through a pour, a fill and a clean cycle: being cold is
// not an operation the machine is doing. So the cold loop stands beside
// `state` the way the gas watch does, and relay #1 is the one load here that
// MachineState does not gate. The condenser fan follows it through
// applyOutputs(), which every other operation's valve write goes through too.
//
// The refill does take a state. Its plan opens V-K and closes relay #2, and
// every Begin refuses while ST_REFILLING stands — which is what keeps a
// fill's three valves from joining V-K over the 3-valve ceiling. A pour
// outranks it: flow at the faucet stops the draw where it is and the ask
// returns to Queued.
static machine_policy::Cold   cold;
static bool startupCooling = true;   // ends when the first cooling demand clears or a probe reaches the freeze cutout
static machine_policy::Refill refill;
static bool     compressorRelay = false;
static bool     refillRelay     = false;
static uint32_t refillReedMs    = 0;
static bool     refillOwedKept  = false;   // what the flash holds of refill.owed()
static uint32_t refillSpentKept = 0;       // and of refill.keptMs()

// What the record keeps of a compressor run and of the cold loop's troubles.
static uint32_t compressorOnMs = 0;
static int16_t  coilMinTenths  = machine_log::kNoTemp;
static machine_policy::ColdState coldSeen = machine_policy::ColdState::Off;
static bool     coldTrouble    = false;   // a change into or out of Fault or Freeze is unnoted
static NoteGate coldGate       = {};
static uint32_t coldBootMs     = 0;
static bool     coldWatched    = false;   // the probes have had kReadingStaleMs to answer

static uint8_t coldTo(machine_policy::ColdState s) {
    switch (s) {
        case machine_policy::ColdState::Fault:   return static_cast<uint8_t>(machine_log::ColdTo::Fault);
        case machine_policy::ColdState::Off:     return static_cast<uint8_t>(machine_log::ColdTo::Off);
        case machine_policy::ColdState::Holding: return static_cast<uint8_t>(machine_log::ColdTo::Holding);
        case machine_policy::ColdState::On:      return static_cast<uint8_t>(machine_log::ColdTo::On);
        case machine_policy::ColdState::Freeze:  return static_cast<uint8_t>(machine_log::ColdTo::Freeze);
    }
    return static_cast<uint8_t>(machine_log::ColdTo::Fault);
}

// A relay coil is a level, not a sequence. Parked as an input, which is dark:
// a Teyleten opto with no drive holds its relay open.
static void relayDrive(int pin, bool on) {
    if (on) {
        pinMode(pin, OUTPUT);
        digitalWrite(pin, HIGH);
    } else {
        pinMode(pin, INPUT);
    }
}

// The condenser fan is behind the valve drivers, and the compressor is not run without it:
// the fan is written first, and relay #1 closes only once that write has verified. The
// self-test walks the fan bit itself and re-applies it on its next step.
static bool compressorRelaySet(bool on) {
    const bool was = compressorRelay;
    if (on) {
        if (machineLeakTripped()) {
            condenserFanOn = false;
            return false;
        }
        condenserFanOn = true;
        if (state != ST_SELFTEST && !applyOutputs(machineValvesOpen())) {
            condenserFanOn = false;
            Serial.println("\n[machine] compressor held off — the condenser fan could not be turned");
            return false;
        }
        relayDrive(PIN_RELAY_COMPRESSOR, true);
        compressorRelay = true;
    } else {
        relayDrive(PIN_RELAY_COMPRESSOR, false);
        compressorRelay = false;
        condenserFanOn  = false;
        if (state != ST_SELFTEST) applyOutputs(machineValvesOpen());
    }
    Serial.printf("\n[machine] compressor %s — %s, tank %.1f C, coil %.1f C\n",
                  on ? "ON" : "off", cold.stateName(), cold.tankC(), cold.coilC());
    if (on && !was) {
        compressorOnMs = millis();
        coilMinTenths  = tenths(cold.coilC(), cold.coilValid());
    } else if (!on && was) {
        // Stood down for the valve drivers, the gas alarm, or a sump leak, the policy has not yet left On.
        const uint8_t into = !pcba::expanders().initialized()
                                 ? static_cast<uint8_t>(machine_log::ColdTo::Fault)
                             : (machineGasTripped() || machineLeakTripped())
                                 ? static_cast<uint8_t>(machine_log::ColdTo::Off)
                                 : coldTo(cold.state());
        recorderNote(machine_log::Kind::Compressor, into, (millis() - compressorOnMs) / 1000, 0,
                     tenths(cold.tankC(), cold.tankValid()), coilMinTenths);
    }
    return true;
}

static const uint32_t kColdPeriodMs = 1000;

static void coldService(uint32_t now) {
    static uint32_t lastMs = 0;
    if (now - lastMs < kColdPeriodMs) return;
    lastMs = now;

    // U15 holds relay #1 open on a gas trip with no firmware in the path.
    // Firmware stands down on both a gas trip and a latched sump leak, cutting
    // compressor and condenser fan together, and starts minimum off-time from here.
    if (machineGasTripped() || machineLeakTripped()) {
        if (compressorRelay || condenserFanOn) compressorRelaySet(false);
        cold.reset(now);
        foamNoteDisturbance();
        return;
    }

    // With the valve drivers unverified the condenser fan cannot be turned. The compressor
    // stands down with them, and its minimum off-time runs from when they answer again.
    if (!pcba::expanders().initialized()) {
        if (compressorRelay) compressorRelaySet(false);
        cold.reset(now);
        foamNoteDisturbance();
        return;
    }

    machine_policy::ColdReading r;
    if (simThermalOn) {
        r.tankC = simTankC;  r.tankValid = simTankValid;
        r.coilC = simCoilC;  r.coilValid = simCoilValid;
    } else {
        oneWireRead(r.tankC, r.tankValid, r.coilC, r.coilValid);
    }
    const machine_policy::ColdState prevCold = cold.state();
    cold.reading(r, now);
    if (compressorRelay && r.coilValid) {
        const int16_t coil = tenths(r.coilC, true);
        if (coilMinTenths == machine_log::kNoTemp || coil < coilMinTenths) coilMinTenths = coil;
    }

    switch (cold.service(now)) {
        case machine_policy::ColdAction::CompressorOn:
            if (!compressorRelaySet(true)) cold.reset(now);
            break;
        case machine_policy::ColdAction::CompressorOff: compressorRelaySet(false); break;
        case machine_policy::ColdAction::None: break;
    }
    foamObserveCold(now, prevCold, cold.state(), r.tankC, r.tankValid);
    if (cold.state() == machine_policy::ColdState::Off || cold.state() == machine_policy::ColdState::Freeze)
        startupCooling = false;

    // A compressor run is its own entry. What is noted here is the loop losing its readings
    // or reaching the freeze cutout, and its way back out of either. A boot starts with no
    // reading at all, so the watch begins once the probes have had time to give one: a
    // machine whose probes never answer is noted then, and one whose probes do is not.
    const machine_policy::ColdState s = cold.state();
    if (!coldWatched) {
        if (now - coldBootMs < machine_policy::kReadingStaleMs) return;
        coldWatched = true;
        coldSeen    = machine_policy::ColdState::Off;
    }
    if (s != coldSeen) {
        const bool trouble = s == machine_policy::ColdState::Fault ||
                             s == machine_policy::ColdState::Freeze ||
                             coldSeen == machine_policy::ColdState::Fault ||
                             coldSeen == machine_policy::ColdState::Freeze;
        coldSeen = s;
        if (trouble) {
            coldTrouble = true;
            coldGate.changes++;
        }
    }
    if (coldTrouble && noteDue(coldGate, now)) {
        recorderNote(machine_log::Kind::Cold, coldTo(s), coldGate.changes, 0,
                     tenths(cold.tankC(), cold.tankValid()),
                     tenths(cold.coilC(), cold.coilValid()));
        coldGate.changes = 0;
        coldTrouble      = false;
    }
}

// ── The refill ────────────────────────────────────────────────────────────
static const uint32_t kRefillReedPeriodMs = 250;

static void refillStart(uint32_t now) {
    const machine_policy::ActuatorPlan plan =
        machine_policy::canonicalPlan(machine_policy::Operation::CarbonatorRefill);
    if (!machine_policy::isPlanSafe(plan,
            machine_policy::SafetyContext{machineDispenseWindowOpen()}) ||
        !applyOutputs(plan.valves)) {
        applyOutputs(0);
        refill.reset(now);
        Serial.println("\n[machine] refill: the path could not be opened — parked");
        recorderNote(machine_log::Kind::Refill,
                     static_cast<uint8_t>(machine_log::RefillEnd::PathFault), 0, 0,
                     tenths(cold.tankC(), cold.tankValid()));
        soundPlay(SND_FAULT);
        return;
    }
    // Relay after the valves: V-K stands open before the G Ganen pushes at it.
    refillRelay = true;
    relayDrive(PIN_RELAY_REFILL, true);
    state        = ST_REFILLING;
    refillReedMs = now;
    led(PIN_LED_ACT, true);
    char names[24];
    Serial.printf("\n[machine] refill: %s open, relay #2 closed on the G Ganen\n",
                  valveNames(plan.valves, names, sizeof(names)));
}

static void refillStop(const char *why, machine_log::RefillEnd end, uint32_t now) {
    // A pour stops the draw itself and the policy then stands the same draw down: it is
    // one draw, and the first of the two names how it ended.
    const bool drawing = refillRelay;
    // The relay first: the 5 A comes off the rail before anything else moves.
    if (refillRelay) {
        relayDrive(PIN_RELAY_REFILL, false);
        refillRelay = false;
    }
    if (state == ST_REFILLING) {
        if (!applyOutputs(0)) pcba::expanders().parkAll();
        state = ST_IDLE;
        led(PIN_LED_ACT, false);
    }
    Serial.printf("\n[machine] refill stopped — %s (%s)\n", why, refill.stateName());
    if (drawing)
        recorderNote(machine_log::Kind::Refill, static_cast<uint8_t>(end), refill.pumpedMs(now), 0,
                     tenths(cold.tankC(), cold.tankValid()));
}

// ── The water a start finds ───────────────────────────────────────────────
// The refill asks when the float falls through the low reed, and below that reed nothing
// reads closed. A tank emptied with the power off, which is how the pressure is let out
// before a tube is pulled, comes back with nothing asked and nothing left to ask it: the
// machine would never fill again. So a start that finds the high reed open asks once, on
// its first good reading. A tank that stood between its reeds gets a top-up it did not
// strictly need, and an empty one gets its water back.
//
// Only a carbonator that has been filled is looked after this way (refill_store). A board on
// a bench has no tank, and one that never ended a refill at the high reed has no water to
// have lost. A sweep that is owed asks for the fill itself, when its lever is let go.
static bool refillFilledKept = false;   // what the flash holds: a refill has ended at the high reed
static bool startAskDue      = false;   // this start has not yet looked at the high reed
static bool refillFromClo    = false;   // current campaign started from debounced CLO closing

static void refillService(uint32_t now) {
    // Nothing else reads the reeds while ST_REFILLING stands.
    if (state == ST_REFILLING && now - refillReedMs >= kRefillReedPeriodMs) {
        refillReedMs = now;
        readReeds();
    }

    const machine_policy::RefillReading rd = carbonatorReading();
    refill.reading(rd, now);

    if (startAskDue && rd.valid && !simReedsOn) {
        startAskDue = false;
        if (!rd.highClosed && !refill.owed() && !sweep.owed() && !moveMode.moving()) {
            Serial.println("\n[machine] this start finds the high reed open — water is asked for");
            refill.resume(now);
        }
    }

    machine_policy::RefillContext ctx;
    ctx.dispenseOpen = machineDispenseWindowOpen();
    // No water goes in over air that a sweep has still to take out, none into a tank
    // that is being emptied for a move, and none while sump leak or unexplained-refill
    // lockout stands latched.
    ctx.machineIdle  = (state == ST_IDLE || state == ST_REFILLING) &&
                       !machineGasTripped() && !machineLeakTripped() &&
                       !machineRefillLeakLocked() && pcba::expanders().initialized() &&
                       !sweep.owed() && !moveMode.moving();

    const machine_policy::RefillState beforeState = refill.state();
    const machine_policy::RefillAction action = refill.service(now, ctx);
    if (beforeState == machine_policy::RefillState::Idle &&
        refill.state() != machine_policy::RefillState::Idle) {
        refillFromClo = true;
    }

    switch (action) {
        case machine_policy::RefillAction::Start:
            foamNoteDisturbance();
            if (unexplainedOnRefillStart(refillFromClo, now)) {
                refill.reset(now);
                refillFromClo = false;
            } else {
                refillStart(now);
            }
            break;
        case machine_policy::RefillAction::Stop: {
            const machine_log::RefillEnd end =
                refill.state() == machine_policy::RefillState::Timeout ? machine_log::RefillEnd::Timeout
                : (rd.valid && rd.highClosed)                          ? machine_log::RefillEnd::Full
                                                                       : machine_log::RefillEnd::Held;
            refillStop("the policy stood it down", end, now);
            if (end == machine_log::RefillEnd::Full) {
                refillFromClo = false;
                unexplainedOnRefillComplete();
                // A reading put in from the console is not the water, and fills no tank.
                if (!simReedsOn && !refillFilledKept) {
                    refillFilledKept = true;
                    refillFilledSave(true);
                }
            }
            // The machine has stopped making soda and will not start again by itself.
            if (end == machine_log::RefillEnd::Timeout) soundPlay(SND_FAULT);
            break;
        }
        case machine_policy::RefillAction::None:  break;
    }
    if (refill.state() == machine_policy::RefillState::Idle) refillFromClo = false;

    // The flash follows the ask and the pumping time spent on it, so a power cut loses
    // neither. A reading put in from the console is not the water, and what it asks for is
    // not kept.
    if (!simReedsOn) {
        if (refill.owed() != refillOwedKept) {
            refillOwedKept = refill.owed();
            refillOwedSave(refillOwedKept);
        }
        if (refill.keptMs() != refillSpentKept) {
            refillSpentKept = refill.keptMs();
            refillSpentSave(refillSpentKept);
        }
    }
}

// ── The valve drivers, watched and brought back ───────────────────────────
// One failed write or read parks every valve inside the driver and leaves the expanders
// unverified, which is right: nothing is opened on a bus that cannot be believed. A boot is
// what verifies them, by clearing every latch and reading every output back low, and that
// same verification is run again here once the machine is idle, so a bus that glitched once
// does not cost the machine its flavor, its refills and its cooling until someone
// power-cycles it. A bus that is really gone keeps failing it, and everything stays parked.
static const uint32_t kIoRetryMs = 10000;

static bool     ioWasReady  = true;
static uint32_t ioRetryAtMs = 0;
static NoteGate ioGate      = {};

static void ioService(uint32_t now) {
    bool ready = pcba::expanders().initialized();
    if (ready != ioWasReady) {
        ioWasReady = ready;
        ioGate.changes++;
        if (!ready) {
            ioRetryAtMs = now + kIoRetryMs;
            // The fan went with the valves. The compressor goes now, not at the cold loop's
            // next reading.
            if (compressorRelay) {
                compressorRelaySet(false);
                cold.reset(now);
            }
        }
    }
    if (!ready && state == ST_IDLE && (int32_t)(now - ioRetryAtMs) >= 0) {
        ioRetryAtMs = now + kIoRetryMs;
        ready = pcba::expanders().begin();
        Serial.printf("\n[machine] valve drivers %s\n",
                      ready ? "verified again — outputs parked low, reed pull-ups enabled"
                            : "still unverified — everything stays parked");
        if (ready) {
            ioWasReady = true;
            ioGate.changes++;
            pinMode(PIN_LED_ERR, INPUT_PULLUP);
        }
    }
    if (noteDue(ioGate, now)) {
        recorderNote(machine_log::Kind::Io,
                     ready ? 0 : static_cast<uint8_t>(pcba::expanders().lastFault()),
                     ioGate.changes);
        ioGate.changes = 0;
    }
}

bool machineStartupCoolingHeld() {
    return startupCooling && cold.state() == machine_policy::ColdState::Holding;
}

void machineThermal(MachineThermal &t) {
    t = {};
    t.tankC            = cold.tankC();
    t.tankValid        = cold.tankValid();
    t.coilC            = cold.coilC();
    t.coilValid        = cold.coilValid();
    t.coldState        = static_cast<uint8_t>(cold.state());
    t.refillState      = static_cast<uint8_t>(refill.state());
    t.compressorRelay  = compressorRelay;
    t.refillRelay      = refillRelay;
    t.probeCount       = oneWireDeviceCount();
    t.holdRemainingMs  = cold.holdRemainingMs(millis());
    if (machineIoReady() && !machineGasTripped() && !machineLeakTripped()) {
        if (machineStartupCoolingHeld()) {
            // Keep the last second on screen until the relay has actually closed.
            t.startupCoolingS = t.holdRemainingMs ? (t.holdRemainingMs + 999) / 1000 : 1;
        } else if (startupCooling && compressorRelay) {
            t.startupCoolingS = STARTUP_COOLING_RUNNING;
        }
    }
    t.refillPumpedMs   = refill.pumpedMs(millis());
    t.simulated        = simThermalOn || simReedsOn;
}

const char *machineColdStateName(uint8_t coldState) {
    switch (static_cast<machine_policy::ColdState>(coldState)) {
        case machine_policy::ColdState::Fault:   return "fault";
        case machine_policy::ColdState::Off:     return "off";
        case machine_policy::ColdState::Holding: return "holding";
        case machine_policy::ColdState::On:      return "cooling";
        case machine_policy::ColdState::Freeze:  return "freeze lockout";
    }
    return "?";
}

const char *machineRefillStateName(uint8_t refillState) {
    switch (static_cast<machine_policy::RefillState>(refillState)) {
        case machine_policy::RefillState::Idle:    return "idle";
        case machine_policy::RefillState::Queued:  return "queued";
        case machine_policy::RefillState::Filling: return "filling";
        case machine_policy::RefillState::Timeout: return "TIMEOUT";
        case machine_policy::RefillState::Fault:   return "FAULT";
    }
    return "?";
}

void machineSimThermal(float tankC, bool tankValid, float coilC, bool coilValid) {
    simThermalOn = true;
    simTankC = tankC;  simTankValid = tankValid;
    simCoilC = coilC;  simCoilValid = coilValid;
}

void machineSimReeds(bool carbLow, bool carbHigh) {
    simReedsOn = true;
    simCarbLow = carbLow;
    simCarbHigh = carbHigh;
}

void machineSimClear() {
    simThermalOn = false;
    // A refill asked for by a pretend reading ends with the pretending.
    if (simReedsOn && refill.owed() && !refillOwedKept) {
        if (state == ST_REFILLING) refillStop("the simulation ended", machine_log::RefillEnd::Stopped, millis());
        refill.reset(millis());
    }
    simReedsOn = false;
    machineSimLeakClear();
    machineSimFoamOff();
    machineSimTubeWearOff();
}

bool machineRefillRetry() { return refill.clear(millis()); }

bool machineRefillLatched() {
    return refill.state() == machine_policy::RefillState::Timeout ||
           refill.state() == machine_policy::RefillState::Fault;
}

// ── The notice, and a bench's hold on it ──────────────────────────────────
static uint8_t  noticeHoldKinds   = 0;
static uint32_t noticeHoldSinceMs = 0;

uint8_t machineNoticeStanding() {
    if (machineLeakTripped()) return NOTICE_LEAK;
    if (machineRefillLeakLocked()) return NOTICE_REFILL_LEAK;
    if (moveMode.moving()) return NOTICE_MOVE;
    // A sweep forgotten with the lever down is nothing to tell anyone: it only keeps the meter.
    if (!sweepNoFill) {
        if (sweep.done() || sweepDoneMs) return NOTICE_SWEEP_DONE;
        if (sweep.owed()) return NOTICE_SWEEP;
    }
    return machineRefillLatched() ? NOTICE_NO_WATER : NOTICE_NONE;
}

void machineNoticeHold(uint8_t kinds) {
    noticeHoldKinds   = kinds;
    noticeHoldSinceMs = millis();
}

uint8_t machineNoticeHeld() {
    if (noticeHoldKinds && (uint32_t)(millis() - noticeHoldSinceMs) >= kNoticeHoldLeaseMs)
        noticeHoldKinds = 0;
    return noticeHoldKinds;
}

uint32_t machineNoticeHoldLeftMs() {
    if (!machineNoticeHeld()) return 0;
    return kNoticeHoldLeaseMs - (uint32_t)(millis() - noticeHoldSinceMs);
}

uint8_t machineNotice() {
    const uint8_t kind = machineNoticeStanding();
    return kind < 8 && ((machineNoticeHeld() >> kind) & 1) ? NOTICE_NONE : kind;
}

void machineSweep(MachineSweep &s) {
    s.owed    = sweep.owed() && !sweepNoFill;
    s.flowing = sweep.flowing();
    s.done    = sweep.done() && !sweepNoFill;
    s.percent = sweep.percent();
    s.pulses  = sweep.pulses();
}

void machineSweepOwe() {
    machineRefillForget();
    unexplainedDisarm();
    sweep.owe();
    sweepBeganMs = 0;
    sweepDoneMs  = 0;
    sweepNoFill  = false;
    sweepKeep(true);
}

bool machineSweepSkip() {
    if (!sweep.owed() || sweepNoFill) return false;
    // The count is over already, and the fill comes with the lever let go.
    if (sweep.done()) return true;
    const uint32_t now = millis();
    sweepRecord(machine_log::SweepEnd::Skipped, now);
    // Gas moving is a lever that is down. The meter stays the sweep's and no water is sent
    // out of the open faucet: the fill waits for the lever, as it does after the target.
    if (sweep.giveUpWhileFlowing()) {
        sweepDoneMs = now ? now : 1;
        return true;
    }
    sweep.clear();
    sweepDoneMs = 0;
    sweepKeep(false);
    machineRefillRequest();
    return true;
}

bool machineSweepForget() {
    if (!sweep.owed() || sweepNoFill) return false;
    sweepBeganMs = 0;
    sweepDoneMs  = 0;
    sweepKeep(false);
    // Gas moving is a lever that is down. The meter stays the sweep's until it is let go, so
    // that gas opens no pour, and the let-go asks for nothing.
    if (sweep.giveUpWhileFlowing() || sweep.done()) {
        sweepNoFill = true;
        return true;
    }
    sweep.clear();
    return true;
}

void machineMove(MachineMove &m) {
    m.moving   = moveMode.moving();
    m.flowing  = moveMode.flowing();
    m.belowLow = moveMode.belowLow();
    m.pulses   = moveMode.pulses();
}

bool machineMoveBegin() {
    if (moveMode.moving()) return true;
    if (state != ST_IDLE && state != ST_POURING && state != ST_REFILLING) return false;
    if (state == ST_POURING) pourClose("the machine is moving", machine_log::PourEnd::Stopped);
    pour.reset();
    // A refill that is owed and has pumped nothing is water that fell through the low reed and
    // has had none added. One that is running is stood down by its own gate on the next pass,
    // and stays owed.
    moveMode.begin(refill.owed() && refill.pumpedMs(millis()) == 0);
    unexplainedDisarm();
    moveKeep(true);
    return true;
}

bool machineMoveCancel() {
    if (!moveMode.moving()) return false;
    moveMode.end();
    moveKeep(false);
    return true;
}

void machineRefillRequest() { refill.resume(millis()); }

void machineRefillLatch() { refill.resume(millis(), machine_policy::kRefillCeilingMs); }

void machineRefillForget() {
    if (state == ST_REFILLING) refillStop("forgotten on request", machine_log::RefillEnd::Stopped, millis());
    refill.reset(millis());
    if (refillOwedKept) {
        refillOwedKept = false;
        refillOwedSave(false);
    }
    if (refillSpentKept) {
        refillSpentKept = 0;
        refillSpentSave(0);
    }
}

void machineFlowSimulate(uint32_t pulses, uint32_t ms) {
    flowSimPulses  = pulses;
    flowSimUntilMs = ms ? millis() + ms : 0;
    if (ms && !flowSimUntilMs) flowSimUntilMs = 1;
}

// What the running operation is doing to a reservoir's level: a fill or a
// clean water fill raises it, a prime, flush or purge's Out step draws it down,
// and nothing else moves it.
static machine_policy::LevelMotion levelMotionFor(uint8_t channel) {
    using machine_policy::LevelMotion;
    switch (state) {
        case ST_PUMPING:
            return hold == HOLD_PRIME && channelNow == channel && !primeIoFaulted
                       ? LevelMotion::Falling : LevelMotion::Still;
        case ST_FILLING:
            return fillChannel == channel ? LevelMotion::Rising : LevelMotion::Still;
        case ST_CLEANING:
            if (cleanChannel != channel || !cleanStepRunning) return LevelMotion::Still;
            switch (cleanStepOf(cleanStepIndex)) {
                case machine_policy::CleanStep::Flush:     return LevelMotion::Falling;
                case machine_policy::CleanStep::WaterFill: return LevelMotion::Rising;
                default:                                   return LevelMotion::Still;
            }
        case ST_AIRING:
            if (!airStepRunning || airStepChannelNow() != channel) return LevelMotion::Still;
            return machine_policy::airStepDrawsReservoir(airModeOf(airMode), airStepIndex)
                       ? LevelMotion::Falling : LevelMotion::Still;
        case ST_POURING:
            return pourChannel == channel ? LevelMotion::Falling : LevelMotion::Still;
        default:
            return LevelMotion::Still;
    }
}

// ── The self-test ─────────────────────────────────────────────────────────
// One load at a time, each parked and read back before the next: V-A through
// V-K for a quarter second each, the condenser fan for a second, pump A and
// pump B for a second each. Fourteen steps, a quarter-second gap between them.
static const uint32_t kSelfTestValveMs = 250;
static const uint32_t kSelfTestGapMs   = 250;
static const uint32_t kSelfTestFanMs   = 1000;
static const uint32_t kSelfTestPumpMs  = 1000;
static const uint8_t  kSelfTestSteps   = machine_policy::kValveCount + 3;
static uint8_t  selfTestStep    = 0;
static uint32_t selfTestPhaseMs = 0;
static bool     selfTestStarted = false;   // the first step has been driven
static bool     selfTestOn      = false;   // the step's load is energised; else in its gap
static uint8_t  selfTestFailed  = 0;       // steps that did not take

static const char *selfTestStepName(uint8_t step, char *buf, size_t n) {
    if (step < machine_policy::kValveCount) snprintf(buf, n, "V-%c", 'A' + step);
    else if (step == machine_policy::kValveCount) snprintf(buf, n, "condenser fan");
    else snprintf(buf, n, "pump %s", kPump[(step - machine_policy::kValveCount - 1) & 1].who);
    return buf;
}

static uint32_t selfTestOnMs(uint8_t step) {
    if (step < machine_policy::kValveCount) return kSelfTestValveMs;
    if (step == machine_policy::kValveCount) return kSelfTestFanMs;
    return kSelfTestPumpMs;
}

// Drives step's load. False when the expanders would not take it or the pump
// would not start; the load is parked either way.
static bool selfTestDrive(uint8_t step) {
    if (machineLeakTripped() || machineGasTripped()) return false;
    if (step < machine_policy::kValveCount) {
        const machine_policy::ValveMask v = machine_policy::valveBit(static_cast<machine_policy::Valve>(step));
        return applyOutputs(v);
    }
    if (step == machine_policy::kValveCount)
        return pcba::expanders().apply(pcba::ExpanderOutputs(0, true));
    return pumpDrive((step - machine_policy::kValveCount - 1) & 1);
}

static void selfTestParkStep(uint8_t step) {
    if (step > machine_policy::kValveCount) pumpPark((step - machine_policy::kValveCount - 1) & 1);
    else if (!applyOutputs(0)) pcba::expanders().parkAll();
}

static void selfTestEnd(const char *how) {
    if (!applyOutputs(0)) pcba::expanders().parkAll();
    led(PIN_LED_ACT, false);
    state = ST_IDLE;
    Serial.printf("\n[machine] self-test %s: %u of %u steps took, %u did not — everything parked\n",
                  how, (unsigned)(kSelfTestSteps - selfTestFailed), (unsigned)kSelfTestSteps,
                  (unsigned)selfTestFailed);
    soundPlay(selfTestFailed ? SND_FAULT : SND_CHIME);
}

static void selfTestService(uint32_t now) {
    if (state != ST_SELFTEST) return;
    if (machineGasTripped() || machineLeakTripped()) {
        if (selfTestOn) selfTestParkStep(selfTestStep);
        selfTestEnd(machineGasTripped() ? "stopped by the gas alarm" : "stopped by sump leak");
        return;
    }
    char name[16];
    if (selfTestOn) {
        if (now - selfTestPhaseMs < selfTestOnMs(selfTestStep)) return;
        selfTestParkStep(selfTestStep);
        selfTestOn = false;
        selfTestPhaseMs = now;
        Serial.printf("[machine] self-test: %s released\n", selfTestStepName(selfTestStep, name, sizeof(name)));
        return;
    }
    // In the gap after a step, or at the very start.
    if (selfTestStarted) {
        if (now - selfTestPhaseMs < kSelfTestGapMs) return;
        if (selfTestStep + 1 >= kSelfTestSteps) { selfTestEnd("complete"); return; }
        selfTestStep++;
    }
    selfTestStarted = true;
    if (selfTestDrive(selfTestStep)) {
        selfTestOn = true;
        Serial.printf("[machine] self-test: %s driven for %lu ms\n",
                      selfTestStepName(selfTestStep, name, sizeof(name)),
                      (unsigned long)selfTestOnMs(selfTestStep));
    } else {
        selfTestFailed++;
        selfTestOn = false;
        Serial.printf("[machine] self-test: %s DID NOT TAKE (%s)\n",
                      selfTestStepName(selfTestStep, name, sizeof(name)),
                      machineIoFaultName(static_cast<uint8_t>(pcba::expanders().lastFault())));
        if (!pcba::expanders().initialized()) { selfTestEnd("stopped — the expanders fell out"); return; }
    }
    selfTestPhaseMs = now;
}

bool machineSelfTestBegin() {
    if (state != ST_IDLE || movingNow() || machineGasTripped() || machineLeakTripped() ||
        !pcba::expanders().initialized()) {
        soundPlay(SND_REFUSE);
        return false;
    }
    foamNoteDisturbance();
    selfTestStep    = 0;
    selfTestPhaseMs = 0;
    selfTestStarted = false;
    selfTestOn      = false;
    selfTestFailed  = 0;
    state = ST_SELFTEST;
    led(PIN_LED_ACT, true);
    Serial.printf("\n[machine] self-test: %u solenoids, the fan, both pumps — one at a time\n",
                  (unsigned)machine_policy::kValveCount);
    soundPlay(SND_ACK);
    selfTestService(millis());
    return true;
}

void machineSelfTestStop() {
    if (state != ST_SELFTEST) return;
    if (selfTestOn) selfTestParkStep(selfTestStep);
    selfTestEnd("stopped on request");
}

// ── Leak protection, unexplained refills & cold-core foam health ──────────
static machine_policy::LeakMonitor            leakMonitor;
static machine_policy::UnexplainedRefillWatch unexplainedRefill;
static machine_policy::FoamHealth             foamHealth;

static bool     leakSilenced    = false;
static bool     leakFaultSeen   = false;
static NoteGate leakFaultGate   = {};
static machine_policy::LeakState leakLatchKept = machine_policy::LeakState::Unknown;
static bool     simLeakOn       = false;
static uint32_t simLeakRefHz    = 0;
static uint32_t simLeakSenseHz  = 0;
static uint32_t simLeakNextMs   = 0;
static bool     simUnexpOn      = false;
static bool     simFoamOn       = false;
static machine_policy::FoamSnapshot foamBackup;
static machine_policy::FoamStatus   foamStatusSeen = machine_policy::FoamStatus::Calibrating;

static bool leakAlarmSounding() {
    return leakMonitor.tripped() && !leakSilenced;
}

static void foamNoteDisturbance() {
    if (!simFoamOn) foamHealth.onDisturbance();
}

static void foamLogTransition(machine_policy::FoamStatus next) {
    if (next == foamStatusSeen) return;
    const machine_policy::FoamStatus prev = foamStatusSeen;
    foamStatusSeen = next;
    if (simFoamOn) return;
    machine_log::FoamLogDetail detail = machine_log::FoamLogDetail::Calibrated;
    if (next == machine_policy::FoamStatus::Degraded) {
        detail = machine_log::FoamLogDetail::Degraded;
    } else if (next == machine_policy::FoamStatus::Healthy &&
               prev == machine_policy::FoamStatus::Degraded) {
        detail = machine_log::FoamLogDetail::Recovered;
    } else if (next == machine_policy::FoamStatus::Healthy) {
        detail = machine_log::FoamLogDetail::Calibrated;
    } else {
        return;
    }
    recorderNote(machine_log::Kind::Foam, static_cast<uint8_t>(detail),
                 foamHealth.lastOffS(), foamHealth.sampleCount(),
                 static_cast<int16_t>(foamHealth.currentRateX100()),
                 static_cast<int16_t>(foamHealth.baselineRateX100()));
}

static void foamObserveCold(uint32_t now, machine_policy::ColdState prev,
                            machine_policy::ColdState next, float tankC, bool tankValid) {
    if (simFoamOn) return;

    // Evaluate passive warm-up while compressor was OFF before a new On/Holding transition.
    if (prev == machine_policy::ColdState::Off) {
        if (state != ST_IDLE) {
            foamHealth.onDisturbance();
        } else if (foamHealth.onTankReading(now, tankC, tankValid)) {
            Serial.printf("\n[machine] foam: clean idle cycle #%u — %.2f C/hr (off %lu min), %s",
                          (unsigned)foamHealth.sampleCount(), foamHealth.currentRate(),
                          (unsigned long)(foamHealth.lastOffS() / 60), foamHealth.statusName());
            if (foamHealth.calibrated()) {
                Serial.printf(" (base %.2f C/hr, %.2fx)", foamHealth.baselineRate(), foamHealth.ratio());
            }
            Serial.println("");
            foamLogTransition(foamHealth.status());
        }
    }

    if (next == machine_policy::ColdState::Off && prev != machine_policy::ColdState::Off &&
        !compressorRelay && state == ST_IDLE) {
        foamHealth.onCompressorOff(now, tankC, tankValid);
    } else if (next != machine_policy::ColdState::Off) {
        foamHealth.onDisturbance();
    }
}

static void unexplainedOnDispense(uint32_t pulses) {
    unexplainedRefill.onDispensePulses(pulses);
}

static bool unexplainedOnRefillStart(bool cloTriggered, uint32_t now) {
    (void)now;
    const bool wasLocked = unexplainedRefill.locked();
    const bool locked = unexplainedRefill.onRefillStarting(cloTriggered);
    if (locked && !wasLocked) {
        Serial.printf("\n[machine] UNEXPLAINED REFILL LOCKOUT — %u consecutive refills with %lu mL dispensed; V-K & refill pump locked\n",
                      (unsigned)unexplainedRefill.unexplainedCount(),
                      (unsigned long)unexplainedRefill.dispensedMl());
        recorderNote(machine_log::Kind::Leak,
                     static_cast<uint8_t>(machine_log::LeakLogDetail::RefillLocked),
                     unexplainedRefill.unexplainedCount(), unexplainedRefill.dispensedMl());
        soundPlay(SND_FAULT);
    }
    return locked;
}

static void unexplainedOnRefillComplete() {
    unexplainedRefill.onRefillCompleted();
}

static void unexplainedDisarm() {
    unexplainedRefill.disarm();
}

static void leakShutdownActuators(uint32_t now) {
    // Cut compressor & condenser fan immediately; neither may run during NOTICE_LEAK.
    if (compressorRelay || condenserFanOn) {
        compressorRelaySet(false);
    } else {
        relayDrive(PIN_RELAY_COMPRESSOR, false);
        condenserFanOn = false;
    }
    cold.reset(now);
    foamNoteDisturbance();

    // Cut refill pump & V-K first, then halt any active liquid operation immediately.
    if (refillRelay) {
        relayDrive(PIN_RELAY_REFILL, false);
        refillRelay = false;
    }
    if (state == ST_REFILLING) {
        refillStop("sump leak detected", machine_log::RefillEnd::Stopped, now);
    } else if (state == ST_POURING) {
        pour.reset();
        flowSimUntilMs = 0;
        pourClose("sump leak detected", machine_log::PourEnd::Stopped);
    } else if (state == ST_FILLING) {
        fillEnd(FILL_OUTCOME_FAULT, now);
        fillParked();
    } else if (state == ST_CLEANING) {
        cleanParked(CLEAN_OUTCOME_FAULT);
    } else if (state == ST_AIRING) {
        airParked(AIR_OUTCOME_FAULT);
    } else if (state == ST_SELFTEST) {
        if (selfTestOn) selfTestParkStep(selfTestStep);
        selfTestEnd("stopped by sump leak");
    } else if (state == ST_PUMPING) {
        endPumping(PRIME_REFUSED);
    } else if (state == ST_RECIRC) {
        recircAbortImmediate(now);
    }
    pumpPark(0);
    pumpPark(1);
    if (pcba::expanders().initialized()) {
        if (!applyOutputs(0)) pcba::expanders().parkAll();
    }
    refill.reset(now);
    refillFromClo = false;
}

static void leakService(uint32_t now) {
    uint32_t refHz = 0, senseHz = 0;
    bool haveSample = false;

    if (simLeakOn) {
        if ((int32_t)(now - simLeakNextMs) >= 0) {
            simLeakNextMs = now + 500;
            refHz   = simLeakRefHz;
            senseHz = simLeakSenseHz;
            haveSample = true;
        }
    } else {
        haveSample = leakSensorService(now, refHz, senseHz);
    }

    if (haveSample) {
        const bool wasTripped = leakMonitor.tripped();
        const machine_policy::LeakState prevState = leakMonitor.state();
        leakMonitor.sample(refHz, senseHz);

        const bool nowTripped = leakMonitor.tripped();
        const machine_policy::LeakState curState = leakMonitor.state();

        if (nowTripped && (!wasTripped || curState != prevState)) {
            leakSilenced = false;
            const bool deep = curState == machine_policy::LeakState::DeepFlood;
            Serial.printf("\n[machine] %s — shutting down compressor/fan, closing V-K and parking all valves/pumps (ref=%lu Hz, sense=%lu Hz, ratio=%.3f)\n",
                          deep ? "SUMP DEEP FLOOD DETECTED" : "SUMP LEAK DETECTED",
                          (unsigned long)refHz, (unsigned long)senseHz, leakMonitor.ratio());
            leakShutdownActuators(now);
            // Persist real hardware leak latch immediately before alarm loops so a
            // power cycle before silencing cannot clear NOTICE_LEAK.
            if (!simLeakOn && curState != leakLatchKept) {
                leakLatchKept = curState;
                leakLatchSave(leakLatchKept);
            }
            recorderNote(machine_log::Kind::Leak,
                         static_cast<uint8_t>(deep ? machine_log::LeakLogDetail::DeepFloodTrip
                                                   : machine_log::LeakLogDetail::SumpTrip),
                         refHz, senseHz, static_cast<int16_t>(leakMonitor.ratioX1000()));
            soundPlay(SND_ALARM);
        }

        const bool nowFault = leakMonitor.sensorFault();
        if (nowFault != leakFaultSeen) {
            leakFaultSeen = nowFault;
            if (nowFault && !simLeakOn) {
                leakFaultGate.changes++;
            }
        }
    }

    if (leakAlarmSounding()) {
        soundPlay(SND_ALARM);
    }

    if (!simLeakOn && leakFaultSeen && noteDue(leakFaultGate, now)) {
        recorderNote(machine_log::Kind::Leak,
                     static_cast<uint8_t>(machine_log::LeakLogDetail::SensorFault),
                     leakMonitor.lastRefHz(), leakMonitor.lastSenseHz(),
                     static_cast<int16_t>(leakMonitor.ratioX1000()));
        leakFaultGate.changes = 0;
    }
}

void machinePersistService(bool mayWrite) {
    if (!mayWrite) return;

    if (!simFoamOn && foamHealth.dirty()) {
        machine_policy::FoamSnapshot snap;
        foamHealth.snapshot(snap);
        foamStoreSave(snap);
        foamHealth.markSaved();
    }

    if (!simReedsOn && !simUnexpOn && unexplainedRefill.dirty()) {
        refillUnexplainedSave(unexplainedRefill.unexplainedCount());
        refillLeakLockSave(unexplainedRefill.locked());
        unexplainedRefill.markSaved();
    }

    tubeCarePersist();
}

void machineProtection(MachineProtection &out) {
    out = {};
    out.leakState           = static_cast<uint8_t>(leakMonitor.state());
    out.leakLatched         = leakMonitor.tripped();
    out.leakLiveDry         = leakMonitor.liveDry();
    out.leakLiveWet         = leakMonitor.liveWet();
    out.leakSilenced        = leakSilenced;
    out.leakSimulated       = simLeakOn;
    out.leakRefHz           = leakMonitor.lastRefHz();
    out.leakSenseHz         = leakMonitor.lastSenseHz();
    out.leakRatioX1000      = leakMonitor.ratioX1000();
    out.leakLastSample      = static_cast<uint8_t>(leakMonitor.lastSample());

    out.refillArmed         = unexplainedRefill.armed();
    out.refillLocked        = unexplainedRefill.locked();
    out.unexplainedCount    = unexplainedRefill.unexplainedCount();
    out.dispensedPulses     = unexplainedRefill.dispensedPulses();
    out.dispensedMl         = unexplainedRefill.dispensedMl();

    out.foamStatus          = static_cast<uint8_t>(foamHealth.status());
    out.foamSimulated       = simFoamOn;
    out.foamTracking        = foamHealth.tracking();
    out.foamTrackingElapsedS = foamHealth.trackingElapsedS(millis());
    out.foamBaselineCPerHr  = foamHealth.baselineRate();
    out.foamCurrentCPerHr   = foamHealth.currentRate();
    out.foamRatio           = foamHealth.ratio();
    out.foamBaselineX100    = foamHealth.baselineRateX100();
    out.foamCurrentX100     = foamHealth.currentRateX100();
    out.foamRatioX100       = foamHealth.ratioX100();
    out.foamSamples         = foamHealth.sampleCount();
    out.foamDegradedStreak  = foamHealth.degradedStreak();
    out.foamLastOffS        = foamHealth.lastOffS();
}

bool machineLeakTripped()      { return leakMonitor.tripped(); }
bool machineRefillLeakLocked() { return unexplainedRefill.locked(); }
bool machineFoamDegraded()     { return foamHealth.degraded(); }

bool machineLeakSilence() {
    if (!leakMonitor.tripped()) return false;
    leakSilenced = true;
    if (soundPlaying() == SND_ALARM && !gasTrip) soundStop();
    Serial.println("\n[machine] sump leak alarm silenced (latch remains active until dry and reset)");
    return true;
}

bool machineLeakClear(bool force) {
    if (!leakMonitor.clear(force)) {
        soundPlay(SND_REFUSE);
        return false;
    }
    if (leakLatchKept != machine_policy::LeakState::Unknown) {
        leakLatchKept = machine_policy::LeakState::Unknown;
        leakLatchSave(leakLatchKept);
    }
    leakSilenced = false;
    if (soundPlaying() == SND_ALARM && !gasTrip) soundStop();
    recorderNote(machine_log::Kind::Leak,
                 static_cast<uint8_t>(machine_log::LeakLogDetail::SumpCleared),
                 leakMonitor.lastRefHz(), leakMonitor.lastSenseHz(),
                 static_cast<int16_t>(leakMonitor.ratioX1000()));
    soundPlay(SND_ACK);
    Serial.printf("\n[machine] sump leak latch cleared%s\n", force ? " (forced)" : "");
    return true;
}

bool machineRefillLeakClear() {
    if (!unexplainedRefill.clearLockout()) {
        soundPlay(SND_REFUSE);
        return false;
    }
    simUnexpOn = false;
    recorderNote(machine_log::Kind::Leak,
                 static_cast<uint8_t>(machine_log::LeakLogDetail::RefillCleared),
                 0, 0);
    soundPlay(SND_ACK);
    Serial.println("\n[machine] unexplained-refill lockout cleared");
    return true;
}

void machineFoamReset() {
    if (simFoamOn) {
        simFoamOn = false;
        foamHealth.load(foamBackup);
    }
    foamHealth.reset();
    foamStatusSeen = foamHealth.status();
    recorderNote(machine_log::Kind::Foam,
                 static_cast<uint8_t>(machine_log::FoamLogDetail::Reset), 0, 0);
    Serial.println("\n[machine] foam health baseline reset — calibrating over next 5 clean idle cycles");
}

const char *machineLeakStateName(uint8_t leakState) {
    return machine_policy::leakStateName(static_cast<machine_policy::LeakState>(leakState));
}

const char *machineFoamStatusName(uint8_t foamStatus) {
    return machine_policy::foamStatusName(static_cast<machine_policy::FoamStatus>(foamStatus));
}

void machineSimLeakFreq(uint32_t refHz, uint32_t senseHz) {
    simLeakOn      = true;
    simLeakRefHz   = refHz;
    simLeakSenseHz = senseHz;
    simLeakNextMs  = millis();
    // Feed immediately so single-step bench tests see the transition promptly.
    for (uint8_t i = 0; i < machine_policy::kLeakConfirmSamples; i++) {
        simLeakNextMs = millis();
        leakService(millis());
    }
}

void machineSimLeakClear() {
    simLeakOn = false;
}

bool machineSimUnexplainedRefill() {
    simUnexpOn = true;
    const bool wasLocked = unexplainedRefill.locked();
    const bool locked = unexplainedRefill.simulateUnexplained();
    if (locked && !wasLocked) {
        if (state == ST_REFILLING) {
            refillStop("unexplained refill lockout", machine_log::RefillEnd::Stopped, millis());
        }
        refill.reset(millis());
        refillFromClo = false;
        recorderNote(machine_log::Kind::Leak,
                     static_cast<uint8_t>(machine_log::LeakLogDetail::RefillLocked),
                     unexplainedRefill.unexplainedCount(), unexplainedRefill.dispensedMl());
        soundPlay(SND_FAULT);
    }
    return locked;
}

static void foamEnterSim() {
    if (!simFoamOn) {
        foamHealth.snapshot(foamBackup);
        simFoamOn = true;
    }
}

bool machineSimFoamCycle(float rateCPerHr, uint32_t offSeconds) {
    foamEnterSim();
    const bool ok = foamHealth.recordCleanCycle(rateCPerHr, offSeconds);
    foamStatusSeen = foamHealth.status();
    return ok;
}

void machineSimFoamPreset(bool degraded) {
    foamEnterSim();
    foamHealth.reset();
    for (uint8_t i = 0; i < machine_policy::kFoamBaselineSamples; i++) {
        foamHealth.recordCleanCycle(0.45f, 16000);
    }
    if (degraded) {
        for (uint8_t i = 0; i < machine_policy::kFoamRollingWindow + machine_policy::kFoamDegradedConfirm; i++) {
            foamHealth.recordCleanCycle(1.15f, 6260);
        }
    }
    foamStatusSeen = foamHealth.status();
}

void machineSimFoamOff() {
    if (!simFoamOn) return;
    simFoamOn = false;
    foamHealth.load(foamBackup);
    foamStatusSeen = foamHealth.status();
}

// ── Peristaltic tube care & reed-to-reed wear watch ───────────────────────
enum class RecircPhase : uint8_t {
    Idle = 0,
    ValveLead,
    Pumping,
    ValveSettle,
};

static machine_policy::TubeCare       tubeCare;
static machine_policy::TubeWearWatch  tubeWear[machine_policy::kTubeCareChannels];
static machine_policy::TubeWearStatus tubeWearStatusSeen[machine_policy::kTubeCareChannels] = {
    machine_policy::TubeWearStatus::Calibrating,
    machine_policy::TubeWearStatus::Calibrating,
};
static bool                           simTubeWearOn = false;
static machine_policy::TubeWearSnapshot tubeWearBackup[machine_policy::kTubeCareChannels];

static uint32_t    tubeClockBaseS   = 0;
static uint32_t    tubeClockBaseMs  = 0;
static uint32_t    tubeClockPollMs  = 0;
static RecircPhase recircPhase      = RecircPhase::Idle;
static uint8_t     recircChannel    = 0;
static uint32_t    recircPhaseMs    = 0;
static uint32_t    recircPulseMs    = 0;
static bool        recircIoFaulted  = false;
static bool        recircManual     = false;

static const uint32_t kTubeClockPollMs = 60000UL;

static uint32_t tubeClockNow(uint32_t now) {
    if (tubeClockBaseS == 0) return 0;
    return tubeClockBaseS + (now - tubeClockBaseMs) / 1000UL;
}

static void tubeSyncClockInternal(uint32_t clockS, uint32_t now) {
    if (clockS == 0) return;
    tubeClockBaseS  = clockS;
    tubeClockBaseMs = now;
    tubeCare.syncClock(clockS);
}

void machineTubeSyncClock(uint32_t clockS) {
    tubeSyncClockInternal(clockS, millis());
}

static void tubeCareNoteActivity(uint8_t channel) {
    tubeCare.noteActivity(channel & 1, tubeClockNow(millis()));
}

static void tubeWearLogTransition(uint8_t ch, machine_policy::TubeWearStatus next) {
    if (next == tubeWearStatusSeen[ch]) return;
    const machine_policy::TubeWearStatus prev = tubeWearStatusSeen[ch];
    tubeWearStatusSeen[ch] = next;
    if (simTubeWearOn) return;
    machine_log::TubeCareLogDetail detail = machine_log::TubeCareLogDetail::Calibrated;
    if (next == machine_policy::TubeWearStatus::Worn) {
        detail = machine_log::TubeCareLogDetail::Worn;
        Serial.printf("\n[machine] tube %s: WEAR WARNING — reed span %lu ms vs %lu ms baseline (%.2fx, >25%% slower)\n",
                      kPump[ch].who,
                      (unsigned long)tubeWear[ch].smoothedMs(),
                      (unsigned long)tubeWear[ch].baselineMs(),
                      tubeWear[ch].ratio());
    } else if (next == machine_policy::TubeWearStatus::Healthy &&
               prev == machine_policy::TubeWearStatus::Worn) {
        detail = machine_log::TubeCareLogDetail::Recovered;
    } else if (next == machine_policy::TubeWearStatus::Healthy) {
        detail = machine_log::TubeCareLogDetail::Calibrated;
        Serial.printf("\n[machine] tube %s: baseline calibrated at %lu ms (%u spans)\n",
                      kPump[ch].who,
                      (unsigned long)tubeWear[ch].baselineMs(),
                      (unsigned)tubeWear[ch].sampleCount());
    } else {
        return;
    }
    recorderNote(machine_log::Kind::TubeCare,
                 machine_log::detailOf(ch, static_cast<uint8_t>(detail)),
                 tubeWear[ch].smoothedMs(),
                 tubeWear[ch].baselineMs(),
                 static_cast<int16_t>(tubeWear[ch].ratioX100()));
}

static void tubeWearFlush(uint8_t channel, uint32_t now) {
    const uint8_t ch = channel & 1;
    if (!pumpAttached[ch] || pumpWearDir[ch] == machine_policy::LevelMotion::Still) return;
    const uint32_t dt = now - pumpWearStartMs[ch];
    pumpWearStartMs[ch] = now;
    if (dt > 0 && !simTubeWearOn) {
        tubeWear[ch].addPumpOnMs(dt, pumpWearDir[ch]);
    }
}

static void tubeWearObserve(uint8_t channel, uint8_t closedMask, machine_policy::LevelMotion dir) {
    const uint8_t ch = channel & 1;
    if (simTubeWearOn) return;
    if (tubeWear[ch].observeReeds(closedMask, dir)) {
        tubeWearLogTransition(ch, tubeWear[ch].status());
    }
}

static void tubeWearOnReeds(uint8_t channel, uint8_t closedMask, uint32_t now) {
    const uint8_t ch = channel & 1;
    tubeWearFlush(ch, now);
    const machine_policy::LevelMotion dir = levelMotionFor(ch);
    const bool trackDir =
        (state == ST_POURING && pourChannel == ch) ||
        (state == ST_PUMPING && hold == HOLD_PRIME && channelNow == ch && !primeIoFaulted) ||
        (state == ST_CLEANING && cleanChannel == ch &&
         (dir == machine_policy::LevelMotion::Rising ||
          dir == machine_policy::LevelMotion::Falling));
    if (trackDir) {
        tubeWearObserve(ch, closedMask, dir);
    }
}

static void tubeCarePersist() {
    if (simTubeWearOn) return;
    if (!tubeCare.dirty() && !tubeWear[0].dirty() && !tubeWear[1].dirty()) return;
    machine_policy::TubeCareSnapshot snap;
    for (uint8_t ch = 0; ch < machine_policy::kTubeCareChannels; ++ch) {
        tubeCare.snapshotChannel(ch, snap.recirc[ch]);
        tubeWear[ch].snapshot(snap.wear[ch]);
    }
    tubeCareStoreSave(snap);
    tubeCare.markSaved();
    tubeWear[0].markSaved();
    tubeWear[1].markSaved();
}

static void tubeWearDisturb(uint8_t channel) {
    const uint8_t ch = channel & 1;
    if (!simTubeWearOn) tubeWear[ch].onDisturbance();
}

static void recircBeforeFaultPark() {
    if (state != ST_RECIRC) return;
    recircIoFaulted = true;
    pumpPark(recircChannel);
}

static void recircAbortImmediate(uint32_t now) {
    (void)now;
    if (state != ST_RECIRC) return;
    pumpPark(recircChannel);
    if (recircIoFaulted || !pcba::expanders().initialized()) {
        if (!pcba::expanders().outputsKnownParked()) pcba::expanders().parkAll();
    } else if (!applyOutputs(0)) {
        pcba::expanders().parkAll();
    }
    recircPhase     = RecircPhase::Idle;
    recircIoFaulted = false;
    recircManual    = false;
    led(PIN_LED_ACT, false);
    state = ST_IDLE;
}

static void recircStopRequest(uint32_t now) {
    if (state != ST_RECIRC) return;
    if (recircPhase == RecircPhase::Pumping) {
        pumpPark(recircChannel);
        recircPhase   = RecircPhase::ValveSettle;
        recircPhaseMs = now;
        recircManual  = false;
        return;
    }
    recircAbortImmediate(now);
}

static bool recircSafeToStart(bool manual) {
    if (state != ST_IDLE) return false;
    if (!pcba::expanders().initialized()) return false;
    if (machineGasTripped() || machineLeakTripped() || machineRefillLeakLocked()) return false;
    if (movingNow()) return false;
    if (!manual && (sweep.owed() || refill.owed())) return false;
    return true;
}

static bool recircStart(uint8_t channel, uint32_t now, bool manual) {
    if (channel >= machine_policy::kTubeCareChannels) return false;
    if (!recircSafeToStart(manual)) return false;

    const machine_policy::ActuatorPlan plan =
        machine_policy::canonicalPlan(machine_policy::recircOperation(channel));
    if (!machine_policy::isPlanSafe(plan, machine_policy::SafetyContext{false}) ||
        !applyOutputs(plan.valves)) {
        if (!pcba::expanders().outputsKnownParked()) pcba::expanders().parkAll();
        return false;
    }

    recircChannel   = channel;
    recircPulseMs   = tubeCare.nextPulseMs(channel);
    recircPhase     = RecircPhase::ValveLead;
    recircPhaseMs   = now;
    recircIoFaulted = false;
    recircManual    = manual;
    state           = ST_RECIRC;
    led(PIN_LED_ACT, true);
    char names[24];
    Serial.printf("\n[machine] tube %s: %s recirc jog — valves %s open, %lu ms pulse\n",
                  kPump[channel].who, manual ? "manual" : "48h idle",
                  valveNames(plan.valves, names, sizeof(names)),
                  (unsigned long)recircPulseMs);
    return true;
}

static void tubeCareService(uint32_t now) {
    tubeCare.tick(now);

    if (state == ST_IDLE && now - tubeClockPollMs >= kTubeClockPollMs) {
        tubeClockPollMs = now;
        const uint32_t clk = rtcClock();
        if (clk != 0) tubeSyncClockInternal(clk, now);
    }

    if (state == ST_RECIRC) {
        if (recircIoFaulted || machineGasTripped() || machineLeakTripped() ||
            !pcba::expanders().initialized()) {
            recircAbortImmediate(now);
            return;
        }
        switch (recircPhase) {
            case RecircPhase::ValveLead:
                if (now - recircPhaseMs < machine_policy::kTubeCareValveLeadMs) return;
                if (!pumpDrive(recircChannel)) {
                    recircAbortImmediate(now);
                    return;
                }
                recircPhase   = RecircPhase::Pumping;
                recircPhaseMs = now;
                return;

            case RecircPhase::Pumping:
                if (now - recircPhaseMs < recircPulseMs) return;
                pumpPark(recircChannel);
                recircPhase   = RecircPhase::ValveSettle;
                recircPhaseMs = now;
                return;

            case RecircPhase::ValveSettle: {
                if (now - recircPhaseMs < machine_policy::kTubeCareValveSettleMs) return;
                const uint8_t ch = recircChannel;
                const bool closed = applyOutputs(0);
                if (!closed) pcba::expanders().parkAll();
                recircPhase     = RecircPhase::Idle;
                recircIoFaulted = false;
                recircManual    = false;
                led(PIN_LED_ACT, false);
                state = ST_IDLE;
                const uint32_t ranMs = tubeCare.completeJog(ch, tubeClockNow(now));
                Serial.printf("\n[machine] tube %s: recirc jog done (%lu ms, #%lu, next %lu ms)\n",
                              kPump[ch].who, (unsigned long)ranMs,
                              (unsigned long)tubeCare.jogCount(ch),
                              (unsigned long)tubeCare.nextPulseMs(ch));
                recorderNote(machine_log::Kind::TubeCare,
                             machine_log::detailOf(ch, static_cast<uint8_t>(machine_log::TubeCareLogDetail::Jog)),
                             ranMs, tubeCare.jogCount(ch));
                return;
            }

            case RecircPhase::Idle:
                recircAbortImmediate(now);
                return;
        }
        return;
    }

    if (!recircSafeToStart(false)) return;
    const int8_t dueCh = tubeCare.nextDueChannel();
    if (dueCh >= 0) {
        recircStart(static_cast<uint8_t>(dueCh), now, false);
    }
}

bool machineTubeJogBegin(uint8_t channel) {
    if (!recircStart(channel, millis(), true)) {
        soundPlay(SND_REFUSE);
        return false;
    }
    return true;
}

void machineTubeCare(MachineTubeCare &out) {
    out = {};
    out.jogRunning = state == ST_RECIRC;
    out.jogChannel = recircChannel;
    for (uint8_t ch = 0; ch < machine_policy::kTubeCareChannels; ++ch) {
        MachineTubeChannel &c = out.channel[ch];
        c.idleMs             = tubeCare.idleMs(ch);
        c.nextPulseMs        = tubeCare.nextPulseMs(ch);
        c.jogIndex           = tubeCare.jogIndex(ch);
        c.jogCount           = tubeCare.jogCount(ch);
        c.lastActivityClockS = tubeCare.lastActivityClockS(ch);
        c.wearStatus         = static_cast<uint8_t>(tubeWear[ch].status());
        c.wearWarning        = tubeWear[ch].worn();
        c.wearSimulated      = simTubeWearOn;
        c.baselineMs         = tubeWear[ch].baselineMs();
        c.smoothedMs         = tubeWear[ch].smoothedMs();
        c.lastSpanMs         = tubeWear[ch].lastSpanMs();
        c.ratioX100          = tubeWear[ch].ratioX100();
        c.sampleCount        = tubeWear[ch].sampleCount();
        c.slowStreak         = tubeWear[ch].slowStreak();
        c.anchorReed         = tubeWear[ch].anchorReed();
        c.accumPumpMs        = tubeWear[ch].accumPumpMs();
        const bool reedEmpty = reedCacheValid && ((reedMaskFor(ch) & machine_policy::kReservoirReedEmpty) != 0);
        const bool levelEmpty = reservoirLevel[ch].known() && reservoirLevel[ch].segments() == 0;
        c.reservoirEmpty     = reedEmpty || levelEmpty;
    }
}

bool machineTubeWearWarning(uint8_t channel) {
    return channel < machine_policy::kTubeCareChannels && tubeWear[channel].worn();
}

bool machineTubeWearAnyWarning() {
    return tubeWear[0].worn() || tubeWear[1].worn();
}

void machineTubeWearReset(uint8_t channel) {
    if (channel >= machine_policy::kTubeCareChannels) return;
    if (simTubeWearOn) machineSimTubeWearOff();
    tubeWear[channel].reset();
    tubeWearStatusSeen[channel] = tubeWear[channel].status();
    recorderNote(machine_log::Kind::TubeCare,
                 machine_log::detailOf(channel, static_cast<uint8_t>(machine_log::TubeCareLogDetail::Reset)),
                 0, 0);
    Serial.printf("\n[machine] tube %s: wear baseline reset — calibrating over next %u reed spans\n",
                  kPump[channel].who, (unsigned)machine_policy::kTubeWearBaselineSamples);
}

const char *machineTubeWearStatusName(uint8_t status) {
    return machine_policy::tubeWearStatusName(static_cast<machine_policy::TubeWearStatus>(status));
}

bool machineSimTubeWearSpan(uint8_t channel, uint32_t spanMs) {
    if (channel >= machine_policy::kTubeCareChannels) return false;
    if (!simTubeWearOn) {
        for (uint8_t ch = 0; ch < machine_policy::kTubeCareChannels; ++ch) {
            tubeWear[ch].snapshot(tubeWearBackup[ch]);
        }
        simTubeWearOn = true;
    }
    const bool ok = tubeWear[channel].recordSpan(spanMs);
    if (ok) tubeWearStatusSeen[channel] = tubeWear[channel].status();
    return ok;
}

void machineSimTubeWearOff() {
    if (!simTubeWearOn) return;
    simTubeWearOn = false;
    for (uint8_t ch = 0; ch < machine_policy::kTubeCareChannels; ++ch) {
        tubeWear[ch].load(tubeWearBackup[ch]);
        tubeWearStatusSeen[ch] = tubeWear[ch].status();
    }
}

// ── Setup and service ─────────────────────────────────────────────────────
void machineBegin() {
    soundBegin(PIN_BUZZ);   // the coil is parked before anything else runs
    for (int pin : kActuators) pinMode(pin, INPUT);
    parkStraps();
    pinMode(PIN_LED_ACT, OUTPUT);
    led(PIN_LED_ACT, false);
    pumpTimer.stop();
    // Both relays are parked above. The cold loop starts its minimum off-time
    // from here: a board that restarted cannot know how long the compressor it
    // inherited has been stopped.
    cold.reset(millis());
    startupCooling = true;
    refill.reset(millis());
    // A refill that was owed when the power went is owed still, with the pumping time
    // already spent on it: a refill that had spent its ceiling comes up latched.
    refillOwedKept  = refillOwedLoad();
    refillSpentKept = refillSpentLoad();
    if (refillOwedKept) refill.resume(millis(), refillSpentKept);
    // A sweep that was owed when the power went is owed still, from the start of its count.
    sweep         = machine_policy::Sweep();
    sweepOwedKept = sweepOwedLoad();
    if (sweepOwedKept) sweep.owe();
    sweepBeganMs = 0;
    sweepDoneMs  = 0;
    sweepNoteMs  = 0;
    sweepNoFill  = false;
    // A move the power ended. The tank was emptied and has stood open to the air, so this is
    // a first start again: a sweep is owed, and it asks for the fill itself. The refill the
    // float asked for on its way down is dropped with the move.
    moveMode = machine_policy::Move();
    moveKept = sweepMovingLoad();
    if (moveKept) {
        machineRefillForget();
        if (!sweep.owed()) sweep.owe();
        sweepKeep(true);
        moveKeep(false);
        Serial.println("\n[machine] the power went while the machine was moving — this start owes a sweep");
    }
    refillFilledKept = refillFilledLoad();
    startAskDue      = refillFilledKept;
    refillFromClo    = false;
    {
        const uint8_t unexpCount = refillUnexplainedLoad();
        const bool    leakLocked = refillLeakLockLoad();
        const bool    armed      = refillFilledKept && !sweep.owed() && !moveMode.moving() && !refillOwedKept;
        unexplainedRefill.load(unexpCount, leakLocked, armed);
        simUnexpOn = false;
    }
    {
        machine_policy::FoamSnapshot snap;
        foamStoreLoad(snap);
        foamHealth.load(snap);
        foamStatusSeen = foamHealth.status();
        simFoamOn = false;
    }
    leakMonitor.reset();
    leakLatchKept = leakLatchLoad();
    if (leakLatchKept == machine_policy::LeakState::Leak ||
        leakLatchKept == machine_policy::LeakState::DeepFlood) {
        leakMonitor.restoreLatch(leakLatchKept);
        Serial.printf("\n[machine] persisted %s latch restored from NVS — outputs inhibited until dry and cleared\n",
                      leakMonitor.stateName());
    } else {
        leakLatchKept = machine_policy::LeakState::Unknown;
    }
    leakSilenced  = false;
    leakFaultSeen = false;
    leakFaultGate = {};
    simLeakOn     = false;
    leakSensorBegin();
    {
        const uint32_t bootNow = millis();
        tubeCare.reset(bootNow);
        machine_policy::TubeCareSnapshot tcSnap;
        tubeCareStoreLoad(tcSnap);
        for (uint8_t ch = 0; ch < machine_policy::kTubeCareChannels; ++ch) {
            tubeCare.loadChannel(ch, tcSnap.recirc[ch]);
            tubeWear[ch].load(tcSnap.wear[ch]);
            tubeWearStatusSeen[ch] = tubeWear[ch].status();
            pumpWearDir[ch]        = machine_policy::LevelMotion::Still;
            pumpWearStartMs[ch]    = bootNow;
        }
        simTubeWearOn   = false;
        tubeClockBaseS  = 0;
        tubeClockBaseMs = bootNow;
        tubeClockPollMs = bootNow;
        recircPhase     = RecircPhase::Idle;
        recircChannel   = 0;
        recircPhaseMs   = 0;
        recircPulseMs   = 0;
        recircIoFaulted = false;
        recircManual    = false;
        const uint32_t clk = rtcClock();
        if (clk != 0) tubeSyncClockInternal(clk, bootNow);
    }
    // A bench's hold is the bench's to renew: a board that restarts starts with none.
    noticeHoldKinds = 0;
    compressorRelay = false;
    refillRelay     = false;
    condenserFanOn  = false;
    pumpAttached[0] = pumpAttached[1] = false;
    coldBootMs      = millis();
    coldWatched     = false;
    coldTrouble     = false;
    coldGate        = {};
    gasGate         = {};
    coilMinTenths   = machine_log::kNoTemp;
    oneWireBegin();
    primeSession = machine_policy::PrimeSession();
    primeRunUsesSession = false;
    primeEventUsesSession = false;
    primeIoFaulted = false;
    pcba::expanders().beforeFaultPark(wetPumpBeforeFaultPark);
    fillDrawing  = false;
    fillParkAtMs = 0;
    fillOutcome  = FILL_OUTCOME_NONE;
    fillReeds    = 0xFF;
    cleanStepRunning = false;
    cleanPumpOn      = false;
    cleanIoFaulted   = false;
    cleanFillTimedOut = false;
    cleanSettleAtMs  = 0;
    cleanOutcome     = CLEAN_OUTCOME_NONE;
    cleanReeds       = 0xFF;
    airStepRunning   = false;
    airPumpOn        = false;
    airSettleAtMs    = 0;
    airOutcome       = AIR_OUTCOME_NONE;
    airReeds         = 0xFF;
    state = ST_IDLE;

    // The MCPs keep their register state across an ESP-only reset because
    // their /RESET pins are tied high. Clear every latch and prove each output
    // pin low before enabling reed pull-ups or allowing setup to finish.
    if (!pcba::expanders().begin()) {
        pinMode(PIN_LED_ERR, OUTPUT);
        led(PIN_LED_ERR, true);
    }
    // A boot that could not verify them is where the watch starts from.
    ioWasReady  = pcba::expanders().initialized();
    ioRetryAtMs = millis() + kIoRetryMs;
    ioGate      = {};
    if (!ioWasReady) ioGate.changes = 1;

    // The flow meter: open-collector into the internal pull-up, one falling
    // edge per impeller pulse.
    pour.reset();
    pinMode(PIN_FLOW, INPUT_PULLUP);
    attachInterrupt(digitalPinToInterrupt(PIN_FLOW), flowIsr, FALLING);
    flowSampleMs = millis();
}

static void primeSessionLeaseService(uint32_t now) {
    if (!primeSession.leaseExpired(now)) return;

    const machine_policy::PrimeSessionSnapshot snapshot = primeSession.snapshot();
    const uint32_t elapsed = snapshot.phase == machine_policy::PrimeSessionPhase::Running
        ? pumpingElapsedNow(now)
        : snapshot.elapsed_ms;
    if (!primeSession.cancel(snapshot.session_token,
                             machine_policy::PrimeSessionOutcome::LeaseExpired,
                             elapsed)) return;

    // A ready session expiring drives nothing. If a source was holding, park it
    // through the normal timeout path so the existing fault sound, response,
    // callbacks, and release ordering remain intact while session truth stays OFF.
    if (snapshot.phase == machine_policy::PrimeSessionPhase::Running &&
        state == ST_PUMPING && hold == HOLD_PRIME) {
        endPumping(PRIME_TIMEOUT, elapsed);
    }
}

void machineService() {
    heartbeat();
    gasService();
    const uint32_t now = millis();
    leakService(now);
    primeSessionLeaseService(now);
    primeSafetyService(now);
    fillService(now);
    cleanService(now);
    airService(now);
    selfTestService(now);
    pourService(now);
    oneWireService(now);
    coldService(now);
    refillService(now);
    reedIdleService(now);
    tubeCareService(now);
    ioService(now);
    if (state != ST_PUMPING) return;
    // A cold-loop valve/fan write can discover a fault later in this pass.
    if (hold == HOLD_PRIME && (primeIoFaulted || !pcba::expanders().initialized())) {
        endPumping(PRIME_REFUSED);
        return;
    }

    const uint32_t elapsed = pumpingElapsedNow(now);
    if (hold == HOLD_PRIME) {
        if (now - lastHoldNoteMs >= HOLD_NOTE_MS) {
            lastHoldNoteMs = now;
            holdNote(elapsed);
        }
    }

    // The hold is a heartbeat: a finger that lifts sends MSG_PRIME_STOP; a
    // display that crashes, unplugs, or loses the pair sends nothing. The head
    // stops either way. PumpTimer keeps these comparisons rollover-safe and
    // deliberately gives a stale tick priority over the hard ceiling.
    switch (pumpTimer.service(now)) {
        case machine_policy::PumpStopReason::TickTimeout:
            endPumping(PRIME_TIMEOUT, elapsed);
            break;
        case machine_policy::PumpStopReason::Ceiling:
            endPumping(PRIME_LIMIT, elapsed);
            break;
        case machine_policy::PumpStopReason::BoundedComplete:
            endPumping(PRIME_STOPPED, elapsed);
            break;
        case machine_policy::PumpStopReason::None:
        case machine_policy::PumpStopReason::Requested:
            break;
    }
}

// ── Intents ───────────────────────────────────────────────────────────────
static bool claimPump(uint8_t channel, PumpHold why, uint32_t requestedMs = 0,
                      uint32_t *acceptedMs = nullptr) {
    if (channel > 1)         return false;
    if (state != ST_IDLE)    return false;   // one operation at a time is the interlock
    if (movingNow())         return false;   // and a machine that is moving starts none
    if (machineLeakTripped()) return false;
    if (why == HOLD_PRIME) {
        if (machineGasTripped() || !pcba::expanders().initialized() || !readReeds())
            return false;
        const machine_policy::ActuatorPlan plan = machine_policy::canonicalPlan(
            channel == 0 ? machine_policy::Operation::DispenseA
                         : machine_policy::Operation::DispenseB);
        if (!machine_policy::isPlanSafe(plan, machine_policy::SafetyContext{false}) ||
            !applyOutputs(plan.valves)) return false;
    }
    if (!pumpDrive(channel, why == HOLD_PRIME ? machine_policy::LevelMotion::Falling
                                              : machine_policy::LevelMotion::Still)) {
        // A failed motor attachment must leave the wet path valve-locked.
        if (why == HOLD_PRIME && !applyOutputs(0)) pcba::expanders().parkAll();
        return false;
    }
    foamNoteDisturbance();

    const uint32_t now = millis();
    if (why == HOLD_PRIME) {
        pumpTimer.beginPrime(now);
        primeLastReedMs = now;
        primeIoFaulted = false;
    } else {
        const uint32_t accepted = pumpTimer.beginBounded(now, requestedMs);
        if (acceptedMs) *acceptedMs = accepted;
    }
    hold       = why;
    channelNow = channel;
    state      = ST_PUMPING;
    led(PIN_LED_ACT, true);
    return true;
}

static bool beginPrimePump(
    uint8_t channel,
    machine_policy::PrimeSessionOwner owner = machine_policy::PrimeSessionOwner::None,
    uint32_t holdToken = 0) {
    if (!claimPump(channel, HOLD_PRIME)) {
        if (owner != machine_policy::PrimeSessionOwner::None)
            primeSession.pumpRefused(holdToken);
        soundPlay(SND_REFUSE);
        primeEventUsesSession = owner != machine_policy::PrimeSessionOwner::None;
        announce(PRIME_REFUSED, channel, 0);
        primeEventUsesSession = false;
        return false;
    }
    primeRunUsesSession = owner != machine_policy::PrimeSessionOwner::None;
    if (owner != machine_policy::PrimeSessionOwner::None)
        primeSession.pumpStarted(owner, holdToken);
    soundPlay(SND_ENGAGE);           // the pad took — richer than a tick, and specific to a hold
    lastHoldNoteMs = millis();       // the first reading is a second in, not immediately
    Serial.printf("\n[machine] prime %s at full (IO%d -> %s.IN1 -> J13.%s)\n",
                  kPump[channel].who, kPump[channel].pin, kPump[channel].driver, kPump[channel].j13);
    primeEventUsesSession = primeRunUsesSession;
    if (machineOnPrimeState) machineOnPrimeState(PRIME_RUNNING, channel, 0);
    primeEventUsesSession = false;
    return true;
}

bool machinePrimeBegin(uint8_t channel) {
    return beginPrimePump(channel);
}

void machinePrimeTick(uint8_t channel) {
    if (state == ST_PUMPING && hold == HOLD_PRIME && channel == channelNow) {
        pumpTimer.primeTick(millis());
    }
}

void machinePrimeEnd() {
    if (state == ST_PUMPING && hold == HOLD_PRIME) endPumping(PRIME_STOPPED);
}

bool machinePrimeSessionActivate(uint8_t channel, uint32_t sessionToken) {
    return primeSession.activate(channel, sessionToken, millis());
}

bool machinePrimeSessionQuery(uint32_t sessionToken) {
    return primeSession.query(sessionToken, millis());
}

bool machinePrimeSessionCancel(uint32_t sessionToken,
                               bool tombstonePendingActivation) {
    const machine_policy::PrimeSessionSnapshot snapshot = primeSession.snapshot();
    const uint32_t elapsed = snapshot.phase == machine_policy::PrimeSessionPhase::Running
        ? pumpingElapsedNow(millis())
        : snapshot.elapsed_ms;
    if (!primeSession.cancel(sessionToken,
                             machine_policy::PrimeSessionOutcome::Canceled,
                             elapsed,
                             tombstonePendingActivation)) return false;

    if (snapshot.phase == machine_policy::PrimeSessionPhase::Running &&
        state == ST_PUMPING && hold == HOLD_PRIME) {
        endPumping(PRIME_STOPPED, elapsed);
    }
    return true;
}

bool machinePrimeSessionHoldBegin(MachinePrimeSource source,
                                  uint8_t channel,
                                  uint32_t sessionToken,
                                  uint32_t holdToken) {
    const machine_policy::PrimeSessionOwner owner = primeOwner(source);
    switch (primeSession.holdStart(owner, channel, sessionToken, holdToken, millis())) {
        case machine_policy::PrimeHoldDecision::StartPump:
            return beginPrimePump(channel, owner, holdToken);
        case machine_policy::PrimeHoldDecision::RefreshPump:
            machinePrimeTick(channel);
            return true;
        case machine_policy::PrimeHoldDecision::Ignore:
        case machine_policy::PrimeHoldDecision::StopPump:
        case machine_policy::PrimeHoldDecision::RecordStopped:
            return false;
    }
    return false;
}

bool machinePrimeSessionHoldTick(MachinePrimeSource source,
                                 uint8_t channel,
                                 uint32_t sessionToken,
                                 uint32_t holdToken) {
    if (primeSession.holdTick(primeOwner(source), channel, sessionToken,
                              holdToken, millis()) !=
        machine_policy::PrimeHoldDecision::RefreshPump) return false;
    machinePrimeTick(channel);
    return true;
}

bool machinePrimeSessionHoldEnd(MachinePrimeSource source,
                                uint8_t channel,
                                uint32_t sessionToken,
                                uint32_t holdToken) {
    const machine_policy::PrimeHoldDecision decision = primeSession.holdStop(
        primeOwner(source), channel, sessionToken, holdToken, millis());
    if (decision == machine_policy::PrimeHoldDecision::StopPump) {
        machinePrimeEnd();
        return true;
    }
    return decision == machine_policy::PrimeHoldDecision::RecordStopped;
}

void machinePrimeSessionSourceDisconnected(MachinePrimeSource source) {
    if (!primeSession.runningOwnedBy(primeOwner(source))) return;
    if (state == ST_PUMPING && hold == HOLD_PRIME) {
        endPumping(PRIME_TIMEOUT);
    } else {
        primeSession.pumpStopped(machine_policy::PrimeSessionOutcome::Timeout, 0);
    }
}

void machineReadPrimeSessionState(MachinePrimeSessionState &session) {
    const machine_policy::PrimeSessionSnapshot &snapshot = primeSession.snapshot();
    session.phase = static_cast<uint8_t>(snapshot.phase);
    session.channel = snapshot.channel;
    session.owner = static_cast<uint8_t>(snapshot.owner);
    session.outcome = static_cast<uint8_t>(snapshot.outcome);
    session.elapsedMs = snapshot.phase == machine_policy::PrimeSessionPhase::Running
        ? pumpingElapsedNow(millis())
        : snapshot.elapsed_ms;
    session.revision = snapshot.revision;
    session.sessionToken = snapshot.session_token;
    session.holdToken = snapshot.hold_token;
}

bool machinePrimeEventIsSessionOwned() { return primeEventUsesSession; }

bool machinePumpRun(uint8_t channel, uint32_t ms) {
    uint32_t acceptedMs = 0;
    if (!claimPump(channel, HOLD_TIMED, ms, &acceptedMs)) {
        soundPlay(SND_REFUSE);
        return false;
    }
    Serial.printf("\n[machine] pump %s at full for %lu ms (IO%d -> %s.IN1 -> J13.%s)\n",
                  kPump[channel].who, (unsigned long)acceptedMs, kPump[channel].pin,
                  kPump[channel].driver, kPump[channel].j13);
    return true;
}

void machineStop() {
    if      (state == ST_FILLING)  machineFillStop();
    else if (state == ST_CLEANING) machineCleanStop();
    else if (state == ST_AIRING)   machineAirStop();
    else if (state == ST_SELFTEST) machineSelfTestStop();
    else if (state == ST_POURING)  {
        pour.reset();
        flowSimUntilMs = 0;
        pourClose("stopped on request", machine_log::PourEnd::Stopped);
    }
    else if (state == ST_REFILLING) refillStop("stopped on request", machine_log::RefillEnd::Stopped, millis());
    else if (state == ST_RECIRC)   recircStopRequest(millis());
    else                           endPumping(PRIME_STOPPED);
}

MachineState machineState()     { return state; }
const char  *machineStateName() {
    switch (state) {
        case ST_PUMPING:  return "pumping";
        case ST_FILLING:  return "filling";
        case ST_CLEANING: return "cleaning";
        case ST_AIRING:   return airMode == AIR_MODE_PURGE ? "purging" : "drying";
        case ST_SELFTEST: return "self-test";
        case ST_REFILLING: return "refilling";
        case ST_POURING:  return "pouring";
        case ST_RECIRC:   return "recirculating";
        default:          return "idle";
    }
}
bool         machineIsPriming() { return state == ST_PUMPING && hold == HOLD_PRIME; }
uint8_t      machinePumpChannel()   {
    switch (state) {
        case ST_FILLING:  return fillChannel;
        case ST_CLEANING: return cleanChannel;
        case ST_AIRING:   return airStepChannelNow();
        case ST_POURING:  return pourChannel;
        case ST_RECIRC:   return recircChannel;
        default:          return channelNow;
    }
}
uint32_t     machinePumpElapsedMs() {
    return state == ST_PUMPING ? pumpingElapsedNow(millis()) : 0;
}
const char  *machinePumpName(uint8_t channel) { return kPump[channel & 1].who; }
