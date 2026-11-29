import Foundation
import UIKit
import UserNotifications
import os

private let log = Logger(subsystem: "com.derekbreden.SodaMachine", category: "Push")

/// Manages APNs permission, device token capture from AppDelegate, and
/// per-machine registration with `<origin>/api/cloud/push`.
@MainActor
@Observable
final class CloudPushManager {
    private static let tokenDefaultsKey = "apnsDeviceTokenHex"

    var authorizationStatus: UNAuthorizationStatus = .notDetermined
    private(set) var deviceTokenHex: String?
    private(set) var syncing = false
    var lastError: String?
    var registrationError: String?

    @ObservationIgnored private let directory: MachineDirectory
    @ObservationIgnored private let credentials: LanCredentialStore
    @ObservationIgnored private var lastSyncedSignature: [String: String] = [:]

    static var currentTzMin: Int {
        TimeZone.current.secondsFromGMT() / 60
    }

    static var isSandbox: Bool {
        #if DEBUG
        return true
        #else
        return false
        #endif
    }

    private struct PushPutPayload: Encodable {
        let unit: String
        let token: String
        let keyId: String
        let deviceToken: String
        let enabled: Bool
        let lowFlavor: Bool
        let tzMin: Int
        let sandbox: Bool
    }

    private struct PushDeletePayload: Encodable {
        let unit: String
        let token: String
        let keyId: String
        let deviceToken: String?
    }

    init(directory: MachineDirectory, credentials: LanCredentialStore) {
        self.directory = directory
        self.credentials = credentials
        self.deviceTokenHex = UserDefaults.standard.string(forKey: Self.tokenDefaultsKey)
    }

    var isAuthorized: Bool {
        switch authorizationStatus {
        case .authorized, .provisional, .ephemeral: return true
        default: return false
        }
    }

    /// Reads the current iOS notification authorization status without prompting.
    /// If already authorized, requests a fresh APNs device token from iOS.
    func refreshAuthorizationStatus() async {
        let settings = await UNUserNotificationCenter.current().notificationSettings()
        authorizationStatus = settings.authorizationStatus
        if isAuthorized {
            UIApplication.shared.registerForRemoteNotifications()
        }
    }

    /// Prompts for notification permission when `.notDetermined`, and kicks off
    /// APNs registration when allowed.
    func requestAuthorizationIfNeeded() async -> Bool {
        await refreshAuthorizationStatus()
        switch authorizationStatus {
        case .authorized, .provisional, .ephemeral:
            UIApplication.shared.registerForRemoteNotifications()
            return true
        case .notDetermined:
            do {
                let granted = try await UNUserNotificationCenter.current()
                    .requestAuthorization(options: [.alert, .sound, .badge])
                await refreshAuthorizationStatus()
                if granted {
                    UIApplication.shared.registerForRemoteNotifications()
                }
                return granted
            } catch {
                log.error("Notification permission request failed: \(error.localizedDescription)")
                lastError = "Couldn’t request notification permission."
                return false
            }
        case .denied:
            return false
        @unknown default:
            return false
        }
    }

    func handleReturnToForeground() async {
        await refreshAuthorizationStatus()
        await syncAllEnabledUnits(force: false)
    }

    func didRegisterForRemoteNotifications(deviceToken: Data) {
        let hex = LanProtocol.hexLower(deviceToken)
        registrationError = nil
        let changed = deviceTokenHex != hex
        deviceTokenHex = hex
        UserDefaults.standard.set(hex, forKey: Self.tokenDefaultsKey)
        if changed {
            lastSyncedSignature.removeAll()
            log.info("Registered APNs device token (\(hex.count) hex chars, sandbox=\(Self.isSandbox))")
        }
        Task { await syncAllEnabledUnits(force: false) }
    }

    func didFailToRegisterForRemoteNotifications(error: Error) {
        log.error("APNs registration failed: \(error.localizedDescription)")
        registrationError = error.localizedDescription
    }

    // ── User preference mutations ────────────────────────────────────────

    func setNotificationsEnabled(_ enabled: Bool, unit: String) async {
        let normalized = normalize(unit)
        guard !normalized.isEmpty else { return }
        lastError = nil

        var pref = credentials.pushPreference(unit: normalized)
        if enabled {
            let allowed = await requestAuthorizationIfNeeded()
            guard allowed else {
                pref.enabled = false
                credentials.savePushPreference(pref, unit: normalized)
                return
            }
            pref.enabled = true
            credentials.savePushPreference(pref, unit: normalized)
            await syncPush(unit: normalized, force: true)
        } else {
            pref.enabled = false
            credentials.savePushPreference(pref, unit: normalized)
            await syncPush(unit: normalized, force: true)
        }
    }

    func setLowFlavorEnabled(_ lowFlavor: Bool, unit: String) async {
        let normalized = normalize(unit)
        guard !normalized.isEmpty else { return }
        lastError = nil

        var pref = credentials.pushPreference(unit: normalized)
        pref.lowFlavor = lowFlavor
        credentials.savePushPreference(pref, unit: normalized)
        if pref.enabled {
            await syncPush(unit: normalized, force: true)
        }
    }

    // ── Server sync (<origin>/api/cloud/push) ────────────────────────────

    func syncIfNeeded(unit: String) async {
        let normalized = normalize(unit)
        guard !normalized.isEmpty else { return }
        let pref = credentials.pushPreference(unit: normalized)
        guard pref.enabled else { return }
        await refreshAuthorizationStatus()
        await syncPush(unit: normalized, force: false)
    }

    func syncAllEnabledUnits(force: Bool = false) async {
        let units = Set(directory.known.compactMap { m -> String? in
            guard !m.isDemo, !m.unit.isEmpty else { return nil }
            return normalize(m.unit)
        })
        for unit in units {
            if credentials.pushPreference(unit: unit).enabled {
                await syncPush(unit: unit, force: force)
            }
        }
    }

    func syncPush(unit: String, force: Bool = true) async {
        let normalized = normalize(unit)
        guard !normalized.isEmpty else { return }
        let pref = credentials.pushPreference(unit: normalized)

        guard let cloudToken = credentials.loadCloudToken(unit: normalized),
              let lanCred = credentials.load(unit: normalized) else {
            return
        }

        let tokenHex = LanProtocol.hexLower(cloudToken)
        let keyIdHex = LanProtocol.hexLower(lanCred.keyId)
        let tzMin = Self.currentTzMin
        let sandbox = Self.isSandbox

        // Turning off notifications without an APNs token removes any server entry by keyId.
        guard let deviceToken = deviceTokenHex, !deviceToken.isEmpty else {
            if !pref.enabled {
                await sendDelete(unit: normalized, tokenHex: tokenHex, keyIdHex: keyIdHex, deviceToken: nil)
                lastSyncedSignature.removeValue(forKey: normalized)
            }
            return
        }

        let signature = "\(tokenHex)|\(keyIdHex)|\(deviceToken)|\(pref.enabled)|\(pref.lowFlavor)|\(tzMin)|\(sandbox)"
        if !force, lastSyncedSignature[normalized] == signature {
            return
        }

        let body = PushPutPayload(
            unit: normalized,
            token: tokenHex,
            keyId: keyIdHex,
            deviceToken: deviceToken,
            enabled: pref.enabled,
            lowFlavor: pref.lowFlavor,
            tzMin: tzMin,
            sandbox: sandbox
        )

        syncing = true
        defer { syncing = false }

        do {
            let url = FirmwareCatalog.origin.appendingPathComponent("api/cloud/push")
            var request = URLRequest(url: url)
            request.httpMethod = "PUT"
            request.cachePolicy = .reloadIgnoringLocalCacheData
            request.timeoutInterval = 15
            request.setValue("application/json", forHTTPHeaderField: "Content-Type")
            request.httpBody = try JSONEncoder().encode(body)

            let (_, response) = try await URLSession.shared.data(for: request)
            guard let http = response as? HTTPURLResponse, (200..<300).contains(http.statusCode) else {
                let code = (response as? HTTPURLResponse)?.statusCode ?? -1
                log.error("PUT /api/cloud/push failed for unit \(normalized): HTTP \(code)")
                lastError = "Couldn’t save notification settings to homesodamachine.com."
                return
            }
            lastError = nil
            lastSyncedSignature[normalized] = signature
            log.info("Synced push registration for unit \(normalized) (enabled=\(pref.enabled), lowFlavor=\(pref.lowFlavor), tzMin=\(tzMin))")
        } catch {
            log.error("PUT /api/cloud/push network error for unit \(normalized): \(error.localizedDescription)")
            lastError = "Couldn’t reach homesodamachine.com to update notifications."
        }
    }

    /// Best-effort server cleanup when a machine is removed from this device.
    func unregisterPush(unit: String, cloudToken: Data, keyId: Data) {
        let normalized = normalize(unit)
        guard !normalized.isEmpty,
              cloudToken.count == LanProtocol.cloudTokenLen,
              keyId.count == LanProtocol.keyIdLen else { return }
        let tokenHex = LanProtocol.hexLower(cloudToken)
        let keyIdHex = LanProtocol.hexLower(keyId)
        let deviceToken = deviceTokenHex
        lastSyncedSignature.removeValue(forKey: normalized)
        Task {
            await sendDelete(unit: normalized, tokenHex: tokenHex, keyIdHex: keyIdHex, deviceToken: deviceToken)
        }
    }

    private func sendDelete(unit: String, tokenHex: String, keyIdHex: String, deviceToken: String?) async {
        do {
            let url = FirmwareCatalog.origin.appendingPathComponent("api/cloud/push")
            var request = URLRequest(url: url)
            request.httpMethod = "DELETE"
            request.cachePolicy = .reloadIgnoringLocalCacheData
            request.timeoutInterval = 15
            request.setValue("application/json", forHTTPHeaderField: "Content-Type")
            request.httpBody = try JSONEncoder().encode(
                PushDeletePayload(unit: unit, token: tokenHex, keyId: keyIdHex, deviceToken: deviceToken)
            )
            let (_, response) = try await URLSession.shared.data(for: request)
            let code = (response as? HTTPURLResponse)?.statusCode ?? -1
            log.info("DELETE /api/cloud/push for unit \(unit): HTTP \(code)")
        } catch {
            log.error("DELETE /api/cloud/push failed for unit \(unit): \(error.localizedDescription)")
        }
    }

    private func normalize(_ unit: String) -> String {
        unit.trimmingCharacters(in: .whitespacesAndNewlines).uppercased()
    }
}
