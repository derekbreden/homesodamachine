import CryptoKit
import Foundation

// ════════════════════════════════════════════════════════════
//  Authenticated Wi-Fi LAN & Cloud Relay phone transport — shared wire spec
// ════════════════════════════════════════════════════════════
//
// Byte-for-byte Swift counterpart to firmware/lib/wifi_policy/lan_protocol.h
// and the direct-OTA constants in firmware/lib/proto_link/proto_msg.h.
// Kept free of UIKit, Security, Network and UserNotifications so host checks
// compile it directly.

nonisolated enum LanProtocol {
    static let tcpPort: UInt16 = 47382
    static let bonjourType = "_sodamachine._tcp"
    static let version: UInt8 = 1
    static let magic = Data([0x48, 0x53, 0x4D, 0x4C])  // "HSML"
    static let hkdfInfoPrefix = Data("hsm-lan-v1".utf8)

    // BLE / LAN / Cloud control frame types ([type:1][len:2 LE][payload])
    static let lanCredReq: UInt8 = 0x28
    static let lanCred: UInt8 = 0x29
    static let lanHint: UInt8 = 0x2A
    static let ping: UInt8 = 0x2B
    static let pong: UInt8 = 0x2C
    static let cloudCredReq: UInt8 = 0x2D
    static let cloudCred: UInt8 = 0x2E
    static let directOtaStart: UInt8 = 0x2F
    static let directOtaStatus: UInt8 = 0x30
    static let directOtaQuery: UInt8 = 0x31
    static let phoneName: UInt8 = 0x32
    static let trustListReq: UInt8 = 0x33
    static let trustListResp: UInt8 = 0x34
    static let trustRevoke: UInt8 = 0x35
    static let trustRevokeResp: UInt8 = 0x36
    static let factoryReset: UInt8 = 0x37

    // Phone trust management & factory reset constants
    static let phoneNameMax = 24
    static let trustListFlagCurrent: UInt8 = 1 << 0
    static let trustListFlagHasKey: UInt8 = 1 << 1
    static let trustRevokeByIndex: UInt8 = 0
    static let trustRevokeByKeyId: UInt8 = 1
    static let trustRevokeAll: UInt8 = 2
    static let factoryResetMagic = Data([0x46, 0x52, 0x53, 0x54])  // "FRST"

    // Credential and hint flags
    static let credValid: UInt8 = 0x01
    static let credWifiUp: UInt8 = 0x02
    static let hintWifiUp: UInt8 = 0x01

    // Cloud credential flags (CLOUD_CRED_F_*)
    static let cloudCredValid: UInt8 = 0x01
    static let cloudCredOnline: UInt8 = 0x02
    static let cloudCredWifiUp: UInt8 = 0x04

    // Direct OTA actions (DIRECT_OTA_ACT_*)
    static let directOtaActQuery: UInt8 = 0
    static let directOtaActCheck: UInt8 = 1
    static let directOtaActInstall: UInt8 = 2

    // Direct OTA target bitmasks (DIRECT_OTA_MASK_*)
    static let directOtaMaskSelf: UInt8 = 1 << 0
    static let directOtaMaskFaucet: UInt8 = 1 << 1
    static let directOtaMaskEnclosure: UInt8 = 1 << 2
    static let directOtaMaskArt: UInt8 = 1 << 3
    static let directOtaMaskAll: UInt8 = 0x0F

    // Direct OTA status flags (DIRECT_OTA_F_*)
    static let directOtaFlagUpdateAvail: UInt8 = 1 << 0
    static let directOtaFlagCapable: UInt8 = 1 << 1
    static let directOtaFlagWifiUp: UInt8 = 1 << 2

    // Wire sizes
    static let keyIdLen = 8
    static let secretLen = 32
    static let cloudTokenLen = 32
    static let nonceLen = 32
    static let macLen = 32
    static let tagLen = 16
    static let gcmNonceLen = 12
    static let gcmAadLen = 11
    static let transcriptLen = 80
    static let clientHelloLen = 45
    static let serverHelloLen = 68
    static let minFrame = 3
    static let maxFrame = 560
    static let mtu = 517

    // Session directions / MAC roles
    static let dirC2S: UInt8 = 0x43  // 'C'
    static let dirS2C: UInt8 = 0x53  // 'S'

    // ServerHello status codes
    static let helloOK: UInt8 = 0
    static let helloBadReq: UInt8 = 1
    static let helloAuthFail: UInt8 = 2
    static let helloNotReady: UInt8 = 3
    static let helloBusy: UInt8 = 4

    static func hexLower(_ data: Data) -> String {
        data.map { String(format: "%02x", $0) }.joined()
    }

    /// Truncates a display name safely on UTF-8 scalar boundaries to at most 24 bytes.
    static func phoneNamePayload(_ name: String) -> Data {
        let trimmed = name.trimmingCharacters(in: .whitespacesAndNewlines)
        var out = Data()
        for scalar in trimmed.unicodeScalars {
            let encoded = Array(scalar.utf8)
            if out.count + encoded.count > phoneNameMax { break }
            out.append(contentsOf: encoded)
        }
        return out
    }

    /// 9-byte BleTrustRevokePayload: [mode:u8, arg:8B].
    static func trustRevokePayload(mode: UInt8, index: UInt8 = 0, keyId: Data? = nil) -> Data {
        var out = Data(capacity: 9)
        out.append(mode)
        switch mode {
        case trustRevokeByIndex:
            out.append(index)
            out.append(contentsOf: [UInt8](repeating: 0, count: keyIdLen - 1))
        case trustRevokeByKeyId:
            if let keyId, keyId.count == keyIdLen {
                out.append(keyId)
            } else {
                out.append(contentsOf: [UInt8](repeating: 0, count: keyIdLen))
            }
        default:
            out.append(contentsOf: [UInt8](repeating: 0, count: keyIdLen))
        }
        return out
    }

    /// 4-byte FactoryResetPayload ("FRST").
    static func factoryResetPayload() -> Data {
        factoryResetMagic
    }
}

nonisolated struct LanCredential: Codable, Equatable, Sendable {
    let keyId: Data
    let secret: Data

    var isValid: Bool {
        keyId.count == LanProtocol.keyIdLen && secret.count == LanProtocol.secretLen
    }
}

/// Packed 48-byte reply to BLE_FRAME_LAN_CRED_REQ (BleLanCredPayload).
nonisolated struct LanCredReply: Equatable, Sendable {
    let flags: UInt8
    let protoVer: UInt8
    let port: UInt16
    let host: String?
    let credential: LanCredential?

    var isValid: Bool { (flags & LanProtocol.credValid) != 0 && credential != nil }
    var wifiUp: Bool { (flags & LanProtocol.credWifiUp) != 0 }
    var effectivePort: UInt16 { port == 0 ? LanProtocol.tcpPort : port }

    init?(payload: Data) {
        guard payload.count >= 48 else { return nil }
        let b = [UInt8](payload)
        guard b[1] == LanProtocol.version else { return nil }
        let flags = b[0]
        let port = UInt16(b[2]) | (UInt16(b[3]) << 8)
        let ipSet = (b[4] | b[5] | b[6] | b[7]) != 0
        let wifiUp = (flags & LanProtocol.credWifiUp) != 0

        self.flags = flags
        self.protoVer = b[1]
        self.port = port
        self.host = (wifiUp && ipSet) ? "\(b[4]).\(b[5]).\(b[6]).\(b[7])" : nil
        if (flags & LanProtocol.credValid) != 0 {
            self.credential = LanCredential(
                keyId: Data(b[8..<16]),
                secret: Data(b[16..<48])
            )
        } else {
            self.credential = nil
        }
    }
}

/// Packed 8-byte LAN reachability hint (BleLanHintPayload).
nonisolated struct LanHint: Equatable, Sendable {
    let flags: UInt8
    let protoVer: UInt8
    let port: UInt16
    let host: String?

    var wifiUp: Bool { (flags & LanProtocol.hintWifiUp) != 0 }
    var effectivePort: UInt16 { port == 0 ? LanProtocol.tcpPort : port }

    init?(payload: Data) {
        guard payload.count >= 8 else { return nil }
        let b = [UInt8](payload)
        guard b[1] == LanProtocol.version else { return nil }
        let flags = b[0]
        let port = UInt16(b[2]) | (UInt16(b[3]) << 8)
        let ipSet = (b[4] | b[5] | b[6] | b[7]) != 0
        let wifiUp = (flags & LanProtocol.hintWifiUp) != 0

        self.flags = flags
        self.protoVer = b[1]
        self.port = port
        self.host = (wifiUp && ipSet) ? "\(b[4]).\(b[5]).\(b[6]).\(b[7])" : nil
    }
}

/// Packed 36-byte reply to BLE_FRAME_CLOUD_CRED_REQ (BleCloudCredPayload).
nonisolated struct CloudCredReply: Equatable, Sendable {
    let flags: UInt8
    let protoVer: UInt8
    let cloudToken: Data?

    var isValid: Bool { (flags & LanProtocol.cloudCredValid) != 0 && cloudToken != nil }
    var cloudOnline: Bool { (flags & LanProtocol.cloudCredOnline) != 0 }
    var wifiUp: Bool { (flags & LanProtocol.cloudCredWifiUp) != 0 }

    init?(payload: Data) {
        guard payload.count >= 36 else { return nil }
        let b = [UInt8](payload)
        guard b[1] == LanProtocol.version else { return nil }
        let flags = b[0]
        self.flags = flags
        self.protoVer = b[1]
        if (flags & LanProtocol.cloudCredValid) != 0 {
            self.cloudToken = Data(b[4..<36])
        } else {
            self.cloudToken = nil
        }
    }
}

/// Direct-to-machine OTA phase (DIRECT_OTA_PHASE_* in proto_msg.h).
nonisolated enum DirectOtaPhase: UInt8, Equatable, Sendable {
    case idle = 0
    case checking = 1
    case downloading = 2
    case verifying = 3
    case installing = 4
    case rebooting = 5
    case done = 6
    case failed = 7

    var isActive: Bool {
        switch self {
        case .checking, .downloading, .verifying, .installing, .rebooting: return true
        case .idle, .done, .failed: return false
        }
    }
}

/// Direct-to-machine OTA failure code (DIRECT_OTA_ERR_* in proto_msg.h).
nonisolated enum DirectOtaError: UInt8, Equatable, Sendable {
    case none = 0
    case noWifi = 1
    case http = 2
    case verify = 3
    case busy = 4
    case flash = 5
    case untrusted = 6
    case noMem = 7
    case machineBusy = 8

    var message: String {
        switch self {
        case .none:        return "The update stopped. Your machine is unchanged."
        case .noWifi:      return "Your machine isn’t connected to Wi-Fi right now."
        case .http:        return "Your machine couldn’t download the update. Check its internet connection and try again."
        case .verify:      return "The downloaded update didn’t verify cleanly. Your machine is unchanged."
        case .busy:        return "Another update is already running on this machine."
        case .flash:       return "Something went wrong installing the update. Your machine is unchanged."
        case .untrusted:   return "The machine doesn’t trust this device yet. Nothing changed."
        case .noMem:       return "The machine ran low on memory while updating. Try again."
        case .machineBusy: return "Finish pouring or wait for the current cycle to end, then try again."
        }
    }
}

/// Packed 36-byte trusted-phone list entry (BleTrustListEntryPayload, frame 0x34).
nonisolated struct TrustedPhoneEntry: Equatable, Identifiable, Sendable {
    let index: UInt8
    let total: UInt8
    let flags: UInt8
    let keyId: Data
    let name: String

    var isCurrent: Bool { (flags & LanProtocol.trustListFlagCurrent) != 0 }
    var hasKey: Bool { (flags & LanProtocol.trustListFlagHasKey) != 0 }
    var id: String { hasKey ? LanProtocol.hexLower(keyId) : "idx-\(index)" }
    var displayName: String { name.isEmpty ? "Phone \(Int(index) + 1)" : name }

    init(index: UInt8, total: UInt8, flags: UInt8, keyId: Data, name: String) {
        self.index = index
        self.total = total
        self.flags = flags
        self.keyId = keyId
        self.name = name
    }

    init?(payload: Data) {
        guard payload.count >= 36 else { return nil }
        let b = [UInt8](payload)
        self.index = b[0]
        self.total = b[1]
        self.flags = b[2]
        self.keyId = Data(b[3..<11])
        let len = min(Int(b[11]), LanProtocol.phoneNameMax)
        let rawName = b[12..<(12 + len)].prefix { $0 != 0 }
        self.name = String(data: Data(rawName), encoding: .utf8)?
            .trimmingCharacters(in: .whitespacesAndNewlines) ?? ""
    }
}

/// Packed 2-byte trusted-phone revoke response (BleTrustRevokeRespPayload, frame 0x36).
nonisolated struct TrustRevokeReply: Equatable, Sendable {
    let ok: Bool
    let remaining: UInt8

    init(ok: Bool, remaining: UInt8) {
        self.ok = ok
        self.remaining = remaining
    }

    init?(payload: Data) {
        guard payload.count >= 2 else { return nil }
        let b = [UInt8](payload)
        self.ok = b[0] != 0
        self.remaining = b[1]
    }
}

/// Packed 12-byte machine-side OTA status (BleDirectOtaStatusPayload).
nonisolated struct DirectOtaStatus: Equatable, Sendable {
    let phase: DirectOtaPhase
    let target: UInt8
    let kind: UInt8
    let percent: UInt8
    let stepDone: UInt8
    let stepTotal: UInt8
    let err: DirectOtaError
    let flags: UInt8
    let bytesDone: UInt32

    var updateAvailable: Bool { (flags & LanProtocol.directOtaFlagUpdateAvail) != 0 }
    var capable: Bool { (flags & LanProtocol.directOtaFlagCapable) != 0 }
    var wifiUp: Bool { (flags & LanProtocol.directOtaFlagWifiUp) != 0 }
    var canDirectOta: Bool { capable && wifiUp }
    var isActive: Bool { phase.isActive }

    init(
        phase: DirectOtaPhase,
        target: UInt8 = 0,
        kind: UInt8 = 0,
        percent: UInt8 = 0,
        stepDone: UInt8 = 0,
        stepTotal: UInt8 = 0,
        err: DirectOtaError = .none,
        flags: UInt8 = 0,
        bytesDone: UInt32 = 0
    ) {
        self.phase = phase
        self.target = target
        self.kind = kind
        self.percent = min(percent, 100)
        self.stepDone = stepDone
        self.stepTotal = stepTotal
        self.err = err
        self.flags = flags
        self.bytesDone = bytesDone
    }

    init?(payload: Data) {
        guard payload.count >= 12 else { return nil }
        let b = [UInt8](payload)
        guard let phase = DirectOtaPhase(rawValue: b[0]) else { return nil }
        self.phase = phase
        self.target = b[1]
        self.kind = b[2]
        self.percent = min(b[3], 100)
        self.stepDone = b[4]
        self.stepTotal = b[5]
        self.err = DirectOtaError(rawValue: b[6]) ?? .none
        self.flags = b[7]
        self.bytesDone = UInt32(b[8])
            | (UInt32(b[9]) << 8)
            | (UInt32(b[10]) << 16)
            | (UInt32(b[11]) << 24)
    }

    /// 2-byte DirectOtaCmdPayload for BLE_FRAME_DIRECT_OTA_START (0x2F).
    static func commandPayload(action: UInt8, targetMask: UInt8 = LanProtocol.directOtaMaskAll) -> Data {
        Data([action, targetMask])
    }

    /// Maps published FirmwareImage target names to DIRECT_OTA_MASK_* bits.
    static func targetMask(forTargets targets: [String]) -> UInt8 {
        var mask: UInt8 = 0
        for target in targets {
            switch target {
            case "appliance": mask |= LanProtocol.directOtaMaskSelf
            case "faucet":    mask |= LanProtocol.directOtaMaskFaucet
            case "enclosure": mask |= LanProtocol.directOtaMaskEnclosure
            case "art":       mask |= LanProtocol.directOtaMaskArt
            default: break
            }
        }
        return mask == 0 ? LanProtocol.directOtaMaskAll : mask
    }
}

/// JSON control messages exchanged on wss://<origin>/ws/relay before the HSML stream starts.
nonisolated enum CloudRelayServerEvent: Equatable, Sendable {
    case ok
    case error(code: String, message: String?)
    case other(type: String)
}

nonisolated enum CloudRelayMessage {
    struct AuthRequest: Codable, Equatable, Sendable {
        let t: String
        let role: String
        let unit: String
        let token: String
        let keyId: String
        let tzMin: Int

        init(unit: String, cloudToken: Data, keyId: Data, tzMin: Int) {
            self.t = "auth"
            self.role = "phone"
            self.unit = unit.uppercased()
            self.token = LanProtocol.hexLower(cloudToken)
            self.keyId = LanProtocol.hexLower(keyId)
            self.tzMin = tzMin
        }
    }

    private struct ServerEnvelope: Decodable {
        let t: String?
        let code: String?
        let message: String?
        let err: String?
    }

    static func encodeAuth(unit: String, cloudToken: Data, keyId: Data, tzMin: Int) -> String? {
        guard cloudToken.count == LanProtocol.cloudTokenLen,
              keyId.count == LanProtocol.keyIdLen,
              LanCrypto.unitBytes(from: unit) != nil else {
            return nil
        }
        let req = AuthRequest(unit: unit, cloudToken: cloudToken, keyId: keyId, tzMin: tzMin)
        let encoder = JSONEncoder()
        encoder.outputFormatting = [.sortedKeys]
        guard let data = try? encoder.encode(req) else { return nil }
        return String(data: data, encoding: .utf8)
    }

    static func decodeServerEvent(_ text: String) -> CloudRelayServerEvent? {
        guard let data = text.data(using: .utf8),
              let env = try? JSONDecoder().decode(ServerEnvelope.self, from: data),
              let t = env.t else {
            return nil
        }
        switch t {
        case "ok":
            return .ok
        case "err":
            return .error(code: env.code ?? env.err ?? "unknown", message: env.message)
        default:
            return .other(type: t)
        }
    }

    /// Maps an HTTP(S) origin URL (e.g. https://homesodamachine.com) to wss://<host>/ws/relay.
    static func relayURL(from origin: URL) -> URL? {
        guard var comps = URLComponents(url: origin, resolvingAgainstBaseURL: false) else {
            return nil
        }
        switch comps.scheme?.lowercased() {
        case "https", "wss": comps.scheme = "wss"
        case "http", "ws":   comps.scheme = "ws"
        default: return nil
        }
        var path = comps.path
        while path.hasSuffix("/") { path.removeLast() }
        comps.path = path + "/ws/relay"
        comps.query = nil
        comps.fragment = nil
        return comps.url
    }
}

nonisolated struct LanSessionKeys: Sendable {
    let c2sKey: SymmetricKey
    let s2cKey: SymmetricKey
    let authKey: SymmetricKey
}

nonisolated enum LanHandshakeError: Error, Equatable, Sendable {
    case authRejected
    case notReady
    case busy
    case badRequest
    case unitMismatch
    case macMismatch
    case protocolError
}

nonisolated enum LanRecordError: Error, Equatable, Sendable {
    case invalidLength(UInt16)
    case invalidRecord
}

nonisolated enum LanCrypto {
    /// Parses a 6-hex-character unit string (e.g. "7AFC20") into 3 bytes.
    /// Rejects non-hex input and the unset sentinel "000000".
    static func unitBytes(from unitHex: String) -> Data? {
        let ascii = Array(unitHex.utf8)
        guard ascii.count == 6 else { return nil }
        func nibble(_ c: UInt8) -> UInt8? {
            switch c {
            case 0x30...0x39: return c - 0x30
            case 0x41...0x46: return c - 0x41 + 10
            case 0x61...0x66: return c - 0x61 + 10
            default: return nil
            }
        }
        var out = Data(capacity: 3)
        for i in stride(from: 0, to: 6, by: 2) {
            guard let hi = nibble(ascii[i]), let lo = nibble(ascii[i + 1]) else { return nil }
            out.append((hi << 4) | lo)
        }
        guard (out[0] | out[1] | out[2]) != 0 else { return nil }
        return out
    }

    static func randomBytes(_ count: Int) -> Data {
        var rng = SystemRandomNumberGenerator()
        var bytes = [UInt8](repeating: 0, count: count)
        for i in 0..<count {
            bytes[i] = UInt8.random(in: 0...255, using: &rng)
        }
        return Data(bytes)
    }

    static func ctEqual(_ a: Data, _ b: Data) -> Bool {
        guard a.count == b.count else { return false }
        var diff: UInt8 = 0
        for (x, y) in zip(a, b) {
            diff |= x ^ y
        }
        return diff == 0
    }

    /// 45 B: "HSML" || 0x01 || keyId(8) || clientNonce(32).
    static func buildClientHello(keyId: Data, clientNonce: Data) -> Data {
        var out = Data(capacity: LanProtocol.clientHelloLen)
        out.append(LanProtocol.magic)
        out.append(LanProtocol.version)
        out.append(keyId)
        out.append(clientNonce)
        return out
    }

    /// 80 B: "HSML" || 0x01 || unit(3) || keyId(8) || clientNonce(32) || serverNonce(32).
    static func transcript(unit: Data, keyId: Data, clientNonce: Data, serverNonce: Data) -> Data {
        var out = Data(capacity: LanProtocol.transcriptLen)
        out.append(LanProtocol.magic)
        out.append(LanProtocol.version)
        out.append(unit)
        out.append(keyId)
        out.append(clientNonce)
        out.append(serverNonce)
        return out
    }

    /// HKDF-SHA256(ikm: secret, salt: clientNonce || serverNonce, info: "hsm-lan-v1" || unit, len: 96).
    static func deriveKeys(secret: Data, unit: Data, clientNonce: Data, serverNonce: Data) -> LanSessionKeys {
        var salt = Data(capacity: clientNonce.count + serverNonce.count)
        salt.append(clientNonce)
        salt.append(serverNonce)

        var info = Data(capacity: LanProtocol.hkdfInfoPrefix.count + unit.count)
        info.append(LanProtocol.hkdfInfoPrefix)
        info.append(unit)

        let okm = HKDF<SHA256>.deriveKey(
            inputKeyMaterial: SymmetricKey(data: secret),
            salt: salt,
            info: info,
            outputByteCount: 96
        )
        return okm.withUnsafeBytes { raw in
            let bytes = Data(raw)
            return LanSessionKeys(
                c2sKey: SymmetricKey(data: bytes[0..<32]),
                s2cKey: SymmetricKey(data: bytes[32..<64]),
                authKey: SymmetricKey(data: bytes[64..<96])
            )
        }
    }

    /// HMAC-SHA256(authKey, [role] || transcript).
    static func computeMac(authKey: SymmetricKey, role: UInt8, transcript: Data) -> Data {
        var msg = Data(capacity: 1 + transcript.count)
        msg.append(role)
        msg.append(transcript)
        let mac = HMAC<SHA256>.authenticationCode(for: msg, using: authKey)
        return Data(mac)
    }

    /// Verifies a 1-byte rejection status or a 68-byte LAN_HELLO_OK ServerHello.
    static func verifyServerHello(
        data: Data,
        expectedUnit: Data,
        keyId: Data,
        secret: Data,
        clientNonce: Data
    ) -> Result<(keys: LanSessionKeys, clientMac: Data), LanHandshakeError> {
        guard let status = data.first else {
            return .failure(.protocolError)
        }
        if status != LanProtocol.helloOK {
            switch status {
            case LanProtocol.helloAuthFail: return .failure(.authRejected)
            case LanProtocol.helloNotReady: return .failure(.notReady)
            case LanProtocol.helloBusy:     return .failure(.busy)
            case LanProtocol.helloBadReq:   return .failure(.badRequest)
            default:                        return .failure(.protocolError)
            }
        }
        guard data.count == LanProtocol.serverHelloLen,
              expectedUnit.count == 3,
              keyId.count == LanProtocol.keyIdLen,
              secret.count == LanProtocol.secretLen,
              clientNonce.count == LanProtocol.nonceLen else {
            return .failure(.protocolError)
        }
        let b = [UInt8](data)
        let serverUnit = Data(b[1..<4])
        guard serverUnit == expectedUnit else {
            return .failure(.unitMismatch)
        }
        let serverNonce = Data(b[4..<36])
        let serverMac = Data(b[36..<68])
        let tx = transcript(unit: serverUnit, keyId: keyId, clientNonce: clientNonce, serverNonce: serverNonce)
        let keys = deriveKeys(secret: secret, unit: serverUnit, clientNonce: clientNonce, serverNonce: serverNonce)
        let expectedServerMac = computeMac(authKey: keys.authKey, role: LanProtocol.dirS2C, transcript: tx)
        guard ctEqual(serverMac, expectedServerMac) else {
            return .failure(.macMismatch)
        }
        let clientMac = computeMac(authKey: keys.authKey, role: LanProtocol.dirC2S, transcript: tx)
        return .success((keys: keys, clientMac: clientMac))
    }

    /// 12 B: [dir, 0, 0, 0] || seq(8 LE).
    static func gcmNonce(dir: UInt8, seq: UInt64) -> AES.GCM.Nonce {
        var raw = Data(capacity: LanProtocol.gcmNonceLen)
        raw.append(contentsOf: [dir, 0, 0, 0])
        var le = seq.littleEndian
        withUnsafeBytes(of: &le) { raw.append(contentsOf: $0) }
        return try! AES.GCM.Nonce(data: raw)
    }

    /// 11 B: [dir] || seq(8 LE) || plainLen(2 LE).
    static func gcmAad(dir: UInt8, seq: UInt64, plainLen: UInt16) -> Data {
        var raw = Data(capacity: LanProtocol.gcmAadLen)
        raw.append(dir)
        var seqLE = seq.littleEndian
        withUnsafeBytes(of: &seqLE) { raw.append(contentsOf: $0) }
        var lenLE = plainLen.littleEndian
        withUnsafeBytes(of: &lenLE) { raw.append(contentsOf: $0) }
        return raw
    }

    /// Encrypts one BLE frame into [plainLen:2 LE][ciphertext:plainLen][tag:16].
    static func sealRecord(key: SymmetricKey, dir: UInt8, seq: UInt64, plaintext: Data) throws -> Data {
        guard plaintext.count >= LanProtocol.minFrame && plaintext.count <= LanProtocol.maxFrame else {
            throw LanRecordError.invalidLength(UInt16(clamping: plaintext.count))
        }
        let plainLen = UInt16(plaintext.count)
        let nonce = gcmNonce(dir: dir, seq: seq)
        let aad = gcmAad(dir: dir, seq: seq, plainLen: plainLen)
        let sealed = try AES.GCM.seal(plaintext, using: key, nonce: nonce, authenticating: aad)

        var out = Data(capacity: 2 + plaintext.count + LanProtocol.tagLen)
        out.append(UInt8(plainLen & 0xFF))
        out.append(UInt8((plainLen >> 8) & 0xFF))
        out.append(sealed.ciphertext)
        out.append(sealed.tag)
        return out
    }

    /// Decrypts and authenticates [ciphertext:plainLen][tag:16].
    static func openRecord(
        key: SymmetricKey,
        dir: UInt8,
        seq: UInt64,
        plainLen: UInt16,
        ciphertextAndTag: Data
    ) throws -> Data {
        guard plainLen >= UInt16(LanProtocol.minFrame) && plainLen <= UInt16(LanProtocol.maxFrame) else {
            throw LanRecordError.invalidLength(plainLen)
        }
        guard ciphertextAndTag.count == Int(plainLen) + LanProtocol.tagLen else {
            throw LanRecordError.invalidRecord
        }
        let s = ciphertextAndTag.startIndex
        let split = s + Int(plainLen)
        let ciphertext = ciphertextAndTag[s..<split]
        let tag = ciphertextAndTag[split..<ciphertextAndTag.endIndex]
        let nonce = gcmNonce(dir: dir, seq: seq)
        let aad = gcmAad(dir: dir, seq: seq, plainLen: plainLen)
        let box = try AES.GCM.SealedBox(nonce: nonce, ciphertext: ciphertext, tag: tag)
        return try AES.GCM.open(box, using: key, authenticating: aad)
    }
}

/// Stateful stream deframer for [plainLen:2 LE][ciphertext:plainLen][tag:16].
nonisolated struct LanRecordStream: Sendable {
    private var buffer = Data()

    init() {}

    mutating func append(_ chunk: Data) {
        guard !chunk.isEmpty else { return }
        buffer.append(chunk)
    }

    mutating func nextRecord() throws -> (plainLen: UInt16, ciphertextAndTag: Data)? {
        guard buffer.count >= 2 else { return nil }
        let b0 = buffer[buffer.startIndex]
        let b1 = buffer[buffer.startIndex + 1]
        let plainLen = UInt16(b0) | (UInt16(b1) << 8)
        guard plainLen >= UInt16(LanProtocol.minFrame) && plainLen <= UInt16(LanProtocol.maxFrame) else {
            throw LanRecordError.invalidLength(plainLen)
        }
        let totalLen = 2 + Int(plainLen) + LanProtocol.tagLen
        guard buffer.count >= totalLen else { return nil }
        let s = buffer.startIndex
        let body = Data(buffer[(s + 2)..<(s + totalLen)])
        if buffer.count == totalLen {
            buffer.removeAll(keepingCapacity: true)
        } else {
            buffer = Data(buffer[(s + totalLen)..<buffer.endIndex])
        }
        return (plainLen: plainLen, ciphertextAndTag: body)
    }

    mutating func reset() {
        buffer.removeAll(keepingCapacity: false)
    }
}

/// Pure policy decisions shared between BLEManager and host checks.
nonisolated enum LanTransportDecision {
    enum IdleLinkDisplay: Equatable, Sendable {
        case bluetoothOff
        case searching
    }

    /// Direct local LAN (Bonjour + TCP) is strictly opt-in so default users never
    /// trigger iOS's Local Network permission prompt.
    static func shouldUseLan(
        isDemo: Bool,
        supported: Bool,
        unit: String,
        hasCredential: Bool,
        localWifiEnabled: Bool
    ) -> Bool {
        localWifiEnabled && !isDemo && supported && !unit.isEmpty && hasCredential
    }

    /// Zero-knowledge cloud relay is the default remote transport alongside BLE
    /// once both the per-bond HSML credential and per-machine cloud token are stored.
    static func shouldUseCloud(
        isDemo: Bool,
        supported: Bool,
        unit: String,
        hasLanCredential: Bool,
        hasCloudCredential: Bool
    ) -> Bool {
        !isDemo && supported && !unit.isEmpty && hasLanCredential && hasCloudCredential
    }

    static func hasRemoteTransport(
        isDemo: Bool,
        supported: Bool,
        unit: String,
        hasLanCredential: Bool,
        hasCloudCredential: Bool,
        localWifiEnabled: Bool
    ) -> Bool {
        shouldUseCloud(
            isDemo: isDemo,
            supported: supported,
            unit: unit,
            hasLanCredential: hasLanCredential,
            hasCloudCredential: hasCloudCredential
        ) || shouldUseLan(
            isDemo: isDemo,
            supported: supported,
            unit: unit,
            hasCredential: hasLanCredential,
            localWifiEnabled: localWifiEnabled
        )
    }

    /// When Bluetooth is off but this machine can connect remotely (Cloud Relay
    /// or opted-in Local Wi-Fi), show "searching" briefly so a remote connection
    /// lands without flashing a Bluetooth-off notice.
    static func initialStateWhenPointing(radioDown: Bool, remoteEligible: Bool) -> IdleLinkDisplay {
        if !radioDown || remoteEligible { return .searching }
        return .bluetoothOff
    }

    /// After the remote grace window expires while Bluetooth is still off, surface
    /// Bluetooth-off unless a remote transport already connected.
    static func stateAfterRemoteGraceExpired(radioDown: Bool, connected: Bool) -> IdleLinkDisplay? {
        guard !connected else { return nil }
        return radioDown ? .bluetoothOff : nil
    }

    static func offlineNoticeMessage(
        hasLanCredential: Bool,
        hasCloudCredential: Bool,
        localWifiEnabled: Bool
    ) -> String {
        let remoteEligible = (hasLanCredential && hasCloudCredential)
            || (localWifiEnabled && hasLanCredential)
        return remoteEligible
            ? "Connect to the machine to make changes."
            : "Bring your device near the machine to make changes."
    }

    static func shouldRequestCredential(
        transportIsBluetooth: Bool,
        trustStandingIsBondedOrTrusted: Bool,
        unit: String,
        hasCredential: Bool,
        alreadyRequestedOnLink: Bool
    ) -> Bool {
        transportIsBluetooth
            && trustStandingIsBondedOrTrusted
            && !unit.isEmpty
            && !hasCredential
            && !alreadyRequestedOnLink
    }

    /// Cloud relay token can be requested over a bonded BLE link or an already
    /// mutually-authenticated LAN session so already-paired phones upgrade silently.
    static func shouldRequestCloudCredential(
        transportIsBluetooth: Bool,
        transportIsLan: Bool,
        trustStandingIsBondedOrTrusted: Bool,
        unit: String,
        hasCloudCredential: Bool,
        alreadyRequestedOnLink: Bool
    ) -> Bool {
        let authorizedTransport = (transportIsBluetooth && trustStandingIsBondedOrTrusted) || transportIsLan
        return authorizedTransport
            && !unit.isEmpty
            && !hasCloudCredential
            && !alreadyRequestedOnLink
    }
}
