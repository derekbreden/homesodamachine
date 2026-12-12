import Foundation

// Exact byte-for-byte Swift 6 mirror of:
//   companion/firmware/lib/companion_policy/wire_protocol.h
//   companion/firmware/lib/companion_policy/wire_protocol.cpp
//
// Physical framing: HDLC flag 0x7E / escape 0x7D (XOR 0x20) + CRC-16/CCITT-FALSE
// over [ver(1), type(1), seq(1), len_lo(1), len_hi(1), payload(0..128), crc_lo(1), crc_hi(1)].

public nonisolated enum CompanionWire {
    public static let protoVersion: UInt8 = 1
    public static let hdlcFlag: UInt8 = 0x7E
    public static let hdlcEscape: UInt8 = 0x7D
    public static let hdlcEscapeMask: UInt8 = 0x20
    public static let headerBytes: Int = 5
    public static let crcBytes: Int = 2
    public static let maxPayloadBytes: Int = 128
    public static let maxRawFrame: Int = headerBytes + maxPayloadBytes + crcBytes
    public static let maxEncodedFrame: Int = (maxRawFrame * 2) + 2

    public static let authFlagStreamActive: UInt8 = 1 << 0
    public static let authFlagHandHoldingVessel: UInt8 = 1 << 1
    public static let authFlagBareHandOnly: UInt8 = 1 << 2
    public static let authFlagAlreadyFlavored: UInt8 = 1 << 3
    public static let authFlagFoamDetected: UInt8 = 1 << 4
    public static let authFlagModeCCandidate: UInt8 = 1 << 5

    public static let telemFlagTrayAttached: UInt8 = 1 << 0
    public static let telemFlagShutterClosed: UInt8 = 1 << 1
    public static let telemFlagBottleAOk: UInt8 = 1 << 2
    public static let telemFlagBottleBOk: UInt8 = 1 << 3
    public static let telemFlagHwSafetyOk: UInt8 = 1 << 4
    public static let telemFlagPogoFault: UInt8 = 1 << 5
    public static let telemFlagV12Fault: UInt8 = 1 << 6
    public static let telemFlagBleConnected: UInt8 = 1 << 7

    /// CRC-16/CCITT-FALSE (polynomial 0x1021, initial value 0xFFFF, no reflection, no final XOR).
    public static func crc16Ccitt(_ data: [UInt8]) -> UInt16 {
        var crc: UInt16 = 0xFFFF
        for byte in data {
            crc ^= UInt16(byte) << 8
            for _ in 0..<8 {
                if (crc & 0x8000) != 0 {
                    crc = (crc << 1) ^ 0x1021
                } else {
                    crc = crc << 1
                }
            }
        }
        return crc
    }

    public static func encodeFrame(
        type: CompanionMsgType,
        seq: UInt8,
        payload: [UInt8]
    ) -> [UInt8]? {
        guard payload.count <= maxPayloadBytes else { return nil }

        var raw = [UInt8]()
        raw.reserveCapacity(headerBytes + payload.count + crcBytes)
        raw.append(protoVersion)
        raw.append(type.rawValue)
        raw.append(seq)
        appendU16(UInt16(payload.count), to: &raw)
        raw.append(contentsOf: payload)

        let crc = crc16Ccitt(raw)
        appendU16(crc, to: &raw)

        var encoded = [UInt8]()
        encoded.reserveCapacity(raw.count + 8)
        encoded.append(hdlcFlag)
        for byte in raw {
            if byte == hdlcFlag || byte == hdlcEscape {
                encoded.append(hdlcEscape)
                encoded.append(byte ^ hdlcEscapeMask)
            } else {
                encoded.append(byte)
            }
        }
        encoded.append(hdlcFlag)
        return encoded
    }

    // MARK: - Typed Payload Pack / Unpack Helpers

    public static func packPourAuth(_ frame: PourAuthFrame) -> [UInt8] {
        var out = [UInt8]()
        out.reserveCapacity(23)

        var flags: UInt8 = 0
        if frame.streamActive { flags |= authFlagStreamActive }
        if frame.handHoldingVessel { flags |= authFlagHandHoldingVessel }
        if frame.bareHandOnly { flags |= authFlagBareHandOnly }
        if frame.alreadyFlavored { flags |= authFlagAlreadyFlavored }
        if frame.foamDetected { flags |= authFlagFoamDetected }
        if frame.modeCCandidate { flags |= authFlagModeCCandidate }

        appendU32(frame.leaseId, to: &out)
        appendU32(frame.issuedAtMs, to: &out)
        appendU16(frame.ttlMs, to: &out)
        out.append(frame.verdict.rawValue)
        out.append(frame.trap.rawValue)
        out.append(flags)
        appendU16(floatToScaledU16(frame.isDrinkwareProb, scale: 1_000.0), to: &out)
        appendU16(floatToScaledU16(frame.uncertaintyPct, scale: 100.0), to: &out)
        appendU16(floatToScaledU16(frame.estimatedWaterMl, scale: 10.0), to: &out)
        appendU16(floatToScaledU16(frame.cupMultiplier, scale: 1_000.0), to: &out)
        appendU16(floatToScaledU16(frame.tapFlowMlPerSec, scale: 100.0), to: &out)
        return out
    }

    public static func unpackPourAuth(_ payload: [UInt8]) -> PourAuthFrame? {
        guard payload.count == 23,
              let verdict = CloudVerdict(rawValue: payload[10]),
              let trap = TrapKind(rawValue: payload[11]) else { return nil }
        let flags = payload[12]
        return PourAuthFrame(
            leaseId: readU32(payload, at: 0),
            issuedAtMs: readU32(payload, at: 4),
            ttlMs: readU16(payload, at: 8),
            verdict: verdict,
            trap: trap,
            isDrinkwareProb: Float(readU16(payload, at: 13)) * 0.001,
            uncertaintyPct: Float(readU16(payload, at: 15)) * 0.01,
            estimatedWaterMl: Float(readU16(payload, at: 17)) * 0.1,
            cupMultiplier: Float(readU16(payload, at: 19)) * 0.001,
            tapFlowMlPerSec: Float(readU16(payload, at: 21)) * 0.01,
            streamActive: (flags & authFlagStreamActive) != 0,
            handHoldingVessel: (flags & authFlagHandHoldingVessel) != 0,
            bareHandOnly: (flags & authFlagBareHandOnly) != 0,
            alreadyFlavored: (flags & authFlagAlreadyFlavored) != 0,
            foamDetected: (flags & authFlagFoamDetected) != 0,
            modeCCandidate: (flags & authFlagModeCCandidate) != 0
        )
    }

    public static func packTelemetry(_ frame: TelemetryFrame) -> [UInt8] {
        var out = [UInt8]()
        out.reserveCapacity(23)
        appendU32(frame.uptimeMs, to: &out)
        out.append(frame.activeChannel.rawValue)
        out.append(frame.operatingMode.rawValue)
        out.append(frame.dosingState.rawValue)
        out.append(frame.lastStopReason.rawValue)
        out.append(frame.flags)
        appendU16(frame.doseMlX100, to: &out)
        appendU32(UInt32(bitPattern: frame.scaleMassGX10), to: &out)
        appendU16(UInt16(bitPattern: frame.bayTempCX100), to: &out)
        appendU16(frame.v12Mv, to: &out)
        out.append(frame.bottleAPct)
        out.append(frame.bottleBPct)
        out.append(frame.freshnessA.rawValue)
        out.append(frame.freshnessB.rawValue)
        return out
    }

    public static func unpackTelemetry(_ payload: [UInt8]) -> TelemetryFrame? {
        guard payload.count == 23,
              let activeChannel = ActiveChannel(rawValue: payload[4]),
              let operatingMode = OperatingMode(rawValue: payload[5]),
              let dosingState = DosingState(rawValue: payload[6]),
              let lastStopReason = StopReason(rawValue: payload[7]),
              let freshnessA = FreshnessAlert(rawValue: payload[21]),
              let freshnessB = FreshnessAlert(rawValue: payload[22]) else { return nil }
        return TelemetryFrame(
            uptimeMs: readU32(payload, at: 0),
            activeChannel: activeChannel,
            operatingMode: operatingMode,
            dosingState: dosingState,
            lastStopReason: lastStopReason,
            flags: payload[8],
            doseMlX100: readU16(payload, at: 9),
            scaleMassGX10: Int32(bitPattern: readU32(payload, at: 11)),
            bayTempCX100: Int16(bitPattern: readU16(payload, at: 15)),
            v12Mv: readU16(payload, at: 17),
            bottleAPct: payload[19],
            bottleBPct: payload[20],
            freshnessA: freshnessA,
            freshnessB: freshnessB
        )
    }

    public static func packPrivacyStatus(_ frame: PrivacyStatusFrame) -> [UInt8] {
        var out = [UInt8]()
        out.reserveCapacity(10)
        out.append(frame.shutterClosed ? 1 : 0)
        out.append(frame.cm4Powered ? 1 : 0)
        out.append(frame.camStreaming ? 1 : 0)
        out.append(frame.cloudPaused ? 1 : 0)
        out.append(frame.zdrZeroBytesOk ? 1 : 0)
        out.append(frame.ramRingCount)
        appendU32(frame.wakeCounter, to: &out)
        return out
    }

    public static func unpackPrivacyStatus(_ payload: [UInt8]) -> PrivacyStatusFrame? {
        guard payload.count == 10 else { return nil }
        return PrivacyStatusFrame(
            shutterClosed: payload[0] != 0,
            cm4Powered: payload[1] != 0,
            camStreaming: payload[2] != 0,
            cloudPaused: payload[3] != 0,
            zdrZeroBytesOk: payload[4] != 0,
            ramRingCount: payload[5],
            wakeCounter: readU32(payload, at: 6)
        )
    }

    public static func packSettingSetIf(_ frame: SettingSetIfFrame) -> [UInt8] {
        let clamped = Array(frame.value.bytes.prefix(CompanionConstants.settingValueMax))
        var out = [UInt8]()
        out.reserveCapacity(10 + clamped.count)
        out.append(frame.key.rawValue)
        appendU64(frame.expectedRevision, to: &out)
        out.append(UInt8(clamped.count))
        out.append(contentsOf: clamped)
        return out
    }

    public static func unpackSettingSetIf(_ payload: [UInt8]) -> SettingSetIfFrame? {
        guard payload.count >= 10,
              let key = CompanionSettingKey(rawValue: payload[0]) else { return nil }
        let vlen = Int(payload[9])
        guard vlen <= CompanionConstants.settingValueMax,
              payload.count == 10 + vlen else { return nil }
        return SettingSetIfFrame(
            key: key,
            expectedRevision: readU64(payload, at: 1),
            value: CompanionSettingValue(bytes: Array(payload[10..<(10 + vlen)]))
        )
    }

    public static func packSettingAck(_ frame: SettingAckFrame) -> [UInt8] {
        let clamped = Array(frame.value.bytes.prefix(CompanionConstants.settingValueMax))
        var out = [UInt8]()
        out.reserveCapacity(11 + clamped.count)
        out.append(frame.key.rawValue)
        out.append(frame.result.rawValue)
        appendU64(frame.currentRevision, to: &out)
        out.append(UInt8(clamped.count))
        out.append(contentsOf: clamped)
        return out
    }

    public static func unpackSettingAck(_ payload: [UInt8]) -> SettingAckFrame? {
        guard payload.count >= 11,
              let key = CompanionSettingKey(rawValue: payload[0]),
              let result = CompanionSettingResult(rawValue: payload[1]) else { return nil }
        let vlen = Int(payload[10])
        guard vlen <= CompanionConstants.settingValueMax,
              payload.count == 11 + vlen else { return nil }
        return SettingAckFrame(
            key: key,
            result: result,
            currentRevision: readU64(payload, at: 2),
            value: CompanionSettingValue(bytes: Array(payload[11..<(11 + vlen)]))
        )
    }

    public static func packDisplayState(_ frame: DisplayStateFrame) -> [UInt8] {
        var out = [UInt8]()
        out.reserveCapacity(33)
        out.append(frame.screen.rawValue)
        out.append(frame.activeChannel.rawValue)
        out.append(frame.bottlePct)
        appendU16(frame.pourMlX10, to: &out)
        appendU16(frame.targetMlX10, to: &out)
        out.append(frame.freshnessAlert.rawValue)
        out.append(frame.flags)
        var labelBytes = Array(frame.label.utf8.prefix(23))
        if labelBytes.count < 24 {
            labelBytes.append(contentsOf: repeatElement(0, count: 24 - labelBytes.count))
        }
        out.append(contentsOf: labelBytes)
        return out
    }

    public static func unpackDisplayState(_ payload: [UInt8]) -> DisplayStateFrame? {
        guard payload.count == 33,
              let screen = DisplayScreen(rawValue: payload[0]),
              let activeChannel = ActiveChannel(rawValue: payload[1]),
              let freshness = FreshnessAlert(rawValue: payload[7]) else { return nil }
        var rawLabel = Array(payload[9..<33])
        rawLabel[23] = 0
        let nulIdx = rawLabel.firstIndex(of: 0) ?? 23
        let label = String(bytes: rawLabel[0..<nulIdx], encoding: .utf8) ?? ""
        return DisplayStateFrame(
            screen: screen,
            activeChannel: activeChannel,
            bottlePct: payload[2],
            pourMlX10: readU16(payload, at: 3),
            targetMlX10: readU16(payload, at: 5),
            freshnessAlert: freshness,
            flags: payload[8],
            label: label
        )
    }

    public static func packDisplayInput(_ frame: DisplayInputFrame) -> [UInt8] {
        [frame.event.rawValue, frame.param]
    }

    public static func unpackDisplayInput(_ payload: [UInt8]) -> DisplayInputFrame? {
        guard payload.count == 2,
              let event = DisplayEvent(rawValue: payload[0]) else { return nil }
        return DisplayInputFrame(event: event, param: payload[1])
    }

    public static func packCareCommand(_ frame: CareCommandFrame) -> [UInt8] {
        [frame.op.rawValue, frame.channel.rawValue, frame.bleProximityVerified ? 1 : 0]
    }

    public static func unpackCareCommand(_ payload: [UInt8]) -> CareCommandFrame? {
        guard payload.count == 3,
              let op = CareOp(rawValue: payload[0]),
              let channel = PumpChannel(rawValue: payload[1]) else { return nil }
        return CareCommandFrame(
            op: op,
            channel: channel,
            bleProximityVerified: payload[2] != 0
        )
    }

    // MARK: - Little-Endian Helpers

    private static func appendU16(_ value: UInt16, to out: inout [UInt8]) {
        out.append(UInt8(value & 0xFF))
        out.append(UInt8((value >> 8) & 0xFF))
    }

    private static func appendU32(_ value: UInt32, to out: inout [UInt8]) {
        out.append(UInt8(value & 0xFF))
        out.append(UInt8((value >> 8) & 0xFF))
        out.append(UInt8((value >> 16) & 0xFF))
        out.append(UInt8((value >> 24) & 0xFF))
    }

    private static func appendU64(_ value: UInt64, to out: inout [UInt8]) {
        for shift in 0..<8 {
            out.append(UInt8((value >> (shift * 8)) & 0xFF))
        }
    }

    private static func readU16(_ buf: [UInt8], at offset: Int) -> UInt16 {
        UInt16(buf[offset]) | (UInt16(buf[offset + 1]) << 8)
    }

    private static func readU32(_ buf: [UInt8], at offset: Int) -> UInt32 {
        UInt32(buf[offset])
            | (UInt32(buf[offset + 1]) << 8)
            | (UInt32(buf[offset + 2]) << 16)
            | (UInt32(buf[offset + 3]) << 24)
    }

    private static func readU64(_ buf: [UInt8], at offset: Int) -> UInt64 {
        var result: UInt64 = 0
        for shift in 0..<8 {
            result |= UInt64(buf[offset + shift]) << (shift * 8)
        }
        return result
    }

    private static func floatToScaledU16(_ value: Float, scale: Float) -> UInt16 {
        guard value.isFinite, value > 0 else { return 0 }
        let scaled = value * scale + 0.5
        guard scaled.isFinite, scaled < 65_535.0 else { return 65_535 }
        return UInt16(scaled)
    }
}

// MARK: - Wire Enums & Frames

public nonisolated enum CompanionMsgType: UInt8, Codable, Hashable, Sendable {
    case pourAuthLease = 0x10
    case telemetry = 0x11
    case privacyStatus = 0x12
    case settingSetIf = 0x13
    case settingAck = 0x14
    case displayState = 0x15
    case displayInput = 0x16
    case careCommand = 0x17
}

public nonisolated enum DisplayScreen: UInt8, Codable, Hashable, Sendable {
    case flavorA = 0
    case plainWater = 1
    case flavorB = 2
    case pouring = 3
    case bottleSwap = 4
    case privacyClosed = 5
    case trustAsk = 6
    case rinseProgress = 7
    case fault = 8
}

public nonisolated enum DisplayEvent: UInt8, Codable, Hashable, Sendable {
    case tapCycle = 0
    case selectChannel = 1
    case confirmModeC = 2
    case approveTrust = 3
    case declineTrust = 4
    case manualHoldStart = 5
    case manualHoldStop = 6
    case presetShot = 7
}

public nonisolated enum CareOp: UInt8, Codable, Hashable, Sendable {
    case rinseStart = 0
    case rinseStop = 1
    case swapConfirm = 2
    case scaleTare = 3
}

public nonisolated struct PourAuthFrame: Equatable, Sendable {
    public var leaseId: UInt32
    public var issuedAtMs: UInt32
    public var ttlMs: UInt16
    public var verdict: CloudVerdict
    public var trap: TrapKind
    public var isDrinkwareProb: Float
    public var uncertaintyPct: Float
    public var estimatedWaterMl: Float
    public var cupMultiplier: Float
    public var tapFlowMlPerSec: Float
    public var streamActive: Bool
    public var handHoldingVessel: Bool
    public var bareHandOnly: Bool
    public var alreadyFlavored: Bool
    public var foamDetected: Bool
    public var modeCCandidate: Bool

    public init(
        leaseId: UInt32 = 0,
        issuedAtMs: UInt32 = 0,
        ttlMs: UInt16 = CompanionConstants.authTtlMs,
        verdict: CloudVerdict = .none,
        trap: TrapKind = .none,
        isDrinkwareProb: Float = 0,
        uncertaintyPct: Float = 100,
        estimatedWaterMl: Float = 0,
        cupMultiplier: Float = 1.0,
        tapFlowMlPerSec: Float = CompanionConstants.defaultTapFlowMlPerSec,
        streamActive: Bool = false,
        handHoldingVessel: Bool = false,
        bareHandOnly: Bool = false,
        alreadyFlavored: Bool = false,
        foamDetected: Bool = false,
        modeCCandidate: Bool = false
    ) {
        self.leaseId = leaseId
        self.issuedAtMs = issuedAtMs
        self.ttlMs = ttlMs
        self.verdict = verdict
        self.trap = trap
        self.isDrinkwareProb = isDrinkwareProb
        self.uncertaintyPct = uncertaintyPct
        self.estimatedWaterMl = estimatedWaterMl
        self.cupMultiplier = cupMultiplier
        self.tapFlowMlPerSec = tapFlowMlPerSec
        self.streamActive = streamActive
        self.handHoldingVessel = handHoldingVessel
        self.bareHandOnly = bareHandOnly
        self.alreadyFlavored = alreadyFlavored
        self.foamDetected = foamDetected
        self.modeCCandidate = modeCCandidate
    }
}

public nonisolated struct TelemetryFrame: Equatable, Sendable {
    public var uptimeMs: UInt32
    public var activeChannel: ActiveChannel
    public var operatingMode: OperatingMode
    public var dosingState: DosingState
    public var lastStopReason: StopReason
    public var flags: UInt8
    public var doseMlX100: UInt16
    public var scaleMassGX10: Int32
    public var bayTempCX100: Int16
    public var v12Mv: UInt16
    public var bottleAPct: UInt8
    public var bottleBPct: UInt8
    public var freshnessA: FreshnessAlert
    public var freshnessB: FreshnessAlert

    public init(
        uptimeMs: UInt32 = 0,
        activeChannel: ActiveChannel = .flavorA,
        operatingMode: OperatingMode = .idle,
        dosingState: DosingState = .idle,
        lastStopReason: StopReason = .none,
        flags: UInt8 = 0,
        doseMlX100: UInt16 = 0,
        scaleMassGX10: Int32 = 0,
        bayTempCX100: Int16 = 2300,
        v12Mv: UInt16 = CompanionConstants.v12NominalMv,
        bottleAPct: UInt8 = 100,
        bottleBPct: UInt8 = 100,
        freshnessA: FreshnessAlert = .fresh,
        freshnessB: FreshnessAlert = .fresh
    ) {
        self.uptimeMs = uptimeMs
        self.activeChannel = activeChannel
        self.operatingMode = operatingMode
        self.dosingState = dosingState
        self.lastStopReason = lastStopReason
        self.flags = flags
        self.doseMlX100 = doseMlX100
        self.scaleMassGX10 = scaleMassGX10
        self.bayTempCX100 = bayTempCX100
        self.v12Mv = v12Mv
        self.bottleAPct = bottleAPct
        self.bottleBPct = bottleBPct
        self.freshnessA = freshnessA
        self.freshnessB = freshnessB
    }

    public var trayAttached: Bool { (flags & CompanionWire.telemFlagTrayAttached) != 0 }
    public var shutterClosed: Bool { (flags & CompanionWire.telemFlagShutterClosed) != 0 }
    public var bottleAOk: Bool { (flags & CompanionWire.telemFlagBottleAOk) != 0 }
    public var bottleBOk: Bool { (flags & CompanionWire.telemFlagBottleBOk) != 0 }
    public var hwSafetyOk: Bool { (flags & CompanionWire.telemFlagHwSafetyOk) != 0 }
    public var pogoFault: Bool { (flags & CompanionWire.telemFlagPogoFault) != 0 }
    public var v12Fault: Bool { (flags & CompanionWire.telemFlagV12Fault) != 0 }
    public var bleConnected: Bool { (flags & CompanionWire.telemFlagBleConnected) != 0 }
}

public nonisolated struct PrivacyStatusFrame: Equatable, Sendable {
    public var shutterClosed: Bool
    public var cm4Powered: Bool
    public var camStreaming: Bool
    public var cloudPaused: Bool
    public var zdrZeroBytesOk: Bool
    public var ramRingCount: UInt8
    public var wakeCounter: UInt32

    public init(
        shutterClosed: Bool = false,
        cm4Powered: Bool = true,
        camStreaming: Bool = false,
        cloudPaused: Bool = false,
        zdrZeroBytesOk: Bool = true,
        ramRingCount: UInt8 = 0,
        wakeCounter: UInt32 = 0
    ) {
        self.shutterClosed = shutterClosed
        self.cm4Powered = cm4Powered
        self.camStreaming = camStreaming
        self.cloudPaused = cloudPaused
        self.zdrZeroBytesOk = zdrZeroBytesOk
        self.ramRingCount = ramRingCount
        self.wakeCounter = wakeCounter
    }

    public var hardwareState: PrivacyHardwareState {
        PrivacyHardwareState(
            shutterClosed: shutterClosed,
            cm4Powered: cm4Powered,
            camStreaming: camStreaming,
            cloudPaused: cloudPaused,
            zdrZeroBytesOk: zdrZeroBytesOk,
            ramRingCount: ramRingCount,
            wakeCounter: wakeCounter
        )
    }
}

public nonisolated struct SettingSetIfFrame: Equatable, Sendable {
    public var key: CompanionSettingKey
    public var expectedRevision: SettingRevision
    public var value: CompanionSettingValue

    public init(
        key: CompanionSettingKey,
        expectedRevision: SettingRevision,
        value: CompanionSettingValue
    ) {
        self.key = key
        self.expectedRevision = expectedRevision
        self.value = value
    }
}

public nonisolated struct SettingAckFrame: Equatable, Sendable {
    public var key: CompanionSettingKey
    public var result: CompanionSettingResult
    public var currentRevision: SettingRevision
    public var value: CompanionSettingValue

    public init(
        key: CompanionSettingKey,
        result: CompanionSettingResult,
        currentRevision: SettingRevision,
        value: CompanionSettingValue
    ) {
        self.key = key
        self.result = result
        self.currentRevision = currentRevision
        self.value = value
    }

    public var snapshot: CompanionSettingSnapshot {
        CompanionSettingSnapshot(
            key: key,
            result: result,
            revision: currentRevision,
            value: value
        )
    }
}

public nonisolated struct DisplayStateFrame: Equatable, Sendable {
    public var screen: DisplayScreen
    public var activeChannel: ActiveChannel
    public var bottlePct: UInt8
    public var pourMlX10: UInt16
    public var targetMlX10: UInt16
    public var freshnessAlert: FreshnessAlert
    public var flags: UInt8
    public var label: String

    public init(
        screen: DisplayScreen = .flavorA,
        activeChannel: ActiveChannel = .flavorA,
        bottlePct: UInt8 = 100,
        pourMlX10: UInt16 = 0,
        targetMlX10: UInt16 = 0,
        freshnessAlert: FreshnessAlert = .fresh,
        flags: UInt8 = 0,
        label: String = ""
    ) {
        self.screen = screen
        self.activeChannel = activeChannel
        self.bottlePct = bottlePct
        self.pourMlX10 = pourMlX10
        self.targetMlX10 = targetMlX10
        self.freshnessAlert = freshnessAlert
        self.flags = flags
        self.label = label
    }
}

public nonisolated struct DisplayInputFrame: Equatable, Sendable {
    public var event: DisplayEvent
    public var param: UInt8

    public init(event: DisplayEvent, param: UInt8 = 0) {
        self.event = event
        self.param = param
    }
}

public nonisolated struct CareCommandFrame: Equatable, Sendable {
    public var op: CareOp
    public var channel: PumpChannel
    public var bleProximityVerified: Bool

    public init(op: CareOp, channel: PumpChannel, bleProximityVerified: Bool) {
        self.op = op
        self.channel = channel
        self.bleProximityVerified = bleProximityVerified
    }
}

public nonisolated struct DecodedCompanionFrame: Equatable, Sendable {
    public let version: UInt8
    public let type: CompanionMsgType
    public let seq: UInt8
    public let payload: [UInt8]
}

/// Stateful byte-by-byte HDLC+CRC16 stream decoder mirroring `wire::FrameDecoder`.
public nonisolated struct CompanionFrameDecoder: Sendable {
    private var inFrame = false
    private var escaped = false
    private var buf: [UInt8] = []
    public private(set) var crcErrors: UInt32 = 0
    public private(set) var malformedFrames: UInt32 = 0

    public init() {
        buf.reserveCapacity(CompanionWire.maxRawFrame)
    }

    public mutating func reset() {
        inFrame = false
        escaped = false
        buf.removeAll(keepingCapacity: true)
    }

    /// Feeds one UART/BLE byte. Returns a CRC-verified frame when a closing flag completes one.
    public mutating func feed(_ rawByte: UInt8) -> DecodedCompanionFrame? {
        if rawByte == CompanionWire.hdlcFlag {
            if !inFrame {
                inFrame = true
                escaped = false
                buf.removeAll(keepingCapacity: true)
                return nil
            }
            if escaped {
                // HDLC abort sequence (0x7D immediately followed by 0x7E).
                malformedFrames &+= 1
                buf.removeAll(keepingCapacity: true)
                escaped = false
                return nil
            }
            if buf.isEmpty {
                escaped = false
                return nil
            }

            let frame = buf
            buf.removeAll(keepingCapacity: true)
            escaped = false

            guard frame.count >= CompanionWire.headerBytes + CompanionWire.crcBytes else {
                malformedFrames &+= 1
                return nil
            }

            let payloadLen = Int(UInt16(frame[3]) | (UInt16(frame[4]) << 8))
            guard payloadLen <= CompanionWire.maxPayloadBytes,
                  frame.count == CompanionWire.headerBytes + payloadLen + CompanionWire.crcBytes else {
                malformedFrames &+= 1
                return nil
            }

            let bodyLen = CompanionWire.headerBytes + payloadLen
            let wantCrc = UInt16(frame[bodyLen]) | (UInt16(frame[bodyLen + 1]) << 8)
            let gotCrc = CompanionWire.crc16Ccitt(Array(frame[0..<bodyLen]))
            if wantCrc != gotCrc {
                crcErrors &+= 1
                return nil
            }

            guard frame[0] == CompanionWire.protoVersion,
                  let msgType = CompanionMsgType(rawValue: frame[1]) else {
                malformedFrames &+= 1
                return nil
            }

            return DecodedCompanionFrame(
                version: frame[0],
                type: msgType,
                seq: frame[2],
                payload: Array(frame[CompanionWire.headerBytes..<bodyLen])
            )
        }

        guard inFrame else { return nil }

        var byte = rawByte
        if escaped {
            byte ^= CompanionWire.hdlcEscapeMask
            escaped = false
        } else if byte == CompanionWire.hdlcEscape {
            escaped = true
            return nil
        }

        if buf.count >= CompanionWire.maxRawFrame {
            malformedFrames &+= 1
            inFrame = false
            escaped = false
            buf.removeAll(keepingCapacity: true)
            return nil
        }

        buf.append(byte)
        return nil
    }

    public mutating func feed(bytes: [UInt8]) -> [DecodedCompanionFrame] {
        var frames: [DecodedCompanionFrame] = []
        for byte in bytes {
            if let decoded = feed(byte) {
                frames.append(decoded)
            }
        }
        return frames
    }
}
