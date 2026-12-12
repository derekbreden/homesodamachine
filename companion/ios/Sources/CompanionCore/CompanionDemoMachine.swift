import Foundation
import Observation

// Full interactive Demo state for Home Soda Machine Companion matching
// `ios/SodaMachine/SodaMachine/BLE/DemoMachine.swift` conventions.
// Every Companion screen, SET_IF conflict, BLE-gated Care workflow, shutter
// kill-rail event, and `-demoPage` preview route runs offline with zero hardware.

public nonisolated enum CompanionDemoPage: String, CaseIterable, Sendable {
    case machine = "companion-machine"
    case shutterClosed = "companion-shutter-closed"
    case care = "companion-care"
    case careRemote = "companion-care-remote"
    case rinseA = "companion-rinse-a"
    case swapA = "companion-swap-a"
    case tapCalibration = "companion-tap-cal"
    case scaleCheck = "companion-scale"
    case privacy = "companion-privacy"
    case magicPlan = "companion-magic"
    case cupProfiles = "companion-cups"
}

public nonisolated enum CompanionCareKind: String, Codable, Hashable, Sendable {
    case swapAndPrime
    case cupRinse
    case tapCalibration
    case scaleCheck
}

public nonisolated struct CompanionCareRun: Equatable, Sendable {
    public var kind: CompanionCareKind
    public var channel: PumpChannel
    public var maintenancePhase: MaintenanceAction
    public var progress: Double
    public var stepSummary: String
    public var active: Bool
    public var completedNote: String?

    public init(
        kind: CompanionCareKind,
        channel: PumpChannel = .none,
        maintenancePhase: MaintenanceAction = .none,
        progress: Double = 0,
        stepSummary: String,
        active: Bool = true,
        completedNote: String? = nil
    ) {
        self.kind = kind
        self.channel = channel
        self.maintenancePhase = maintenancePhase
        self.progress = progress
        self.stepSummary = stepSummary
        self.active = active
        self.completedNote = completedNote
    }
}

@Observable
public final class CompanionDemoMachine {
    public let machineId: String
    public let hardwareKind: HardwareKind = .companion
    public var unitSerial: String
    public var isDemo: Bool
    public var transport: CompanionTransport

    public var authority: CompanionSettingAuthority
    public let editStore: CompanionEditStore

    public var flavorA: CompanionFlavor
    public var flavorB: CompanionFlavor
    public var activeChannel: ActiveChannel
    public var operatingMode: OperatingMode
    public var dosingState: DosingState
    public var lastStopReason: StopReason

    public var trayAttached: Bool
    public var pogoState: PogoState
    public var scaleMassGrams: Double
    public var bayTempC: Float
    public var v12Mv: UInt16
    public var hwSafetyOk: Bool
    public var calibratedTapFlowMlPerSec: Double

    public var privacy: PrivacyHardwareState
    public var magicPlan: MagicPlanStatus
    public var cupProfiles: [CupProfile]
    public var ramThumbnails: [PourAuditThumbnail]
    public var activeCareRun: CompanionCareRun?
    public var lastCareError: String?
    public var trustAsk: CompanionTrustAsk?
    public var lastUpdatedAt: Date

    private var wireSequence: UInt8 = 1

    public init(
        machineId: String = "companion-demo-c011",
        unitSerial: String = "C011",
        isDemo: Bool = true,
        transport: CompanionTransport = .demo,
        now: Date = Date()
    ) {
        self.machineId = machineId
        self.unitSerial = unitSerial
        self.isDemo = isDemo
        self.transport = transport
        self.authority = CompanionSettingAuthority(bootEpoch: 1)
        self.editStore = CompanionEditStore()

        var freshA = BottleFreshnessStatus(
            flavor: .dietMountainDew,
            doorClosed: true,
            remainingMl: 360.8
        )
        freshA.advance(dtSec: 6 * CompanionConstants.secondsPerDay, bayTempC: 23.2)

        var freshB = BottleFreshnessStatus(
            flavor: .pepsiZeroSugar,
            doorClosed: true,
            remainingMl: 206.8
        )
        freshB.advance(dtSec: 12 * CompanionConstants.secondsPerDay, bayTempC: 23.2)

        self.flavorA = CompanionFlavor(channel: .a, customName: "Diet Mtn Dew", mixRatio: 20, freshness: freshA)
        self.flavorB = CompanionFlavor(channel: .b, customName: "Pepsi Zero", mixRatio: 20, freshness: freshB)
        self.activeChannel = .flavorA
        self.operatingMode = .modeBVisionScale
        self.dosingState = .idle
        self.lastStopReason = .none

        self.trayAttached = true
        self.pogoState = .powered
        self.scaleMassGrams = 342.0
        self.bayTempC = 23.2
        self.v12Mv = 12_040
        self.hwSafetyOk = true
        self.calibratedTapFlowMlPerSec = Double(CompanionConstants.defaultTapFlowMlPerSec)

        let seededThumbnails = Self.seedLocalRamThumbnails(now: now)
        self.ramThumbnails = seededThumbnails
        self.privacy = PrivacyHardwareState(
            shutterClosed: false,
            cm4Powered: true,
            camStreaming: false,
            cloudPaused: false,
            zdrZeroBytesOk: true,
            ramRingCount: UInt8(seededThumbnails.count),
            wakeCounter: 412
        )

        let cal = Calendar(identifier: .gregorian)
        let start = cal.date(from: DateComponents(year: 2026, month: 11, day: 1)) ?? now
        let end = cal.date(byAdding: .year, value: 3, to: start) ?? now
        self.magicPlan = MagicPlanStatus(
            unitSerial: unitSerial,
            tier: .founderEdition,
            memberSince: start,
            coverageStart: start,
            coverageEnd: end,
            years4To10FactorySwapEligible: true
        )

        self.cupProfiles = CupProfile.defaults
        self.activeCareRun = nil
        self.lastCareError = nil
        self.trustAsk = nil
        self.lastUpdatedAt = now
    }

    /// Factory seeding deterministic `-demoPage` states matching `EXPERIENCE_COMPANION.md`.
    public static func demo(for page: CompanionDemoPage, now: Date = Date()) -> CompanionDemoMachine {
        let m = CompanionDemoMachine(now: now)
        switch page {
        case .machine, .privacy, .magicPlan, .cupProfiles, .care:
            break
        case .shutterClosed:
            m.togglePhysicalPrivacyShutter(closed: true)
            _ = m.authority.setLocal(key: .activeChannel, value: .uint8(ActiveChannel.plainWater.rawValue))
            m.activeChannel = .plainWater
        case .careRemote:
            m.transport = .cloudRelay
        case .rinseA:
            _ = m.startCupRinse(channel: .a)
            m.activeCareRun?.progress = 0.55
            m.activeCareRun?.stepSummary = "Flushing warm water through Bay A (3.3 s of 6.0 s · stays inside 6.5 s hardware cap)."
        case .swapA:
            _ = m.startSwapAndPrime(channel: .a)
        case .tapCalibration:
            _ = m.startTapCalibration()
        case .scaleCheck:
            m.activeCareRun = CompanionCareRun(
                kind: .scaleCheck,
                channel: .none,
                maintenancePhase: .none,
                progress: 1.0,
                stepSummary: "Scale Tray verified: 342.0 g seated, ±0.2 g stability, 3.3 V Hall-gated pogo healthy.",
                active: false,
                completedNote: "Ready for Mode B & C dosing."
            )
        }
        return m
    }

    public var unitName: String {
        authority.snapshot(for: .unitName).value.textValue
    }

    public var isCareLocked: Bool {
        activeCareRun?.active == true
    }

    public var visibleLocalThumbnails: [PourAuditThumbnail] {
        guard transport.canReadLocalRamThumbnails, !privacy.shutterClosed else { return [] }
        return ramThumbnails
    }

    /// Dispatches a `SettingSetIfFrame` through the exact binary HDLC codec into `SettingAuthority`.
    @discardableResult
    public func sendSettingSetIf(
        key: CompanionSettingKey,
        expectedRevision: SettingRevision,
        value: CompanionSettingValue
    ) -> SettingAckFrame {
        let req = SettingSetIfFrame(key: key, expectedRevision: expectedRevision, value: value)
        let payload = CompanionWire.packSettingSetIf(req)
        let seq = wireSequence
        wireSequence &+= 1

        guard let encoded = CompanionWire.encodeFrame(type: .settingSetIf, seq: seq, payload: payload) else {
            return SettingAckFrame(key: key, result: .outOfRange, currentRevision: expectedRevision, value: value)
        }
        var decoder = CompanionFrameDecoder()
        let decoded = decoder.feed(bytes: encoded)
        guard let frame = decoded.first,
              frame.type == .settingSetIf,
              let unpacked = CompanionWire.unpackSettingSetIf(frame.payload) else {
            return SettingAckFrame(key: key, result: .invalidKey, currentRevision: expectedRevision, value: value)
        }

        let snap = authority.setIf(
            key: unpacked.key,
            expectedRevision: unpacked.expectedRevision,
            value: unpacked.value
        )
        applyAuthoritativeSnapshot(snap)
        lastUpdatedAt = Date()
        return SettingAckFrame(
            key: snap.key,
            result: snap.result,
            currentRevision: snap.revision,
            value: snap.value
        )
    }

    /// Starts or updates an edit session and submits conditional `SET_IF` under the captured revision.
    @discardableResult
    public func submitEdit(
        key: CompanionSettingKey,
        desired: CompanionSettingValue
    ) -> CompanionEditSession {
        let base = editStore.session(machineId: machineId, setting: key)?.base
            ?? authority.snapshot(for: key)
        var session = CompanionEditSession(machineId: machineId, base: base, desired: desired)
        let token = session.beginWrite()
        editStore.upsert(session)

        if transport == .offline {
            session.markOfflineQueued(token: token)
            editStore.upsert(session)
            return session
        }

        let ack = sendSettingSetIf(
            key: key,
            expectedRevision: session.base.revision,
            value: desired
        )
        session.applyReply(ack.snapshot, token: token)
        editStore.upsert(session)
        return session
    }

    /// Resolves a setting conflict by rebasing onto the machine's newer revision (**Use mine**).
    @discardableResult
    public func resolveConflictUseMine(for key: CompanionSettingKey) -> CompanionEditSession? {
        guard var session = editStore.session(machineId: machineId, setting: key),
              let rebasedRev = session.rebaseUseMine() else { return nil }
        let token = session.beginWrite()
        editStore.upsert(session)
        let ack = sendSettingSetIf(key: key, expectedRevision: rebasedRev, value: session.desired)
        session.applyReply(ack.snapshot, token: token)
        editStore.upsert(session)
        return session
    }

    /// Resolves a setting conflict by keeping the machine's authoritative value.
    @discardableResult
    public func resolveConflictKeepMachine(for key: CompanionSettingKey) -> CompanionSettingSnapshot? {
        guard var session = editStore.session(machineId: machineId, setting: key),
              let adopted = session.adoptMachineSetting() else { return nil }
        applyAuthoritativeSnapshot(adopted)
        editStore.discard(machineId: machineId, setting: key)
        return adopted
    }

    /// Simulates a short tap on the physical front button (`GPIO21`): cycles `A -> Plain Water -> B`
    /// and advances `SettingRevision` locally so any phone holding an older revision gets Conflict.
    @discardableResult
    public func simulatePhysicalFrontButtonTap() -> ActiveChannel {
        let next = activeChannel.next
        let snap = authority.setLocal(key: .activeChannel, value: .uint8(next.rawValue))
        applyAuthoritativeSnapshot(snap)
        lastUpdatedAt = Date()
        return activeChannel
    }

    /// Simulates sliding the physical matte-black privacy shutter closed or open.
    /// Closing hardware-cuts `5V_CM4 = 0.0 V` and clears volatile CM4 RAM thumbnails while
    /// keeping offline Mode D button and Countertop Scale Mode operational.
    public func togglePhysicalPrivacyShutter(closed: Bool) {
        if closed {
            ramThumbnails.removeAll()
            privacy = PrivacyHardwareState(
                shutterClosed: true,
                cm4Powered: false,
                camStreaming: false,
                cloudPaused: privacy.cloudPaused,
                zdrZeroBytesOk: true,
                ramRingCount: 0,
                wakeCounter: privacy.wakeCounter
            )
            operatingMode = trayAttached ? .modeBOfflineScale : .modeDOfflineButton
            lastStopReason = .shutterClosed
        } else {
            let cm4On = !privacy.cloudPaused
            privacy = PrivacyHardwareState(
                shutterClosed: false,
                cm4Powered: cm4On,
                camStreaming: false,
                cloudPaused: privacy.cloudPaused,
                zdrZeroBytesOk: true,
                ramRingCount: UInt8(ramThumbnails.count),
                wakeCounter: privacy.wakeCounter + (cm4On ? 1 : 0)
            )
            operatingMode = trayAttached
                ? (cm4On ? .modeBVisionScale : .modeBOfflineScale)
                : (cm4On ? .modeALiveCoDispense : .modeDOfflineButton)
        }
        lastUpdatedAt = Date()
    }

    /// Toggles software Cloud Pause via atomic `SET_IF`.
    @discardableResult
    public func setCloudPaused(_ paused: Bool) -> CompanionEditSession {
        submitEdit(key: .cloudPaused, desired: .bool(paused))
    }

    /// Computes the idle operating mode respecting physical shutter and Cloud Pause state.
    private var restoredIdleOperatingMode: OperatingMode {
        if privacy.shutterClosed || privacy.cloudPaused || !privacy.cm4Powered {
            return trayAttached ? .modeBOfflineScale : .modeDOfflineButton
        }
        return trayAttached ? .modeBVisionScale : .modeALiveCoDispense
    }

    /// Attaches or detaches the magnetic Scale Tray (enforcing 0.000 V Hall-gated dead-rail when detached).
    public func setTrayAttached(_ attached: Bool) {
        trayAttached = attached
        pogoState = attached ? .powered : .detached
        scaleMassGrams = 0.0
        if activeCareRun?.active != true {
            operatingMode = restoredIdleOperatingMode
        }
        lastUpdatedAt = Date()
    }

    // MARK: - BLE-Proximity-Gated Care Workflows

    @discardableResult
    public func startCupRinse(channel: PumpChannel) -> RinseStartResult {
        guard channel == .a || channel == .b else {
            lastCareError = RinseStartResult.invalidChannel.message
            return .invalidChannel
        }
        guard transport.isBleProximityVerified else {
            lastCareError = RinseStartResult.bleProximityRequired.message
            return .bleProximityRequired
        }
        guard hwSafetyOk else {
            lastCareError = RinseStartResult.hwFault.message
            return .hwFault
        }
        let bottle = (channel == .a) ? flavorA : flavorB
        guard bottle.freshness.doorClosed else {
            lastCareError = RinseStartResult.doorOpen.message
            return .doorOpen
        }
        guard activeCareRun?.active != true else {
            lastCareError = RinseStartResult.busy.message
            return .busy
        }

        lastCareError = nil
        activeCareRun = CompanionCareRun(
            kind: .cupRinse,
            channel: channel,
            maintenancePhase: .cupRinseForward,
            progress: 0.15,
            stepSummary: "6.0 s warm-water flush running on \(channel.bayLabel) (~80 mL, safely inside 6.5 s ATtiny202 ceiling).",
            active: true
        )
        operatingMode = .maintenance
        return .started
    }

    public func completeCupRinse() {
        guard let run = activeCareRun, run.kind == .cupRinse else { return }
        if run.channel == .a {
            flavorA.freshness.sinceRinseSec = 0
            flavorA.freshness.lineAirCleared = true
        } else if run.channel == .b {
            flavorB.freshness.sinceRinseSec = 0
            flavorB.freshness.lineAirCleared = true
        }
        activeCareRun = CompanionCareRun(
            kind: .cupRinse,
            channel: run.channel,
            maintenancePhase: .none,
            progress: 1.0,
            stepSummary: "6.0 s warm-water flush, 3.0 s watchdog settle, and 2.0 s air-clear finished.",
            active: false,
            completedNote: "\(run.channel.bayLabel) line is rinsed and cleared."
        )
        operatingMode = restoredIdleOperatingMode
    }

    public func abortActiveCareRun() {
        guard let run = activeCareRun else { return }
        activeCareRun = CompanionCareRun(
            kind: run.kind,
            channel: run.channel,
            maintenancePhase: .none,
            progress: run.progress,
            stepSummary: "Stopped cleanly with 15 ms active brake.",
            active: false,
            completedNote: "Operation stopped by user."
        )
        operatingMode = restoredIdleOperatingMode
    }

    @discardableResult
    public func startSwapAndPrime(channel: PumpChannel) -> Bool {
        guard transport.isBleProximityVerified else {
            lastCareError = "Stand next to Companion over Bluetooth to run Swap & Prime."
            return false
        }
        guard activeCareRun?.active != true else {
            lastCareError = "Finish or stop the current Care step first."
            return false
        }
        lastCareError = nil
        if channel == .a {
            flavorA.freshness.doorClosed = false
            flavorA.freshness.lineAirCleared = true
        } else if channel == .b {
            flavorB.freshness.doorClosed = false
            flavorB.freshness.lineAirCleared = true
        }
        activeCareRun = CompanionCareRun(
            kind: .swapAndPrime,
            channel: channel,
            maintenancePhase: .doorAirClear,
            progress: 0.35,
            stepSummary: "1.5 s reverse air-clear done. Unlock dock head 90°, swap upright 440 mL bottle, lock, and close \(channel.bayLabel) door for automatic 0.9 s re-prime.",
            active: true
        )
        operatingMode = .maintenance
        return true
    }

    public func confirmSwapAndPrime(channel: PumpChannel, flavor: FlavorKind) {
        if channel == .a {
            flavorA.freshness.installFresh(flavor: flavor)
            flavorA.freshness.doorClosed = true
            flavorA.freshness.lineAirCleared = false
            flavorA.customName = flavor.defaultName
            _ = authority.setLocal(key: .flavorKindA, value: .uint8(flavor.rawValue))
            _ = authority.setLocal(key: .flavorNameA, value: .text(flavor.defaultName))
        } else if channel == .b {
            flavorB.freshness.installFresh(flavor: flavor)
            flavorB.freshness.doorClosed = true
            flavorB.freshness.lineAirCleared = false
            flavorB.customName = flavor.defaultName
            _ = authority.setLocal(key: .flavorKindB, value: .uint8(flavor.rawValue))
            _ = authority.setLocal(key: .flavorNameB, value: .text(flavor.defaultName))
        }
        activeCareRun = CompanionCareRun(
            kind: .swapAndPrime,
            channel: channel,
            maintenancePhase: .none,
            progress: 1.0,
            stepSummary: "Fresh 440 mL bottle seated and 0.9 s quiet re-prime complete.",
            active: false,
            completedNote: "\(flavor.defaultName) ready in \(channel.bayLabel)."
        )
        operatingMode = restoredIdleOperatingMode
    }

    @discardableResult
    public func startTapCalibration() -> Bool {
        guard transport.isBleProximityVerified else {
            lastCareError = "Stand next to Companion over Bluetooth to calibrate tap flow."
            return false
        }
        lastCareError = nil
        activeCareRun = CompanionCareRun(
            kind: .tapCalibration,
            channel: .none,
            maintenancePhase: .none,
            progress: 0.5,
            stepSummary: "Hold a measuring cup under your cold carbonated tap for 3.0 seconds, then enter the measured volume.",
            active: true
        )
        return true
    }

    @discardableResult
    public func applyTapCalibration(measuredMlIn3Seconds: Double) -> Bool {
        let rate = measuredMlIn3Seconds / 3.0
        guard (15.0...90.0).contains(rate) else {
            lastCareError = "Measured volume must correspond to 15–90 mL/s."
            return false
        }
        calibratedTapFlowMlPerSec = (rate * 10.0).rounded() / 10.0
        lastCareError = nil
        activeCareRun = CompanionCareRun(
            kind: .tapCalibration,
            channel: .none,
            maintenancePhase: .none,
            progress: 1.0,
            stepSummary: String(format: "Calibrated sibling tap flow to %.1f mL/s.", calibratedTapFlowMlPerSec),
            active: false,
            completedNote: "Mode A co-dispensing updated."
        )
        return true
    }

    @discardableResult
    public func zeroScaleTray() -> Bool {
        guard transport.isBleProximityVerified else {
            lastCareError = "Stand next to Companion over Bluetooth to zero the scale tray."
            return false
        }
        guard trayAttached, pogoState == .powered else {
            lastCareError = "Attach the magnetic Scale Tray before zeroing."
            return false
        }
        scaleMassGrams = 0.0
        lastCareError = nil
        activeCareRun = CompanionCareRun(
            kind: .scaleCheck,
            channel: .none,
            maintenancePhase: .none,
            progress: 1.0,
            stepSummary: "NAU7802 zeroed to 0.0 g (80 SPS live, ±0.2 g drift check passed).",
            active: false,
            completedNote: "Scale Tray verified."
        )
        return true
    }

    public func updateCupProfile(_ updated: CupProfile) {
        if let idx = cupProfiles.firstIndex(where: { $0.id == updated.id }) {
            cupProfiles[idx] = updated
        } else {
            cupProfiles.append(updated)
        }
    }

    // MARK: - Wire Snapshot Builders

    public func buildTelemetryFrame(uptimeMs: UInt32 = 987_654) -> TelemetryFrame {
        var flags: UInt8 = 0
        if trayAttached { flags |= CompanionWire.telemFlagTrayAttached }
        if privacy.shutterClosed { flags |= CompanionWire.telemFlagShutterClosed }
        if flavorA.freshness.doorClosed { flags |= CompanionWire.telemFlagBottleAOk }
        if flavorB.freshness.doorClosed { flags |= CompanionWire.telemFlagBottleBOk }
        if hwSafetyOk { flags |= CompanionWire.telemFlagHwSafetyOk }
        if pogoState == .faultCooldown || pogoState == .faultLatched { flags |= CompanionWire.telemFlagPogoFault }
        if transport.isBleProximityVerified { flags |= CompanionWire.telemFlagBleConnected }

        return TelemetryFrame(
            uptimeMs: uptimeMs,
            activeChannel: activeChannel,
            operatingMode: operatingMode,
            dosingState: dosingState,
            lastStopReason: lastStopReason,
            flags: flags,
            doseMlX100: 0,
            scaleMassGX10: Int32((scaleMassGrams * 10.0).rounded()),
            bayTempCX100: Int16((bayTempC * 100.0).rounded()),
            v12Mv: v12Mv,
            bottleAPct: flavorA.freshness.remainingPct,
            bottleBPct: flavorB.freshness.remainingPct,
            freshnessA: flavorA.freshness.alert,
            freshnessB: flavorB.freshness.alert
        )
    }

    public func buildPrivacyFrame() -> PrivacyStatusFrame {
        PrivacyStatusFrame(
            shutterClosed: privacy.shutterClosed,
            cm4Powered: privacy.cm4Powered,
            camStreaming: privacy.camStreaming,
            cloudPaused: privacy.cloudPaused,
            zdrZeroBytesOk: privacy.zdrZeroBytesOk,
            ramRingCount: UInt8(ramThumbnails.count),
            wakeCounter: privacy.wakeCounter
        )
    }

    // MARK: - Helpers

    private func applyAuthoritativeSnapshot(_ snap: CompanionSettingSnapshot) {
        guard snap.result == .ok else { return }
        switch snap.key {
        case .activeChannel:
            if let raw = snap.value.uint8Value, let ch = ActiveChannel(rawValue: raw) {
                activeChannel = ch
            }
        case .flavorKindA:
            if let raw = snap.value.uint8Value, let kind = FlavorKind(rawValue: raw) {
                flavorA.freshness.flavor = kind
            }
        case .flavorKindB:
            if let raw = snap.value.uint8Value, let kind = FlavorKind(rawValue: raw) {
                flavorB.freshness.flavor = kind
            }
        case .mixRatioA:
            if let raw = snap.value.uint8Value { flavorA.mixRatio = Int(raw) }
        case .mixRatioB:
            if let raw = snap.value.uint8Value { flavorB.mixRatio = Int(raw) }
        case .flavorNameA:
            flavorA.customName = snap.value.textValue
        case .flavorNameB:
            flavorB.customName = snap.value.textValue
        case .cloudPaused:
            if let paused = snap.value.boolValue {
                privacy = PrivacyHardwareState(
                    shutterClosed: privacy.shutterClosed,
                    cm4Powered: !privacy.shutterClosed && !paused,
                    camStreaming: false,
                    cloudPaused: paused,
                    zdrZeroBytesOk: privacy.zdrZeroBytesOk,
                    ramRingCount: UInt8(ramThumbnails.count),
                    wakeCounter: privacy.wakeCounter
                )
                if activeCareRun?.active != true {
                    operatingMode = restoredIdleOperatingMode
                }
            }
        case .unitName, .soundVolume, .autoUpdate:
            break
        }
    }

    private static func seedLocalRamThumbnails(now: Date) -> [PourAuditThumbnail] {
        [
            PourAuditThumbnail(
                sequenceNumber: 412,
                capturedAt: now.addingTimeInterval(-420),
                operatingMode: .modeCPreFilledMagic,
                verdict: .authorizePour,
                channel: .flavorA,
                matchedCupId: CupProfile.dereksNavyYeti20oz.id,
                matchedCupName: CupProfile.dereksNavyYeti20oz.displayName,
                estimatedWaterMl: 240.0,
                dispensedConcentrateMl: 13.26,
                dHashHex: "4c6e7a3b1f09a2d1"
            ),
            PourAuditThumbnail(
                sequenceNumber: 411,
                capturedAt: now.addingTimeInterval(-3_180),
                operatingMode: .modeALiveCoDispense,
                verdict: .authorizePour,
                channel: .flavorB,
                matchedCupId: CupProfile.clearPintGlass16oz.id,
                matchedCupName: "16 oz Clear Pint · Foam Guard",
                estimatedWaterMl: 284.1,
                dispensedConcentrateMl: 14.95,
                dHashHex: "91ab04ef23c07d18"
            ),
            PourAuditThumbnail(
                sequenceNumber: 410,
                capturedAt: now.addingTimeInterval(-7_900),
                operatingMode: .modeALiveCoDispense,
                verdict: .vetoNonDrinkware,
                trap: .bareHandOnly,
                channel: .flavorA,
                matchedCupId: nil,
                matchedCupName: nil,
                estimatedWaterMl: 0.0,
                dispensedConcentrateMl: 0.0,
                dHashHex: "0f1122a4c98e7701"
            ),
            PourAuditThumbnail(
                sequenceNumber: 409,
                capturedAt: now.addingTimeInterval(-14_200),
                operatingMode: .modeBVisionScale,
                verdict: .authorizePour,
                channel: .flavorA,
                matchedCupId: CupProfile.matteBlackYeti20oz.id,
                matchedCupName: CupProfile.matteBlackYeti20oz.displayName,
                estimatedWaterMl: 295.0,
                dispensedConcentrateMl: 15.53,
                dHashHex: "3a90de1267bc4410"
            ),
        ]
    }
}
