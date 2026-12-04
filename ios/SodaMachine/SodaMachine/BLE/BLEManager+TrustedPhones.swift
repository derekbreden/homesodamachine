import Foundation
import UIKit
import os

private let log = Logger(subsystem: "com.derekbreden.SodaMachine", category: "BLE")

/// Phone display-name sync, trusted-phone list/revocation, and BLE factory reset (`0x32..0x37`).
extension BLEManager {
    /// Sends this device's display name (1..24 B UTF-8) once per trusted/bonded link.
    func sendPhoneNameIfNeeded() {
        guard !demoMode, linked, hasActiveLink, phoneNameSentGen != linkGeneration else { return }
        let eligible = (activeTransport == .bluetooth && (trust == .trusted || trust == .viewer))
            || trust == .trusted
        guard eligible else { return }
        let rawName = UIDevice.current.name
        let payload = LanProtocol.phoneNamePayload(rawName.isEmpty ? Self.deviceWord : rawName)
        guard !payload.isEmpty else { return }
        phoneNameSentGen = linkGeneration
        sendBLEFrame(type: LanProtocol.phoneName, payload: payload)
        log.info("Sent phone name (\(payload.count) B)")
    }

    /// Requests the machine's list of trusted phones (`BLE_FRAME_TRUST_LIST_REQ = 0x33`).
    func requestTrustedPhones() {
        if demoMode {
            trustedPhones = [
                TrustedPhoneEntry(
                    index: 0, total: 1,
                    flags: LanProtocol.trustListFlagCurrent | LanProtocol.trustListFlagHasKey,
                    keyId: Data([0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77, 0x88]),
                    name: UIDevice.current.name
                )
            ]
            trustedPhonesLoading = false
            trustedPhonesError = nil
            return
        }
        guard linked, hasActiveLink else {
            trustedPhonesLoading = false
            trustedPhonesError = hasRemoteTransport(for: current)
                ? "Can’t reach your machine right now. Check Wi-Fi or move closer."
                : "Bring your device near the machine to load trusted phones."
            return
        }
        trustListBuffer = []
        trustedPhonesLoading = true
        trustedPhonesError = nil
        trustListTimeoutTask?.cancel()
        let gen = linkGeneration
        trustListTimeoutTask = Task { [weak self] in
            try? await Task.sleep(for: .seconds(4))
            guard !Task.isCancelled, let self, self.linkGeneration == gen, self.trustedPhonesLoading else { return }
            self.trustListTimeoutTask = nil
            self.trustedPhonesLoading = false
            if !self.trustListBuffer.isEmpty {
                self.trustedPhones = self.trustListBuffer.sorted { $0.index < $1.index }
            } else {
                self.trustedPhonesError = "The machine didn’t send its list of trusted phones. Its software may need an update."
            }
        }
        sendBLEFrame(type: LanProtocol.trustListReq, payload: Data())
        log.info("Requested trusted phones list")
    }

    func handleTrustListResp(_ payload: Data) {
        guard let entry = TrustedPhoneEntry(payload: payload) else { return }
        if entry.total == 0 {
            trustListTimeoutTask?.cancel()
            trustListTimeoutTask = nil
            trustListBuffer = []
            trustedPhones = []
            trustedPhonesLoading = false
            trustedPhonesError = nil
            return
        }
        if let idx = trustListBuffer.firstIndex(where: { $0.index == entry.index }) {
            trustListBuffer[idx] = entry
        } else {
            trustListBuffer.append(entry)
        }
        trustListBuffer.sort { $0.index < $1.index }
        trustedPhones = trustListBuffer
        if trustListBuffer.count >= Int(entry.total) {
            trustListTimeoutTask?.cancel()
            trustListTimeoutTask = nil
            trustedPhonesLoading = false
            trustedPhonesError = nil
        }
    }

    /// Revokes one trusted phone over Bluetooth (`BLE_FRAME_TRUST_REVOKE = 0x35`).
    func revokeTrustedPhone(_ entry: TrustedPhoneEntry) async -> TrustRevokeReply? {
        if demoMode {
            trustedPhones.removeAll { $0.id == entry.id }
            return TrustRevokeReply(ok: true, remaining: UInt8(clamping: trustedPhones.count))
        }
        guard isNearMachine, linked, hasActiveLink else { return nil }
        let payload = entry.hasKey
            ? LanProtocol.trustRevokePayload(mode: LanProtocol.trustRevokeByKeyId, keyId: entry.keyId)
            : LanProtocol.trustRevokePayload(mode: LanProtocol.trustRevokeByIndex, index: entry.index)
        let reply = await sendTrustRevoke(payload)
        if reply?.ok == true, entry.isCurrent, let unit = current?.unit, !unit.isEmpty {
            if let cloudToken = lanCredentials.loadCloudToken(unit: unit),
               let keyId = lanCredentials.load(unit: unit)?.keyId {
                pushManager?.unregisterPush(unit: unit, cloudToken: cloudToken, keyId: keyId)
            }
            lanCredentials.delete(unit: unit)
        }
        return reply
    }

    /// Revokes every trusted phone on the machine over Bluetooth (`TRUST_REVOKE_ALL`).
    func revokeAllTrustedPhones() async -> TrustRevokeReply? {
        if demoMode {
            trustedPhones = []
            return TrustRevokeReply(ok: true, remaining: 0)
        }
        guard isNearMachine, linked, hasActiveLink else { return nil }
        let reply = await sendTrustRevoke(LanProtocol.trustRevokePayload(mode: LanProtocol.trustRevokeAll))
        if reply?.ok == true, let unit = current?.unit, !unit.isEmpty {
            if let cloudToken = lanCredentials.loadCloudToken(unit: unit),
               let keyId = lanCredentials.load(unit: unit)?.keyId {
                pushManager?.unregisterPush(unit: unit, cloudToken: cloudToken, keyId: keyId)
            }
            lanCredentials.delete(unit: unit)
            lanCredentials.deleteCloudToken(unit: unit)
        }
        return reply
    }

    private func sendTrustRevoke(_ payload: Data) async -> TrustRevokeReply? {
        guard linked, hasActiveLink else { return nil }
        if let existing = trustRevokeWaiter {
            trustRevokeWaiter = nil
            existing.resume(returning: nil)
        }
        trustRevokeTimeoutTask?.cancel()
        let gen = linkGeneration
        sendBLEFrame(type: LanProtocol.trustRevoke, payload: payload)
        return await withCheckedContinuation { continuation in
            trustRevokeWaiter = continuation
            trustRevokeTimeoutTask = Task { [weak self] in
                try? await Task.sleep(for: .seconds(4))
                guard !Task.isCancelled, let self, self.linkGeneration == gen, let waiter = self.trustRevokeWaiter else {
                    return
                }
                self.trustRevokeWaiter = nil
                self.trustRevokeTimeoutTask = nil
                waiter.resume(returning: nil)
            }
        }
    }

    func handleTrustRevokeResp(_ payload: Data) {
        guard let reply = TrustRevokeReply(payload: payload) else { return }
        trustRevokeTimeoutTask?.cancel()
        trustRevokeTimeoutTask = nil
        if let waiter = trustRevokeWaiter {
            trustRevokeWaiter = nil
            waiter.resume(returning: reply)
        }
    }

    /// Sends BLE-only factory reset (`BLE_FRAME_FACTORY_RESET = 0x37`, `"FRST"`),
    /// clears local credentials & cloud token, and drops the link cleanly.
    func sendFactoryReset() async -> Bool {
        guard !demoMode, isNearMachine, linked, hasActiveLink, let machine = current else { return false }
        guard await ensureTrusted(.anything) else { return false }
        guard current?.id == machine.id, isNearMachine, linked, hasActiveLink else { return false }

        let unit = machine.unit
        let cloudToken = unit.isEmpty ? nil : lanCredentials.loadCloudToken(unit: unit)
        let lanCred = unit.isEmpty ? nil : lanCredentials.load(unit: unit)

        sendBLEFrame(type: LanProtocol.factoryReset, payload: LanProtocol.factoryResetPayload(), withResponse: true)
        log.info("Sent BLE factory reset for unit \(unit.isEmpty ? machine.id : unit)")
        try? await Task.sleep(for: .milliseconds(350))

        if !unit.isEmpty {
            if let cloudToken, let keyId = lanCred?.keyId {
                pushManager?.unregisterPush(unit: unit, cloudToken: cloudToken, keyId: keyId)
            }
            lanCredentials.deleteAll(unit: unit)
        }
        machine.name = ""
        machine.pendingName = nil
        machine.lastLanHost = nil
        machine.lastLanPort = nil
        machine.settingSnapshots = [:]
        machine.flavorArt = FlavorArt()
        machine.imageSlots = ImageSlots()
        machine.faces = [:]
        directory.save()

        trustedPhones = []
        dropLink()
        point()
        return true
    }

    func abandonTrustManagement() {
        trustListTimeoutTask?.cancel()
        trustListTimeoutTask = nil
        trustedPhonesLoading = false
        trustListBuffer = []
        trustRevokeTimeoutTask?.cancel()
        trustRevokeTimeoutTask = nil
        if let waiter = trustRevokeWaiter {
            trustRevokeWaiter = nil
            waiter.resume(returning: nil)
        }
    }
}
