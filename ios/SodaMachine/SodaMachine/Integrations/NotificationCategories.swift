import Foundation
import UserNotifications
import WidgetKit
import os

private let log = Logger(subsystem: "com.derekbreden.SodaMachine", category: "Notifications")

/// Action produced when the user taps a notification banner or one of its action buttons.
nonisolated enum PendingNotificationAction: Equatable, Sendable {
    case silenceLeak(unit: String?)
    case open(PushNotificationTap)

    static func from(actionIdentifier: String, unit: String?, code: String) -> PendingNotificationAction? {
        if actionIdentifier == UNNotificationDismissActionIdentifier {
            return nil
        }
        let normalizedUnit = unit?
            .trimmingCharacters(in: .whitespacesAndNewlines)
            .uppercased()
        let cleanUnit = (normalizedUnit?.isEmpty == false) ? normalizedUnit : nil

        if actionIdentifier == MachineNotificationCategory.silenceLeakAction {
            return .silenceLeak(unit: cleanUnit)
        }
        return .open(PushNotificationTap(unit: cleanUnit, code: code))
    }

    static func from(response: UNNotificationResponse) -> PendingNotificationAction? {
        let userInfo = response.notification.request.content.userInfo
        let unit = userInfo["unit"] as? String
        let code = (userInfo["code"] as? String)
            ?? (userInfo["event"] as? String)
            ?? ""
        return from(actionIdentifier: response.actionIdentifier, unit: unit, code: code)
    }
}

/// Registers actionable notification categories (e.g. Silence alarm on leak alerts)
/// and executes notification hand-off actions once the machine link is up.
enum NotificationCategories {
    static func register() {
        let silenceAction = UNNotificationAction(
            identifier: MachineNotificationCategory.silenceLeakAction,
            title: "Silence alarm",
            options: [.foreground],
            icon: UNNotificationActionIcon(systemImageName: "bell.slash.fill")
        )
        let openAction = UNNotificationAction(
            identifier: MachineNotificationCategory.openMachineAction,
            title: "Open machine",
            options: [.foreground],
            icon: UNNotificationActionIcon(systemImageName: "drop.fill")
        )
        let leakCategory = UNNotificationCategory(
            identifier: MachineNotificationCategory.leakAlert,
            actions: [silenceAction, openAction],
            intentIdentifiers: [],
            options: [.customDismissAction]
        )
        UNUserNotificationCenter.current().setNotificationCategories([leakCategory])
    }

    /// Selects the target unit (when known), navigates to Water & sensors if a navigator
    /// is provided, waits briefly for Cloud/LAN/BLE link, and sends `LeakClearAction.silence`.
    @discardableResult
    static func performSilenceLeak(
        unit: String?,
        ble: BLEManager,
        directory: MachineDirectory,
        nav: Navigator? = nil,
        selectMachine: ((KnownMachine) -> Void)? = nil,
        timeout: Duration = .seconds(8)
    ) async -> Result<BridgeAnswer, BridgeError> {
        if let unit, !unit.isEmpty,
           let target = directory.machine(unit: unit),
           target.supported,
           directory.current?.id != target.id {
            if let selectMachine {
                selectMachine(target)
            } else {
                ble.select(target)
            }
        }

        if let nav, !nav.locked {
            nav.managing = false
            nav.navigate(to: .settings, route: .waterSensors)
        }

        guard await LiveActivityController.waitForLink(ble: ble, timeout: timeout) else {
            log.info("Silence alarm from notification timed out waiting for link")
            return .failure(.offline)
        }

        let result = await ble.sendLeakClear(.silence)
        if let snapshot = LiveActivityController.buildSnapshot(ble: ble, directory: directory) {
            WidgetSnapshotStore.save(snapshot)
            WidgetCenter.shared.reloadAllTimelines()
            ControlCenter.shared.reloadAllControls()
        }
        return result
    }
}
