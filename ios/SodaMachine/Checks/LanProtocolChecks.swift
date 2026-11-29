import CryptoKit
import Foundation

@MainActor
enum LanProtocolChecks {
    private static func hex(_ data: Data) -> String {
        data.map { String(format: "%02x", $0) }.joined()
    }

    private static func rawKey(_ key: SymmetricKey) -> Data {
        key.withUnsafeBytes { Data($0) }
    }

    static func run(_ check: (Bool, String) -> Void) {
        runGoldenVectorChecks(check)
        runHandshakeRejectionChecks(check)
        runRecordCryptoChecks(check)
        runRecordStreamChecks(check)
        runPayloadParsingChecks(check)
        runPolicyChecks(check)
    }

    private static func runGoldenVectorChecks(_ check: (Bool, String) -> Void) {
        let secret = Data((0x00...0x1F).map { UInt8($0) })
        let unit = LanCrypto.unitBytes(from: "7AFC20")!
        let keyId = Data([0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77, 0x88])
        let clientNonce = Data((0x20...0x3F).map { UInt8($0) })
        let serverNonce = Data((0x40...0x5F).map { UInt8($0) })

        let clientHello = LanCrypto.buildClientHello(keyId: keyId, clientNonce: clientNonce)
        check(clientHello.count == LanProtocol.clientHelloLen
              && clientHello.prefix(4) == LanProtocol.magic
              && clientHello[4] == LanProtocol.version
              && clientHello[5..<13] == keyId
              && clientHello[13..<45] == clientNonce,
              "ClientHello packs magic, version, keyId and clientNonce in exact wire order")

        let tx = LanCrypto.transcript(unit: unit, keyId: keyId, clientNonce: clientNonce, serverNonce: serverNonce)
        check(tx.count == LanProtocol.transcriptLen, "Handshake transcript is exactly 80 bytes")

        let keys = LanCrypto.deriveKeys(secret: secret, unit: unit, clientNonce: clientNonce, serverNonce: serverNonce)
        check(hex(rawKey(keys.c2sKey)) == "e2f551e9bba06c51bfc94e26a4e52e5fa86c1b2123e19027c7d0d4694828aec3",
              "HKDF c2sKey matches the frozen C++ golden vector")
        check(hex(rawKey(keys.s2cKey)) == "19769cd01117b1eab79476b6fdb0e62c00fbab0428f6992f64123c639e61b503",
              "HKDF s2cKey matches the frozen C++ golden vector")
        check(hex(rawKey(keys.authKey)) == "85a897eb4ea37ca7efac92d9753b6ab319978a5c83371919a5ccfc7d5b5256a9",
              "HKDF authKey matches the frozen C++ golden vector")

        let serverMac = LanCrypto.computeMac(authKey: keys.authKey, role: LanProtocol.dirS2C, transcript: tx)
        let clientMac = LanCrypto.computeMac(authKey: keys.authKey, role: LanProtocol.dirC2S, transcript: tx)
        check(hex(serverMac) == "a9d99b044077852f86ed74686d152e397b226b9d1655137b68459a34fca10091",
              "Server auth MAC matches the frozen C++ golden vector")
        check(hex(clientMac) == "a530e59b4612827540faa3dfaba4b68284cefd17022ad1cc7c2102f44588eb4f",
              "Client auth MAC matches the frozen C++ golden vector")

        var serverHello = Data([LanProtocol.helloOK])
        serverHello.append(unit)
        serverHello.append(serverNonce)
        serverHello.append(serverMac)
        check(serverHello.count == LanProtocol.serverHelloLen, "ServerHello OK packet is 68 bytes")

        switch LanCrypto.verifyServerHello(data: serverHello, expectedUnit: unit, keyId: keyId,
                                           secret: secret, clientNonce: clientNonce) {
        case .success(let verified):
            check(hex(rawKey(verified.keys.c2sKey)) == "e2f551e9bba06c51bfc94e26a4e52e5fa86c1b2123e19027c7d0d4694828aec3"
                  && hex(verified.clientMac) == "a530e59b4612827540faa3dfaba4b68284cefd17022ad1cc7c2102f44588eb4f",
                  "verifyServerHello accepts valid golden ServerHello and returns clientMac")
        case .failure(let err):
            check(false, "verifyServerHello rejected valid golden vector: \(err)")
        }
    }

    private static func runHandshakeRejectionChecks(_ check: (Bool, String) -> Void) {
        let secret = Data((0x00...0x1F).map { UInt8($0) })
        let unit = LanCrypto.unitBytes(from: "7AFC20")!
        let keyId = Data([0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77, 0x88])
        let clientNonce = Data((0x20...0x3F).map { UInt8($0) })
        let serverNonce = Data((0x40...0x5F).map { UInt8($0) })
        let keys = LanCrypto.deriveKeys(secret: secret, unit: unit, clientNonce: clientNonce, serverNonce: serverNonce)
        let tx = LanCrypto.transcript(unit: unit, keyId: keyId, clientNonce: clientNonce, serverNonce: serverNonce)
        let serverMac = LanCrypto.computeMac(authKey: keys.authKey, role: LanProtocol.dirS2C, transcript: tx)

        var wrongUnitHello = Data([LanProtocol.helloOK, 0x7A, 0xFC, 0x21])
        wrongUnitHello.append(serverNonce)
        wrongUnitHello.append(serverMac)
        if case .failure(.unitMismatch) = LanCrypto.verifyServerHello(
            data: wrongUnitHello, expectedUnit: unit, keyId: keyId, secret: secret, clientNonce: clientNonce
        ) {
            check(true, "verifyServerHello rejects a mismatched unit")
        } else {
            check(false, "verifyServerHello did not reject a mismatched unit")
        }

        var tamperedMac = serverMac
        tamperedMac[0] ^= 0x01
        var badMacHello = Data([LanProtocol.helloOK])
        badMacHello.append(unit)
        badMacHello.append(serverNonce)
        badMacHello.append(tamperedMac)
        if case .failure(.macMismatch) = LanCrypto.verifyServerHello(
            data: badMacHello, expectedUnit: unit, keyId: keyId, secret: secret, clientNonce: clientNonce
        ) {
            check(true, "verifyServerHello rejects a tampered server MAC")
        } else {
            check(false, "verifyServerHello did not reject a tampered server MAC")
        }

        let statuses: [(UInt8, LanHandshakeError, String)] = [
            (LanProtocol.helloAuthFail, .authRejected, "1-byte AUTH_FAIL maps to authRejected"),
            (LanProtocol.helloNotReady, .notReady, "1-byte NOT_READY maps to notReady"),
            (LanProtocol.helloBusy, .busy, "1-byte BUSY maps to busy"),
            (LanProtocol.helloBadReq, .badRequest, "1-byte BAD_REQ maps to badRequest"),
            (0x7F, .protocolError, "Unknown 1-byte status maps to protocolError"),
        ]
        for (byte, expected, label) in statuses {
            if case .failure(let got) = LanCrypto.verifyServerHello(
                data: Data([byte]), expectedUnit: unit, keyId: keyId, secret: secret, clientNonce: clientNonce
            ), got == expected {
                check(true, label)
            } else {
                check(false, label)
            }
        }
        if case .failure(.protocolError) = LanCrypto.verifyServerHello(
            data: Data([LanProtocol.helloOK, 0x7A, 0xFC]),
            expectedUnit: unit, keyId: keyId, secret: secret, clientNonce: clientNonce
        ) {
            check(true, "Truncated OK ServerHello fails with protocolError")
        } else {
            check(false, "Truncated OK ServerHello did not fail")
        }
    }

    private static func runRecordCryptoChecks(_ check: (Bool, String) -> Void) {
        let key = SymmetricKey(data: Data((0x10...0x2F).map { UInt8($0) }))
        let samples = [
            Data([0x28, 0x00, 0x00]),
            Data([0x01, 0x08, 0x00]) + Data("IDENTITY".utf8),
            Data([0x19, 0x2D, 0x02]) + Data(repeating: 0xAB, count: LanProtocol.maxFrame - 3),
        ]
        for (idx, plain) in samples.enumerated() {
            do {
                let wire = try LanCrypto.sealRecord(key: key, dir: LanProtocol.dirC2S, seq: UInt64(idx), plaintext: plain)
                check(wire.count == 2 + plain.count + LanProtocol.tagLen,
                      "Sealed record \(idx) has exact length header+cipher+tag")
                let plainLen = UInt16(wire[0]) | (UInt16(wire[1]) << 8)
                let body = Data(wire.dropFirst(2))
                let opened = try LanCrypto.openRecord(key: key, dir: LanProtocol.dirC2S, seq: UInt64(idx),
                                                      plainLen: plainLen, ciphertextAndTag: body)
                check(opened == plain, "Record \(idx) round-trips through AES-256-GCM")
            } catch {
                check(false, "Record \(idx) failed round-trip: \(error)")
            }
        }

        let plain = Data([0x2B, 0x04, 0x00, 1, 2, 3, 4])
        let sealed = try! LanCrypto.sealRecord(key: key, dir: LanProtocol.dirC2S, seq: 7, plaintext: plain)
        let plainLen = UInt16(sealed[0]) | (UInt16(sealed[1]) << 8)
        let body = Data(sealed.dropFirst(2))

        var badCipher = body
        badCipher[0] ^= 0x80
        check((try? LanCrypto.openRecord(key: key, dir: LanProtocol.dirC2S, seq: 7,
                                         plainLen: plainLen, ciphertextAndTag: badCipher)) == nil,
              "Tampered ciphertext fails authentication")

        var badTag = body
        badTag[badTag.count - 1] ^= 0x01
        check((try? LanCrypto.openRecord(key: key, dir: LanProtocol.dirC2S, seq: 7,
                                         plainLen: plainLen, ciphertextAndTag: badTag)) == nil,
              "Tampered GCM tag fails authentication")

        check((try? LanCrypto.openRecord(key: key, dir: LanProtocol.dirC2S, seq: 8,
                                         plainLen: plainLen, ciphertextAndTag: body)) == nil,
              "Wrong sequence number fails authentication")

        check((try? LanCrypto.openRecord(key: key, dir: LanProtocol.dirS2C, seq: 7,
                                         plainLen: plainLen, ciphertextAndTag: body)) == nil,
              "Wrong direction byte fails authentication")

        check((try? LanCrypto.sealRecord(key: key, dir: LanProtocol.dirC2S, seq: 0, plaintext: Data([0x01, 0x00]))) == nil,
              "Plaintext shorter than 3 bytes is refused")
        check((try? LanCrypto.sealRecord(key: key, dir: LanProtocol.dirC2S, seq: 0,
                                         plaintext: Data(repeating: 0, count: LanProtocol.maxFrame + 1))) == nil,
              "Plaintext longer than 560 bytes is refused")
    }

    private static func runRecordStreamChecks(_ check: (Bool, String) -> Void) {
        let key = SymmetricKey(data: Data((0x30...0x4F).map { UInt8($0) }))
        let p0 = Data([0x14, 0x00, 0x00])
        let p1 = Data([0x01, 0x05, 0x00]) + Data("HELLO".utf8)
        let p2 = Data([0x19, 0x2D, 0x02]) + Data(repeating: 0x5A, count: LanProtocol.maxFrame - 3)
        let r0 = try! LanCrypto.sealRecord(key: key, dir: LanProtocol.dirS2C, seq: 0, plaintext: p0)
        let r1 = try! LanCrypto.sealRecord(key: key, dir: LanProtocol.dirS2C, seq: 1, plaintext: p1)
        let r2 = try! LanCrypto.sealRecord(key: key, dir: LanProtocol.dirS2C, seq: 2, plaintext: p2)

        // Byte-by-byte fragmented delivery across all three records.
        var stream = LanRecordStream()
        var decoded: [Data] = []
        let combined = r0 + r1 + r2
        for (seqIndex, byte) in combined.enumerated() {
            stream.append(Data([byte]))
            if let rec = try? stream.nextRecord() {
                if let pt = try? LanCrypto.openRecord(key: key, dir: LanProtocol.dirS2C, seq: UInt64(decoded.count),
                                                      plainLen: rec.plainLen, ciphertextAndTag: rec.ciphertextAndTag) {
                    decoded.append(pt)
                }
            }
            _ = seqIndex
        }
        check(decoded == [p0, p1, p2], "LanRecordStream reassembles byte-fragmented TCP records cleanly")

        // Coalesced delivery in a single chunk.
        var coalesced = LanRecordStream()
        coalesced.append(combined)
        var coalescedOut: [Data] = []
        while let rec = try? coalesced.nextRecord() {
            let pt = try! LanCrypto.openRecord(key: key, dir: LanProtocol.dirS2C, seq: UInt64(coalescedOut.count),
                                               plainLen: rec.plainLen, ciphertextAndTag: rec.ciphertextAndTag)
            coalescedOut.append(pt)
        }
        check(coalescedOut == [p0, p1, p2], "LanRecordStream splits coalesced TCP records cleanly")

        // Invalid lengths (< 3 or > 560) fail immediately.
        for badLen: UInt16 in [0, 2, UInt16(LanProtocol.maxFrame + 1), 0xFFFF] {
            var badStream = LanRecordStream()
            badStream.append(Data([UInt8(badLen & 0xFF), UInt8(badLen >> 8)]))
            var threwInvalid = false
            do {
                _ = try badStream.nextRecord()
            } catch LanRecordError.invalidLength(let got) where got == badLen {
                threwInvalid = true
            } catch {}
            check(threwInvalid, "LanRecordStream rejects invalid record length \(badLen)")
        }
    }

    private static func runPayloadParsingChecks(_ check: (Bool, String) -> Void) {
        let keyId = Data([1, 2, 3, 4, 5, 6, 7, 8])
        let secret = Data((0..<32).map { UInt8($0) })
        var credBytes = Data([
            LanProtocol.credValid | LanProtocol.credWifiUp,
            LanProtocol.version,
            UInt8(LanProtocol.tcpPort & 0xFF),
            UInt8(LanProtocol.tcpPort >> 8),
            192, 168, 1, 42,
        ])
        credBytes.append(keyId)
        credBytes.append(secret)
        let cred = LanCredReply(payload: credBytes)
        check(cred?.isValid == true && cred?.wifiUp == true
              && cred?.port == LanProtocol.tcpPort
              && cred?.host == "192.168.1.42"
              && cred?.credential == LanCredential(keyId: keyId, secret: secret),
              "LanCredReply decodes flags, port, IPv4 octets, keyId and secret")

        var wifiDownCred = credBytes
        wifiDownCred[0] = LanProtocol.credValid
        wifiDownCred[4] = 0; wifiDownCred[5] = 0; wifiDownCred[6] = 0; wifiDownCred[7] = 0
        let down = LanCredReply(payload: wifiDownCred)
        check(down?.isValid == true && down?.wifiUp == false && down?.host == nil && down?.credential != nil,
              "LanCredReply preserves a valid credential even before Wi-Fi is up")

        var invalidFlagCred = credBytes
        invalidFlagCred[0] = 0
        let unbonded = LanCredReply(payload: invalidFlagCred)
        check(unbonded != nil && unbonded?.isValid == false && unbonded?.credential == nil,
              "LanCredReply without credValid yields no credential")

        check(LanCredReply(payload: credBytes.prefix(47)) == nil,
              "Truncated LanCredReply is rejected")
        var badVerCred = credBytes
        badVerCred[1] = 2
        check(LanCredReply(payload: badVerCred) == nil,
              "Unsupported LanCredReply protocol version is rejected")

        let hintBytes = Data([
            LanProtocol.hintWifiUp,
            LanProtocol.version,
            UInt8(LanProtocol.tcpPort & 0xFF),
            UInt8(LanProtocol.tcpPort >> 8),
            192, 168, 1, 42,
        ])
        let hint = LanHint(payload: hintBytes)
        check(hint?.wifiUp == true && hint?.port == LanProtocol.tcpPort && hint?.host == "192.168.1.42",
              "LanHint decodes Wi-Fi status, LE port and IPv4 octet order")

        let hintDown = LanHint(payload: Data([0, LanProtocol.version, 0x16, 0xB9, 192, 168, 1, 42]))
        check(hintDown?.wifiUp == false && hintDown?.host == nil,
              "LanHint with wifiUp clear reports no reachable host")
        check(LanHint(payload: hintBytes.prefix(7)) == nil,
              "Truncated LanHint is rejected")

        check(LanCrypto.unitBytes(from: "7AFC20") == Data([0x7A, 0xFC, 0x20])
              && LanCrypto.unitBytes(from: "7afc20") == Data([0x7A, 0xFC, 0x20])
              && LanCrypto.unitBytes(from: "000000") == nil
              && LanCrypto.unitBytes(from: "7AFC2") == nil
              && LanCrypto.unitBytes(from: "7AFC2G") == nil,
              "unitBytes parses 6-char hex units and rejects zero/malformed values")
    }

    private static func runPolicyChecks(_ check: (Bool, String) -> Void) {
        check(LanTransportDecision.shouldUseLan(isDemo: false, supported: true, unit: "7AFC20", hasCredential: true),
              "Supported machine with unit and credential is LAN-eligible")
        check(!LanTransportDecision.shouldUseLan(isDemo: true, supported: true, unit: "7AFC20", hasCredential: true)
              && !LanTransportDecision.shouldUseLan(isDemo: false, supported: false, unit: "7AFC20", hasCredential: true)
              && !LanTransportDecision.shouldUseLan(isDemo: false, supported: true, unit: "", hasCredential: true)
              && !LanTransportDecision.shouldUseLan(isDemo: false, supported: true, unit: "7AFC20", hasCredential: false),
              "Demo, unsupported, unidentified or unprovisioned machines skip LAN")

        check(LanTransportDecision.initialStateWhenPointing(radioDown: true, lanEligible: true) == .searching,
              "Bluetooth off with a LAN key starts in searching during the LAN grace window")
        check(LanTransportDecision.initialStateWhenPointing(radioDown: true, lanEligible: false) == .bluetoothOff,
              "Bluetooth off without a LAN key surfaces Bluetooth off immediately")
        check(LanTransportDecision.stateAfterLanGraceExpired(radioDown: true, connected: false) == .bluetoothOff
              && LanTransportDecision.stateAfterLanGraceExpired(radioDown: true, connected: true) == nil
              && LanTransportDecision.stateAfterLanGraceExpired(radioDown: false, connected: false) == nil,
              "LAN grace timer only transitions to bluetoothOff if still disconnected with radio down")

        check(LanTransportDecision.offlineNoticeMessage(hasLanCredential: true) == "Connect to the machine to make changes."
              && LanTransportDecision.offlineNoticeMessage(hasLanCredential: false) == "Bring your device near the machine to make changes.",
              "Offline notice drops proximity wording once a machine has Wi-Fi access")

        check(LanTransportDecision.shouldRequestCredential(
            transportIsBluetooth: true, trustStandingIsBondedOrTrusted: true,
            unit: "7AFC20", hasCredential: false, alreadyRequestedOnLink: false),
              "Bonded BLE link without a stored key silently requests a LAN credential")
        check(!LanTransportDecision.shouldRequestCredential(
            transportIsBluetooth: false, trustStandingIsBondedOrTrusted: true,
            unit: "7AFC20", hasCredential: false, alreadyRequestedOnLink: false)
              && !LanTransportDecision.shouldRequestCredential(
                transportIsBluetooth: true, trustStandingIsBondedOrTrusted: false,
                unit: "7AFC20", hasCredential: false, alreadyRequestedOnLink: false)
              && !LanTransportDecision.shouldRequestCredential(
                transportIsBluetooth: true, trustStandingIsBondedOrTrusted: true,
                unit: "7AFC20", hasCredential: true, alreadyRequestedOnLink: false)
              && !LanTransportDecision.shouldRequestCredential(
                transportIsBluetooth: true, trustStandingIsBondedOrTrusted: true,
                unit: "7AFC20", hasCredential: false, alreadyRequestedOnLink: true),
              "Credential provisioning never fires over Wi-Fi, before bonding, when present, or twice per link")
    }
}
