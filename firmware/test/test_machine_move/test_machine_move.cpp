#include "../machine_host/machine_host.h"

// A move, and the starts that find a tank emptied, as the production machine runs them:
// machine.cpp whole, with the meter, the reeds, the relays and the flash replaced by the
// host's.
namespace {

const uint32_t kStep = machine_policy::kFlowSampleMs;

void runAt(uint32_t time) {
    host::now = time;
    machineService();
}

// Carry the loop forward a flow reading at a time.
void sampleFor(uint32_t ms) {
    for (uint32_t t = kStep; t <= ms; t += kStep) runAt(host::now + kStep);
}

// The carbonator's two reeds as the expander reads them: a closed reed pulls its pin low.
void carbonatorReeds(bool low, bool high) {
    uint8_t &pins = host::bus.at(pcba::MCP_RESERVOIR_B, host::kGpioB);
    pins |= 0x30;
    if (low) pins &= static_cast<uint8_t>(~0x10);
    if (high) pins &= static_cast<uint8_t>(~0x20);
}

// The power goes and comes back: every load dropped, nothing in RAM, the clock at zero.
void restart() {
    host::now = 0;
    memset(host::duties, 0, sizeof(host::duties));
    memset(host::modes, 0, sizeof(host::modes));
    reedCacheValid = false;
    reedIdleMs = 0;
    machineFlowSimulate(0, 0);
    machineBegin();
}

bool refillRelayClosed() {
    MachineThermal thermal;
    machineThermal(thermal);
    return thermal.refillRelay;
}

machine_policy::RefillState refillStateNow() {
    MachineThermal thermal;
    machineThermal(thermal);
    return static_cast<machine_policy::RefillState>(thermal.refillState);
}

MachineSweep sweepNow() {
    MachineSweep s;
    machineSweep(s);
    return s;
}

MachineMove moveNow() {
    MachineMove m;
    machineMove(m);
    return m;
}

MachineLevels levelsNow() {
    MachineLevels l;
    machineLevels(l);
    return l;
}

std::vector<machine_log::Entry> notedOf(machine_log::Kind kind) {
    std::vector<machine_log::Entry> out;
    for (const machine_log::Entry &entry : host::noted)
        if (entry.kind == kind) out.push_back(entry);
    return out;
}

// A first fill, as a machine that has been in service has had: asked for, and ended by the
// high reed.
void fillTheTank() {
    machineRefillRequest();
    sampleFor(1500);
    TEST_ASSERT_EQUAL(ST_REFILLING, machineState());
    carbonatorReeds(false, true);
    sampleFor(2000);
    TEST_ASSERT_EQUAL(ST_IDLE, machineState());
    TEST_ASSERT_TRUE(host::refillFilledInFlash);
}

// The float falls through the low reed's window and out of its foot, as a tank being emptied
// carries it.
void theFloatFallsThroughTheLowReed() {
    carbonatorReeds(false, false);
    sampleFor(2500);
    carbonatorReeds(true, false);
    sampleFor(3000);
    carbonatorReeds(false, false);
    sampleFor(2500);
}

// ── The move ──────────────────────────────────────────────────────────────

void test_a_machine_that_is_moving_starts_no_refill_and_opens_no_pour() {
    fillTheTank();
    TEST_ASSERT_TRUE(machineMoveBegin());
    TEST_ASSERT_TRUE(moveNow().moving);
    TEST_ASSERT_TRUE(host::sweepMovingInFlash);
    TEST_ASSERT_EQUAL_UINT8(NOTICE_MOVE, machineNotice());

    // The lever is down and the tank is emptying: no flavor follows what leaves.
    machineFlowSimulate(6, 600000);
    for (uint32_t t = kStep; t <= 2000; t += kStep) {
        runAt(host::now + kStep);
        TEST_ASSERT_FALSE(machineIsPouring());
        TEST_ASSERT_EQUAL_UINT16(0, machineValvesOpen());
    }
    TEST_ASSERT_TRUE(moveNow().flowing);
    TEST_ASSERT_TRUE(moveNow().pulses > 0);

    // The float asks for water on its way down, and the pump stays off a supply that is shut.
    theFloatFallsThroughTheLowReed();
    TEST_ASSERT_EQUAL(machine_policy::RefillState::Queued, refillStateNow());
    TEST_ASSERT_FALSE(refillRelayClosed());
    TEST_ASSERT_EQUAL(ST_IDLE, machineState());
    TEST_ASSERT_EQUAL_UINT8(NOTICE_MOVE, machineNotice());
    TEST_ASSERT_EQUAL_UINT32(0, notedOf(machine_log::Kind::Pour).size());

    machineFlowSimulate(0, 0);
    sampleFor(500);
    TEST_ASSERT_FALSE(moveNow().flowing);
}

void test_the_float_passing_the_low_reed_is_what_the_move_can_say_of_the_tank() {
    fillTheTank();
    TEST_ASSERT_TRUE(machineMoveBegin());
    TEST_ASSERT_FALSE(moveNow().belowLow);

    carbonatorReeds(false, false);
    sampleFor(2500);
    TEST_ASSERT_TRUE(levelsNow().valid);
    TEST_ASSERT_FALSE(levelsNow().carbBelow);

    // In the reed's window the water is at the mark.
    carbonatorReeds(true, false);
    sampleFor(2500);
    TEST_ASSERT_TRUE(levelsNow().carbLow);
    TEST_ASSERT_FALSE(levelsNow().carbBelow);

    carbonatorReeds(false, false);
    sampleFor(2500);
    TEST_ASSERT_FALSE(levelsNow().carbLow);
    TEST_ASSERT_TRUE(levelsNow().carbBelow);
    TEST_ASSERT_TRUE(moveNow().belowLow);

    // It is said of a move, and of nothing else.
    TEST_ASSERT_TRUE(machineMoveCancel());
    TEST_ASSERT_FALSE(levelsNow().carbBelow);
}

void test_a_move_called_off_runs_the_refill_the_float_asked_for() {
    fillTheTank();
    TEST_ASSERT_TRUE(machineMoveBegin());
    theFloatFallsThroughTheLowReed();
    TEST_ASSERT_FALSE(refillRelayClosed());

    TEST_ASSERT_TRUE(machineMoveCancel());
    TEST_ASSERT_FALSE(moveNow().moving);
    TEST_ASSERT_FALSE(host::sweepMovingInFlash);
    TEST_ASSERT_FALSE(machineMoveCancel());
    sampleFor(1500);
    TEST_ASSERT_EQUAL(ST_REFILLING, machineState());
    TEST_ASSERT_TRUE(refillRelayClosed());
    TEST_ASSERT_EQUAL_UINT8(NOTICE_NONE, machineNotice());

    // And it pours again.
    carbonatorReeds(false, true);
    sampleFor(2000);
    machineFlowSimulate(6, 5000);
    sampleFor(200);
    TEST_ASSERT_TRUE(machineIsPouring());
}

void test_the_power_going_ends_the_move_and_the_next_start_is_a_first_start() {
    fillTheTank();
    TEST_ASSERT_TRUE(machineMoveBegin());
    theFloatFallsThroughTheLowReed();
    TEST_ASSERT_TRUE(host::refillOwedInFlash);

    restart();
    TEST_ASSERT_FALSE(moveNow().moving);
    TEST_ASSERT_FALSE(host::sweepMovingInFlash);
    TEST_ASSERT_TRUE(sweepNow().owed);
    TEST_ASSERT_TRUE(host::sweepOwedInFlash);
    TEST_ASSERT_EQUAL_UINT8(NOTICE_SWEEP, machineNotice());
    TEST_ASSERT_FALSE(host::refillOwedInFlash);

    // No water goes in ahead of the sweep, from the float's old ask or from the start's own.
    sampleFor(6000);
    TEST_ASSERT_EQUAL(ST_IDLE, machineState());
    TEST_ASSERT_FALSE(refillRelayClosed());

    // The lever held to its target and let go, as at a new machine's first start.
    machineFlowSimulate(40, 600000);
    for (uint32_t guard = 0; guard < 2000 && !sweepNow().done; guard++) runAt(host::now + kStep);
    TEST_ASSERT_TRUE(sweepNow().done);
    machineFlowSimulate(0, 0);
    sampleFor(machine_policy::kSweepReleaseMs + 2 * kStep + 1500);
    TEST_ASSERT_FALSE(sweepNow().owed);
    TEST_ASSERT_EQUAL(ST_REFILLING, machineState());
    carbonatorReeds(false, true);
    sampleFor(2000);
    TEST_ASSERT_EQUAL(ST_IDLE, machineState());

    // A start after that is an ordinary one.
    restart();
    TEST_ASSERT_FALSE(sweepNow().owed);
    TEST_ASSERT_EQUAL_UINT8(NOTICE_NONE, machineNotice());
}

void test_a_move_begun_during_a_pour_ends_the_pour() {
    fillTheTank();
    machineFlowSimulate(6, 600000);
    sampleFor(300);
    TEST_ASSERT_TRUE(machineIsPouring());

    TEST_ASSERT_TRUE(machineMoveBegin());
    TEST_ASSERT_FALSE(machineIsPouring());
    TEST_ASSERT_EQUAL_UINT16(0, machineValvesOpen());
    const std::vector<machine_log::Entry> pours = notedOf(machine_log::Kind::Pour);
    TEST_ASSERT_EQUAL_UINT32(1, pours.size());
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(machine_log::PourEnd::Stopped),
                            machine_log::detailHigh(pours[0].detail));

    // The flow that is still coming opens no other.
    sampleFor(2000);
    TEST_ASSERT_FALSE(machineIsPouring());
    TEST_ASSERT_EQUAL_UINT32(1, notedOf(machine_log::Kind::Pour).size());
}

void test_a_move_begun_during_a_refill_stands_the_pump_down() {
    fillTheTank();
    carbonatorReeds(true, false);
    sampleFor(3500);
    TEST_ASSERT_EQUAL(ST_REFILLING, machineState());
    TEST_ASSERT_TRUE(refillRelayClosed());

    TEST_ASSERT_TRUE(machineMoveBegin());
    sampleFor(500);
    TEST_ASSERT_FALSE(refillRelayClosed());
    TEST_ASSERT_EQUAL(ST_IDLE, machineState());
    TEST_ASSERT_EQUAL_UINT16(0, machineValvesOpen());
    TEST_ASSERT_EQUAL(machine_policy::RefillState::Queued, refillStateNow());

    // It stays down for as long as the machine is moving.
    sampleFor(10000);
    TEST_ASSERT_FALSE(refillRelayClosed());
}

void test_a_machine_that_is_moving_begins_nothing_else() {
    fillTheTank();
    TEST_ASSERT_TRUE(machineMoveBegin());
    TEST_ASSERT_FALSE(machineFillBegin(0));
    TEST_ASSERT_FALSE(machineCleanBegin(0));
    TEST_ASSERT_FALSE(machineAirBegin(AIR_MODE_DRY, 0));
    TEST_ASSERT_FALSE(machinePrimeBegin(0));
    TEST_ASSERT_FALSE(machinePumpRun(0, 200));
    TEST_ASSERT_FALSE(machineSelfTestBegin());
    sampleFor(500);
    TEST_ASSERT_EQUAL(ST_IDLE, machineState());
    TEST_ASSERT_EQUAL_UINT16(0, machineValvesOpen());

    TEST_ASSERT_TRUE(machineMoveCancel());
    TEST_ASSERT_TRUE(machinePumpRun(0, 200));
    sampleFor(1000);
    TEST_ASSERT_EQUAL(ST_IDLE, machineState());
}

void test_a_move_is_refused_while_something_has_the_manifold() {
    TEST_ASSERT_TRUE(machinePumpRun(0, 500));
    TEST_ASSERT_FALSE(machineMoveBegin());
    TEST_ASSERT_FALSE(moveNow().moving);
    TEST_ASSERT_FALSE(host::sweepMovingInFlash);
    TEST_ASSERT_EQUAL_UINT8(NOTICE_NONE, machineNotice());

    sampleFor(1500);
    TEST_ASSERT_EQUAL(ST_IDLE, machineState());
    TEST_ASSERT_TRUE(machineMoveBegin());
    // Asked again, it is still the one move.
    TEST_ASSERT_TRUE(machineMoveBegin());
    TEST_ASSERT_TRUE(moveNow().moving);
}

void test_a_machine_moved_before_its_first_sweep_still_owes_it() {
    machineSweepOwe();
    TEST_ASSERT_TRUE(machineMoveBegin());
    TEST_ASSERT_EQUAL_UINT8(NOTICE_MOVE, machineNotice());

    // Gas let through now is the tank being emptied, and no part of the sweep.
    machineFlowSimulate(40, 3000);
    sampleFor(4000);
    TEST_ASSERT_EQUAL_UINT32(0, sweepNow().pulses);
    TEST_ASSERT_TRUE(sweepNow().owed);

    restart();
    TEST_ASSERT_TRUE(sweepNow().owed);
    TEST_ASSERT_EQUAL_UINT8(NOTICE_SWEEP, machineNotice());
    TEST_ASSERT_FALSE(host::sweepMovingInFlash);
}

void test_a_bench_can_hold_the_move_off_the_glasses() {
    TEST_ASSERT_TRUE(machineMoveBegin());
    machineNoticeHold(static_cast<uint8_t>(1u << NOTICE_MOVE));
    TEST_ASSERT_EQUAL_UINT8(NOTICE_MOVE, machineNoticeStanding());
    TEST_ASSERT_EQUAL_UINT8(NOTICE_NONE, machineNotice());
    machineFlowSimulate(6, 1000);
    sampleFor(1500);
    TEST_ASSERT_FALSE(machineIsPouring());
    machineNoticeHold(0);
    TEST_ASSERT_EQUAL_UINT8(NOTICE_MOVE, machineNotice());
}

void test_a_move_that_never_emptied_the_tank_still_starts_with_the_welcome() {
    fillTheTank();
    TEST_ASSERT_TRUE(machineMoveBegin());

    // The plug came out and went back with the water still at its high reed. The board cannot
    // tell, so the welcome stands, and Skip leaves the water as it is.
    restart();
    sampleFor(10000);
    TEST_ASSERT_TRUE(sweepNow().owed);
    TEST_ASSERT_EQUAL_UINT8(NOTICE_SWEEP, machineNotice());
    TEST_ASSERT_FALSE(refillRelayClosed());

    TEST_ASSERT_TRUE(machineSweepSkip());
    sampleFor(3000);
    TEST_ASSERT_FALSE(sweepNow().owed);
    TEST_ASSERT_EQUAL(ST_IDLE, machineState());
    TEST_ASSERT_FALSE(refillRelayClosed());
    TEST_ASSERT_EQUAL_UINT8(NOTICE_NONE, machineNotice());
}

// ── The water a start finds ───────────────────────────────────────────────

void test_a_tank_emptied_with_the_power_off_is_filled_at_the_next_start() {
    fillTheTank();

    // The plug is out, the lever lets everything go, and no reed is closed after it.
    carbonatorReeds(false, false);
    restart();
    TEST_ASSERT_EQUAL(ST_IDLE, machineState());
    sampleFor(3000);
    TEST_ASSERT_EQUAL(ST_REFILLING, machineState());
    TEST_ASSERT_TRUE(refillRelayClosed());
    TEST_ASSERT_TRUE(host::refillOwedInFlash);

    carbonatorReeds(false, true);
    sampleFor(2000);
    TEST_ASSERT_EQUAL(ST_IDLE, machineState());
    TEST_ASSERT_FALSE(host::refillOwedInFlash);
}

void test_a_start_that_finds_the_high_reed_closed_asks_for_nothing() {
    fillTheTank();
    restart();
    sampleFor(6000);
    TEST_ASSERT_EQUAL(ST_IDLE, machineState());
    TEST_ASSERT_FALSE(refillRelayClosed());
    TEST_ASSERT_FALSE(host::refillOwedInFlash);
}

void test_a_start_asks_once_and_not_again_when_the_water_falls() {
    fillTheTank();
    restart();
    sampleFor(3000);
    TEST_ASSERT_EQUAL(ST_IDLE, machineState());

    // A pour that leaves the float between its reeds is no reason to pump.
    carbonatorReeds(false, false);
    sampleFor(6000);
    TEST_ASSERT_EQUAL(ST_IDLE, machineState());
    TEST_ASSERT_FALSE(refillRelayClosed());
}

void test_a_board_that_never_filled_a_tank_asks_for_nothing_at_a_start() {
    carbonatorReeds(false, false);
    restart();
    sampleFor(6000);
    TEST_ASSERT_EQUAL(ST_IDLE, machineState());
    TEST_ASSERT_FALSE(refillRelayClosed());
    TEST_ASSERT_FALSE(host::refillOwedInFlash);
}

void test_a_start_that_owes_a_sweep_leaves_the_asking_to_the_sweep() {
    fillTheTank();
    carbonatorReeds(false, false);
    sampleFor(1500);
    machineSweepOwe();

    restart();
    sampleFor(6000);
    TEST_ASSERT_EQUAL(ST_IDLE, machineState());
    TEST_ASSERT_FALSE(refillRelayClosed());
    TEST_ASSERT_FALSE(host::refillOwedInFlash);
    TEST_ASSERT_EQUAL_UINT8(NOTICE_SWEEP, machineNotice());
}

void test_a_refill_already_owed_at_a_start_is_the_one_that_runs() {
    fillTheTank();
    carbonatorReeds(true, false);
    sampleFor(1700);
    TEST_ASSERT_TRUE(host::refillOwedInFlash);

    carbonatorReeds(false, false);
    restart();
    sampleFor(3000);
    TEST_ASSERT_EQUAL(ST_REFILLING, machineState());
    carbonatorReeds(false, true);
    sampleFor(2000);
    TEST_ASSERT_EQUAL(ST_IDLE, machineState());
    TEST_ASSERT_EQUAL_UINT32(2, notedOf(machine_log::Kind::Refill).size());
}

void test_a_reading_put_in_at_the_console_fills_no_tank() {
    machineSimReeds(false, false);
    machineRefillRequest();
    sampleFor(1500);
    TEST_ASSERT_EQUAL(ST_REFILLING, machineState());
    machineSimReeds(false, true);
    sampleFor(2000);
    TEST_ASSERT_EQUAL(ST_IDLE, machineState());
    TEST_ASSERT_FALSE(host::refillFilledInFlash);
    machineSimClear();
}

// ── Leak protection, unexplained refills & foam health end-to-end ─────────

void test_sump_leak_cuts_refill_closes_vk_sounds_alarm_and_requires_dry_clear() {
    fillTheTank();
    host::leakSensorEnabled = true;
    host::leakRefHz = 300000;
    host::leakSenseHz = 200000;
    sampleFor(2000);

    MachineProtection prot;
    machineProtection(prot);
    TEST_ASSERT_EQUAL_UINT8(LEAK_ST_DRY, prot.leakState);
    TEST_ASSERT_FALSE(machineLeakTripped());

    // Start a carbonator refill so V-K and relay #2 are energized.
    carbonatorReeds(true, false);
    sampleFor(2000);
    TEST_ASSERT_EQUAL(ST_REFILLING, machineState());
    TEST_ASSERT_TRUE(refillRelayClosed());
    TEST_ASSERT_TRUE((machineValvesOpen() & machine_policy::valveBit(machine_policy::Valve::K)) != 0);

    // Sump leak occurs (ratio = 0.40 < 0.55) for 3 samples (1.5 s).
    host::leakSenseHz = 120000;
    sampleFor(2000);

    TEST_ASSERT_TRUE(machineLeakTripped());
    TEST_ASSERT_EQUAL_UINT8(NOTICE_LEAK, machineNotice());
    TEST_ASSERT_EQUAL(ST_IDLE, machineState());
    TEST_ASSERT_FALSE(refillRelayClosed());
    TEST_ASSERT_EQUAL_UINT16(0, machineValvesOpen());
    TEST_ASSERT_EQUAL(SND_ALARM, host::sounding);

    // Liquid operations are refused while latched.
    TEST_ASSERT_FALSE(machineFillBegin(0));
    TEST_ASSERT_FALSE(machineCleanBegin(0));
    TEST_ASSERT_FALSE(machineAirBegin(AIR_MODE_DRY, 0));
    TEST_ASSERT_FALSE(machinePrimeBegin(0));
    TEST_ASSERT_FALSE(machineSelfTestBegin());

    // Silence quiets the buzzer while preserving the latch and V-K shutoff.
    TEST_ASSERT_TRUE(machineLeakSilence());
    TEST_ASSERT_EQUAL(SND_NONE, host::sounding);
    TEST_ASSERT_TRUE(machineLeakTripped());
    TEST_ASSERT_FALSE(machineLeakClear(false));  // still wet

    // Once sump dries out for 3 samples, clear succeeds and operations resume.
    host::leakSenseHz = 200000;
    sampleFor(2000);
    TEST_ASSERT_TRUE(machineLeakTripped());  // still latched until cleared
    TEST_ASSERT_TRUE(machineLeakClear(false));
    TEST_ASSERT_FALSE(machineLeakTripped());
    TEST_ASSERT_EQUAL_UINT8(NOTICE_NONE, machineNotice());
    TEST_ASSERT_TRUE(machinePumpRun(0, 200));
    sampleFor(500);
}

void test_unconnected_leak_stick_reports_sensor_fault_without_bricking_machine() {
    host::leakSensorEnabled = true;
    host::leakRefHz = 0;
    host::leakSenseHz = 0;
    sampleFor(2000);

    MachineProtection prot;
    machineProtection(prot);
    TEST_ASSERT_EQUAL_UINT8(LEAK_ST_SENSOR_FAULT, prot.leakState);
    TEST_ASSERT_FALSE(machineLeakTripped());
    TEST_ASSERT_EQUAL_UINT8(NOTICE_NONE, machineNotice());
    TEST_ASSERT_NOT_EQUAL(SND_ALARM, host::sounding);

    // Normal machine operations continue unaffected.
    TEST_ASSERT_TRUE(machinePumpRun(0, 200));
    sampleFor(500);
    TEST_ASSERT_EQUAL(ST_IDLE, machineState());
}

void test_two_unexplained_clo_refills_latch_lockout_and_block_vk_and_relay() {
    fillTheTank();
    MachineProtection prot;
    machineProtection(prot);
    TEST_ASSERT_TRUE(prot.refillArmed);
    TEST_ASSERT_EQUAL_UINT8(0, prot.unexplainedCount);

    // 1st CLO refill with 0 mL dispensed: runs, increments unexplained count to 1.
    carbonatorReeds(true, false);
    sampleFor(2000);
    TEST_ASSERT_EQUAL(ST_REFILLING, machineState());
    TEST_ASSERT_TRUE(refillRelayClosed());
    machineProtection(prot);
    TEST_ASSERT_EQUAL_UINT8(1, prot.unexplainedCount);
    TEST_ASSERT_FALSE(prot.refillLocked);
    carbonatorReeds(false, true);
    sampleFor(2000);
    TEST_ASSERT_EQUAL(ST_IDLE, machineState());

    // Normal pour (~250 mL) resets unexplained count back to 0 on next refill.
    machineFlowSimulate(20, 1500);  // 30 samples * 20 = 600 pulses (~263 mL)
    sampleFor(4000);
    TEST_ASSERT_EQUAL(ST_IDLE, machineState());
    carbonatorReeds(true, false);
    sampleFor(3000);
    TEST_ASSERT_EQUAL(ST_REFILLING, machineState());
    machineProtection(prot);
    TEST_ASSERT_EQUAL_UINT8(0, prot.unexplainedCount);
    carbonatorReeds(false, true);
    sampleFor(2000);
    TEST_ASSERT_EQUAL(ST_IDLE, machineState());

    // Now two consecutive CLO refills with ZERO pours:
    // #1 allowed (count=1)
    carbonatorReeds(true, false);
    sampleFor(3000);
    TEST_ASSERT_EQUAL(ST_REFILLING, machineState());
    carbonatorReeds(false, true);
    sampleFor(2000);
    TEST_ASSERT_EQUAL(ST_IDLE, machineState());

    // #2 blocked BEFORE opening V-K or closing relay #2!
    carbonatorReeds(true, false);
    sampleFor(3000);
    TEST_ASSERT_TRUE(machineRefillLeakLocked());
    TEST_ASSERT_EQUAL_UINT8(NOTICE_REFILL_LEAK, machineNotice());
    TEST_ASSERT_EQUAL(ST_IDLE, machineState());
    TEST_ASSERT_FALSE(refillRelayClosed());
    TEST_ASSERT_EQUAL_UINT16(0, machineValvesOpen());

    // Persists across reboot and clears on explicit clear.
    machinePersistService(true);
    TEST_ASSERT_TRUE(host::refillLeakLockInFlash);
    restart();
    TEST_ASSERT_TRUE(machineRefillLeakLocked());
    TEST_ASSERT_EQUAL_UINT8(NOTICE_REFILL_LEAK, machineNotice());
    TEST_ASSERT_TRUE(machineRefillLeakClear());
    TEST_ASSERT_FALSE(machineRefillLeakLocked());
    TEST_ASSERT_EQUAL_UINT8(NOTICE_NONE, machineNotice());
}

void test_idle_foam_health_calibrates_and_persists_through_cold_loop() {
    host::probeTankValid = true;
    host::probeCoilValid = true;
    host::probeCount = 2;
    host::probeCoilC = 2.0f;

    // Warm start -> compressor runs -> cools to 2.0 C -> enters ColdState::Off.
    auto runIdleWarmup = [&](uint32_t warmMinutes) {
        host::probeTankC = 5.0f;
        sampleFor(machine_policy::kMinOffMs + 3000);
        // Cool to 2.0 C and hold past kMinOnMs so compressor turns off normally.
        host::probeTankC = 1.9f;
        sampleFor(machine_policy::kMinOnMs + 3000);
        // Anchor at 2.0 C, then warm cleanly to 4.0 C over warmMinutes.
        host::probeTankC = 2.0f;
        sampleFor(2000);
        const uint32_t warmMs = warmMinutes * 60000UL;
        host::now += warmMs - 2000;
        host::probeTankC = 3.0f;
        sampleFor(1500);
        host::probeTankC = 4.0f;
        sampleFor(2000);
    };

    // 5 clean idle cycles warming 2.0 -> 4.0 C in 240 min (0.50 C/hr).
    for (int i = 0; i < 5; ++i) runIdleWarmup(240);

    MachineProtection prot;
    machineProtection(prot);
    TEST_ASSERT_EQUAL_UINT8(FOAM_ST_HEALTHY, prot.foamStatus);
    TEST_ASSERT_EQUAL_UINT16(5, prot.foamSamples);
    TEST_ASSERT_FLOAT_WITHIN(0.05f, 0.50f, prot.foamBaselineCPerHr);

    machinePersistService(true);
    TEST_ASSERT_TRUE(host::foamWrites >= 1);

    // Reboot preserves calibrated baseline.
    restart();
    machineProtection(prot);
    TEST_ASSERT_EQUAL_UINT8(FOAM_ST_HEALTHY, prot.foamStatus);
    TEST_ASSERT_EQUAL_UINT16(5, prot.foamSamples);
}

}  // namespace

void setUp() {
    static uint32_t bootMs = 1000;
    host::now = bootMs;
    bootMs += 1000000;
    host::gasMv = 0;
    host::attachSucceeds = true;
    host::pumpClosedAgainstDrive = false;
    host::refillOwedInFlash = false;
    host::leakLatchInFlash = machine_policy::LeakState::Unknown;
    host::tubeCareInFlash = machine_policy::TubeCareSnapshot();
    host::clockS = 0;
    host::refillSpentInFlash = 0;
    host::refillOwedWrites = 0;
    host::refillSpentWrites = 0;
    host::refillFilledInFlash = false;
    host::refillUnexplainedInFlash = 0;
    host::refillLeakLockInFlash = false;
    host::foamInFlash = machine_policy::FoamSnapshot();
    host::foamWrites = 0;
    host::leakSensorEnabled = false;
    host::leakRefHz = 0;
    host::leakSenseHz = 0;
    host::sweepOwedInFlash = false;
    host::sweepOwedWrites = 0;
    host::sweepMovingInFlash = false;
    host::flashForgets = false;
    host::sounding = SND_NONE;
    memset(host::played, 0, sizeof(host::played));
    memset(host::duties, 0, sizeof(host::duties));
    memset(host::modes, 0, sizeof(host::modes));
    host::bus.reset();
    // These file-local caches normally start fresh on each appliance boot.
    gasTrip = gasRaw = false;
    gasChanged = 0;
    reedCacheValid = false;
    reedIdleMs = 0;
    reservoirLevel[0] = reservoirLevel[1] = machine_policy::ReservoirLevel();
    machineSimClear();
    machineFlowSimulate(0, 0);
    machineNoticeHold(0);
    machineBegin();
    TEST_ASSERT_TRUE(machineIoReady());
    host::events.clear();
    host::noted.clear();
}

void tearDown() { TEST_ASSERT_FALSE(host::pumpClosedAgainstDrive); }

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_a_machine_that_is_moving_starts_no_refill_and_opens_no_pour);
    RUN_TEST(test_the_float_passing_the_low_reed_is_what_the_move_can_say_of_the_tank);
    RUN_TEST(test_a_move_called_off_runs_the_refill_the_float_asked_for);
    RUN_TEST(test_the_power_going_ends_the_move_and_the_next_start_is_a_first_start);
    RUN_TEST(test_a_move_begun_during_a_pour_ends_the_pour);
    RUN_TEST(test_a_move_begun_during_a_refill_stands_the_pump_down);
    RUN_TEST(test_a_machine_that_is_moving_begins_nothing_else);
    RUN_TEST(test_a_move_is_refused_while_something_has_the_manifold);
    RUN_TEST(test_a_machine_moved_before_its_first_sweep_still_owes_it);
    RUN_TEST(test_a_bench_can_hold_the_move_off_the_glasses);
    RUN_TEST(test_a_move_that_never_emptied_the_tank_still_starts_with_the_welcome);
    RUN_TEST(test_a_tank_emptied_with_the_power_off_is_filled_at_the_next_start);
    RUN_TEST(test_a_start_that_finds_the_high_reed_closed_asks_for_nothing);
    RUN_TEST(test_a_start_asks_once_and_not_again_when_the_water_falls);
    RUN_TEST(test_a_board_that_never_filled_a_tank_asks_for_nothing_at_a_start);
    RUN_TEST(test_a_start_that_owes_a_sweep_leaves_the_asking_to_the_sweep);
    RUN_TEST(test_a_refill_already_owed_at_a_start_is_the_one_that_runs);
    RUN_TEST(test_a_reading_put_in_at_the_console_fills_no_tank);
    RUN_TEST(test_sump_leak_cuts_refill_closes_vk_sounds_alarm_and_requires_dry_clear);
    RUN_TEST(test_unconnected_leak_stick_reports_sensor_fault_without_bricking_machine);
    RUN_TEST(test_two_unexplained_clo_refills_latch_lockout_and_block_vk_and_relay);
    RUN_TEST(test_idle_foam_health_calibrates_and_persists_through_cold_loop);
    return UNITY_END();
}
