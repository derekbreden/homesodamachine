import SwiftUI
import UIKit
import UserNotifications

final class AppDelegate: NSObject, UIApplicationDelegate, UNUserNotificationCenterDelegate {
    var onRegisterDeviceToken: ((Data) -> Void)?
    var onFailToRegister: ((Error) -> Void)?
    var onNotificationTap: ((PushNotificationTap) -> Void)?
    private var pendingDeviceToken: Data?
    private var pendingError: Error?
    private var pendingTap: PushNotificationTap?

    func application(
        _ application: UIApplication,
        didFinishLaunchingWithOptions launchOptions: [UIApplication.LaunchOptionsKey: Any]? = nil
    ) -> Bool {
        UNUserNotificationCenter.current().delegate = self
        return true
    }

    func application(
        _ application: UIApplication,
        didRegisterForRemoteNotificationsWithDeviceToken deviceToken: Data
    ) {
        if let onRegisterDeviceToken {
            onRegisterDeviceToken(deviceToken)
        } else {
            pendingDeviceToken = deviceToken
        }
    }

    func application(
        _ application: UIApplication,
        didFailToRegisterForRemoteNotificationsWithError error: Error
    ) {
        if let onFailToRegister {
            onFailToRegister(error)
        } else {
            pendingError = error
        }
    }

    func attach(pushManager: CloudPushManager) {
        onRegisterDeviceToken = { [weak pushManager] token in
            pushManager?.didRegisterForRemoteNotifications(deviceToken: token)
        }
        onFailToRegister = { [weak pushManager] error in
            pushManager?.didFailToRegisterForRemoteNotifications(error: error)
        }
        onNotificationTap = { [weak pushManager] tap in
            pushManager?.handleNotificationTap(tap)
        }
        if let token = pendingDeviceToken {
            pendingDeviceToken = nil
            pushManager.didRegisterForRemoteNotifications(deviceToken: token)
        }
        if let error = pendingError {
            pendingError = nil
            pushManager.didFailToRegisterForRemoteNotifications(error: error)
        }
        if let tap = pendingTap {
            pendingTap = nil
            pushManager.handleNotificationTap(tap)
        }
    }

    /// Show banners and play alert sound even while the app is open in the foreground.
    nonisolated func userNotificationCenter(
        _ center: UNUserNotificationCenter,
        willPresent notification: UNNotification
    ) async -> UNNotificationPresentationOptions {
        [.banner, .sound, .list]
    }

    nonisolated func userNotificationCenter(
        _ center: UNUserNotificationCenter,
        didReceive response: UNNotificationResponse
    ) async {
        let userInfo = response.notification.request.content.userInfo
        let rawUnit = (userInfo["unit"] as? String)?
            .trimmingCharacters(in: .whitespacesAndNewlines)
            .uppercased()
        let unit = (rawUnit?.isEmpty == false) ? rawUnit : nil
        let code = (userInfo["code"] as? String)
            ?? (userInfo["event"] as? String)
            ?? ""
        let tap = PushNotificationTap(unit: unit, code: code)
        await MainActor.run {
            if let onNotificationTap = self.onNotificationTap {
                onNotificationTap(tap)
            } else {
                self.pendingTap = tap
            }
        }
    }
}

@main
struct SodaMachineApp: App {
    @UIApplicationDelegateAdaptor(AppDelegate.self) private var appDelegate
    @State private var directory: MachineDirectory
    @State private var bleManager: BLEManager
    @State private var pushManager: CloudPushManager
    @State private var firmwareCatalog = FirmwareCatalog()
    @State private var writer: SettingWriter
    @State private var mix: MixController
    @State private var access: MachineAccess
    @Environment(\.scenePhase) private var scenePhase

    init() {
        let directory = MachineDirectory()
        let bleManager = BLEManager(directory: directory)
        let pushManager = CloudPushManager(directory: directory, credentials: bleManager.lanCredentials)
        bleManager.pushManager = pushManager
        _directory = State(initialValue: directory)
        _bleManager = State(initialValue: bleManager)
        _pushManager = State(initialValue: pushManager)
        _writer = State(initialValue: SettingWriter(ble: bleManager))
        _mix = State(initialValue: MixController(ble: bleManager, changes: MixChanges()))
        _access = State(initialValue: MachineAccess(directory: directory, ble: bleManager))
    }

    var body: some Scene {
        WindowGroup {
            RootView()
                .tint(Theme.controlTint)
                .preferredColorScheme(.dark)
                .environment(bleManager)
                .environment(directory)
                .environment(pushManager)
                .environment(firmwareCatalog)
                .environment(access)
                .environment(mix)
                .environment(writer)
                .task {
                    appDelegate.attach(pushManager: pushManager)
                    await pushManager.refreshAuthorizationStatus()
                    await firmwareCatalog.refreshIfStale()
                }
                .onChange(of: scenePhase) { _, phase in
                    if phase == .active {
                        bleManager.handleReturnToForeground()
                        access.becameActive()
                        Task {
                            await pushManager.handleReturnToForeground()
                            await firmwareCatalog.refreshIfStale()
                        }
                    } else if phase == .background {
                        bleManager.handleEnterBackground()
                    }
                }
        }
    }
}
