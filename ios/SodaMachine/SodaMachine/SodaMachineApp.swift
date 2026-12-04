import AppIntents
import SwiftUI
import UIKit
import UserNotifications

final class AppDelegate: NSObject, UIApplicationDelegate, UNUserNotificationCenterDelegate {
    var onRegisterDeviceToken: ((Data) -> Void)?
    var onFailToRegister: ((Error) -> Void)?
    var onNotificationAction: ((PendingNotificationAction) -> Void)?
    private var pendingDeviceToken: Data?
    private var pendingError: Error?
    private var pendingAction: PendingNotificationAction?

    func application(
        _ application: UIApplication,
        didFinishLaunchingWithOptions launchOptions: [UIApplication.LaunchOptionsKey: Any]? = nil
    ) -> Bool {
        UNUserNotificationCenter.current().delegate = self
        NotificationCategories.register()
        BackgroundTransferKeeper.register()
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

    func attach(
        pushManager: CloudPushManager,
        ble: BLEManager,
        directory: MachineDirectory,
        liveActivities: LiveActivityController
    ) {
        onRegisterDeviceToken = { [weak pushManager] token in
            pushManager?.didRegisterForRemoteNotifications(deviceToken: token)
        }
        onFailToRegister = { [weak pushManager] error in
            pushManager?.didFailToRegisterForRemoteNotifications(error: error)
        }
        onNotificationAction = { [weak pushManager, weak ble, weak directory, weak liveActivities] action in
            switch action {
            case .open(let tap):
                pushManager?.handleNotificationTap(tap)
            case .silenceLeak(let unit):
                pushManager?.handleNotificationTap(PushNotificationTap(unit: unit, code: "water_leak"))
                guard let ble, let directory else { return }
                Task {
                    _ = await NotificationCategories.performSilenceLeak(
                        unit: unit,
                        ble: ble,
                        directory: directory
                    )
                    liveActivities?.sync(ble: ble, directory: directory)
                }
            }
        }
        if let token = pendingDeviceToken {
            pendingDeviceToken = nil
            pushManager.didRegisterForRemoteNotifications(deviceToken: token)
        }
        if let error = pendingError {
            pendingError = nil
            pushManager.didFailToRegisterForRemoteNotifications(error: error)
        }
        if let action = pendingAction {
            pendingAction = nil
            onNotificationAction?(action)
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
        guard let action = PendingNotificationAction.from(response: response) else { return }
        await MainActor.run {
            if let onNotificationAction = self.onNotificationAction {
                onNotificationAction(action)
            } else {
                self.pendingAction = action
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
    @State private var liveActivities = LiveActivityController()
    @Environment(\.scenePhase) private var scenePhase

    init() {
        let directory = MachineDirectory()
        let bleManager = BLEManager(directory: directory)
        let pushManager = CloudPushManager(directory: directory, credentials: bleManager.lanCredentials)
        bleManager.pushManager = pushManager
        AppDependencyManager.shared.add(dependency: directory)
        AppDependencyManager.shared.add(dependency: bleManager)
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
                .environment(liveActivities)
                .task {
                    appDelegate.attach(
                        pushManager: pushManager,
                        ble: bleManager,
                        directory: directory,
                        liveActivities: liveActivities
                    )
                    liveActivities.sync(ble: bleManager, directory: directory)
                    await pushManager.refreshAuthorizationStatus()
                    await firmwareCatalog.refreshIfStale()
                }
                .onChange(of: scenePhase) { _, phase in
                    if phase == .active {
                        bleManager.handleReturnToForeground()
                        access.becameActive()
                        liveActivities.sync(ble: bleManager, directory: directory)
                        Task {
                            await pushManager.handleReturnToForeground()
                            await firmwareCatalog.refreshIfStale()
                        }
                    } else if phase == .background {
                        liveActivities.sync(ble: bleManager, directory: directory)
                        bleManager.handleEnterBackground()
                    }
                }
        }
    }
}
