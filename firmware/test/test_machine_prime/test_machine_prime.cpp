#include "../machine_host/machine_host.h"

namespace {

constexpr uint32_t kSession = 0x1234;
constexpr uint32_t kHold = 0x5678;
uint8_t lastPrimeState = 0xff;
uint32_t lastPrimeElapsed = 0;
bool lastEventSessionOwned = false;
uint32_t primeEventCount = 0;
uint32_t pumpDoneCount = 0;

void onPrime(uint8_t phase, uint8_t, uint32_t elapsed) {
    if (phase != PRIME_RUNNING && machineState() == ST_IDLE) {
        TEST_ASSERT_EQUAL_HEX16(0, machineValvesOpen());
        TEST_ASSERT_EQUAL_UINT32(0, host::duties[PIN_PUMP_A]);
        TEST_ASSERT_EQUAL_UINT32(0, host::duties[PIN_PUMP_B]);
        TEST_ASSERT_FALSE(host::pumpClosedAgainstDrive);
    }
    lastPrimeState = phase;
    lastPrimeElapsed = elapsed;
    lastEventSessionOwned = machinePrimeEventIsSessionOwned();
    ++primeEventCount;
}
void onPumpDone(uint8_t) { ++pumpDoneCount; }

MachinePrimeSessionState session() {
    MachinePrimeSessionState value;
    machineReadPrimeSessionState(value);
    return value;
}

uint16_t dispensePair(uint8_t channel) {
    using machine_policy::Valve;
    using machine_policy::valveBit;
    return channel == 0 ? valveBit(Valve::E) | valveBit(Valve::G)
                        : valveBit(Valve::H) | valveBit(Valve::J);
}

int pumpPin(uint8_t channel) { return channel == 0 ? PIN_PUMP_A : PIN_PUMP_B; }

void runAt(uint32_t time) {
    host::now = time;
    machineService();
}

void start(uint8_t channel = 0, MachinePrimeSource source = MACHINE_PRIME_ENCLOSURE) {
    TEST_ASSERT_TRUE(machinePrimeSessionActivate(channel, kSession));
    TEST_ASSERT_TRUE(machinePrimeSessionHoldBegin(source, channel, kSession, kHold));
}

void expectWet(uint8_t channel) {
    TEST_ASSERT_TRUE(machineIsPriming());
    TEST_ASSERT_TRUE(machineDispenseWindowOpen());
    TEST_ASSERT_EQUAL_HEX16(dispensePair(channel), machineValvesOpen());
    TEST_ASSERT_EQUAL_UINT32(255, host::duties[pumpPin(channel)]);
    TEST_ASSERT_EQUAL_UINT32(0, host::duties[pumpPin(channel ^ 1)]);
    TEST_ASSERT_EQUAL_UINT8(PRIME_SESSION_RUNNING, session().phase);
    MachineThermal thermal;
    machineThermal(thermal);
    TEST_ASSERT_FALSE(thermal.refillRelay);
}

void expectParked() {
    TEST_ASSERT_FALSE(machineIsPriming());
    TEST_ASSERT_FALSE(machineDispenseWindowOpen());
    TEST_ASSERT_EQUAL_HEX16(0, machineValvesOpen());
    TEST_ASSERT_EQUAL_UINT32(0, host::duties[PIN_PUMP_A]);
    TEST_ASSERT_EQUAL_UINT32(0, host::duties[PIN_PUMP_B]);
    TEST_ASSERT_EQUAL(INPUT, host::modes[PIN_PUMP_A]);
    TEST_ASSERT_EQUAL(INPUT, host::modes[PIN_PUMP_B]);
    TEST_ASSERT_FALSE(host::pumpClosedAgainstDrive);
}

void expectOutcome(uint8_t phase, uint8_t outcome, uint32_t elapsed) {
    const MachinePrimeSessionState value = session();
    TEST_ASSERT_EQUAL_UINT8(phase, value.phase);
    TEST_ASSERT_EQUAL_UINT8(PRIME_OWNER_NONE, value.owner);
    TEST_ASSERT_EQUAL_UINT8(outcome, value.outcome);
    TEST_ASSERT_EQUAL_UINT32(elapsed, value.elapsedMs);
}

size_t firstDuty(uint32_t duty) {
    for (size_t i = 0; i < host::events.size(); ++i)
        if (host::events[i].kind == host::EventKind::Duty && host::events[i].value == duty)
            return i;
    return host::events.size();
}

void expectCleanPump(uint8_t channel, uint8_t step, uint16_t valves) {
    MachineCleanState value;
    machineReadCleanState(value);
    TEST_ASSERT_TRUE(machineIsCleaning());
    TEST_ASSERT_EQUAL_UINT8(step, value.step);
    TEST_ASSERT_EQUAL_UINT8(channel, value.channel);
    TEST_ASSERT_EQUAL_HEX16(valves, machineValvesOpen());
    TEST_ASSERT_EQUAL_UINT32(255, host::duties[pumpPin(channel)]);
    TEST_ASSERT_EQUAL_UINT32(0, host::duties[pumpPin(channel ^ 1)]);
}

void beginCleanWaterFill(uint8_t channel) {
    using machine_policy::Valve;
    using machine_policy::valveBit;
    const uint16_t valves = valveBit(Valve::A) | (channel == 0
        ? valveBit(Valve::C) | valveBit(Valve::F)
        : valveBit(Valve::D) | valveBit(Valve::I));
    host::bus.at(channel == 0 ? pcba::MCP_RESERVOIR_A : pcba::MCP_RESERVOIR_B,
                 host::kGpioB) = 0xff;
    TEST_ASSERT_TRUE(machineCleanBegin(channel, 1, 1000));
    runAt(host::now + 1000);  // the opening funnel step ends
    TEST_ASSERT_EQUAL_UINT32(0, host::duties[pumpPin(channel)]);
    runAt(host::now + machine_policy::kCleanSettleMs);
    expectCleanPump(channel, CLEAN_STEP_WATER_FILL, valves);
}

void test_clean_water_fill_pumps_both_channels_until_full_then_flushes() {
    for (uint8_t channel = 0; channel < 2; ++channel) {
        beginCleanWaterFill(channel);
        const uint16_t fillValves = machineValvesOpen();
        host::bus.at(channel == 0 ? pcba::MCP_RESERVOIR_A : pcba::MCP_RESERVOIR_B,
                     host::kGpioB) &= static_cast<uint8_t>(~machine_policy::kReservoirReedFull);
        runAt(host::now + machine_policy::kCleanReedPeriodMs);
        TEST_ASSERT_EQUAL_UINT32(0, host::duties[pumpPin(channel)]);
        const uint16_t coastingValves = fillValves &
            ~machine_policy::valveBit(machine_policy::Valve::A);
        TEST_ASSERT_EQUAL_HEX16(coastingValves, machineValvesOpen());
        runAt(host::now + machine_policy::kCleanSettleMs - 1);
        TEST_ASSERT_EQUAL_UINT32(0, host::duties[pumpPin(channel)]);
        TEST_ASSERT_EQUAL_HEX16(coastingValves, machineValvesOpen());
        runAt(host::now + 1);
        expectCleanPump(channel, CLEAN_STEP_FLUSH, dispensePair(channel));
        runAt(host::now + 1000);
        runAt(host::now + machine_policy::kCleanSettleMs);
        MachineCleanState value;
        machineReadCleanState(value);
        TEST_ASSERT_FALSE(machineIsCleaning());
        TEST_ASSERT_EQUAL_UINT8(CLEAN_OUTCOME_DONE, value.outcome);
        expectParked();
    }
}

void test_clean_water_fill_timeout_aborts_cycle_and_never_advances_rounds() {
    for (uint8_t channel = 0; channel < 2; ++channel) {
        host::noted.clear();
        host::sounding = SND_NONE;
        host::bus.at(channel == 0 ? pcba::MCP_RESERVOIR_A : pcba::MCP_RESERVOIR_B,
                     host::kGpioB) = 0xff;
        TEST_ASSERT_TRUE(machineCleanBegin(channel, 3, 1000));
        runAt(host::now + 1000);  // opening funnel step ends
        runAt(host::now + machine_policy::kCleanSettleMs);
        const uint16_t fillValves = machineValvesOpen();
        expectCleanPump(channel, CLEAN_STEP_WATER_FILL, fillValves);

        // Full reed never closes: hitting the water-fill deadline must cut V-A
        // and pump immediately, settle, then abort with CLEAN_OUTCOME_FAULT —
        // never advancing to Flush or Rounds 2 & 3.
        runAt(host::now + 999);
        expectCleanPump(channel, CLEAN_STEP_WATER_FILL, fillValves);
        runAt(host::now + 1);
        TEST_ASSERT_EQUAL_UINT32(0, host::duties[pumpPin(channel)]);
        TEST_ASSERT_EQUAL_HEX16(fillValves & ~machine_policy::valveBit(machine_policy::Valve::A),
                                machineValvesOpen());
        runAt(host::now + machine_policy::kCleanSettleMs);
        MachineCleanState value;
        machineReadCleanState(value);
        TEST_ASSERT_FALSE(machineIsCleaning());
        TEST_ASSERT_EQUAL_UINT8(CLEAN_OUTCOME_FAULT, value.outcome);
        TEST_ASSERT_EQUAL_UINT8(CLEAN_STEP_WATER_FILL, value.step);
        TEST_ASSERT_EQUAL_UINT8(1, value.round);
        TEST_ASSERT_EQUAL(SND_FAULT, host::sounding);
        expectParked();

        // Staying idle for several seconds never starts Round 2 or Flush.
        runAt(host::now + 5000);
        TEST_ASSERT_FALSE(machineIsCleaning());
        expectParked();
    }
}

void test_clean_stop_stops_water_fill_motor_before_closing_its_valves() {
    for (uint8_t channel = 0; channel < 2; ++channel) {
        beginCleanWaterFill(channel);
        const uint16_t valves = machineValvesOpen();
        machineStop();
        TEST_ASSERT_EQUAL_UINT32(0, host::duties[pumpPin(channel)]);
        TEST_ASSERT_EQUAL_HEX16(valves & ~machine_policy::valveBit(machine_policy::Valve::A),
                                machineValvesOpen());
        runAt(host::now + machine_policy::kCleanSettleMs);
        MachineCleanState value;
        machineReadCleanState(value);
        TEST_ASSERT_FALSE(machineIsCleaning());
        TEST_ASSERT_EQUAL_UINT8(CLEAN_OUTCOME_STOPPED, value.outcome);
        expectParked();
    }
}

void expectCleanFault() {
    MachineCleanState value;
    machineReadCleanState(value);
    TEST_ASSERT_FALSE(machineIsCleaning());
    TEST_ASSERT_EQUAL_UINT8(CLEAN_OUTCOME_FAULT, value.outcome);
    expectParked();
}

void test_clean_reed_failure_stops_motor_before_emergency_valve_park() {
    for (uint8_t channel = 0; channel < 2; ++channel) {
        beginCleanWaterFill(channel);
        host::bus.failRead(pcba::MCP_RESERVOIR_A, host::kGpioB);
        runAt(host::now + machine_policy::kCleanReedPeriodMs);
        expectCleanFault();
        TEST_ASSERT_EQUAL(pcba::Fault::BusReadFailed, pcba::expanders().lastFault());
        TEST_ASSERT_TRUE(pcba::expanders().begin());
    }
}

void test_clean_health_fault_stops_each_steps_motor_synchronously() {
    for (uint8_t channel = 0; channel < 2; ++channel) {
        for (uint8_t step = 0; step < 3; ++step) {
            if (step == 0) TEST_ASSERT_TRUE(machineCleanBegin(channel, 1, 1000));
            else beginCleanWaterFill(channel);
            if (step == 2) {
                host::bus.at(channel == 0 ? pcba::MCP_RESERVOIR_A : pcba::MCP_RESERVOIR_B,
                             host::kGpioB) &= static_cast<uint8_t>(~machine_policy::kReservoirReedFull);
                runAt(host::now + machine_policy::kCleanReedPeriodMs);
                runAt(host::now + machine_policy::kCleanSettleMs);
                expectCleanPump(channel, CLEAN_STEP_FLUSH, dispensePair(channel));
            }
            host::now += 100;
            host::bus.failRead(pcba::MCP_RESERVOIR_A, 0x00);
            MachineIoStatus status;
            TEST_ASSERT_FALSE(machineReadIoStatus(status));
            TEST_ASSERT_EQUAL_UINT32(0, host::duties[pumpPin(channel)]);
            TEST_ASSERT_EQUAL_HEX16(0, machineValvesOpen());
            TEST_ASSERT_FALSE(host::pumpClosedAgainstDrive);
            machineService();
            expectCleanFault();
            TEST_ASSERT_EQUAL(pcba::Fault::BusReadFailed, pcba::expanders().lastFault());
            TEST_ASSERT_TRUE(pcba::expanders().begin());
        }
    }
}

void test_clean_full_reservoir_skips_water_fill_without_opening_tap_or_starting_motor() {
    for (uint8_t channel = 0; channel < 2; ++channel) {
        TEST_ASSERT_TRUE(machineCleanBegin(channel, 1, 1000));
        runAt(host::now + 1000);
        host::events.clear();
        host::bus.at(channel == 0 ? pcba::MCP_RESERVOIR_A : pcba::MCP_RESERVOIR_B,
                     host::kGpioB) = 0xf7;
        runAt(host::now + machine_policy::kCleanSettleMs);
        TEST_ASSERT_EQUAL_HEX16(0, machineValvesOpen());
        TEST_ASSERT_EQUAL_UINT32(0, host::duties[pumpPin(channel)]);
        TEST_ASSERT_EQUAL_UINT32(host::events.size(), firstDuty(255));
        runAt(host::now + machine_policy::kCleanSettleMs);
        expectCleanPump(channel, CLEAN_STEP_FLUSH, dispensePair(channel));
        machineStop();
        runAt(host::now + machine_policy::kCleanSettleMs);
        expectParked();
    }
}

void test_clean_inlet_close_failure_reports_fault_instead_of_stopped() {
    for (uint8_t channel = 0; channel < 2; ++channel) {
        beginCleanWaterFill(channel);
        host::bus.failWrite(pcba::MCP_RESERVOIR_A, host::kOlatA, channel == 0 ? 0x24 : 0x10);
        machineStop();
        TEST_ASSERT_EQUAL_UINT32(0, host::duties[pumpPin(channel)]);
        runAt(host::now + machine_policy::kCleanSettleMs);
        expectCleanFault();
        TEST_ASSERT_EQUAL(pcba::Fault::BusWriteFailed, pcba::expanders().lastFault());
        TEST_ASSERT_TRUE(pcba::expanders().begin());
    }
}

void test_clean_gas_trip_cuts_tap_inlet_and_stops_motor() {
    beginCleanWaterFill(1);
    host::gasMv = 2000;
    runAt(host::now + 1);
    runAt(host::now + 500);
    TEST_ASSERT_TRUE(machineGasTripped());
    TEST_ASSERT_EQUAL_UINT32(0, host::duties[PIN_PUMP_B]);
    TEST_ASSERT_FALSE(machineValvesOpen() & machine_policy::valveBit(machine_policy::Valve::A));
    runAt(host::now + machine_policy::kCleanSettleMs);
    MachineCleanState value;
    machineReadCleanState(value);
    TEST_ASSERT_FALSE(machineIsCleaning());
    TEST_ASSERT_EQUAL_UINT8(CLEAN_OUTCOME_GAS, value.outcome);
    expectParked();
}

void test_ready_and_cancel_ready_drive_nothing() {
    const size_t count = host::events.size();
    TEST_ASSERT_TRUE(machinePrimeSessionActivate(1, kSession));
    TEST_ASSERT_TRUE(machinePrimeSessionQuery(kSession));
    runAt(host::now + 500);
    TEST_ASSERT_EQUAL_UINT8(PRIME_SESSION_READY, session().phase);
    expectParked();
    TEST_ASSERT_TRUE(machinePrimeSessionCancel(kSession));
    expectOutcome(PRIME_SESSION_OFF, PRIME_OUTCOME_CANCELED, 0);
    TEST_ASSERT_EQUAL_UINT32(count, host::events.size());
}

void test_both_channels_open_the_complete_pair_before_forward_drive() {
    for (uint8_t channel = 0; channel < 2; ++channel) {
        host::events.clear();
        TEST_ASSERT_TRUE(machinePrimeSessionActivate(channel, kSession + channel));
        TEST_ASSERT_TRUE(machinePrimeSessionHoldBegin(
            MACHINE_PRIME_ENCLOSURE, channel, kSession + channel, kHold));
        expectWet(channel);
        const size_t driven = firstDuty(255);
        TEST_ASSERT_TRUE(driven > 0 && driven < host::events.size());
        for (size_t i = driven + 1; i < host::events.size(); ++i)
            TEST_ASSERT_TRUE(host::events[i].kind != host::EventKind::Register);
        host::now += 100;
        TEST_ASSERT_TRUE(machinePrimeSessionHoldEnd(
            MACHINE_PRIME_ENCLOSURE, channel, kSession + channel, kHold));
        expectParked();
        expectOutcome(PRIME_SESSION_READY, PRIME_OUTCOME_STOPPED, 100);
        TEST_ASSERT_EQUAL_UINT8(PRIME_STOPPED, lastPrimeState);
        TEST_ASSERT_TRUE(lastEventSessionOwned);
        TEST_ASSERT_TRUE(machinePrimeSessionCancel(kSession + channel));
    }
}

void test_duplicate_start_does_not_restart_the_clock_or_actuators() {
    start();
    const uint32_t revision = session().revision;
    const size_t count = host::events.size();
    host::now += 500;
    TEST_ASSERT_TRUE(machinePrimeSessionHoldBegin(MACHINE_PRIME_ENCLOSURE, 0, kSession, kHold));
    TEST_ASSERT_EQUAL_UINT32(revision, session().revision);
    TEST_ASSERT_EQUAL_UINT32(count, host::events.size());
    TEST_ASSERT_EQUAL_UINT32(500, machinePumpElapsedMs());
    TEST_ASSERT_TRUE(machinePrimeSessionHoldEnd(MACHINE_PRIME_ENCLOSURE, 0, kSession, kHold));
    expectParked();
    const size_t stopped = host::events.size();
    TEST_ASSERT_FALSE(machinePrimeSessionHoldBegin(MACHINE_PRIME_ENCLOSURE, 0, kSession, kHold));
    TEST_ASSERT_FALSE(machinePrimeSessionHoldTick(MACHINE_PRIME_ENCLOSURE, 0, kSession, kHold));
    TEST_ASSERT_FALSE(machinePrimeSessionHoldEnd(MACHINE_PRIME_ENCLOSURE, 0, kSession, kHold));
    TEST_ASSERT_EQUAL_UINT32(stopped, host::events.size());
    TEST_ASSERT_TRUE(machinePrimeSessionHoldBegin(MACHINE_PRIME_ENCLOSURE, 0, kSession, kHold + 1));
    expectWet(0);
    TEST_ASSERT_EQUAL_UINT32(0, machinePumpElapsedMs());
}

void test_competing_display_and_stale_tokens_do_not_change_a_wet_hold() {
    start(1, MACHINE_PRIME_FAUCET);
    const size_t count = host::events.size();
    TEST_ASSERT_FALSE(machinePrimeSessionHoldBegin(MACHINE_PRIME_ENCLOSURE, 1, kSession, kHold + 1));
    TEST_ASSERT_FALSE(machinePrimeSessionHoldEnd(MACHINE_PRIME_ENCLOSURE, 1, kSession, kHold));
    TEST_ASSERT_FALSE(machinePrimeSessionHoldTick(MACHINE_PRIME_FAUCET, 0, kSession, kHold));
    TEST_ASSERT_FALSE(machinePrimeSessionCancel(kSession + 1));
    TEST_ASSERT_FALSE(machinePrimeSessionActivate(0, kSession + 1));
    TEST_ASSERT_EQUAL_UINT32(count, host::events.size());
    expectWet(1);
    TEST_ASSERT_TRUE(machinePrimeSessionHoldEnd(MACHINE_PRIME_FAUCET, 1, kSession, kHold));
    expectParked();
    TEST_ASSERT_FALSE(machinePrimeSessionHoldBegin(MACHINE_PRIME_ENCLOSURE, 1, kSession, kHold + 1));
    TEST_ASSERT_TRUE(machinePrimeSessionHoldBegin(MACHINE_PRIME_ENCLOSURE, 1, kSession, kHold + 2));
    expectWet(1);
}

void test_stop_before_start_cannot_open_a_delayed_wet_path() {
    TEST_ASSERT_TRUE(machinePrimeSessionActivate(0, kSession));
    const size_t count = host::events.size();
    TEST_ASSERT_TRUE(machinePrimeSessionHoldEnd(MACHINE_PRIME_FAUCET, 0, kSession, kHold));
    TEST_ASSERT_FALSE(machinePrimeSessionHoldBegin(MACHINE_PRIME_FAUCET, 0, kSession, kHold));
    TEST_ASSERT_EQUAL_UINT32(count, host::events.size());
    expectParked();
}

void test_cancel_and_general_stop_park_before_terminal_publication() {
    start(1, MACHINE_PRIME_FAUCET);
    host::now += 300;
    TEST_ASSERT_TRUE(machinePrimeSessionCancel(kSession));
    expectParked();
    expectOutcome(PRIME_SESSION_OFF, PRIME_OUTCOME_CANCELED, 300);
    TEST_ASSERT_EQUAL_UINT32(300, lastPrimeElapsed);
    TEST_ASSERT_FALSE(machinePrimeSessionActivate(1, kSession));
    TEST_ASSERT_TRUE(machinePrimeSessionActivate(0, kSession + 1));
    TEST_ASSERT_TRUE(machinePrimeSessionHoldBegin(MACHINE_PRIME_ENCLOSURE, 0, kSession + 1, kHold));
    host::now += 50;
    machineStop();
    expectParked();
    expectOutcome(PRIME_SESSION_READY, PRIME_OUTCOME_STOPPED, 50);
}

void test_tick_timeout_closes_pair_at_exact_grace_plus_one() {
    start();
    const uint32_t began = host::now;
    runAt(began + PRIME_TICK_GRACE_MS);
    expectWet(0);
    runAt(began + PRIME_TICK_GRACE_MS + 1);
    expectParked();
    expectOutcome(PRIME_SESSION_READY, PRIME_OUTCOME_TIMEOUT, PRIME_TICK_GRACE_MS + 1);
    TEST_ASSERT_EQUAL_UINT8(PRIME_TIMEOUT, lastPrimeState);
    TEST_ASSERT_FALSE(machinePrimeSessionHoldTick(MACHINE_PRIME_ENCLOSURE, 0, kSession, kHold));
    expectParked();
}

void test_regular_ticks_stop_and_lock_at_the_hard_ceiling() {
    start(1, MACHINE_PRIME_FAUCET);
    const uint32_t began = host::now;
    for (uint32_t elapsed = PRIME_TICK_MS; elapsed <= PRIME_MAX_MS; elapsed += PRIME_TICK_MS) {
        host::now = began + elapsed;
        TEST_ASSERT_TRUE(machinePrimeSessionQuery(kSession));
        TEST_ASSERT_TRUE(machinePrimeSessionHoldTick(MACHINE_PRIME_FAUCET, 1, kSession, kHold));
        machineService();
        if (elapsed < PRIME_MAX_MS) expectWet(1);
    }
    expectParked();
    expectOutcome(PRIME_SESSION_READY, PRIME_OUTCOME_LIMIT, PRIME_MAX_MS);
    TEST_ASSERT_EQUAL_UINT8(PRIME_LIMIT, lastPrimeState);
}

void test_lease_expiry_stops_a_faucet_hold_with_live_ticks() {
    start(0, MACHINE_PRIME_FAUCET);
    const uint32_t began = host::now;
    for (uint32_t elapsed = 500; elapsed <= 5000; elapsed += 500) {
        host::now = began + elapsed;
        TEST_ASSERT_TRUE(machinePrimeSessionHoldTick(MACHINE_PRIME_FAUCET, 0, kSession, kHold));
        machineService();
    }
    expectWet(0);
    runAt(began + 5001);
    expectParked();
    expectOutcome(PRIME_SESSION_OFF, PRIME_OUTCOME_LEASE_EXPIRED, 5001);
    TEST_ASSERT_EQUAL_UINT8(PRIME_TIMEOUT, lastPrimeState);
}

void test_disconnect_stops_only_the_owning_display_hold() {
    start(1, MACHINE_PRIME_FAUCET);
    machinePrimeSessionSourceDisconnected(MACHINE_PRIME_ENCLOSURE);
    expectWet(1);
    host::now += 10;
    machinePrimeSessionSourceDisconnected(MACHINE_PRIME_FAUCET);
    expectParked();
    expectOutcome(PRIME_SESSION_READY, PRIME_OUTCOME_TIMEOUT, 10);
}

void test_prime_deadline_and_valve_park_survive_clock_wrap() {
    host::now = UINT32_MAX - 1000;
    start();
    runAt(999);
    expectWet(0);
    runAt(1000);
    expectParked();
    expectOutcome(PRIME_SESSION_READY, PRIME_OUTCOME_TIMEOUT, 2001);
}

void test_legacy_prime_uses_same_wet_sequence_and_stop() {
    TEST_ASSERT_TRUE(machinePrimeBegin(1));
    TEST_ASSERT_EQUAL_HEX16(dispensePair(1), machineValvesOpen());
    TEST_ASSERT_EQUAL_UINT32(255, host::duties[PIN_PUMP_B]);
    TEST_ASSERT_FALSE(lastEventSessionOwned);
    host::now += 100;
    machinePrimeEnd();
    expectParked();
    TEST_ASSERT_EQUAL_UINT8(PRIME_STOPPED, lastPrimeState);
    TEST_ASSERT_EQUAL_UINT32(100, lastPrimeElapsed);
    TEST_ASSERT_FALSE(lastEventSessionOwned);
}

void test_busy_and_invalid_admission_preserve_the_active_operation() {
    TEST_ASSERT_FALSE(machinePrimeBegin(2));
    TEST_ASSERT_TRUE(machineFillBegin(0));
    const uint16_t fillValves = machineValvesOpen();
    const size_t count = host::events.size();
    TEST_ASSERT_TRUE(machinePrimeSessionActivate(1, kSession));
    TEST_ASSERT_FALSE(machinePrimeSessionHoldBegin(MACHINE_PRIME_FAUCET, 1, kSession, kHold));
    TEST_ASSERT_TRUE(machineIsFilling());
    TEST_ASSERT_EQUAL_HEX16(fillValves, machineValvesOpen());
    TEST_ASSERT_EQUAL_UINT32(255, host::duties[PIN_PUMP_A]);
    TEST_ASSERT_EQUAL_UINT32(0, host::duties[PIN_PUMP_B]);
    TEST_ASSERT_EQUAL_UINT32(count, host::events.size());
    expectOutcome(PRIME_SESSION_READY, PRIME_OUTCOME_REFUSED, 0);
}

void test_unverified_io_refuses_both_prime_entry_points() {
    host::bus.failRead(pcba::MCP_RESERVOIR_A, 0x00);
    MachineIoStatus status;
    TEST_ASSERT_FALSE(machineReadIoStatus(status));
    host::events.clear();
    TEST_ASSERT_FALSE(machinePrimeBegin(0));
    TEST_ASSERT_TRUE(machinePrimeSessionActivate(1, kSession));
    TEST_ASSERT_FALSE(machinePrimeSessionHoldBegin(MACHINE_PRIME_FAUCET, 1, kSession, kHold));
    TEST_ASSERT_EQUAL_UINT32(0, host::events.size());
    expectParked();
    expectOutcome(PRIME_SESSION_READY, PRIME_OUTCOME_REFUSED, 0);
}

void test_valve_open_write_failure_never_starts_pump_and_parks_partial_pair() {
    host::bus.failWrite(pcba::MCP_RESERVOIR_B, host::kOlatA, 0x40);
    TEST_ASSERT_TRUE(machinePrimeSessionActivate(1, kSession));
    TEST_ASSERT_FALSE(machinePrimeSessionHoldBegin(MACHINE_PRIME_FAUCET, 1, kSession, kHold));
    expectParked();
    TEST_ASSERT_EQUAL_UINT32(host::events.size(), firstDuty(255));
    TEST_ASSERT_FALSE(machineIoReady());
    expectOutcome(PRIME_SESSION_READY, PRIME_OUTCOME_REFUSED, 0);
}

void test_valve_open_readback_failure_never_starts_pump() {
    host::bus.failRead(pcba::MCP_RESERVOIR_B, host::kOlatA);
    TEST_ASSERT_FALSE(machinePrimeBegin(1));
    expectParked();
    TEST_ASSERT_EQUAL_UINT32(host::events.size(), firstDuty(255));
    TEST_ASSERT_FALSE(machineIoReady());
}

void test_pwm_attachment_failure_closes_the_opened_pair() {
    host::attachSucceeds = false;
    TEST_ASSERT_TRUE(machinePrimeSessionActivate(0, kSession));
    TEST_ASSERT_FALSE(machinePrimeSessionHoldBegin(MACHINE_PRIME_ENCLOSURE, 0, kSession, kHold));
    expectParked();
    expectOutcome(PRIME_SESSION_READY, PRIME_OUTCOME_REFUSED, 0);
}

void test_reed_fault_parks_motor_before_expander_fault_cleanup() {
    start(1, MACHINE_PRIME_FAUCET);
    host::bus.failRead(pcba::MCP_RESERVOIR_A, host::kGpioB);
    runAt(host::now + 250);
    expectParked();
    TEST_ASSERT_FALSE(machineIoReady());
    TEST_ASSERT_EQUAL(pcba::Fault::BusReadFailed, pcba::expanders().lastFault());
    TEST_ASSERT_EQUAL_UINT8(PRIME_REFUSED, lastPrimeState);
    expectOutcome(PRIME_SESSION_READY, PRIME_OUTCOME_REFUSED, 250);
    TEST_ASSERT_FALSE(machinePrimeSessionHoldBegin(MACHINE_PRIME_FAUCET, 1, kSession, kHold + 1));
}

void test_initial_reed_failure_never_opens_a_path_or_starts_a_motor() {
    host::bus.failRead(pcba::MCP_RESERVOIR_B, host::kGpioB);
    TEST_ASSERT_TRUE(machinePrimeSessionActivate(1, kSession));
    TEST_ASSERT_FALSE(machinePrimeSessionHoldBegin(MACHINE_PRIME_FAUCET, 1, kSession, kHold));
    expectParked();
    TEST_ASSERT_EQUAL_UINT32(host::events.size(), firstDuty(255));
    expectOutcome(PRIME_SESSION_READY, PRIME_OUTCOME_REFUSED, 0);
}

void test_verified_fault_park_is_terminal_even_if_configuration_remains_ready() {
    start();
    TEST_ASSERT_FALSE(pcba::expanders().apply(pcba::ExpanderOutputs(0x000f, false)));
    TEST_ASSERT_TRUE(machineIoReady());
    TEST_ASSERT_EQUAL_UINT32(0, host::duties[PIN_PUMP_A]);
    TEST_ASSERT_EQUAL(pcba::Fault::InvalidOutputPlan, pcba::expanders().lastFault());
    runAt(host::now + 100);
    expectParked();
    expectOutcome(PRIME_SESSION_READY, PRIME_OUTCOME_REFUSED, 0);
    TEST_ASSERT_TRUE(machinePrimeSessionHoldBegin(MACHINE_PRIME_ENCLOSURE, 0, kSession, kHold + 1));
    expectWet(0);
}

void test_wet_prime_updates_only_selected_reservoir_as_falling() {
    host::bus.at(pcba::MCP_RESERVOIR_A, host::kGpioB) = 0xf7;
    host::bus.at(pcba::MCP_RESERVOIR_B, host::kGpioB) = 0xf7;
    start(1);
    MachineLevels levels;
    machineLevels(levels);
    TEST_ASSERT_EQUAL_UINT8(4, levels.level[0]);
    TEST_ASSERT_EQUAL_UINT8(4, levels.level[1]);
    host::bus.at(pcba::MCP_RESERVOIR_A, host::kGpioB) = 0xff;
    host::bus.at(pcba::MCP_RESERVOIR_B, host::kGpioB) = 0xff;
    runAt(host::now + 250);
    machineLevels(levels);
    TEST_ASSERT_TRUE(levels.valid);
    TEST_ASSERT_EQUAL_UINT8(4, levels.level[0]);
    TEST_ASSERT_EQUAL_UINT8(3, levels.level[1]);
    machineStop();
    TEST_ASSERT_TRUE(machinePumpRun(0, 500));
    TEST_ASSERT_EQUAL(machine_policy::LevelMotion::Still, levelMotionFor(0));
    TEST_ASSERT_EQUAL(machine_policy::LevelMotion::Still, levelMotionFor(1));
}

void test_refill_and_automatic_pour_cannot_join_a_wet_prime() {
    start(1);
    machineSimReeds(true, false);
    machineFlowSimulate(8, 5000);
    const uint32_t began = host::now;
    for (uint32_t elapsed = 500; elapsed <= 2000; elapsed += 500) {
        host::now = began + elapsed;
        TEST_ASSERT_TRUE(machinePrimeSessionHoldTick(MACHINE_PRIME_ENCLOSURE, 1, kSession, kHold));
        machineService();
        expectWet(1);
        TEST_ASSERT_FALSE(machineIsPouring());
    }
    MachineThermal thermal;
    machineThermal(thermal);
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(machine_policy::RefillState::Queued),
                          thermal.refillState);
    TEST_ASSERT_FALSE(thermal.refillRelay);
    machineFlowSimulate(0, 0);
    machineStop();
    expectParked();
}

void test_active_refill_refuses_prime_without_changing_its_outputs() {
    machineSimReeds(true, false);
    machineService();
    runAt(host::now + machine_policy::kRefillDebounceMs);
    TEST_ASSERT_EQUAL(ST_REFILLING, machineState());
    TEST_ASSERT_FALSE(machinePrimeBegin(0));
    TEST_ASSERT_EQUAL_HEX16(machine_policy::valveBit(machine_policy::Valve::K), machineValvesOpen());
    MachineThermal thermal;
    machineThermal(thermal);
    TEST_ASSERT_TRUE(thermal.refillRelay);
    TEST_ASSERT_EQUAL_UINT32(0, host::duties[PIN_PUMP_A]);
    machineStop();
    expectParked();
}

void test_cold_fan_is_preserved_on_prime_open_and_normal_close() {
    machineSimThermal(6.0f, true, 5.0f, true);
    runAt(host::now + machine_policy::kMinOffMs);
    MachineThermal thermal;
    machineThermal(thermal);
    TEST_ASSERT_TRUE(thermal.compressorRelay);
    TEST_ASSERT_TRUE(pcba::expanders().currentOutputs().condenserFan);
    start();
    expectWet(0);
    TEST_ASSERT_TRUE(pcba::expanders().currentOutputs().condenserFan);
    machineStop();
    expectParked();
    TEST_ASSERT_TRUE(pcba::expanders().currentOutputs().condenserFan);
}

void test_cold_loop_write_failure_stops_prime_in_the_same_service_pass() {
    machineSimThermal(6.0f, true, 5.0f, true);
    runAt(host::now + machine_policy::kMinOffMs - 1000);
    start();
    host::bus.failWrite(pcba::MCP_RESERVOIR_B, host::kOlatA, 0x08);
    runAt(host::now + 1000);
    expectParked();
    TEST_ASSERT_FALSE(machineIoReady());
    expectOutcome(PRIME_SESSION_READY, PRIME_OUTCOME_REFUSED, 1000);
    TEST_ASSERT_EQUAL(pcba::Fault::BusWriteFailed, pcba::expanders().lastFault());
}

void test_console_health_fault_stops_motor_synchronously_then_publishes() {
    start();
    host::now += 100;
    host::bus.at(pcba::MCP_RESERVOIR_A, 0x0d) = 0;
    MachineIoStatus status;
    TEST_ASSERT_FALSE(machineReadIoStatus(status));
    TEST_ASSERT_EQUAL_UINT32(0, host::duties[PIN_PUMP_A]);
    TEST_ASSERT_EQUAL_HEX16(0, machineValvesOpen());
    TEST_ASSERT_FALSE(host::pumpClosedAgainstDrive);
    TEST_ASSERT_EQUAL_UINT8(PRIME_SESSION_RUNNING, session().phase);
    machineService();
    expectParked();
    expectOutcome(PRIME_SESSION_READY, PRIME_OUTCOME_REFUSED, 100);
    TEST_ASSERT_EQUAL(SND_FAULT, host::sounding);
}

void test_cancel_after_immediate_io_stop_retains_actual_run_time() {
    start(1, MACHINE_PRIME_FAUCET);
    host::now += 100;
    host::bus.failRead(pcba::MCP_RESERVOIR_B, 0x00);
    MachineIoStatus status;
    TEST_ASSERT_FALSE(machineReadIoStatus(status));
    host::now += 500;
    TEST_ASSERT_EQUAL_UINT32(100, machinePumpElapsedMs());
    TEST_ASSERT_EQUAL_UINT32(100, session().elapsedMs);
    TEST_ASSERT_TRUE(machinePrimeSessionCancel(kSession));
    expectParked();
    expectOutcome(PRIME_SESSION_OFF, PRIME_OUTCOME_CANCELED, 100);
    TEST_ASSERT_EQUAL_UINT32(100, lastPrimeElapsed);
    TEST_ASSERT_EQUAL_UINT8(PRIME_REFUSED, lastPrimeState);
}

void test_valve_close_failure_cannot_leave_motor_running_or_report_success() {
    start(1, MACHINE_PRIME_FAUCET);
    host::bus.failWrite(pcba::MCP_RESERVOIR_A, host::kOlatA, 0);
    host::now += 100;
    TEST_ASSERT_TRUE(machinePrimeSessionHoldEnd(MACHINE_PRIME_FAUCET, 1, kSession, kHold));
    expectParked();
    TEST_ASSERT_FALSE(machineIoReady());
    TEST_ASSERT_EQUAL_UINT8(PRIME_REFUSED, lastPrimeState);
    expectOutcome(PRIME_SESSION_READY, PRIME_OUTCOME_REFUSED, 100);
}

void test_gas_trip_stops_wet_hold_and_refuses_new_admission() {
    start();
    const uint32_t began = host::now;
    host::gasMv = 2000;
    runAt(began + 1);
    expectWet(0);
    runAt(began + 501);
    expectParked();
    TEST_ASSERT_TRUE(machineGasTripped());
    TEST_ASSERT_EQUAL(SND_ALARM, host::sounding);
    expectOutcome(PRIME_SESSION_READY, PRIME_OUTCOME_REFUSED, 501);
    host::events.clear();
    TEST_ASSERT_FALSE(machinePrimeBegin(1));
    TEST_ASSERT_FALSE(machinePrimeSessionHoldBegin(MACHINE_PRIME_ENCLOSURE, 0, kSession, kHold + 1));
    TEST_ASSERT_EQUAL_UINT32(0, host::events.size());
}

void test_console_motor_check_stays_bounded_without_valves_or_prime_fault_hook() {
    TEST_ASSERT_TRUE(machinePumpRun(1, 500));
    TEST_ASSERT_EQUAL_HEX16(0, machineValvesOpen());
    TEST_ASSERT_FALSE(machineDispenseWindowOpen());
    host::bus.failRead(pcba::MCP_RESERVOIR_A, 0x00);
    MachineIoStatus status;
    TEST_ASSERT_FALSE(machineReadIoStatus(status));
    TEST_ASSERT_EQUAL_UINT32(255, host::duties[PIN_PUMP_B]);
    runAt(host::now + 500);
    expectParked();
    TEST_ASSERT_EQUAL_UINT32(1, pumpDoneCount);
    TEST_ASSERT_EQUAL_UINT32(0, primeEventCount);
}

void test_selftest_motor_step_remains_an_individual_load() {
    TEST_ASSERT_TRUE(machineSelfTestBegin());
    uint32_t time = host::now;
    // Eleven valves, their gaps, then the fan and its gap, lead to pump A.
    for (uint8_t step = 0; step < machine_policy::kValveCount + 1; ++step) {
        time += step < machine_policy::kValveCount ? 250 : 1000;
        runAt(time);
        time += 250;
        runAt(time);
    }
    TEST_ASSERT_EQUAL(ST_SELFTEST, machineState());
    TEST_ASSERT_EQUAL_HEX16(0, machineValvesOpen());
    TEST_ASSERT_EQUAL_UINT32(255, host::duties[PIN_PUMP_A]);
    TEST_ASSERT_EQUAL_UINT32(0, host::duties[PIN_PUMP_B]);
    machineSelfTestStop();
    expectParked();
}

}  // namespace

std::vector<machine_log::Entry> notedOf(machine_log::Kind kind) {
    std::vector<machine_log::Entry> out;
    for (const machine_log::Entry &entry : host::noted)
        if (entry.kind == kind) out.push_back(entry);
    return out;
}

void test_a_pour_is_noted_when_its_path_closes() {
    const uint32_t flowMs = 2000;
    machineFlowSimulate(6, flowMs);
    const uint32_t began = host::now;
    bool poured = false;
    for (uint32_t t = machine_policy::kFlowSampleMs; t <= flowMs * 3; t += machine_policy::kFlowSampleMs) {
        runAt(began + t);
        if (machineIsPouring()) poured = true;
        else if (poured) break;
    }
    TEST_ASSERT_TRUE(poured);
    TEST_ASSERT_EQUAL(ST_IDLE, machineState());
    expectParked();

    const std::vector<machine_log::Entry> pours = notedOf(machine_log::Kind::Pour);
    TEST_ASSERT_EQUAL_UINT32(1, pours.size());
    TEST_ASSERT_EQUAL_UINT8(0, machine_log::detailLow(pours[0].detail));
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(machine_log::PourEnd::FlowStopped),
                            machine_log::detailHigh(pours[0].detail));
    TEST_ASSERT_TRUE(pours[0].a >= flowMs - machine_policy::kFlowSampleMs);
    TEST_ASSERT_TRUE(pours[0].a < flowMs * 2);
    // The bench's pretend reading turns no impeller, and the entry says so.
    TEST_ASSERT_EQUAL_UINT32(0, pours[0].b);
    TEST_ASSERT_TRUE(pours[0].d >= 1);
    TEST_ASSERT_EQUAL_INT16(20, pours[0].e);
}

void test_a_pour_stopped_on_request_is_noted_as_stopped() {
    machineFlowSimulate(6, 5000);
    runAt(host::now + machine_policy::kFlowSampleMs);
    runAt(host::now + machine_policy::kFlowSampleMs);
    TEST_ASSERT_TRUE(machineIsPouring());
    machineStop();
    expectParked();
    const std::vector<machine_log::Entry> pours = notedOf(machine_log::Kind::Pour);
    TEST_ASSERT_EQUAL_UINT32(1, pours.size());
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(machine_log::PourEnd::Stopped),
                            machine_log::detailHigh(pours[0].detail));
}

void test_a_refill_that_reaches_the_high_reed_is_noted_full() {
    machineSimReeds(true, false);
    machineService();
    runAt(host::now + machine_policy::kRefillDebounceMs);
    TEST_ASSERT_EQUAL(ST_REFILLING, machineState());
    const uint32_t drawMs = 5000;
    runAt(host::now + drawMs);
    TEST_ASSERT_EQUAL(ST_REFILLING, machineState());
    machineSimReeds(false, true);
    runAt(host::now + 250);
    TEST_ASSERT_EQUAL(ST_IDLE, machineState());
    expectParked();

    const std::vector<machine_log::Entry> refills = notedOf(machine_log::Kind::Refill);
    TEST_ASSERT_EQUAL_UINT32(1, refills.size());
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(machine_log::RefillEnd::Full), refills[0].detail);
    TEST_ASSERT_TRUE(refills[0].a >= drawMs);
    TEST_ASSERT_TRUE(refills[0].a <= drawMs + 250);
    TEST_ASSERT_NOT_EQUAL(SND_FAULT, host::sounding);
}

void test_a_refill_that_times_out_sounds_the_fault_and_is_noted_once() {
    machineSimReeds(true, false);
    machineService();
    runAt(host::now + machine_policy::kRefillDebounceMs);
    TEST_ASSERT_EQUAL(ST_REFILLING, machineState());
    TEST_ASSERT_NOT_EQUAL(SND_FAULT, host::sounding);

    const uint32_t began = host::now;
    for (uint32_t t = 1000; t < machine_policy::kRefillCeilingMs; t += 1000) runAt(began + t);
    TEST_ASSERT_EQUAL(ST_REFILLING, machineState());
    TEST_ASSERT_EQUAL_UINT32(0, notedOf(machine_log::Kind::Refill).size());
    runAt(began + machine_policy::kRefillCeilingMs);

    TEST_ASSERT_EQUAL(ST_IDLE, machineState());
    expectParked();
    MachineThermal thermal;
    machineThermal(thermal);
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(machine_policy::RefillState::Timeout),
                            thermal.refillState);
    TEST_ASSERT_FALSE(thermal.refillRelay);
    TEST_ASSERT_EQUAL(SND_FAULT, host::sounding);

    std::vector<machine_log::Entry> refills = notedOf(machine_log::Kind::Refill);
    TEST_ASSERT_EQUAL_UINT32(1, refills.size());
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(machine_log::RefillEnd::Timeout), refills[0].detail);
    TEST_ASSERT_EQUAL_UINT32(machine_policy::kRefillCeilingMs, refills[0].a);

    // The latch holds with the low reed still asking, and says nothing more.
    host::sounding = SND_NONE;
    runAt(host::now + machine_policy::kRefillCeilingMs);
    TEST_ASSERT_EQUAL(ST_IDLE, machineState());
    TEST_ASSERT_EQUAL_UINT32(1, notedOf(machine_log::Kind::Refill).size());
    TEST_ASSERT_EQUAL(SND_NONE, host::sounding);
}

void test_a_pour_that_takes_the_refill_down_notes_both() {
    machineSimReeds(true, false);
    machineService();
    runAt(host::now + machine_policy::kRefillDebounceMs);
    TEST_ASSERT_EQUAL(ST_REFILLING, machineState());
    machineFlowSimulate(6, 1000);
    runAt(host::now + machine_policy::kFlowSampleMs);
    runAt(host::now + machine_policy::kFlowSampleMs);
    TEST_ASSERT_TRUE(machineIsPouring());
    MachineThermal thermal;
    machineThermal(thermal);
    TEST_ASSERT_FALSE(thermal.refillRelay);

    const std::vector<machine_log::Entry> refills = notedOf(machine_log::Kind::Refill);
    TEST_ASSERT_EQUAL_UINT32(1, refills.size());
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(machine_log::RefillEnd::Pour), refills[0].detail);
    machineStop();
    machineFlowSimulate(0, 0);
    TEST_ASSERT_EQUAL_UINT32(1, notedOf(machine_log::Kind::Pour).size());
}

void test_a_compressor_run_is_noted_with_its_length_and_coldest_coil() {
    machineSimThermal(6.0f, true, 5.0f, true);
    runAt(host::now + machine_policy::kMinOffMs);
    MachineThermal thermal;
    machineThermal(thermal);
    TEST_ASSERT_TRUE(thermal.compressorRelay);
    TEST_ASSERT_EQUAL_UINT32(0, notedOf(machine_log::Kind::Compressor).size());

    const uint32_t on = host::now;
    machineSimThermal(3.0f, true, -6.5f, true);
    runAt(on + machine_policy::kMinOnMs / 2);
    machineSimThermal(1.5f, true, -4.0f, true);
    runAt(on + machine_policy::kMinOnMs - 1000);
    machineThermal(thermal);
    TEST_ASSERT_TRUE(thermal.compressorRelay);
    runAt(on + machine_policy::kMinOnMs);
    machineThermal(thermal);
    TEST_ASSERT_FALSE(thermal.compressorRelay);

    const std::vector<machine_log::Entry> runs = notedOf(machine_log::Kind::Compressor);
    TEST_ASSERT_EQUAL_UINT32(1, runs.size());
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(machine_log::ColdTo::Off), runs[0].detail);
    TEST_ASSERT_EQUAL_UINT32(machine_policy::kMinOnMs / 1000, runs[0].a);
    TEST_ASSERT_EQUAL_INT16(15, runs[0].d);
    TEST_ASSERT_EQUAL_INT16(-65, runs[0].e);
    // Good probes from the first reading on: the loop was never in trouble.
    TEST_ASSERT_EQUAL_UINT32(0, notedOf(machine_log::Kind::Cold).size());
}

void test_warm_restart_counts_down_then_names_only_the_first_cooling_run() {
    const uint32_t boot = host::now;
    MachineThermal thermal;
    runAt(boot + 1000);
    machineThermal(thermal);
    TEST_ASSERT_EQUAL_UINT16(0, thermal.startupCoolingS);

    machineSimThermal(8.0f, true, 5.0f, true);
    runAt(boot + 2250);
    machineThermal(thermal);
    TEST_ASSERT_TRUE(machineStartupCoolingHeld());
    TEST_ASSERT_EQUAL_UINT16((machine_policy::kMinOffMs - 2000) / 1000, thermal.startupCoolingS);
    runAt(boot + machine_policy::kMinOffMs - 1);
    machineThermal(thermal);
    TEST_ASSERT_EQUAL_UINT16(1, thermal.startupCoolingS);
    runAt(host::now + 1000);
    machineThermal(thermal);
    TEST_ASSERT_TRUE(thermal.compressorRelay);
    TEST_ASSERT_EQUAL_UINT16(STARTUP_COOLING_RUNNING, thermal.startupCoolingS);
    TEST_ASSERT_FALSE(machineStartupCoolingHeld());

    machineSimThermal(1.5f, true, -4.0f, true);
    runAt(host::now + machine_policy::kMinOnMs);
    machineThermal(thermal);
    TEST_ASSERT_EQUAL_UINT16(0, thermal.startupCoolingS);
    machineSimThermal(8.0f, true, 5.0f, true);
    runAt(host::now + machine_policy::kMinOffMs);
    machineThermal(thermal);
    TEST_ASSERT_TRUE(thermal.compressorRelay);
    TEST_ASSERT_EQUAL_UINT16(0, thermal.startupCoolingS);
}

void test_a_cold_boot_keeps_the_home_caption_clear_when_the_tank_later_warms() {
    MachineThermal thermal;
    machineSimThermal(2.0f, true, -4.0f, true);
    runAt(host::now + 1000);
    machineSimThermal(8.0f, true, 5.0f, true);
    runAt(host::now + 1000);
    machineThermal(thermal);
    TEST_ASSERT_GREATER_THAN_UINT32(0, thermal.holdRemainingMs);
    TEST_ASSERT_EQUAL_UINT16(0, thermal.startupCoolingS);
}

void test_probes_that_never_answer_are_noted_once_the_readings_are_overdue() {
    runAt(host::now + machine_policy::kReadingStaleMs - 1000);
    TEST_ASSERT_EQUAL_UINT32(0, notedOf(machine_log::Kind::Cold).size());
    runAt(host::now + 2000);
    std::vector<machine_log::Entry> cold = notedOf(machine_log::Kind::Cold);
    TEST_ASSERT_EQUAL_UINT32(1, cold.size());
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(machine_log::ColdTo::Fault), cold[0].detail);
    TEST_ASSERT_EQUAL_INT16(machine_log::kNoTemp, cold[0].d);
    runAt(host::now + kNoteGapMs * 2);
    TEST_ASSERT_EQUAL_UINT32(1, notedOf(machine_log::Kind::Cold).size());
}

void test_a_probe_that_chatters_cannot_fill_the_record() {
    machineSimThermal(1.0f, true, 0.0f, true);
    runAt(host::now + machine_policy::kReadingStaleMs + 1000);
    TEST_ASSERT_EQUAL_UINT32(0, notedOf(machine_log::Kind::Cold).size());

    // It stops answering: noted at once.
    machineSimThermal(0.0f, false, 0.0f, false);
    runAt(host::now + 1000);
    std::vector<machine_log::Entry> cold = notedOf(machine_log::Kind::Cold);
    TEST_ASSERT_EQUAL_UINT32(1, cold.size());
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(machine_log::ColdTo::Fault), cold[0].detail);
    TEST_ASSERT_EQUAL_UINT32(1, cold[0].a);

    // Then it comes and goes every second for a minute: nothing more yet.
    const uint32_t flaps = 60;
    for (uint32_t i = 0; i < flaps; i++) {
        const bool good = i % 2 == 0;
        machineSimThermal(1.0f, good, 0.0f, good);
        runAt(host::now + 1000);
    }
    TEST_ASSERT_EQUAL_UINT32(1, notedOf(machine_log::Kind::Cold).size());

    // When the gap has passed, one entry stands for all of it and names where it ended.
    machineSimThermal(1.0f, true, 0.0f, true);
    runAt(host::now + kNoteGapMs);
    cold = notedOf(machine_log::Kind::Cold);
    TEST_ASSERT_EQUAL_UINT32(2, cold.size());
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(machine_log::ColdTo::Off), cold[1].detail);
    TEST_ASSERT_TRUE(cold[1].a >= flaps);
    TEST_ASSERT_EQUAL_INT16(10, cold[1].d);
}

void test_the_gas_alarm_is_noted_when_it_trips() {
    host::gasMv = GAS_TRIP_MV + 500;
    machineService();
    runAt(host::now + GAS_SETTLE_MS);
    TEST_ASSERT_TRUE(machineGasTripped());
    std::vector<machine_log::Entry> gas = notedOf(machine_log::Kind::Gas);
    TEST_ASSERT_EQUAL_UINT32(1, gas.size());
    TEST_ASSERT_EQUAL_UINT8(1, gas[0].detail);

    // The clear inside the gap waits for it, and is not lost.
    host::gasMv = 0;
    machineService();
    runAt(host::now + GAS_SETTLE_MS);
    TEST_ASSERT_FALSE(machineGasTripped());
    TEST_ASSERT_EQUAL_UINT32(1, notedOf(machine_log::Kind::Gas).size());
    runAt(host::now + kNoteGapMs);
    gas = notedOf(machine_log::Kind::Gas);
    TEST_ASSERT_EQUAL_UINT32(2, gas.size());
    TEST_ASSERT_EQUAL_UINT8(0, gas[1].detail);
    TEST_ASSERT_EQUAL_UINT32(1, gas[1].a);
}

void test_a_fill_and_a_prime_are_noted_as_they_end() {
    start(1);
    runAt(host::now + 700);
    machineStop();
    expectParked();
    std::vector<machine_log::Entry> primes = notedOf(machine_log::Kind::Prime);
    TEST_ASSERT_EQUAL_UINT32(1, primes.size());
    TEST_ASSERT_EQUAL_UINT8(1, machine_log::detailLow(primes[0].detail));
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(machine_log::OpEnd::Stopped),
                            machine_log::detailHigh(primes[0].detail));
    TEST_ASSERT_EQUAL_UINT32(700, primes[0].a);

    TEST_ASSERT_TRUE(machineFillBegin(0, 3000));
    runAt(host::now + 3000);
    runAt(host::now + machine_policy::kFillParkDwellMs);
    TEST_ASSERT_EQUAL(ST_IDLE, machineState());
    const std::vector<machine_log::Entry> fills = notedOf(machine_log::Kind::Fill);
    TEST_ASSERT_EQUAL_UINT32(1, fills.size());
    TEST_ASSERT_EQUAL_UINT8(0, machine_log::detailLow(fills[0].detail));
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(machine_log::OpEnd::Done),
                            machine_log::detailHigh(fills[0].detail));
    TEST_ASSERT_EQUAL_UINT32(3000, fills[0].a);
}

void test_the_compressor_is_not_started_when_its_fan_cannot_be_turned() {
    machineSimThermal(6.0f, true, 5.0f, true);
    runAt(host::now + machine_policy::kMinOffMs - 1000);
    MachineThermal thermal;
    machineThermal(thermal);
    TEST_ASSERT_FALSE(thermal.compressorRelay);
    // The write that would turn the condenser fan fails as the loop calls for cooling.
    host::bus.failWrite(pcba::MCP_RESERVOIR_B, host::kOlatA, 0x08);
    runAt(host::now + 1000);
    machineThermal(thermal);
    TEST_ASSERT_FALSE(thermal.compressorRelay);
    TEST_ASSERT_EQUAL(INPUT, host::modes[PIN_RELAY_COMPRESSOR]);
    TEST_ASSERT_FALSE(machineIoReady());
    // However warm the tank, it stays off while the valve drivers are unverified.
    for (int second = 0; second < 5; second++) {
        runAt(host::now + 1000);
        machineThermal(thermal);
        TEST_ASSERT_FALSE(thermal.compressorRelay);
    }
    TEST_ASSERT_EQUAL_UINT32(0, notedOf(machine_log::Kind::Compressor).size());
}

void test_a_running_compressor_stops_when_the_valve_drivers_stop_answering() {
    machineSimThermal(6.0f, true, 5.0f, true);
    runAt(host::now + machine_policy::kMinOffMs);
    MachineThermal thermal;
    machineThermal(thermal);
    TEST_ASSERT_TRUE(thermal.compressorRelay);
    TEST_ASSERT_TRUE(pcba::expanders().currentOutputs().condenserFan);

    // One idle reed read fails: every output is parked, the fan with them.
    host::bus.failRead(pcba::MCP_RESERVOIR_A, host::kGpioB);
    runAt(host::now + 1000);
    TEST_ASSERT_FALSE(machineIoReady());
    runAt(host::now + 1000);
    machineThermal(thermal);
    TEST_ASSERT_FALSE(thermal.compressorRelay);
    TEST_ASSERT_EQUAL(INPUT, host::modes[PIN_RELAY_COMPRESSOR]);

    const std::vector<machine_log::Entry> runs = notedOf(machine_log::Kind::Compressor);
    TEST_ASSERT_EQUAL_UINT32(1, runs.size());
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(machine_log::ColdTo::Fault), runs[0].detail);
}

void test_a_bus_glitch_does_not_cost_the_machine_its_valves_until_a_power_cycle() {
    host::bus.failRead(pcba::MCP_RESERVOIR_A, host::kGpioB);
    runAt(host::now + 1000);
    TEST_ASSERT_FALSE(machineIoReady());
    std::vector<machine_log::Entry> io = notedOf(machine_log::Kind::Io);
    TEST_ASSERT_EQUAL_UINT32(1, io.size());
    TEST_ASSERT_NOT_EQUAL(0, io[0].detail);

    // Unverified, nothing opens: a pour gets water and no flavor.
    machineFlowSimulate(6, 400);
    runAt(host::now + machine_policy::kFlowSampleMs);
    runAt(host::now + machine_policy::kFlowSampleMs);
    TEST_ASSERT_FALSE(machineIsPouring());
    expectParked();
    machineFlowSimulate(0, 0);

    // Idle, the drivers are verified again the way a boot verifies them.
    runAt(host::now + kIoRetryMs);
    TEST_ASSERT_TRUE(machineIoReady());
    TEST_ASSERT_EQUAL_HEX16(0, machineValvesOpen());

    machineFlowSimulate(6, 400);
    runAt(host::now + machine_policy::kFlowSampleMs);
    runAt(host::now + machine_policy::kFlowSampleMs);
    TEST_ASSERT_TRUE(machineIsPouring());
    machineStop();
    machineFlowSimulate(0, 0);
    expectParked();

    // Their return is noted once the gap has passed, with how much changed.
    runAt(host::now + kNoteGapMs);
    io = notedOf(machine_log::Kind::Io);
    TEST_ASSERT_EQUAL_UINT32(2, io.size());
    TEST_ASSERT_EQUAL_UINT8(0, io[1].detail);
    TEST_ASSERT_EQUAL_UINT32(1, io[1].a);
}

void test_the_valve_drivers_are_not_reverified_under_a_running_operation() {
    start(0);
    host::now += 100;
    host::bus.failRead(pcba::MCP_RESERVOIR_A, 0x00);
    // The prime's own reed read is what meets the failure and ends it.
    host::bus.failRead(pcba::MCP_RESERVOIR_A, host::kGpioB);
    runAt(host::now + 1000);
    expectParked();
    TEST_ASSERT_FALSE(machineIoReady());
    runAt(host::now + kIoRetryMs);
    TEST_ASSERT_TRUE(machineIoReady());
    expectParked();
}

// Time passing a quarter second at a pass: long enough for an idle reed read to be taken,
// believed and acted on.
void runFor(uint32_t ms) {
    for (uint32_t t = 250; t <= ms; t += 250) runAt(host::now + 250);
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
    machineBegin();
}

bool refillRelayClosed() {
    MachineThermal thermal;
    machineThermal(thermal);
    return thermal.refillRelay;
}

uint8_t refillStateNow() {
    MachineThermal thermal;
    machineThermal(thermal);
    return thermal.refillState;
}

void test_a_refill_owed_when_the_power_went_is_resumed_by_the_boot_after() {
    carbonatorReeds(true, false);
    runFor(machine_policy::kRefillDebounceMs + 3000);
    TEST_ASSERT_EQUAL(ST_REFILLING, machineState());
    TEST_ASSERT_TRUE(host::refillOwedInFlash);
    // The step being pumped is in the flash before it has been pumped.
    TEST_ASSERT_EQUAL_UINT32(machine_policy::kRefillKeepStepMs, host::refillSpentInFlash);

    // The power goes with the water below the low reed's window: no reed is closed.
    carbonatorReeds(false, false);
    restart();
    TEST_ASSERT_EQUAL(ST_IDLE, machineState());
    runFor(3000);
    TEST_ASSERT_EQUAL(ST_REFILLING, machineState());
    TEST_ASSERT_TRUE(refillRelayClosed());
    // And the boot after takes that step as spent, and counts the next ahead of it.
    TEST_ASSERT_EQUAL_UINT32(2 * machine_policy::kRefillKeepStepMs, host::refillSpentInFlash);

    // The high reed pays it, and the flash is told.
    carbonatorReeds(false, true);
    runAt(host::now + 1000);
    TEST_ASSERT_EQUAL(ST_IDLE, machineState());
    TEST_ASSERT_FALSE(host::refillOwedInFlash);
    TEST_ASSERT_EQUAL_UINT32(0, host::refillSpentInFlash);
    expectParked();
}

void test_restarts_cannot_buy_the_pump_more_than_its_ceiling() {
    // An empty carbonator and no water arriving: both reeds stay open.
    machineRefillRequest();
    runFor(1000);
    TEST_ASSERT_EQUAL(ST_REFILLING, machineState());

    // The board restarts every twenty seconds, for whatever reason, for an hour.
    uint32_t pumpedMs = 0;
    uint32_t boots = 0;
    for (; boots < 180; boots++) {
        for (uint32_t t = 0; t < 20000; t += 250) {
            runAt(host::now + 250);
            if (refillRelayClosed()) pumpedMs += 250;
        }
        restart();
    }
    TEST_ASSERT_TRUE(pumpedMs <= machine_policy::kRefillCeilingMs);
    TEST_ASSERT_TRUE(pumpedMs >= machine_policy::kRefillCeilingMs / 2);

    // It has come up latched, with the flash saying why, and a further restart changes
    // nothing: the pump stays off.
    runFor(5000);
    TEST_ASSERT_EQUAL(ST_IDLE, machineState());
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(machine_policy::RefillState::Timeout), refillStateNow());
    TEST_ASSERT_TRUE(host::refillOwedInFlash);
    TEST_ASSERT_EQUAL_UINT32(machine_policy::kRefillCeilingMs, host::refillSpentInFlash);
    restart();
    for (uint32_t t = 0; t < 600000; t += 1000) {
        runAt(host::now + 1000);
        TEST_ASSERT_FALSE(refillRelayClosed());
    }
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(machine_policy::RefillState::Timeout), refillStateNow());

    // Someone told to look asks for the water again, and the pump has a whole ceiling.
    TEST_ASSERT_TRUE(machineRefillRetry());
    runFor(1000);
    TEST_ASSERT_EQUAL(ST_REFILLING, machineState());
    TEST_ASSERT_EQUAL_UINT32(machine_policy::kRefillKeepStepMs, host::refillSpentInFlash);
    const uint32_t retried = host::now;
    for (uint32_t t = 1000; t < machine_policy::kRefillCeilingMs - 2000; t += 1000) runAt(retried + t);
    TEST_ASSERT_EQUAL(ST_REFILLING, machineState());
    carbonatorReeds(false, true);
    runAt(host::now + 1000);
    TEST_ASSERT_EQUAL(ST_IDLE, machineState());
    TEST_ASSERT_FALSE(host::refillOwedInFlash);
    TEST_ASSERT_EQUAL_UINT32(0, host::refillSpentInFlash);
    expectParked();
}

void test_a_refill_latched_from_the_console_stands_as_a_timed_out_one_does() {
    runFor(5000);
    machineRefillLatch();
    runFor(1000);
    TEST_ASSERT_EQUAL(ST_IDLE, machineState());
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(machine_policy::RefillState::Timeout), refillStateNow());
    TEST_ASSERT_TRUE(host::refillOwedInFlash);
    TEST_ASSERT_EQUAL_UINT32(machine_policy::kRefillCeilingMs, host::refillSpentInFlash);
    restart();
    runFor(5000);
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(machine_policy::RefillState::Timeout), refillStateNow());
    TEST_ASSERT_FALSE(refillRelayClosed());
    TEST_ASSERT_TRUE(machineRefillRetry());
    TEST_ASSERT_FALSE(machineRefillRetry());
    runFor(1000);
    TEST_ASSERT_EQUAL(ST_REFILLING, machineState());
    machineRefillForget();
    TEST_ASSERT_FALSE(host::refillOwedInFlash);
    TEST_ASSERT_EQUAL_UINT32(0, host::refillSpentInFlash);
}

void test_a_bench_holds_a_notice_off_the_glasses_and_nothing_else() {
    runFor(5000);
    TEST_ASSERT_EQUAL_UINT8(NOTICE_NONE, machineNotice());
    machineRefillLatch();
    runFor(1000);
    TEST_ASSERT_EQUAL_UINT8(NOTICE_NO_WATER, machineNotice());

    // Held, the glasses are told nothing. The refill still stands latched and still owed.
    machineNoticeHold(static_cast<uint8_t>(1u << NOTICE_NO_WATER));
    TEST_ASSERT_EQUAL_UINT8(NOTICE_NONE, machineNotice());
    TEST_ASSERT_EQUAL_UINT8(NOTICE_NO_WATER, machineNoticeStanding());
    TEST_ASSERT_TRUE(machineRefillLatched());
    TEST_ASSERT_TRUE(host::refillOwedInFlash);
    runFor(60000);
    TEST_ASSERT_FALSE(refillRelayClosed());
    TEST_ASSERT_EQUAL_UINT8(NOTICE_NONE, machineNotice());

    // A hold that is not said again lapses with its lease, and the notice is back.
    runAt(host::now + kNoticeHoldLeaseMs - 62000);
    TEST_ASSERT_EQUAL_UINT8(NOTICE_NONE, machineNotice());
    runAt(host::now + 2000);
    TEST_ASSERT_EQUAL_UINT8(NOTICE_NO_WATER, machineNotice());
    TEST_ASSERT_EQUAL_UINT8(0, machineNoticeHeld());

    // Said again in time it goes on; released it ends at once; a hold on another notice
    // leaves this one showing; and a board that restarts starts with none.
    machineNoticeHold(static_cast<uint8_t>(1u << NOTICE_NO_WATER));
    runAt(host::now + kNoticeHoldLeaseMs - 1000);
    machineNoticeHold(static_cast<uint8_t>(1u << NOTICE_NO_WATER));
    runAt(host::now + kNoticeHoldLeaseMs - 1000);
    TEST_ASSERT_EQUAL_UINT8(NOTICE_NONE, machineNotice());
    machineNoticeHold(0);
    TEST_ASSERT_EQUAL_UINT8(NOTICE_NO_WATER, machineNotice());
    machineNoticeHold(static_cast<uint8_t>(1u << 5));
    TEST_ASSERT_EQUAL_UINT8(NOTICE_NO_WATER, machineNotice());
    machineNoticeHold(static_cast<uint8_t>(1u << NOTICE_NO_WATER));
    TEST_ASSERT_EQUAL_UINT8(NOTICE_NONE, machineNotice());
    restart();
    runFor(1000);
    TEST_ASSERT_EQUAL_UINT8(NOTICE_NO_WATER, machineNotice());
    machineRefillForget();
    TEST_ASSERT_EQUAL_UINT8(NOTICE_NONE, machineNotice());
}

void test_a_timed_out_refill_waits_to_be_told_to_try_again() {
    carbonatorReeds(true, false);
    runFor(machine_policy::kRefillDebounceMs + 3000);
    TEST_ASSERT_EQUAL(ST_REFILLING, machineState());
    const uint32_t began = host::now;
    for (uint32_t t = 1000; t <= machine_policy::kRefillCeilingMs + 1000; t += 1000) runAt(began + t);
    TEST_ASSERT_EQUAL(ST_IDLE, machineState());
    MachineThermal thermal;
    machineThermal(thermal);
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(machine_policy::RefillState::Timeout), thermal.refillState);
    TEST_ASSERT_TRUE(host::refillOwedInFlash);
    TEST_ASSERT_EQUAL_UINT32(machine_policy::kRefillCeilingMs, host::refillSpentInFlash);

    // Nothing the machine goes on doing starts the pump again.
    const uint32_t gaveUp = host::now;
    for (uint32_t t = 60000; t <= 3600000; t += 60000) {
        runAt(gaveUp + t);
        TEST_ASSERT_EQUAL(ST_IDLE, machineState());
    }
    machineThermal(thermal);
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(machine_policy::RefillState::Timeout), thermal.refillState);
    TEST_ASSERT_TRUE(host::refillOwedInFlash);

    // Nor does a restart: the boot after finds the ceiling spent.
    restart();
    runFor(10000);
    TEST_ASSERT_EQUAL(ST_IDLE, machineState());
    TEST_ASSERT_FALSE(refillRelayClosed());
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(machine_policy::RefillState::Timeout), refillStateNow());

    // Being asked to try again does.
    TEST_ASSERT_TRUE(machineRefillRetry());
    runFor(3000);
    TEST_ASSERT_EQUAL(ST_REFILLING, machineState());
    carbonatorReeds(false, true);
    runAt(host::now + 1000);
    TEST_ASSERT_EQUAL(ST_IDLE, machineState());
    TEST_ASSERT_FALSE(host::refillOwedInFlash);
    TEST_ASSERT_EQUAL_UINT32(0, host::refillSpentInFlash);
}

void test_a_refill_a_pretend_reading_asked_for_is_not_kept_and_ends_with_it() {
    machineSimReeds(true, false);
    machineService();
    runAt(host::now + machine_policy::kRefillDebounceMs);
    TEST_ASSERT_EQUAL(ST_REFILLING, machineState());
    TEST_ASSERT_FALSE(host::refillOwedInFlash);
    TEST_ASSERT_EQUAL_UINT32(0, host::refillOwedWrites);
    TEST_ASSERT_EQUAL_UINT32(0, host::refillSpentWrites);
    machineSimClear();
    TEST_ASSERT_EQUAL(ST_IDLE, machineState());
    runAt(host::now + 5000);
    TEST_ASSERT_EQUAL(ST_IDLE, machineState());
    expectParked();
}

void test_a_fill_asked_for_at_the_console_runs_to_the_high_reed_and_can_be_forgotten() {
    // An empty carbonator: no reed closed, and nothing to raise the ask.
    runFor(5000);
    TEST_ASSERT_EQUAL(ST_IDLE, machineState());
    machineRefillRequest();
    runFor(1000);
    TEST_ASSERT_EQUAL(ST_REFILLING, machineState());
    TEST_ASSERT_TRUE(host::refillOwedInFlash);
    carbonatorReeds(true, false);
    runAt(host::now + 5000);
    TEST_ASSERT_EQUAL(ST_REFILLING, machineState());
    carbonatorReeds(false, true);
    runAt(host::now + 1000);
    TEST_ASSERT_EQUAL(ST_IDLE, machineState());
    TEST_ASSERT_FALSE(host::refillOwedInFlash);

    // Asked for again and then forgotten: the pump stops and the flash holds nothing.
    carbonatorReeds(false, false);
    runFor(3000);
    machineRefillRequest();
    runFor(1000);
    TEST_ASSERT_EQUAL(ST_REFILLING, machineState());
    machineRefillForget();
    TEST_ASSERT_EQUAL(ST_IDLE, machineState());
    TEST_ASSERT_FALSE(host::refillOwedInFlash);
    runAt(host::now + 5000);
    TEST_ASSERT_EQUAL(ST_IDLE, machineState());
    expectParked();
}

void feedLiveLeakSamples(uint32_t refHz, uint32_t senseHz, uint8_t count) {
    host::leakSensorEnabled = true;
    host::leakRefHz = refHz;
    host::leakSenseHz = senseHz;
    for (uint8_t i = 0; i < count; ++i) {
        runAt(host::now + 500);
    }
}

void test_leak_immediately_cuts_and_inhibits_compressor_and_condenser_fan() {
    // Bring compressor and condenser fan ON via warm tank demand.
    machineSimThermal(8.0f, true, 5.0f, true);
    runAt(host::now + machine_policy::kMinOffMs);
    MachineThermal thermal;
    machineThermal(thermal);
    TEST_ASSERT_TRUE(thermal.compressorRelay);
    TEST_ASSERT_EQUAL(OUTPUT, host::modes[PIN_RELAY_COMPRESSOR]);
    TEST_ASSERT_TRUE(pcba::expanders().currentOutputs().condenserFan);

    // Three wet samples trip NOTICE_LEAK: compressor relay and condenser fan
    // must BOTH drop immediately on the tripping service pass.
    feedLiveLeakSamples(300000, 120000, machine_policy::kLeakConfirmSamples);
    TEST_ASSERT_TRUE(machineLeakTripped());
    TEST_ASSERT_EQUAL_UINT8(NOTICE_LEAK, machineNotice());
    machineThermal(thermal);
    TEST_ASSERT_FALSE(thermal.compressorRelay);
    TEST_ASSERT_EQUAL(INPUT, host::modes[PIN_RELAY_COMPRESSOR]);
    TEST_ASSERT_FALSE(pcba::expanders().currentOutputs().condenserFan);
    TEST_ASSERT_EQUAL_UINT16(0, thermal.startupCoolingS);

    // Staying warm past multiple minimum off-times keeps compressor and fan OFF.
    for (uint32_t s = 0; s < 240; ++s) {
        runAt(host::now + 1000);
        machineThermal(thermal);
        TEST_ASSERT_FALSE(thermal.compressorRelay);
        TEST_ASSERT_EQUAL(INPUT, host::modes[PIN_RELAY_COMPRESSOR]);
        TEST_ASSERT_FALSE(pcba::expanders().currentOutputs().condenserFan);
    }
    TEST_ASSERT_FALSE(machineSelfTestBegin());

    // Once dry and explicitly cleared, cooling resumes after kMinOffMs.
    feedLiveLeakSamples(300000, 200000, machine_policy::kLeakDryConfirmSamples);
    TEST_ASSERT_TRUE(machineLeakClear(false));
    TEST_ASSERT_FALSE(machineLeakTripped());
    runAt(host::now + 1000);
    runAt(host::now + machine_policy::kMinOffMs);
    machineThermal(thermal);
    TEST_ASSERT_TRUE(thermal.compressorRelay);
    TEST_ASSERT_TRUE(pcba::expanders().currentOutputs().condenserFan);
}

void test_leak_latch_persists_across_power_cycle_until_explicitly_cleared() {
    // Real hardware leak trip persists immediately (without machinePersistService
    // needing !soundBusy(), because SND_ALARM loops forever).
    feedLiveLeakSamples(300000, 120000, machine_policy::kLeakConfirmSamples);
    TEST_ASSERT_TRUE(machineLeakTripped());
    TEST_ASSERT_EQUAL(machine_policy::LeakState::Leak, host::leakLatchInFlash);
    TEST_ASSERT_EQUAL_UINT32(1, host::leakLatchWrites);

    // Escalation to DeepFlood updates NVS immediately.
    feedLiveLeakSamples(80000, 40000, machine_policy::kLeakConfirmSamples);
    TEST_ASSERT_EQUAL(machine_policy::LeakState::DeepFlood, host::leakLatchInFlash);

    // Simulated power cycle: RAM wiped, sensor unplugged/reading nothing yet.
    host::leakSensorEnabled = false;
    restart();

    // Immediately after boot, persisted DeepFlood latch is active and inhibits outputs.
    TEST_ASSERT_TRUE(machineLeakTripped());
    TEST_ASSERT_EQUAL_UINT8(NOTICE_LEAK, machineNotice());
    MachineProtection prot;
    machineProtection(prot);
    TEST_ASSERT_EQUAL_UINT8(LEAK_ST_DEEP_FLOOD, prot.leakState);
    TEST_ASSERT_TRUE(prot.leakLatched);
    TEST_ASSERT_FALSE(prot.leakLiveDry);

    machineSimThermal(10.0f, true, 6.0f, true);
    runAt(host::now + machine_policy::kMinOffMs + 5000);
    MachineThermal thermal;
    machineThermal(thermal);
    TEST_ASSERT_FALSE(thermal.compressorRelay);
    TEST_ASSERT_FALSE(pcba::expanders().currentOutputs().condenserFan);
    TEST_ASSERT_FALSE(machinePrimeBegin(0));
    TEST_ASSERT_FALSE(machineFillBegin(0));
    TEST_ASSERT_FALSE(machineCleanBegin(0));
    TEST_ASSERT_FALSE(machineTubeJogBegin(0));
    TEST_ASSERT_FALSE(machineLeakClear(false));  // not yet dry

    // Confirming dry still holds latch until explicit clear, which erases NVS.
    feedLiveLeakSamples(300000, 200000, machine_policy::kLeakDryConfirmSamples);
    TEST_ASSERT_TRUE(machineLeakTripped());
    TEST_ASSERT_TRUE(machineLeakClear(false));
    TEST_ASSERT_FALSE(machineLeakTripped());
    TEST_ASSERT_EQUAL(machine_policy::LeakState::Unknown, host::leakLatchInFlash);

    // Next reboot comes up cleanly unlatched.
    host::leakSensorEnabled = false;
    restart();
    TEST_ASSERT_FALSE(machineLeakTripped());
    TEST_ASSERT_EQUAL_UINT8(NOTICE_NONE, machineNotice());

    // Bench-simulated leak does NOT persist to NVS across reboot.
    const uint32_t writesBeforeSim = host::leakLatchWrites;
    machineSimLeakFreq(300000, 120000);
    TEST_ASSERT_TRUE(machineLeakTripped());
    TEST_ASSERT_EQUAL_UINT32(writesBeforeSim, host::leakLatchWrites);
    TEST_ASSERT_EQUAL(machine_policy::LeakState::Unknown, host::leakLatchInFlash);
    restart();
    TEST_ASSERT_FALSE(machineLeakTripped());
}

void test_48h_recirc_jog_valve_map_jitter_rotation_and_leak_inhibit() {
    using machine_policy::Valve;
    using machine_policy::valveBit;
    const uint16_t kRecircA = valveBit(Valve::E) | valveBit(Valve::F);
    const uint16_t kRecircB = valveBit(Valve::H) | valveBit(Valve::I);

    // Reset Channel B activity later so Channel A hits 48 h first.
    runAt(host::now + 10000);
    TEST_ASSERT_TRUE(machinePumpRun(1, 100));
    runAt(host::now + 100);
    expectParked();

    // Advance Channel A to exact 48 h idle (10 s before Channel B).
    const uint32_t expectedPulses[4] = {55, 75, 95, 55};
    for (uint8_t cycle = 0; cycle < 4; ++cycle) {
        const uint32_t wantMs = expectedPulses[cycle];
        runAt(host::now + machine_policy::kTubeCareIdlePeriodMs - 10100UL);
        // Channel A opens V-E + V-F first with pump OFF for valve lead time.
        TEST_ASSERT_EQUAL(ST_RECIRC, machineState());
        TEST_ASSERT_EQUAL_HEX16(kRecircA, machineValvesOpen());
        TEST_ASSERT_EQUAL_UINT32(0, host::duties[PIN_PUMP_A]);
        TEST_ASSERT_EQUAL_UINT32(0, host::duties[PIN_PUMP_B]);

        runAt(host::now + machine_policy::kTubeCareValveLeadMs - 1);
        TEST_ASSERT_EQUAL_UINT32(0, host::duties[PIN_PUMP_A]);
        runAt(host::now + 1);
        TEST_ASSERT_EQUAL_HEX16(kRecircA, machineValvesOpen());
        TEST_ASSERT_EQUAL_UINT32(255, host::duties[PIN_PUMP_A]);

        runAt(host::now + wantMs - 1);
        TEST_ASSERT_EQUAL_UINT32(255, host::duties[PIN_PUMP_A]);
        runAt(host::now + 1);
        // Pump stops BEFORE valves close (valve settle dwell).
        TEST_ASSERT_EQUAL_UINT32(0, host::duties[PIN_PUMP_A]);
        TEST_ASSERT_EQUAL_HEX16(kRecircA, machineValvesOpen());
        runAt(host::now + machine_policy::kTubeCareValveSettleMs - 1);
        TEST_ASSERT_EQUAL_HEX16(kRecircA, machineValvesOpen());
        runAt(host::now + 1);
        TEST_ASSERT_EQUAL(ST_IDLE, machineState());
        expectParked();

        // Keep Channel B from hitting 48 h during Channel A's 4-cycle check,
        // except let Channel B run once via manual console jog below.
        TEST_ASSERT_TRUE(machinePumpRun(1, 100));
        runAt(host::now + 100);
        // Keep A's next cycle exact: bump by 10,000 ms so -10100 lands cleanly.
        runAt(host::now + 10000);
    }

    MachineTubeCare tc;
    machineTubeCare(tc);
    TEST_ASSERT_EQUAL_UINT32(4, tc.channel[0].jogCount);
    TEST_ASSERT_EQUAL_UINT32(75, tc.channel[0].nextPulseMs);

    // Manual bench jog on Channel B uses V-H + V-I and rotates 55 -> 75 ms.
    TEST_ASSERT_TRUE(machineTubeJogBegin(1));
    TEST_ASSERT_EQUAL(ST_RECIRC, machineState());
    TEST_ASSERT_EQUAL_HEX16(kRecircB, machineValvesOpen());
    TEST_ASSERT_EQUAL_UINT32(0, host::duties[PIN_PUMP_B]);
    runAt(host::now + machine_policy::kTubeCareValveLeadMs);
    TEST_ASSERT_EQUAL_UINT32(255, host::duties[PIN_PUMP_B]);
    runAt(host::now + 55);
    TEST_ASSERT_EQUAL_UINT32(0, host::duties[PIN_PUMP_B]);
    TEST_ASSERT_EQUAL_HEX16(kRecircB, machineValvesOpen());
    runAt(host::now + machine_policy::kTubeCareValveSettleMs);
    TEST_ASSERT_EQUAL(ST_IDLE, machineState());
    expectParked();
    machineTubeCare(tc);
    TEST_ASSERT_EQUAL_UINT32(1, tc.channel[1].jogCount);
    TEST_ASSERT_EQUAL_UINT32(75, tc.channel[1].nextPulseMs);

    // Persisting and rebooting preserves jog rotation index.
    machinePersistService(true);
    restart();
    machineTubeCare(tc);
    TEST_ASSERT_EQUAL_UINT32(75, tc.channel[0].nextPulseMs);
    TEST_ASSERT_EQUAL_UINT32(75, tc.channel[1].nextPulseMs);

    // Leak inhibit: 48 h idle under NOTICE_LEAK must NOT start a jog.
    feedLiveLeakSamples(300000, 120000, machine_policy::kLeakConfirmSamples);
    TEST_ASSERT_TRUE(machineLeakTripped());
    runAt(host::now + machine_policy::kTubeCareIdlePeriodMs);
    TEST_ASSERT_EQUAL(ST_IDLE, machineState());
    expectParked();
    TEST_ASSERT_FALSE(machineTubeJogBegin(0));
    TEST_ASSERT_FALSE(machineTubeJogBegin(1));
}

void setReservoirReeds(uint8_t channel, uint8_t closedMask) {
    const uint8_t addr = channel == 0 ? pcba::MCP_RESERVOIR_A : pcba::MCP_RESERVOIR_B;
    uint8_t &reg = host::bus.at(addr, host::kGpioB);
    reg = static_cast<uint8_t>((reg & 0xF0u) | ((~closedMask) & 0x0Fu));
}

void drivePrimeSpan(uint8_t channel, uint8_t fromMask, uint8_t toMask, uint32_t pumpOnMs) {
    setReservoirReeds(channel, fromMask);
    TEST_ASSERT_TRUE(machinePrimeBegin(channel));
    // Leave anchor reed midway so leading-edge transition is clean.
    uint32_t elapsed = 0;
    const uint32_t step = 250;
    while (elapsed < pumpOnMs) {
        const uint32_t dt = (pumpOnMs - elapsed) < step ? (pumpOnMs - elapsed) : step;
        elapsed += dt;
        if (elapsed >= pumpOnMs) setReservoirReeds(channel, toMask);
        else if (elapsed >= 500) setReservoirReeds(channel, 0x00);
        host::now += dt;
        machinePrimeTick(channel);
        machineService();
    }
    machinePrimeEnd();
    expectParked();
}

void test_reed_to_reed_drift_detects_over_25_pct_slowdown_persists_and_resets() {
    // Baseline 3 healthy falling spans (~10,000 ms each) on Channel A.
    drivePrimeSpan(0, 0x08, 0x04, 10000);
    drivePrimeSpan(0, 0x04, 0x02, 10000);
    drivePrimeSpan(0, 0x02, 0x01, 10000);

    MachineTubeCare tc;
    machineTubeCare(tc);
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(machine_policy::TubeWearStatus::Healthy),
                            tc.channel[0].wearStatus);
    TEST_ASSERT_FALSE(tc.channel[0].wearWarning);
    TEST_ASSERT_EQUAL_UINT32(10000, tc.channel[0].baselineMs);
    TEST_ASSERT_EQUAL_UINT16(3, tc.channel[0].sampleCount);
    TEST_ASSERT_EQUAL_UINT8(NOTICE_NONE, machineNotice());

    // Two consecutive >25% slower spans (13,000 ms = 1.30x) flag non-blocking wear warning.
    drivePrimeSpan(0, 0x08, 0x04, 13000);
    TEST_ASSERT_FALSE(machineTubeWearWarning(0));
    drivePrimeSpan(0, 0x04, 0x02, 13000);
    TEST_ASSERT_TRUE(machineTubeWearWarning(0));
    TEST_ASSERT_FALSE(machineTubeWearWarning(1));
    // Non-blocking: does NOT raise a blocking NOTICE_* or block pouring/priming.
    TEST_ASSERT_EQUAL_UINT8(NOTICE_NONE, machineNotice());

    // Persist to NVS and survive reboot.
    machinePersistService(true);
    restart();
    TEST_ASSERT_TRUE(machineTubeWearWarning(0));
    machineTubeCare(tc);
    TEST_ASSERT_EQUAL_UINT32(10000, tc.channel[0].baselineMs);

    // Tube replacement reset clears baseline and warning and persists on idle flush.
    machineTubeWearReset(0);
    TEST_ASSERT_FALSE(machineTubeWearWarning(0));
    machineTubeCare(tc);
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(machine_policy::TubeWearStatus::Calibrating),
                            tc.channel[0].wearStatus);
    TEST_ASSERT_EQUAL_UINT32(0, tc.channel[0].baselineMs);
    machinePersistService(true);
    restart();
    TEST_ASSERT_FALSE(machineTubeWearWarning(0));
    machineTubeCare(tc);
    TEST_ASSERT_EQUAL_UINT32(0, tc.channel[0].baselineMs);
}

void test_reed_to_reed_drift_tracks_exact_pump_on_ms_across_pulsed_pours_and_clean_fill() {
    // Channel B: pour two separate glasses with a 10-minute idle gap between them;
    // only actual pump-on burst time should count toward the R4->R3 span.
    host::flavor = 1;
    host::ratio  = 20;
    setReservoirReeds(1, 0x08);  // R4 closed
    runAt(host::now + 1000);     // refresh reed cache

    uint32_t expectedPumpOnMs = 0;
    auto runPourGlass = [&](uint32_t flowMs, bool leaveR4Halfway, bool hitR3AtEnd) {
        machineFlowSimulate(6, flowMs);
        const uint32_t began = host::now;
        bool wasPouring = false;
        for (uint32_t t = 50; t <= flowMs + 3000; t += 50) {
            const bool pumpWasOn = host::duties[PIN_PUMP_B] > 0;
            if (leaveR4Halfway && t == 1000) setReservoirReeds(1, 0x00);
            if (hitR3AtEnd && t == flowMs) setReservoirReeds(1, 0x04);
            runAt(began + t);
            if (pumpWasOn) expectedPumpOnMs += 50;
            if (machineIsPouring()) wasPouring = true;
            else if (wasPouring) break;
        }
        TEST_ASSERT_TRUE(wasPouring);
        TEST_ASSERT_EQUAL(ST_IDLE, machineState());
    };

    // Glass 1 leaves R4; then 10 minutes pass idle (must NOT inflate span).
    runPourGlass(5000, true, false);
    runAt(host::now + 600000);  // 10 minutes idle
    // Glass 2 reaches R3.
    runPourGlass(5000, false, true);

    MachineTubeCare tc;
    machineTubeCare(tc);
    TEST_ASSERT_EQUAL_UINT16(1, tc.channel[1].sampleCount);
    // Span must reflect ~4 s of pump-on bursts, nowhere near the 600+ s wall time.
    TEST_ASSERT_TRUE(tc.channel[1].lastSpanMs >= 2000 && tc.channel[1].lastSpanMs <= 6000);
    TEST_ASSERT_TRUE(tc.channel[1].lastSpanMs + 400 >= expectedPumpOnMs &&
                     expectedPumpOnMs + 400 >= tc.channel[1].lastSpanMs);

    // CleanWaterFill rising spans (R1->R2->R3->R4) on Channel B also feed the watch.
    setReservoirReeds(1, 0x01);  // R1 empty closed
    TEST_ASSERT_TRUE(machineCleanBegin(1, 1, 20000));
    runAt(host::now + 20000);    // funnel step
    runAt(host::now + machine_policy::kCleanSettleMs);
    // Now in CleanWaterFill (Rising), anchored at R1.
    for (uint32_t t = 250; t <= 12000; t += 250) {
        if (t == 500)  setReservoirReeds(1, 0x00);
        if (t == 4000) setReservoirReeds(1, 0x02);  // R2 at 4 s
        if (t == 4500) setReservoirReeds(1, 0x00);
        if (t == 8000) setReservoirReeds(1, 0x04);  // R3 at +4 s
        if (t == 8500) setReservoirReeds(1, 0x00);
        if (t == 12000) setReservoirReeds(1, 0x08); // R4 at +4 s (ends fill)
        runAt(host::now + 250);
    }
    machineStop();
    runAt(host::now + machine_policy::kCleanSettleMs);
    expectParked();

    machineTubeCare(tc);
    TEST_ASSERT_EQUAL_UINT16(4, tc.channel[1].sampleCount);
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(machine_policy::TubeWearStatus::Healthy),
                            tc.channel[1].wearStatus);
    TEST_ASSERT_EQUAL_UINT32(4000, tc.channel[1].lastSpanMs);
}

void test_leak_during_recirc_and_selftest_fan_cuts_outputs_safely() {
    // Leak tripping while recirc pump is actively running stops pump before closing valves.
    TEST_ASSERT_TRUE(machineTubeJogBegin(0));
    runAt(host::now + machine_policy::kTubeCareValveLeadMs);
    TEST_ASSERT_EQUAL(ST_RECIRC, machineState());
    TEST_ASSERT_EQUAL_UINT32(255, host::duties[PIN_PUMP_A]);
    host::leakSensorEnabled = true;
    host::leakRefHz = 300000;
    host::leakSenseHz = 120000;
    // Feed 2 wet samples first, then trip on 3rd while recirc is pumping.
    // Re-trigger recirc if 1500 ms exceeded pulse; test directly with manual jog after 2 wet samples.
    machineStop();
    runAt(host::now + machine_policy::kTubeCareValveSettleMs);
    expectParked();
    feedLiveLeakSamples(300000, 120000, 2);
    TEST_ASSERT_FALSE(machineLeakTripped());
    TEST_ASSERT_TRUE(machineTubeJogBegin(0));
    runAt(host::now + machine_policy::kTubeCareValveLeadMs);
    TEST_ASSERT_EQUAL_UINT32(255, host::duties[PIN_PUMP_A]);
    // 3rd wet sample arrives mid-pump (500 ms since 2nd sample -> advance just past lead).
    runAt(host::now + 500 - machine_policy::kTubeCareValveLeadMs);
    TEST_ASSERT_TRUE(machineLeakTripped());
    TEST_ASSERT_EQUAL(ST_IDLE, machineState());
    expectParked();
    TEST_ASSERT_FALSE(pcba::expanders().currentOutputs().condenserFan);

    // Force-clear, walk self-test to condenser fan step, and trip leak mid-fan step.
    TEST_ASSERT_TRUE(machineLeakClear(true));
    host::leakSensorEnabled = false;
    TEST_ASSERT_TRUE(machineSelfTestBegin());
    for (uint8_t step = 0; step < machine_policy::kValveCount; ++step) {
        runAt(host::now + 250);
        runAt(host::now + 250);
    }
    TEST_ASSERT_EQUAL(ST_SELFTEST, machineState());
    TEST_ASSERT_TRUE(pcba::expanders().currentOutputs().condenserFan);
    machineSimLeakFreq(300000, 120000);
    TEST_ASSERT_TRUE(machineLeakTripped());
    TEST_ASSERT_EQUAL(ST_IDLE, machineState());
    TEST_ASSERT_FALSE(pcba::expanders().currentOutputs().condenserFan);
    expectParked();
}

void setUp() {
    static uint32_t bootMs = 1000;
    host::now = bootMs;
    bootMs += 1000000;
    host::gasMv = 0;
    host::attachSucceeds = true;
    host::pumpClosedAgainstDrive = false;
    host::refillOwedInFlash = false;
    host::refillFilledInFlash = false;
    host::sweepMovingInFlash = false;
    host::refillSpentInFlash = 0;
    host::refillOwedWrites = 0;
    host::refillSpentWrites = 0;
    host::leakLatchInFlash = machine_policy::LeakState::Unknown;
    host::leakLatchWrites = 0;
    host::leakSensorEnabled = false;
    host::leakRefHz = 0;
    host::leakSenseHz = 0;
    host::tubeCareInFlash = machine_policy::TubeCareSnapshot();
    host::tubeCareWrites = 0;
    host::clockS = 0;
    host::flashForgets = false;
    host::sounding = SND_NONE;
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
    machineOnPrimeState = onPrime;
    machineOnPumpDone = onPumpDone;
    machineBegin();
    TEST_ASSERT_TRUE(machineIoReady());
    host::events.clear();
    lastPrimeState = 0xff;
    lastPrimeElapsed = 0;
    lastEventSessionOwned = false;
    primeEventCount = pumpDoneCount = 0;
    host::noted.clear();
}

void tearDown() { TEST_ASSERT_FALSE(host::pumpClosedAgainstDrive); }

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_ready_and_cancel_ready_drive_nothing);
    RUN_TEST(test_both_channels_open_the_complete_pair_before_forward_drive);
    RUN_TEST(test_duplicate_start_does_not_restart_the_clock_or_actuators);
    RUN_TEST(test_competing_display_and_stale_tokens_do_not_change_a_wet_hold);
    RUN_TEST(test_stop_before_start_cannot_open_a_delayed_wet_path);
    RUN_TEST(test_cancel_and_general_stop_park_before_terminal_publication);
    RUN_TEST(test_tick_timeout_closes_pair_at_exact_grace_plus_one);
    RUN_TEST(test_regular_ticks_stop_and_lock_at_the_hard_ceiling);
    RUN_TEST(test_lease_expiry_stops_a_faucet_hold_with_live_ticks);
    RUN_TEST(test_disconnect_stops_only_the_owning_display_hold);
    RUN_TEST(test_prime_deadline_and_valve_park_survive_clock_wrap);
    RUN_TEST(test_legacy_prime_uses_same_wet_sequence_and_stop);
    RUN_TEST(test_busy_and_invalid_admission_preserve_the_active_operation);
    RUN_TEST(test_unverified_io_refuses_both_prime_entry_points);
    RUN_TEST(test_valve_open_write_failure_never_starts_pump_and_parks_partial_pair);
    RUN_TEST(test_valve_open_readback_failure_never_starts_pump);
    RUN_TEST(test_pwm_attachment_failure_closes_the_opened_pair);
    RUN_TEST(test_reed_fault_parks_motor_before_expander_fault_cleanup);
    RUN_TEST(test_initial_reed_failure_never_opens_a_path_or_starts_a_motor);
    RUN_TEST(test_verified_fault_park_is_terminal_even_if_configuration_remains_ready);
    RUN_TEST(test_wet_prime_updates_only_selected_reservoir_as_falling);
    RUN_TEST(test_a_pour_is_noted_when_its_path_closes);
    RUN_TEST(test_a_pour_stopped_on_request_is_noted_as_stopped);
    RUN_TEST(test_a_refill_that_reaches_the_high_reed_is_noted_full);
    RUN_TEST(test_a_refill_that_times_out_sounds_the_fault_and_is_noted_once);
    RUN_TEST(test_a_pour_that_takes_the_refill_down_notes_both);
    RUN_TEST(test_a_compressor_run_is_noted_with_its_length_and_coldest_coil);
    RUN_TEST(test_warm_restart_counts_down_then_names_only_the_first_cooling_run);
    RUN_TEST(test_a_cold_boot_keeps_the_home_caption_clear_when_the_tank_later_warms);
    RUN_TEST(test_probes_that_never_answer_are_noted_once_the_readings_are_overdue);
    RUN_TEST(test_a_probe_that_chatters_cannot_fill_the_record);
    RUN_TEST(test_the_gas_alarm_is_noted_when_it_trips);
    RUN_TEST(test_a_fill_and_a_prime_are_noted_as_they_end);
    RUN_TEST(test_the_compressor_is_not_started_when_its_fan_cannot_be_turned);
    RUN_TEST(test_a_running_compressor_stops_when_the_valve_drivers_stop_answering);
    RUN_TEST(test_a_bus_glitch_does_not_cost_the_machine_its_valves_until_a_power_cycle);
    RUN_TEST(test_the_valve_drivers_are_not_reverified_under_a_running_operation);
    RUN_TEST(test_a_refill_owed_when_the_power_went_is_resumed_by_the_boot_after);
    RUN_TEST(test_restarts_cannot_buy_the_pump_more_than_its_ceiling);
    RUN_TEST(test_a_refill_latched_from_the_console_stands_as_a_timed_out_one_does);
    RUN_TEST(test_a_bench_holds_a_notice_off_the_glasses_and_nothing_else);
    RUN_TEST(test_a_timed_out_refill_waits_to_be_told_to_try_again);
    RUN_TEST(test_a_refill_a_pretend_reading_asked_for_is_not_kept_and_ends_with_it);
    RUN_TEST(test_a_fill_asked_for_at_the_console_runs_to_the_high_reed_and_can_be_forgotten);
    RUN_TEST(test_refill_and_automatic_pour_cannot_join_a_wet_prime);
    RUN_TEST(test_active_refill_refuses_prime_without_changing_its_outputs);
    RUN_TEST(test_cold_fan_is_preserved_on_prime_open_and_normal_close);
    RUN_TEST(test_cold_loop_write_failure_stops_prime_in_the_same_service_pass);
    RUN_TEST(test_console_health_fault_stops_motor_synchronously_then_publishes);
    RUN_TEST(test_cancel_after_immediate_io_stop_retains_actual_run_time);
    RUN_TEST(test_valve_close_failure_cannot_leave_motor_running_or_report_success);
    RUN_TEST(test_gas_trip_stops_wet_hold_and_refuses_new_admission);
    RUN_TEST(test_console_motor_check_stays_bounded_without_valves_or_prime_fault_hook);
    RUN_TEST(test_selftest_motor_step_remains_an_individual_load);
    RUN_TEST(test_clean_water_fill_pumps_both_channels_until_full_then_flushes);
    RUN_TEST(test_clean_water_fill_timeout_aborts_cycle_and_never_advances_rounds);
    RUN_TEST(test_clean_stop_stops_water_fill_motor_before_closing_its_valves);
    RUN_TEST(test_clean_reed_failure_stops_motor_before_emergency_valve_park);
    RUN_TEST(test_clean_health_fault_stops_each_steps_motor_synchronously);
    RUN_TEST(test_clean_full_reservoir_skips_water_fill_without_opening_tap_or_starting_motor);
    RUN_TEST(test_clean_inlet_close_failure_reports_fault_instead_of_stopped);
    RUN_TEST(test_clean_gas_trip_cuts_tap_inlet_and_stops_motor);
    RUN_TEST(test_leak_immediately_cuts_and_inhibits_compressor_and_condenser_fan);
    RUN_TEST(test_leak_latch_persists_across_power_cycle_until_explicitly_cleared);
    RUN_TEST(test_48h_recirc_jog_valve_map_jitter_rotation_and_leak_inhibit);
    RUN_TEST(test_reed_to_reed_drift_detects_over_25_pct_slowdown_persists_and_resets);
    RUN_TEST(test_reed_to_reed_drift_tracks_exact_pump_on_ms_across_pulsed_pours_and_clean_fill);
    RUN_TEST(test_leak_during_recirc_and_selftest_fan_cuts_outputs_safely);
    return UNITY_END();
}
