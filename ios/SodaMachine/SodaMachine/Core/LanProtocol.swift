import CryptoKit
import Foundation

// ════════════════════════════════════════════════════════════
//  Authenticated Wi-Fi LAN phone transport — shared wire spec
// ════════════════════════════════════════════════════════════
//
// Byte-for-byte Swift counterpart to firmware/lib/wifi_policy/lan_protocol.h.
// Kept free of UIKit, Security and Network so host checks compile it directly.

nonisolated enum LanProtocol {
    static let tcpPort: UInt16 = 47382
    static let bonjourType = "_sodamachine._tcp"
    static let version: UInt8 = 1
    static let magic = Data([0x48, 0x53, 0x4D, 0x4C])  // "HSML"
    static let hkdfInfoPrefix = Data("hsm-lan-v1".utf8)

    // BLE / LAN control frame types ([type:1][len:2 LE][payload])
    static let lanCredReq: UInt8 = 0x28
    static let lanCred: UInt8 = 0x29
    static let lanHint: UInt8 = 0x2A
    static let ping: UInt8 = 0x2B
    static let pong: UInt8 = 0x2C

    // Credential and hint flags
    static let credValid: UInt8 = 0x01
    static let credWifiUp: UInt8 = 0x02
    static let hintWifiUp: UInt8 = 0x01

    // Wire sizes
    static let keyIdLen = 8
    static let secretLen = 32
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

/// Stateful TCP stream deframer for [plainLen:2 LE][ciphertext:plainLen][tag:16].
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

    static func shouldUseLan(isDemo: Bool, supported: Bool, unit: String, hasCredential: Bool) -> Bool {
        !isDemo && supported && !unit.isEmpty && hasCredential
    }

    /// When Bluetooth is off but this machine has a Wi-Fi credential, show
    /// "searching" briefly so a home-network connection lands without flashing
    /// a Bluetooth-off notice.
    static func initialStateWhenPointing(radioDown: Bool, lanEligible: Bool) -> IdleLinkDisplay {
        if !radioDown || lanEligible { return .searching }
        return .bluetoothOff
    }

    /// After the LAN grace window expires while Bluetooth is still off, surface
    /// Bluetooth-off unless LAN already connected (LAN discovery stays active).
    static func stateAfterLanGraceExpired(radioDown: Bool, connected: Bool) -> IdleLinkDisplay? {
        guard !connected else { return nil }
        return radioDown ? .bluetoothOff : nil
    }

    static func offlineNoticeMessage(hasLanCredential: Bool) -> String {
        hasLanCredential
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
}
