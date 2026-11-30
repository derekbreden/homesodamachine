import SwiftUI
import UIKit
import UserNotifications

// ────────────────────────────────────────────────────────────
// Machine push alerts: one master switch for safety & fault alerts, plus a
// single optional switch for low flavor reservoirs.
// ────────────────────────────────────────────────────────────

struct NotificationsView: View {
    @Environment(BLEManager.self) var ble
    @Environment(CloudPushManager.self) var push
    @Environment(\.scenePhase) private var scenePhase
    let entry: RouteEntry
    @State private var sendingTest = false
    @State private var testStatusMessage: String?
    @State private var testStatusIsError = false

    private var unit: String { ble.current?.unit ?? "" }
    private var preference: PushPreference {
        unit.isEmpty ? PushPreference() : ble.lanCredentials.pushPreference(unit: unit)
    }
    private var hasCloudCredentials: Bool {
        ble.hasLanCredential(for: ble.current) && ble.hasCloudCredential(for: ble.current)
    }
    private var machineWifiKnownOff: Bool {
        guard !ble.demoMode else { return false }
        if let status = ble.directOtaStatus, !status.wifiUp { return true }
        return false
    }

    var body: some View {
        let pref = preference
        VStack(alignment: .leading, spacing: 22) {
            if ble.demoMode {
                Notice(
                    title: "Notifications aren’t sent for the demo",
                    message: "Turn on notifications on a real machine to get alerts when something needs attention.",
                    icon: "bell"
                )
            } else {
                if push.authorizationStatus == .denied {
                    VStack(alignment: .leading, spacing: 12) {
                        Notice(
                            title: "Notifications are off in Settings",
                            message: "Allow notifications for Soda Machine in iOS Settings so alerts can reach this \(BLEManager.deviceWord).",
                            icon: "bell.slash"
                        )
                        ActionButton(title: "Open Settings", primary: false) {
                            openNotificationSettings()
                        }
                        .frame(maxWidth: 440)
                    }
                }

                if pref.enabled && machineWifiKnownOff {
                    Notice(
                        title: "Machine Wi-Fi is off",
                        message: "Connect your machine to Wi-Fi in Settings on the machine so alerts can reach this \(BLEManager.deviceWord).",
                        icon: "wifi.slash"
                    )
                }

                Panel {
                    Toggle("Notifications", isOn: notificationsBinding)
                        .tint(Theme.accent)
                        .disabled(unit.isEmpty || push.syncing)
                    Note("Gas alarm, water leak, refill, cooling, and offline alerts are included.")
                }

                Panel {
                    Toggle("Low flavor", isOn: lowFlavorBinding)
                        .tint(Theme.accent)
                        .disabled(!pref.enabled || unit.isEmpty || push.syncing)
                    Note("Get alerted when \(ble.flavorDisplayName(channel: 0)) or \(ble.flavorDisplayName(channel: 1)) is running low.")
                }
                .opacity(pref.enabled ? 1 : 0.6)

                if pref.enabled && !hasCloudCredentials {
                    Note("Connect to the machine once so it can finish registering for notifications.")
                } else if push.syncing {
                    HStack(spacing: 10) {
                        ProgressView()
                        Text("Saving…").font(.subheadline).foregroundStyle(Theme.textSecondary)
                    }
                } else if let problem = push.lastError ?? push.registrationError {
                    VStack(alignment: .leading, spacing: 12) {
                        Notice(
                            title: "Couldn’t update notifications",
                            message: problem,
                            icon: "exclamationmark.triangle.fill"
                        )
                        if pref.enabled && hasCloudCredentials {
                            ActionButton(title: "Try again", primary: false) {
                                Task { await push.syncPush(unit: unit, force: true) }
                            }
                            .frame(maxWidth: 440)
                        }
                    }
                }

                if pref.enabled && hasCloudCredentials && push.deviceTokenHex != nil && push.authorizationStatus != .denied {
                    VStack(alignment: .leading, spacing: 10) {
                        ActionButton(title: "Send test notification", primary: false, working: sendingTest) {
                            sendTest()
                        }
                        .disabled(sendingTest || push.syncing)
                        .frame(maxWidth: 440)
                        if let msg = testStatusMessage {
                            Text(msg)
                                .font(.subheadline)
                                .foregroundStyle(testStatusIsError ? Theme.error : Theme.textSecondary)
                                .fixedSize(horizontal: false, vertical: true)
                        }
                    }
                }
            }
        }
        .frame(maxWidth: 560).frame(maxWidth: .infinity, alignment: .leading)
        .task {
            await push.refreshAuthorizationStatus()
            if ble.linked && !ble.demoMode { ble.queryDirectOtaStatus() }
        }
        .onChange(of: scenePhase) { _, phase in
            if phase == .active {
                Task { await push.refreshAuthorizationStatus() }
            }
        }
    }

    private func sendTest() {
        let targetUnit = unit
        guard !targetUnit.isEmpty, !sendingTest else { return }
        sendingTest = true
        testStatusMessage = nil
        testStatusIsError = false
        Task {
            defer { sendingTest = false }
            let result = await push.sendTestNotification(unit: targetUnit)
            switch result {
            case .sent:
                testStatusMessage = "Test notification sent."
                testStatusIsError = false
            case .rateLimited(let retryAfter):
                if let retryAfter, retryAfter > 0 {
                    testStatusMessage = "Please wait \(retryAfter)s before sending another test notification."
                } else {
                    testStatusMessage = "Please wait a moment before sending another test notification."
                }
                testStatusIsError = false
            case .skipped(let reason):
                testStatusMessage = reason
                testStatusIsError = true
            case .failed(let message):
                testStatusMessage = message
                testStatusIsError = true
            }
        }
    }

    private var notificationsBinding: Binding<Bool> {
        Binding(
            get: { preference.enabled && push.authorizationStatus != .denied },
            set: { newValue in
                let targetUnit = unit
                Task { await push.setNotificationsEnabled(newValue, unit: targetUnit) }
            }
        )
    }

    private var lowFlavorBinding: Binding<Bool> {
        Binding(
            get: { preference.lowFlavor },
            set: { newValue in
                let targetUnit = unit
                Task { await push.setLowFlavorEnabled(newValue, unit: targetUnit) }
            }
        )
    }

    private func openNotificationSettings() {
        let raw = UIApplication.openNotificationSettingsURLString
        if let url = URL(string: raw) {
            UIApplication.shared.open(url)
        } else if let fallback = URL(string: UIApplication.openSettingsURLString) {
            UIApplication.shared.open(fallback)
        }
    }
}
