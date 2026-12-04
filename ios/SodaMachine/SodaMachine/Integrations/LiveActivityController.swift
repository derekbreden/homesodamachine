import ActivityKit
import Foundation
import Observation
import WidgetKit
import os

private let log = Logger(subsystem: "com.derekbreden.SodaMachine", category: "LiveActivity")

/// Synchronizes live machine state into App Group widget snapshots, Control Center controls,
/// and ActivityKit Live Activities, and executes queued Control Center hand-off actions.
@MainActor
@Observable
final class LiveActivityController {
    @ObservationIgnored private var lastSavedSignature: SnapshotSignature?
    @ObservationIgnored private var lastWidgetReloadAt: Date = .distantPast
    @ObservationIgnored private var currentActivityID: String?
    @ObservationIgnored private var activeAttributes: SodaMachineActivityAttributes?
    @ObservationIgnored private var lastPublishedState: SodaMachineActivityAttributes.ContentState?
    @ObservationIgnored private var lastActivityUpdateAt: Date = .distantPast
    @ObservationIgnored private var cleanedStaleActivities = false
    @ObservationIgnored private var reconcileTask: Task<Void, Never>?
    @ObservationIgnored private var pendingReconcile: PendingReconcile?
    @ObservationIgnored private var pendingControlTask: Task<Void, Never>?

    private struct PendingReconcile {
        let desired: (attributes: SodaMachineActivityAttributes, state: SodaMachineActivityAttributes.ContentState)?
        let finishedState: SodaMachineActivityAttributes.ContentState?
    }

    private struct SnapshotSignature: Equatable {
        let machineID: String
        let unit: String
        let name: String
        let isDemo: Bool
        let connected: Bool
        let transport: String
        let tankTenthsC: Int?
        let temperatureUnitRaw: UInt8
        let coolingLabel: String
        let coolingSymbol: String
        let coolingUrgent: Bool
        let coolingEndBucket: Int?
        let activeChannel: Int?
        let flavors: [WidgetFlavorSnapshot]
        let gasAlarm: Bool
        let leakLatched: Bool
        let leakSilenced: Bool
        let refillLocked: Bool
        let noticeTitle: String?
        let opKind: WidgetOperationKind?
        let opTitle: String?
        let opSubtitle: String?
        let opProgressBucket: Int?
        let opTargetBucket: Int?
        let opUrgent: Bool

        init(snapshot: WidgetMachineSnapshot) {
            machineID = snapshot.machineID
            unit = snapshot.unit
            name = snapshot.name
            isDemo = snapshot.isDemo
            connected = snapshot.connected
            transport = snapshot.transport
            tankTenthsC = snapshot.tankTenthsC
            temperatureUnitRaw = snapshot.temperatureUnitRaw
            coolingLabel = snapshot.coolingLabel
            coolingSymbol = snapshot.coolingSymbol
            coolingUrgent = snapshot.coolingUrgent
            coolingEndBucket = snapshot.startupCoolingEndDate.map { Int($0.timeIntervalSince1970 / 5) }
            activeChannel = snapshot.activeChannel
            flavors = snapshot.flavors
            gasAlarm = snapshot.gasAlarm
            leakLatched = snapshot.leakLatched
            leakSilenced = snapshot.leakSilenced
            refillLocked = snapshot.refillLocked
            noticeTitle = snapshot.noticeTitle
            opKind = snapshot.activeOperation?.kind
            opTitle = snapshot.activeOperation?.title
            opSubtitle = snapshot.activeOperation?.subtitle
            opProgressBucket = snapshot.activeOperation?.progress.map { Int(($0 * 20).rounded()) }
            opTargetBucket = snapshot.activeOperation?.targetDate.map { Int($0.timeIntervalSince1970 / 5) }
            opUrgent = snapshot.activeOperation?.isUrgent ?? false
        }

        func requiresImmediateReload(comparedTo previous: SnapshotSignature?) -> Bool {
            guard let previous else { return true }
            return machineID != previous.machineID
                || connected != previous.connected
                || activeChannel != previous.activeChannel
                || gasAlarm != previous.gasAlarm
                || leakLatched != previous.leakLatched
                || leakSilenced != previous.leakSilenced
                || refillLocked != previous.refillLocked
                || opKind != previous.opKind
        }
    }

    // MARK: - Reactive Sync

    func sync(ble: BLEManager, directory: MachineDirectory) {
        let now = Date()
        let snapshot = Self.buildSnapshot(ble: ble, directory: directory, now: now)
        persistSnapshotIfNeeded(snapshot, now: now)

        let desired = snapshot.flatMap { Self.deriveActivity(from: $0, ble: ble) }
        let finishedState: SodaMachineActivityAttributes.ContentState?
        if let active = activeAttributes {
            let switchingOut = desired == nil
                || desired?.0.machineID != active.machineID
                || desired?.0.kind != active.kind
            finishedState = switchingOut ? Self.deriveFinishedState(for: active, ble: ble) : nil
        } else {
            finishedState = nil
        }

        pendingReconcile = PendingReconcile(
            desired: desired.map { (attributes: $0.0, state: $0.1) },
            finishedState: finishedState
        )
        if reconcileTask == nil {
            reconcileTask = Task { [weak self] in
                await self?.drainReconcileQueue()
            }
        }
    }

    // MARK: - Pending Control Center Hand-Off

    func consumePendingControlAction(ble: BLEManager, nav: Navigator) {
        guard let action = PendingControlAction.consume() else { return }
        pendingControlTask?.cancel()

        switch action {
        case .openMachine:
            if !nav.locked {
                nav.managing = false
                nav.navigate(to: .machine, route: nil)
            }

        case .switchFlavor:
            if !nav.locked {
                nav.managing = false
                nav.navigate(to: .machine, route: nil)
            }
            pendingControlTask = Task { [weak self] in
                await Self.executeSwitchFlavor(ble: ble)
                if let self {
                    self.sync(ble: ble, directory: ble.directory)
                }
            }

        case .silenceLeak:
            if !nav.locked {
                nav.managing = false
                nav.navigate(to: .settings, route: .waterSensors)
            }
            pendingControlTask = Task { [weak self] in
                _ = await NotificationCategories.performSilenceLeak(
                    unit: ble.current?.unit,
                    ble: ble,
                    directory: ble.directory,
                    nav: nil
                )
                if let self {
                    self.sync(ble: ble, directory: ble.directory)
                }
            }
        }
    }

    // MARK: - Shared Link & Control Helpers

    static func waitForLink(ble: BLEManager, timeout: Duration = .seconds(6)) async -> Bool {
        if ble.canChange { return true }
        ble.activateBluetooth()
        let deadline = ContinuousClock.now + timeout
        while ContinuousClock.now < deadline {
            if ble.canChange { return true }
            if Task.isCancelled { return false }
            try? await Task.sleep(for: .milliseconds(200))
        }
        return ble.canChange
    }

    private static func executeSwitchFlavor(ble: BLEManager) async {
        guard ble.current != nil else { return }
        guard await waitForLink(ble: ble) else { return }

        if ble.stampedSettingsSupported && ble.settingSnapshot(.selection) == nil {
            _ = await ble.readSetting(.selection)
        } else if ble.appliance.selection == nil {
            _ = await ble.readSelection()
        }

        let currentChannel = ble.settingSnapshot(.selection)?.byte
            ?? ble.appliance.selection?.value.channel
            ?? 0
        let nextChannel = currentChannel == 0 ? 1 : 0

        guard await ble.ensureTrusted(.flavor, channel: nextChannel) else { return }

        if ble.stampedSettingsSupported {
            var base = ble.settingSnapshot(.selection)
            if base == nil {
                _ = await ble.readSetting(.selection)
                base = ble.settingSnapshot(.selection)
            }
            guard let base else { return }
            let reply = await ble.writeSetting(
                .selection,
                expected: base.revision,
                value: Data([UInt8(nextChannel)])
            )
            if case .failure(let failure) = reply {
                log.info("Control switch flavor failed: \(failure.rawValue)")
            }
        } else {
            let reply = await ble.selectFlavor(nextChannel)
            if case .failure(let error) = reply {
                log.info("Control legacy switch flavor failed: \(String(describing: error))")
            }
        }
    }

    // MARK: - Snapshot Construction

    static func buildSnapshot(
        ble: BLEManager,
        directory: MachineDirectory,
        now: Date = Date()
    ) -> WidgetMachineSnapshot? {
        guard let machine = directory.current else { return nil }

        let statusReading = ble.appliance.status
        let liveStatus = ble.liveCoolingStatus(at: now)
        let status = liveStatus ?? statusReading?.value
        let protection = ble.appliance.protection?.value
        let activeChannel = ble.settingSnapshot(.selection)?.byte ?? ble.appliance.selection?.value.channel

        let transport: String = switch ble.activeTransport {
        case .bluetooth: "bluetooth"
        case .wifi: "wifi"
        case .cloud: "cloud"
        case .none: ble.demoMode ? "demo" : "none"
        }

        let cooling = coolingPresentation(for: status, liveStatus: liveStatus, readingAt: statusReading?.at, now: now)

        let flavors = (0..<2).map { channel in
            WidgetFlavorSnapshot(
                channel: channel,
                name: ble.flavorDisplayName(channel: channel),
                ratio: ble.appliance.ratio(channel),
                level: status?.level(channel),
                onTap: activeChannel == channel
            )
        }

        let leakLatched = (protection?.leakLatched == true) || (status?.machineNotice == .leak)
        let refillLocked = (protection?.refillLocked == true) || (status?.machineNotice == .refillLeak)

        let activeOperation = deriveOperationSnapshot(
            ble: ble,
            startupCoolingEndDate: cooling.startupEndDate,
            now: now
        )

        return WidgetMachineSnapshot(
            machineID: machine.id,
            unit: machine.unit,
            name: machine.displayName,
            isDemo: machine.isDemo,
            connected: ble.linked,
            transport: transport,
            updatedAt: statusReading?.at ?? machine.lastConnected ?? now,
            tankTenthsC: status?.tankTenthsC,
            temperatureUnitRaw: ble.temperatureUnit.rawValue,
            coolingLabel: cooling.label,
            coolingSymbol: cooling.symbol,
            coolingUrgent: cooling.urgent,
            startupCoolingEndDate: cooling.startupEndDate,
            activeChannel: activeChannel,
            flavors: flavors,
            gasAlarm: status?.gasAlarm == true,
            leakLatched: leakLatched,
            leakSilenced: protection?.leakSilenced == true,
            refillLocked: refillLocked,
            noticeTitle: status?.machineNotice.title,
            activeOperation: activeOperation
        )
    }

    private static func coolingPresentation(
        for status: MachineStatus?,
        liveStatus: MachineStatus?,
        readingAt: Date?,
        now: Date
    ) -> (label: String, symbol: String, urgent: Bool, startupEndDate: Date?) {
        let state = status?.coolingState ?? .unavailable
        var startupEndDate: Date? = nil
        if liveStatus?.coolingState == .startupWait,
           let seconds = liveStatus?.startupCoolingSeconds,
           seconds > 0 {
            let candidate = (readingAt ?? now).addingTimeInterval(Double(seconds))
            if candidate > now {
                startupEndDate = candidate
            }
        }

        switch state {
        case .startupWait, .restartHold:
            return ("Cooling soon", "hourglass", false, startupEndDate)
        case .running:
            return ("Compressor running", "snowflake", false, nil)
        case .idle:
            return ("Holding temperature", "checkmark.circle", false, nil)
        case .probeFault:
            return ("Waiting for sensors", "exclamationmark.triangle", true, nil)
        case .freezeProtection:
            return ("Freeze protection", "exclamationmark.triangle", true, nil)
        case .paused:
            return ("Cooling paused", "pause.circle", status?.gasAlarm == true, nil)
        case .unavailable:
            return (status == nil ? "Waiting for machine" : "Status unavailable", "minus.circle", false, nil)
        }
    }

    private static func deriveOperationSnapshot(
        ble: BLEManager,
        startupCoolingEndDate: Date?,
        now: Date
    ) -> WidgetOperationSnapshot? {
        if let fillReading = ble.appliance.fill, fillReading.value.running {
            let fill = fillReading.value
            let flavorName = ble.flavorDisplayName(channel: fill.channel)
            let planned = max(Double(fill.plannedMs) / 1000.0, 1.0)
            let elapsed = min(Double(fill.elapsedMs) / 1000.0, planned)
            let startDate = fillReading.at.addingTimeInterval(-elapsed)
            let targetDate = startDate.addingTimeInterval(planned)
            let progress = min(max(elapsed / planned, 0), 1)
            return WidgetOperationSnapshot(
                kind: .fill,
                title: "Filling \(flavorName)",
                subtitle: "Drawing from the funnel",
                symbol: "arrow.down.to.line",
                progress: progress,
                targetDate: targetDate,
                elapsedStartDate: startDate,
                isUrgent: false
            )
        }

        if let cleanReading = ble.appliance.clean, cleanReading.value.running {
            let clean = cleanReading.value
            let flavorName = ble.flavorDisplayName(channel: clean.channel)
            let rounds = max(clean.rounds, 1)
            let subtitle: String = switch clean.step {
            case .funnel: "Rinsing the funnel path"
            case .waterFill: "Round \(clean.round) of \(rounds) · Filling"
            case .flush: "Round \(clean.round) of \(rounds) · Flushing"
            }
            let totalSteps = 1 + rounds * 2
            let stepIndex: Int = switch clean.step {
            case .funnel: 0
            case .waterFill: 1 + max(clean.round - 1, 0) * 2
            case .flush: 1 + max(clean.round - 1, 0) * 2 + 1
            }
            let stepFraction = clean.stepPlannedMs > 0
                ? min(max(Double(clean.stepElapsedMs) / Double(clean.stepPlannedMs), 0), 1)
                : 0
            let progress = min(max((Double(stepIndex) + stepFraction) / Double(totalSteps), 0), 1)
            let leftSeconds = Double(clean.cycleLeftMs) / 1000.0
            let targetDate = leftSeconds > 0 ? cleanReading.at.addingTimeInterval(leftSeconds) : nil
            return WidgetOperationSnapshot(
                kind: .clean,
                title: "Cleaning \(flavorName)",
                subtitle: subtitle,
                symbol: "sparkles",
                progress: progress,
                targetDate: targetDate,
                elapsedStartDate: cleanReading.at,
                isUrgent: false
            )
        }

        if let direct = ble.directOtaStatus, direct.isActive {
            let (title, subtitle, progress) = directOtaPresentation(direct)
            return WidgetOperationSnapshot(
                kind: .directUpdate,
                title: title,
                subtitle: subtitle,
                symbol: "arrow.down.circle",
                progress: progress,
                targetDate: nil,
                elapsedStartDate: nil,
                isUrgent: false
            )
        }

        if ble.updateRunning {
            if ble.otaSettlingSince != nil {
                return WidgetOperationSnapshot(
                    kind: .phoneUpdate,
                    title: ble.linked ? "Checking machine" : "Restarting machine",
                    subtitle: ble.linked ? "Confirming installed software" : "Keep the machine plugged in",
                    symbol: "arrow.down.circle",
                    progress: nil,
                    targetDate: nil,
                    elapsedStartDate: nil,
                    isUrgent: false
                )
            }
            let total = ble.otaQueueDone + ble.otaQueue.count
            let inFlight = ble.otaQueue.isEmpty ? 0 : (ble.otaProgress?.fraction ?? 0)
            let overall = total > 0
                ? min(max((Double(ble.otaQueueDone) + inFlight) / Double(total), 0), 1)
                : (ble.otaProgress?.fraction ?? 0)
            let subtitle = ble.otaProgress.map { "Sending \($0.what)" } ?? "Keep this device nearby"
            return WidgetOperationSnapshot(
                kind: .phoneUpdate,
                title: "Updating machine",
                subtitle: subtitle,
                symbol: "arrow.down.circle",
                progress: overall,
                targetDate: nil,
                elapsedStartDate: nil,
                isUrgent: false
            )
        }

        if let prime = ble.appliance.prime?.value, prime.phase != .off {
            let flavorName = ble.flavorDisplayName(channel: prime.channel)
            return WidgetOperationSnapshot(
                kind: .prime,
                title: "Priming \(flavorName)",
                subtitle: prime.phase == .running ? "Pumping to faucet" : "Ready at faucet",
                symbol: "drop",
                progress: nil,
                targetDate: nil,
                elapsedStartDate: nil,
                isUrgent: false
            )
        }

        if let endDate = startupCoolingEndDate, endDate > now {
            return WidgetOperationSnapshot(
                kind: .coolingHold,
                title: "Cooling hold",
                subtitle: "Compressor restart delay",
                symbol: "hourglass",
                progress: nil,
                targetDate: endDate,
                elapsedStartDate: now,
                isUrgent: false
            )
        }

        return nil
    }

    private static func directOtaPresentation(_ status: DirectOtaStatus) -> (String, String, Double?) {
        let targetName: String? = switch status.target {
        case OTATarget.mainBoard.rawValue: "Main board"
        case OTATarget.radioBoard.rawValue: "Faucet display"
        case OTATarget.farDisplay.rawValue:
            status.kind == OTAKind.art.rawValue ? "Display artwork" : "Enclosure display"
        default: nil
        }

        var detailParts: [String] = []
        if status.stepTotal > 0 {
            let board = min(Int(status.stepDone) + 1, Int(status.stepTotal))
            detailParts.append("Board \(board) of \(status.stepTotal)")
        }
        if let targetName {
            detailParts.append(targetName)
        }
        let detail = detailParts.isEmpty ? nil : detailParts.joined(separator: " · ")

        switch status.phase {
        case .checking:
            return ("Checking for updates", "Connecting over Wi-Fi", nil)
        case .downloading:
            let progress = status.percent > 0 ? Double(status.percent) / 100.0 : nil
            return ("Downloading update", detail ?? "Downloading over Wi-Fi", progress)
        case .verifying:
            return ("Verifying update", detail ?? "Checking downloaded software", nil)
        case .installing:
            let title: String
            if status.stepTotal > 0 {
                let board = min(Int(status.stepDone) + 1, Int(status.stepTotal))
                title = "Installing board \(board) of \(status.stepTotal)"
            } else {
                title = "Installing update"
            }
            let progress = status.percent > 0 ? Double(status.percent) / 100.0 : nil
            return (title, targetName ?? "Do not unplug the machine", progress)
        case .rebooting:
            return ("Restarting machine", "Applying new software", nil)
        case .idle, .done, .failed:
            return ("Updating machine", detail ?? "Over Wi-Fi", nil)
        }
    }

    // MARK: - Pure Live Activity Derivation

    /// Pure value-type derivation covering all four Live Activity kinds:
    /// Fill, Clean, Software Update (direct Wi-Fi or phone-relayed), and Startup Cooling Hold.
    nonisolated static func deriveActivity(
        from snapshot: WidgetMachineSnapshot,
        operationChannel: Int? = nil,
        now: Date = Date()
    ) -> (SodaMachineActivityAttributes, SodaMachineActivityAttributes.ContentState)? {
        if let op = snapshot.activeOperation {
            switch op.kind {
            case .fill:
                let channel = operationChannel
                    ?? inferChannel(from: op.title, flavors: snapshot.flavors)
                    ?? snapshot.activeChannel
                    ?? 0
                let attrs = SodaMachineActivityAttributes(
                    machineID: snapshot.machineID,
                    machineUnit: snapshot.unit,
                    machineName: snapshot.name,
                    kind: .fill
                )
                let state = SodaMachineActivityAttributes.ContentState(
                    title: op.title,
                    subtitle: op.subtitle,
                    symbol: op.symbol,
                    progress: op.progress,
                    targetDate: op.targetDate,
                    elapsedStartDate: op.elapsedStartDate,
                    isUrgent: op.isUrgent || snapshot.gasAlarm,
                    isFinished: false,
                    outcomeLabel: nil,
                    deepLinkURL: AppDeepLink.fill(channel: channel, unit: snapshot.unit).url.absoluteString
                )
                return (attrs, state)

            case .clean:
                let channel = operationChannel
                    ?? inferChannel(from: op.title, flavors: snapshot.flavors)
                    ?? snapshot.activeChannel
                    ?? 0
                let attrs = SodaMachineActivityAttributes(
                    machineID: snapshot.machineID,
                    machineUnit: snapshot.unit,
                    machineName: snapshot.name,
                    kind: .clean
                )
                let state = SodaMachineActivityAttributes.ContentState(
                    title: op.title,
                    subtitle: op.subtitle,
                    symbol: op.symbol,
                    progress: op.progress,
                    targetDate: op.targetDate,
                    elapsedStartDate: op.elapsedStartDate,
                    isUrgent: op.isUrgent || snapshot.gasAlarm,
                    isFinished: false,
                    outcomeLabel: nil,
                    deepLinkURL: AppDeepLink.clean(channel: channel, unit: snapshot.unit).url.absoluteString
                )
                return (attrs, state)

            case .directUpdate, .phoneUpdate:
                let attrs = SodaMachineActivityAttributes(
                    machineID: snapshot.machineID,
                    machineUnit: snapshot.unit,
                    machineName: snapshot.name,
                    kind: .update
                )
                let state = SodaMachineActivityAttributes.ContentState(
                    title: op.title,
                    subtitle: op.subtitle,
                    symbol: op.symbol,
                    progress: op.progress,
                    targetDate: op.targetDate,
                    elapsedStartDate: op.elapsedStartDate,
                    isUrgent: op.isUrgent,
                    isFinished: false,
                    outcomeLabel: nil,
                    deepLinkURL: AppDeepLink.update(unit: snapshot.unit).url.absoluteString
                )
                return (attrs, state)

            case .coolingHold:
                let targetDate = op.targetDate ?? snapshot.startupCoolingEndDate
                if let targetDate, targetDate <= now { return nil }
                let attrs = SodaMachineActivityAttributes(
                    machineID: snapshot.machineID,
                    machineUnit: snapshot.unit,
                    machineName: snapshot.name,
                    kind: .cooling
                )
                let state = SodaMachineActivityAttributes.ContentState(
                    title: op.title,
                    subtitle: op.subtitle,
                    symbol: op.symbol,
                    progress: op.progress,
                    targetDate: targetDate,
                    elapsedStartDate: op.elapsedStartDate ?? now,
                    isUrgent: op.isUrgent,
                    isFinished: false,
                    outcomeLabel: nil,
                    deepLinkURL: AppDeepLink.settings(unit: snapshot.unit).url.absoluteString
                )
                return (attrs, state)

            case .prime:
                break
            }
        }

        if let endDate = snapshot.startupCoolingEndDate, endDate > now {
            let attrs = SodaMachineActivityAttributes(
                machineID: snapshot.machineID,
                machineUnit: snapshot.unit,
                machineName: snapshot.name,
                kind: .cooling
            )
            let state = SodaMachineActivityAttributes.ContentState(
                title: "Cooling hold",
                subtitle: "Compressor restart delay",
                symbol: "hourglass",
                progress: nil,
                targetDate: endDate,
                elapsedStartDate: now,
                isUrgent: false,
                isFinished: false,
                outcomeLabel: nil,
                deepLinkURL: AppDeepLink.settings(unit: snapshot.unit).url.absoluteString
            )
            return (attrs, state)
        }

        return nil
    }

    /// Convenience overload reading exact running operation channel from `BLEManager`.
    static func deriveActivity(
        from snapshot: WidgetMachineSnapshot,
        ble: BLEManager
    ) -> (SodaMachineActivityAttributes, SodaMachineActivityAttributes.ContentState)? {
        let operationChannel: Int?
        if let fill = ble.appliance.fill?.value, fill.running {
            operationChannel = fill.channel
        } else if let clean = ble.appliance.clean?.value, clean.running {
            operationChannel = clean.channel
        } else {
            operationChannel = nil
        }
        return deriveActivity(from: snapshot, operationChannel: operationChannel)
    }

    private nonisolated static func inferChannel(from title: String, flavors: [WidgetFlavorSnapshot]) -> Int? {
        for flavor in flavors where !flavor.name.isEmpty && title.localizedCaseInsensitiveContains(flavor.name) {
            return flavor.channel
        }
        return nil
    }

    private static func deriveFinishedState(
        for attributes: SodaMachineActivityAttributes,
        ble: BLEManager
    ) -> SodaMachineActivityAttributes.ContentState {
        let unit = attributes.machineUnit
        switch attributes.kind {
        case .fill:
            let fill = ble.appliance.fill?.value
            let channel = fill?.channel ?? 0
            let deepLink = AppDeepLink.fill(channel: channel, unit: unit).url.absoluteString
            switch fill?.outcome {
            case .full?:
                return .init(
                    title: "Reservoir full",
                    subtitle: "Filling stopped automatically",
                    symbol: "checkmark.circle.fill",
                    progress: 1.0,
                    targetDate: nil,
                    elapsedStartDate: nil,
                    isUrgent: false,
                    isFinished: true,
                    outcomeLabel: "Full",
                    deepLinkURL: deepLink
                )
            case .done?:
                return .init(
                    title: "Filling finished",
                    subtitle: "Check the funnel for anything left",
                    symbol: "checkmark.circle.fill",
                    progress: 1.0,
                    targetDate: nil,
                    elapsedStartDate: nil,
                    isUrgent: false,
                    isFinished: true,
                    outcomeLabel: "Done",
                    deepLinkURL: deepLink
                )
            case .stopped?:
                return .init(
                    title: "Filling stopped",
                    subtitle: "Pump and valves closed",
                    symbol: "stop.circle.fill",
                    progress: nil,
                    targetDate: nil,
                    elapsedStartDate: nil,
                    isUrgent: false,
                    isFinished: true,
                    outcomeLabel: "Stopped",
                    deepLinkURL: deepLink
                )
            case .gas?:
                return .init(
                    title: "Gas alarm",
                    subtitle: "Filling stopped — check the machine now",
                    symbol: "exclamationmark.triangle.fill",
                    progress: nil,
                    targetDate: nil,
                    elapsedStartDate: nil,
                    isUrgent: true,
                    isFinished: true,
                    outcomeLabel: "Gas alarm",
                    deepLinkURL: deepLink
                )
            case .fault?, .noIO?, .busy?:
                return .init(
                    title: "Filling stopped",
                    subtitle: "Check the machine display",
                    symbol: "exclamationmark.circle.fill",
                    progress: nil,
                    targetDate: nil,
                    elapsedStartDate: nil,
                    isUrgent: true,
                    isFinished: true,
                    outcomeLabel: "Fault",
                    deepLinkURL: deepLink
                )
            default:
                return .init(
                    title: "Filling ended",
                    subtitle: "Check the funnel and machine display",
                    symbol: "checkmark.circle.fill",
                    progress: 1.0,
                    targetDate: nil,
                    elapsedStartDate: nil,
                    isUrgent: false,
                    isFinished: true,
                    outcomeLabel: "Done",
                    deepLinkURL: deepLink
                )
            }

        case .clean:
            let clean = ble.appliance.clean?.value
            let channel = clean?.channel ?? 0
            let deepLink = AppDeepLink.clean(channel: channel, unit: unit).url.absoluteString
            switch clean?.outcome {
            case .done?:
                return .init(
                    title: "Cleaning complete",
                    subtitle: "Rinse cycles finished",
                    symbol: "checkmark.circle.fill",
                    progress: 1.0,
                    targetDate: nil,
                    elapsedStartDate: nil,
                    isUrgent: false,
                    isFinished: true,
                    outcomeLabel: "Clean",
                    deepLinkURL: deepLink
                )
            case .stopped?:
                return .init(
                    title: "Cleaning stopped",
                    subtitle: "Run a complete cycle before filling",
                    symbol: "stop.circle.fill",
                    progress: nil,
                    targetDate: nil,
                    elapsedStartDate: nil,
                    isUrgent: false,
                    isFinished: true,
                    outcomeLabel: "Stopped",
                    deepLinkURL: deepLink
                )
            case .gas?:
                return .init(
                    title: "Gas alarm",
                    subtitle: "Cleaning stopped — check the machine now",
                    symbol: "exclamationmark.triangle.fill",
                    progress: nil,
                    targetDate: nil,
                    elapsedStartDate: nil,
                    isUrgent: true,
                    isFinished: true,
                    outcomeLabel: "Gas alarm",
                    deepLinkURL: deepLink
                )
            case .fault?, .noIO?, .busy?:
                return .init(
                    title: "Cleaning stopped",
                    subtitle: "Check the machine display",
                    symbol: "exclamationmark.circle.fill",
                    progress: nil,
                    targetDate: nil,
                    elapsedStartDate: nil,
                    isUrgent: true,
                    isFinished: true,
                    outcomeLabel: "Fault",
                    deepLinkURL: deepLink
                )
            default:
                return .init(
                    title: "Cleaning ended",
                    subtitle: "Check the machine display",
                    symbol: "checkmark.circle.fill",
                    progress: 1.0,
                    targetDate: nil,
                    elapsedStartDate: nil,
                    isUrgent: false,
                    isFinished: true,
                    outcomeLabel: "Done",
                    deepLinkURL: deepLink
                )
            }

        case .update:
            let deepLink = AppDeepLink.update(unit: unit).url.absoluteString
            if let direct = ble.directOtaStatus, direct.phase == .failed {
                return .init(
                    title: "Update didn’t finish",
                    subtitle: direct.err.message,
                    symbol: "exclamationmark.circle.fill",
                    progress: nil,
                    targetDate: nil,
                    elapsedStartDate: nil,
                    isUrgent: true,
                    isFinished: true,
                    outcomeLabel: "Failed",
                    deepLinkURL: deepLink
                )
            }
            if let failure = ble.otaProgress?.failure {
                return .init(
                    title: "Update didn’t finish",
                    subtitle: failure,
                    symbol: "exclamationmark.circle.fill",
                    progress: nil,
                    targetDate: nil,
                    elapsedStartDate: nil,
                    isUrgent: true,
                    isFinished: true,
                    outcomeLabel: "Failed",
                    deepLinkURL: deepLink
                )
            }
            return .init(
                title: "Machine updated",
                subtitle: "Software update complete",
                symbol: "checkmark.circle.fill",
                progress: 1.0,
                targetDate: nil,
                elapsedStartDate: nil,
                isUrgent: false,
                isFinished: true,
                outcomeLabel: "Updated",
                deepLinkURL: deepLink
            )

        case .cooling:
            let deepLink = AppDeepLink.settings(unit: unit).url.absoluteString
            return .init(
                title: "Cooling active",
                subtitle: "Compressor hold complete",
                symbol: "snowflake",
                progress: 1.0,
                targetDate: nil,
                elapsedStartDate: nil,
                isUrgent: false,
                isFinished: true,
                outcomeLabel: "Ready",
                deepLinkURL: deepLink
            )
        }
    }

    // MARK: - Persistence & ActivityKit Reconciliation

    private func persistSnapshotIfNeeded(_ snapshot: WidgetMachineSnapshot?, now: Date) {
        guard let snapshot else {
            if lastSavedSignature != nil {
                lastSavedSignature = nil
                WidgetSnapshotStore.save(nil)
                reloadWidgetSurfaces(now: now)
            }
            return
        }

        let signature = SnapshotSignature(snapshot: snapshot)
        guard signature != lastSavedSignature else { return }

        let immediate = signature.requiresImmediateReload(comparedTo: lastSavedSignature)
        lastSavedSignature = signature
        WidgetSnapshotStore.save(snapshot)

        if immediate || now.timeIntervalSince(lastWidgetReloadAt) >= 2.0 {
            reloadWidgetSurfaces(now: now)
        }
    }

    private func reloadWidgetSurfaces(now: Date) {
        lastWidgetReloadAt = now
        WidgetCenter.shared.reloadAllTimelines()
        ControlCenter.shared.reloadAllControls()
    }

    private func drainReconcileQueue() async {
        defer { reconcileTask = nil }
        while let work = pendingReconcile {
            pendingReconcile = nil
            await reconcileActivity(work)
        }
    }

    private func reconcileActivity(_ work: PendingReconcile) async {
        if !cleanedStaleActivities {
            cleanedStaleActivities = true
            let adopted = await Self.cleanAndAdoptExistingActivity(matching: work.desired?.attributes)
            if let adopted {
                currentActivityID = adopted.id
                activeAttributes = adopted.attributes
                lastPublishedState = adopted.state
            }
        }

        if let desired = work.desired {
            if let activeID = currentActivityID,
               let existingAttrs = activeAttributes,
               existingAttrs.machineID == desired.attributes.machineID,
               existingAttrs.kind == desired.attributes.kind {
                let now = Date()
                if shouldUpdateActivity(from: lastPublishedState, to: desired.state, now: now) {
                    let stale = staleDate(for: desired.state, now: now)
                    if await Self.updateActivity(id: activeID, state: desired.state, staleDate: stale) {
                        lastPublishedState = desired.state
                        lastActivityUpdateAt = now
                        return
                    }
                    // The activity ended externally; fall through and start a fresh one.
                    currentActivityID = nil
                    activeAttributes = nil
                    lastPublishedState = nil
                } else {
                    return
                }
            }

            if let oldID = currentActivityID {
                await Self.endActivity(id: oldID, finalState: nil, dismissalDelay: nil)
                currentActivityID = nil
                activeAttributes = nil
                lastPublishedState = nil
            }

            guard ActivityAuthorizationInfo().areActivitiesEnabled else { return }

            let now = Date()
            let stale = staleDate(for: desired.state, now: now)
            do {
                let startedID = try await Self.requestActivity(
                    attributes: desired.attributes,
                    state: desired.state,
                    staleDate: stale
                )
                currentActivityID = startedID
                activeAttributes = desired.attributes
                lastPublishedState = desired.state
                lastActivityUpdateAt = now
            } catch {
                log.error("Failed to start Live Activity (\(desired.attributes.kind.rawValue)): \(error.localizedDescription)")
            }
        } else if let activeID = currentActivityID {
            let finalState = work.finishedState
                ?? lastPublishedState.map { previous in
                    var ended = previous
                    ended.isFinished = true
                    ended.targetDate = nil
                    ended.outcomeLabel = ended.outcomeLabel ?? "Done"
                    return ended
                }
            await Self.endActivity(id: activeID, finalState: finalState, dismissalDelay: 12)
            currentActivityID = nil
            activeAttributes = nil
            lastPublishedState = nil
        }
    }

    private nonisolated struct AdoptedActivity: Sendable {
        let id: String
        let attributes: SodaMachineActivityAttributes
        let state: SodaMachineActivityAttributes.ContentState
    }

    @concurrent
    private nonisolated static func cleanAndAdoptExistingActivity(
        matching desired: SodaMachineActivityAttributes?
    ) async -> AdoptedActivity? {
        var adopted: AdoptedActivity?
        for activity in Activity<SodaMachineActivityAttributes>.activities {
            if adopted == nil,
               let desired,
               activity.activityState == .active,
               activity.attributes.machineID == desired.machineID,
               activity.attributes.kind == desired.kind {
                adopted = AdoptedActivity(
                    id: activity.id,
                    attributes: activity.attributes,
                    state: activity.content.state
                )
            } else {
                await activity.end(nil, dismissalPolicy: .immediate)
            }
        }
        return adopted
    }

    @concurrent
    private nonisolated static func requestActivity(
        attributes: SodaMachineActivityAttributes,
        state: SodaMachineActivityAttributes.ContentState,
        staleDate: Date?
    ) async throws -> String {
        let content = ActivityContent(state: state, staleDate: staleDate)
        let started = try Activity.request(
            attributes: attributes,
            content: content,
            pushType: nil
        )
        return started.id
    }

    @concurrent
    private nonisolated static func updateActivity(
        id: String,
        state: SodaMachineActivityAttributes.ContentState,
        staleDate: Date?
    ) async -> Bool {
        guard let activity = Activity<SodaMachineActivityAttributes>.activities.first(where: { $0.id == id }),
              activity.activityState == .active else {
            return false
        }
        let content = ActivityContent(state: state, staleDate: staleDate)
        await activity.update(content)
        return true
    }

    @concurrent
    private nonisolated static func endActivity(
        id: String,
        finalState: SodaMachineActivityAttributes.ContentState?,
        dismissalDelay: TimeInterval?
    ) async {
        guard let activity = Activity<SodaMachineActivityAttributes>.activities.first(where: { $0.id == id }) else {
            return
        }
        let content = finalState.map { ActivityContent(state: $0, staleDate: nil) }
        let policy: ActivityUIDismissalPolicy = dismissalDelay.map { .after(.now + $0) } ?? .immediate
        await activity.end(content, dismissalPolicy: policy)
    }

    private func shouldUpdateActivity(
        from previous: SodaMachineActivityAttributes.ContentState?,
        to next: SodaMachineActivityAttributes.ContentState,
        now: Date
    ) -> Bool {
        guard let previous else { return true }
        if previous.title != next.title
            || previous.subtitle != next.subtitle
            || previous.symbol != next.symbol
            || previous.isUrgent != next.isUrgent
            || previous.isFinished != next.isFinished
            || previous.outcomeLabel != next.outcomeLabel
            || previous.deepLinkURL != next.deepLinkURL {
            return true
        }

        if let prevTarget = previous.targetDate, let nextTarget = next.targetDate {
            if abs(prevTarget.timeIntervalSince(nextTarget)) >= 3.0 {
                return true
            }
        } else if (previous.targetDate == nil) != (next.targetDate == nil) {
            return true
        }

        if let prevProgress = previous.progress, let nextProgress = next.progress {
            let delta = abs(prevProgress - nextProgress)
            if delta >= 0.02 || (delta > 0.005 && now.timeIntervalSince(lastActivityUpdateAt) >= 5.0) {
                return true
            }
        } else if (previous.progress == nil) != (next.progress == nil) {
            return true
        }

        return false
    }

    private func staleDate(for state: SodaMachineActivityAttributes.ContentState, now: Date) -> Date? {
        if let target = state.targetDate, target > now {
            return target.addingTimeInterval(90)
        }
        return now.addingTimeInterval(5 * 60)
    }
}
