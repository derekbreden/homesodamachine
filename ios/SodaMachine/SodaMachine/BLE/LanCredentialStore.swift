import Foundation
import Security
import os

private let log = Logger(subsystem: "com.derekbreden.SodaMachine", category: "LanKeys")

/// Keychain-backed store for per-machine LAN credentials, keyed by uppercase
/// 6-hex-character unit id. Cached in memory so SwiftUI reads do not hit the
/// Keychain on every render.
@Observable
final class LanCredentialStore {
    private static let service = "com.derekbreden.SodaMachine.lan-key"

    /// Incremented whenever a credential is saved or deleted so views reading
    /// `hasLanCredential(for:)` re-evaluate.
    private(set) var version = 0

    @ObservationIgnored private var cache: [String: LanCredential?] = [:]

    func load(unit: String) -> LanCredential? {
        let account = normalize(unit)
        guard !account.isEmpty else { return nil }
        if let cached = cache[account] { return cached }

        let query: [String: Any] = [
            kSecClass as String: kSecClassGenericPassword,
            kSecAttrService as String: Self.service,
            kSecAttrAccount as String: account,
            kSecReturnData as String: true,
            kSecMatchLimit as String: kSecMatchLimitOne,
        ]
        var result: AnyObject?
        let status = SecItemCopyMatching(query as CFDictionary, &result)
        guard status == errSecSuccess,
              let data = result as? Data,
              let cred = try? JSONDecoder().decode(LanCredential.self, from: data),
              cred.isValid else {
            if status != errSecItemNotFound && status != errSecSuccess {
                log.error("Keychain load failed for \(account): \(status)")
            }
            cache[account] = .some(nil)
            return nil
        }
        cache[account] = cred
        return cred
    }

    func save(_ credential: LanCredential, unit: String) {
        let account = normalize(unit)
        guard !account.isEmpty, credential.isValid else { return }
        guard let data = try? JSONEncoder().encode(credential) else { return }

        let deleteQuery: [String: Any] = [
            kSecClass as String: kSecClassGenericPassword,
            kSecAttrService as String: Self.service,
            kSecAttrAccount as String: account,
        ]
        SecItemDelete(deleteQuery as CFDictionary)

        let addQuery: [String: Any] = [
            kSecClass as String: kSecClassGenericPassword,
            kSecAttrService as String: Self.service,
            kSecAttrAccount as String: account,
            kSecAttrAccessible as String: kSecAttrAccessibleAfterFirstUnlockThisDeviceOnly,
            kSecValueData as String: data,
        ]
        let status = SecItemAdd(addQuery as CFDictionary, nil)
        if status != errSecSuccess {
            log.error("Keychain save failed for \(account): \(status)")
            return
        }
        cache[account] = credential
        version += 1
    }

    func delete(unit: String) {
        let account = normalize(unit)
        guard !account.isEmpty else { return }
        let query: [String: Any] = [
            kSecClass as String: kSecClassGenericPassword,
            kSecAttrService as String: Self.service,
            kSecAttrAccount as String: account,
        ]
        let status = SecItemDelete(query as CFDictionary)
        if status != errSecSuccess && status != errSecItemNotFound {
            log.error("Keychain delete failed for \(account): \(status)")
        }
        cache[account] = .some(nil)
        version += 1
    }

    private func normalize(_ unit: String) -> String {
        unit.trimmingCharacters(in: .whitespacesAndNewlines).uppercased()
    }
}
