#include <Arduino.h>
#include <esp_ota_ops.h>

#include "fw_version.h"
#include "fw_build_time.h"   // churns every build; the banner is what reads it
#include "faucet_link.h"
#include "flavor.h"
#include "identity.h"
#include "versions.h"
#include "idle.h"
#include "link.h"
#include "machine.h"
#include "machine_policy.h"
#include "onewire.h"
#include "refill_policy.h"
#include "tube_care_policy.h"
#include "pins.h"
#include "recorder.h"
#include "rtc.h"
#include "sound.h"
#include "settings.h"
#include "cloud_auth_policy.h"
#include "wifi_policy.h"
#include "wifi_store.h"
#include "proto_msg.h"   // the channel numbers and the prime ceiling the glass uses

// ════════════════════════════════════════════════════════════
//  Home Soda Machine — appliance controller
// ════════════════════════════════════════════════════════════
//
// Runs on the main board's ESP32-WROOM-32E (U1). That board is
// hardware/pcb/pcba/pcba.tsx, drawn as hardware/wiring/esp32-pinout.mmd,
// and hardware/assembly/firmware-and-commissioning.md is the procedure
// this answers to.
//
// Three limits the parts impose, each one the firmware's alone to hold —
// §9 of that procedure queries all three per unit:
//
//   1. At most 3 solenoid valves energized at once. Eight coils on
//      MANIFOLD A draw past J1's COM contact rating and land in one
//      TBD62083. hardware/wiring/ac-wiring-schedule.md, "Solenoid COM
//      current budget".
//   2. Relay #2 (IO2) de-energized while a dispense is open. The main board
//      peaks at 3.33 A and the G Ganen is budgeted at 5 A, on one 6.7 A
//      supply. The carbonator's low reed asserts mid-pour, so the refill it
//      queues waits for the dispense window to close. machine_policy holds
//      this as kRefillDuringDispense and machineDispenseWindowOpen() is what
//      asks. A pour that begins mid-draw stops the draw before it opens its
//      path.
//   3. GPPU written on both MCP23017s. No loom carries a resistor and
//      the main board pulls none of the reed inputs, so a reed with no
//      pull-up floats.
//
// machine.cpp and its pcba_expanders driver hold all three, and machine.cpp owns
// every request that can reach a load. The
// commissioning and service commands (firmware-and-commissioning.md §6, §7,
// §9) ask it for a thing — `selftest` walks the census — and so does the
// glass. The surface that writes a pin directly is src_pcba_bench, which
// runs on a bare board with the manifold unplugged.
//
// ── What this build does ──────────────────────────────────────────────
// One flavor pump turns, held from either display inside an enclosure-opened
// prime session or bounded from the console. The funnel fill opens a channel's
// three funnel-path valves and draws with that pump for a planned 80 s, or
// until the reservoir's full reed closes, from the enclosure or the console.
// The clean cycle draws the funnel through a channel and out the faucet, then
// puts tap water through it three rounds over — a pumped tap-water fill
// until the full reed closes, then a pumped flush out the faucet until the
// empty reed closes and the tail clears the line — from the enclosure or the console.
// The air cycles sweep the flavor path dry, at the bench or the factory, or air
// a rinsed reservoir out the faucet. The pour opens the selected channel's
// dispense path on the flow meter and bursts its pump against the reading. The
// self-test walks every solenoid, the condenser fan and both pumps, one load at
// a time. Both MCP23017s boot with every output verified low and every reed
// input on its internal pull-up; status reads those inputs on explicit request.
// Relay #1 follows the cold loop against the two 1-wire probes on IO26, with
// the condenser fan, and relay #2 follows the refill against the carbonator's
// two reeds and the dispense window.

#include "ota.h"

static void console(const String &line);

// What a bare `log` prints: enough to see the last day at the faucet on one screen.
static const long kLogDefaultEntries = 40;

// ── An update on trial ────────────────────────────────────────────────────
// The Arduino core confirms a freshly updated image the instant it starts, which leaves a
// build that cannot stay up with nothing to undo it but a USB cable at J14. This image
// answers for itself instead. The bootloader keeps the image before it until this one has
// reached the loop, kept it turning for kUpdateTrialMs and put its boot in the record, and
// goes back to that image if this one restarts first. An image flashed over USB is never on
// trial.
extern "C" bool verifyRollbackLater() { return true; }

// Long enough to cover the boot, the welcome, both links coming up and the first write to
// the record. Short enough to be over before `hsm-peripheral ota` reopens this board's
// console to read its version: opening that port restarts the board, and a restart inside
// the trial is exactly what undoes an update.
static const uint32_t kUpdateTrialMs = 4000;

// Confirming writes flash, so it waits for the same idle, quiet moment the record does.
static void updateTrialService(bool mayWrite) {
    static bool settled = false;
    if (settled || !mayWrite || millis() < kUpdateTrialMs || !recorderSettled()) return;
    settled = true;
    esp_ota_img_states_t image;
    if (esp_ota_get_state_partition(esp_ota_get_running_partition(), &image) != ESP_OK ||
        image != ESP_OTA_IMG_PENDING_VERIFY) return;
    const bool kept = esp_ota_mark_app_valid_cancel_rollback() == ESP_OK;
    Serial.printf("\n[update] %s\n> ",
                  kept ? "this image is kept" : "this image could not be confirmed, and stays on trial");
    recorderNote(machine_log::Kind::Update, kept ? 1 : 0, FW_BUILD_EPOCH);
}

void setup() {
    machineBegin();   // actuators parked before anything else runs — including U8's coil

    // The console carries whole firmware images during an update, and at the
    // rate a transfer raises it to, the default 256-byte ring empties in under
    // three milliseconds — less than one pass of this loop. Anything dropped
    // there is a chunk that never arrives and a transfer that stops dead.
    Serial.setRxBufferSize(8192);
    Serial.begin(115200);
    while (!Serial && millis() < 2000) {}
    Serial.printf("\nhomesodamachine appliance  %s  (%s)\n", FW_VERSION, FW_BUILD_TIME);

    identityBegin();
    versionsBegin();
    flavorBegin();
    settingsBegin();
    wifiStoreBegin();
    idleBegin();

    // The clock quiet hours reads. Without it soundInQuietHours() is false for
    // good — a machine that guessed the hour would go quiet at the wrong one.
    rtcBegin();
    soundSetClock(rtcHour);
    machineTubeSyncClock(rtcClock());
    {
        char when[48];
        rtcStamp(when, sizeof(when));
        Serial.printf("U6 DS3231: %s\n", when);
    }
    recorderBegin();
    Serial.printf("sound: volume %u%%, quiet hours %s%s\n", soundVolume(),
                  soundQuietOn() ? "on" : "off",
                  soundInQuietHours() ? " — in force now" : "");

    Serial.printf("U2/U3 MCP23017: %s\n",
                  machineIoReady()
                      ? "outputs parked low, reed pull-ups enabled"
                      : "FAULT — outputs could not be verified parked");

    linkBegin();
    Serial.printf("J9 up on IO%d/IO%d @ %ld — enclosure prime sessions arrive here\n",
                  PIN_485_DI, PIN_485_RO, RS485_BAUD);
    faucetLinkBegin();
    Serial.printf("J3 up on IO%d/IO%d @ %ld — faucet flavor and prime controls\n",
                  PIN_FAUCET_TX, PIN_FAUCET_RX, FAUCET_BAUD);
    Serial.println("idle — actuators dark");
    Serial.println("type 'help' for what this build answers to\n");
    Serial.print("> ");

    // The machine waking up. Every actuator is already parked by the time this
    // sounds, so it says the main board reached the end of setup() and nothing
    // else — which on a line is how a unit is heard coming up without being
    // watched, and in a kitchen is just the machine saying hello.
    soundPlay(machineLeakTripped() ? SND_ALARM : machineIoReady() ? SND_WELCOME : SND_FAULT);

    // From here a loop that stops turning restarts the board. Every load is parked by a
    // boot, so a hang costs seconds with whatever was energised left on, and not the hours
    // until someone notices. The few waits that hold the loop on purpose feed the watchdog
    // themselves; `hang` on the console is how a bench sees it bite.
    enableLoopWDT();
}

static void relayOwe(uint8_t slot, bool immediate = false);
static void relayService();
static void reconcileService();
static void removePicture(uint8_t slot, bool tellFaucet);

// ── Factory reset orchestration ───────────────────────────────────────────
// Triggerable from the enclosure (J9), faucet BLE (J3), or console. Refuses if
// any pour or cycle is active. Coordinates faucet cloud/trust/image wipe,
// enclosure custom-logo wipe, and local NVS + history wipe before restarting,
// keeping the loop watchdog fed throughout and preserving calibration and epoch.
enum class FactoryResetPhase : uint8_t {
    Idle = 0,
    WaitFaucetAck,
    WaitEnclosureFlush,
    ExecuteLocal,
    WaitReboot,
};
static FactoryResetPhase factoryResetPhase = FactoryResetPhase::Idle;
static uint32_t factoryResetDeadlineMs = 0;
static bool factoryResetSentToFaucet = false;

bool factoryResetActive() {
    return factoryResetPhase != FactoryResetPhase::Idle;
}

bool factoryResetRequest(const char *origin) {
    if (factoryResetPhase != FactoryResetPhase::Idle) return true;
    if (machineState() != ST_IDLE) {
        Serial.printf("\n[reset] refused (%s) — machine is %s\n",
                      origin ? origin : "?", machineStateName());
        soundPlay(SND_REFUSE);
        return false;
    }
    idleTouched();
    faucetLinkClearFactoryResetAck();
    factoryResetSentToFaucet = faucetLinkSendFactoryReset();
    factoryResetPhase = FactoryResetPhase::WaitFaucetAck;
    factoryResetDeadlineMs = millis() + 3500UL;
    Serial.printf("\n[reset] factory reset started (%s) — waiting for faucet ack...\n",
                  origin ? origin : "?");
    return true;
}

static void factoryResetService() {
    if (factoryResetPhase == FactoryResetPhase::Idle) return;
    idleTouched();
    feedLoopWDT();
    const uint32_t now = millis();

    if (factoryResetPhase == FactoryResetPhase::WaitFaucetAck) {
        if (!factoryResetSentToFaucet && faucetLinkConnected()) {
            factoryResetSentToFaucet = faucetLinkSendFactoryReset();
        }
        FactoryResetAckPayload ack{};
        const bool acked = faucetLinkTakeFactoryResetAck(ack);
        const bool timedOut = static_cast<int32_t>(now - factoryResetDeadlineMs) >= 0;
        if (!acked && !timedOut) return;

        if (acked) {
            Serial.printf("\n[reset] faucet ack received (stage=%u, ok=%u)\n",
                          (unsigned)ack.stage, (unsigned)ack.ok);
        } else {
            Serial.println("\n[reset] faucet ack timed out after 3.5 s — continuing reset");
        }
        linkQueueFactoryReset();
        factoryResetPhase = FactoryResetPhase::WaitEnclosureFlush;
        factoryResetDeadlineMs = now + 1000UL;
        return;
    }

    if (factoryResetPhase == FactoryResetPhase::WaitEnclosureFlush) {
        if (!linkFactoryResetFlushed() &&
            static_cast<int32_t>(now - factoryResetDeadlineMs) < 0) {
            return;
        }
        factoryResetPhase = FactoryResetPhase::ExecuteLocal;
        return;
    }

    if (factoryResetPhase == FactoryResetPhase::ExecuteLocal) {
        // Erase Wi-Fi credentials, user settings (preserving and advancing epoch),
        // and the spiffs history partition. Never touch foam, refill, or sweep NVS.
        wifiStoreForget(WIFI_FORGET_ALL);
        wifiStoreFlushNow();
        settingsResetToDefaults();
        recorderEraseAll();
        factoryResetPhase = FactoryResetPhase::WaitReboot;
        factoryResetDeadlineMs = millis() + 400UL;
        return;
    }

    if (factoryResetPhase == FactoryResetPhase::WaitReboot) {
        if (static_cast<int32_t>(now - factoryResetDeadlineMs) < 0) return;
        Serial.println("\n[reset] factory reset complete — restarting");
        Serial.flush();
        ESP.restart();
    }
}

// The camera's test screen is showing until this instant. Both glasses stay lit for as long as
// it does: a photograph of a dark panel is no photograph, so the finger is reported again.
static uint32_t testScreenUntilMs = 0;

void loop() {
    // Expired heartbeat/session deadlines are terminal before either transport
    // may apply buffered input. A tick that sat behind a >2 s scheduler stall
    // cannot revive an already-overdue energized pump.
    machineService();   // the deadlines a held pump is measured against
    linkService();      // J9 frames in, replies out
    faucetLinkService();// J3 frames in, replies out
    factoryResetService();
    const bool resetting = factoryResetActive();
    settingsService(); // stamped changes out; value snapshots persist only idle and quiet
    wifiStoreService(machineState() == ST_IDLE && !soundBusy() && !resetting);
    versionsService();  // ask each display what it is running
    soundService();     // U8's step boundaries — nothing here blocks, and it must
                        // run every pass: LEDC keeps oscillating on its own, so a
                        // sequencer that stops being serviced holds the coil on.

    // The record reaches flash on the same terms as the selection below: a write stalls
    // this loop, so it waits for nothing to be running and nothing to be sounding.
    recorderService(machineState() == ST_IDLE && !soundBusy() && !resetting);
    machinePersistService(machineState() == ST_IDLE && !soundBusy() && !resetting);
    updateTrialService(machineState() == ST_IDLE && !soundBusy() && !resetting);

    // Preferences can occasionally compact a flash page. Keep that work out of
    // every pump deadline and sound step; the logo already changed locally.
    if (machineState() == ST_IDLE && !soundBusy() && !resetting) flavorService();

    // A picture the faucet has taken in, carried the last hop. This blocks for
    // seconds and takes the enclosure's panel down with it, so it waits for a
    // dark machine and for the sounder to finish — and the phone is long gone
    // by then, because nothing about the upload waited on this.
    if (machineState() == ST_IDLE && !soundBusy() && !resetting) {
        const uint8_t slot = faucetLinkTakeRelayRequest();
        if (slot != 0xFF) relayOwe(slot);
        relayService();
    }

    // A picture removed from the phone. The faucet has dropped its own copy and
    // told the machine; the rest of the removal is the machine's.
    if (machineState() == ST_IDLE && !resetting) {
        const uint8_t gone = faucetLinkTakeEraseRequest();
        if (gone != 0xFF) removePicture(gone, false);
    }

    // And whatever the two stores were never told, or were told while nobody
    // was listening.
    if (!resetting) reconcileService();

    // Presence crosses both links, so a change is published to whichever glass
    // gives the main board its next turn.
    if (testScreenUntilMs) {
        if ((long)(millis() - testScreenUntilMs) < 0) idleTouched();
        else testScreenUntilMs = 0;
    }
    // A notice that has just come up is worth lighting both glasses for: they say why
    // there is no soda.
    {
        static uint8_t noticeWas = NOTICE_NONE;
        const uint8_t notice = machineNotice();
        if (notice != NOTICE_NONE && notice != noticeWas) idleTouched();
        noticeWas = notice;
    }
    // A sweep under way is a hand on the lever and eyes on the faucet's glass, which stays
    // lit for the length of it.
    {
        MachineSweep sweep;
        machineSweep(sweep);
        if (sweep.flowing || sweep.done) idleTouched();
    }
    // So is a tank being emptied for a move.
    {
        MachineMove moving;
        machineMove(moving);
        if (moving.flowing) idleTouched();
    }
    // Someone watching a cycle or the restart countdown sees its ending before the glasses sleep.
    if (machineIsFilling() || machineIsCleaning() || machineIsAiring() ||
        machineStartupCoolingHeld() || machineLeakTripped())
        idleTouched();
    if (idleService()) {
        // An offered action is withdrawn with the light. Both glasses learn of
        // the sleep and the closed session from the same pair of publications.
        if (idleAsleep()) {
            MachinePrimeSessionState prime;
            machineReadPrimeSessionState(prime);
            if (prime.phase != PRIME_SESSION_OFF)
                machinePrimeSessionCancel(prime.sessionToken);
        }
        linkPublishIdle();
        faucetLinkPublishIdle();
        Serial.printf("\n[idle] %s\n", idleAsleep() ? "asleep" : "awake");
    }

    otaService();

    // While a transfer is open the console is a byte pipe, not a line reader:
    // the host owes an exact count and those bytes are not text.
    if (otaAwaitingHostBytes()) { otaFeedHostBytes(); return; }

    static String line;
    while (Serial.available()) {
        char c = Serial.read();
        if (c == '\r' || c == '\n') {
            if (line.length()) { console(line); Serial.print("\n> "); }
            line = "";
        } else if (line.length() < 200) {
            line += c;
        }
    }
}

// ── Console ───────────────────────────────────────────────────────────────
// The same intents the glass reaches, from a keyboard. Every one of them goes
// through machine.h; there is no command here that writes a pin.

// ── A bench's hold on the notices ─────────────────────────────────────────
// `notice hold <notice>…` from a host on this console keeps those notices off both glasses
// while the host goes on saying so; machine.h has what that does and does not change. The
// names are the host's: one it gives that this build has no notice for is said back, and
// costs nothing.
struct NoticeName { const char *name; uint8_t kind; };
static const NoticeName kNoticeNames[] = {
    {"no-water", NOTICE_NO_WATER},
    {"welcome", NOTICE_SWEEP},
    {"welcome", NOTICE_SWEEP_DONE},
    {"move", NOTICE_MOVE},
    {"leak", NOTICE_LEAK},
    {"refill-leak", NOTICE_REFILL_LEAK},
};

static const char *noticeName(uint8_t kind) {
    for (const NoticeName &n : kNoticeNames)
        if (n.kind == kind) return n.name;
    return kind == NOTICE_NONE ? "none" : "?";
}

// The names of the notices in `kinds`, each once: one name stands for both of a sweep's.
static void printNoticeNames(uint8_t kinds) {
    const size_t count = sizeof(kNoticeNames) / sizeof(kNoticeNames[0]);
    for (size_t i = 0; i < count; i++) {
        if (!((kinds >> kNoticeNames[i].kind) & 1)) continue;
        bool said = false;
        for (size_t j = 0; j < i; j++)
            said = said || (((kinds >> kNoticeNames[j].kind) & 1) &&
                            strcmp(kNoticeNames[j].name, kNoticeNames[i].name) == 0);
        if (!said) Serial.printf(" %s", kNoticeNames[i].name);
    }
}

static void noticeReport() {
    const uint8_t standing = machineNoticeStanding();
    const uint8_t held = machineNoticeHeld();
    Serial.printf("  notice   %s", noticeName(standing));
    if (!held) { Serial.println(); return; }
    Serial.print(standing != NOTICE_NONE && ((held >> standing) & 1) ? ", held off the glasses" : "");
    Serial.print(" — a host on this console holds");
    printNoticeNames(held);
    Serial.printf(" off for %lu s more\n", (unsigned long)(machineNoticeHoldLeftMs() / 1000));
}

static void cmdNotice(const String &line) {
    String rest = line.substring(6); rest.trim();
    if (rest == "release") {
        machineNoticeHold(0);
        Serial.println("\n[notice] nothing is held: the glasses say what the machine has to say");
        return;
    }
    if (rest.startsWith("hold")) {
        String names = rest.substring(4); names.trim();
        uint8_t kinds = 0;
        String unknown;
        while (names.length()) {
            const int sp = names.indexOf(' ');
            const String one = sp < 0 ? names : names.substring(0, sp);
            names = sp < 0 ? String("") : names.substring(sp + 1);
            names.trim();
            bool found = false;
            for (const NoticeName &n : kNoticeNames)
                if (one == n.name) { kinds |= (uint8_t)(1u << n.kind); found = true; }
            if (!found) { unknown += ' '; unknown += one; }
        }
        machineNoticeHold(kinds);
        Serial.print("\n[notice] held off the glasses:");
        if (!kinds) Serial.print(" nothing");
        printNoticeNames(kinds);
        if (kinds) Serial.printf(", for %lu s unless said again", (unsigned long)(kNoticeHoldLeaseMs / 1000));
        if (unknown.length()) Serial.printf("; this build has no notice called%s", unknown.c_str());
        Serial.println();
        return;
    }
    Serial.println();
    noticeReport();
}

static void help() {
    Serial.println("\n  pump <a|b> [ms]   run one flavor pump, bounded (default 2000, ceiling 60000)");
    Serial.println("  fill <a|b> [s]    the funnel fill: that channel's funnel path open and its pump drawing,");
    Serial.println("                    for s seconds (default 80) or until the reservoir's full reed closes");
    Serial.println("  clean <a|b> [rounds] [s]   the clean cycle: the funnel pumped through to the faucet, then");
    Serial.println("                    tap water pumped in until the full reed closes and pumped out the faucet");
    Serial.println("                    until the empty reed closes plus an 8 s tail, rounds times (default 3);");
    Serial.printf("                    s caps every step (default %lu funnel, %lu in, %lu out)\n",
                  (unsigned long)(machine_policy::kCleanFunnelPlannedMs / 1000),
                  (unsigned long)(machine_policy::kCleanWaterFillPlannedMs / 1000),
                  (unsigned long)(machine_policy::kCleanFlushPlannedMs / 1000));
    Serial.println("  dry [s]           dry the flavor lines: air in then through to the faucet, on each");
    Serial.println("                    channel in turn, the funnel dry and open; s caps every step");
    Serial.println("  purge <a|b> [s]   air into that reservoir, then the reservoir out the faucet until");
    Serial.println("                    its empty reed opens; s caps every step");
    Serial.println("  flow <n> [s]      pretend the meter reads n pulses per 50 ms for s seconds (default 5):");
    Serial.println("                    the selected channel pours as if carbonated water were flowing");
    Serial.println("  selftest          every solenoid in turn, the fan, then each pump — one at a time");
    Serial.println("  thermal           the 1-wire bus: every ROM found, its family and its last reading");
    Serial.println("  unit [f|c]        read or set the machine's temperature display unit");
    Serial.println("  refill clear      leave a latched refill TIMEOUT or FAULT and try again");
    Serial.println("  refill latch      stand a refill latched as one that spent its ceiling does");
    Serial.println("  refill forget     drop a refill that is owed, and the flash's note of it");
    Serial.println("  refill fill       fill the carbonator now, whatever its reeds read: until the high");
    Serial.println("                    reed closes or the pumping ceiling, as any refill");
    Serial.println("  refill status     carbonator refill & unexplained-refill watch status");
    Serial.println("  refill sim unexplained   advance unexplained-refill counter (2 trips lockout)");
    Serial.println("  refill leak clear clear latched unexplained-refill lockout");
    Serial.println("  leak [status|silence|clear [force]|sim <dry|leak|flood|fault|sel-fault|off|freq <r> <s>>]");
    Serial.println("                    HSM-0589 sump leak stick (SIG-13 IO23/IO27) status & bench simulation");
    Serial.println("  foam [status|reset|sim <cycle <C/hr> [off_s]|healthy|degraded|off>]");
    Serial.println("                    passive cold-core idle warm-up foam health watch");
    Serial.println("  tube [status|jog <a|b>|wear reset <a|b|all>|sim <span <a|b> <ms>|off>]");
    Serial.println("                    48h idle closed-loop recirculation jog & reed-to-reed tube wear watch");
    Serial.println("  sweep             whether the carbonator owes a sweep of its air, and how far one has got");
    Serial.println("  sweep owe         the tank was drained and opened: hold its first fill until the lever at");
    Serial.println("                    the faucet has let CO2 carry the air out; drops any refill that is owed");
    Serial.println("  sweep skip        give the sweep up and fill without it, as the welcome's Skip does; with");
    Serial.println("                    gas moving, the fill waits for the lever to be let go");
    Serial.println("  sweep forget      drop a sweep that is owed and ask for nothing; with gas moving, the");
    Serial.println("                    meter is the pour's again once the lever is let go");
    Serial.println("  move              the machine is to be moved: from now no refill, no pour and no cycle,");
    Serial.println("                    the faucet says to empty the tank, and the start after the plug comes");
    Serial.println("                    out owes a sweep, as Move the machine on its display does");
    Serial.println("  move cancel       call the move off");
    Serial.println("  factory-reset confirm   erase Wi-Fi, trusted phones, flavor names, custom logos, settings & history");
    Serial.println("  hang              stop the loop turning, to see the watchdog restart the board");
    Serial.printf("  log [n|all|status]   the machine's record: its newest n entries (default %ld),\n",
                  kLogDefaultEntries);
    Serial.println("                    every entry it holds, or where the ring stands");
    Serial.println("  sim tank <C> coil <C>   put a reading at the top of the cold loop; -- for a probe");
    Serial.println("                    that does not answer. The policy, the relays and the fan then run");
    Serial.println("                    for real on it");
    Serial.println("  sim reeds <low|high|both|none>   the same for the carbonator's two reeds");
    Serial.println("  sim off           back to the probes and the expanders");
    Serial.println("  stop              end whatever is running");
    Serial.println("  status            machine state, uptime, heap");
    Serial.println("  flavor [a|b]      selected flavor (main-board-owned and persisted)");
    Serial.printf ("  ratio [a|b] [%u-%u]  what a channel pours at, 1:n water to concentrate (persisted)\n",
                   FLAVOR_RATIO_MIN, FLAVOR_RATIO_MAX);
    Serial.printf ("  art [a|b <0-%u>]  change one channel; art <first> <second> explicitly sets both\n",
                   FLAVOR_ART_COUNT - 1);
    Serial.println("  link              J9 enclosure display and J3 faucet links");
    Serial.println("  ping              put a frame on the pair and read its echo back");
    Serial.println("  display usb       make the externally-powered display reattach to USB");
    Serial.println("  wake              light both glasses, as a finger on either would");
    Serial.println("  idle              awake or asleep, and how far into the quiet stretch");
    Serial.println("  test [s|off]      the camera's test screen on the enclosure, s seconds (default 120)");
    Serial.println("  ui <page> [a|b] [go]   a customer page on the enclosure: choose, prime, fill, clean,");
    Serial.println("                    settings or sensors; with a flavor, that flavor's own page; go presses START");
    Serial.println("  ui notice [go|no]      the notice the enclosure puts up, and one of its two answers: no");
    Serial.println("                    water's Try again or Not now, the welcome's OK or Skip, then Skip's Skip");
    Serial.println("                    or Cancel; a move answers only to no, its Cancel");
    Serial.println("  notice [hold <name>…|release]   keep named notices off both glasses while a bench");
    Serial.println("                    host goes on asking: no-water, welcome, move");
    Serial.println("  sound <name>      play one of the machine's sounds; 'sound list' names them");
    Serial.println("  volume [0-100]    how loud everything but the alarm is (persisted)");
    Serial.println("  quiet [on|off] [start] [end] [pct]   quiet hours, off the DS3231 (persisted)");
    Serial.println("  rtc [set <YYYY-MM-DD> <HH:MM:SS>]    the clock quiet hours reads");
    Serial.println("  ota [<self|faucet|enclosure|art> <size> <crc32> | cloud [check|install]]   firmware over link or Wi-Fi");
    Serial.println("  cloud             cloud relay status, active phones, RTC sync and direct-OTA state");
    Serial.println("  versions          what each board on this machine is running");
    Serial.println("  identity [<name>] the model and unit a phone sees, and what to call it");
    Serial.println("  ble               the radio, asked of the display that has it");
    Serial.println("  trust [forget]    how many phones the faucet trusts; 'forget' forgets every one");
    Serial.println("  trust yes|no      answer the trust ask that is up, as a tap on a display would");
    Serial.println("  images            what pictures each display holds; 'images sync' reconciles now,");
    Serial.println("                    'images erase|relay|test <slot>' act on one");
    Serial.println("  wifi [status|scan|connect <ssid> [pass]|forget]   home Wi-Fi over the faucet radio");
    Serial.println("  wifi on|off|live|<KB>[q]   the radio bench: the enclosure sinks, the faucet sends");
    Serial.println("  bench j3 [<KB>]   push at J3 as fast as its window will take frames");
    Serial.println("  help              this");
    Serial.println("\n  The enclosure opens prime mode for one flavor. Either display can then");
    Serial.println("  own the held pump; it stops on lift, a stale hold/session, disconnect, or at");
    Serial.printf("  the %lu s ceiling.\n", (unsigned long)(PRIME_MAX_MS / 1000));
}

static void status() {
    Serial.printf("\n%s  %s\n", FW_VERSION, FW_BUILD_TIME);
    Serial.printf("  state    %s", machineStateName());
    if (machineState() == ST_PUMPING)
        Serial.printf(" — pump %s, %lu ms in%s", machinePumpName(machinePumpChannel()),
                      (unsigned long)machinePumpElapsedMs(),
                      machineIsPriming() ? " (held from the glass)" : "");
    if (machineState() == ST_FILLING) {
        MachineFillState fill;
        machineReadFillState(fill);
        Serial.printf(" — fill %s, %lu of %lu ms, reservoir reeds %02X",
                      machinePumpName(fill.channel), (unsigned long)fill.elapsedMs,
                      (unsigned long)fill.plannedMs, fill.reeds);
    }
    if (machineState() == ST_POURING)
        Serial.printf(" — pour %s at 1:%u, %lu bursts", machinePumpName(machinePumpChannel()),
                      flavorRatio(machinePumpChannel()), (unsigned long)machinePourCycles());
    if (machineState() == ST_AIRING) {
        MachineAirState air;
        machineReadAirState(air);
        Serial.printf(" — %s, step %u of %u, %s on pump %s, %lu of %lu ms, about %lu s left, reeds %02X",
                      air.mode == AIR_MODE_PURGE ? "purge" : "dry", (unsigned)(air.stepIndex + 1),
                      (unsigned)air.steps,
                      air.step == AIR_STEP_IN ? "air in" : air.step == AIR_STEP_THROUGH ? "air through" : "air out",
                      machinePumpName(air.channel), (unsigned long)air.stepElapsedMs,
                      (unsigned long)air.stepPlannedMs, (unsigned long)(air.cycleLeftMs / 1000), air.reeds);
    }
    if (machineState() == ST_CLEANING) {
        MachineCleanState clean;
        machineReadCleanState(clean);
        Serial.printf(" — clean %s, round %u of %u, %s %lu of %lu ms, about %lu s left, "
                      "reservoir reeds %02X",
                      machinePumpName(clean.channel), (unsigned)clean.round, (unsigned)clean.rounds,
                      clean.step == CLEAN_STEP_FUNNEL ? "funnel"
                      : clean.step == CLEAN_STEP_FLUSH ? "flush" : "water fill",
                      (unsigned long)clean.stepElapsedMs, (unsigned long)clean.stepPlannedMs,
                      (unsigned long)(clean.cycleLeftMs / 1000), clean.reeds);
    }
    Serial.printf("\n  uptime   %lu s\n", millis() / 1000);
    Serial.printf("  heap     %lu bytes free\n", (unsigned long)ESP.getFreeHeap());
    Serial.printf("  flavor   %s — %s%s\n", machinePumpName(flavorSelected()),
                  flavorEstablished() ? "main-board-owned" : "awaiting first faucet sync",
                  flavorPersisted() ? ", persisted" : ", persistence pending");
    Serial.printf("  ratio    A 1:%u, B 1:%u\n", flavorRatio(0), flavorRatio(1));
    if (flavorName(0)[0] || flavorName(1)[0]) {
        Serial.printf("  names    A '%s', B '%s'\n", flavorName(0), flavorName(1));
    }
    Serial.printf("  flow     %lu pulses since boot on IO%d\n", (unsigned long)machineFlowPulsesTotal(), PIN_FLOW);
    {
        MachineLevels lv;
        machineLevels(lv);
        char a[8], b[8];
        if (lv.level[0] == LEVEL_UNKNOWN) snprintf(a, sizeof(a), "?"); else snprintf(a, sizeof(a), "%u", lv.level[0]);
        if (lv.level[1] == LEVEL_UNKNOWN) snprintf(b, sizeof(b), "?"); else snprintf(b, sizeof(b), "%u", lv.level[1]);
        Serial.printf("  level    A %s/%u, B %s/%u%s — carbonator low=%s high=%s\n", a, LEVEL_SEGMENTS,
                      b, LEVEL_SEGMENTS, lv.valid ? "" : " (reeds not read lately)",
                      lv.carbLow ? "yes" : "no", lv.carbHigh ? "yes" : "no");
    }
    MachineIoStatus io;
    const bool ioHealthy = machineReadIoStatus(io);
    Serial.printf("  expanders %s — cfg=%s, plan=%s, parked=%s, OLATA=%02X/%02X, GPPUB=%02X/%02X\n",
                  ioHealthy ? "healthy" : "FAULT",
                  io.configurationVerified ? "ok" : "bad",
                  io.outputsMatchPlan ? "ok" : "bad",
                  io.outputsKnownParked ? "yes" : "NO",
                  io.outputLatchA20, io.outputLatchA21, io.pullupsB20, io.pullupsB21);
    if (io.reedsValid) {
        Serial.printf("  reeds    raw=%02X/%02X, closed A=%X B=%X, carbonator low=%s high=%s\n",
                      io.rawReedsA, io.rawReedsB,
                      io.reservoirAClosedMask, io.reservoirBClosedMask,
                      io.carbonatorLowClosed ? "yes" : "no",
                      io.carbonatorHighClosed ? "yes" : "no");
    } else {
        Serial.printf("  io fault %s at 0x%02X register 0x%02X\n",
                      machineIoFaultName(io.fault), io.faultAddress, io.faultRegister);
    }
    {
        const uint16_t open = machineValvesOpen();
        if (!open) {
            Serial.println("  valves   all closed");
        } else {
            Serial.print("  valves   open:");
            for (uint8_t v = 0; v < 11; v++)
                if (open & (1u << v)) Serial.printf(" V-%c", 'A' + v);
            Serial.println();
        }
    }
    {
        MachineThermal t;
        machineThermal(t);
        Serial.printf("  relays   compressor %s (IO19), refill %s (IO2)\n",
                      t.compressorRelay ? "CLOSED" : "open",
                      t.refillRelay ? "CLOSED" : "open");
        Serial.print("  cold     ");
        if (t.tankValid) Serial.printf("tank %.2f C", t.tankC); else Serial.print("tank --");
        if (t.coilValid) Serial.printf(", coil %.2f C", t.coilC); else Serial.print(", coil --");
        Serial.printf(", %s", machineColdStateName(t.coldState));
        if (t.holdRemainingMs) Serial.printf(" (%lu s left)", (unsigned long)(t.holdRemainingMs / 1000));
        Serial.printf(", %u probe%s on IO26\n", t.probeCount, t.probeCount == 1 ? "" : "s");
        Serial.printf("  refill   %s", machineRefillStateName(t.refillState));
        if (t.refillPumpedMs)
            Serial.printf(", %lu s on the pump%s", (unsigned long)(t.refillPumpedMs / 1000),
                          t.refillState == (uint8_t)machine_policy::RefillState::Filling
                              ? " so far" : " in the last draw");
        Serial.println();
        if (t.simulated)
            Serial.println("  SIMULATED — readings injected from this console, not read off a probe");
    }
    {
        MachineProtection p;
        machineProtection(p);
        Serial.printf("  leak     %s%s%s (ref=%lu Hz, sense=%lu Hz, ratio=%.3f)%s\n",
                      machineLeakStateName(p.leakState),
                      p.leakLatched ? " LATCHED" : "",
                      p.leakSilenced ? " silenced" : "",
                      (unsigned long)p.leakRefHz, (unsigned long)p.leakSenseHz,
                      p.leakRatioX1000 / 1000.0f,
                      p.leakSimulated ? " [SIM]" : "");
        Serial.printf("  unexp    %u/%u%s (dispensed %lu mL since last CHI, %s)\n",
                      (unsigned)p.unexplainedCount,
                      (unsigned)machine_policy::kUnexplainedRefillLimit,
                      p.refillLocked ? " LOCKED" : "",
                      (unsigned long)p.dispensedMl,
                      p.refillArmed ? "armed" : "unarmed");
        Serial.printf("  foam     %s — %u clean cycles",
                      machineFoamStatusName(p.foamStatus), (unsigned)p.foamSamples);
        if (p.foamSamples > 0) {
            Serial.printf(", cur %.2f C/hr", p.foamCurrentCPerHr);
            if (p.foamBaselineCPerHr > 0.0f) {
                Serial.printf(", base %.2f C/hr (%.2fx)", p.foamBaselineCPerHr, p.foamRatio);
            }
            if (p.foamLastOffS > 0) {
                Serial.printf(", last off %lu min", (unsigned long)(p.foamLastOffS / 60UL));
            }
        }
        if (p.foamTracking) {
            Serial.printf(", tracking %lu s", (unsigned long)p.foamTrackingElapsedS);
        }
        if (p.foamSimulated) Serial.print(" [SIM]");
        Serial.println();
    }
    {
        MachineTubeCare tc;
        machineTubeCare(tc);
        for (uint8_t ch = 0; ch < 2; ++ch) {
            const MachineTubeChannel &c = tc.channel[ch];
            Serial.printf("  tube %s   idle %luh%02lum, jogs=%lu (next %lu ms), wear=%s",
                          machinePumpName(ch),
                          (unsigned long)(c.idleMs / 3600000UL),
                          (unsigned long)((c.idleMs / 60000UL) % 60UL),
                          (unsigned long)c.jogCount,
                          (unsigned long)c.nextPulseMs,
                          machineTubeWearStatusName(c.wearStatus));
            if (c.sampleCount > 0) {
                Serial.printf(" (%u spans, cur %lu ms, base %lu ms, %u.%02ux)",
                              (unsigned)c.sampleCount,
                              (unsigned long)c.smoothedMs,
                              (unsigned long)c.baselineMs,
                              (unsigned)(c.ratioX100 / 100u),
                              (unsigned)(c.ratioX100 % 100u));
            }
            if (c.wearWarning) Serial.print(" [WEAR WARNING >25%]");
            if (c.wearSimulated) Serial.print(" [SIM]");
            Serial.println();
        }
    }
    noticeReport();

    char when[48];
    rtcStamp(when, sizeof(when));
    Serial.printf("  clock    %s\n", when);
    Serial.printf("  gas      %s (%u mV on the divided DOUT)\n",
                  machineGasTripped() ? "TRIPPED — alarm sounding" : "clear",
                  (unsigned)analogReadMilliVolts(PIN_GAS_DOUT));
    Serial.printf("  volume   %u%%", soundVolume());
    if (soundQuietOn())
        Serial.printf(", quiet hours %02u:00-%02u:00 at %u%%%s",
                      soundQuietStart(), soundQuietEnd(), soundQuietVolume(),
                      soundInQuietHours() ? " — IN FORCE" : "");
    else
        Serial.print(", quiet hours off");
    Serial.println();
    if (soundBusy()) {
        const Sound *sp = soundInfo(soundPlaying());
        Serial.printf("  sounding %s\n", sp ? sp->name : "?");
    }
}

// ── Sound ─────────────────────────────────────────────────────────────────
static SoundId soundByName(const String &name) {
    for (uint8_t i = 1; i < SND_COUNT; i++) {
        const Sound *sp = soundInfo((SoundId)i);
        if (sp && name.equalsIgnoreCase(sp->name)) return (SoundId)i;
    }
    return SND_NONE;
}

// What each sound is worth, spelled out: the priority that decides whether it
// survives a collision, and the level it would actually play at right now — which
// is 0 for everything but the alarm once volume reaches 0.
static void soundList() {
    Serial.println("\n  name     priority  plays at  notes");
    static const char *kPrio[] = {"ui", "event", "fault", "ALARM"};
    for (uint8_t i = 1; i < SND_COUNT; i++) {
        const Sound *sp = soundInfo((SoundId)i);
        if (!sp) continue;
        uint8_t lvl = soundLevelFor((SoundId)i);
        Serial.printf("  %-8s %-9s %4u%%     %s%s\n", sp->name, kPrio[sp->priority], lvl,
                      (sp->flags & SND_F_UNSILENCEABLE) ? "cannot be silenced" : "",
                      sp->repeats == SOUND_FOREVER ? " — loops until stopped" : "");
    }
    Serial.println("\n  A request below what is already sounding is dropped, not queued:");
    Serial.println("  there is one coil, and a tick arriving mid-chime is worth less than");
    Serial.println("  the chime finishing.");
}

static void cmdSound(const String &line) {
    String rest = line.substring(5); rest.trim();
    if (!rest.length() || rest == "list") { soundList(); return; }
    if (rest == "stop") { soundStop(); Serial.println("\nstopped"); return; }
    SoundId id = soundByName(rest);
    if (id == SND_NONE) { Serial.printf("\nno sound called '%s' — 'sound list'\n", rest.c_str()); return; }
    uint8_t lvl = soundLevelFor(id);
    Serial.printf("\n%s at %u%%%s\n", rest.c_str(), lvl,
                  lvl ? "" : " — silenced, so nothing will be heard");
    soundPlay(id);
}

static void cmdVolume(const String &line) {
    String rest = line.substring(6); rest.trim();
    if (rest.length()) {
        int v = rest.toInt();
        if (v < 0 || v > 100) { Serial.println("\nusage: volume <0-100>"); return; }
        soundSetVolume((uint8_t)v);
        soundPlay(SND_ACK);   // heard at the level just set, which is the point
    }
    Serial.printf("\nvolume %u%% (persisted)%s\n", soundVolume(),
                  soundVolume() ? "" : " — muted; the gas alarm still sounds");
}

static void cmdQuiet(const String &line) {
    String rest = line.substring(5); rest.trim();
    if (rest.length()) {
        // quiet <on|off> [startHour] [endHour] [pct]
        int sp1 = rest.indexOf(' ');
        String onOff = sp1 < 0 ? rest : rest.substring(0, sp1);
        onOff.toLowerCase();
        if (onOff != "on" && onOff != "off") {
            Serial.println("\nusage: quiet <on|off> [startHour] [endHour] [pct]");
            return;
        }
        uint8_t st = soundQuietStart(), en = soundQuietEnd(), pc = soundQuietVolume();
        if (sp1 >= 0) {
            String tail = rest.substring(sp1 + 1); tail.trim();
            int a = -1, b = -1, c = -1, n = sscanf(tail.c_str(), "%d %d %d", &a, &b, &c);
            if (n >= 1 && a >= 0 && a <= 23) st = (uint8_t)a;
            if (n >= 2 && b >= 0 && b <= 23) en = (uint8_t)b;
            if (n >= 3 && c >= 0 && c <= 100) pc = (uint8_t)c;
        }
        soundSetQuiet(onOff == "on", st, en, pc);
    }
    Serial.printf("\nquiet hours %s, %02u:00-%02u:00 at %u%% (persisted)\n",
                  soundQuietOn() ? "on" : "off", soundQuietStart(), soundQuietEnd(),
                  soundQuietVolume());
    if (soundQuietOn() && !rtcValid())
        Serial.println("  the clock is unset, so they will never engage — 'rtc set' first");
    else if (soundInQuietHours())
        Serial.println("  in force right now");
}

static void cmdRtc(const String &line) {
    String rest = line.substring(3); rest.trim();
    if (rest.startsWith("set")) {
        int y, mo, d, h, mi, se;
        if (sscanf(rest.c_str() + 3, "%d-%d-%d %d:%d:%d", &y, &mo, &d, &h, &mi, &se) != 6) {
            Serial.println("\nusage: rtc set <YYYY-MM-DD> <HH:MM:SS>");
            return;
        }
        const bool setOk = rtcSet(y, mo, d, h, mi, se);
        if (setOk) machineTubeSyncClock(rtcClock());
        Serial.println(setOk
                       ? "\nset — OSF cleared, EOSC cleared so it runs on BT1"
                       : "\nrefused — out of range, or the RTC did not answer");
    }
    char when[48];
    rtcStamp(when, sizeof(when));
    float t;
    Serial.printf("\nU6 DS3231 at 0x68: %s\n", when);
    if (rtcTemp(&t)) Serial.printf("  die temp %.2f C — the oscillator block is powered\n", t);
    Serial.printf("  quiet hours %s read this clock\n", rtcValid() ? "can" : "CANNOT");
}

// ── Home Wi-Fi and the radio bench ────────────────────────────────────────
// Home Wi-Fi uses the faucet display's 2.4 GHz radio with durable credentials
// held on this board; the bench subcommands (on|off|live|<KB>[q]) stand up the
// enclosure SoftAP and time a direct faucet-to-enclosure transfer.
static uint32_t nextConsoleWifiToken() {
    static uint32_t token = 0x80000000UL;
    if (++token == 0) token = 0x80000001UL;
    return token;
}

static void cmdWifiConnect(const String &args) {
    const char *s = args.c_str();
    const size_t n = args.length();
    size_t pos = 0;
    while (pos < n && s[pos] == ' ') ++pos;
    if (pos >= n) {
        Serial.println("\nusage: wifi connect <ssid|\"ssid with spaces\"> [password]");
        return;
    }

    size_t ssidStart = 0;
    size_t ssidLen = 0;
    if (s[pos] == '"') {
        ++pos;
        ssidStart = pos;
        while (pos < n && s[pos] != '"') ++pos;
        if (pos >= n) {
            Serial.println("\n[wifi] missing closing quote on SSID");
            return;
        }
        ssidLen = pos - ssidStart;
        ++pos;
        if (pos < n && s[pos] != ' ') {
            Serial.println("\nusage: wifi connect <ssid|\"ssid with spaces\"> [password]");
            return;
        }
    } else {
        ssidStart = pos;
        while (pos < n && s[pos] != ' ') ++pos;
        ssidLen = pos - ssidStart;
    }

    if (ssidLen == 0 || ssidLen > WIFI_SSID_MAX) {
        Serial.printf("\n[wifi] SSID must be 1..%u characters\n", static_cast<unsigned>(WIFI_SSID_MAX));
        return;
    }

    while (pos < n && s[pos] == ' ') ++pos;
    const size_t passLen = n - pos;
    if (passLen > WIFI_PASS_MAX) {
        Serial.printf("\n[wifi] password must be at most %u characters\n", static_cast<unsigned>(WIFI_PASS_MAX));
        return;
    }

    WifiConnectPayload req{};
    req.token = nextConsoleWifiToken();
    req.flags = 0;
    memcpy(req.ssid, s + ssidStart, ssidLen);
    req.ssid[ssidLen] = '\0';
    if (passLen > 0) {
        memcpy(req.pass, s + pos, passLen);
        req.pass[passLen] = '\0';
    }

    if (!wifi_policy::validSsid(req.ssid) || !wifi_policy::validPassword(req.pass)) {
        Serial.println("\n[wifi] invalid SSID or password characters");
        return;
    }

    if (!wifiStoreConnect(req)) {
        Serial.println(faucetLinkConnected()
                           ? "\n[wifi] J3 would not take connect request"
                           : "\n[wifi] faucet radio offline — cannot connect");
        return;
    }
    Serial.printf("\n[wifi] joining '%s'%s...\n", req.ssid, passLen ? "" : " (open)");
}

static void cmdCloud(const String &line) {
    String rest = line.substring(5);
    rest.trim();

    if (rest == "id") {
        if (!faucetLinkSendCloudIdQuery()) {
            Serial.println("\n[cloud] id err faucet link offline");
        }
        return;
    }

    if (rest == "cert" || rest.startsWith("cert ")) {
        String hex = rest.length() > 4 ? rest.substring(4) : String("");
        hex.trim();
        uint8_t cert[cloud_auth_policy::kEd25519SigLen] = {};
        if (!cloud_auth_policy::parseHexBytes(hex.c_str(), cert, sizeof(cert))) {
            Serial.println("\n[cloud] cert err expected 128-hex Ed25519 signature");
            return;
        }
        if (!faucetLinkSendCloudCertSet(cert)) {
            Serial.println("\n[cloud] cert err faucet link offline");
        }
        return;
    }

    if (rest.length() > 0) {
        Serial.println("\nusage: cloud [id | cert <128-hex>]");
        return;
    }

    if (!faucetLinkConnected()) {
        Serial.println("\ncloud: faucet link offline");
        char when[48];
        rtcStamp(when, sizeof(when));
        Serial.printf("  rtc      %s (%s)\n", when, rtcValid() ? "valid" : "unset");
        return;
    }

    CloudStatusPayload cs{};
    const bool haveCloud = faucetLinkReadCloudStatus(cs);
    DirectOtaStatePayload ota{};
    const bool haveOta = faucetLinkReadDirectOtaState(ota);
    char when[48];
    rtcStamp(when, sizeof(when));

    Serial.printf("\ncloud    %s",
                  !haveCloud ? "no report from faucet yet"
                             : (cs.flags & CLOUD_ST_F_CONNECTED) ? "connected" : "disconnected");
    if (haveCloud) {
        Serial.printf(" — %s, active phones %u%s",
                      (cs.flags & CLOUD_ST_F_PROVISIONED) ? "provisioned" : "unprovisioned",
                      (unsigned)cs.activePhones,
                      (cs.flags & CLOUD_ST_F_UPDATE_AVAIL) ? ", update available" : "");
    }
    Serial.println();

    const uint32_t lastSyncMs = faucetLinkLastRtcSyncMs();
    Serial.printf("  rtc      %s (%s", when, rtcValid() ? "valid" : "unset");
    if (haveCloud && (cs.flags & CLOUD_ST_F_RTC_SYNCED)) Serial.print(", cloud synced");
    if (lastSyncMs) Serial.printf(", last synced %lu s ago", (unsigned long)((millis() - lastSyncMs) / 1000));
    Serial.println(")");

    if (!haveOta) {
        Serial.println("  ota      no report from faucet yet");
    } else {
        Serial.printf("  ota      phase=%s, %u%%, step %u/%u, wifi=%s, capable=%s, update=%s",
                      faucetLinkDirectOtaPhaseName(ota.phase), (unsigned)ota.percent,
                      (unsigned)ota.stepDone, (unsigned)ota.stepTotal,
                      (ota.flags & DIRECT_OTA_F_WIFI_UP) ? "up" : "down",
                      (ota.flags & DIRECT_OTA_F_CAPABLE) ? "yes" : "no",
                      (ota.flags & DIRECT_OTA_F_UPDATE_AVAIL) ? "available" : "none");
        if (ota.availVersion[0]) Serial.printf(", avail=%s", ota.availVersion);
        if (ota.err != DIRECT_OTA_ERR_NONE)
            Serial.printf(", err=%s", faucetLinkDirectOtaErrName(ota.err));
        Serial.println();
    }
    DirectOtaInfoPayload otaInfo{};
    if (faucetLinkReadDirectOtaInfo(otaInfo)) {
        Serial.printf("  ota info est=%us, auto_update=%s",
                      (unsigned)otaInfo.estSeconds,
                      settingsAutoUpdate() ? "on" : "off");
        if (otaInfo.summary[0]) Serial.printf(", summary=\"%s\"", otaInfo.summary);
        Serial.println();
    } else {
        Serial.printf("  auto upd %s\n", settingsAutoUpdate() ? "on" : "off");
    }
}

static void cmdWifi(const String &line) {
    String rest = line.substring(4);
    rest.trim();

    if (!rest.length() || rest == "status") { wifiStorePrintStatus(); return; }
    if (rest == "scan") { wifiStoreConsoleScan(); return; }
    if (rest == "forget") {
        wifiStoreForget(WIFI_FORGET_ALL);
        Serial.println("\n[wifi] credentials cleared; Wi-Fi off");
        return;
    }
    if (rest == "connect" || rest.startsWith("connect ")) {
        cmdWifiConnect(rest.length() > 7 ? rest.substring(7) : String(""));
        return;
    }

    // Raising the AP is a main-board-originated frame on J9 and it retries, so
    // this call can hold the loop for seconds. Nothing that stops a pump runs
    // in that window, so the bench is only available with the machine dark.
    if (machineState() != ST_IDLE) {
        Serial.printf("\nrefused — the machine is %s\n", machineStateName());
        return;
    }

    if (rest == "off") { linkWifiAp(false); return; }
    if (rest == "on")   { linkWifiAp(true);   return; }
    if (rest == "live") { linkWifiApMode(3);  return; }

    // A trailing q takes BLE off the air for the run. Advertising through one
    // is the honest case; what it costs is only visible against a run without it.
    bool quiet = rest.endsWith("q");
    if (quiet) { rest = rest.substring(0, rest.length() - 1); rest.trim(); }

    uint32_t kb = (quiet && !rest.length()) ? 1024 : (uint32_t)rest.toInt();
    if (kb < 1 || kb > 16384) {
        Serial.println("\nusage: wifi [status|scan|connect <ssid> [pass]|forget|on|off|live|<KB>[q]]");
        return;
    }
    const uint32_t bytes = kb * 1024UL;

    if (!linkWifiAp(true)) return;
    delay(300);   // let the AP settle before anyone probes for it

    Serial.printf("\nWIFI:PUSH %lu KB%s — the faucet joins and sends; the answer prints when it lands\n",
                  (unsigned long)kb, quiet ? ", BLE off the air" : ", BLE advertising");
    if (!faucetLinkWifiPush(bytes, quiet)) {
        Serial.println("J3 would not take the request");
        linkWifiAp(false);
        return;
    }
}

// Removing a picture is three things, and doing only the first is what left
// one glass showing a face the machine no longer had: drop it from each store
// that holds a copy, and move any channel that was wearing it onto something
// that still exists. The reassignment publishes to both glasses and back out to
// the phone the way every other art change does.
//
// `tellFaucet` is false when the faucet is the one that asked — it has already
// dropped its own copy, and telling it again would be an erase of an empty slot.
static void removePicture(uint8_t slot, bool tellFaucet) {
    if (slot >= FLAVOR_ART_CUSTOM) return;
    const uint8_t art = (uint8_t)(FLAVOR_ART_FACTORY + slot);
    uint8_t a0 = flavorArt(0), a1 = flavorArt(1);
    if (a0 == art) { a0 = 0; settingsWrite(SETTING_ART, 0, &a0, 1); }
    if (a1 == art) { a1 = 1; settingsWrite(SETTING_ART, 1, &a1, 1); }
    if (tellFaucet) faucetLinkImageErase(slot);
    linkImageErase(slot);
    Serial.printf("\nremoved picture %u — both displays told, artwork %u/%u\n",
                  slot, a0, a1);
}

// What J3 carries with nothing taking turns on it — the wire's ceiling, which
// is not what the OTA pull measures. Blocks for the length of the run, so it
// takes the same dark-machine guard the radio bench does.
// ── Carrying one picture to the enclosure ─────────────────────────────────
// Three steps that each block, so this runs from the loop rather than from
// inside the frame that asked for it: stand the enclosure's radio up (its
// panel comes down for that), tell the faucet to send, and take the radio back
// down — which is the reboot that puts the glass back with the new face on it.
//
// The main board is not on the path it is sequencing. The bytes go faucet to
// enclosure directly, which is the only reason this is seconds rather than the
// minutes the wire would take.
// THE HOP ENDS WHEN THE FAUCET SAYS SO. It takes a second or two; waiting a
// fixed minute for it spent that whole minute with the enclosure's panel down,
// because the panel only comes back on the reboot that follows the radio going
// away. So this waits on the outcome and stops.
//
// AND THE OUTCOME IS READ RATHER THAN ASSUMED. The sink now answers with what
// it did — one byte back down the same socket — so a picture that arrived short
// is a failure here instead of an announcement that the enclosure has a new
// picture it never kept. One retry, because the loss that produces it is the
// tail of a transfer and not a property of the picture.
static bool relayImageOnce(uint8_t slot) {
    // Mode 4 is mode 1 with the banner someone who just chose a photograph
    // reads, rather than the one the radio bench leaves up.
    if (!linkWifiApMode(4)) return false;

    faucetLinkForgetPushResult();
    if (!faucetLinkImageRelayGo(slot)) {
        Serial.println("J3 would not take it");
        linkWifiAp(false);
        return false;
    }

    WifiPushResultPayload r{};
    bool answered = false;
    const unsigned long until = millis() + 90000;
    while ((long)(millis() - until) < 0) {
        linkService();
        faucetLinkService();
        if (faucetLinkTakePushResult(r)) { answered = true; break; }
        feedLoopWDT();
        delay(2);
    }
    linkWifiAp(false);

    if (!answered) {
        Serial.println("relay: the faucet never reported — the picture may not have crossed");
        return false;
    }
    if (!r.ok) {
        Serial.printf("relay: the enclosure did not keep it — %s\n", faucetLinkPushError(r.err));
        return false;
    }
    Serial.printf("relay: the enclosure kept %lu bytes and reboots into them\n",
                  (unsigned long)r.bytes);
    return true;
}

// A PICTURE THE ENCLOSURE DOES NOT HAVE YET IS STILL OWED IT. A hop that fails
// leaves the two boards disagreeing about what the machine holds, and nothing
// but a console command used to bring them back together — so what is owed is
// remembered and tried again rather than announced as lost. Between attempts
// the loop runs normally: the enclosure reboots whenever its panel came down,
// and asking a board that is still in its bootloader is how a transient failure
// becomes a permanent one.
constexpr uint8_t  RELAY_TRIES     = 4;
constexpr uint32_t RELAY_RETRY_MS  = 20000;
constexpr uint32_t RELAY_SETTLE_MS = 4000;

static uint8_t relayOwed = 0;                       // bit per custom slot
static uint8_t relayTries[FLAVOR_ART_CUSTOM] = {0};
static unsigned long relayDueAt = 0;

static void relayOwe(uint8_t slot, bool immediate) {
    if (slot >= FLAVOR_ART_CUSTOM) return;
    relayOwed |= (uint8_t)(1u << slot);
    relayTries[slot] = 0;
    relayDueAt = millis() + (immediate ? 0UL : RELAY_SETTLE_MS);
}

// ── The two stores telling the same story ─────────────────────────────────
// EVERY MESSAGE THAT CHANGES THIS MACHINE CAN BE LOST. A picture removed from
// the phone reaches the faucet over the radio and the enclosure over J9, and
// the second leg goes through a board that may be flashing, dispensing or
// simply not listening in that pass. When it is missed, nothing tries again:
// the faucet has three pictures, the enclosure has four, and it stays that way
// until a person notices and runs a console command.
//
// So the state is reconciled rather than only announced. The two boards are
// asked what they hold, and where they disagree the difference is acted on. The
// immediate path stays exactly as it was — a removal still goes straight
// through — because this is a floor under it, not a replacement for it.
//
// THE FAUCET IS THE MASTER COPY. It holds every rendition and it is the board
// the phone reaches, so a difference is always resolved in its favour: the
// enclosure is sent what it is missing and stripped of what the machine no
// longer has.
constexpr uint32_t RECONCILE_MS     = 30000;
constexpr uint32_t RECONCILE_MAX_MS = 1800000;   // where the backing off stops

static ImagesPayload seenFaucet{}, seenEnclosure{};
static bool haveFaucet = false, haveEnclosure = false;
static unsigned long reconcileAt = 0;
static unsigned long reconcileAskedAt = 0;
static uint8_t imagesPrintOwed = 0;   // reports a person asked for

// A REPAIR THAT DOES NOT STICK MUST NOT BE ATTEMPTED FOREVER. Sending the
// enclosure a picture takes its panel down and reboots it; a slot it cannot
// keep — a store that will not erase, a picture it refuses — would otherwise
// blank the glass every half minute for the life of the machine, which is worse
// than the difference it is trying to close. So the same repair, needed again,
// waits twice as long each time, and anything that finally agrees puts it back.
static uint8_t reconcileSlot = 0xFF;   // what the last pass repaired
static uint8_t reconcileTried = 0;     // times in a row it has needed repairing

static void reconcileRepaired(uint8_t slot) {
    if (slot == reconcileSlot && reconcileTried < 8) ++reconcileTried;
    else if (slot != reconcileSlot) { reconcileSlot = slot; reconcileTried = 1; }
    uint32_t wait = RECONCILE_MS << (uint8_t)(reconcileTried - 1);
    if (wait > RECONCILE_MAX_MS || wait < RECONCILE_MS) wait = RECONCILE_MAX_MS;
    reconcileAt = millis() + wait;
    if (reconcileTried == 4)
        Serial.printf("reconcile: picture %u will not settle — trying more slowly\n", slot);
}

// Both links land here. Printing is what the console asked for; the reconcile
// asks far more often than anyone wants to read.
void imagesReport(const ImagesPayload &im) {
    if (im.board == OTA_TGT_FAUCET) { seenFaucet = im; haveFaucet = true; }
    else                            { seenEnclosure = im; haveEnclosure = true; }

    if (!imagesPrintOwed) return;
    --imagesPrintOwed;
    char bits[FLAVOR_ART_CUSTOM + 1];
    for (uint8_t i = 0; i < FLAVOR_ART_CUSTOM; i++)
        bits[i] = (i < im.slots) ? ((im.occupancy & (1u << i)) ? 'X' : '.') : ' ';
    bits[FLAVOR_ART_CUSTOM] = '\0';
    Serial.printf("\n%-10s %u custom slots [%s], %u held, %lu B each\n",
                  im.board == OTA_TGT_FAUCET ? "faucet" : "enclosure",
                  im.slots, bits, im.held, (unsigned long)im.bundleBytes);
    Serial.printf("           enclosure copy %08lX %08lX %08lX %08lX\n",
                  (unsigned long)im.crc[0], (unsigned long)im.crc[1],
                  (unsigned long)im.crc[2], (unsigned long)im.crc[3]);
}

static void imagesAsk(bool verbose) {
    haveFaucet = haveEnclosure = false;
    if (verbose) imagesPrintOwed = 2;
    ImagesQueryPayload q{(uint8_t)(verbose ? 1 : 0)};
    faucetLinkImagesQuery(q.verbose);
    linkImagesQuery(q.verbose);
}

static void reconcileService() {
    // A hop already owed is the same repair by another name; let it finish.
    if (relayOwed || machineState() != ST_IDLE || soundBusy()) return;
    // AND NOT WHILE EITHER BOARD IS BEING FLASHED. A repair brings the faucet's
    // radio up and takes the enclosure's panel down — over the same J3 an OTA is
    // running at 921600, to the same two boards. A difference the machine sees
    // mid-update is one it is about to be told a new answer for anyway, so the
    // repair costs a firmware image and buys nothing.
    if (otaBusy() || wifiStoreUserBusy() || faucetLinkDirectOtaBusy()) return;
    if ((long)(millis() - reconcileAt) < 0) return;

    if (!reconcileAskedAt) {
        reconcileAskedAt = millis();
        imagesAsk(false);
        return;
    }
    if (!haveFaucet || !haveEnclosure) {
        // One of them did not answer. Nothing is wrong that this can see, so it
        // waits rather than acting on half a picture of the machine.
        if (millis() - reconcileAskedAt > 5000) {
            reconcileAskedAt = 0;
            reconcileAt = millis() + RECONCILE_MS;
        }
        return;
    }
    reconcileAskedAt = 0;
    reconcileAt = millis() + RECONCILE_MS;

    // One difference per pass. Each repair is a transfer and a reboot, and the
    // next pass finds whatever is still wrong.
    for (uint8_t slot = 0; slot < FLAVOR_ART_CUSTOM; slot++) {
        const bool onFaucet = (seenFaucet.occupancy & (1u << slot)) != 0;
        const bool onGlass  = (seenEnclosure.occupancy & (1u << slot)) != 0;
        if (onFaucet && (!onGlass || seenEnclosure.crc[slot] != seenFaucet.crc[slot])) {
            Serial.printf("\nreconcile: the enclosure is %s picture %u — sending it\n",
                          onGlass ? "holding a different" : "missing", slot);
            relayOwe(slot);
            reconcileRepaired(slot);
            return;
        }
        if (!onFaucet && onGlass) {
            Serial.printf("\nreconcile: the enclosure holds picture %u the machine gave up\n",
                          slot);
            linkImageErase(slot);
            reconcileRepaired(slot);
            return;
        }
    }

    // Nothing to repair: whatever was hard is not hard any more.
    reconcileSlot = 0xFF;
    reconcileTried = 0;

    // And no channel may go on wearing a face that is not there. removePicture
    // does this when it is told; this catches the removal it never heard about.
    uint8_t a0 = flavorArt(0), a1 = flavorArt(1);
    const uint8_t s0 = flavorArtCustomSlot(a0), s1 = flavorArtCustomSlot(a1);
    if (s0 < FLAVOR_ART_CUSTOM && !(seenFaucet.occupancy & (1u << s0))) a0 = 0;
    if (s1 < FLAVOR_ART_CUSTOM && !(seenFaucet.occupancy & (1u << s1))) a1 = 1;
    if (a0 != flavorArt(0) || a1 != flavorArt(1)) {
        Serial.printf("\nreconcile: a channel was wearing a picture that is gone — artwork %u/%u\n",
                      a0, a1);
        if (a0 != flavorArt(0)) settingsWrite(SETTING_ART, 0, &a0, 1);
        if (a1 != flavorArt(1)) settingsWrite(SETTING_ART, 1, &a1, 1);
    }
}

static void relayService() {
    if (!relayOwed || wifiStoreUserBusy() || faucetLinkDirectOtaBusy() || (long)(millis() - relayDueAt) < 0) return;

    uint8_t slot = 0;
    while (slot < FLAVOR_ART_CUSTOM && !(relayOwed & (1u << slot))) ++slot;
    if (slot >= FLAVOR_ART_CUSTOM) { relayOwed = 0; return; }

    Serial.printf("\nrelay slot %u: standing the enclosure's radio up\n", slot);
    if (relayImageOnce(slot)) {
        relayOwed &= (uint8_t)~(1u << slot);
        relayDueAt = millis();
        return;
    }

    if (++relayTries[slot] >= RELAY_TRIES) {
        relayOwed &= (uint8_t)~(1u << slot);
        Serial.printf("relay slot %u FAILED after %u tries — the enclosure is still on its old "
                      "picture. 'images relay %u' asks again.\n",
                      slot, relayTries[slot], slot);
        return;
    }
    relayDueAt = millis() + RELAY_RETRY_MS;
    Serial.printf("relay slot %u: try %u did not take — again in %lu s\n",
                  slot, relayTries[slot], (unsigned long)(RELAY_RETRY_MS / 1000));
}

static void cmdBench(const String &line) {
    String rest = line.substring(5);
    rest.trim();
    if (!rest.startsWith("j3")) { Serial.println("\nusage: bench j3 [<KB>]"); return; }
    if (machineState() != ST_IDLE) {
        Serial.printf("\nrefused — the machine is %s\n", machineStateName());
        return;
    }
    rest = rest.substring(2);
    rest.trim();
    uint32_t kb = rest.length() ? (uint32_t)rest.toInt() : 512;
    if (kb < 1 || kb > 8192) { Serial.println("\nusage: bench j3 [<KB>]"); return; }

    Serial.printf("\nJ3:BENCH pushing %lu KB\n", (unsigned long)kb);
    if (!faucetLinkBenchPush(kb * 1024UL))
        Serial.println("J3 would not take it");
}

static void printLeakStatus() {
    MachineProtection p;
    machineProtection(p);
    Serial.printf("\n[leak] state=%s%s%s%s\n",
                  machineLeakStateName(p.leakState),
                  p.leakLatched ? " (LATCHED)" : "",
                  p.leakSilenced ? " [silenced]" : "",
                  p.leakSimulated ? " [SIM]" : "");
    Serial.printf("       f_ref=%lu Hz (SEL=LOW), f_sense=%lu Hz (SEL=HIGH), ratio=%.3f, live=%s\n",
                  (unsigned long)p.leakRefHz, (unsigned long)p.leakSenseHz,
                  p.leakRatioX1000 / 1000.0f,
                  p.leakLiveWet ? "wet" : p.leakLiveDry ? "dry" : "unconfirmed");
    Serial.printf("       unexplained refills=%u/%u%s, dispensed=%lu mL (%lu pulses), watch=%s\n",
                  (unsigned)p.unexplainedCount,
                  (unsigned)machine_policy::kUnexplainedRefillLimit,
                  p.refillLocked ? " (LOCKED)" : "",
                  (unsigned long)p.dispensedMl, (unsigned long)p.dispensedPulses,
                  p.refillArmed ? "armed" : "unarmed");
}

static void cmdLeak(const String &line) {
    String rest = line.length() > 4 ? line.substring(4) : String("");
    rest.trim();
    if (!rest.length() || rest == "status") {
        printLeakStatus();
        return;
    }
    if (rest == "silence") {
        Serial.println(machineLeakSilence()
                           ? "\n[leak] alarm silenced — latch remains active until dry and cleared"
                           : "\n[leak] no sump leak stands latched");
        return;
    }
    if (rest == "clear" || rest == "clear force") {
        const bool force = (rest == "clear force");
        if (machineLeakClear(force)) {
            Serial.printf("\n[leak] sump leak latch cleared%s\n", force ? " (forced)" : "");
        } else {
            Serial.println("\n[leak] refused — not latched, or sump sensor does not read dry (use 'leak clear force' on bench)");
        }
        return;
    }
    if (rest.startsWith("sim")) {
        String sub = rest.substring(3);
        sub.trim();
        if (sub == "off") {
            machineSimLeakClear();
            Serial.println("\n[leak] simulation off — reading SIG-13 PCNT hardware again");
            return;
        }
        if (sub == "dry") {
            machineSimLeakFreq(300000, 200000);
            printLeakStatus();
            return;
        }
        if (sub == "leak") {
            machineSimLeakFreq(300000, 120000);
            printLeakStatus();
            return;
        }
        if (sub == "flood" || sub == "deep-flood") {
            machineSimLeakFreq(80000, 50000);
            printLeakStatus();
            return;
        }
        if (sub == "fault") {
            machineSimLeakFreq(0, 0);
            printLeakStatus();
            return;
        }
        if (sub == "sel-fault") {
            machineSimLeakFreq(300000, 285000);
            printLeakStatus();
            return;
        }
        if (sub.startsWith("freq ")) {
            unsigned long r = 0, s = 0;
            if (sscanf(sub.c_str() + 5, "%lu %lu", &r, &s) == 2) {
                machineSimLeakFreq((uint32_t)r, (uint32_t)s);
                printLeakStatus();
                return;
            }
        }
        Serial.println("\nusage: leak sim <dry|leak|flood|fault|sel-fault|off|freq <refHz> <senseHz>>");
        return;
    }
    Serial.println("\nusage: leak [status|silence|clear [force]|sim <dry|leak|flood|fault|sel-fault|off|freq <r> <s>>]");
}

static void printFoamStatus() {
    MachineProtection p;
    machineProtection(p);
    Serial.printf("\n[foam] status=%s%s, clean_cycles=%u, degraded_streak=%u\n",
                  machineFoamStatusName(p.foamStatus),
                  p.foamSimulated ? " [SIM]" : "",
                  (unsigned)p.foamSamples, (unsigned)p.foamDegradedStreak);
    Serial.printf("       baseline=%.2f C/hr, current=%.2f C/hr, ratio=%.2fx, last_off=%lu min\n",
                  p.foamBaselineCPerHr, p.foamCurrentCPerHr, p.foamRatio,
                  (unsigned long)(p.foamLastOffS / 60UL));
    if (p.foamTracking) {
        Serial.printf("       idle warm-up tracking: %lu s elapsed\n",
                      (unsigned long)p.foamTrackingElapsedS);
    }
}

static void cmdFoam(const String &line) {
    String rest = line.length() > 4 ? line.substring(4) : String("");
    rest.trim();
    if (!rest.length() || rest == "status") {
        printFoamStatus();
        return;
    }
    if (rest == "reset") {
        machineFoamReset();
        printFoamStatus();
        return;
    }
    if (rest.startsWith("sim")) {
        String sub = rest.substring(3);
        sub.trim();
        if (sub == "off") {
            machineSimFoamOff();
            Serial.println("\n[foam] simulation off — restored live foam health state");
            printFoamStatus();
            return;
        }
        if (sub == "healthy") {
            machineSimFoamPreset(false);
            printFoamStatus();
            return;
        }
        if (sub == "degraded") {
            machineSimFoamPreset(true);
            printFoamStatus();
            return;
        }
        if (sub.startsWith("cycle ")) {
            float rate = 0.0f;
            unsigned long offS = 7200;
            const int n = sscanf(sub.c_str() + 6, "%f %lu", &rate, &offS);
            if (n >= 1 && machineSimFoamCycle(rate, (uint32_t)offS)) {
                printFoamStatus();
                return;
            }
            Serial.println("\n[foam] cycle refused — rate must be 0.01..50.0 C/hr");
            return;
        }
        Serial.println("\nusage: foam sim <cycle <C/hr> [off_s]|healthy|degraded|off>");
        return;
    }
    Serial.println("\nusage: foam [status|reset|sim <cycle <C/hr> [off_s]|healthy|degraded|off>]");
}

static void printTubeStatus() {
    MachineTubeCare tc;
    machineTubeCare(tc);
    Serial.printf("\n[tube] jog=%s%s\n",
                  tc.jogRunning ? "running ch " : "idle",
                  tc.jogRunning ? machinePumpName(tc.jogChannel) : "");
    for (uint8_t ch = 0; ch < 2; ++ch) {
        const MachineTubeChannel &c = tc.channel[ch];
        Serial.printf("       %s: idle=%luh%02lum/%luh, jogs=%lu (idx=%u, next=%lu ms), res=%s\n",
                      machinePumpName(ch),
                      (unsigned long)(c.idleMs / 3600000UL),
                      (unsigned long)((c.idleMs / 60000UL) % 60UL),
                      (unsigned long)(machine_policy::kTubeCareIdlePeriodS / 3600UL),
                      (unsigned long)c.jogCount,
                      (unsigned)c.jogIndex,
                      (unsigned long)c.nextPulseMs,
                      c.reservoirEmpty ? "empty" : "ok/unknown");
        Serial.printf("          wear=%s%s%s, spans=%u, base=%lu ms, cur=%lu ms, last=%lu ms, ratio=%u.%02ux, streak=%u\n",
                      machineTubeWearStatusName(c.wearStatus),
                      c.wearWarning ? " [WARN >25%]" : "",
                      c.wearSimulated ? " [SIM]" : "",
                      (unsigned)c.sampleCount,
                      (unsigned long)c.baselineMs,
                      (unsigned long)c.smoothedMs,
                      (unsigned long)c.lastSpanMs,
                      (unsigned)(c.ratioX100 / 100u),
                      (unsigned)(c.ratioX100 % 100u),
                      (unsigned)c.slowStreak);
    }
}

static void cmdTube(const String &line) {
    String rest = line.length() > 4 ? line.substring(4) : String("");
    rest.trim();
    if (!rest.length() || rest == "status") {
        printTubeStatus();
        return;
    }
    if (rest.startsWith("jog")) {
        String arg = rest.substring(3);
        arg.trim();
        if (!arg.length()) {
            Serial.println("\nusage: tube jog <a|b>");
            return;
        }
        const char which = arg[0] | 0x20;
        if (which != 'a' && which != 'b') {
            Serial.println("\nusage: tube jog <a|b>");
            return;
        }
        const uint8_t ch = which == 'a' ? PUMP_CHANNEL_A : PUMP_CHANNEL_B;
        if (!machineTubeJogBegin(ch)) {
            Serial.printf("\n[tube] jog %s refused — state=%s%s%s\n",
                          machinePumpName(ch), machineStateName(),
                          machineLeakTripped() ? ", leak latched" : "",
                          machineIoReady() ? "" : ", expanders unverified");
        }
        return;
    }
    if (rest.startsWith("wear reset")) {
        String arg = rest.substring(10);
        arg.trim();
        if (arg == "a" || arg == "A") {
            machineTubeWearReset(PUMP_CHANNEL_A);
            printTubeStatus();
            return;
        }
        if (arg == "b" || arg == "B") {
            machineTubeWearReset(PUMP_CHANNEL_B);
            printTubeStatus();
            return;
        }
        if (arg == "all") {
            machineTubeWearReset(PUMP_CHANNEL_A);
            machineTubeWearReset(PUMP_CHANNEL_B);
            printTubeStatus();
            return;
        }
        Serial.println("\nusage: tube wear reset <a|b|all>");
        return;
    }
    if (rest.startsWith("sim")) {
        String sub = rest.substring(3);
        sub.trim();
        if (sub == "off") {
            machineSimTubeWearOff();
            Serial.println("\n[tube] wear simulation off — restored live state");
            printTubeStatus();
            return;
        }
        if (sub.startsWith("span ")) {
            String tail = sub.substring(5);
            tail.trim();
            char chChar = 0;
            unsigned long ms = 0;
            if (sscanf(tail.c_str(), "%c %lu", &chChar, &ms) == 2) {
                const char which = chChar | 0x20;
                if (which == 'a' || which == 'b') {
                    const uint8_t ch = which == 'a' ? PUMP_CHANNEL_A : PUMP_CHANNEL_B;
                    if (machineSimTubeWearSpan(ch, (uint32_t)ms)) {
                        printTubeStatus();
                        return;
                    }
                    Serial.printf("\n[tube] span refused — must be %lu..%lu ms\n",
                                  (unsigned long)machine_policy::kTubeWearMinSpanMs,
                                  (unsigned long)machine_policy::kTubeWearMaxSpanMs);
                    return;
                }
            }
        }
        Serial.println("\nusage: tube sim <span <a|b> <ms>|off>");
        return;
    }
    Serial.println("\nusage: tube [status|jog <a|b>|wear reset <a|b|all>|sim <span <a|b> <ms>|off>]");
}

static void console(const String &line) {
    if (line == "help")        { help(); return; }
    if (line == "status")      { status(); return; }
    if (line == "link")        { linkReport(); faucetLinkReport(); return; }
    if (line == "thermal")     { oneWireDump(); return; }
    if (line == "notice" || line.startsWith("notice ")) { cmdNotice(line); return; }
    if (line == "leak" || line.startsWith("leak "))     { cmdLeak(line); return; }
    if (line == "foam" || line.startsWith("foam "))     { cmdFoam(line); return; }
    if (line == "tube" || line.startsWith("tube "))     { cmdTube(line); return; }
    if (line == "refill" || line == "refill status") {
        MachineThermal t;
        machineThermal(t);
        MachineProtection p;
        machineProtection(p);
        Serial.printf("\n[refill] state=%s, pumped=%lu s, unexplained=%u/%u%s, dispensed=%lu mL (%s)\n",
                      machineRefillStateName(t.refillState),
                      (unsigned long)(t.refillPumpedMs / 1000UL),
                      (unsigned)p.unexplainedCount,
                      (unsigned)machine_policy::kUnexplainedRefillLimit,
                      p.refillLocked ? " LOCKED" : "",
                      (unsigned long)p.dispensedMl,
                      p.refillArmed ? "armed" : "unarmed");
        return;
    }
    if (line == "refill sim unexplained") {
        const bool locked = machineSimUnexplainedRefill();
        MachineProtection p;
        machineProtection(p);
        Serial.printf("\n[refill] simulated unexplained refill %u/%u — %s\n",
                      (unsigned)p.unexplainedCount,
                      (unsigned)machine_policy::kUnexplainedRefillLimit,
                      locked ? "LOCKOUT LATCHED (V-K & refill pump locked)" : "counted (one more latches lockout)");
        return;
    }
    if (line == "refill leak clear") {
        Serial.println(machineRefillLeakClear()
                           ? "\n[refill] unexplained-refill lockout cleared"
                           : "\n[refill] no unexplained-refill lockout or count stands");
        return;
    }
    if (line == "refill clear") {
        Serial.println(machineRefillRetry() ? "\n[machine] refill latch cleared — trying again"
                                            : "\n[machine] no refill stands latched");
        return;
    }
    if (line == "refill latch") {
        machineRefillLatch();
        Serial.println("\n[machine] refill latched as one that spent its ceiling — `refill clear` tries again");
        return;
    }
    if (line == "refill fill") {
        machineRefillRequest();
        Serial.println("\n[machine] refill asked for — it runs to the high reed or the ceiling");
        return;
    }
    if (line == "refill forget") {
        machineRefillForget();
        Serial.println("\n[machine] refill forgotten — nothing is owed");
        return;
    }
    if (line == "sweep") {
        MachineMove m;
        machineMove(m);
        if (m.moving)
            Serial.printf("\n[machine] moving: %s, %s, %lu pulses since it began — the next start owes a sweep\n",
                          m.flowing ? "the meter is turning" : "nothing is leaving",
                          m.belowLow ? "the float is below the low reed" : "the float has not been seen to pass the low reed",
                          (unsigned long)m.pulses);
        MachineSweep s;
        machineSweep(s);
        if (!s.owed) Serial.println("\n[machine] no sweep is owed");
        else Serial.printf("\n[machine] sweep owed: %s, %u %% of the target, %lu pulses\n",
                           s.done ? "done, waiting for the lever" : s.flowing ? "gas is moving" : "waiting for gas",
                           (unsigned)s.percent, (unsigned long)s.pulses);
        return;
    }
    if (line == "sweep owe") {
        machineSweepOwe();
        Serial.println("\n[machine] sweep owed — the first fill waits for the lever at the faucet");
        return;
    }
    if (line == "sweep skip") {
        if (!machineSweepSkip()) { Serial.println("\n[machine] no sweep is owed"); return; }
        MachineSweep s;
        machineSweep(s);
        Serial.println(s.owed ? "\n[machine] sweep given up — the first fill waits for the lever to be let go"
                              : "\n[machine] sweep given up — the first fill is asked for");
        return;
    }
    if (line == "sweep forget") {
        Serial.println(machineSweepForget() ? "\n[machine] sweep forgotten — nothing is owed for it"
                                            : "\n[machine] no sweep is owed");
        return;
    }
    if (line == "move") {
        Serial.println(machineMoveBegin()
                           ? "\n[machine] moving — no refill, no pour and no cycle until it is called off, and the next start owes a sweep"
                           : "\n[machine] refused: something has the manifold — ask again when it has finished");
        return;
    }
    if (line == "move cancel") {
        Serial.println(machineMoveCancel() ? "\n[machine] the move is called off"
                                           : "\n[machine] the machine is not moving");
        return;
    }
    if (line == "factory-reset") {
        Serial.println("\nusage: factory-reset confirm");
        Serial.println("  erases Wi-Fi, trusted phones, flavor names, custom logos, settings, cloud link & history");
        Serial.println("  preserves cold-core foam calibration, refill state, sweep state & setting epoch");
        return;
    }
    if (line == "factory-reset confirm") {
        if (!factoryResetRequest("console")) {
            Serial.printf("\nrefused — the machine is %s\n", machineStateName());
        }
        return;
    }
    if (line == "hang") {
        Serial.println("\n[machine] the loop stops here — the watchdog restarts the board");
        Serial.flush();
        for (;;) {}
    }
    if (line == "log status") { recorderReport(); return; }
    if (line == "log" || line.startsWith("log ")) {
        const String arg = line.length() > 4 ? line.substring(4) : String("");
        const long n = arg == "all" ? -1 : arg.length() ? arg.toInt() : kLogDefaultEntries;
        if (n == 0) { Serial.println("\nlog [n|all|status]"); return; }
        recorderPrint(n < 0 ? UINT32_MAX : (uint32_t)n);
        return;
    }
    // ── Injected readings ─────────────────────────────────────────────────
    // `sim tank <C> [coil <C>]` puts a reading at the top of the cold loop and
    // `sim reeds <low|high|none>` at the top of the refill. Everything below
    // runs for real: the policy decides, the relays move, the fan follows.
    //
    //   sim tank 8 coil 5     the tank is warm and the coil is not near freezing
    //   sim tank 1 coil -2    at the setpoint
    //   sim coil -9           the suction line at the freeze cutout
    //   sim reeds low         CLO closed — the carbonator is asking for water
    //   sim reeds high        CHI closed — the draw is done
    //   sim off               back to the probes and the expanders
    if (line == "sim off" || line == "sim clear") {
        machineSimClear();
        Serial.println("\n[machine] simulation off — the probes and the reeds are the reading again");
        return;
    }
    if (line.startsWith("sim ")) {
        String rest = line.substring(4); rest.trim();
        if (rest.startsWith("reeds")) {
            String which = rest.substring(5); which.trim();
            const bool low  = which == "low";
            const bool high = which == "high";
            const bool both = which == "both";
            machineSimReeds(low || both, high || both);
            Serial.printf("\n[machine] simulated carbonator reeds: low %s, high %s\n",
                          (low || both) ? "CLOSED" : "open", (high || both) ? "CLOSED" : "open");
            return;
        }
        // Whatever this line does not name keeps the value it already had.
        MachineThermal t;
        machineThermal(t);
        float tankC = t.tankValid ? t.tankC : 20.0f;
        float coilC = t.coilValid ? t.coilC : 20.0f;
        bool  tankValid = true, coilValid = true;
        int   at;
        if ((at = rest.indexOf("tank")) >= 0) {
            String v = rest.substring(at + 4); v.trim();
            if (v.startsWith("--")) tankValid = false; else tankC = v.toFloat();
        }
        if ((at = rest.indexOf("coil")) >= 0) {
            String v = rest.substring(at + 4); v.trim();
            if (v.startsWith("--")) coilValid = false; else coilC = v.toFloat();
        }
        machineSimThermal(tankC, tankValid, coilC, coilValid);
        Serial.printf("\n[machine] simulated probes: tank %s, coil %s — "
                      "the cold loop is deciding on these, not on IO26\n",
                      tankValid ? String(tankC, 2).c_str() : "--",
                      coilValid ? String(coilC, 2).c_str() : "--");
        return;
    }
    if (line == "ping")        { linkPing(); return; }
    if (line == "display usb") { linkDisplayUsbReattach(); return; }
    if (line == "wake") {
        // The same entry a reported touch takes. idleService() publishes the change to both
        // glasses on its next pass, so this says what it asked for, not what is on the panel.
        idleTouched();
        Serial.printf("\n[idle] awake asked for — the quiet window is %lu s\n",
                      (unsigned long)(idleWindowMs() / 1000));
        return;
    }
    if (line == "test" || line.startsWith("test ")) {
        String rest = line.substring(4); rest.trim();
        uint32_t s = rest.length() == 0 ? 120 : rest == "off" ? 0 : (uint32_t)rest.toInt();
        if (s > 3600) s = 3600;
        idleTouched();
        testScreenUntilMs = s ? millis() + s * 1000UL : 0;
        if (!linkTestScreen((uint16_t)s)) Serial.println("\n[test] the enclosure display did not answer");
        else if (s) Serial.printf("\n[test] the enclosure shows the test screen for %lu s\n", (unsigned long)s);
        else Serial.println("\n[test] the enclosure is back on its page");
        return;
    }
    if (line == "stop")        { machineStop(); return; }
    if (line == "dry" || line.startsWith("dry ")) {
        String rest = line.substring(3); rest.trim();
        const int s = rest.length() ? rest.toInt() : 0;
        if (s < 0 || s > 3600) { Serial.println("\nusage: dry [s 1-3600]"); return; }
        if (!machineAirBegin(AIR_MODE_DRY, 0, (uint32_t)s * 1000UL))
            Serial.printf("\nrefused — the machine is %s\n", machineStateName());
        return;
    }
    if (line.startsWith("purge")) {
        String rest = line.substring(5); rest.trim();
        if (!rest.length()) { Serial.println("\nusage: purge <a|b> [s]"); return; }
        char which = rest[0] | 0x20;
        if (which != 'a' && which != 'b') { Serial.println("\nusage: purge <a|b> [s]"); return; }
        String sArg = rest.substring(1); sArg.trim();
        const int s = sArg.length() ? sArg.toInt() : 0;
        if (s < 0 || s > 3600) { Serial.println("\nusage: purge <a|b> [s 1-3600]"); return; }
        if (!machineAirBegin(AIR_MODE_PURGE, which == 'a' ? PUMP_CHANNEL_A : PUMP_CHANNEL_B,
                             (uint32_t)s * 1000UL))
            Serial.printf("\nrefused — the machine is %s\n", machineStateName());
        return;
    }
    if (line.startsWith("flow")) {
        String rest = line.substring(4); rest.trim();
        int n = 0, s = 5;
        if (!rest.length() || sscanf(rest.c_str(), "%d %d", &n, &s) < 1 || n < 0 || n > 60 ||
            s < 0 || s > 600) {
            Serial.println("\nusage: flow <pulses 0-60> [s 0-600]");
            return;
        }
        machineFlowSimulate((uint32_t)n, (uint32_t)s * 1000UL);
        Serial.printf("\nthe meter reads %d pulses per 50 ms for %d s — flavor %s pours at 1:%u\n",
                      n, s, machinePumpName(flavorSelected()), flavorRatio(flavorSelected()));
        return;
    }
    if (line == "selftest") {
        if (!machineSelfTestBegin())
            Serial.printf("\nrefused — the machine is %s%s\n", machineStateName(),
                          machineIoReady() ? "" : ", and the expanders are unverified");
        return;
    }
    if (line.startsWith("sound"))  { cmdSound(line);  return; }
    if (line.startsWith("volume")) { cmdVolume(line); return; }
    if (line.startsWith("quiet"))  { cmdQuiet(line);  return; }
    if (line.startsWith("rtc"))    { cmdRtc(line);    return; }
    if (line.startsWith("ota"))    { otaConsole(line); return; }
    if (line == "cloud" || line.startsWith("cloud ")) { cmdCloud(line); return; }
    if (line.startsWith("identity")) { identityConsole(line); return; }
    if (line == "ble")             { faucetLinkBleReport(); return; }
    if (line == "trust")           { faucetLinkRelay(MSG_TRUST_REPORT, nullptr, 0); return; }
    if (line == "trust forget")    { faucetLinkRelay(MSG_TRUST_FORGET, nullptr, 0); return; }
    if (line == "trust yes" || line == "trust no") {
        TrustAnswerPayload a{0, (uint8_t)(line == "trust yes" ? 1 : 0)};
        faucetLinkRelay(MSG_TRUST_ANSWER, &a, sizeof(a));
        return;
    }
    if (line.startsWith("images erase")) {
        String rest = line.substring(12); rest.trim();
        const uint8_t slot = rest.length() ? (uint8_t)rest.toInt() : 0xFF;
        if (slot >= FLAVOR_ART_CUSTOM) {
            Serial.printf("\nusage: images erase <0..%u>\n", FLAVOR_ART_CUSTOM - 1);
            return;
        }
        removePicture(slot, true);
        return;
    }
    if (line.startsWith("images relay")) {
        String rest = line.substring(12); rest.trim();
        const uint8_t slot = rest.length() ? (uint8_t)rest.toInt() : 0;
        if (slot >= FLAVOR_ART_CUSTOM) {
            Serial.printf("\nusage: images relay <0..%u>\n", FLAVOR_ART_CUSTOM - 1);
            return;
        }
        if (machineState() != ST_IDLE) {
            Serial.printf("\nrefused — the machine is %s\n", machineStateName());
            return;
        }
        relayOwe(slot, true);
        relayService();
        return;
    }
    if (line.startsWith("images test")) {
        String rest = line.substring(11); rest.trim();
        const uint8_t slot = rest.length() ? (uint8_t)rest.toInt() : 0;
        if (slot >= FLAVOR_ART_CUSTOM) {
            Serial.printf("\nusage: images test <0..%u>\n", FLAVOR_ART_CUSTOM - 1);
            return;
        }
        Serial.printf("\nasking the faucet to make itself a picture in slot %u\n", slot);
        if (!faucetLinkImageSynth(slot)) Serial.println("J3 would not take it");
        return;
    }
    if (line == "images")          {
        // Neither display has a console. Both answer where they are.
        Serial.println("\nasking both displays what they hold");
        imagesAsk(true);
        return;
    }
    if (line == "images sync") {
        Serial.println("\nreconciling now");
        reconcileAskedAt = 0;
        reconcileSlot = 0xFF;   // a person asking clears whatever it had given up on
        reconcileTried = 0;
        reconcileAt = millis();
        return;
    }
    if (line == "wifi" || line.startsWith("wifi ")) { cmdWifi(line); return; }
    if (line.startsWith("bench"))  { cmdBench(line); return; }
    if (line == "versions")        { versionsConsole(); return; }

    if (line.startsWith("flavor")) {
        String rest = line.substring(6); rest.trim();
        if (rest == "name" || rest.startsWith("name ")) {
            String tail = rest.length() > 4 ? rest.substring(4) : String("");
            tail.trim();
            if (tail.length()) {
                const char which = tail[0] | 0x20;
                if ((which != 'a' && which != 'b') || (tail.length() > 1 && tail[1] != ' ')) {
                    Serial.println("\nusage: flavor name <a|b> [<text>|clear]");
                    return;
                }
                const uint8_t ch = (which == 'a') ? 0 : 1;
                String text = tail.length() > 1 ? tail.substring(1) : String("");
                text.trim();
                if (text.length()) {
                    const bool clear = text.equalsIgnoreCase("clear");
                    const uint8_t *bytes = clear ? nullptr : reinterpret_cast<const uint8_t *>(text.c_str());
                    const size_t rawLen = clear ? 0 : text.length();
                    const uint8_t len = rawLen > FLAVOR_NAME_MAX ? FLAVOR_NAME_MAX : static_cast<uint8_t>(rawLen);
                    if (!settingsWrite(SETTING_FLAVOR_NAME, ch, bytes, len)) {
                        Serial.println("\nflavor name not changed — invalid text or storage unavailable");
                        return;
                    }
                }
            }
            Serial.printf("\nflavor names A=\"%s\", B=\"%s\" (%s)\n",
                          flavorName(0), flavorName(1),
                          settingsStorageFailed() ? "storage unavailable" : settingsDirty() ? "save pending" : "persisted");
            return;
        }
        if (rest.length()) {
            char which = rest[0] | 0x20;
            if (which != 'a' && which != 'b') {
                Serial.println("\nusage: flavor [a|b] | flavor name <a|b> [<text>|clear]");
                return;
            }
            flavorSelect(which == 'a' ? PUMP_CHANNEL_A : PUMP_CHANNEL_B);
        }
        Serial.printf("\nflavor %s%s, artwork %u/%u, names A=\"%s\" B=\"%s\"\n", machinePumpName(flavorSelected()),
                      flavorPersisted() ? " (persisted)" : " (persistence pending)",
                      flavorArt(0), flavorArt(1), flavorName(0), flavorName(1));
        return;
    }

    if (line == "unit" || line.startsWith("unit ")) {
        String unit = line.substring(4);
        unit.trim();
        unit.toLowerCase();
        if (unit.length()) {
            if (unit != "f" && unit != "c") { Serial.println("\nusage: unit [f|c]"); return; }
            const uint8_t value = unit == "c" ? TEMP_UNIT_CELSIUS : TEMP_UNIT_FAHRENHEIT;
            if (!settingsWrite(SETTING_TEMPERATURE_UNIT, SETTING_GLOBAL, &value, 1)) {
                Serial.println("\nunit not changed — settings storage is unavailable");
                return;
            }
        }
        Serial.printf("\ntemperature unit %s (%s)\n",
                      settingsTemperatureUnit() == TEMP_UNIT_CELSIUS ? "°C" : "°F",
                      settingsStorageFailed() ? "storage unavailable" : settingsDirty() ? "save pending" : "persisted");
        return;
    }
    if (line.startsWith("ratio")) {
        String rest = line.substring(5); rest.trim();
        if (rest.length()) {
            char which = rest[0] | 0x20;
            String nArg = rest.substring(1); nArg.trim();
            const int n = nArg.toInt();
            if ((which != 'a' && which != 'b') || n < FLAVOR_RATIO_MIN || n > FLAVOR_RATIO_MAX) {
                Serial.printf("\nusage: ratio <a|b> <%u-%u>\n", FLAVOR_RATIO_MIN, FLAVOR_RATIO_MAX);
                return;
            }
            const uint8_t value = (uint8_t)n;
            if (!settingsWrite(SETTING_RATIO, which == 'a' ? 0 : 1, &value, 1))
                Serial.println("\nratio not changed — settings storage is unavailable");
        }
        Serial.printf("\nratio A 1:%u, B 1:%u%s\n", flavorRatio(0), flavorRatio(1),
                      flavorPersisted() ? " (persisted)" : " (persistence pending)");
        RatioSessionStatePayload session;
        flavorRatioSession(session);
        if (session.open)
            Serial.printf("Ratio open for flavor %u on both displays\n", session.channel + 1);
        return;
    }
    if (line == "idle") {
        Serial.printf("\nidle %s — quiet %lus of %lus\n",
                      idleAsleep() ? "asleep" : "awake",
                      (unsigned long)(idleQuietMs() / 1000),
                      (unsigned long)(idleWindowMs() / 1000));
        return;
    }

    if (line.startsWith("art")) {
        String rest = line.substring(3); rest.trim();
        if (rest.length()) {
            const char which = rest[0] | 0x20;
            if ((which == 'a' || which == 'b') && rest.length() > 1) {
                String argument = rest.substring(1); argument.trim();
                bool digits = argument.length() != 0;
                for (unsigned i = 0; i < argument.length(); ++i)
                    if (argument[i] < '0' || argument[i] > '9') digits = false;
                const int n = argument.toInt();
                if (!digits || n < 0 || n >= FLAVOR_ART_COUNT) {
                    Serial.printf("\nusage: art <a|b> <0..%u>\n", FLAVOR_ART_COUNT - 1);
                    return;
                }
                const uint8_t value = (uint8_t)n;
                if (!settingsWrite(SETTING_ART, which == 'a' ? 0 : 1, &value, 1))
                    Serial.println("\nart not changed — settings storage is unavailable");
                Serial.printf("\nartwork %u/%u\n", flavorArt(0), flavorArt(1));
                return;
            }
            const int sp = rest.indexOf(' ');
            if (sp < 0) { Serial.println("\nusage: art <a> <b>"); return; }
            const int a = rest.substring(0, sp).toInt();
            const int b = rest.substring(sp + 1).toInt();
            if (!flavorArtSet((uint8_t)a, (uint8_t)b)) {
                Serial.printf("\nusage: art <0..%d> <0..%d>\n",
                              FLAVOR_ART_COUNT - 1, FLAVOR_ART_COUNT - 1);
                return;
            }
        }
        Serial.printf("\nartwork %u/%u\n", flavorArt(0), flavorArt(1));
        return;
    }

    if (line.startsWith("fill")) {
        String rest = line.substring(4); rest.trim();
        if (!rest.length()) { Serial.println("\nusage: fill <a|b> [s]"); return; }
        char which = rest[0] | 0x20;
        if (which != 'a' && which != 'b') { Serial.println("\nusage: fill <a|b> [s]"); return; }
        String sArg = rest.substring(1); sArg.trim();
        uint32_t ms = sArg.length() ? (uint32_t)sArg.toInt() * 1000UL : 0;
        if (!machineFillBegin(which == 'a' ? PUMP_CHANNEL_A : PUMP_CHANNEL_B, ms))
            Serial.printf("\nrefused — the machine is %s\n", machineStateName());
        return;
    }
    if (line.startsWith("clean")) {
        String rest = line.substring(5); rest.trim();
        if (!rest.length()) { Serial.println("\nusage: clean <a|b> [rounds] [s]"); return; }
        char which = rest[0] | 0x20;
        if (which != 'a' && which != 'b') { Serial.println("\nusage: clean <a|b> [rounds] [s]"); return; }
        String tail = rest.substring(1); tail.trim();
        int rounds = 0, s = 0;
        sscanf(tail.c_str(), "%d %d", &rounds, &s);
        if (rounds < 0 || rounds > 9 || s < 0 || s > 3600) {
            Serial.println("\nusage: clean <a|b> [rounds 1-9] [s 1-3600]");
            return;
        }
        if (!machineCleanBegin(which == 'a' ? PUMP_CHANNEL_A : PUMP_CHANNEL_B,
                               (uint8_t)rounds, (uint32_t)s * 1000UL))
            Serial.printf("\nrefused — the machine is %s\n", machineStateName());
        return;
    }
    if (line == "ui" || line.startsWith("ui ")) {
        // ui <choose|prime|fill|clean|settings> [a|b] [go], and ui notice [go|no]
        String rest = line.substring(2); rest.trim();
        String page = rest, tail;
        int sp = rest.indexOf(' ');
        if (sp >= 0) { page = rest.substring(0, sp); tail = rest.substring(sp + 1); tail.trim(); }
        uint8_t rail = 0xFF;
        if      (page == "choose")   rail = UI_RAIL_CHOOSE;
        else if (page == "prime")    rail = UI_RAIL_PRIME;
        else if (page == "fill")     rail = UI_RAIL_FILL;
        else if (page == "clean")    rail = UI_RAIL_CLEAN;
        else if (page == "settings") rail = UI_RAIL_SETTINGS;
        else if (page == "sensors")  rail = UI_RAIL_SENSORS;
        else if (page == "notice")   rail = UI_RAIL_NOTICE;
        if (rail == 0xFF) {
            Serial.println("\nusage: ui <choose|prime|fill|clean|settings|sensors> [a|b] [go], ui notice [go|no]");
            return;
        }
        uint8_t channel = UI_CHANNEL_NONE;
        uint8_t act = 0;
        if (tail.length()) {
            char which = tail[0] | 0x20;
            if ((which == 'a' || which == 'b') && (tail.length() == 1 || tail[1] == ' '))
                channel = which == 'a' ? PUMP_CHANNEL_A : PUMP_CHANNEL_B;
            act = tail.endsWith("go") ? UI_ACT_COMMIT : UI_ACT_NONE;
            if (rail == UI_RAIL_NOTICE && tail == "no") act = UI_ACT_DECLINE;
        }
        idleTouched();
        const uint8_t notice = machineNotice();
        const char *pressed =
            !act                               ? ""
            : rail == UI_RAIL_SETTINGS         ? ", and started the preview burst"
            : rail == UI_RAIL_SENSORS          ? ""
            : rail != UI_RAIL_NOTICE           ? ", and pressed START"
            : notice == NOTICE_LEAK            ? (act == UI_ACT_COMMIT ? ", and pressed Reset" : ", and pressed Silence alarm")
            : notice == NOTICE_REFILL_LEAK     ? (act == UI_ACT_COMMIT ? ", and pressed Reset" : ", which answers only to Reset")
            : notice == NOTICE_NO_WATER        ? (act == UI_ACT_COMMIT ? ", and pressed Try again" : ", and pressed Not now")
            : notice == NOTICE_MOVE            ? (act == UI_ACT_DECLINE ? ", and pressed Cancel" : ", which answers only to Cancel")
            : notice == NOTICE_SWEEP_DONE      ? (act == UI_ACT_COMMIT ? ", and pressed OK" : ", which says Done and has no Skip")
            : act == UI_ACT_COMMIT             ? ", and pressed OK, or Skip on Skip's confirmation"
                                               : ", and pressed Skip, or Cancel on Skip's confirmation";
        if (!linkUiShow(rail, channel, act)) {
            Serial.println("\n[ui] the enclosure display did not show it");
        } else {
            Serial.printf("\n[ui] the enclosure shows %s%s%s%s\n", page.c_str(),
                          channel == UI_CHANNEL_NONE ? "" : " for flavor ",
                          channel == UI_CHANNEL_NONE ? "" : machinePumpName(channel), pressed);
        }
        return;
    }
    if (line.startsWith("pump")) {
        String rest = line.substring(4); rest.trim();
        if (!rest.length()) { Serial.println("\nusage: pump <a|b> [ms]"); return; }
        char which = rest[0] | 0x20;
        if (which != 'a' && which != 'b') { Serial.println("\nusage: pump <a|b> [ms]"); return; }
        String msArg = rest.substring(1); msArg.trim();
        uint32_t ms = msArg.length() ? (uint32_t)msArg.toInt() : 2000;
        if (!machinePumpRun(which == 'a' ? PUMP_CHANNEL_A : PUMP_CHANNEL_B, ms))
            Serial.printf("\nrefused — the machine is %s\n", machineStateName());
        return;
    }

    Serial.printf("\nunknown: '%s' — 'help' for the list\n", line.c_str());
}
