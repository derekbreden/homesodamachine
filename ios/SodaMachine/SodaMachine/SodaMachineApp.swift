import SwiftUI
import UIKit
import UserNotifications

final class AppDelegate: NSObject, UIApplicationDelegate, UNUserNotificationCenterDelegate {
    var onRegisterDeviceToken: ((Data) -> Void)?
    var onFailToRegister: ((Error) -> Void)?
    private var pendingDeviceToken: Data?
    private var pendingError: Error?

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
        if let token = pendingDeviceToken {
            pendingDeviceToken = nil
            pushManager.didRegisterForRemoteNotifications(deviceToken: token)
        }
        if let error = pendingError {
            pendingError = nil
            pushManager.didFailToRegisterForRemoteNotifications(error: error)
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
        // Opening the notification brings the app to the foreground on the active machine.
    }
}

@main
struct SodaMachineApp: App {
    @UIApplicationDelegateAdaptor(AppDelegate.self) private var appDelegate
    @State private var directory: MachineDirectory
    @State private var bleManager: BLEManager
    @State private var pushManager: CloudPushManager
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
                .environment(access)
                .environment(mix)
                .environment(writer)
                .task {
                    appDelegate.attach(pushManager: pushManager)
                    await pushManager.refreshAuthorizationStatus()
                }
                .onChange(of: scenePhase) { _, phase in
                    if phase == .active {
                        bleManager.handleReturnToForeground()
                        access.becameActive()
                        Task { await pushManager.handleReturnToForeground() }
                    } else if phase == .background {
                        bleManager.handleEnterBackground()
                    }
                }
        }
    }
}
