#include <unity.h>

#include "machine_policy.h"
#include "leak_policy.h"
#include "tube_care_policy.h"
#include "proto_msg.h"
#include "j9_query_policy.h"
#include "ratio_session_policy.h"

using namespace machine_policy;

namespace {

constexpr ValveMask bit(Valve valve) {
    return valveBit(valve);
}

void expectPlan(Operation operation,
                ValveMask valves,
                uint8_t pumps,
                bool refill,
                bool dispense) {
    const ActuatorPlan plan = canonicalPlan(operation);
    TEST_ASSERT_EQUAL_UINT16(valves, plan.valves);
    TEST_ASSERT_EQUAL_UINT8(pumps, plan.flavor_pumps);
    TEST_ASSERT_EQUAL(refill, plan.refill_pump);
    TEST_ASSERT_EQUAL(dispense, plan.dispense_window);
    TEST_ASSERT_TRUE(isPlanSafe(plan, SafetyContext{false}));
}

void test_logical_valve_inventory_is_eleven_bits() {
    TEST_ASSERT_EQUAL_UINT8(11, kValveCount);
    TEST_ASSERT_EQUAL_HEX16(0x07ff, kAllValves);
    TEST_ASSERT_EQUAL_HEX16(0x0001, bit(Valve::A));
    TEST_ASSERT_EQUAL_HEX16(0x0400, bit(Valve::K));
}

void test_canonical_flavor_topology_plans_match_documented_states() {
    expectPlan(Operation::Parked, 0, kPumpNone, false, false);
    expectPlan(Operation::DispenseA, bit(Valve::E) | bit(Valve::G), kPumpA, false, true);
    expectPlan(Operation::DispenseB, bit(Valve::H) | bit(Valve::J), kPumpB, false, true);
    expectPlan(Operation::FunnelFillA,
               bit(Valve::B) | bit(Valve::C) | bit(Valve::F), kPumpA, false, false);
    expectPlan(Operation::FunnelFillB,
               bit(Valve::B) | bit(Valve::D) | bit(Valve::I), kPumpB, false, false);
    expectPlan(Operation::CleanWaterFillA,
               bit(Valve::A) | bit(Valve::C) | bit(Valve::F), kPumpA, false, false);
    expectPlan(Operation::CleanWaterFillB,
               bit(Valve::A) | bit(Valve::D) | bit(Valve::I), kPumpB, false, false);
    expectPlan(Operation::CleanFlushA,
               bit(Valve::E) | bit(Valve::G), kPumpA, false, false);
    expectPlan(Operation::CleanFlushB,
               bit(Valve::H) | bit(Valve::J), kPumpB, false, false);
    expectPlan(Operation::AirPurgeInA,
               bit(Valve::B) | bit(Valve::C) | bit(Valve::F), kPumpA, false, false);
    expectPlan(Operation::AirPurgeInB,
               bit(Valve::B) | bit(Valve::D) | bit(Valve::I), kPumpB, false, false);
    expectPlan(Operation::AirPurgeOutA,
               bit(Valve::E) | bit(Valve::G), kPumpA, false, false);
    expectPlan(Operation::AirPurgeOutB,
               bit(Valve::H) | bit(Valve::J), kPumpB, false, false);
    expectPlan(Operation::AirPurgeThroughA,
               bit(Valve::B) | bit(Valve::C) | bit(Valve::G), kPumpA, false, false);
    expectPlan(Operation::AirPurgeThroughB,
               bit(Valve::B) | bit(Valve::D) | bit(Valve::J), kPumpB, false, false);
    expectPlan(Operation::RecircA,
               bit(Valve::E) | bit(Valve::F), kPumpA, false, false);
    expectPlan(Operation::RecircB,
               bit(Valve::H) | bit(Valve::I), kPumpB, false, false);
    TEST_ASSERT_EQUAL(Operation::RecircA, recircOperation(0));
    TEST_ASSERT_EQUAL(Operation::RecircB, recircOperation(1));
}

void test_carbonator_refill_uses_only_v_k_and_the_refill_pump() {
    expectPlan(Operation::CarbonatorRefill, bit(Valve::K), kPumpNone, true, false);
}

void test_plan_validation_rejects_more_than_three_open_valves() {
    ActuatorPlan plan = canonicalPlan(Operation::Parked);
    plan.valves = bit(Valve::A) | bit(Valve::B) | bit(Valve::C) | bit(Valve::D);
    TEST_ASSERT_BITS_HIGH(kTooManyValves, validatePlan(plan, SafetyContext{false}));
}

void test_plan_validation_rejects_nonexistent_valves() {
    ActuatorPlan plan = canonicalPlan(Operation::Parked);
    plan.valves = static_cast<ValveMask>(kAllValves | 0x0800);
    TEST_ASSERT_BITS_HIGH(kUnknownValve, validatePlan(plan, SafetyContext{false}));
}

void test_refill_is_forbidden_during_an_existing_dispense_window() {
    const ActuatorPlan refill = canonicalPlan(Operation::CarbonatorRefill);
    TEST_ASSERT_BITS_HIGH(kRefillDuringDispense,
                          validatePlan(refill, SafetyContext{true}));
    TEST_ASSERT_TRUE(isPlanSafe(refill, SafetyContext{false}));
}

void test_one_plan_cannot_request_refill_and_open_a_dispense_window() {
    ActuatorPlan impossible = canonicalPlan(Operation::DispenseA);
    impossible.refill_pump = true;
    TEST_ASSERT_BITS_HIGH(kRefillDuringDispense,
                          validatePlan(impossible, SafetyContext{false}));
}

void test_transition_closes_outgoing_valves_before_opening_incoming_valves() {
    const ValveMask current = canonicalPlan(Operation::DispenseA).valves;
    const ValveMask target = canonicalPlan(Operation::FunnelFillA).valves;
    const ValveTransition transition = planValveTransition(current, target);

    TEST_ASSERT_EQUAL_UINT8(kSafetyOk, transition.target_violations);
    TEST_ASSERT_EQUAL_UINT8(2, transition.stage_count);
    TEST_ASSERT_EQUAL_HEX16(0, transition.stages[0]);
    TEST_ASSERT_EQUAL_HEX16(target, transition.stages[1]);
}

void test_transition_retains_only_shared_valves_during_break_stage() {
    const ValveMask current = canonicalPlan(Operation::DispenseA).valves;
    const ValveMask target = canonicalPlan(Operation::AirPurgeThroughA).valves;
    const ValveTransition transition = planValveTransition(current, target);

    TEST_ASSERT_EQUAL_UINT8(2, transition.stage_count);
    TEST_ASSERT_EQUAL_HEX16(bit(Valve::G), transition.stages[0]);
    TEST_ASSERT_EQUAL_HEX16(target, transition.stages[1]);
}

void test_transition_does_not_add_redundant_break_stage() {
    const ValveMask target = canonicalPlan(Operation::DispenseA).valves;

    ValveTransition transition = planValveTransition(0, target);
    TEST_ASSERT_EQUAL_UINT8(1, transition.stage_count);
    TEST_ASSERT_EQUAL_HEX16(target, transition.stages[0]);

    transition = planValveTransition(target, 0);
    TEST_ASSERT_EQUAL_UINT8(1, transition.stage_count);
    TEST_ASSERT_EQUAL_HEX16(0, transition.stages[0]);

    transition = planValveTransition(target, target);
    TEST_ASSERT_EQUAL_UINT8(0, transition.stage_count);
}

void test_transition_with_unsafe_target_fails_closed() {
    const ValveMask unsafe = bit(Valve::A) | bit(Valve::B) | bit(Valve::C) | bit(Valve::D);
    const ValveTransition transition = planValveTransition(bit(Valve::E), unsafe);

    TEST_ASSERT_BITS_HIGH(kTooManyValves, transition.target_violations);
    TEST_ASSERT_EQUAL_UINT8(1, transition.stage_count);
    TEST_ASSERT_EQUAL_HEX16(0, transition.stages[0]);
}

void test_every_valve_mask_transition_is_safe_and_off_before_on() {
    for (ValveMask current = 0; current <= kAllValves; ++current) {
        for (ValveMask target = 0; target <= kAllValves; ++target) {
            const ValveTransition transition = planValveTransition(current, target);
            const bool target_safe = countOpenValves(target) <= kMaxOpenValves;

            if (!target_safe) {
                TEST_ASSERT_BITS_HIGH(kTooManyValves, transition.target_violations);
                TEST_ASSERT_EQUAL_UINT8(1, transition.stage_count);
                TEST_ASSERT_EQUAL_HEX16(0, transition.stages[0]);
                continue;
            }

            TEST_ASSERT_EQUAL_UINT8(kSafetyOk, transition.target_violations);
            if (current == target) {
                TEST_ASSERT_EQUAL_UINT8(0, transition.stage_count);
                continue;
            }

            TEST_ASSERT_GREATER_THAN_UINT8(0, transition.stage_count);
            TEST_ASSERT_LESS_OR_EQUAL_UINT8(2, transition.stage_count);
            TEST_ASSERT_EQUAL_HEX16(target, transition.stages[transition.stage_count - 1]);
            for (uint8_t stage = 0; stage < transition.stage_count; ++stage) {
                TEST_ASSERT_EQUAL_HEX16(
                    0, static_cast<ValveMask>(transition.stages[stage] & ~kAllValves));
                TEST_ASSERT_LESS_OR_EQUAL_UINT8(
                    kMaxOpenValves, countOpenValves(transition.stages[stage]));
            }

            const ValveMask closing = static_cast<ValveMask>(current & ~target);
            const ValveMask opening = static_cast<ValveMask>(target & ~current);
            if (closing != 0 && opening != 0) {
                TEST_ASSERT_EQUAL_UINT8(2, transition.stage_count);
                TEST_ASSERT_EQUAL_HEX16(
                    static_cast<ValveMask>(current & target), transition.stages[0]);
                TEST_ASSERT_EQUAL_HEX16(
                    0, static_cast<ValveMask>(transition.stages[0] & opening));
            }
        }
    }
}

void test_prime_wire_timing_contract_is_500_2000_60000_ms() {
    TEST_ASSERT_EQUAL_UINT32(500, kPrimeTickPeriodMs);
    TEST_ASSERT_EQUAL_UINT32(2000, kPrimeTickGraceMs);
    TEST_ASSERT_EQUAL_UINT32(60000, kPumpRunCeilingMs);
    TEST_ASSERT_EQUAL_UINT32(PRIME_TICK_MS, kPrimeTickPeriodMs);
    TEST_ASSERT_EQUAL_UINT32(PRIME_TICK_GRACE_MS, kPrimeTickGraceMs);
    TEST_ASSERT_EQUAL_UINT32(PRIME_MAX_MS, kPumpRunCeilingMs);
}

void test_prime_tick_is_not_stale_at_exact_grace_boundary() {
    PumpTimer timer;
    timer.beginPrime(1000);
    TEST_ASSERT_EQUAL(PumpStopReason::None, timer.service(3000));
    TEST_ASSERT_TRUE(timer.active());
    TEST_ASSERT_EQUAL(PumpStopReason::TickTimeout, timer.service(3001));
    TEST_ASSERT_FALSE(timer.active());
}

void test_regular_prime_ticks_keep_run_alive_until_hard_ceiling() {
    PumpTimer timer;
    timer.beginPrime(1000);
    for (uint32_t elapsed = kPrimeTickPeriodMs;
         elapsed < kPumpRunCeilingMs;
         elapsed += kPrimeTickPeriodMs) {
        timer.primeTick(1000 + elapsed);
        TEST_ASSERT_EQUAL(PumpStopReason::None, timer.service(1000 + elapsed));
    }
    timer.primeTick(1000 + kPumpRunCeilingMs);
    TEST_ASSERT_EQUAL(PumpStopReason::Ceiling,
                      timer.service(1000 + kPumpRunCeilingMs));
    TEST_ASSERT_FALSE(timer.active());
}

void test_tick_timeout_wins_when_timeout_and_ceiling_are_both_due() {
    PumpTimer timer;
    timer.beginPrime(42);
    TEST_ASSERT_EQUAL(PumpStopReason::TickTimeout,
                      timer.service(42 + kPumpRunCeilingMs));
}

void test_expired_prime_cannot_be_revived_by_a_buffered_late_tick() {
    PumpTimer timer;
    timer.beginPrime(100);

    TEST_ASSERT_EQUAL(PumpStopReason::TickTimeout,
                      timer.service(101 + kPrimeTickGraceMs));
    TEST_ASSERT_FALSE(timer.active());
    timer.primeTick(101 + kPrimeTickGraceMs);
    TEST_ASSERT_FALSE(timer.active());
    TEST_ASSERT_EQUAL(PumpStopReason::None,
                      timer.service(102 + kPrimeTickGraceMs));
}

void test_bounded_run_clamps_and_completes_at_its_elapsed_duration() {
    PumpTimer timer;
    TEST_ASSERT_EQUAL_UINT32(kPumpRunCeilingMs,
                             timer.beginBounded(900, kPumpRunCeilingMs + 1));
    TEST_ASSERT_EQUAL(PumpStopReason::None,
                      timer.service(900 + kPumpRunCeilingMs - 1));
    TEST_ASSERT_TRUE(timer.active());
    TEST_ASSERT_EQUAL(PumpStopReason::BoundedComplete,
                      timer.service(900 + kPumpRunCeilingMs));
    TEST_ASSERT_FALSE(timer.active());
}

void test_zero_duration_bounded_run_completes_on_first_service() {
    PumpTimer timer;
    TEST_ASSERT_EQUAL_UINT32(0, timer.beginBounded(123, 0));
    TEST_ASSERT_EQUAL(PumpStopReason::BoundedComplete, timer.service(123));
}

void test_prime_timeout_is_rollover_safe() {
    PumpTimer timer;
    const uint32_t start = UINT32_MAX - 999;
    timer.beginPrime(start);
    timer.primeTick(start + 500u);

    TEST_ASSERT_EQUAL(PumpStopReason::None,
                      timer.service(start + 500u + kPrimeTickGraceMs));
    TEST_ASSERT_EQUAL(PumpStopReason::TickTimeout,
                      timer.service(start + 500u + kPrimeTickGraceMs + 1u));
}

void test_bounded_completion_is_rollover_safe() {
    PumpTimer timer;
    const uint32_t start = UINT32_MAX - 9;
    timer.beginBounded(start, 20);

    TEST_ASSERT_EQUAL_UINT32(19, timer.elapsedMs(start + 19u));
    TEST_ASSERT_EQUAL(PumpStopReason::None, timer.service(start + 19u));
    TEST_ASSERT_EQUAL(PumpStopReason::BoundedComplete, timer.service(start + 20u));
}

void test_prime_session_activation_is_authoritative_and_idempotent() {
    PrimeSession session;
    TEST_ASSERT_EQUAL(PrimeSessionPhase::Off, session.snapshot().phase);

    TEST_ASSERT_TRUE(session.activate(1, 0x12345678u, 100));
    const PrimeSessionSnapshot &ready = session.snapshot();
    TEST_ASSERT_EQUAL(PrimeSessionPhase::Ready, ready.phase);
    TEST_ASSERT_EQUAL_UINT8(1, ready.channel);
    TEST_ASSERT_EQUAL(PrimeSessionOwner::None, ready.owner);
    TEST_ASSERT_EQUAL(PrimeSessionOutcome::None, ready.outcome);
    TEST_ASSERT_EQUAL_UINT32(0x12345678u, ready.session_token);
    TEST_ASSERT_EQUAL_UINT32(1, ready.revision);

    TEST_ASSERT_TRUE(session.activate(1, 0x12345678u, 200));
    TEST_ASSERT_EQUAL_UINT32(1, session.snapshot().revision);
    TEST_ASSERT_FALSE(session.activate(0, 0x87654321u, 200));
    TEST_ASSERT_FALSE(session.activate(2, 0x87654321u, 200));
    TEST_ASSERT_FALSE(session.activate(0, 0, 200));

    // A valid different token rejected while READY is not poisoned; after the
    // current visit explicitly closes, its retry may become the next session.
    TEST_ASSERT_TRUE(session.cancel(
        0x12345678u, PrimeSessionOutcome::Canceled, 0));
    TEST_ASSERT_TRUE(session.activate(0, 0x87654321u, 300));
}

void test_cancelled_activation_token_cannot_resurrect_session() {
    PrimeSession session;
    TEST_ASSERT_TRUE(session.activate(0, 0x11111111u, 100));
    TEST_ASSERT_TRUE(session.cancel(
        0x11111111u, PrimeSessionOutcome::Stopped, 0));
    TEST_ASSERT_EQUAL(PrimeSessionPhase::Off, session.snapshot().phase);
    TEST_ASSERT_EQUAL_UINT32(0x11111111u, session.snapshot().session_token);
    TEST_ASSERT_FALSE(session.activate(0, 0x11111111u, 200));
    TEST_ASSERT_EQUAL(PrimeSessionPhase::Off, session.snapshot().phase);

    TEST_ASSERT_TRUE(session.activate(0, 0x22222222u, 300));
    TEST_ASSERT_EQUAL(PrimeSessionPhase::Ready, session.snapshot().phase);
    TEST_ASSERT_TRUE(session.cancel(
        0x22222222u, PrimeSessionOutcome::Canceled, 0));

    // History spans later visits, so a delayed retry of the first accepted SET
    // still cannot reopen after a newer session has also closed.
    TEST_ASSERT_FALSE(session.activate(0, 0x11111111u, 400));
    TEST_ASSERT_EQUAL(PrimeSessionPhase::Off, session.snapshot().phase);
}

void test_cancel_tombstones_an_activation_that_has_not_arrived() {
    PrimeSession nonActivator;
    TEST_ASSERT_FALSE(nonActivator.cancel(
        0x20111111u, PrimeSessionOutcome::Canceled, 0));
    TEST_ASSERT_TRUE(nonActivator.activate(0, 0x20111111u, 50));

    PrimeSession session;
    constexpr uint32_t pendingToken = 0x21111111u;

    TEST_ASSERT_TRUE(session.cancel(
        pendingToken, PrimeSessionOutcome::Canceled, 0, true));
    TEST_ASSERT_EQUAL(PrimeSessionPhase::Off, session.snapshot().phase);
    TEST_ASSERT_EQUAL(PrimeSessionOutcome::Canceled, session.snapshot().outcome);
    TEST_ASSERT_EQUAL_UINT32(pendingToken, session.snapshot().session_token);
    const uint32_t tombstoneRevision = session.snapshot().revision;

    // An exact retry is idempotent, and the delayed ACTIVATE is permanently
    // rejected even though CANCEL reached the main board first.
    TEST_ASSERT_TRUE(session.cancel(
        pendingToken, PrimeSessionOutcome::Canceled, 0, true));
    TEST_ASSERT_EQUAL_UINT32(tombstoneRevision, session.snapshot().revision);
    TEST_ASSERT_FALSE(session.activate(0, pendingToken, 200));

    constexpr uint32_t newerToken = 0x22222222u;
    TEST_ASSERT_TRUE(session.activate(1, newerToken, 300));
    TEST_ASSERT_TRUE(session.cancel(
        newerToken, PrimeSessionOutcome::Canceled, 0));
    const uint32_t newerRevision = session.snapshot().revision;

    // A very late cancel for an older remembered visit cannot replace the
    // authoritative token retained by the newer completed visit.
    TEST_ASSERT_FALSE(session.cancel(
        pendingToken, PrimeSessionOutcome::Canceled, 0, true));
    TEST_ASSERT_EQUAL_UINT32(newerToken, session.snapshot().session_token);
    TEST_ASSERT_EQUAL_UINT32(newerRevision, session.snapshot().revision);
}

void test_session_replay_window_covers_every_delayed_j9_activation() {
    PrimeSession session;
    constexpr uint32_t oldToken = 0x31000000u;
    TEST_ASSERT_TRUE(session.activate(0, oldToken, 100));
    TEST_ASSERT_TRUE(session.cancel(oldToken, PrimeSessionOutcome::Canceled, 0));

    // More complete visits than J9 can retain concurrently must not evict a
    // token that could still be delayed in its fixed application queue.
    for (uint32_t i = 0; i < kPrimeEnclosureDelayedTokenMax; ++i) {
        const uint32_t token = 0x32000000u + i;
        TEST_ASSERT_TRUE(session.activate(i & 1u, token, 200 + i));
        TEST_ASSERT_TRUE(session.cancel(token, PrimeSessionOutcome::Canceled, 0));
    }

    TEST_ASSERT_FALSE(session.activate(0, oldToken, 500));
    TEST_ASSERT_EQUAL(PrimeSessionPhase::Off, session.snapshot().phase);
}

void test_only_matching_query_renews_current_session_lease() {
    PrimeSession session;
    session.activate(0, 0xA0u, 100);
    TEST_ASSERT_FALSE(session.query(0, 200));
    TEST_ASSERT_FALSE(session.query(0xB0u, 300));
    TEST_ASSERT_TRUE(session.query(0xA0u, 400));
    TEST_ASSERT_FALSE(session.leaseExpired(400 + kPrimeSessionLeaseGraceMs));
    TEST_ASSERT_TRUE(session.leaseExpired(401 + kPrimeSessionLeaseGraceMs));
}

struct PrimeQueryEndpoint {
    PrimeSession session;
    uint32_t now = 100;
    uint32_t sentRevision = 0;
    uint32_t frames = 0;
    uint32_t renewCalls = 0;
    bool stateSent = false;
    uint8_t lastReply = 0;
    PrimeSessionPhase lastPhase = PrimeSessionPhase::Off;
    uint8_t news[4] = {MSG_RESP_IDLE, MSG_RESP_FLAVOR_ART,
                       MSG_OTA_BEGIN, MSG_UI_SHOW};
    uint8_t nextNews = 0;
    uint8_t newsCount = 4;

    PrimeQueryEndpoint() { session.activate(0, 0xA0u, now); }
    bool renewSession(uint32_t token) {
        ++renewCalls;
        return session.query(token, now);
    }
    bool sendChangedState() {
        if (stateSent && sentRevision == session.snapshot().revision) return false;
        sendState();
        return true;
    }
    bool sendAnnouncement() {
        if (nextNews == newsCount) return false;
        lastReply = news[nextNews++];
        ++frames;
        return true;
    }
    void sendState() {
        lastReply = MSG_RESP_PRIME_SESSION;
        sentRevision = session.snapshot().revision;
        lastPhase = session.snapshot().phase;
        stateSent = true;
        ++frames;
    }
};

bool primeQueryTurn(j9_query_policy::PrimeQueryReplies &replies,
                    PrimeQueryEndpoint &endpoint, uint32_t token = 0xA0u,
                    uint8_t type = MSG_PRIME_SESSION_QUERY,
                    uint16_t size = sizeof(PrimeSessionQueryPayload)) {
    const PrimeSessionQueryPayload query{token};
    return replies.handle(type, reinterpret_cast<const uint8_t *>(&query),
                          size, endpoint);
}

void test_prime_ready_drains_full_j9_queue_without_staling_or_expiring() {
    j9_query_policy::PrimeQueryReplies replies;
    PrimeQueryEndpoint endpoint;
    uint32_t lastSnapshot = 0;
    uint32_t uiDeliveredAt = 0;
    uint32_t otaDeliveredAt = 0;
    // Start with an unsent transition and four non-acking announcements. The
    // final one is the console command: no extra ACK turn helps this schedule.
    for (uint32_t poll = 1; poll <= 16; ++poll) {
        endpoint.now = 100 + poll * 500;
        const uint32_t before = endpoint.frames;
        TEST_ASSERT_TRUE(primeQueryTurn(replies, endpoint));
        TEST_ASSERT_EQUAL_UINT32(before + 1, endpoint.frames);
        TEST_ASSERT_FALSE(endpoint.session.leaseExpired(
            endpoint.now + kPrimeSessionLeaseGraceMs));
        if (endpoint.lastReply == MSG_RESP_PRIME_SESSION) {
            if (lastSnapshot) TEST_ASSERT_LESS_OR_EQUAL_UINT32(
                1000, endpoint.now - lastSnapshot);
            lastSnapshot = endpoint.now;
            TEST_ASSERT_EQUAL(PrimeSessionPhase::Ready, endpoint.lastPhase);
        } else if (endpoint.lastReply == MSG_UI_SHOW) {
            uiDeliveredAt = endpoint.now;
        } else if (endpoint.lastReply == MSG_OTA_BEGIN) {
            otaDeliveredAt = endpoint.now;
        }
        TEST_ASSERT_LESS_THAN_UINT32(1800, endpoint.now - lastSnapshot);
    }
    TEST_ASSERT_EQUAL_UINT8(4, endpoint.nextNews);
    TEST_ASSERT_EQUAL_UINT32(4100, uiDeliveredAt);
    TEST_ASSERT_EQUAL_UINT32(3100, otaDeliveredAt);
    TEST_ASSERT_LESS_THAN_UINT32(j9_query_policy::kEnclosureReplyWaitMs,
                                 uiDeliveredAt - 100);
    TEST_ASSERT_EQUAL_UINT32(16, endpoint.renewCalls);
}

void test_prime_ready_continuous_news_preserves_snapshot_heartbeat() {
    j9_query_policy::PrimeQueryReplies replies;
    PrimeQueryEndpoint endpoint;
    uint32_t lastSnapshot = 0;
    for (uint32_t poll = 1; poll <= 30; ++poll) {
        endpoint.now = 100 + poll * 500;
        endpoint.nextNews = 0;  // news remains pending for the entire run
        const uint32_t before = endpoint.frames;
        TEST_ASSERT_TRUE(primeQueryTurn(replies, endpoint));
        TEST_ASSERT_EQUAL_UINT32(before + 1, endpoint.frames);
        if (endpoint.lastReply == MSG_RESP_PRIME_SESSION) {
            if (lastSnapshot) TEST_ASSERT_LESS_OR_EQUAL_UINT32(
                1000, endpoint.now - lastSnapshot);
            lastSnapshot = endpoint.now;
        }
        // A diverted query still renews the real main-board lease.
        TEST_ASSERT_FALSE(endpoint.session.leaseExpired(
            endpoint.now + kPrimeSessionLeaseGraceMs));
    }
}

void test_prime_discovery_queries_get_state_without_renewing_another_lease() {
    j9_query_policy::PrimeQueryReplies replies;
    PrimeQueryEndpoint endpoint;
    const uint32_t tokens[] = {0u, 0xB0u};
    for (uint32_t token : tokens) {
        endpoint.now += 500;
        const uint32_t before = endpoint.frames;
        TEST_ASSERT_TRUE(primeQueryTurn(replies, endpoint, token));
        TEST_ASSERT_EQUAL_UINT32(before + 1, endpoint.frames);
        TEST_ASSERT_EQUAL_UINT8(MSG_RESP_PRIME_SESSION, endpoint.lastReply);
        TEST_ASSERT_EQUAL_UINT8(0, endpoint.nextNews);
    }
    TEST_ASSERT_TRUE(endpoint.session.leaseExpired(
        101 + kPrimeSessionLeaseGraceMs));
}

void test_prime_revision_changes_precede_queued_news() {
    j9_query_policy::PrimeQueryReplies replies;
    PrimeQueryEndpoint endpoint;
    TEST_ASSERT_TRUE(primeQueryTurn(replies, endpoint));
    TEST_ASSERT_TRUE(primeQueryTurn(replies, endpoint));
    TEST_ASSERT_EQUAL_UINT8(MSG_RESP_IDLE, endpoint.lastReply);
    endpoint.session.holdStart(PrimeSessionOwner::Faucet, 0, 0xA0u, 0xB0u, 200);
    endpoint.session.pumpStarted(PrimeSessionOwner::Faucet, 0xB0u);
    TEST_ASSERT_TRUE(primeQueryTurn(replies, endpoint));
    TEST_ASSERT_EQUAL_UINT8(MSG_RESP_PRIME_SESSION, endpoint.lastReply);
    TEST_ASSERT_EQUAL(PrimeSessionPhase::Running, endpoint.lastPhase);
    TEST_ASSERT_EQUAL_UINT8(1, endpoint.nextNews);
    endpoint.session.cancel(0xA0u, PrimeSessionOutcome::Canceled, 0);
    TEST_ASSERT_TRUE(primeQueryTurn(replies, endpoint));
    TEST_ASSERT_EQUAL_UINT8(MSG_RESP_PRIME_SESSION, endpoint.lastReply);
    TEST_ASSERT_EQUAL(PrimeSessionPhase::Off, endpoint.lastPhase);
    TEST_ASSERT_EQUAL_UINT8(1, endpoint.nextNews);
    TEST_ASSERT_EQUAL_UINT32(4, endpoint.frames);
}

void test_prime_query_arbitration_leaves_malformed_and_direct_actions_to_dispatch() {
    j9_query_policy::PrimeQueryReplies replies;
    PrimeQueryEndpoint endpoint;
    TEST_ASSERT_FALSE(primeQueryTurn(replies, endpoint, 0xA0u,
        MSG_PRIME_SESSION_QUERY, sizeof(PrimeSessionQueryPayload) - 1));
    const uint8_t direct[] = {MSG_PRIME_SESSION_SET, MSG_PRIME_SESSION_HOLD_START,
        MSG_PRIME_SESSION_HOLD_TICK, MSG_PRIME_SESSION_HOLD_STOP, MSG_OTA_REQ};
    for (const uint8_t type : direct)
        TEST_ASSERT_FALSE(primeQueryTurn(replies, endpoint, 0xA0u, type));
    TEST_ASSERT_EQUAL_UINT32(0, endpoint.frames);
    TEST_ASSERT_EQUAL_UINT32(0, endpoint.renewCalls);
    TEST_ASSERT_EQUAL_UINT8(0, endpoint.nextNews);
    TEST_ASSERT_TRUE(endpoint.session.leaseExpired(
        101 + kPrimeSessionLeaseGraceMs));
}

void test_ratio_session_opens_renews_and_closes() {
    ratio_session::Session session;
    RatioSessionStatePayload state{};
    TEST_ASSERT_TRUE(session.open(PUMP_CHANNEL_B, 0x51u, 100));
    TEST_ASSERT_FALSE(session.open(PUMP_CHANNEL_B, 0x51u, 400));
    session.read(500, state);
    TEST_ASSERT_EQUAL_UINT8(1, state.open);
    TEST_ASSERT_EQUAL_UINT8(PUMP_CHANNEL_B, state.channel);
    TEST_ASSERT_EQUAL_UINT32(0x51u, state.token);
    TEST_ASSERT_TRUE(session.close(0x51u, 600));
    TEST_ASSERT_FALSE(session.close(0x51u, 700));
    session.read(800, state);
    TEST_ASSERT_EQUAL_UINT8(0, state.open);
    TEST_ASSERT_TRUE(session.open(PUMP_CHANNEL_A, 0x52u, 900));
    TEST_ASSERT_TRUE(session.isOpen(900));
}

void test_ratio_session_lease_lapses_and_reopens_on_the_next_statement() {
    ratio_session::Session session;
    const uint32_t start = 0xFFFFFF00u;   // across the clock's wrap
    TEST_ASSERT_TRUE(session.open(PUMP_CHANNEL_A, 0x61u, start));
    TEST_ASSERT_TRUE(session.isOpen(start + ratio_session::kLeaseMs - 1));
    TEST_ASSERT_FALSE(session.isOpen(start + ratio_session::kLeaseMs));
    TEST_ASSERT_TRUE(session.open(PUMP_CHANNEL_A, 0x61u, start + ratio_session::kLeaseMs + 50));
    TEST_ASSERT_TRUE(session.isOpen(start + ratio_session::kLeaseMs + 50));
    // Closing a visit that has lapsed closes nothing that was open.
    TEST_ASSERT_FALSE(session.close(0x61u, start + 3 * ratio_session::kLeaseMs));
    TEST_ASSERT_FALSE(session.isOpen(start + 3 * ratio_session::kLeaseMs));
}

void test_ratio_session_close_names_its_visit() {
    ratio_session::Session session;
    TEST_ASSERT_FALSE(session.open(2, 0x71u, 0));
    TEST_ASSERT_FALSE(session.open(PUMP_CHANNEL_A, 0, 0));
    TEST_ASSERT_FALSE(session.close(0, 0));
    TEST_ASSERT_TRUE(session.open(PUMP_CHANNEL_A, 0x71u, 0));
    TEST_ASSERT_FALSE(session.close(0x70u, 10));
    TEST_ASSERT_TRUE(session.isOpen(10));
    TEST_ASSERT_TRUE(session.open(PUMP_CHANNEL_B, 0x72u, 20));
    TEST_ASSERT_FALSE(session.close(0x71u, 30));
    TEST_ASSERT_TRUE(session.isOpen(30));
    TEST_ASSERT_TRUE(session.close(0x72u, 40));
}

void test_hold_is_bound_to_session_channel_source_and_press_token() {
    PrimeSession session;
    session.activate(1, 0xA1u, 100);

    TEST_ASSERT_EQUAL(
        PrimeHoldDecision::Ignore,
        session.holdStart(PrimeSessionOwner::Enclosure, 0, 0xA1u, 0xB1u, 110));
    TEST_ASSERT_EQUAL(
        PrimeHoldDecision::Ignore,
        session.holdStart(PrimeSessionOwner::Enclosure, 1, 0xA2u, 0xB1u, 110));
    TEST_ASSERT_EQUAL(
        PrimeHoldDecision::StartPump,
        session.holdStart(PrimeSessionOwner::Enclosure, 1, 0xA1u, 0xB1u, 110));

    session.pumpStarted(PrimeSessionOwner::Enclosure, 0xB1u);
    TEST_ASSERT_EQUAL(PrimeSessionPhase::Running, session.snapshot().phase);
    TEST_ASSERT_EQUAL(PrimeSessionOwner::Enclosure, session.snapshot().owner);
    TEST_ASSERT_EQUAL_UINT32(0xB1u, session.snapshot().hold_token);

    // A retried START for the same physical press is only another heartbeat.
    TEST_ASSERT_EQUAL(
        PrimeHoldDecision::RefreshPump,
        session.holdStart(PrimeSessionOwner::Enclosure, 1, 0xA1u, 0xB1u, 120));
    TEST_ASSERT_EQUAL(
        PrimeHoldDecision::Ignore,
        session.holdStart(PrimeSessionOwner::Faucet, 1, 0xA1u, 0xC1u, 120));
    TEST_ASSERT_EQUAL(PrimeSessionPhase::Running, session.snapshot().phase);
    TEST_ASSERT_EQUAL(PrimeSessionOwner::Enclosure, session.snapshot().owner);

    TEST_ASSERT_EQUAL(
        PrimeHoldDecision::Ignore,
        session.holdStop(PrimeSessionOwner::Enclosure, 1, 0xA1u, 0xB2u, 130));
    TEST_ASSERT_EQUAL(
        PrimeHoldDecision::Ignore,
        session.holdStop(PrimeSessionOwner::Faucet, 1, 0xA1u, 0xB1u, 130));
    TEST_ASSERT_EQUAL(
        PrimeHoldDecision::StopPump,
        session.holdStop(PrimeSessionOwner::Enclosure, 1, 0xA1u, 0xB1u, 130));
    session.pumpStopped(PrimeSessionOutcome::Stopped, 20);
    TEST_ASSERT_EQUAL(
        PrimeHoldDecision::Ignore,
        session.holdStop(PrimeSessionOwner::Faucet, 1, 0xA1u, 0xC1u, 140));
    TEST_ASSERT_EQUAL_UINT32(0xB1u, session.snapshot().hold_token);
}

void test_terminal_hold_returns_to_ready_and_rejects_stale_stop() {
    PrimeSession session;
    session.activate(0, 0xA2u, 100);
    TEST_ASSERT_EQUAL(
        PrimeHoldDecision::StartPump,
        session.holdStart(PrimeSessionOwner::Faucet, 0, 0xA2u, 0xB2u, 110));
    session.pumpStarted(PrimeSessionOwner::Faucet, 0xB2u);
    session.pumpStopped(PrimeSessionOutcome::Timeout, 2345);

    const PrimeSessionSnapshot &stopped = session.snapshot();
    TEST_ASSERT_EQUAL(PrimeSessionPhase::Ready, stopped.phase);
    TEST_ASSERT_EQUAL(PrimeSessionOwner::None, stopped.owner);
    TEST_ASSERT_EQUAL(PrimeSessionOutcome::Timeout, stopped.outcome);
    TEST_ASSERT_EQUAL_UINT32(2345, stopped.elapsed_ms);
    TEST_ASSERT_EQUAL_UINT32(0xB2u, stopped.hold_token);

    TEST_ASSERT_EQUAL(
        PrimeHoldDecision::Ignore,
        session.holdStart(PrimeSessionOwner::Faucet, 0, 0xA2u, 0xB2u, 120));
    TEST_ASSERT_EQUAL(
        PrimeHoldDecision::StartPump,
        session.holdStart(PrimeSessionOwner::Enclosure, 0, 0xA2u, 0xB3u, 120));
    session.pumpStarted(PrimeSessionOwner::Enclosure, 0xB3u);
    TEST_ASSERT_EQUAL(
        PrimeHoldDecision::Ignore,
        session.holdStop(PrimeSessionOwner::Faucet, 0, 0xA2u, 0xB2u, 130));
    TEST_ASSERT_EQUAL(PrimeSessionPhase::Running, session.snapshot().phase);
}

void test_refused_hold_token_cannot_replay_start_or_refusal() {
    PrimeSession session;
    session.activate(0, 0xA5u, 100);
    TEST_ASSERT_EQUAL(
        PrimeHoldDecision::StartPump,
        session.holdStart(PrimeSessionOwner::Enclosure, 0, 0xA5u, 0xB5u, 110));
    session.pumpRefused(0xB5u);
    TEST_ASSERT_EQUAL(PrimeSessionOutcome::Refused, session.snapshot().outcome);

    TEST_ASSERT_EQUAL(
        PrimeHoldDecision::Ignore,
        session.holdStart(PrimeSessionOwner::Enclosure, 0, 0xA5u, 0xB5u, 120));
    TEST_ASSERT_EQUAL(
        PrimeHoldDecision::StartPump,
        session.holdStart(PrimeSessionOwner::Enclosure, 0, 0xA5u, 0xB6u, 120));
}

void test_stop_before_start_records_terminal_causal_evidence() {
    PrimeSession session;
    session.activate(1, 0xA6u, 100);

    TEST_ASSERT_EQUAL(
        PrimeHoldDecision::RecordStopped,
        session.holdStop(PrimeSessionOwner::Enclosure, 1, 0xA6u, 0xB7u, 110));
    const PrimeSessionSnapshot &stopped = session.snapshot();
    TEST_ASSERT_EQUAL(PrimeSessionPhase::Ready, stopped.phase);
    TEST_ASSERT_EQUAL(PrimeSessionOwner::None, stopped.owner);
    TEST_ASSERT_EQUAL(PrimeSessionOutcome::Stopped, stopped.outcome);
    TEST_ASSERT_EQUAL_UINT32(0, stopped.elapsed_ms);
    TEST_ASSERT_EQUAL_UINT32(0xB7u, stopped.hold_token);
    TEST_ASSERT_EQUAL_UINT32(2, stopped.revision);

    // A STOP retry receives the same absolute snapshot without generating a
    // second transition or displacing newer state.
    TEST_ASSERT_EQUAL(
        PrimeHoldDecision::Ignore,
        session.holdStop(PrimeSessionOwner::Enclosure, 1, 0xA6u, 0xB7u, 120));
    TEST_ASSERT_EQUAL_UINT32(2, session.snapshot().revision);
}

void test_delayed_start_after_stop_before_start_cannot_run() {
    PrimeSession session;
    session.activate(0, 0xA7u, 100);
    TEST_ASSERT_EQUAL(
        PrimeHoldDecision::RecordStopped,
        session.holdStop(PrimeSessionOwner::Faucet, 0, 0xA7u, 0xB8u, 110));

    TEST_ASSERT_EQUAL(
        PrimeHoldDecision::Ignore,
        session.holdStart(PrimeSessionOwner::Faucet, 0, 0xA7u, 0xB8u, 120));
    TEST_ASSERT_EQUAL(PrimeSessionOutcome::Stopped, session.snapshot().outcome);
    TEST_ASSERT_EQUAL_UINT32(0xB8u, session.snapshot().hold_token);

    TEST_ASSERT_EQUAL(
        PrimeHoldDecision::StartPump,
        session.holdStart(PrimeSessionOwner::Faucet, 0, 0xA7u, 0xB9u, 130));
}

void test_other_endpoint_cannot_evict_delayed_hold_stop_evidence() {
    PrimeSession session;
    constexpr uint32_t sessionToken = 0xA7000001u;
    constexpr uint32_t enclosureHold = 0xB8000001u;
    session.activate(0, sessionToken, 100);
    TEST_ASSERT_EQUAL(
        PrimeHoldDecision::RecordStopped,
        session.holdStop(
            PrimeSessionOwner::Enclosure, 0, sessionToken, enclosureHold, 110));

    // Fill the faucet's complete replay window. With one shared ledger this
    // churn evicted the enclosure STOP and let its delayed START run; per-endpoint
    // ledgers preserve the causal evidence independently.
    for (uint32_t i = 0; i < kPrimeHoldTokenHistory; ++i) {
        TEST_ASSERT_EQUAL(
            PrimeHoldDecision::RecordStopped,
            session.holdStop(PrimeSessionOwner::Faucet, 0, sessionToken,
                             0xC8000000u + i, 120 + i));
    }

    TEST_ASSERT_EQUAL(
        PrimeHoldDecision::Ignore,
        session.holdStart(
            PrimeSessionOwner::Enclosure, 0, sessionToken, enclosureHold, 200));
    TEST_ASSERT_EQUAL(PrimeSessionPhase::Ready, session.snapshot().phase);
}

void test_hold_token_identity_includes_its_display_source() {
    PrimeSession session;
    constexpr uint32_t sessionToken = 0xA7000002u;
    constexpr uint32_t coincidentToken = 0xB8000002u;
    session.activate(1, sessionToken, 100);

    TEST_ASSERT_EQUAL(
        PrimeHoldDecision::StartPump,
        session.holdStart(PrimeSessionOwner::Enclosure, 1, sessionToken,
                          coincidentToken, 110));
    session.pumpStarted(PrimeSessionOwner::Enclosure, coincidentToken);
    session.pumpStopped(PrimeSessionOutcome::Stopped, 20);

    // Each display seeds tokens independently, so an equal 32-bit value from
    // the other endpoint is a distinct physical press.
    TEST_ASSERT_EQUAL(
        PrimeHoldDecision::StartPump,
        session.holdStart(PrimeSessionOwner::Faucet, 1, sessionToken,
                          coincidentToken, 140));
}

void test_stale_older_stop_does_not_overwrite_newer_ready_state() {
    PrimeSession session;
    session.activate(0, 0xA8u, 100);
    session.holdStop(PrimeSessionOwner::Enclosure, 0, 0xA8u, 0xBAu, 110);

    TEST_ASSERT_EQUAL(
        PrimeHoldDecision::StartPump,
        session.holdStart(PrimeSessionOwner::Enclosure, 0, 0xA8u, 0xBBu, 120));
    session.pumpRefused(0xBBu);
    const uint32_t newerRevision = session.snapshot().revision;
    TEST_ASSERT_EQUAL(PrimeSessionOutcome::Refused, session.snapshot().outcome);
    TEST_ASSERT_EQUAL_UINT32(0xBBu, session.snapshot().hold_token);

    TEST_ASSERT_EQUAL(
        PrimeHoldDecision::Ignore,
        session.holdStop(PrimeSessionOwner::Enclosure, 0, 0xA8u, 0xBAu, 130));
    TEST_ASSERT_EQUAL_UINT32(newerRevision, session.snapshot().revision);
    TEST_ASSERT_EQUAL(PrimeSessionOutcome::Refused, session.snapshot().outcome);
    TEST_ASSERT_EQUAL_UINT32(0xBBu, session.snapshot().hold_token);
}

void test_front_hold_replay_window_covers_delayed_start_after_stop() {
    PrimeSession session;
    session.activate(0, 0xA9u, 100);
    constexpr uint32_t oldToken = 0xBCu;
    TEST_ASSERT_EQUAL(
        PrimeHoldDecision::RecordStopped,
        session.holdStop(PrimeSessionOwner::Enclosure, 0, 0xA9u, oldToken, 110));

    // Fill every newer token position that the bounded J9 transport can still
    // delay. The oldest causal STOP must remain in the same-source ledger.
    for (uint32_t i = 0; i < kPrimeEnclosureDelayedTokenMax; ++i) {
        TEST_ASSERT_EQUAL(
            PrimeHoldDecision::RecordStopped,
            session.holdStop(
                PrimeSessionOwner::Enclosure, 0, 0xA9u, 0xC0u + i, 120 + i));
    }
    const uint32_t terminalRevision = session.snapshot().revision;

    TEST_ASSERT_EQUAL(
        PrimeHoldDecision::Ignore,
        session.holdStart(PrimeSessionOwner::Enclosure, 0, 0xA9u, oldToken, 300));
    TEST_ASSERT_EQUAL(
        PrimeHoldDecision::Ignore,
        session.holdStop(PrimeSessionOwner::Enclosure, 0, 0xA9u, oldToken, 310));
    TEST_ASSERT_EQUAL_UINT32(terminalRevision, session.snapshot().revision);
    TEST_ASSERT_EQUAL(PrimeSessionOutcome::Stopped, session.snapshot().outcome);
}

void test_faucet_hold_replay_window_covers_delayed_start_after_stop() {
    PrimeSession session;
    session.activate(1, 0xAAu, 100);
    constexpr uint32_t oldToken = 0xD0u;
    TEST_ASSERT_EQUAL(
        PrimeHoldDecision::RecordStopped,
        session.holdStop(PrimeSessionOwner::Faucet, 1, 0xAAu, oldToken, 110));

    // The J3 application queue and TinyProto window are both included in this
    // bound; changing either capacity without growing the ledger fails builds.
    for (uint32_t i = 0; i < kPrimeFaucetDelayedTokenMax; ++i) {
        TEST_ASSERT_EQUAL(
            PrimeHoldDecision::RecordStopped,
            session.holdStop(
                PrimeSessionOwner::Faucet, 1, 0xAAu, 0xE0u + i, 120 + i));
    }
    const uint32_t terminalRevision = session.snapshot().revision;

    TEST_ASSERT_EQUAL(
        PrimeHoldDecision::Ignore,
        session.holdStart(PrimeSessionOwner::Faucet, 1, 0xAAu, oldToken, 300));
    TEST_ASSERT_EQUAL(
        PrimeHoldDecision::Ignore,
        session.holdStop(PrimeSessionOwner::Faucet, 1, 0xAAu, oldToken, 310));
    TEST_ASSERT_EQUAL_UINT32(terminalRevision, session.snapshot().revision);
}

void test_newer_same_session_revision_supersedes_a_lost_stop_reply() {
    constexpr uint32_t sessionToken = 0x10203040u;
    constexpr uint32_t holdOne = 0x50607080u;
    PrimeSessionStatePayload state{
        PRIME_SESSION_RUNNING, 0, PRIME_OWNER_ENCLOSURE, PRIME_OUTCOME_NONE,
        50, 11, sessionToken, holdOne};

    // A newer heartbeat for the exact run is not terminal evidence.
    TEST_ASSERT_FALSE(primeStateSupersedesPendingStop(
        state, sessionToken, holdOne, PRIME_OWNER_ENCLOSURE, 10));

    // READY/H1 or any later H2 state in this session proves H1 cannot run.
    state.phase = PRIME_SESSION_READY;
    state.owner = PRIME_OWNER_NONE;
    state.outcome = PRIME_OUTCOME_STOPPED;
    TEST_ASSERT_TRUE(primeStateSupersedesPendingStop(
        state, sessionToken, holdOne, PRIME_OWNER_ENCLOSURE, 10));
    state.phase = PRIME_SESSION_RUNNING;
    state.owner = PRIME_OWNER_FAUCET;
    state.outcome = PRIME_OUTCOME_NONE;
    state.holdToken = 0x50607081u;
    state.revision = 12;
    TEST_ASSERT_TRUE(primeStateSupersedesPendingStop(
        state, sessionToken, holdOne, PRIME_OWNER_ENCLOSURE, 10));

    state.sessionToken = sessionToken + 1;
    TEST_ASSERT_FALSE(primeStateSupersedesPendingStop(
        state, sessionToken, holdOne, PRIME_OWNER_ENCLOSURE, 10));
    state.sessionToken = sessionToken;
    state.revision = 10;
    TEST_ASSERT_FALSE(primeStateSupersedesPendingStop(
        state, sessionToken, holdOne, PRIME_OWNER_ENCLOSURE, 10));

    // The signed revision comparison remains valid across uint32_t rollover.
    state.phase = PRIME_SESSION_READY;
    state.owner = PRIME_OWNER_NONE;
    state.revision = 1;
    TEST_ASSERT_TRUE(primeStateSupersedesPendingStop(
        state, sessionToken, holdOne, PRIME_OWNER_ENCLOSURE, UINT32_MAX));
}

void test_cancel_while_running_stays_off_after_physical_stop_completes() {
    PrimeSession session;
    session.activate(1, 0xA3u, 100);
    session.holdStart(PrimeSessionOwner::Faucet, 1, 0xA3u, 0xB4u, 110);
    session.pumpStarted(PrimeSessionOwner::Faucet, 0xB4u);

    TEST_ASSERT_TRUE(session.cancel(
        0xA3u, PrimeSessionOutcome::Canceled, 321));
    TEST_ASSERT_EQUAL(PrimeSessionPhase::Off, session.snapshot().phase);
    TEST_ASSERT_EQUAL(PrimeSessionOutcome::Canceled, session.snapshot().outcome);
    TEST_ASSERT_EQUAL_UINT32(321, session.snapshot().elapsed_ms);

    // The adapter now parks the physical pump. Its completion must not reopen
    // the explicitly canceled session.
    session.pumpStopped(PrimeSessionOutcome::Stopped, 322);
    TEST_ASSERT_EQUAL(PrimeSessionPhase::Off, session.snapshot().phase);
    TEST_ASSERT_EQUAL_UINT32(321, session.snapshot().elapsed_ms);
}

void test_prime_session_lease_is_exact_and_rollover_safe() {
    PrimeSession session;
    const uint32_t start = UINT32_MAX - 999;
    session.activate(0, 0xA4u, start);
    TEST_ASSERT_FALSE(session.leaseExpired(start + kPrimeSessionLeaseGraceMs));
    TEST_ASSERT_TRUE(session.leaseExpired(start + kPrimeSessionLeaseGraceMs + 1u));
}

void test_prime_session_wire_contract_has_dedicated_ids_and_exact_layouts() {
    TEST_ASSERT_EQUAL_HEX8(0x2A, MSG_PRIME_SESSION_SET);
    TEST_ASSERT_EQUAL_HEX8(0x2B, MSG_PRIME_SESSION_QUERY);
    TEST_ASSERT_EQUAL_HEX8(0x2C, MSG_RESP_PRIME_SESSION);
    TEST_ASSERT_EQUAL_HEX8(0x2D, MSG_PRIME_SESSION_HOLD_START);
    TEST_ASSERT_EQUAL_HEX8(0x2E, MSG_PRIME_SESSION_HOLD_TICK);
    TEST_ASSERT_EQUAL_HEX8(0x2F, MSG_PRIME_SESSION_HOLD_STOP);
    TEST_ASSERT_EQUAL_UINT32(6, sizeof(PrimeSessionRequestPayload));
    TEST_ASSERT_EQUAL_UINT32(4, sizeof(PrimeSessionQueryPayload));
    TEST_ASSERT_EQUAL_UINT32(9, sizeof(PrimeHoldPayload));
    TEST_ASSERT_EQUAL_UINT32(20, sizeof(PrimeSessionStatePayload));

    TEST_ASSERT_EQUAL_UINT8(
        PRIME_SESSION_OFF, static_cast<uint8_t>(PrimeSessionPhase::Off));
    TEST_ASSERT_EQUAL_UINT8(
        PRIME_SESSION_READY, static_cast<uint8_t>(PrimeSessionPhase::Ready));
    TEST_ASSERT_EQUAL_UINT8(
        PRIME_SESSION_RUNNING, static_cast<uint8_t>(PrimeSessionPhase::Running));
    TEST_ASSERT_EQUAL_UINT8(
        PRIME_OWNER_ENCLOSURE, static_cast<uint8_t>(PrimeSessionOwner::Enclosure));
    TEST_ASSERT_EQUAL_UINT8(
        PRIME_OWNER_FAUCET, static_cast<uint8_t>(PrimeSessionOwner::Faucet));
    TEST_ASSERT_EQUAL_UINT8(
        PRIME_OUTCOME_CANCELED,
        static_cast<uint8_t>(PrimeSessionOutcome::Canceled));
    TEST_ASSERT_EQUAL_UINT8(
        PRIME_OUTCOME_LEASE_EXPIRED,
        static_cast<uint8_t>(PrimeSessionOutcome::LeaseExpired));
}

void test_leak_sample_classification_covers_every_hsm0589_band() {
    // Dry nominal: R2=200k / R1=300k => ratio 0.667 inside [0.60, 0.74].
    TEST_ASSERT_EQUAL(LeakSampleKind::Dry, classifyLeakSample(300000, 200000));
    TEST_ASSERT_EQUAL(LeakSampleKind::Dry, classifyLeakSample(250000, 150000));   // 0.600
    TEST_ASSERT_EQUAL(LeakSampleKind::Dry, classifyLeakSample(400000, 296000));   // 0.740

    // Marginal hysteresis bands: [0.55, 0.60) and (0.74, 0.85].
    TEST_ASSERT_EQUAL(LeakSampleKind::Marginal, classifyLeakSample(300000, 174000));  // 0.580
    TEST_ASSERT_EQUAL(LeakSampleKind::Marginal, classifyLeakSample(300000, 240000));  // 0.800

    // Wet leak: ratio < 0.55.
    TEST_ASSERT_EQUAL(LeakSampleKind::Wet, classifyLeakSample(300000, 162000));   // 0.540
    TEST_ASSERT_EQUAL(LeakSampleKind::Wet, classifyLeakSample(300000, 90000));    // 0.300

    // Deep flood: 0 < f_ref < 120 kHz, even if f_sense collapses or matches f_ref.
    TEST_ASSERT_EQUAL(LeakSampleKind::DeepFlood, classifyLeakSample(119999, 80000));
    TEST_ASSERT_EQUAL(LeakSampleKind::DeepFlood, classifyLeakSample(60000, 60000));
    TEST_ASSERT_EQUAL(LeakSampleKind::DeepFlood, classifyLeakSample(40000, 0));

    // Sensor faults: unplugged (0 Hz), SEL open/short (ratio > 0.85), or noise > 2 MHz.
    TEST_ASSERT_EQUAL(LeakSampleKind::SensorFault, classifyLeakSample(0, 0));
    TEST_ASSERT_EQUAL(LeakSampleKind::SensorFault, classifyLeakSample(300000, 0));
    TEST_ASSERT_EQUAL(LeakSampleKind::SensorFault, classifyLeakSample(300000, 258000));  // 0.860
    TEST_ASSERT_EQUAL(LeakSampleKind::SensorFault, classifyLeakSample(300000, 300000));  // 1.000 SEL stuck LOW
    TEST_ASSERT_EQUAL(LeakSampleKind::SensorFault, classifyLeakSample(2100000, 1400000));
}

void test_leak_monitor_debounces_latches_and_requires_dry_to_clear() {
    LeakMonitor m;
    TEST_ASSERT_EQUAL(LeakState::Unknown, m.state());
    TEST_ASSERT_FALSE(m.tripped());

    // 3 consecutive dry readings confirm Dry.
    m.sample(300000, 200000);
    m.sample(300000, 200000);
    TEST_ASSERT_EQUAL(LeakState::Unknown, m.state());
    m.sample(300000, 200000);
    TEST_ASSERT_EQUAL(LeakState::Dry, m.state());
    TEST_ASSERT_TRUE(m.liveDry());
    TEST_ASSERT_EQUAL_UINT16(667, m.ratioX1000());

    // Two wet glitches broken by a dry sample do not latch.
    m.sample(300000, 120000);
    m.sample(300000, 120000);
    TEST_ASSERT_FALSE(m.tripped());
    m.sample(300000, 200000);
    TEST_ASSERT_FALSE(m.tripped());
    TEST_ASSERT_EQUAL_UINT8(0, m.wetStreak());

    // Three consecutive wet readings confirm and latch Leak.
    m.sample(300000, 120000);
    m.sample(300000, 120000);
    TEST_ASSERT_FALSE(m.tripped());
    m.sample(300000, 120000);
    TEST_ASSERT_TRUE(m.tripped());
    TEST_ASSERT_EQUAL(LeakState::Leak, m.state());
    TEST_ASSERT_TRUE(m.liveWet());
    TEST_ASSERT_FALSE(m.liveDry());

    // Cannot clear while still wet; escalates to DeepFlood if reference comb submerges.
    TEST_ASSERT_FALSE(m.clear(false));
    m.sample(80000, 40000);
    m.sample(80000, 40000);
    m.sample(80000, 40000);
    TEST_ASSERT_EQUAL(LeakState::DeepFlood, m.state());
    // Wet readings do not downgrade a latched DeepFlood.
    m.sample(300000, 120000);
    m.sample(300000, 120000);
    m.sample(300000, 120000);
    TEST_ASSERT_EQUAL(LeakState::DeepFlood, m.state());

    // Unplugging the stick while latched keeps the latch active and refuses normal clear.
    m.sample(0, 0);
    m.sample(0, 0);
    m.sample(0, 0);
    TEST_ASSERT_TRUE(m.tripped());
    TEST_ASSERT_FALSE(m.clear(false));

    // Drying out needs 3 confirmed dry readings before clear(false) succeeds.
    m.sample(300000, 200000);
    m.sample(300000, 200000);
    TEST_ASSERT_FALSE(m.clear(false));
    m.sample(300000, 200000);
    TEST_ASSERT_TRUE(m.liveDry());
    TEST_ASSERT_TRUE(m.tripped());  // still latched until explicit clear
    TEST_ASSERT_TRUE(m.clear(false));
    TEST_ASSERT_FALSE(m.tripped());
    TEST_ASSERT_EQUAL(LeakState::Dry, m.state());
}

void test_leak_monitor_unplugged_reports_sensor_fault_without_tripping() {
    LeakMonitor m;
    for (int i = 0; i < 5; ++i) m.sample(0, 0);
    TEST_ASSERT_EQUAL(LeakState::SensorFault, m.state());
    TEST_ASSERT_TRUE(m.sensorFault());
    TEST_ASSERT_FALSE(m.tripped());
    TEST_ASSERT_FALSE(m.clear(true));  // nothing latched

    // Force-clear works on a latched wet state (bench utility).
    for (int i = 0; i < 3; ++i) m.sample(300000, 110000);
    TEST_ASSERT_TRUE(m.tripped());
    TEST_ASSERT_TRUE(m.clear(true));
    TEST_ASSERT_FALSE(m.tripped());
}

void test_protection_wire_contract_has_dedicated_ids_and_exact_layouts() {
    TEST_ASSERT_EQUAL_UINT8(0x8B, MSG_PROTECTION_REQ);
    TEST_ASSERT_EQUAL_UINT8(0x8C, MSG_RESP_PROTECTION);
    TEST_ASSERT_EQUAL_UINT8(0x8D, MSG_LEAK_CLEAR);
    TEST_ASSERT_EQUAL_UINT32(1, sizeof(LeakClearPayload));
    TEST_ASSERT_EQUAL_UINT32(26, sizeof(ProtectionPayload));
}

void test_leak_monitor_restore_latch_requires_live_dry_before_clear() {
    LeakMonitor m;
    m.restoreLatch(LeakState::Leak);
    TEST_ASSERT_TRUE(m.tripped());
    TEST_ASSERT_EQUAL(LeakState::Leak, m.state());
    TEST_ASSERT_FALSE(m.liveDry());
    TEST_ASSERT_FALSE(m.clear(false));

    // Unplugged / fault readings never clear a restored latch.
    for (int i = 0; i < 4; ++i) m.sample(0, 0);
    TEST_ASSERT_TRUE(m.tripped());
    TEST_ASSERT_EQUAL(LeakState::Leak, m.state());
    TEST_ASSERT_FALSE(m.clear(false));

    // Escalation from restored Leak to DeepFlood holds.
    for (int i = 0; i < 3; ++i) m.sample(80000, 40000);
    TEST_ASSERT_EQUAL(LeakState::DeepFlood, m.state());

    // Three consecutive Dry readings allow normal clear(false).
    m.sample(300000, 200000);
    m.sample(300000, 200000);
    TEST_ASSERT_FALSE(m.clear(false));
    m.sample(300000, 200000);
    TEST_ASSERT_TRUE(m.liveDry());
    TEST_ASSERT_TRUE(m.tripped());
    TEST_ASSERT_TRUE(m.clear(false));
    TEST_ASSERT_FALSE(m.tripped());
    TEST_ASSERT_EQUAL(LeakState::Dry, m.state());

    // Restoring non-latched states is ignored.
    LeakMonitor dry;
    dry.restoreLatch(LeakState::Dry);
    dry.restoreLatch(LeakState::SensorFault);
    dry.restoreLatch(LeakState::Unknown);
    TEST_ASSERT_FALSE(dry.tripped());
}

void test_tube_care_idle_timer_rotates_jitter_and_survives_wrap_and_rtc_offline() {
    TubeCare tc;
    const uint32_t start = UINT32_MAX - 10000UL;
    tc.reset(start);
    TEST_ASSERT_EQUAL_INT8(-1, tc.nextDueChannel());
    TEST_ASSERT_EQUAL_UINT32(55, tc.nextPulseMs(0));
    TEST_ASSERT_EQUAL_UINT32(55, tc.nextPulseMs(1));

    // Advance across uint32_t wrap to 1 ms short of 48 h: not yet due.
    tc.tick(start + kTubeCareIdlePeriodMs - 1UL);
    TEST_ASSERT_FALSE(tc.due(0));
    TEST_ASSERT_FALSE(tc.due(1));
    TEST_ASSERT_EQUAL_INT8(-1, tc.nextDueChannel());

    // 1 ms later both are due; channel 0 goes first.
    tc.tick(start + kTubeCareIdlePeriodMs);
    TEST_ASSERT_TRUE(tc.due(0));
    TEST_ASSERT_TRUE(tc.due(1));
    TEST_ASSERT_EQUAL_INT8(0, tc.nextDueChannel());

    // Completing jogs cycles 55 -> 75 -> 95 -> 55 ms and resets idle time.
    TEST_ASSERT_EQUAL_UINT32(55, tc.completeJog(0, 1000000UL));
    TEST_ASSERT_FALSE(tc.due(0));
    TEST_ASSERT_EQUAL_UINT32(75, tc.nextPulseMs(0));
    TEST_ASSERT_EQUAL_INT8(1, tc.nextDueChannel());

    TEST_ASSERT_EQUAL_UINT32(75, tc.completeJog(0, 1000000UL));
    TEST_ASSERT_EQUAL_UINT32(95, tc.nextPulseMs(0));
    TEST_ASSERT_EQUAL_UINT32(95, tc.completeJog(0, 1000000UL));
    TEST_ASSERT_EQUAL_UINT32(55, tc.nextPulseMs(0));
    TEST_ASSERT_EQUAL_UINT32(3, tc.jogCount(0));

    // Normal pumping activity resets a channel's idle timer without advancing jog index.
    tc.noteActivity(1, 1000000UL);
    TEST_ASSERT_FALSE(tc.due(1));
    TEST_ASSERT_EQUAL_UINT32(0, tc.idleMs(1));
    TEST_ASSERT_EQUAL_UINT32(55, tc.nextPulseMs(1));

    // Offline RTC gap carries across reboot, respecting boot grace period.
    TubeRecircSnapshot snap;
    tc.snapshotChannel(0, snap);
    TubeCare rebooted;
    rebooted.reset(0);
    rebooted.loadChannel(0, snap);
    rebooted.syncClock(1000000UL + kTubeCareIdlePeriodS);
    TEST_ASSERT_FALSE(rebooted.due(0));  // inside kTubeCareBootGraceMs
    rebooted.tick(kTubeCareBootGraceMs - 1UL);
    TEST_ASSERT_FALSE(rebooted.due(0));
    rebooted.tick(kTubeCareBootGraceMs);
    TEST_ASSERT_TRUE(rebooted.due(0));
}

void test_tube_wear_watch_learns_baseline_flags_over_25_pct_drift_and_resets() {
    TubeWearWatch w;
    TEST_ASSERT_EQUAL(TubeWearStatus::Calibrating, w.status());
    TEST_ASSERT_FALSE(w.worn());

    // First 3 adjacent falling transitions (R4->R3->R2->R1) calibrate baseline at 40,000 ms.
    TEST_ASSERT_FALSE(w.observeReeds(0x08, LevelMotion::Falling));  // anchor at R4
    w.addPumpOnMs(39000, LevelMotion::Falling);
    TEST_ASSERT_TRUE(w.observeReeds(0x04, LevelMotion::Falling));   // R4->R3: 39 s
    TEST_ASSERT_EQUAL(TubeWearStatus::Calibrating, w.status());

    w.addPumpOnMs(40000, LevelMotion::Falling);
    TEST_ASSERT_TRUE(w.observeReeds(0x02, LevelMotion::Falling));   // R3->R2: 40 s
    TEST_ASSERT_EQUAL(TubeWearStatus::Calibrating, w.status());

    w.addPumpOnMs(41000, LevelMotion::Falling);
    TEST_ASSERT_TRUE(w.observeReeds(0x01, LevelMotion::Falling));   // R2->R1: 41 s
    TEST_ASSERT_EQUAL(TubeWearStatus::Healthy, w.status());
    TEST_ASSERT_EQUAL_UINT32(40000, w.baselineMs());
    TEST_ASSERT_EQUAL_UINT32(40000, w.smoothedMs());
    TEST_ASSERT_EQUAL_UINT16(100, w.ratioX100());

    // Exactly 1.25x (50,000 ms) does not trip (>25% required).
    TEST_ASSERT_TRUE(w.recordSpan(50000));
    TEST_ASSERT_TRUE(w.recordSpan(50000));
    TEST_ASSERT_FALSE(w.worn());
    TEST_ASSERT_EQUAL_UINT8(0, w.slowStreak());

    // A single outlier >1.25x followed by healthy span does not trip.
    TEST_ASSERT_TRUE(w.recordSpan(54000));
    TEST_ASSERT_EQUAL_UINT8(1, w.slowStreak());
    TEST_ASSERT_FALSE(w.worn());
    TEST_ASSERT_TRUE(w.recordSpan(42000));
    TEST_ASSERT_EQUAL_UINT8(0, w.slowStreak());
    TEST_ASSERT_FALSE(w.worn());

    // Two consecutive spans >1.25x (51,000 ms = 1.275x) flag non-blocking wear warning.
    TEST_ASSERT_TRUE(w.recordSpan(51000));
    TEST_ASSERT_FALSE(w.worn());
    TEST_ASSERT_TRUE(w.recordSpan(52000));
    TEST_ASSERT_TRUE(w.worn());
    TEST_ASSERT_EQUAL(TubeWearStatus::Worn, w.status());

    // Snapshot / load round-trip preserves baseline, smoothed duration and warning.
    TubeWearSnapshot snap;
    w.snapshot(snap);
    TubeWearWatch restored;
    restored.load(snap);
    TEST_ASSERT_TRUE(restored.worn());
    TEST_ASSERT_EQUAL_UINT32(40000, restored.baselineMs());
    TEST_ASSERT_EQUAL_UINT32(w.smoothedMs(), restored.smoothedMs());

    // Disturbance cancels an in-progress partial span without clearing baseline.
    restored.observeReeds(0x01, LevelMotion::Rising);
    restored.addPumpOnMs(25000, LevelMotion::Rising);
    restored.onDisturbance();
    TEST_ASSERT_EQUAL_UINT8(0xFF, restored.anchorReed());
    TEST_ASSERT_EQUAL_UINT32(0, restored.accumPumpMs());
    TEST_ASSERT_TRUE(restored.worn());

    // Reset after tube replacement clears baseline and warning back to Calibrating.
    restored.reset();
    TEST_ASSERT_EQUAL(TubeWearStatus::Calibrating, restored.status());
    TEST_ASSERT_FALSE(restored.worn());
    TEST_ASSERT_EQUAL_UINT32(0, restored.baselineMs());
    TEST_ASSERT_EQUAL_UINT16(0, restored.sampleCount());
    TEST_ASSERT_TRUE(restored.dirty());
}

}  // namespace

void setUp() {}
void tearDown() {}

void test_fill_draws_a_bottle_at_the_slowest_rated_head_with_time_to_spare() {
    const uint32_t bottle_ms = kFillBottleMl * 60000u / kFillSlowestMlMin;
    TEST_ASSERT_TRUE(bottle_ms < kFillPlannedMs);
    TEST_ASSERT_TRUE(kFillPlannedMs - bottle_ms >= 5000);
}

void test_fill_operation_is_the_channels_own_funnel_path() {
    TEST_ASSERT_EQUAL(Operation::FunnelFillA, fillOperation(0));
    TEST_ASSERT_EQUAL(Operation::FunnelFillB, fillOperation(1));
    const ActuatorPlan a = canonicalPlan(fillOperation(0));
    const ActuatorPlan b = canonicalPlan(fillOperation(1));
    TEST_ASSERT_EQUAL_UINT16(bit(Valve::B) | bit(Valve::C) | bit(Valve::F), a.valves);
    TEST_ASSERT_EQUAL_UINT16(bit(Valve::B) | bit(Valve::D) | bit(Valve::I), b.valves);
    TEST_ASSERT_EQUAL_UINT8(kPumpA, a.flavor_pumps);
    TEST_ASSERT_EQUAL_UINT8(kPumpB, b.flavor_pumps);
    TEST_ASSERT_FALSE(a.dispense_window);
    TEST_ASSERT_FALSE(b.dispense_window);
}

void test_fill_ends_on_the_full_reed_before_the_clock() {
    TEST_ASSERT_EQUAL(FillEnd::None, fillShouldEnd(0, kFillPlannedMs, 0x00));
    TEST_ASSERT_EQUAL(FillEnd::None, fillShouldEnd(kFillPlannedMs - 1, kFillPlannedMs, 0x07));
    TEST_ASSERT_EQUAL(FillEnd::Full, fillShouldEnd(0, kFillPlannedMs, kReservoirReedFull));
    TEST_ASSERT_EQUAL(FillEnd::Full, fillShouldEnd(kFillPlannedMs, kFillPlannedMs, 0x0F));
}

void test_fill_ends_at_its_planned_draw_and_not_before() {
    TEST_ASSERT_EQUAL(FillEnd::None, fillShouldEnd(kFillPlannedMs - 1, kFillPlannedMs, 0x00));
    TEST_ASSERT_EQUAL(FillEnd::Planned, fillShouldEnd(kFillPlannedMs, kFillPlannedMs, 0x00));
    TEST_ASSERT_EQUAL(FillEnd::Planned, fillShouldEnd(kFillPlannedMs + 1, kFillPlannedMs, 0x00));
    TEST_ASSERT_EQUAL(FillEnd::Planned, fillShouldEnd(3000, 3000, 0x00));
}

void test_fill_reads_the_reservoir_more_often_than_a_reed_can_be_missed() {
    // The float rises about 45 mm per reed step; at 600 mL/min the level moves
    // far less than that in one read period, so the full reed cannot be passed
    // between two reads.
    TEST_ASSERT_TRUE(kFillReedPeriodMs <= 500);
    TEST_ASSERT_TRUE(kFillParkDwellMs >= 100 && kFillParkDwellMs <= 1000);
}

void test_fill_wire_contract_has_dedicated_ids_and_exact_layout() {
    TEST_ASSERT_EQUAL_HEX8(0x30, MSG_FILL_START);
    TEST_ASSERT_EQUAL_HEX8(0x57, MSG_FILL_QUERY);
    TEST_ASSERT_EQUAL_HEX8(0x58, MSG_RESP_FILL);
    TEST_ASSERT_EQUAL_HEX8(0x59, MSG_FILL_STOP);
    TEST_ASSERT_EQUAL_UINT32(12, sizeof(FillStatePayload));
    TEST_ASSERT_EQUAL_UINT8(FILL_PHASE_OFF, 0);
    TEST_ASSERT_EQUAL_UINT8(FILL_PHASE_RUNNING, 1);
    TEST_ASSERT_TRUE(STATUS_F_FILLING != STATUS_F_PRIMING && STATUS_F_FILLING != STATUS_F_GAS_TRIP);
}

void test_clean_steps_are_the_channels_own_water_fill_and_flush() {
    TEST_ASSERT_EQUAL(Operation::CleanWaterFillA, cleanOperation(0, CleanStep::WaterFill));
    TEST_ASSERT_EQUAL(Operation::CleanFlushA,     cleanOperation(0, CleanStep::Flush));
    TEST_ASSERT_EQUAL(Operation::CleanWaterFillB, cleanOperation(1, CleanStep::WaterFill));
    TEST_ASSERT_EQUAL(Operation::CleanFlushB,     cleanOperation(1, CleanStep::Flush));
    // The selected pump moves tap water in and flushes it out.
    for (uint8_t ch = 0; ch < 2; ch++) {
        const ActuatorPlan in  = canonicalPlan(cleanOperation(ch, CleanStep::WaterFill));
        const ActuatorPlan out = canonicalPlan(cleanOperation(ch, CleanStep::Flush));
        TEST_ASSERT_EQUAL_UINT8(ch == 0 ? kPumpA : kPumpB, in.flavor_pumps);
        TEST_ASSERT_EQUAL_UINT8(ch == 0 ? kPumpA : kPumpB, out.flavor_pumps);
        TEST_ASSERT_TRUE(in.valves & bit(Valve::A));
        TEST_ASSERT_FALSE(out.valves & bit(Valve::A));
        TEST_ASSERT_EQUAL_UINT16(0, in.valves & out.valves);   // no valve carries over
        TEST_ASSERT_FALSE(in.refill_pump);
        TEST_ASSERT_FALSE(out.refill_pump);
    }
    // The flush runs the dispense path.
    TEST_ASSERT_EQUAL_UINT16(canonicalPlan(Operation::DispenseA).valves,
                             canonicalPlan(Operation::CleanFlushA).valves);
    TEST_ASSERT_EQUAL_UINT16(canonicalPlan(Operation::DispenseB).valves,
                             canonicalPlan(Operation::CleanFlushB).valves);
}

void test_clean_cycle_opens_on_the_funnel_drawn_through_to_the_faucet() {
    TEST_ASSERT_EQUAL_UINT8(7, cleanSteps(3));
    TEST_ASSERT_EQUAL_UINT8(3, cleanSteps(1));
    TEST_ASSERT_EQUAL(CleanStep::Funnel, cleanStepAt(0));
    TEST_ASSERT_EQUAL_UINT8(0, cleanRoundAt(0));
    // Then each round's water fill and flush, in order.
    for (uint8_t round = 1; round <= 3; round++) {
        TEST_ASSERT_EQUAL(CleanStep::WaterFill, cleanStepAt(round * 2 - 1));
        TEST_ASSERT_EQUAL(CleanStep::Flush,     cleanStepAt(round * 2));
        TEST_ASSERT_EQUAL_UINT8(round, cleanRoundAt(round * 2 - 1));
        TEST_ASSERT_EQUAL_UINT8(round, cleanRoundAt(round * 2));
    }
    // The funnel is the dry cycle's Through state: the funnel, the select and
    // the flavor tube, pump on, and neither of the reservoir's mouths.
    TEST_ASSERT_EQUAL(Operation::AirPurgeThroughA, cleanOperation(0, CleanStep::Funnel));
    TEST_ASSERT_EQUAL(Operation::AirPurgeThroughB, cleanOperation(1, CleanStep::Funnel));
    for (uint8_t ch = 0; ch < 2; ch++) {
        const ActuatorPlan p = canonicalPlan(cleanOperation(ch, CleanStep::Funnel));
        TEST_ASSERT_TRUE(p.valves & bit(Valve::B));
        TEST_ASSERT_FALSE(p.valves & bit(Valve::A));
        TEST_ASSERT_FALSE(p.valves & (bit(Valve::E) | bit(Valve::F) | bit(Valve::H) | bit(Valve::I)));
        TEST_ASSERT_EQUAL_UINT8(ch == 0 ? kPumpA : kPumpB, p.flavor_pumps);
        TEST_ASSERT_FALSE(p.refill_pump);
    }
}

void test_clean_funnel_empties_a_full_funnel_then_draws_the_line_clear() {
    const uint32_t funnel_ms = kCleanFunnelMl * 60000u / kFillSlowestMlMin;
    TEST_ASSERT_TRUE(funnel_ms < kCleanFunnelPlannedMs);
    TEST_ASSERT_TRUE(kCleanFunnelPlannedMs - funnel_ms >= kAirThroughPlannedMs);
}

void test_clean_water_fill_ends_on_the_full_reed_before_the_clock() {
    TEST_ASSERT_EQUAL(CleanEnd::None, cleanWaterFillShouldEnd(0, kCleanWaterFillPlannedMs, 0x00));
    TEST_ASSERT_EQUAL(CleanEnd::None,
                      cleanWaterFillShouldEnd(kCleanWaterFillPlannedMs - 1, kCleanWaterFillPlannedMs, 0x07));
    TEST_ASSERT_EQUAL(CleanEnd::Reed, cleanWaterFillShouldEnd(0, kCleanWaterFillPlannedMs, kReservoirReedFull));
    TEST_ASSERT_EQUAL(CleanEnd::Reed,
                      cleanWaterFillShouldEnd(kCleanWaterFillPlannedMs, kCleanWaterFillPlannedMs, 0x0F));
    // Missing the full reed at the 240 s safety limit is a fault Timeout, never Planned.
    TEST_ASSERT_EQUAL(CleanEnd::Timeout,
                      cleanWaterFillShouldEnd(kCleanWaterFillPlannedMs, kCleanWaterFillPlannedMs, 0x00));
    TEST_ASSERT_EQUAL(CleanEnd::Timeout, cleanWaterFillShouldEnd(3000, 3000, 0x07));
}

void test_clean_flush_ends_a_tail_after_the_empty_reed_closes() {
    const uint32_t planned = kCleanFlushPlannedMs;
    // The empty reed never closes — a loom that is not there reads open — so
    // only the clock ends it.
    TEST_ASSERT_EQUAL(CleanEnd::None,    cleanFlushShouldEnd(0, planned, UINT32_MAX));
    TEST_ASSERT_EQUAL(CleanEnd::None,    cleanFlushShouldEnd(planned - 1, planned, UINT32_MAX));
    TEST_ASSERT_EQUAL(CleanEnd::Planned, cleanFlushShouldEnd(planned, planned, UINT32_MAX));
    // Closed from the start — the reservoir was already at its empty mark —
    // the tail alone runs.
    TEST_ASSERT_EQUAL(CleanEnd::None, cleanFlushShouldEnd(kCleanFlushTailMs - 1, planned, 0));
    TEST_ASSERT_EQUAL(CleanEnd::Reed, cleanFlushShouldEnd(kCleanFlushTailMs, planned, 0));
    // Closed at 40 s: the tail runs from there.
    TEST_ASSERT_EQUAL(CleanEnd::None, cleanFlushShouldEnd(40000, planned, 40000));
    TEST_ASSERT_EQUAL(CleanEnd::None, cleanFlushShouldEnd(40000 + kCleanFlushTailMs - 1, planned, 40000));
    TEST_ASSERT_EQUAL(CleanEnd::Reed, cleanFlushShouldEnd(40000 + kCleanFlushTailMs, planned, 40000));
    // The reed wins over the clock when both are due.
    TEST_ASSERT_EQUAL(CleanEnd::Reed, cleanFlushShouldEnd(planned, planned, planned - kCleanFlushTailMs));
    // A tail that would outrun the clock ends on the clock.
    TEST_ASSERT_EQUAL(CleanEnd::Planned, cleanFlushShouldEnd(planned, planned, planned - 1));
}

void test_reservoir_level_is_unknown_until_a_reed_is_seen() {
    ReservoirLevel level;
    TEST_ASSERT_FALSE(level.known());
    TEST_ASSERT_EQUAL_UINT8(kLevelUnknown, level.segments());
    level.observe(0x00, LevelMotion::Rising);
    TEST_ASSERT_EQUAL_UINT8(kLevelUnknown, level.segments());
    level.observe(0x00, LevelMotion::Still);
    TEST_ASSERT_FALSE(level.known());
}

void test_reservoir_level_rises_through_a_fill_and_falls_through_a_draw() {
    ReservoirLevel level;
    // At the empty mark.
    level.observe(0x01, LevelMotion::Still);
    TEST_ASSERT_EQUAL_UINT8(0, level.segments());
    // A fill lifts the float off it: something is in.
    level.observe(0x00, LevelMotion::Rising);
    TEST_ASSERT_EQUAL_UINT8(1, level.segments());
    level.observe(0x00, LevelMotion::Rising);
    TEST_ASSERT_EQUAL_UINT8(1, level.segments());
    level.observe(0x02, LevelMotion::Rising);   // the quarter reed
    TEST_ASSERT_EQUAL_UINT8(1, level.segments());
    level.observe(0x00, LevelMotion::Rising);
    TEST_ASSERT_EQUAL_UINT8(2, level.segments());
    level.observe(0x04, LevelMotion::Rising);   // the half reed
    TEST_ASSERT_EQUAL_UINT8(2, level.segments());
    level.observe(0x00, LevelMotion::Rising);
    TEST_ASSERT_EQUAL_UINT8(3, level.segments());
    level.observe(0x08, LevelMotion::Rising);   // full
    TEST_ASSERT_EQUAL_UINT8(4, level.segments());
    // Idle between: nothing moves.
    level.observe(0x00, LevelMotion::Still);
    TEST_ASSERT_EQUAL_UINT8(4, level.segments());
    // A draw brings it down: below full is three, then each reed passed.
    level.observe(0x08, LevelMotion::Falling);
    level.observe(0x00, LevelMotion::Falling);
    TEST_ASSERT_EQUAL_UINT8(3, level.segments());
    level.observe(0x04, LevelMotion::Falling);
    TEST_ASSERT_EQUAL_UINT8(2, level.segments());
    level.observe(0x00, LevelMotion::Falling);
    TEST_ASSERT_EQUAL_UINT8(2, level.segments());
    level.observe(0x02, LevelMotion::Falling);
    TEST_ASSERT_EQUAL_UINT8(1, level.segments());
    level.observe(0x00, LevelMotion::Falling);
    TEST_ASSERT_EQUAL_UINT8(1, level.segments());
    level.observe(0x01, LevelMotion::Falling);
    TEST_ASSERT_EQUAL_UINT8(0, level.segments());
    TEST_ASSERT_EQUAL_UINT8(0, level.reed());
}

void test_reservoir_level_takes_the_highest_of_two_adjacent_reeds() {
    ReservoirLevel level;
    level.observe(0x06, LevelMotion::Rising);   // quarter and half both closed
    TEST_ASSERT_EQUAL_UINT8(2, level.reed());
    TEST_ASSERT_EQUAL_UINT8(2, level.segments());
    level.observe(0x0C, LevelMotion::Rising);   // half and full
    TEST_ASSERT_EQUAL_UINT8(4, level.segments());
    TEST_ASSERT_EQUAL_UINT8(4 * kServingsPerSegment, kLevelSegments * kServingsPerSegment);
}

void test_clean_cycle_left_sums_the_steps_still_to_come() {
    const uint32_t u = kCleanFunnelPlannedMs, w = kCleanWaterFillPlannedMs, f = kCleanFlushPlannedMs;
    // At the start of the funnel: the whole cycle.
    TEST_ASSERT_EQUAL_UINT32(u + 3 * (w + f), cleanCycleLeftMs(0, 3, 0, u, w, f));
    // At the start of the first water fill.
    TEST_ASSERT_EQUAL_UINT32(3 * (w + f), cleanCycleLeftMs(1, 3, 0, w, w, f));
    // Halfway through the first water fill.
    TEST_ASSERT_EQUAL_UINT32(3 * (w + f) - w / 2, cleanCycleLeftMs(1, 3, w / 2, w, w, f));
    // A water fill that ended early on its reed was given a shorter planned time by the caller.
    TEST_ASSERT_EQUAL_UINT32(f + 2 * (w + f), cleanCycleLeftMs(1, 3, 20000, 20000, w, f));
    // The last flush, 10 s from its planned end.
    TEST_ASSERT_EQUAL_UINT32(10000, cleanCycleLeftMs(6, 3, f - 10000, f, w, f));
    // Past planned, and past the end.
    TEST_ASSERT_EQUAL_UINT32(0, cleanCycleLeftMs(6, 3, f + 1, f, w, f));
    TEST_ASSERT_EQUAL_UINT32(0, cleanCycleLeftMs(7, 3, 0, f, w, f));
    // One round.
    TEST_ASSERT_EQUAL_UINT32(u + w + f, cleanCycleLeftMs(0, 1, 0, u, w, f));
}

void test_clean_timing_is_ordered_and_reads_the_reservoir_as_the_fill_does() {
    const uint32_t reservoir_ms =
        (kCleanReservoirMl * 60000u + kFillSlowestMlMin - 1) / kFillSlowestMlMin;
    TEST_ASSERT_TRUE(kCleanWaterFillPlannedMs >= reservoir_ms);
    TEST_ASSERT_TRUE(kCleanFlushPlannedMs >= reservoir_ms + kCleanFlushTailMs);
    TEST_ASSERT_TRUE(kCleanRounds >= 1);
    TEST_ASSERT_TRUE(kCleanFlushTailMs < kCleanFlushPlannedMs);
    TEST_ASSERT_TRUE(kCleanFlushPlannedMs > kCleanWaterFillPlannedMs);
    TEST_ASSERT_EQUAL_UINT32(kFillReedPeriodMs, kCleanReedPeriodMs);
    TEST_ASSERT_EQUAL_UINT32(kFillParkDwellMs, kCleanSettleMs);
    TEST_ASSERT_EQUAL_HEX8(0x01, kReservoirReedEmpty);
    TEST_ASSERT_EQUAL_HEX8(0x08, kReservoirReedFull);
}

void test_dry_cycle_sweeps_both_channels_in_then_through_without_a_reservoir() {
    TEST_ASSERT_EQUAL_UINT8(4, airSteps(AirMode::Dry));
    TEST_ASSERT_EQUAL(Operation::AirPurgeInA,      airOperation(AirMode::Dry, 0, 0));
    TEST_ASSERT_EQUAL(Operation::AirPurgeThroughA, airOperation(AirMode::Dry, 0, 1));
    TEST_ASSERT_EQUAL(Operation::AirPurgeInB,      airOperation(AirMode::Dry, 0, 2));
    TEST_ASSERT_EQUAL(Operation::AirPurgeThroughB, airOperation(AirMode::Dry, 0, 3));
    // The channel named on a Dry request is not what picks the pump.
    TEST_ASSERT_EQUAL(Operation::AirPurgeInA, airOperation(AirMode::Dry, 1, 0));
    TEST_ASSERT_EQUAL_UINT8(0, airStepChannel(AirMode::Dry, 1, 1));
    TEST_ASSERT_EQUAL_UINT8(1, airStepChannel(AirMode::Dry, 0, 3));
    for (uint8_t i = 0; i < 4; i++) {
        const ActuatorPlan p = canonicalPlan(airOperation(AirMode::Dry, 0, i));
        TEST_ASSERT_TRUE(p.valves & bit(Valve::B));                 // the funnel, open to air
        TEST_ASSERT_FALSE(p.valves & (bit(Valve::E) | bit(Valve::H)));   // no reservoir draw
        TEST_ASSERT_EQUAL_UINT8(i < 2 ? kPumpA : kPumpB, p.flavor_pumps);
        TEST_ASSERT_FALSE(airStepDrawsReservoir(AirMode::Dry, i));
    }
    // Each channel's two steps carry air into its pump through its select and
    // out through both of its outlet valves: In to its reservoir, Through to
    // its flavor tube.
    TEST_ASSERT_TRUE(canonicalPlan(Operation::AirPurgeInA).valves & bit(Valve::C));
    TEST_ASSERT_TRUE(canonicalPlan(Operation::AirPurgeInA).valves & bit(Valve::F));
    TEST_ASSERT_TRUE(canonicalPlan(Operation::AirPurgeThroughA).valves & bit(Valve::G));
}

void test_purge_cycle_airs_one_reservoir_then_draws_it_out() {
    TEST_ASSERT_EQUAL_UINT8(2, airSteps(AirMode::Purge));
    TEST_ASSERT_EQUAL(Operation::AirPurgeInA,  airOperation(AirMode::Purge, 0, 0));
    TEST_ASSERT_EQUAL(Operation::AirPurgeOutA, airOperation(AirMode::Purge, 0, 1));
    TEST_ASSERT_EQUAL(Operation::AirPurgeInB,  airOperation(AirMode::Purge, 1, 0));
    TEST_ASSERT_EQUAL(Operation::AirPurgeOutB, airOperation(AirMode::Purge, 1, 1));
    TEST_ASSERT_EQUAL_UINT8(1, airStepChannel(AirMode::Purge, 1, 0));
    TEST_ASSERT_FALSE(airStepDrawsReservoir(AirMode::Purge, 0));
    TEST_ASSERT_TRUE(airStepDrawsReservoir(AirMode::Purge, 1));
    // Out is the dispense path, so the reservoir's draw is what empties.
    TEST_ASSERT_EQUAL_UINT16(canonicalPlan(Operation::DispenseA).valves,
                             canonicalPlan(Operation::AirPurgeOutA).valves);
}

void test_air_step_times_and_what_is_left() {
    TEST_ASSERT_EQUAL_UINT32(kAirInPlannedMs,      airStepPlannedMs(AirMode::Dry, 0));
    TEST_ASSERT_EQUAL_UINT32(kAirThroughPlannedMs, airStepPlannedMs(AirMode::Dry, 1));
    TEST_ASSERT_EQUAL_UINT32(kAirInPlannedMs,      airStepPlannedMs(AirMode::Purge, 0));
    TEST_ASSERT_EQUAL_UINT32(kAirOutPlannedMs,     airStepPlannedMs(AirMode::Purge, 1));
    TEST_ASSERT_EQUAL_UINT32(kCleanFlushPlannedMs, kAirOutPlannedMs);
    const uint32_t dry = 2 * (kAirInPlannedMs + kAirThroughPlannedMs);
    TEST_ASSERT_EQUAL_UINT32(dry, airCycleLeftMs(AirMode::Dry, 0, 0, kAirInPlannedMs));
    TEST_ASSERT_EQUAL_UINT32(dry - kAirInPlannedMs / 2,
                             airCycleLeftMs(AirMode::Dry, 0, kAirInPlannedMs / 2, kAirInPlannedMs));
    TEST_ASSERT_EQUAL_UINT32(kAirThroughPlannedMs,
                             airCycleLeftMs(AirMode::Dry, 3, 0, kAirThroughPlannedMs));
    TEST_ASSERT_EQUAL_UINT32(0, airCycleLeftMs(AirMode::Dry, 4, 0, kAirThroughPlannedMs));
    TEST_ASSERT_EQUAL_UINT32(kAirInPlannedMs + kAirOutPlannedMs,
                             airCycleLeftMs(AirMode::Purge, 0, 0, kAirInPlannedMs));
    // An Out step that ended early on its reed was given a shorter planned time by the caller.
    TEST_ASSERT_EQUAL_UINT32(5000, airCycleLeftMs(AirMode::Purge, 1, 10000, 15000));
}

void test_clean_wire_contract_has_dedicated_ids_and_exact_layout() {
    TEST_ASSERT_EQUAL_HEX8(0x0F, MSG_CLEAN_START);
    TEST_ASSERT_EQUAL_HEX8(0x5C, MSG_CLEAN_QUERY);
    TEST_ASSERT_EQUAL_HEX8(0x5D, MSG_RESP_CLEAN);
    TEST_ASSERT_EQUAL_HEX8(0x5E, MSG_CLEAN_STOP);
    TEST_ASSERT_EQUAL_UINT32(19, sizeof(CleanStatePayload));
    TEST_ASSERT_EQUAL_UINT8(CLEAN_PHASE_OFF, 0);
    TEST_ASSERT_EQUAL_UINT8(CLEAN_PHASE_RUNNING, 1);
    TEST_ASSERT_EQUAL_UINT8(CLEAN_STEP_WATER_FILL, static_cast<uint8_t>(CleanStep::WaterFill));
    TEST_ASSERT_EQUAL_UINT8(CLEAN_STEP_FLUSH, static_cast<uint8_t>(CleanStep::Flush));
    TEST_ASSERT_EQUAL_UINT8(CLEAN_STEP_FUNNEL, static_cast<uint8_t>(CleanStep::Funnel));
    TEST_ASSERT_TRUE(STATUS_F_CLEANING != STATUS_F_FILLING && STATUS_F_CLEANING != STATUS_F_PRIMING &&
                     STATUS_F_CLEANING != STATUS_F_GAS_TRIP);
}

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_clean_steps_are_the_channels_own_water_fill_and_flush);
    RUN_TEST(test_clean_cycle_opens_on_the_funnel_drawn_through_to_the_faucet);
    RUN_TEST(test_clean_funnel_empties_a_full_funnel_then_draws_the_line_clear);
    RUN_TEST(test_clean_water_fill_ends_on_the_full_reed_before_the_clock);
    RUN_TEST(test_clean_flush_ends_a_tail_after_the_empty_reed_closes);
    RUN_TEST(test_reservoir_level_is_unknown_until_a_reed_is_seen);
    RUN_TEST(test_reservoir_level_rises_through_a_fill_and_falls_through_a_draw);
    RUN_TEST(test_reservoir_level_takes_the_highest_of_two_adjacent_reeds);
    RUN_TEST(test_clean_cycle_left_sums_the_steps_still_to_come);
    RUN_TEST(test_clean_timing_is_ordered_and_reads_the_reservoir_as_the_fill_does);
    RUN_TEST(test_clean_wire_contract_has_dedicated_ids_and_exact_layout);
    RUN_TEST(test_dry_cycle_sweeps_both_channels_in_then_through_without_a_reservoir);
    RUN_TEST(test_purge_cycle_airs_one_reservoir_then_draws_it_out);
    RUN_TEST(test_air_step_times_and_what_is_left);
    RUN_TEST(test_fill_draws_a_bottle_at_the_slowest_rated_head_with_time_to_spare);
    RUN_TEST(test_fill_operation_is_the_channels_own_funnel_path);
    RUN_TEST(test_fill_ends_on_the_full_reed_before_the_clock);
    RUN_TEST(test_fill_ends_at_its_planned_draw_and_not_before);
    RUN_TEST(test_fill_reads_the_reservoir_more_often_than_a_reed_can_be_missed);
    RUN_TEST(test_fill_wire_contract_has_dedicated_ids_and_exact_layout);
    RUN_TEST(test_logical_valve_inventory_is_eleven_bits);
    RUN_TEST(test_canonical_flavor_topology_plans_match_documented_states);
    RUN_TEST(test_carbonator_refill_uses_only_v_k_and_the_refill_pump);
    RUN_TEST(test_plan_validation_rejects_more_than_three_open_valves);
    RUN_TEST(test_plan_validation_rejects_nonexistent_valves);
    RUN_TEST(test_refill_is_forbidden_during_an_existing_dispense_window);
    RUN_TEST(test_one_plan_cannot_request_refill_and_open_a_dispense_window);
    RUN_TEST(test_transition_closes_outgoing_valves_before_opening_incoming_valves);
    RUN_TEST(test_transition_retains_only_shared_valves_during_break_stage);
    RUN_TEST(test_transition_does_not_add_redundant_break_stage);
    RUN_TEST(test_transition_with_unsafe_target_fails_closed);
    RUN_TEST(test_every_valve_mask_transition_is_safe_and_off_before_on);
    RUN_TEST(test_prime_wire_timing_contract_is_500_2000_60000_ms);
    RUN_TEST(test_prime_tick_is_not_stale_at_exact_grace_boundary);
    RUN_TEST(test_regular_prime_ticks_keep_run_alive_until_hard_ceiling);
    RUN_TEST(test_tick_timeout_wins_when_timeout_and_ceiling_are_both_due);
    RUN_TEST(test_expired_prime_cannot_be_revived_by_a_buffered_late_tick);
    RUN_TEST(test_bounded_run_clamps_and_completes_at_its_elapsed_duration);
    RUN_TEST(test_zero_duration_bounded_run_completes_on_first_service);
    RUN_TEST(test_prime_timeout_is_rollover_safe);
    RUN_TEST(test_bounded_completion_is_rollover_safe);
    RUN_TEST(test_prime_session_activation_is_authoritative_and_idempotent);
    RUN_TEST(test_cancelled_activation_token_cannot_resurrect_session);
    RUN_TEST(test_cancel_tombstones_an_activation_that_has_not_arrived);
    RUN_TEST(test_session_replay_window_covers_every_delayed_j9_activation);
    RUN_TEST(test_only_matching_query_renews_current_session_lease);
    RUN_TEST(test_prime_ready_drains_full_j9_queue_without_staling_or_expiring);
    RUN_TEST(test_prime_ready_continuous_news_preserves_snapshot_heartbeat);
    RUN_TEST(test_prime_discovery_queries_get_state_without_renewing_another_lease);
    RUN_TEST(test_prime_revision_changes_precede_queued_news);
    RUN_TEST(test_prime_query_arbitration_leaves_malformed_and_direct_actions_to_dispatch);
    RUN_TEST(test_ratio_session_opens_renews_and_closes);
    RUN_TEST(test_ratio_session_lease_lapses_and_reopens_on_the_next_statement);
    RUN_TEST(test_ratio_session_close_names_its_visit);
    RUN_TEST(test_hold_is_bound_to_session_channel_source_and_press_token);
    RUN_TEST(test_terminal_hold_returns_to_ready_and_rejects_stale_stop);
    RUN_TEST(test_refused_hold_token_cannot_replay_start_or_refusal);
    RUN_TEST(test_stop_before_start_records_terminal_causal_evidence);
    RUN_TEST(test_delayed_start_after_stop_before_start_cannot_run);
    RUN_TEST(test_other_endpoint_cannot_evict_delayed_hold_stop_evidence);
    RUN_TEST(test_hold_token_identity_includes_its_display_source);
    RUN_TEST(test_stale_older_stop_does_not_overwrite_newer_ready_state);
    RUN_TEST(test_front_hold_replay_window_covers_delayed_start_after_stop);
    RUN_TEST(test_faucet_hold_replay_window_covers_delayed_start_after_stop);
    RUN_TEST(test_newer_same_session_revision_supersedes_a_lost_stop_reply);
    RUN_TEST(test_cancel_while_running_stays_off_after_physical_stop_completes);
    RUN_TEST(test_prime_session_lease_is_exact_and_rollover_safe);
    RUN_TEST(test_prime_session_wire_contract_has_dedicated_ids_and_exact_layouts);
    RUN_TEST(test_leak_sample_classification_covers_every_hsm0589_band);
    RUN_TEST(test_leak_monitor_debounces_latches_and_requires_dry_to_clear);
    RUN_TEST(test_leak_monitor_unplugged_reports_sensor_fault_without_tripping);
    RUN_TEST(test_leak_monitor_restore_latch_requires_live_dry_before_clear);
    RUN_TEST(test_protection_wire_contract_has_dedicated_ids_and_exact_layouts);
    RUN_TEST(test_tube_care_idle_timer_rotates_jitter_and_survives_wrap_and_rtc_offline);
    RUN_TEST(test_tube_wear_watch_learns_baseline_flags_over_25_pct_drift_and_resets);
    return UNITY_END();
}
