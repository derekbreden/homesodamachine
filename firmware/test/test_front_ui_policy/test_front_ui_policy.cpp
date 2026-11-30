#include <unity.h>
#include <initializer_list>
#include "../../src_front/front_cooling.h"
#include "../../src_front/front_temperature_unit.h"
#include "../../src_front/front_touch_queue.h"
#include "../../src_front/front_ui_policy.h"
#include "../../src_front/front_protection.h"
#include "../../src_front/front_updates_policy.h"
#include "../../src_front/front_wifi_policy.h"
using namespace front_ui;
using machine_policy::ColdState;

void setUp() {}
void tearDown() {}

static void queued_and_running_operations_allow_only_stop() {
    // The input shield is raised when START is queued, and remains raised while
    // the operation is running or its authoritative answer is unavailable.
    for (bool held : {false, true}) {
        TEST_ASSERT_FALSE(allows(Action::SelectFlavor, true, held));
        TEST_ASSERT_FALSE(allows(Action::Dismiss, true, held));
        TEST_ASSERT_FALSE(allows(Action::Task, true, held));
        TEST_ASSERT_FALSE(allows(Action::Settings, true, held));
        TEST_ASSERT_FALSE(allows(Action::Edit, true, held));
        TEST_ASSERT_TRUE(allows(Action::Stop, true, held));
        TEST_ASSERT_FALSE(showBack(true, held));
    }
}

static void prime_keeps_cancellation_exits_available() {
    TEST_ASSERT_TRUE(allows(Action::Dismiss, false, true));
    TEST_ASSERT_TRUE(allows(Action::SelectFlavor, false, true));
    TEST_ASSERT_TRUE(allows(Action::Stop, false, true));
    TEST_ASSERT_FALSE(allows(Action::Task, false, true));
    TEST_ASSERT_FALSE(allows(Action::Settings, false, true));
    TEST_ASSERT_FALSE(allows(Action::Edit, false, true));
    // The held pad is the pane's one control; the rail and the portrait are the exits.
    TEST_ASSERT_FALSE(showBack(false, true));
    TEST_ASSERT_TRUE(showBack(false, false));
}

static void faucet_selection_dismisses_only_flavor_tasks() {
    TEST_ASSERT_TRUE(dismissForFaucetChange(false, true, false));
    TEST_ASSERT_FALSE(dismissForFaucetChange(true, true, false));
    TEST_ASSERT_FALSE(dismissForFaucetChange(false, false, false));
    TEST_ASSERT_FALSE(dismissForFaucetChange(false, true, true));
}

static void stale_sensor_readings_clear_at_deadline_and_across_clock_wrap() {
    TEST_ASSERT_FALSE(readingFresh(0, 1, 1500));
    TEST_ASSERT_TRUE(readingFresh(1000, 2499, 1500));
    TEST_ASSERT_FALSE(readingFresh(1000, 2500, 1500));
    TEST_ASSERT_TRUE(readingFresh(UINT32_MAX - 99, 100, 1500));
    TEST_ASSERT_FALSE(readingFresh(UINT32_MAX - 99, 1500, 1500));
}

static void available_uploads_precede_defaults_without_empty_pages() {
    uint8_t order[8];
    const uint8_t none[] = {0, 1, 2, 3};
    TEST_ASSERT_EQUAL_UINT8(4, imageOrder(0, order));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(none, order, 4);
    TEST_ASSERT_EQUAL_UINT8(1, imagePages(4));

    const uint8_t sparse[] = {5, 0, 1, 2, 3};
    TEST_ASSERT_EQUAL_UINT8(5, imageOrder(0x20, order));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(sparse, order, 5);
    TEST_ASSERT_EQUAL_UINT8(2, imagePages(5));

    const uint8_t two[] = {4, 6, 0, 1, 2, 3};
    TEST_ASSERT_EQUAL_UINT8(6, imageOrder(0x50, order));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(two, order, 6);

    const uint8_t three[] = {4, 5, 7, 0, 1, 2, 3};
    TEST_ASSERT_EQUAL_UINT8(7, imageOrder(0xb0, order));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(three, order, 7);

    const uint8_t all[] = {4, 5, 6, 7, 0, 1, 2, 3};
    TEST_ASSERT_EQUAL_UINT8(8, imageOrder(0xf0, order));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(all, order, 8);
    TEST_ASSERT_EQUAL_UINT8(2, imagePages(8));
}

static StatusPayload thermalStatus(ColdState cold) {
    StatusPayload status{};
    status.coldState = static_cast<uint8_t>(cold);
    status.tankCx10 = 37;
    status.coilCx10 = -18;
    return status;
}

static void cooling_distinguishes_a_startup_countdown_from_a_later_restart_hold() {
    StatusPayload s = thermalStatus(ColdState::Holding);
    s.startupCoolingS = 75;
    TEST_ASSERT_EQUAL(CoolingState::StartupWait, coolingState(true, s));
    s.startupCoolingS = 1;
    TEST_ASSERT_EQUAL(CoolingState::StartupWait, coolingState(true, s));
    s.startupCoolingS = 0;
    TEST_ASSERT_EQUAL(CoolingState::RestartHold, coolingState(true, s));
    s.startupCoolingS = STARTUP_COOLING_RUNNING;
    TEST_ASSERT_EQUAL(CoolingState::RestartHold, coolingState(true, s));
}

static void cooling_follows_the_relay_on_start_and_during_normal_operation() {
    StatusPayload s = thermalStatus(ColdState::On);
    s.startupCoolingS = STARTUP_COOLING_RUNNING;
    TEST_ASSERT_EQUAL(CoolingState::Paused, coolingState(true, s));
    s.flags = STATUS_F_COMPRESSOR;
    TEST_ASSERT_EQUAL(CoolingState::Running, coolingState(true, s));
    s.startupCoolingS = 0;
    TEST_ASSERT_EQUAL(CoolingState::Running, coolingState(true, s));
    s.coldState = static_cast<uint8_t>(ColdState::Off);
    TEST_ASSERT_EQUAL(CoolingState::Running, coolingState(true, s));
    s.flags = 0;
    TEST_ASSERT_EQUAL(CoolingState::Idle, coolingState(true, s));
}

static void cooling_protections_keep_individual_readings_and_honor_the_gas_trip() {
    StatusPayload s = thermalStatus(ColdState::Freeze);
    TEST_ASSERT_EQUAL(CoolingState::FreezeProtection, coolingState(true, s));
    s.coldState = static_cast<uint8_t>(ColdState::Fault);
    TEST_ASSERT_EQUAL(CoolingState::ProbeFault, coolingState(true, s));
    s.coilCx10 = TEMP_UNREAD;
    TEST_ASSERT_TRUE(temperatureAvailable(true, s.tankCx10));
    TEST_ASSERT_FALSE(temperatureAvailable(true, s.coilCx10));
    s.coldState = static_cast<uint8_t>(ColdState::Off);
    TEST_ASSERT_EQUAL(CoolingState::ProbeFault, coolingState(true, s));
    s.coldState = static_cast<uint8_t>(ColdState::Fault);
    s.flags = STATUS_F_GAS_TRIP;
    TEST_ASSERT_EQUAL(CoolingState::Paused, coolingState(true, s));
}

static void cooling_requires_an_available_status_and_a_recognized_controller_state() {
    StatusPayload s = thermalStatus(ColdState::On);
    s.flags = STATUS_F_COMPRESSOR;
    TEST_ASSERT_EQUAL(CoolingState::Unavailable, coolingState(false, s));
    s.coldState = UINT8_MAX;
    TEST_ASSERT_EQUAL(CoolingState::Unavailable, coolingState(true, s));
}

static void temperatures_round_once_in_the_selected_unit() {
    char out[16];
    const struct { int16_t cx10; const char *f, *c, *probeF, *probeC; } readings[] = {
        {168, "62°F", "17°C", "62.2°F", "16.8°C"},
        {-175, "1°F", "-18°C", "0.5°F", "-17.5°C"},
        {-225, "-9°F", "-23°C", "-8.5°F", "-22.5°C"},
        {-1, "32°F", "0°C", "31.8°F", "-0.1°C"},
        {-178, "0°F", "-18°C", "0.0°F", "-17.8°C"},
        {-550, "-67°F", "-55°C", "-67.0°F", "-55.0°C"},
        {1250, "257°F", "125°C", "257.0°F", "125.0°C"},
        {TEMP_UNREAD, "--", "--", "--", "--"},
    };
    for (const auto &r : readings) {
        formatTemperature(out, sizeof(out), r.cx10, true, TEMP_UNIT_FAHRENHEIT, Degrees::Whole);
        TEST_ASSERT_EQUAL_STRING(r.f, out);
        formatTemperature(out, sizeof(out), r.cx10, true, TEMP_UNIT_CELSIUS, Degrees::Whole);
        TEST_ASSERT_EQUAL_STRING(r.c, out);
        formatTemperature(out, sizeof(out), r.cx10, true, TEMP_UNIT_FAHRENHEIT, Degrees::Tenths);
        TEST_ASSERT_EQUAL_STRING(r.probeF, out);
        formatTemperature(out, sizeof(out), r.cx10, true, TEMP_UNIT_CELSIUS, Degrees::Tenths);
        TEST_ASSERT_EQUAL_STRING(r.probeC, out);
    }
    for (uint8_t unit : {TEMP_UNIT_CELSIUS, TEMP_UNIT_FAHRENHEIT}) {
        formatTemperature(out, sizeof(out), 168, false, unit, Degrees::Whole);
        TEST_ASSERT_EQUAL_STRING("--", out);
        formatTemperature(out, sizeof(out), 168, false, unit, Degrees::Tenths);
        TEST_ASSERT_EQUAL_STRING("--", out);
    }
}

static void unitReadback(TemperatureUnitSetting &s, uint8_t result, uint64_t revision,
                         uint8_t unit, uint32_t now) {
    uint8_t frame[SETTING_STATE_HEADER_SIZE + 1] = {SETTING_TEMPERATURE_UNIT, SETTING_GLOBAL, result};
    for (uint8_t i = 0; i < 8; ++i) frame[3 + i] = uint8_t(revision >> (i * 8));
    frame[11] = 1;
    frame[12] = unit;
    s.receive(frame, sizeof(frame), now);
}

static void unit_changes_need_a_fresh_machine_revision() {
    TemperatureUnitSetting s;
    uint8_t write[SETTING_SET_HEADER_SIZE + 1];
    TEST_ASSERT_EQUAL_UINT8(TEMP_UNIT_FAHRENHEIT, s.unit());
    TEST_ASSERT_FALSE(s.select(TEMP_UNIT_CELSIUS, 0, write));
    TEST_ASSERT_TRUE(s.queryDue(0));
    TEST_ASSERT_FALSE(s.queryDue(100));
    const uint8_t oldBoard[SETTING_STATE_HEADER_SIZE] = {SETTING_TEMPERATURE_UNIT, SETTING_GLOBAL, SETTING_INVALID};
    s.receive(oldBoard, sizeof(oldBoard), 120);
    TEST_ASSERT_EQUAL(TemperatureUnitSetting::State::Unsupported, s.state(150));
    TEST_ASSERT_FALSE(s.select(TEMP_UNIT_CELSIUS, 150, write));

    unitReadback(s, SETTING_OK, 0x123456789ABCDEF0ull, TEMP_UNIT_CELSIUS, UINT32_MAX - 100);
    TEST_ASSERT_TRUE(s.canChange(1));
    TEST_ASSERT_FALSE(s.select(TEMP_UNIT_CELSIUS, 1, write));
    TEST_ASSERT_FALSE(s.select(2, 1, write));
    TEST_ASSERT_TRUE(s.select(TEMP_UNIT_FAHRENHEIT, 20, write));
    const uint8_t expected[] = {SETTING_TEMPERATURE_UNIT, SETTING_GLOBAL, 0xF0, 0xDE, 0xBC,
                                 0x9A, 0x78, 0x56, 0x34, 0x12, 1, TEMP_UNIT_FAHRENHEIT};
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, write, sizeof(expected));
    TEST_ASSERT_EQUAL_UINT8(TEMP_UNIT_CELSIUS, s.unit());
    TEST_ASSERT_FALSE(s.canChange(30));
    unitReadback(s, SETTING_OK, 43, TEMP_UNIT_FAHRENHEIT, 40);
    TEST_ASSERT_EQUAL_UINT8(TEMP_UNIT_FAHRENHEIT, s.unit());
    TEST_ASSERT_FALSE(s.select(TEMP_UNIT_CELSIUS, 6000, write));
    TEST_ASSERT_EQUAL(TemperatureUnitSetting::State::Waiting, s.state(6000));
    unitReadback(s, SETTING_OK, 45, TEMP_UNIT_CELSIUS, 6100);
    s.observeControllerUptime(100, 820, 720000);  // The glass slept while the controller kept running.
    TEST_ASSERT_EQUAL_UINT8(TEMP_UNIT_CELSIUS, s.unit());
    s.observeControllerUptime(820, 10, 15000);
    TEST_ASSERT_EQUAL_UINT8(TEMP_UNIT_FAHRENHEIT, s.unit());
    TEST_ASSERT_FALSE(s.canChange(6200));
    TEST_ASSERT_TRUE(s.queryDue(6200));
}

static void lost_unit_acknowledgments_reconcile_without_overwriting_a_phone_change() {
    using State = TemperatureUnitSetting::State;
    TemperatureUnitSetting s;
    uint8_t write[SETTING_SET_HEADER_SIZE + 1];
    unitReadback(s, SETTING_OK, 41, TEMP_UNIT_FAHRENHEIT, 1000);
    TEST_ASSERT_TRUE(s.select(TEMP_UNIT_CELSIUS, 1010, write));
    unitReadback(s, SETTING_OK, 41, TEMP_UNIT_FAHRENHEIT, 1020);  // Earlier GET still in flight.
    TEST_ASSERT_EQUAL(State::Updating, s.state(1020));
    TEST_ASSERT_EQUAL_UINT8(TEMP_UNIT_FAHRENHEIT, s.unit());
    TEST_ASSERT_FALSE(s.queryDue(1200));
    TEST_ASSERT_TRUE(s.queryDue(1500));
    unitReadback(s, SETTING_OK, 42, TEMP_UNIT_CELSIUS, 1510);  // A later GET recovers the lost ACK.
    TEST_ASSERT_EQUAL(State::Ready, s.state(1510));
    TEST_ASSERT_EQUAL_UINT8(TEMP_UNIT_CELSIUS, s.unit());

    TEST_ASSERT_TRUE(s.select(TEMP_UNIT_FAHRENHEIT, 1600, write));
    unitReadback(s, SETTING_CONFLICT, 44, TEMP_UNIT_CELSIUS, 1620);
    TEST_ASSERT_EQUAL(State::ChangedElsewhere, s.state(1620));
    TEST_ASSERT_EQUAL_UINT8(TEMP_UNIT_CELSIUS, s.unit());
    TEST_ASSERT_TRUE(s.select(TEMP_UNIT_FAHRENHEIT, 2000, write));
    TEST_ASSERT_EQUAL_UINT8(44, write[2]);
    TEST_ASSERT_EQUAL(State::Unconfirmed, s.state(4500));
    unitReadback(s, SETTING_OK, 44, TEMP_UNIT_CELSIUS, 4600);
    TEST_ASSERT_EQUAL(State::Unconfirmed, s.state(4600));
    TEST_ASSERT_TRUE(s.canChange(4600));
    unitReadback(s, SETTING_STORAGE_FAILURE, 44, TEMP_UNIT_CELSIUS, 4700);
    TEST_ASSERT_EQUAL(State::StorageError, s.state(4700));
    TEST_ASSERT_FALSE(s.canChange(4700));
    unitReadback(s, SETTING_OK, 45, TEMP_UNIT_FAHRENHEIT, 4800);
    TEST_ASSERT_EQUAL(State::Ready, s.state(4800));
    TEST_ASSERT_EQUAL_UINT8(TEMP_UNIT_FAHRENHEIT, s.unit());
}

static void damaged_or_unrelated_setting_frames_do_not_change_the_unit() {
    TemperatureUnitSetting s;
    uint8_t bytes[SETTING_STATE_HEADER_SIZE + 1] = {SETTING_TEMPERATURE_UNIT, SETTING_GLOBAL, SETTING_OK, 91};
    bytes[11] = 1; bytes[12] = TEMP_UNIT_CELSIUS;
    s.receive(bytes, sizeof(bytes) - 1, 1000);
    bytes[0] = SETTING_SOUND;
    s.receive(bytes, sizeof(bytes), 1001);
    bytes[0] = SETTING_TEMPERATURE_UNIT; bytes[1] = 0;
    s.receive(bytes, sizeof(bytes), 1002);
    unitReadback(s, SETTING_OK, 0, TEMP_UNIT_CELSIUS, 1003);
    unitReadback(s, SETTING_OK, 1, 2, 1004);
    TEST_ASSERT_EQUAL_UINT8(TEMP_UNIT_FAHRENHEIT, s.unit());
    TEST_ASSERT_FALSE(s.canChange(1010));
    unitReadback(s, SETTING_STORAGE_FAILURE, 0, TEMP_UNIT_CELSIUS, 1020);
    TEST_ASSERT_EQUAL_UINT8(TEMP_UNIT_CELSIUS, s.unit());
    TEST_ASSERT_FALSE(s.canChange(1020));
}

static void wifi_keyboard_shift_cycles_and_drops_after_one_letter() {
    KeyboardState kb;
    TEST_ASSERT_EQUAL(KeyboardLayer::Letters, kb.layer);
    TEST_ASSERT_EQUAL(ShiftState::Off, kb.shift);
    TEST_ASSERT_EQUAL_UINT8(0, kb.mapIndex());

    kb.pressShift();
    TEST_ASSERT_EQUAL(ShiftState::Once, kb.shift);
    TEST_ASSERT_TRUE(kb.uppercase());
    TEST_ASSERT_EQUAL_UINT8(1, kb.mapIndex());

    kb.typedCharacter();
    TEST_ASSERT_EQUAL(ShiftState::Off, kb.shift);
    TEST_ASSERT_FALSE(kb.uppercase());

    kb.pressShift();
    kb.pressShift();
    TEST_ASSERT_EQUAL(ShiftState::Lock, kb.shift);
    kb.typedCharacter();
    TEST_ASSERT_EQUAL(ShiftState::Lock, kb.shift);

    kb.pressShift();
    TEST_ASSERT_EQUAL(ShiftState::Off, kb.shift);
}

static void wifi_keyboard_layers_toggle_and_cover_printable_ascii() {
    KeyboardState kb;
    kb.pressShift();
    kb.pressNumbersToggle();
    TEST_ASSERT_EQUAL(KeyboardLayer::Numbers, kb.layer);
    TEST_ASSERT_EQUAL(ShiftState::Off, kb.shift);
    TEST_ASSERT_EQUAL_UINT8(2, kb.mapIndex());

    kb.pressSymbolsToggle();
    TEST_ASSERT_EQUAL(KeyboardLayer::Symbols, kb.layer);
    TEST_ASSERT_EQUAL_UINT8(3, kb.mapIndex());

    kb.pressSymbolsToggle();
    TEST_ASSERT_EQUAL(KeyboardLayer::Numbers, kb.layer);

    kb.pressNumbersToggle();
    TEST_ASSERT_EQUAL(KeyboardLayer::Letters, kb.layer);
    TEST_ASSERT_EQUAL_UINT8(0, kb.mapIndex());

    bool seen[128] = {};
    seen[' '] = true;
    for (uint8_t layer = 0; layer < 4; ++layer) {
        for (const char *p = kWifiLayerChars[layer]; *p; ++p) {
            const unsigned char c = static_cast<unsigned char>(*p);
            if (c < 128) seen[c] = true;
        }
    }
    for (int c = 0x20; c <= 0x7E; ++c) {
        TEST_ASSERT_TRUE(seen[c]);
    }
}

static void wifi_submit_requires_ssid_and_enforces_wpa_limits() {
    TEST_ASSERT_FALSE(wifiCanSubmit(WifiStep::Idle, false, 8));
    TEST_ASSERT_FALSE(wifiCanSubmit(WifiStep::Connecting, false, 8));
    TEST_ASSERT_FALSE(wifiCanSubmit(WifiStep::NetworkName, true, 0));
    TEST_ASSERT_TRUE(wifiCanSubmit(WifiStep::NetworkName, true, 1));
    TEST_ASSERT_TRUE(wifiCanSubmit(WifiStep::NetworkName, true, kWifiSsidMaxLen));
    TEST_ASSERT_FALSE(wifiCanSubmit(WifiStep::NetworkName, true, kWifiSsidMaxLen + 1));

    TEST_ASSERT_FALSE(wifiCanSubmit(WifiStep::Password, false, 0));
    TEST_ASSERT_TRUE(wifiCanSubmit(WifiStep::Password, false, 1));
    TEST_ASSERT_TRUE(wifiCanSubmit(WifiStep::Password, true, 0));
    TEST_ASSERT_TRUE(wifiCanSubmit(WifiStep::Password, false, kWifiPasswordMaxLen));
    TEST_ASSERT_FALSE(wifiCanSubmit(WifiStep::Password, false, kWifiPasswordMaxLen + 1));

    // Reusable single-field text entry (e.g. optional 0..20 B flavor name).
    TEST_ASSERT_FALSE(wifiCanSubmit(WifiStep::CustomText, false, 4));
    TEST_ASSERT_TRUE(textEntryCanSubmit(0, FLAVOR_NAME_MAX, true));
    TEST_ASSERT_FALSE(textEntryCanSubmit(0, FLAVOR_NAME_MAX, false));
    TEST_ASSERT_TRUE(textEntryCanSubmit(FLAVOR_NAME_MAX, FLAVOR_NAME_MAX, true));
    TEST_ASSERT_FALSE(textEntryCanSubmit(FLAVOR_NAME_MAX + 1, FLAVOR_NAME_MAX, true));
}

static void touch_queue_preserves_rapid_single_finger_349_burst() {
    TouchTracker t;
    const TouchPoint p3[] = {{0, 200, 230}};
    const TouchPoint p4[] = {{0, 280, 230}};
    const TouchPoint p9[] = {{0, 680, 230}};

    // Entire "349" sequence completes before LVGL drains a single event.
    t.feedFrame(p3, 1, 100, true);
    t.feedFrame(nullptr, 0, 135, true);
    t.feedFrame(p4, 1, 160, true);
    t.feedFrame(nullptr, 0, 195, true);
    t.feedFrame(p9, 1, 220, true);
    t.feedFrame(nullptr, 0, 255, true);

    TEST_ASSERT_EQUAL_UINT8(6, t.queued());
    const uint16_t wantX[6] = {200, 200, 280, 280, 680, 680};
    const bool wantDown[6] = {true, false, true, false, true, false};
    for (int i = 0; i < 6; ++i) {
        TouchEvent ev{};
        bool more = false;
        TEST_ASSERT_TRUE(t.pop(ev, more));
        TEST_ASSERT_EQUAL(wantDown[i], ev.pressed);
        TEST_ASSERT_EQUAL_UINT16(wantX[i], ev.x);
        TEST_ASSERT_EQUAL(i < 5, more);
    }
}

static void touch_queue_commits_two_finger_rollover_without_phantom_repress() {
    TouchTracker t;
    const TouchPoint f3[] = {{0, 200, 230}};
    const TouchPoint f34[] = {{0, 200, 230}, {1, 280, 230}};
    const TouchPoint f4[] = {{1, 280, 230}};
    const TouchPoint f49[] = {{1, 280, 230}, {2, 680, 230}};

    t.feedFrame(f3, 1, 100, true);
    t.feedFrame(f34, 2, 130, true);   // Finger 1 hits '4' before finger 0 leaves '3'.
    t.feedFrame(f4, 1, 145, true);    // Finger 0 finishes lifting.
    t.feedFrame(f49, 2, 165, true);   // Finger 2 hits '9' before finger 1 leaves '4'.
    t.feedFrame(f4, 1, 185, true);    // Finger 2 lifts while finger 1 is still resting.
    t.feedFrame(nullptr, 0, 205, true);

    TEST_ASSERT_EQUAL_UINT8(6, t.queued());
    const uint16_t wantX[6] = {200, 200, 280, 280, 680, 680};
    const bool wantDown[6] = {true, false, true, false, true, false};
    for (int i = 0; i < 6; ++i) {
        TouchEvent ev{};
        bool more = false;
        TEST_ASSERT_TRUE(t.pop(ev, more));
        TEST_ASSERT_EQUAL(wantDown[i], ev.pressed);
        TEST_ASSERT_EQUAL_UINT16(wantX[i], ev.x);
    }
}

static void touch_queue_bridges_long_hold_drops_and_releases_on_timeout() {
    TouchTracker t;
    const TouchPoint hold[] = {{0, 500, 350}};
    t.feedFrame(hold, 1, 1000, false);
    t.feedFrame(hold, 1, 1350, false);   // Held > 300 ms.
    TouchEvent ev{};
    bool more = false;
    TEST_ASSERT_TRUE(t.pop(ev, more));
    TEST_ASSERT_TRUE(ev.pressed);

    // One dropped frame at 1360 ms is bridged without releasing.
    t.feedFrame(nullptr, 0, 1360, false);
    TEST_ASSERT_TRUE(t.liveDown());
    TEST_ASSERT_TRUE(t.bridged());
    TEST_ASSERT_EQUAL_UINT8(0, t.queued());

    // After 150 ms with no new frames, serviceTimeout emits the release.
    t.serviceTimeout(1499);
    TEST_ASSERT_TRUE(t.liveDown());
    t.serviceTimeout(1500);
    TEST_ASSERT_FALSE(t.liveDown());
    TEST_ASSERT_TRUE(t.pop(ev, more));
    TEST_ASSERT_FALSE(ev.pressed);
}

static void key_popover_alternates_pulses_on_repeated_same_key_taps() {
    KeyPopState pop;
    TEST_ASSERT_EQUAL(KeyPopVisual::Hidden, pop.visual(100));

    // Tap 1: press shows Held, commit flashes PulseA, settles to Linger, then hides.
    pop.press(4);
    TEST_ASSERT_EQUAL(KeyPopVisual::Held, pop.visual(100));
    pop.commit(4, 120);
    TEST_ASSERT_EQUAL(KeyPopVisual::PulseA, pop.visual(120));
    TEST_ASSERT_EQUAL(KeyPopVisual::PulseA, pop.visual(174));
    TEST_ASSERT_EQUAL(KeyPopVisual::Linger, pop.visual(175));
    TEST_ASSERT_EQUAL(KeyPopVisual::Linger, pop.visual(254));
    TEST_ASSERT_TRUE(pop.tick(255));
    TEST_ASSERT_EQUAL(KeyPopVisual::Hidden, pop.visual(255));

    // Rapid repeated tap on the exact same key toggles PulseB -> PulseA even mid-pulse.
    pop.commit(4, 300);
    TEST_ASSERT_EQUAL(KeyPopVisual::PulseB, pop.visual(310));
    pop.commit(4, 330);
    TEST_ASSERT_EQUAL(KeyPopVisual::PulseA, pop.visual(340));

    // Slide-off cancel hides a held popover without flashing a commit.
    pop.press(4);
    TEST_ASSERT_EQUAL(KeyPopVisual::Held, pop.visual(500));
    pop.cancelIfHeld();
    TEST_ASSERT_EQUAL(KeyPopVisual::Hidden, pop.visual(500));
}

static void key_tick_pacer_spaces_rapid_triples_without_dropping_follow_through() {
    KeyTickPacer pacer;
    TEST_ASSERT_FALSE(pacer.ready(100));

    // Rapid triple arrives at t=100; first tick fires immediately, next two space at 75 ms.
    pacer.enqueue();
    pacer.enqueue();
    pacer.enqueue();
    TEST_ASSERT_TRUE(pacer.take(100));
    TEST_ASSERT_EQUAL_UINT8(2, pacer.pending);
    TEST_ASSERT_FALSE(pacer.take(105));
    TEST_ASSERT_FALSE(pacer.take(174));
    TEST_ASSERT_TRUE(pacer.take(175));
    TEST_ASSERT_FALSE(pacer.take(249));

    // A second rapid triple follows immediately before the first triple finishes draining.
    pacer.enqueue();
    pacer.enqueue();
    pacer.enqueue();
    TEST_ASSERT_EQUAL_UINT8(4, pacer.pending);

    uint32_t sent[4] = {};
    uint8_t count = 0;
    for (uint32_t t = 250; t <= 600; ++t) {
        if (pacer.take(t)) sent[count++] = t;
    }
    TEST_ASSERT_EQUAL_UINT8(4, count);
    TEST_ASSERT_EQUAL_UINT32(250, sent[0]);
    TEST_ASSERT_EQUAL_UINT32(325, sent[1]);
    TEST_ASSERT_EQUAL_UINT32(400, sent[2]);
    TEST_ASSERT_EQUAL_UINT32(475, sent[3]);
    TEST_ASSERT_EQUAL_UINT8(0, pacer.pending);

    // Queue holds up to kKeyTickQueueMax without overflowing.
    for (int i = 0; i < 20; ++i) pacer.enqueue();
    TEST_ASSERT_EQUAL_UINT8(kKeyTickQueueMax, pacer.pending);
}

static void wifi_summary_and_connected_detail_format_all_states(void) {
    WifiStatusPayload st{};
    char buf[80];

    wifiSummaryText(st, false, buf, sizeof(buf));
    TEST_ASSERT_EQUAL_STRING("Not connected", buf);

    wifiSummaryText(st, true, buf, sizeof(buf));
    TEST_ASSERT_EQUAL_STRING("Unavailable", buf);

    st.flags = WIFI_ST_F_RADIO_UP;
    st.state = WIFI_STATE_OFF;
    wifiSummaryText(st, true, buf, sizeof(buf));
    TEST_ASSERT_EQUAL_STRING("Not connected", buf);

    st.state = WIFI_STATE_CONNECTING;
    wifiSummaryText(st, true, buf, sizeof(buf));
    TEST_ASSERT_EQUAL_STRING("Connecting...", buf);

    st.flags = WIFI_ST_F_RADIO_UP | WIFI_ST_F_RECONNECT;
    wifiSummaryText(st, true, buf, sizeof(buf));
    TEST_ASSERT_EQUAL_STRING("Reconnecting...", buf);

    st.state = WIFI_STATE_CONNECTED;
    st.flags = WIFI_ST_F_RADIO_UP | WIFI_ST_F_CONFIGURED;
    st.rssi = -48;
    // 192.168.1.42 in network byte order (LSB = 192)
    st.ip = 192u | (168u << 8) | (1u << 16) | (42u << 24);
    wifi_policy::copyBounded(st.ssid, sizeof(st.ssid), "Kitchen-2.4G");
    wifiSummaryText(st, true, buf, sizeof(buf));
    TEST_ASSERT_EQUAL_STRING("Kitchen-2.4G", buf);

    wifiConnectedDetail(st, buf, sizeof(buf));
    TEST_ASSERT_EQUAL_STRING("Connected  \xE2\x80\xA2  192.168.1.42  \xE2\x80\xA2  Strong", buf);

    wifiConnectedDetail(st, buf, sizeof(buf), true);
    TEST_ASSERT_EQUAL_STRING("Connected  \xE2\x80\xA2  Cloud online  \xE2\x80\xA2  Strong", buf);

    st.rssi = 0;
    wifiConnectedDetail(st, buf, sizeof(buf), true);
    TEST_ASSERT_EQUAL_STRING("Connected  \xE2\x80\xA2  Cloud online", buf);
}

static void updates_view_formats_every_direct_ota_phase(void) {
    DirectOtaStatePayload st{};
    UpdatesView v{};

    // Unknown state before first reply defaults to Connect to Wi-Fi with button hidden.
    formatUpdatesView(st, false, "2026.11.28", v);
    TEST_ASSERT_EQUAL_STRING("Wi-Fi off", v.rowSummary);
    TEST_ASSERT_EQUAL_STRING("Connect to Wi-Fi", v.headline);
    TEST_ASSERT_EQUAL_STRING("Connect to Wi-Fi in Settings to update directly.", v.detail);
    TEST_ASSERT_FALSE(v.showProgress);
    TEST_ASSERT_FALSE(v.showButton);

    // Idle with Wi-Fi off.
    st.phase = DIRECT_OTA_PHASE_IDLE;
    st.flags = 0;
    formatUpdatesView(st, true, "2026.11.28", v);
    TEST_ASSERT_EQUAL_STRING("Wi-Fi off", v.rowSummary);
    TEST_ASSERT_EQUAL_STRING("Connect to Wi-Fi", v.headline);
    TEST_ASSERT_FALSE(v.showButton);
    TEST_ASSERT_FALSE(updatesPhaseBusy(st.phase));

    // Idle with Wi-Fi up, already up to date.
    st.flags = DIRECT_OTA_F_WIFI_UP | DIRECT_OTA_F_CAPABLE;
    formatUpdatesView(st, true, "2026.11.28", v);
    TEST_ASSERT_EQUAL_STRING("Up to date", v.rowSummary);
    TEST_ASSERT_EQUAL_STRING("Up to date", v.headline);
    TEST_ASSERT_EQUAL_STRING("Running 2026.11.28", v.detail);
    TEST_ASSERT_TRUE(v.showButton);
    TEST_ASSERT_FALSE(v.buttonDisabled);
    TEST_ASSERT_EQUAL_STRING("Check for updates", v.buttonLabel);
    TEST_ASSERT_EQUAL_UINT8(DIRECT_OTA_ACT_CHECK, v.buttonAction);

    // Idle with update available (fallback without info, then with release notes & estimate).
    st.flags = DIRECT_OTA_F_WIFI_UP | DIRECT_OTA_F_CAPABLE | DIRECT_OTA_F_UPDATE_AVAIL;
    snprintf(st.availVersion, sizeof(st.availVersion), "2026.11.29 4f7b9e1");
    formatUpdatesView(st, true, "2026.11.28", v);
    TEST_ASSERT_EQUAL_STRING("Update available", v.rowSummary);
    TEST_ASSERT_EQUAL_STRING("Update available", v.headline);
    TEST_ASSERT_EQUAL_STRING("Version 2026.11.29 4f7b9e1 is ready to install.", v.detail);
    TEST_ASSERT_EQUAL_STRING("Pouring pauses briefly during install", v.estimateNote);
    TEST_ASSERT_TRUE(v.showButton);
    TEST_ASSERT_FALSE(v.buttonDisabled);
    TEST_ASSERT_TRUE(v.buttonAccent);
    TEST_ASSERT_EQUAL_STRING("Update now", v.buttonLabel);
    TEST_ASSERT_EQUAL_UINT8(DIRECT_OTA_ACT_INSTALL, v.buttonAction);
    TEST_ASSERT_EQUAL(UpdatesTone::Accent, v.tone);

    DirectOtaInfoPayload info{};
    info.estSeconds = 180;
    info.autoUpdate = 1;
    snprintf(info.summary, sizeof(info.summary), "Faster pour response and overnight updates.");
    formatUpdatesView(st, true, "2026.11.28", v, &info);
    TEST_ASSERT_EQUAL_STRING("Faster pour response and overnight updates.", v.detail);
    TEST_ASSERT_EQUAL_STRING("About ~3 min  \xE2\x80\xA2  pouring pauses briefly", v.estimateNote);

    // Checking.
    st.phase = DIRECT_OTA_PHASE_CHECKING;
    TEST_ASSERT_TRUE(updatesPhaseBusy(st.phase));
    formatUpdatesView(st, true, "2026.11.28", v);
    TEST_ASSERT_EQUAL_STRING("Checking...", v.rowSummary);
    TEST_ASSERT_EQUAL_STRING("Checking for updates...", v.headline);
    TEST_ASSERT_FALSE(v.showProgress);
    TEST_ASSERT_TRUE(v.showButton);
    TEST_ASSERT_TRUE(v.buttonDisabled);

    // Downloading.
    st.phase = DIRECT_OTA_PHASE_DOWNLOADING;
    st.percent = 42;
    st.stepDone = 1;
    st.stepTotal = 4;
    TEST_ASSERT_TRUE(updatesPhaseBusy(st.phase));
    formatUpdatesView(st, true, "2026.11.28", v);
    TEST_ASSERT_EQUAL_STRING("Downloading 42%", v.rowSummary);
    TEST_ASSERT_EQUAL_STRING("Downloading update...", v.headline);
    TEST_ASSERT_EQUAL_STRING("Version 2026.11.29 4f7b9e1", v.detail);
    TEST_ASSERT_TRUE(v.showProgress);
    TEST_ASSERT_EQUAL_UINT8(42, v.percent);
    TEST_ASSERT_EQUAL_STRING("42%  \xE2\x80\xA2  Step 2 of 4", v.progressNote);
    TEST_ASSERT_TRUE(v.buttonDisabled);

    // Verifying.
    st.phase = DIRECT_OTA_PHASE_VERIFYING;
    st.percent = 100;
    st.stepDone = 1;
    st.stepTotal = 3;
    TEST_ASSERT_TRUE(updatesPhaseBusy(st.phase));
    formatUpdatesView(st, true, "2026.11.28", v);
    TEST_ASSERT_EQUAL_STRING("Verifying...", v.rowSummary);
    TEST_ASSERT_EQUAL_STRING("Verifying...", v.headline);
    TEST_ASSERT_TRUE(v.showProgress);
    TEST_ASSERT_EQUAL_STRING("100%  \xE2\x80\xA2  Step 2 of 3", v.progressNote);
    TEST_ASSERT_TRUE(v.buttonDisabled);

    // Installing.
    st.phase = DIRECT_OTA_PHASE_INSTALLING;
    st.percent = 65;
    st.stepDone = 2;
    st.stepTotal = 3;
    TEST_ASSERT_TRUE(updatesPhaseBusy(st.phase));
    formatUpdatesView(st, true, "2026.11.28", v);
    TEST_ASSERT_EQUAL_STRING("Installing 65%", v.rowSummary);
    TEST_ASSERT_EQUAL_STRING("Installing update...", v.headline);
    TEST_ASSERT_TRUE(v.showProgress);
    TEST_ASSERT_EQUAL_UINT8(65, v.percent);
    TEST_ASSERT_EQUAL_STRING("65%  \xE2\x80\xA2  Step 3 of 3", v.progressNote);
    TEST_ASSERT_TRUE(v.buttonDisabled);

    // Rebooting.
    st.phase = DIRECT_OTA_PHASE_REBOOTING;
    st.stepDone = 3;
    st.stepTotal = 3;
    TEST_ASSERT_TRUE(updatesPhaseBusy(st.phase));
    formatUpdatesView(st, true, "2026.11.28", v);
    TEST_ASSERT_EQUAL_STRING("Restarting...", v.rowSummary);
    TEST_ASSERT_EQUAL_STRING("Restarting...", v.headline);
    TEST_ASSERT_TRUE(v.showProgress);
    TEST_ASSERT_EQUAL_UINT8(100, v.percent);
    TEST_ASSERT_EQUAL_STRING("Step 3 of 3", v.progressNote);
    TEST_ASSERT_TRUE(v.buttonDisabled);

    // Done.
    st.phase = DIRECT_OTA_PHASE_DONE;
    TEST_ASSERT_FALSE(updatesPhaseBusy(st.phase));
    formatUpdatesView(st, true, "2026.11.29", v);
    TEST_ASSERT_EQUAL_STRING("Up to date", v.rowSummary);
    TEST_ASSERT_EQUAL_STRING("Up to date", v.headline);
    TEST_ASSERT_EQUAL_STRING("Running 2026.11.29", v.detail);
    TEST_ASSERT_FALSE(v.showProgress);
    TEST_ASSERT_TRUE(v.showButton);
    TEST_ASSERT_FALSE(v.buttonDisabled);
    TEST_ASSERT_EQUAL_STRING("Check for updates", v.buttonLabel);

    // Failed with Wi-Fi up offers Check for updates; with Wi-Fi off hides button.
    st.phase = DIRECT_OTA_PHASE_FAILED;
    st.err = DIRECT_OTA_ERR_HTTP;
    TEST_ASSERT_FALSE(updatesPhaseBusy(st.phase));
    formatUpdatesView(st, true, "2026.11.28", v);
    TEST_ASSERT_EQUAL_STRING("Update failed", v.rowSummary);
    TEST_ASSERT_EQUAL_STRING("Update failed", v.headline);
    TEST_ASSERT_EQUAL_STRING("Could not reach homesodamachine.com", v.detail);
    TEST_ASSERT_EQUAL(UpdatesTone::Warn, v.tone);
    TEST_ASSERT_TRUE(v.showButton);
    TEST_ASSERT_FALSE(v.buttonDisabled);
    TEST_ASSERT_EQUAL_STRING("Check for updates", v.buttonLabel);

    st.flags = 0;
    st.err = DIRECT_OTA_ERR_NO_WIFI;
    formatUpdatesView(st, true, "2026.11.28", v);
    TEST_ASSERT_EQUAL_STRING("Wi-Fi off", v.rowSummary);
    TEST_ASSERT_EQUAL_STRING("Update failed", v.headline);
    TEST_ASSERT_FALSE(v.showButton);
}

static void updates_view_formats_every_direct_ota_error(void) {
    struct ErrCase { uint8_t err; const char *expected; };
    const ErrCase cases[] = {
        {DIRECT_OTA_ERR_NONE, "Update failed."},
        {DIRECT_OTA_ERR_NO_WIFI, "Connect to Wi-Fi in Settings first."},
        {DIRECT_OTA_ERR_HTTP, "Could not reach homesodamachine.com"},
        {DIRECT_OTA_ERR_VERIFY, "Download verification failed."},
        {DIRECT_OTA_ERR_BUSY, "Machine is busy. Try again when idle."},
        {DIRECT_OTA_ERR_FLASH, "Could not write update to board."},
        {DIRECT_OTA_ERR_UNTRUSTED, "Update request was not authorized."},
        {DIRECT_OTA_ERR_NO_MEM, "Not enough memory to update."},
        {DIRECT_OTA_ERR_MACHINE_BUSY, "Finish pouring or active cycle first."},
        {99, "Update failed."},
    };
    TEST_ASSERT_EQUAL_STRING("", updatesErrorText(DIRECT_OTA_ERR_NONE));
    for (const ErrCase &c : cases) {
        DirectOtaStatePayload st{};
        st.phase = DIRECT_OTA_PHASE_FAILED;
        st.flags = DIRECT_OTA_F_WIFI_UP;
        st.err = c.err;
        UpdatesView v{};
        formatUpdatesView(st, true, "2026.11.28", v);
        TEST_ASSERT_EQUAL_STRING("Update failed", v.headline);
        TEST_ASSERT_EQUAL_STRING(c.expected, v.detail);
    }
}

static void settings_overview_five_rows_and_forgot_note_fit_viewport(void) {
    namespace L = settings_overview_layout;
    TEST_ASSERT_EQUAL_INT(418, L::kViewportH);
    TEST_ASSERT_EQUAL_INT(5, L::kRowCount);
    TEST_ASSERT_GREATER_OR_EQUAL_INT(44, L::kRowH);
    TEST_ASSERT_GREATER_OR_EQUAL_INT(0, L::kCoolingY);
    TEST_ASSERT_GREATER_OR_EQUAL_INT(L::kCoolingY + L::kCoolingH, L::kUnitY);
    TEST_ASSERT_GREATER_OR_EQUAL_INT(L::kUnitY + L::kUnitH, L::kMenuY);
    TEST_ASSERT_EQUAL_INT(L::kMenuY, L::rowY(0));
    TEST_ASSERT_EQUAL_INT(L::menuBottom(), L::rowY(L::kRowCount - 1) + L::kRowH);
    TEST_ASSERT_GREATER_OR_EQUAL_INT(L::menuBottom(), L::kForgotNoteY);
    TEST_ASSERT_LESS_OR_EQUAL_INT(L::kViewportH, L::contentBottom());
}

static void protection_alert_and_sensor_formatters_cover_all_states(void) {
    ProtectionPayload p{};
    LeakAlertView v{};
    char buf[64];
    ProtectionTone tone = ProtectionTone::Neutral;

    // Non-leak notice stays hidden.
    formatLeakAlert(NOTICE_NO_WATER, true, p, v);
    TEST_ASSERT_FALSE(v.visible);

    // Latched sump leak while wet disables Reset and offers Silence alarm.
    p.leakState = LEAK_ST_LEAK;
    p.flags = PROT_F_LEAK_LATCHED;
    p.leakRefHz = 300000;
    p.leakSenseHz = 120000;
    p.leakRatioX1000 = 400;
    formatLeakAlert(NOTICE_LEAK, true, p, v);
    TEST_ASSERT_TRUE(v.visible);
    TEST_ASSERT_FALSE(v.isDeepFlood);
    TEST_ASSERT_TRUE(v.showSilence);
    TEST_ASSERT_TRUE(v.silenceEnabled);
    TEST_ASSERT_FALSE(v.resetEnabled);
    TEST_ASSERT_EQUAL_STRING("Sump leak detected", v.title);
    TEST_ASSERT_EQUAL_STRING("Silence alarm", v.silenceLabel);
    TEST_ASSERT_NOT_NULL(strstr(v.liveLine, "WET"));

    // Silenced + dry enables Reset and updates Silence button text.
    p.flags = PROT_F_LEAK_LATCHED | PROT_F_LEAK_SILENCED | PROT_F_LEAK_LIVE_DRY;
    p.leakRatioX1000 = 667;
    formatLeakAlert(NOTICE_LEAK, true, p, v);
    TEST_ASSERT_FALSE(v.silenceEnabled);
    TEST_ASSERT_EQUAL_STRING("Alarm silenced", v.silenceLabel);
    TEST_ASSERT_TRUE(v.resetEnabled);
    TEST_ASSERT_TRUE(v.liveDry);
    TEST_ASSERT_NOT_NULL(strstr(v.liveLine, "DRY (ratio 0.67)"));

    // Deep flood switches kicker/title.
    p.leakState = LEAK_ST_DEEP_FLOOD;
    p.flags = PROT_F_LEAK_LATCHED;
    p.leakRefHz = 80000;
    formatLeakAlert(NOTICE_LEAK, true, p, v);
    TEST_ASSERT_TRUE(v.isDeepFlood);
    TEST_ASSERT_EQUAL_STRING("Deep sump flood", v.title);

    // Unexplained-refill lockout enables Reset lockout with no Silence button.
    p.flags = PROT_F_REFILL_LOCKED;
    p.unexplainedCount = 2;
    p.dispensedMl = 10;
    formatLeakAlert(NOTICE_REFILL_LEAK, true, p, v);
    TEST_ASSERT_TRUE(v.visible);
    TEST_ASSERT_TRUE(v.isRefillLock);
    TEST_ASSERT_FALSE(v.showSilence);
    TEST_ASSERT_TRUE(v.resetEnabled);
    TEST_ASSERT_EQUAL_STRING("Unexplained refills", v.title);
    TEST_ASSERT_EQUAL_STRING("Reset lockout", v.resetLabel);

    // Sensor detail & overview summary formatters.
    p = ProtectionPayload{};
    p.leakState = LEAK_ST_DRY;
    p.leakRatioX1000 = 667;
    p.foamStatus = FOAM_ST_DEGRADED;
    p.foamBaselineX100 = 45;
    p.foamCurrentX100 = 115;
    p.foamRatioX100 = 256;
    p.foamSamples = 12;
    p.foamLastOffMin = 104;

    formatSumpStickValue(true, p, buf, sizeof(buf), tone);
    TEST_ASSERT_EQUAL_STRING("Dry (0.67)", buf);
    TEST_ASSERT_EQUAL(ProtectionTone::Good, tone);

    formatUnexplainedValue(true, p, buf, sizeof(buf), tone);
    TEST_ASSERT_EQUAL_STRING("0 / 2", buf);
    TEST_ASSERT_EQUAL(ProtectionTone::Good, tone);

    formatFoamStatusValue(true, p, buf, sizeof(buf), tone);
    TEST_ASSERT_EQUAL_STRING("DEGRADED (2.56x)", buf);
    TEST_ASSERT_EQUAL(ProtectionTone::Warn, tone);

    formatFoamRateValue(true, p, buf, sizeof(buf));
    TEST_ASSERT_EQUAL_STRING("1.15 / 0.45 °C/h", buf);

    formatFoamCyclesValue(true, p, buf, sizeof(buf));
    TEST_ASSERT_EQUAL_STRING("12 (104 min off)", buf);

    formatSensorsSummary(true, p, buf, sizeof(buf), tone);
    TEST_ASSERT_EQUAL_STRING("Foam degraded", buf);
    TEST_ASSERT_EQUAL(ProtectionTone::Warn, tone);

    // Unconnected stick on bench shows clean non-alarming status.
    p.leakState = LEAK_ST_SENSOR_FAULT;
    p.leakRefHz = 0;
    p.foamStatus = FOAM_ST_CALIBRATING;
    p.foamSamples = 0;
    formatSumpStickValue(true, p, buf, sizeof(buf), tone);
    TEST_ASSERT_EQUAL_STRING("Not connected", buf);
    formatSensorsSummary(true, p, buf, sizeof(buf), tone);
    TEST_ASSERT_EQUAL_STRING("No leak stick", buf);
    TEST_ASSERT_EQUAL(ProtectionTone::Neutral, tone);
}

static void settings_subview_layouts_and_auto_update_setting_hold_invariants(void) {
    namespace UL = updates_layout;
    TEST_ASSERT_EQUAL_INT(646, UL::kViewportW);
    TEST_ASSERT_EQUAL_INT(418, UL::kViewportH);
    TEST_ASSERT_GREATER_OR_EQUAL_INT(44, UL::kActionH);
    TEST_ASSERT_GREATER_OR_EQUAL_INT(44, UL::kAutoRowH);
    TEST_ASSERT_LESS_OR_EQUAL_INT(UL::kViewportH, UL::kFooterY + UL::kFooterH);

    namespace PL = phones_layout;
    TEST_ASSERT_EQUAL_INT(TRUST_LIST_PAGE_MAX, PL::kRowsPerPage);
    TEST_ASSERT_GREATER_OR_EQUAL_INT(44, PL::kRemoveBtnH);
    TEST_ASSERT_LESS_OR_EQUAL_INT(PL::kViewportH, PL::kForgetY + PL::kForgetH);

    namespace ML = machine_layout;
    TEST_ASSERT_GREATER_OR_EQUAL_INT(44, ML::kMoveRowH);
    TEST_ASSERT_GREATER_OR_EQUAL_INT(44, ML::kResetRowH);
    TEST_ASSERT_LESS_OR_EQUAL_INT(ML::kViewportH, ML::kResetNoteY + ML::kResetNoteH);

    AutoUpdateSetting s;
    uint8_t write[SETTING_SET_HEADER_SIZE + 1];
    TEST_ASSERT_FALSE(s.enabled());
    TEST_ASSERT_FALSE(s.select(1, 100, write));

    uint8_t stateFrame[SETTING_STATE_HEADER_SIZE + 1] = {
        SETTING_AUTO_UPDATE, SETTING_GLOBAL, SETTING_OK
    };
    const uint64_t rev = 0x0000000100000005ull;
    for (uint8_t i = 0; i < 8; ++i) stateFrame[3 + i] = uint8_t(rev >> (i * 8));
    stateFrame[11] = 1;
    stateFrame[12] = 0;
    s.receive(stateFrame, sizeof(stateFrame), 1000);
    TEST_ASSERT_TRUE(s.canChange(1010));
    TEST_ASSERT_FALSE(s.enabled());
    TEST_ASSERT_TRUE(s.select(1, 1020, write));
    TEST_ASSERT_EQUAL_UINT8(SETTING_AUTO_UPDATE, write[0]);
    TEST_ASSERT_EQUAL_UINT8(SETTING_GLOBAL, write[1]);
    TEST_ASSERT_EQUAL_UINT8(1, write[10]);
    TEST_ASSERT_EQUAL_UINT8(1, write[11]);

    const uint64_t rev2 = 0x0000000100000006ull;
    for (uint8_t i = 0; i < 8; ++i) stateFrame[3 + i] = uint8_t(rev2 >> (i * 8));
    stateFrame[12] = 1;
    s.receive(stateFrame, sizeof(stateFrame), 1050);
    TEST_ASSERT_TRUE(s.enabled());
    TEST_ASSERT_EQUAL(AutoUpdateSetting::State::Ready, s.state(1060));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(queued_and_running_operations_allow_only_stop);
    RUN_TEST(prime_keeps_cancellation_exits_available);
    RUN_TEST(faucet_selection_dismisses_only_flavor_tasks);
    RUN_TEST(stale_sensor_readings_clear_at_deadline_and_across_clock_wrap);
    RUN_TEST(available_uploads_precede_defaults_without_empty_pages);
    RUN_TEST(cooling_distinguishes_a_startup_countdown_from_a_later_restart_hold);
    RUN_TEST(cooling_follows_the_relay_on_start_and_during_normal_operation);
    RUN_TEST(cooling_protections_keep_individual_readings_and_honor_the_gas_trip);
    RUN_TEST(cooling_requires_an_available_status_and_a_recognized_controller_state);
    RUN_TEST(temperatures_round_once_in_the_selected_unit);
    RUN_TEST(unit_changes_need_a_fresh_machine_revision);
    RUN_TEST(lost_unit_acknowledgments_reconcile_without_overwriting_a_phone_change);
    RUN_TEST(damaged_or_unrelated_setting_frames_do_not_change_the_unit);
    RUN_TEST(wifi_keyboard_shift_cycles_and_drops_after_one_letter);
    RUN_TEST(wifi_keyboard_layers_toggle_and_cover_printable_ascii);
    RUN_TEST(wifi_submit_requires_ssid_and_enforces_wpa_limits);
    RUN_TEST(touch_queue_preserves_rapid_single_finger_349_burst);
    RUN_TEST(touch_queue_commits_two_finger_rollover_without_phantom_repress);
    RUN_TEST(touch_queue_bridges_long_hold_drops_and_releases_on_timeout);
    RUN_TEST(key_popover_alternates_pulses_on_repeated_same_key_taps);
    RUN_TEST(key_tick_pacer_spaces_rapid_triples_without_dropping_follow_through);
    RUN_TEST(wifi_summary_and_connected_detail_format_all_states);
    RUN_TEST(updates_view_formats_every_direct_ota_phase);
    RUN_TEST(updates_view_formats_every_direct_ota_error);
    RUN_TEST(settings_overview_five_rows_and_forgot_note_fit_viewport);
    RUN_TEST(protection_alert_and_sensor_formatters_cover_all_states);
    RUN_TEST(settings_subview_layouts_and_auto_update_setting_hold_invariants);
    return UNITY_END();
}
