import Foundation
import Security
import os

private let log = Logger(subsystem: "com.derekbreden.SodaMachine", category: "LanKeys")

/// Per-machine push notification preferences stored locally and mirrored to
/// homesodamachine.com/api/cloud/push.
struct PushPreference: Codable, Equatable, Sendable {
    var enabled: Bool = false
    var lowFlavor: Bool = false
}

/// Keychain-backed store for per-machine LAN HSML credentials and Cloud Relay
/// tokens, keyed by uppercase 6-hex-character unit id, plus device-local
/// transport and per-unit notification preferences. Cached in memory so SwiftUI
/// reads do not hit the Keychain on every render.
@Observable
final class LanCredentialStore {
    private static let lanService = "com.derekbreden.SodaMachine.lan-key"
    private static let cloudTokenService = "com.derekbreden.SodaMachine.cloud-token"
    private static let localWifiKey = "localWifiEnabled"
    private static let pushPrefsKey = "cloudPushPreferences"

    /// Incremented whenever any credential or preference changes so views
    /// reading credentials re-evaluate.
    private(set) var version = 0

    /// Opt-in direct local LAN (Bonjour + TCP) without homesodamachine.com.
    /// Defaults to false so iOS never triggers the Local Network permission
    /// dialog unless the user explicitly enables it.
    var localWifiEnabled: Bool {
        didSet {
            UserDefaults.standard.set(localWifiEnabled, forKey: Self.localWifiKey)
            version += 1
        }
    }

    @ObservationIgnored private var lanCache: [String: LanCredential?] = [:]
    @ObservationIgnored private var cloudTokenCache: [String: Data?] = [:]
    @ObservationIgnored private var pushPrefsCache: [String: PushPreference] = [:]

    init() {
        self.localWifiEnabled = UserDefaults.standard.bool(forKey: Self.localWifiKey)
        if let raw = UserDefaults.standard.data(forKey: Self.pushPrefsKey),
           let decoded = try? JSONDecoder().decode([String: PushPreference].self, from: raw) {
            self.pushPrefsCache = decoded
        }
    }

    // ── Per-bond HSML LAN credential (shared by LAN and Cloud Relay) ─────

    func load(unit: String) -> LanCredential? {
        let account = normalize(unit)
        guard !account.isEmpty else { return nil }
        if let cached = lanCache[account] { return cached }

        guard let data = loadKeychain(service: Self.lanService, account: account),
              let cred = try? JSONDecoder().decode(LanCredential.self, from: data),
              cred.isValid else {
            lanCache[account] = .some(nil)
            return nil
        }
        lanCache[account] = cred
        return cred
    }

    func save(_ credential: LanCredential, unit: String) {
        let account = normalize(unit)
        guard !account.isEmpty, credential.isValid else { return }
        guard let data = try? JSONEncoder().encode(credential) else { return }
        guard saveKeychain(data, service: Self.lanService, account: account) else { return }
        lanCache[account] = credential
        version += 1
    }

    func delete(unit: String) {
        let account = normalize(unit)
        guard !account.isEmpty else { return }
        deleteKeychain(service: Self.lanService, account: account)
        lanCache[account] = .some(nil)
        version += 1
    }

    // ── Per-machine 32-byte Cloud Relay / Push token ─────────────────────

    func loadCloudToken(unit: String) -> Data? {
        let account = normalize(unit)
        guard !account.isEmpty else { return nil }
        if let cached = cloudTokenCache[account] { return cached }

        guard let data = loadKeychain(service: Self.cloudTokenService, account: account),
              data.count == LanProtocol.cloudTokenLen else {
            cloudTokenCache[account] = .some(nil)
            return nil
        }
        cloudTokenCache[account] = data
        return data
    }

    func saveCloudToken(_ token: Data, unit: String) {
        let account = normalize(unit)
        guard !account.isEmpty, token.count == LanProtocol.cloudTokenLen else { return }
        guard saveKeychain(token, service: Self.cloudTokenService, account: account) else { return }
        cloudTokenCache[account] = token
        version += 1
    }

    func deleteCloudToken(unit: String) {
        let account = normalize(unit)
        guard !account.isEmpty else { return }
        deleteKeychain(service: Self.cloudTokenService, account: account)
        cloudTokenCache[account] = .some(nil)
        version += 1
    }

    // ── Per-unit push notification preferences ───────────────────────────

    func pushPreference(unit: String) -> PushPreference {
        _ = version
        let account = normalize(unit)
        guard !account.isEmpty else { return PushPreference() }
        return pushPrefsCache[account] ?? PushPreference()
    }

    func savePushPreference(_ preference: PushPreference, unit: String) {
        let account = normalize(unit)
        guard !account.isEmpty else { return }
        pushPrefsCache[account] = preference
        persistPushPreferences()
        version += 1
    }

    func deletePushPreference(unit: String) {
        let account = normalize(unit)
        guard !account.isEmpty else { return }
        pushPrefsCache.removeValue(forKey: account)
        persistPushPreferences()
        version += 1
    }

    /// Removes all stored LAN keys, cloud tokens, and push preferences for a unit.
    func deleteAll(unit: String) {
        let account = normalize(unit)
        guard !account.isEmpty else { return }
        deleteKeychain(service: Self.lanService, account: account)
        deleteKeychain(service: Self.cloudTokenService, account: account)
        lanCache[account] = .some(nil)
        cloudTokenCache[account] = .some(nil)
        pushPrefsCache.removeValue(forKey: account)
        persistPushPreferences()
        version += 1
    }

    // ── Keychain & persistence helpers ───────────────────────────────────

    private func loadKeychain(service: String, account: String) -> Data? {
        let query: [String: Any] = [
            kSecClass as String: kSecClassGenericPassword,
            kSecAttrService as String: service,
            kSecAttrAccount as String: account,
            kSecReturnData as String: true,
            kSecMatchLimit as String: kSecMatchLimitOne,
        ]
        var result: AnyObject?
        let status = SecItemCopyMatching(query as CFDictionary, &result)
        guard status == errSecSuccess, let data = result as? Data else {
            if status != errSecItemNotFound && status != errSecSuccess {
                log.error("Keychain load failed (\(service)) for \(account): \(status)")
            }
            return nil
        }
        return data
    }

    private func saveKeychain(_ data: Data, service: String, account: String) -> Bool {
        let deleteQuery: [String: Any] = [
            kSecClass as String: kSecClassGenericPassword,
            kSecAttrService as String: service,
            kSecAttrAccount as String: account,
        ]
        SecItemDelete(deleteQuery as CFDictionary)

        let addQuery: [String: Any] = [
            kSecClass as String: kSecClassGenericPassword,
            kSecAttrService as String: service,
            kSecAttrAccount as String: account,
            kSecAttrAccessible as String: kSecAttrAccessibleAfterFirstUnlockThisDeviceOnly,
            kSecValueData as String: data,
        ]
        let status = SecItemAdd(addQuery as CFDictionary, nil)
        if status != errSecSuccess {
            log.error("Keychain save failed (\(service)) for \(account): \(status)")
            return false
        }
        return true
    }

    private func deleteKeychain(service: String, account: String) {
        let query: [String: Any] = [
            kSecClass as String: kSecClassGenericPassword,
            kSecAttrService as String: service,
            kSecAttrAccount as String: account,
        ]
        let status = SecItemDelete(query as CFDictionary)
        if status != errSecSuccess && status != errSecItemNotFound {
            log.error("Keychain delete failed (\(service)) for \(account): \(status)")
        }
    }

    private func persistPushPreferences() {
        if let data = try? JSONEncoder().encode(pushPrefsCache) {
            UserDefaults.standard.set(data, forKey: Self.pushPrefsKey)
        }
    }

    private func normalize(_ unit: String) -> String {
        unit.trimmingCharacters(in: .whitespacesAndNewlines).uppercased()
    }
}
