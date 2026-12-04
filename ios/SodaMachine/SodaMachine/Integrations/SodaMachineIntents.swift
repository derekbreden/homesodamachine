import AppIntents
import Foundation
import WidgetKit

// ────────────────────────────────────────────────────────────
// App Intents & Siri Shortcuts for Soda Machine.
//
// Dependencies (`BLEManager`, `MachineDirectory`) are registered
// via `AppDependencyManager.shared.add(...)` at app startup.
// ────────────────────────────────────────────────────────────

struct CheckSodaMachineIntent: AppIntent {
    nonisolated static let title: LocalizedStringResource = "Check Soda Machine"
    nonisolated static let description: IntentDescription? = IntentDescription(
        "Checks your soda machine’s temperature, cooling state, active flavor, reservoir levels, and urgent alerts."
    )
    nonisolated static let supportedModes: IntentModes = [.background, .foreground(.dynamic)]

    @Dependency var ble: BLEManager
    @Dependency var directory: MachineDirectory

    nonisolated init() {}

    @MainActor
    func perform() async throws -> some IntentResult & ProvidesDialog {
        if ble.canChange && !ble.statusIsLive {
            _ = await ble.readStatus()
        }

        let liveSnapshot = LiveActivityController.buildSnapshot(ble: ble, directory: directory)
        if let liveSnapshot {
            WidgetSnapshotStore.save(liveSnapshot)
        }

        guard let snapshot = liveSnapshot ?? WidgetSnapshotStore.load() else {
            return .result(dialog: "No soda machine is set up yet. Open Soda Machine to add your machine.")
        }

        let spoken = Self.formatStatusDialog(for: snapshot)
        return .result(dialog: "\(spoken)")
    }

    nonisolated static func formatStatusDialog(for snapshot: WidgetMachineSnapshot) -> String {
        var parts: [String] = []

        if snapshot.hasUrgentAlert, let alert = snapshot.urgentTitle {
            parts.append("Alert on \(snapshot.name): \(alert).")
        }

        if snapshot.tankTenthsC != nil {
            parts.append("\(snapshot.name) is at \(snapshot.formattedTankTemperature), \(snapshot.coolingLabel.lowercased()).")
        } else {
            parts.append("\(snapshot.name): \(snapshot.coolingLabel.lowercased()).")
        }

        if let active = snapshot.flavors.first(where: \.onTap) {
            let ratioPart = active.ratio.map { " at 1 to \($0)" } ?? ""
            parts.append("\(active.name) is on tap\(ratioPart).")
        }

        if !snapshot.flavors.isEmpty {
            let levelSummary = snapshot.flavors.map { flavor in
                "\(flavor.name) \(levelWord(flavor.level))"
            }.joined(separator: ", ")
            parts.append("Reservoirs: \(levelSummary).")
        }

        if !snapshot.connected && !snapshot.isDemo {
            parts.append("Showing last known readings.")
        }

        return parts.joined(separator: " ")
    }

    private nonisolated static func levelWord(_ level: Int?) -> String {
        guard let level else { return "unknown" }
        switch level {
        case ...0: return "empty"
        case 1: return "low"
        case 2: return "half full"
        case 3: return "high"
        default: return "full"
        }
    }
}

struct SwitchActiveFlavorIntent: AppIntent {
    nonisolated static let title: LocalizedStringResource = "Switch Active Flavor"
    nonisolated static let description: IntentDescription? = IntentDescription(
        "Switches the flavor on tap on your soda machine."
    )
    nonisolated static let supportedModes: IntentModes = .foreground(.immediate)

    @Parameter(
        title: "Flavor",
        description: "Flavor number (1 or 2). Leave empty to switch to the other flavor.",
        inclusiveRange: (lowerBound: 1, upperBound: 2)
    )
    var flavorNumber: Int?

    @Dependency var ble: BLEManager
    @Dependency var directory: MachineDirectory

    nonisolated init() {}

    @MainActor
    func perform() async throws -> some IntentResult & ProvidesDialog {
        guard let machine = directory.current else {
            return .result(dialog: "No soda machine is selected. Open Soda Machine to choose one.")
        }
        if let flavorNumber, !(1...2).contains(flavorNumber) {
            return .result(dialog: "Choose flavor 1 or flavor 2.")
        }

        guard await LiveActivityController.waitForLink(ble: ble, timeout: .seconds(6)) else {
            return .result(dialog: "Couldn’t reach \(machine.displayName) right now. Check Wi-Fi or move closer.")
        }

        if ble.stampedSettingsSupported && ble.settingSnapshot(.selection) == nil {
            _ = await ble.readSetting(.selection)
        } else if ble.appliance.selection == nil {
            _ = await ble.readSelection()
        }

        let currentChannel = ble.settingSnapshot(.selection)?.byte
            ?? ble.appliance.selection?.value.channel
            ?? 0
        let targetChannel = flavorNumber.map { $0 - 1 } ?? (currentChannel == 0 ? 1 : 0)
        let targetName = ble.flavorDisplayName(channel: targetChannel)

        if flavorNumber != nil && targetChannel == currentChannel {
            return .result(dialog: "\(targetName) is already on tap.")
        }

        guard await ble.ensureTrusted(.flavor, channel: targetChannel) else {
            return .result(dialog: "Trust is needed on \(machine.displayName) before switching flavors.")
        }

        if ble.stampedSettingsSupported {
            var base = ble.settingSnapshot(.selection)
            if base == nil {
                _ = await ble.readSetting(.selection)
                base = ble.settingSnapshot(.selection)
            }
            guard let base else {
                return .result(dialog: "Waiting for \(machine.displayName)’s current flavor setting. Try again in a moment.")
            }

            switch await ble.writeSetting(.selection, expected: base.revision, value: Data([UInt8(targetChannel)])) {
            case .accepted:
                refreshWidgetSnapshot()
                return .result(dialog: "\(targetName) is now on tap.")
            case .conflict(let current):
                let actual = ble.flavorDisplayName(channel: current.byte ?? 0)
                refreshWidgetSnapshot()
                return .result(dialog: "The flavor on tap changed elsewhere to \(actual). Try again if you still want \(targetName).")
            case .failure(let failure):
                return .result(dialog: "\(failure.message)")
            }
        } else {
            switch await ble.selectFlavor(targetChannel) {
            case .success:
                refreshWidgetSnapshot()
                return .result(dialog: "\(targetName) is now on tap.")
            case .failure(let error):
                let message = error.message(remoteCapable: ble.hasRemoteTransport(for: ble.current))
                return .result(dialog: "\(message)")
            }
        }
    }

    @MainActor
    private func refreshWidgetSnapshot() {
        if let snapshot = LiveActivityController.buildSnapshot(ble: ble, directory: directory) {
            WidgetSnapshotStore.save(snapshot)
            WidgetCenter.shared.reloadAllTimelines()
            ControlCenter.shared.reloadAllControls()
        }
    }
}

struct SilenceLeakAlarmAppIntent: AppIntent {
    nonisolated static let title: LocalizedStringResource = "Silence Leak Alarm"
    nonisolated static let description: IntentDescription? = IntentDescription(
        "Silences a latched water leak alarm on your soda machine."
    )
    nonisolated static let supportedModes: IntentModes = .foreground(.immediate)

    @Dependency var ble: BLEManager
    @Dependency var directory: MachineDirectory

    nonisolated init() {}

    @MainActor
    func perform() async throws -> some IntentResult & ProvidesDialog {
        guard let machine = directory.current else {
            return .result(dialog: "No soda machine is selected. Open Soda Machine to choose one.")
        }

        guard await LiveActivityController.waitForLink(ble: ble, timeout: .seconds(6)) else {
            return .result(dialog: "Couldn’t reach \(machine.displayName) right now. Check Wi-Fi or move closer.")
        }

        let result = await ble.sendLeakClear(.silence)
        if let snapshot = LiveActivityController.buildSnapshot(ble: ble, directory: directory) {
            WidgetSnapshotStore.save(snapshot)
            WidgetCenter.shared.reloadAllTimelines()
            ControlCenter.shared.reloadAllControls()
        }

        switch result {
        case .success:
            if ble.appliance.protection?.value.leakLatched == true {
                return .result(dialog: "The leak alarm on \(machine.displayName) is silenced. Dry the base before resetting.")
            }
            return .result(dialog: "Sent silence to \(machine.displayName). No leak alarm is active.")
        case .failure(let error):
            let message = error.message(remoteCapable: ble.hasRemoteTransport(for: ble.current))
            return .result(dialog: "\(message)")
        }
    }
}

nonisolated struct SodaMachineShortcuts: AppShortcutsProvider {
    static var shortcutTileColor: ShortcutTileColor { .blue }

    static var appShortcuts: [AppShortcut] {
        AppShortcut(
            intent: CheckSodaMachineIntent(),
            phrases: [
                "Check my \(.applicationName)",
                "Check \(.applicationName) status",
                "How is my \(.applicationName)",
            ],
            shortTitle: "Check Machine",
            systemImageName: "drop.fill"
        )
        AppShortcut(
            intent: SwitchActiveFlavorIntent(),
            phrases: [
                "Switch flavor on \(.applicationName)",
                "Change flavor on \(.applicationName)",
            ],
            shortTitle: "Switch Flavor",
            systemImageName: "arrow.triangle.2.circlepath"
        )
        AppShortcut(
            intent: SilenceLeakAlarmAppIntent(),
            phrases: [
                "Silence \(.applicationName) alarm",
                "Silence leak alarm on \(.applicationName)",
            ],
            shortTitle: "Silence Alarm",
            systemImageName: "bell.slash.fill"
        )
    }
}
