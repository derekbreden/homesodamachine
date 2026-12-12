import Foundation

@main
@MainActor
enum CompanionChecks {
    static func main() {
        var passed = 0
        var total = 0
        var failures: [String] = []

        func check(_ condition: Bool, _ description: String) {
            total += 1
            if condition {
                passed += 1
            } else {
                failures.append(description)
            }
        }

        runWireCodecChecks(check)
        runSettingRevisionChecks(check)
        runArrheniusAndFreshnessChecks(check)
        runPlainWaterShutterAndCareChecks(check)
        runDemoAndCupProfileChecks(check)
        runGuideline313fStaticChecks(check)

        for failure in failures {
            print("FAIL: \(failure)")
        }
        print("\(passed)/\(total) Companion iOS Swift 6 checks passed")
        if !failures.isEmpty {
            exit(1)
        }
    }
}

// MARK: - 1. Wire Codec Round-Trip, Firmware Byte Vectors & CRC Rejection

@MainActor
private func runWireCodecChecks(_ check: (Bool, String) -> Void) {
    // Standard CRC-16/CCITT-FALSE vector ("123456789" -> 0x29B1)
    let stdBytes = Array("123456789".utf8)
    check(
        CompanionWire.crc16Ccitt(stdBytes) == 0x29B1,
        "CRC-16/CCITT-FALSE matches firmware polynomial 0x1021 / init 0xFFFF"
    )

    // 1. PourAuthFrame byte-for-byte match against C++ wire_protocol.cpp (including 0x7E/0x7D escaping)
    let pa = PourAuthFrame(
        leaseId: 0x7E7D_7E01,
        issuedAtMs: 0x1234_5678,
        ttlMs: CompanionConstants.authTtlMs,
        verdict: .authorizePour,
        trap: .none,
        isDrinkwareProb: 0.964,
        uncertaintyPct: 7.25,
        estimatedWaterMl: 240.0,
        cupMultiplier: 1.050,
        tapFlowMlPerSec: 43.70,
        streamActive: true,
        handHoldingVessel: true,
        bareHandOnly: false,
        alreadyFlavored: false,
        foamDetected: true,
        modeCCandidate: false
    )
    let paPayload = CompanionWire.packPourAuth(pa)
    let expectedPaPayload: [UInt8] = [
        0x01, 0x7E, 0x7D, 0x7E, 0x78, 0x56, 0x34, 0x12,
        0xDC, 0x05, 0x01, 0x00, 0x13, 0xC4, 0x03, 0xD5,
        0x02, 0x60, 0x09, 0x1A, 0x04, 0x12, 0x11,
    ]
    let expectedPaWire: [UInt8] = [
        0x7E, 0x01, 0x10, 0x07, 0x17, 0x00, 0x01, 0x7D,
        0x5E, 0x7D, 0x5D, 0x7D, 0x5E, 0x78, 0x56, 0x34,
        0x12, 0xDC, 0x05, 0x01, 0x00, 0x13, 0xC4, 0x03,
        0xD5, 0x02, 0x60, 0x09, 0x1A, 0x04, 0x12, 0x11,
        0x36, 0x97, 0x7E,
    ]
    let paWire = CompanionWire.encodeFrame(type: .pourAuthLease, seq: 7, payload: paPayload)
    check(paPayload == expectedPaPayload, "PourAuth payload matches C++ firmware byte-for-byte")
    check(paWire == expectedPaWire, "PourAuth HDLC+CRC16 frame (with 0x7E/0x7D escaping) matches C++ byte-for-byte")

    var dec = CompanionFrameDecoder()
    let paDecoded = dec.feed(bytes: paWire ?? [])
    check(paDecoded.count == 1 && paDecoded[0].type == .pourAuthLease && paDecoded[0].seq == 7,
          "PourAuth HDLC frame decodes cleanly with zero CRC errors")
    let paUnpacked = paDecoded.first.flatMap { CompanionWire.unpackPourAuth($0.payload) }
    check(
        paUnpacked?.leaseId == 0x7E7D_7E01
            && paUnpacked?.streamActive == true
            && paUnpacked?.handHoldingVessel == true
            && paUnpacked?.foamDetected == true
            && abs((paUnpacked?.cupMultiplier ?? 0) - 1.050) < 0.002,
        "PourAuth round-trips leaseId, flags, and scaled floats accurately"
    )

    // 2. TelemetryFrame byte-for-byte match against C++ wire_protocol.cpp
    let telem = TelemetryFrame(
        uptimeMs: 987_654,
        activeChannel: .flavorB,
        operatingMode: .modeBOfflineScale,
        dosingState: .pouring,
        lastStopReason: .none,
        flags: CompanionWire.telemFlagTrayAttached
            | CompanionWire.telemFlagHwSafetyOk
            | CompanionWire.telemFlagBottleAOk
            | CompanionWire.telemFlagBottleBOk,
        doseMlX100: 1_553,
        scaleMassGX10: -125,
        bayTempCX100: 2_415,
        v12Mv: 12_040,
        bottleAPct: 82,
        bottleBPct: 47,
        freshnessA: .amberNudge,
        freshnessB: .fresh
    )
    let telemWire = CompanionWire.encodeFrame(type: .telemetry, seq: 1, payload: CompanionWire.packTelemetry(telem))
    let expectedTelemWire: [UInt8] = [
        0x7E, 0x01, 0x11, 0x01, 0x17, 0x00, 0x06, 0x12,
        0x0F, 0x00, 0x02, 0x02, 0x01, 0x00, 0x1D, 0x11,
        0x06, 0x83, 0xFF, 0xFF, 0xFF, 0x6F, 0x09, 0x08,
        0x2F, 0x52, 0x2F, 0x01, 0x00, 0x5D, 0x81, 0x7E,
    ]
    check(telemWire == expectedTelemWire, "Telemetry HDLC+CRC16 frame matches C++ firmware byte-for-byte")
    let telemDecoded = dec.feed(bytes: telemWire ?? []).first.flatMap { CompanionWire.unpackTelemetry($0.payload) }
    check(telemDecoded == telem && telemDecoded?.scaleMassGX10 == -125,
          "Telemetry round-trips signed scale mass, bay temp, bottle %, and alerts")

    // 3. PrivacyStatusFrame byte-for-byte match
    let priv = PrivacyStatusFrame(
        shutterClosed: true,
        cm4Powered: false,
        camStreaming: false,
        cloudPaused: false,
        zdrZeroBytesOk: true,
        ramRingCount: 10,
        wakeCounter: 412
    )
    let privWire = CompanionWire.encodeFrame(type: .privacyStatus, seq: 2, payload: CompanionWire.packPrivacyStatus(priv))
    let expectedPrivWire: [UInt8] = [
        0x7E, 0x01, 0x12, 0x02, 0x0A, 0x00, 0x01, 0x00,
        0x00, 0x00, 0x01, 0x0A, 0x9C, 0x01, 0x00, 0x00,
        0x58, 0x95, 0x7E,
    ]
    check(privWire == expectedPrivWire, "PrivacyStatus HDLC+CRC16 frame matches C++ firmware byte-for-byte")
    check(dec.feed(bytes: privWire ?? []).first.flatMap { CompanionWire.unpackPrivacyStatus($0.payload) } == priv,
          "PrivacyStatus frame round-trips identically")

    // 4. SettingSetIfFrame + SettingAckFrame byte-for-byte match
    let setIf = SettingSetIfFrame(
        key: .flavorNameA,
        expectedRevision: (3 << 32) | 17,
        value: .text("Diet Mtn Dew")
    )
    let setIfWire = CompanionWire.encodeFrame(type: .settingSetIf, seq: 3, payload: CompanionWire.packSettingSetIf(setIf))
    let expectedSetIfWire: [UInt8] = [
        0x7E, 0x01, 0x13, 0x03, 0x16, 0x00, 0x05, 0x11,
        0x00, 0x00, 0x00, 0x03, 0x00, 0x00, 0x00, 0x0C,
        0x44, 0x69, 0x65, 0x74, 0x20, 0x4D, 0x74, 0x6E,
        0x20, 0x44, 0x65, 0x77, 0xFF, 0x53, 0x7E,
    ]
    check(setIfWire == expectedSetIfWire, "SettingSetIf HDLC+CRC16 frame matches C++ firmware byte-for-byte")
    check(dec.feed(bytes: setIfWire ?? []).first.flatMap { CompanionWire.unpackSettingSetIf($0.payload) } == setIf,
          "SettingSetIf frame round-trips 64-bit revision and UTF-8 bytes")

    let setAck = SettingAckFrame(
        key: .flavorNameA,
        result: .conflict,
        currentRevision: (3 << 32) | 18,
        value: .text("Pepsi Zero")
    )
    let setAckWire = CompanionWire.encodeFrame(type: .settingAck, seq: 4, payload: CompanionWire.packSettingAck(setAck))
    let expectedSetAckWire: [UInt8] = [
        0x7E, 0x01, 0x14, 0x04, 0x15, 0x00, 0x05, 0x01,
        0x12, 0x00, 0x00, 0x00, 0x03, 0x00, 0x00, 0x00,
        0x0A, 0x50, 0x65, 0x70, 0x73, 0x69, 0x20, 0x5A,
        0x65, 0x72, 0x6F, 0x7F, 0x72, 0x7E,
    ]
    check(setAckWire == expectedSetAckWire, "SettingAck HDLC+CRC16 frame matches C++ firmware byte-for-byte")
    check(dec.feed(bytes: setAckWire ?? []).first.flatMap { CompanionWire.unpackSettingAck($0.payload) } == setAck,
          "SettingAck frame round-trips Conflict result and authoritative snapshot")

    // 5. DisplayState, DisplayInput, CareCommand byte-for-byte match
    let dispState = DisplayStateFrame(
        screen: .privacyClosed,
        activeChannel: .plainWater,
        bottlePct: 64,
        pourMlX10: 132,
        targetMlX10: 150,
        freshnessAlert: .amberNudge,
        flags: 0x05,
        label: "PRIVACY CLOSED"
    )
    let dispWire = CompanionWire.encodeFrame(type: .displayState, seq: 5, payload: CompanionWire.packDisplayState(dispState))
    let expectedDispWire: [UInt8] = [
        0x7E, 0x01, 0x15, 0x05, 0x21, 0x00, 0x05, 0x01,
        0x40, 0x84, 0x00, 0x96, 0x00, 0x01, 0x05, 0x50,
        0x52, 0x49, 0x56, 0x41, 0x43, 0x59, 0x20, 0x43,
        0x4C, 0x4F, 0x53, 0x45, 0x44, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x78,
        0x98, 0x7E,
    ]
    check(dispWire == expectedDispWire, "DisplayState HDLC+CRC16 frame matches C++ firmware byte-for-byte")
    check(dec.feed(bytes: dispWire ?? []).first.flatMap { CompanionWire.unpackDisplayState($0.payload) } == dispState,
          "DisplayState frame round-trips screen and NUL-padded label")

    let dispIn = DisplayInputFrame(event: .confirmModeC, param: 12)
    let dispInWire = CompanionWire.encodeFrame(type: .displayInput, seq: 6, payload: CompanionWire.packDisplayInput(dispIn))
    check(dispInWire == [0x7E, 0x01, 0x16, 0x06, 0x02, 0x00, 0x02, 0x0C, 0xC9, 0x59, 0x7E],
          "DisplayInput HDLC+CRC16 frame matches C++ firmware byte-for-byte")
    check(dec.feed(bytes: dispInWire ?? []).first.flatMap { CompanionWire.unpackDisplayInput($0.payload) } == dispIn,
          "DisplayInput frame round-trips identically")

    let careCmd = CareCommandFrame(op: .rinseStart, channel: .b, bleProximityVerified: true)
    let careWire = CompanionWire.encodeFrame(type: .careCommand, seq: 8, payload: CompanionWire.packCareCommand(careCmd))
    check(careWire == [0x7E, 0x01, 0x17, 0x08, 0x03, 0x00, 0x00, 0x01, 0x01, 0x52, 0x98, 0x7E],
          "CareCommand HDLC+CRC16 frame matches C++ firmware byte-for-byte")
    check(dec.feed(bytes: careWire ?? []).first.flatMap { CompanionWire.unpackCareCommand($0.payload) } == careCmd,
          "CareCommand frame round-trips identically")

    // 6. CRC corruption rejection + immediate stream resync + back-to-back single-0x7E + abort + invalid enums
    var corrupt = privWire!
    corrupt[corrupt.count / 2] ^= 0x04
    var errDec = CompanionFrameDecoder()
    check(errDec.feed(bytes: corrupt).isEmpty && errDec.crcErrors == 1,
          "Single-bit payload corruption is rejected with crcErrors == 1")
    let resynced = errDec.feed(bytes: careWire!)
    check(resynced.count == 1 && resynced[0].seq == 8,
          "FrameDecoder resyncs immediately onto the next valid frame after CRC failure")

    // Back-to-back single-0x7E delimiter
    let combined = dispInWire! + Array(careWire!.dropFirst())
    let backToBack = errDec.feed(bytes: combined)
    check(backToBack.count == 2 && backToBack[0].seq == 6 && backToBack[1].seq == 8,
          "Back-to-back HDLC frames sharing a single 0x7E flag decode cleanly")

    // HDLC abort (0x7D 0x7E) & truncated & oversized
    let badBefore = errDec.malformedFrames
    check(errDec.feed(bytes: [0x7E, 0x01, 0x10, 0x7D, 0x7E]).isEmpty && errDec.malformedFrames == badBefore + 1,
          "HDLC abort sequence (0x7D 0x7E) increments malformedFrames")
    check(errDec.feed(bytes: [0x7E, 0x01, 0x10, 0x00, 0x7E]).isEmpty && errDec.malformedFrames == badBefore + 2,
          "Truncated frame shorter than header+CRC is rejected cleanly")
    check(CompanionWire.encodeFrame(type: .telemetry, seq: 1, payload: Array(repeating: 0, count: 129)) == nil,
          "Payload exceeding 128 bytes is rejected cleanly")
    var badAuthPayload = Array(repeating: UInt8(0), count: 23)
    badAuthPayload[10] = 99
    check(CompanionWire.unpackPourAuth(badAuthPayload) == nil,
          "Invalid CloudVerdict enum byte is rejected")
    check(CompanionWire.unpackCareCommand([99, 0, 1]) == nil && CompanionWire.unpackCareCommand([0, 2, 1]) == nil,
          "Invalid CareOp or PumpChannel enum bytes are rejected")

    // Boundary float packing (NaN, negative, overflow, +inf) matches C++ wire_protocol.cpp byte-for-byte
    let paBoundary = PourAuthFrame(
        leaseId: 0,
        issuedAtMs: 0,
        ttlMs: 0,
        verdict: .none,
        trap: .none,
        isDrinkwareProb: Float.nan,
        uncertaintyPct: -1.0,
        estimatedWaterMl: 99_999.0,
        cupMultiplier: 0.0,
        tapFlowMlPerSec: Float.infinity
    )
    let expectedBoundaryPayload: [UInt8] = [
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0xFF, 0xFF, 0x00, 0x00, 0x00, 0x00,
    ]
    check(CompanionWire.packPourAuth(paBoundary) == expectedBoundaryPayload,
          "PourAuth non-finite/negative/overflow float clamping matches C++ wire_protocol.cpp byte-for-byte")
}

// MARK: - 2. SettingRevision (SET_IF) Conflict, ABA Protection & Rebase

@MainActor
private func runSettingRevisionChecks(_ check: (Bool, String) -> Void) {
    var auth = CompanionSettingAuthority(bootEpoch: 0)
    let storageFail = auth.setIf(key: .activeChannel, expectedRevision: 1, value: .uint8(1))
    check(storageFail.result == .storageError && storageFail.revision == 0,
          "Unavailable boot epoch (0) reports storageError and zero stamp")

    auth.begin(bootEpoch: 4)
    let initial = auth.snapshot(for: .mixRatioA)
    check(initial.revision == CompanionSettingAuthority.makeRevision(epoch: 4, counter: 1) && initial.value.uint8Value == 20,
          "Boot epoch packs cleanly into upper 32 bits of opaque SettingRevision")

    // Out-of-range check
    let badLow = auth.setIf(key: .mixRatioA, expectedRevision: initial.revision, value: .uint8(5))
    let badHigh = auth.setIf(key: .mixRatioA, expectedRevision: initial.revision, value: .uint8(31))
    check(badLow.result == .outOfRange && badHigh.result == .outOfRange,
          "Out-of-range mix ratios (5, 31) are rejected without advancing revision")

    // ABA protection: equal-value write still advances revision!
    let sameWrite = auth.setIf(key: .mixRatioA, expectedRevision: initial.revision, value: .uint8(20))
    check(sameWrite.result == .ok && sameWrite.revision != initial.revision,
          "Equal-byte write advances SettingRevision to expose ABA conflicts")

    // Edit session conflict + Use mine rebase + Keep machine's setting
    let machine = CompanionDemoMachine()
    let baseSnap = machine.authority.snapshot(for: .activeChannel)
    var session = CompanionEditSession(
        machineId: machine.machineId,
        base: baseSnap,
        desired: .uint8(ActiveChannel.flavorB.rawValue)
    )
    machine.editStore.upsert(session)

    // Physical front button changes Flavor A -> Plain Water, advancing machine revision
    let physicalNext = machine.simulatePhysicalFrontButtonTap()
    check(physicalNext == .plainWater, "Physical front button cycles Flavor A -> Plain Water")

    // Stale SET_IF using captured base revision hits Conflict
    let tok1 = session.beginWrite()
    let conflictAck = machine.sendSettingSetIf(
        key: .activeChannel,
        expectedRevision: session.base.revision,
        value: session.desired
    )
    session.applyReply(conflictAck.snapshot, token: tok1)
    machine.editStore.upsert(session)
    check(conflictAck.result == .conflict && session.hasConflict,
          "Stale SET_IF after physical button tap yields Conflict preserving desired edit")

    // Stale write token cannot clobber a newer write
    let staleAccepted = session.applyReply(
        CompanionSettingSnapshot(key: .activeChannel, result: .ok, revision: 999, value: .uint8(2)),
        token: UUID()
    )
    check(!staleAccepted && session.hasConflict, "Stale write token cannot overwrite active conflict")

    // Use mine rebases to machine's current revision and succeeds cleanly
    let resolved = machine.resolveConflictUseMine(for: .activeChannel)
    let resolvedAccepted: Bool
    if case .accepted(let snap)? = resolved?.phase {
        resolvedAccepted = snap.value.uint8Value == ActiveChannel.flavorB.rawValue
    } else {
        resolvedAccepted = false
    }
    check(resolvedAccepted && machine.activeChannel == .flavorB,
          "Use mine rebases expected revision onto authoritative stamp and applies Flavor B")

    // Keep machine's setting restores authoritative value
    let beforeLocal = machine.authority.snapshot(for: .activeChannel)
    var secondSession = CompanionEditSession(
        machineId: machine.machineId,
        base: beforeLocal,
        desired: .uint8(ActiveChannel.flavorA.rawValue)
    )
    _ = machine.simulatePhysicalFrontButtonTap() // Flavor B -> Flavor A locally (even equal bytes -> conflict!)
    let tok2 = secondSession.beginWrite()
    let abaAck = machine.sendSettingSetIf(
        key: .activeChannel,
        expectedRevision: secondSession.base.revision,
        value: secondSession.desired
    )
    secondSession.applyReply(abaAck.snapshot, token: tok2)
    machine.editStore.upsert(secondSession)
    check(abaAck.result == .conflict,
          "Matching desired bytes with stale revision still produces Conflict (never inferred from equal bytes)")
    let kept = machine.resolveConflictKeepMachine(for: .activeChannel)
    check(kept != nil && machine.editStore.session(machineId: machine.machineId, setting: .activeChannel) == nil,
          "Keep machine's setting adopts machine snapshot and clears draft")
}

// MARK: - 3. Arrhenius Pepsi Zero Sugar Parity (4 / 23 / 28 C) & Diet Mtn Dew Thresholds

@MainActor
private func runArrheniusAndFreshnessChecks(_ check: (Bool, String) -> Void) {
    // Exact double-precision match against C++ bottle_lifecycle.cpp pepsiZeroArrheniusFactor()
    let k4 = BottleFreshnessStatus.pepsiZeroArrheniusFactor(bayTempC: 4.0)
    let k23 = BottleFreshnessStatus.pepsiZeroArrheniusFactor(bayTempC: 23.0)
    let k28 = BottleFreshnessStatus.pepsiZeroArrheniusFactor(bayTempC: 28.0)
    let kColdClamp = BottleFreshnessStatus.pepsiZeroArrheniusFactor(bayTempC: -5.0)
    let kHotClamp = BottleFreshnessStatus.pepsiZeroArrheniusFactor(bayTempC: 80.0)

    check(abs(k4 - 0.124508063751654) < 1e-12, "Arrhenius factor at 4 C matches C++ firmware to 1e-12 (~0.1245x)")
    check(abs(k23 - 1.000000000000000) < 1e-12, "Arrhenius factor at 23 C reference is exactly 1.0")
    check(abs(k28 - 1.656266404116470) < 1e-12, "Arrhenius factor at 28 C matches C++ firmware to 1e-12 (~1.6563x)")
    check(abs(kColdClamp - 0.077387957774366) < 1e-12 && abs(kHotClamp - 29.228576939444697) < 1e-12,
          "Arrhenius clamping at [0 C, 60 C] matches C++ firmware verbatim")

    // Pepsi Zero Sugar soak comparison at 4 C (fridge), 23 C (nominal), and 28 C (warm kitchen)
    var pz4 = BottleFreshnessStatus(flavor: .pepsiZeroSugar)
    var pz23 = BottleFreshnessStatus(flavor: .pepsiZeroSugar)
    var pz28 = BottleFreshnessStatus(flavor: .pepsiZeroSugar)

    pz4.advance(dtSec: 14 * CompanionConstants.secondsPerDay, bayTempC: 4.0)
    pz23.advance(dtSec: 14 * CompanionConstants.secondsPerDay, bayTempC: 23.0)
    pz28.advance(dtSec: 14 * CompanionConstants.secondsPerDay, bayTempC: 28.0)
    check(pz4.alert == .fresh && pz23.alert == .fresh && pz28.alert == .amberNudge,
          "At Day 14: Pepsi Zero is Fresh at 4 C & 23 C, but hits AmberNudge at 28 C (~23.2 equiv-days)")
    check(abs(pz28.degreeCHours - (28.0 * 14.0 * 24.0)) < 1e-6,
          "Cumulative degree-C-hours integrates LM75A temperature * hours accurately")

    pz4.advance(dtSec: 8 * CompanionConstants.secondsPerDay, bayTempC: 4.0)
    pz23.advance(dtSec: 8 * CompanionConstants.secondsPerDay, bayTempC: 23.0)
    pz28.advance(dtSec: 8 * CompanionConstants.secondsPerDay, bayTempC: 28.0)
    check(pz4.alert == .fresh && pz23.alert == .amberNudge && pz28.alert == .swapRecommended,
          "At Day 22: 4 C still Fresh (~2.7 equiv-d), 23 C AmberNudge, 28 C SwapRecommended (>35 equiv-d)")

    pz23.advance(dtSec: 13 * CompanionConstants.secondsPerDay, bayTempC: 23.0)
    check(pz23.alert == .swapRecommended, "At Day 35 @ 23 C: Pepsi Zero reaches SwapRecommended")

    // Diet Mountain Dew 14 d amber / 21 d swap thresholds (honest disclosure, zero lockout)
    var dmd = BottleFreshnessStatus(flavor: .dietMountainDew)
    dmd.advance(dtSec: 13 * CompanionConstants.secondsPerDay, bayTempC: 23.0)
    check(dmd.alert == .fresh, "Diet Mtn Dew is Fresh at Day 13")
    dmd.advance(dtSec: 1 * CompanionConstants.secondsPerDay, bayTempC: 23.0)
    check(dmd.alert == .amberNudge, "Diet Mtn Dew triggers AmberNudge at Day 14")
    dmd.advance(dtSec: 7 * CompanionConstants.secondsPerDay, bayTempC: 23.0)
    check(dmd.alert == .swapRecommended, "Diet Mtn Dew triggers SwapRecommended at Day 21")

    // Diet Pepsi 60 d & Full-Sugar 7 d rinse reminder & remaining mL floor
    var dp = BottleFreshnessStatus(flavor: .dietPepsi)
    var sugar = BottleFreshnessStatus(flavor: .fullSugarSyrup)
    dp.recordDispense(ml: 380.0)
    check(abs(dp.remainingMl - 60.0) < 0.01 && dp.remainingPct == 14 && dp.lowBottle && !dp.emptyBottle,
          "Remaining mL tracking flags lowBottle at <=15% (60/440 mL -> 14%)")
    dp.recordDispense(ml: 56.0)
    check(dp.emptyBottle, "Empty bottle floor triggers at <=5 mL remaining")

    dp.advance(dtSec: 7 * CompanionConstants.secondsPerDay, bayTempC: 23.0)
    sugar.advance(dtSec: 7 * CompanionConstants.secondsPerDay, bayTempC: 23.0)
    check(dp.alert == .fresh && sugar.alert == .rinseReminder && sugar.rinseDue,
          "Day 7 triggers Full-Sugar weekly 6.0 s Cup Rinse reminder while Diet Pepsi remains Fresh")
    dp.advance(dtSec: 53 * CompanionConstants.secondsPerDay, bayTempC: 23.0)
    check(dp.alert == .amberNudge, "Diet Pepsi triggers freshness check at Day 60")
}

// MARK: - 4. Plain Water, Shutter-Closed & BLE-Proximity Care Guarantees

@MainActor
private func runPlainWaterShutterAndCareChecks(_ check: (Bool, String) -> Void) {
    // Plain Water bypass guarantees
    check(
        ActiveChannel.plainWater.isPlainWaterBypass
            && ActiveChannel.plainWater.guaranteesZeroConcentrateDose
            && ActiveChannel.plainWater.pumpChannel == .none,
        "Plain Water maps to PumpChannel.none and guarantees 0.00 mL concentrate"
    )
    check(
        ActiveChannel.flavorA.next == .plainWater
            && ActiveChannel.plainWater.next == .flavorB
            && ActiveChannel.flavorB.next == .flavorA,
        "Front tactile cycle order is Flavor A -> Plain Water -> Flavor B -> Flavor A"
    )

    // Physical Privacy Shutter hardware guarantees
    let forcedClosed = PrivacyHardwareState(
        shutterClosed: true,
        cm4Powered: true,      // even if requested true, hardware AND gate forces 5V_CM4 = 0.0 V
        camStreaming: true,    // impossible with shutter closed
        cloudPaused: false,
        zdrZeroBytesOk: true,
        ramRingCount: 4,
        wakeCounter: 100
    )
    check(
        !forcedClosed.cm4Powered
            && forcedClosed.effectiveCm4RailVolts == 0.0
            && !forcedClosed.camStreaming
            && !forcedClosed.camEnableLedLit
            && !forcedClosed.opticalDosingActive,
        "Physical shutter closed guarantees 5V_CM4 = 0.0 V, CAM_EN LED off, and cameras dead"
    )
    check(
        forcedClosed.offlineButtonReady && forcedClosed.offlineScaleReady(trayAttached: true),
        "Offline Mode D button and Countertop Scale Mode remain available with shutter closed"
    )

    // Demo machine shutter & transport guarantees
    let machine = CompanionDemoMachine()
    check(machine.visibleLocalThumbnails.count == 4, "Demo seeds local-RAM pour audit thumbnails over local/demo transport")
    machine.transport = .cloudRelay
    check(machine.visibleLocalThumbnails.isEmpty,
          "Cloud Relay never exposes local-RAM thumbnails (strict 0 B Cloud ZDR)")
    check(machine.startCupRinse(channel: .a) == .bleProximityRequired,
          "Cup Rinse is strictly refused over Cloud Relay without BLE proximity")
    machine.transport = .localWifi
    check(machine.startCupRinse(channel: .a) == .bleProximityRequired,
          "Cup Rinse is strictly refused over Local Wi-Fi without BLE proximity")
    check(!machine.visibleLocalThumbnails.isEmpty,
          "Local Wi-Fi LAN can view volatile CM4 RAM audit thumbnails")

    machine.transport = .ble
    check(machine.startCupRinse(channel: .a) == .started,
          "Cup Rinse starts cleanly when BLE proximity is verified")
    check(CompanionConstants.rinseMaxMs < CompanionConstants.hwWatchdogCeilingMs,
          "6.0 s Cup Rinse stays safely inside frozen 6.5 s ATtiny202 hardware ceiling")
    machine.completeCupRinse()
    check(machine.activeCareRun?.active == false, "Completing Cup Rinse releases Care navigation lock")

    // Detaching Scale Tray enforces 0.000 V dead-rail pogo
    machine.setTrayAttached(false)
    check(machine.pogoState == .detached && !machine.trayAttached,
          "Detaching Scale Tray transitions pogo interface to 0.000 V dead-rail")

    // Closing physical shutter wipes volatile CM4 RAM thumbnails
    machine.togglePhysicalPrivacyShutter(closed: true)
    check(machine.privacy.effectiveCm4RailVolts == 0.0 && machine.ramThumbnails.isEmpty,
          "Closing physical privacy shutter cuts 5V_CM4 = 0.0 V and wipes volatile CM4 RAM thumbnails")

    // Completing Cup Rinse or Swap while physical shutter is closed MUST stay in offline mode (never vision!)
    check(machine.startCupRinse(channel: .a) == .started,
          "Cup Rinse still runs over BLE while physical shutter is closed")
    machine.completeCupRinse()
    check(machine.operatingMode == .modeDOfflineButton,
          "Completing Cup Rinse with shutter closed & tray detached stays in Mode D offline (never re-enables vision)")

    // Software Cloud Pause also drops operating mode out of vision immediately
    machine.togglePhysicalPrivacyShutter(closed: false)
    machine.setTrayAttached(true)
    check(machine.operatingMode == .modeBVisionScale, "Re-opening shutter with tray attached restores Mode B-Magic")
    _ = machine.setCloudPaused(true)
    check(machine.operatingMode == .modeBOfflineScale && !machine.privacy.cm4Powered,
          "Enabling Cloud Pause immediately shifts operatingMode to offline Mode B-Basic and cuts CM4 power")
}

// MARK: - 5. Demo Parity (-demoPage) & Cup Profiles

@MainActor
private func runDemoAndCupProfileChecks(_ check: (Bool, String) -> Void) {
    check(HardwareKind.companion.rawValue == 3 && HardwareKind.companion.label == "Companion",
          "HardwareKind.companion extends MachineModel rawValues (0,1,2 -> 3)")

    let yeti = CupProfile.dereksNavyYeti20oz
    check(
        yeti.id == "dereks_navy_yeti_20oz"
            && yeti.tareGrams == 342.0
            && yeti.capacityMl == 591.0
            && yeti.rimHeightMm == 174.0
            && yeti.mouthDiameterMm == 88.0
            && yeti.preferredChannel == .flavorA
            && abs(yeti.strengthMultiplier - 1.05) < 1e-6,
        "Derek's 20 oz Navy Yeti profile matches companion/ai/cup_profiles.py verbatim"
    )

    // Verify every -demoPage route constructs cleanly
    for page in CompanionDemoPage.allCases {
        let seeded = CompanionDemoMachine.demo(for: page)
        let telem = seeded.buildTelemetryFrame()
        let encoded = CompanionWire.encodeFrame(type: .telemetry, seq: 1, payload: CompanionWire.packTelemetry(telem))
        check(encoded != nil, "Demo page '\(page.rawValue)' produces valid telemetry wire frame")
    }

    let shutterDemo = CompanionDemoMachine.demo(for: .shutterClosed)
    check(shutterDemo.privacy.shutterClosed && shutterDemo.activeChannel == .plainWater,
          "companion-shutter-closed demo seeds closed shutter and Plain Water bypass")

    let remoteCareDemo = CompanionDemoMachine.demo(for: .careRemote)
    check(!remoteCareDemo.transport.isBleProximityVerified && remoteCareDemo.startCupRinse(channel: .a) == .bleProximityRequired,
          "companion-care-remote demo enforces BLE proximity lockout")
}

// MARK: - 6. Static App Store Guideline 3.1.3(f) Enforcement across CompanionViews/

@MainActor
private func runGuideline313fStaticChecks(_ check: (Bool, String) -> Void) {
    let thisFile = URL(fileURLWithPath: #filePath)
    let viewsDir = thisFile
        .deletingLastPathComponent() // Tests/
        .deletingLastPathComponent() // companion/ios/
        .appendingPathComponent("Sources/CompanionViews", isDirectory: true)

    let fm = FileManager.default
    guard let entries = try? fm.contentsOfDirectory(at: viewsDir, includingPropertiesForKeys: nil) else {
        check(false, "CompanionViews directory must exist for Guideline 3.1.3(f) static audit")
        return
    }

    let swiftFiles = entries.filter { $0.pathExtension == "swift" }.sorted { $0.lastPathComponent < $1.lastPathComponent }
    check(swiftFiles.count >= 5, "Guideline 3.1.3(f) audit scanned all \(swiftFiles.count) SwiftUI view files")

    let prohibitedPatterns: [(pattern: String, reason: String)] = [
        ("stripe", "Stripe brand or checkout reference"),
        ("checkout", "External checkout reference"),
        ("http://", "External HTTP link"),
        ("https://", "External HTTPS link"),
        ("openurl", "External URL opener"),
        ("link(", "SwiftUI external Link control"),
        ("$15", "Subscription monthly price"),
        ("$150", "Subscription annual price"),
        ("$129", "Factory swap price"),
        ("$699", "Hardware price"),
        ("$949", "Hardware price"),
        ("subscribe", "Subscription CTA"),
        ("upgrade now", "External upgrade CTA"),
        ("buy now", "Purchase CTA"),
        ("purchase", "Purchase wording"),
        ("billing", "Billing wording"),
        ("pay now", "Payment CTA"),
        ("pricing", "Pricing table reference"),
    ]

    for fileURL in swiftFiles {
        guard let source = try? String(contentsOf: fileURL, encoding: .utf8) else {
            check(false, "Unable to read \(fileURL.lastPathComponent)")
            continue
        }
        let lowered = source.lowercased()
        var violations: [String] = []
        for rule in prohibitedPatterns {
            if lowered.contains(rule.pattern) {
                violations.append("\(rule.pattern) (\(rule.reason))")
            }
        }
        check(
            violations.isEmpty,
            "Guideline 3.1.3(f) clean in \(fileURL.lastPathComponent)"
                + (violations.isEmpty ? "" : " — FOUND: \(violations.joined(separator: ", "))")
        )
    }

    // Also audit all user-facing MagicPlanStatus strings from CompanionCore (rendered directly by CompanionMagicPlanView)
    let corePlanStrings: [String] = [
        MagicPlanStatus.Tier.founderEdition.title,
        MagicPlanStatus.Tier.magicActive.title,
        MagicPlanStatus.Tier.offlineFreeForever.title,
        MagicPlanStatus(
            unitSerial: "C011",
            tier: .founderEdition,
            memberSince: Date(),
            coverageStart: Date(),
            coverageEnd: Date(),
            years4To10FactorySwapEligible: true
        ).coverageTitle,
        MagicPlanStatus(
            unitSerial: "C011",
            tier: .offlineFreeForever,
            memberSince: nil,
            coverageStart: Date(),
            coverageEnd: Date(),
            years4To10FactorySwapEligible: false
        ).coverageTitle,
    ] + MagicPlanStatus.offlineCapabilities + MagicPlanStatus.magicCapabilities
    let joinedPlanStrings = corePlanStrings.joined(separator: "\n").lowercased()
    var coreViolations: [String] = []
    for rule in prohibitedPatterns {
        if joinedPlanStrings.contains(rule.pattern) {
            coreViolations.append("\(rule.pattern) (\(rule.reason))")
        }
    }
    check(
        coreViolations.isEmpty,
        "Guideline 3.1.3(f) clean across all MagicPlanStatus model strings"
            + (coreViolations.isEmpty ? "" : " — FOUND: \(coreViolations.joined(separator: ", "))")
    )
}
