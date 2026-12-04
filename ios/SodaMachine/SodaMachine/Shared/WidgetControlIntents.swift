import AppIntents
import Foundation
import WidgetKit

// ────────────────────────────────────────────────────────────
// Shared Control Center & widget intents.
//
// Compiled into BOTH SodaMachine and SodaMachineWidgets.
// Must not reference BLEManager or any main-app-only types.
// ────────────────────────────────────────────────────────────

/// Pending action hand-off from Control Center into the foreground app so
/// BLE / Wi-Fi / Cloud links execute changes safely with Trust and CAS.
nonisolated enum PendingControlAction: String, Codable, Equatable, Hashable, Sendable {
    case openMachine
    case switchFlavor
    case silenceLeak

    static let didEnqueueNotification = Notification.Name("com.derekbreden.SodaMachine.pendingControlAction")

    static func save(_ action: PendingControlAction?, to defaults: UserDefaults = AppGroup.sharedDefaults) {
        guard let action else {
            defaults.removeObject(forKey: AppGroup.pendingIntentActionKey)
            return
        }
        if let data = try? JSONEncoder().encode(action) {
            defaults.set(data, forKey: AppGroup.pendingIntentActionKey)
        }
    }

    static func load(from defaults: UserDefaults = AppGroup.sharedDefaults) -> PendingControlAction? {
        if let data = defaults.data(forKey: AppGroup.pendingIntentActionKey),
           let decoded = try? JSONDecoder().decode(PendingControlAction.self, from: data) {
            return decoded
        }
        if let raw = defaults.string(forKey: AppGroup.pendingIntentActionKey) {
            return PendingControlAction(rawValue: raw)
        }
        return nil
    }

    @discardableResult
    static func consume(from defaults: UserDefaults = AppGroup.sharedDefaults) -> PendingControlAction? {
        let pending = load(from: defaults)
        if pending != nil {
            defaults.removeObject(forKey: AppGroup.pendingIntentActionKey)
        }
        return pending
    }
}

/// Opens Soda Machine to the current machine overview.
nonisolated struct OpenMachineControlIntent: AppIntent {
    static let title: LocalizedStringResource = "Open Soda Machine"
    static let description: IntentDescription? = IntentDescription("Opens Soda Machine to your active machine.")
    static let supportedModes: IntentModes = .foreground(.immediate)
    static let isDiscoverable = false

    func perform() async throws -> some IntentResult {
        PendingControlAction.save(.openMachine)
        NotificationCenter.default.post(name: PendingControlAction.didEnqueueNotification, object: nil)
        return .result()
    }
}

/// Opens Soda Machine and switches the flavor on tap using Trust and compare-and-swap settings.
nonisolated struct SwitchFlavorControlIntent: AppIntent {
    static let title: LocalizedStringResource = "Switch Flavor"
    static let description: IntentDescription? = IntentDescription("Opens Soda Machine and switches the flavor on tap.")
    static let supportedModes: IntentModes = .foreground(.immediate)
    static let isDiscoverable = false

    func perform() async throws -> some IntentResult {
        PendingControlAction.save(.switchFlavor)
        NotificationCenter.default.post(name: PendingControlAction.didEnqueueNotification, object: nil)
        WidgetCenter.shared.reloadAllTimelines()
        return .result()
    }
}

/// Opens Soda Machine and silences a latched water leak alarm over BLE, Wi-Fi, or Cloud.
nonisolated struct SilenceLeakControlIntent: AppIntent {
    static let title: LocalizedStringResource = "Silence Leak Alarm"
    static let description: IntentDescription? = IntentDescription("Opens Soda Machine and silences an active water leak alarm.")
    static let supportedModes: IntentModes = .foreground(.immediate)
    static let isDiscoverable = false

    func perform() async throws -> some IntentResult {
        PendingControlAction.save(.silenceLeak)
        NotificationCenter.default.post(name: PendingControlAction.didEnqueueNotification, object: nil)
        WidgetCenter.shared.reloadAllTimelines()
        return .result()
    }
}
