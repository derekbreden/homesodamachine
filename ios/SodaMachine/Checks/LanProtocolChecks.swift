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
        runCloudAndDirectOtaChecks(check)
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

    private static func runCloudAndDirectOtaChecks(_ check: (Bool, String) -> Void) {
        // CloudCredReply (36 bytes: BleCloudCredPayload)
        let token = Data((0xA0...0xBF).map { UInt8($0) })
        var cloudCredBytes = Data([
            LanProtocol.cloudCredValid | LanProtocol.cloudCredOnline | LanProtocol.cloudCredWifiUp,
            LanProtocol.version,
            0x00, 0x00,
        ])
        cloudCredBytes.append(token)
        check(cloudCredBytes.count == 36, "BleCloudCredPayload wire length is 36 bytes")
        let cloudReply = CloudCredReply(payload: cloudCredBytes)
        check(cloudReply?.isValid == true
              && cloudReply?.cloudOnline == true
              && cloudReply?.wifiUp == true
              && cloudReply?.cloudToken == token,
              "CloudCredReply decodes valid token, online and wifiUp flags")

        var offlineCredBytes = cloudCredBytes
        offlineCredBytes[0] = LanProtocol.cloudCredValid
        let offlineReply = CloudCredReply(payload: offlineCredBytes)
        check(offlineReply?.isValid == true && offlineReply?.cloudOnline == false
              && offlineReply?.wifiUp == false && offlineReply?.cloudToken == token,
              "CloudCredReply preserves a valid token even when machine Wi-Fi/cloud is offline")

        var invalidCloudCred = cloudCredBytes
        invalidCloudCred[0] = LanProtocol.cloudCredWifiUp
        let invalidReply = CloudCredReply(payload: invalidCloudCred)
        check(invalidReply != nil && invalidReply?.isValid == false && invalidReply?.cloudToken == nil,
              "CloudCredReply without cloudCredValid yields nil token")
        check(CloudCredReply(payload: cloudCredBytes.prefix(35)) == nil,
              "Truncated CloudCredReply is rejected")
        var badVerCloud = cloudCredBytes
        badVerCloud[1] = 2
        check(CloudCredReply(payload: badVerCloud) == nil,
              "Unsupported CloudCredReply protocol version is rejected")

        // DirectOtaStatus (12 bytes: BleDirectOtaStatusPayload)
        let otaBytes = Data([
            DirectOtaPhase.installing.rawValue,
            OTATarget.mainBoard.rawValue,
            OTAKind.app.rawValue,
            64,       // percent
            1,        // stepDone
            3,        // stepTotal
            DirectOtaError.none.rawValue,
            LanProtocol.directOtaFlagUpdateAvail | LanProtocol.directOtaFlagCapable | LanProtocol.directOtaFlagWifiUp,
            0x78, 0x56, 0x34, 0x12,  // bytesDone LE = 0x12345678
        ])
        let ota = DirectOtaStatus(payload: otaBytes)
        check(ota?.phase == .installing
              && ota?.isActive == true
              && ota?.target == OTATarget.mainBoard.rawValue
              && ota?.kind == OTAKind.app.rawValue
              && ota?.percent == 64
              && ota?.stepDone == 1
              && ota?.stepTotal == 3
              && ota?.err == DirectOtaError.none
              && ota?.updateAvailable == true
              && ota?.capable == true
              && ota?.wifiUp == true
              && ota?.canDirectOta == true
              && ota?.bytesDone == 0x12345678,
              "DirectOtaStatus decodes all 12 wire bytes including LE bytesDone and flags")

        // Capable without Wi-Fi up cannot start direct OTA
        var noWifiOta = otaBytes
        noWifiOta[0] = DirectOtaPhase.idle.rawValue
        noWifiOta[7] = LanProtocol.directOtaFlagCapable
        let idleNoWifi = DirectOtaStatus(payload: noWifiOta)
        check(idleNoWifi?.capable == true && idleNoWifi?.wifiUp == false
              && idleNoWifi?.canDirectOta == false && idleNoWifi?.isActive == false,
              "DirectOtaStatus requires both capable and wifiUp for canDirectOta")

        // Error decoding + percent clamping + invalid payloads
        var failedOta = otaBytes
        failedOta[0] = DirectOtaPhase.failed.rawValue
        failedOta[3] = 150
        failedOta[6] = DirectOtaError.verify.rawValue
        let failed = DirectOtaStatus(payload: failedOta)
        check(failed?.phase == .failed && failed?.isActive == false
              && failed?.percent == 100 && failed?.err == .verify
              && !(failed?.err.message.isEmpty ?? true),
              "DirectOtaStatus decodes failure phase, error reason, and clamps percent to 100")

        check(DirectOtaStatus(payload: otaBytes.prefix(11)) == nil,
              "Truncated DirectOtaStatus is rejected")
        var unknownPhase = otaBytes
        unknownPhase[0] = 99
        check(DirectOtaStatus(payload: unknownPhase) == nil,
              "Unknown DirectOtaStatus phase is rejected")

        check(DirectOtaStatus.commandPayload(action: LanProtocol.directOtaActInstall, targetMask: 0x05) == Data([2, 5]),
              "DirectOtaStatus.commandPayload packs [action, targetMask]")
        check(DirectOtaStatus.targetMask(forTargets: ["appliance", "art"])
              == (LanProtocol.directOtaMaskSelf | LanProtocol.directOtaMaskArt)
              && DirectOtaStatus.targetMask(forTargets: []) == LanProtocol.directOtaMaskAll,
              "DirectOtaStatus.targetMask maps firmware target names to DIRECT_OTA_MASK bits")

        check(DirectOtaError.machineBusy.rawValue == 8
              && DirectOtaError.machineBusy.message == "Finish pouring or wait for the current cycle to end, then try again.",
              "DirectOtaError.machineBusy maps wire code 8 to clear busy copy")

        // Phone name truncation (0x32, 1..24 B UTF-8 on scalar boundary)
        let asciiName = LanProtocol.phoneNamePayload("  Derek's Long Kitchen iPhone 15 Pro  ")
        check(asciiName.count == LanProtocol.phoneNameMax
              && String(data: asciiName, encoding: .utf8) == "Derek's Long Kitchen iPh",
              "phoneNamePayload trims and truncates ASCII names to 24 bytes")
        let emojiName = LanProtocol.phoneNamePayload(String(repeating: "🥤", count: 8))
        check(emojiName.count == 24 && String(data: emojiName, encoding: .utf8) == String(repeating: "🥤", count: 6),
              "phoneNamePayload preserves valid UTF-8 scalar boundaries")
        let boundaryName = LanProtocol.phoneNamePayload(String(repeating: "a", count: 22) + "🥤")
        check(boundaryName.count == 22 && String(data: boundaryName, encoding: .utf8) == String(repeating: "a", count: 22),
              "phoneNamePayload drops a trailing multi-byte scalar that would exceed 24 bytes")

        // TrustedPhoneEntry (36 B, frame 0x34)
        let phoneNameBytes = Array("Derek's iPhone".utf8)
        var trustEntryBytes = Data([
            1, // index
            3, // total
            LanProtocol.trustListFlagCurrent | LanProtocol.trustListFlagHasKey,
        ])
        trustEntryBytes.append(Data([0x10, 0x20, 0x30, 0x40, 0x50, 0x60, 0x70, 0x80]))
        trustEntryBytes.append(UInt8(phoneNameBytes.count))
        trustEntryBytes.append(contentsOf: phoneNameBytes)
        trustEntryBytes.append(contentsOf: [UInt8](repeating: 0, count: LanProtocol.phoneNameMax - phoneNameBytes.count))
        check(trustEntryBytes.count == 36, "BleTrustListEntryPayload wire size is 36 bytes")
        let trustEntry = TrustedPhoneEntry(payload: trustEntryBytes)
        check(trustEntry?.index == 1 && trustEntry?.total == 3
              && trustEntry?.isCurrent == true && trustEntry?.hasKey == true
              && trustEntry?.keyId == Data([0x10, 0x20, 0x30, 0x40, 0x50, 0x60, 0x70, 0x80])
              && trustEntry?.name == "Derek's iPhone"
              && trustEntry?.displayName == "Derek's iPhone",
              "TrustedPhoneEntry decodes all 36 wire bytes")
        var unnamedEntry = trustEntryBytes
        unnamedEntry[11] = 0
        check(TrustedPhoneEntry(payload: unnamedEntry)?.displayName == "Phone 2",
              "Unnamed trusted phone falls back to Phone N")
        check(TrustedPhoneEntry(payload: trustEntryBytes.prefix(35)) == nil,
              "Truncated TrustedPhoneEntry is rejected")

        // Trust revoke request (9 B, frame 0x35) and reply (2 B, frame 0x36)
        let revokeByIndex = LanProtocol.trustRevokePayload(mode: LanProtocol.trustRevokeByIndex, index: 2)
        check(revokeByIndex == Data([0, 2, 0, 0, 0, 0, 0, 0, 0]),
              "trustRevokePayload encodes byIndex as 9 bytes")
        let keyArg = Data([1, 2, 3, 4, 5, 6, 7, 8])
        let revokeByKey = LanProtocol.trustRevokePayload(mode: LanProtocol.trustRevokeByKeyId, keyId: keyArg)
        check(revokeByKey == Data([1, 1, 2, 3, 4, 5, 6, 7, 8]),
              "trustRevokePayload encodes byKeyId as 9 bytes")
        let revokeAll = LanProtocol.trustRevokePayload(mode: LanProtocol.trustRevokeAll)
        check(revokeAll == Data([2, 0, 0, 0, 0, 0, 0, 0, 0]),
              "trustRevokePayload encodes revoke-all as 9 bytes")
        let revokeResp = TrustRevokeReply(payload: Data([1, 2]))
        check(revokeResp?.ok == true && revokeResp?.remaining == 2
              && TrustRevokeReply(payload: Data([0, 0]))?.ok == false
              && TrustRevokeReply(payload: Data([1])) == nil,
              "TrustRevokeReply decodes ok and remaining count and rejects truncated payloads")

        // Factory reset magic (4 B, frame 0x37)
        check(LanProtocol.factoryReset == 0x37
              && LanProtocol.factoryResetPayload() == Data([0x46, 0x52, 0x53, 0x54]),
              "Factory reset frame uses 0x37 with FRST magic")

        // CloudRelayMessage JSON & URL helpers
        let keyId = Data([0x01, 0x23, 0x45, 0x67, 0x89, 0xAB, 0xCD, 0xEF])
        let authJSON = CloudRelayMessage.encodeAuth(unit: "7afc20", cloudToken: token, keyId: keyId, tzMin: -360)
        check(authJSON != nil
              && authJSON?.contains("\"t\":\"auth\"") == true
              && authJSON?.contains("\"role\":\"phone\"") == true
              && authJSON?.contains("\"unit\":\"7AFC20\"") == true
              && authJSON?.contains("\"keyId\":\"0123456789abcdef\"") == true
              && authJSON?.contains("\"token\":\"\(LanProtocol.hexLower(token))\"") == true
              && authJSON?.contains("\"tzMin\":-360") == true,
              "CloudRelayMessage.encodeAuth formats relay auth JSON with uppercase unit, lower hex token/keyId and signed tzMin")
        check(CloudRelayMessage.encodeAuth(unit: "000000", cloudToken: token, keyId: keyId, tzMin: 0) == nil
              && CloudRelayMessage.encodeAuth(unit: "7AFC20", cloudToken: Data([1, 2]), keyId: keyId, tzMin: 0) == nil
              && CloudRelayMessage.encodeAuth(unit: "7AFC20", cloudToken: token, keyId: Data([1]), tzMin: 0) == nil,
              "CloudRelayMessage.encodeAuth rejects unset unit or malformed token/keyId")

        check(CloudRelayMessage.decodeServerEvent("{\"t\":\"ok\",\"machineOnline\":true}") == .ok
              && CloudRelayMessage.decodeServerEvent("{\"t\":\"err\",\"code\":\"auth_failed\"}") == .error(code: "auth_failed", message: nil)
              && CloudRelayMessage.decodeServerEvent("{\"t\":\"err\",\"code\":\"machine_offline\"}") == .error(code: "machine_offline", message: nil)
              && CloudRelayMessage.decodeServerEvent("{\"t\":\"err\",\"code\":\"busy\"}") == .error(code: "busy", message: nil)
              && CloudRelayMessage.decodeServerEvent("{\"t\":\"peer_closed\"}") == .other(type: "peer_closed")
              && CloudRelayMessage.decodeServerEvent("not json") == nil,
              "CloudRelayMessage.decodeServerEvent decodes ok, auth_failed, machine_offline, busy, and peer_closed")

        check(CloudRelayMessage.relayURL(from: URL(string: "https://homesodamachine.com")!)?.absoluteString == "wss://homesodamachine.com/ws/relay"
              && CloudRelayMessage.relayURL(from: URL(string: "http://192.168.1.10:3000/")!)?.absoluteString == "ws://192.168.1.10:3000/ws/relay"
              && CloudRelayMessage.relayURL(from: URL(string: "ftp://example.com")!) == nil,
              "CloudRelayMessage.relayURL maps https/http origins to wss/ws /ws/relay")
    }

    private static func runPolicyChecks(_ check: (Bool, String) -> Void) {
        // Direct LAN is strictly opt-in (default false -> NEVER triggers Local Network prompt)
        check(!LanTransportDecision.shouldUseLan(isDemo: false, supported: true, unit: "7AFC20",
                                                 hasCredential: true, localWifiEnabled: false),
              "Direct LAN stays off by default even with a stored credential so iOS never shows Local Network prompt")
        check(LanTransportDecision.shouldUseLan(isDemo: false, supported: true, unit: "7AFC20",
                                                hasCredential: true, localWifiEnabled: true),
              "Opted-in supported machine with unit and credential is LAN-eligible")
        check(!LanTransportDecision.shouldUseLan(isDemo: true, supported: true, unit: "7AFC20",
                                                 hasCredential: true, localWifiEnabled: true)
              && !LanTransportDecision.shouldUseLan(isDemo: false, supported: false, unit: "7AFC20",
                                                    hasCredential: true, localWifiEnabled: true)
              && !LanTransportDecision.shouldUseLan(isDemo: false, supported: true, unit: "",
                                                    hasCredential: true, localWifiEnabled: true)
              && !LanTransportDecision.shouldUseLan(isDemo: false, supported: true, unit: "7AFC20",
                                                    hasCredential: false, localWifiEnabled: true),
              "Demo, unsupported, unidentified or unprovisioned machines skip LAN even when opted in")

        // Cloud Relay is the default remote transport once both HSML key and cloud token exist
        check(LanTransportDecision.shouldUseCloud(isDemo: false, supported: true, unit: "7AFC20",
                                                  hasLanCredential: true, hasCloudCredential: true),
              "Supported machine with HSML credential and cloud token uses Cloud Relay by default")
        check(!LanTransportDecision.shouldUseCloud(isDemo: true, supported: true, unit: "7AFC20",
                                                   hasLanCredential: true, hasCloudCredential: true)
              && !LanTransportDecision.shouldUseCloud(isDemo: false, supported: false, unit: "7AFC20",
                                                      hasLanCredential: true, hasCloudCredential: true)
              && !LanTransportDecision.shouldUseCloud(isDemo: false, supported: true, unit: "",
                                                      hasLanCredential: true, hasCloudCredential: true)
              && !LanTransportDecision.shouldUseCloud(isDemo: false, supported: true, unit: "7AFC20",
                                                      hasLanCredential: false, hasCloudCredential: true)
              && !LanTransportDecision.shouldUseCloud(isDemo: false, supported: true, unit: "7AFC20",
                                                      hasLanCredential: true, hasCloudCredential: false),
              "Cloud Relay requires a real supported machine with unit, HSML credential, and cloud token")

        check(LanTransportDecision.hasRemoteTransport(isDemo: false, supported: true, unit: "7AFC20",
                                                      hasLanCredential: true, hasCloudCredential: true,
                                                      localWifiEnabled: false)
              && LanTransportDecision.hasRemoteTransport(isDemo: false, supported: true, unit: "7AFC20",
                                                         hasLanCredential: true, hasCloudCredential: false,
                                                         localWifiEnabled: true)
              && !LanTransportDecision.hasRemoteTransport(isDemo: false, supported: true, unit: "7AFC20",
                                                          hasLanCredential: true, hasCloudCredential: false,
                                                          localWifiEnabled: false),
              "hasRemoteTransport reflects Cloud Relay OR opted-in Local Wi-Fi")

        check(LanTransportDecision.initialStateWhenPointing(radioDown: true, remoteEligible: true) == .searching,
              "Bluetooth off with remote transport starts in searching during the grace window")
        check(LanTransportDecision.initialStateWhenPointing(radioDown: true, remoteEligible: false) == .bluetoothOff,
              "Bluetooth off without remote transport surfaces Bluetooth off immediately")
        check(LanTransportDecision.stateAfterRemoteGraceExpired(radioDown: true, connected: false) == .bluetoothOff
              && LanTransportDecision.stateAfterRemoteGraceExpired(radioDown: true, connected: true) == nil
              && LanTransportDecision.stateAfterRemoteGraceExpired(radioDown: false, connected: false) == nil,
              "Remote grace timer only transitions to bluetoothOff if still disconnected with radio down")

        check(LanTransportDecision.offlineNoticeMessage(hasLanCredential: true, hasCloudCredential: true, localWifiEnabled: false)
              == "Connect to the machine to make changes."
              && LanTransportDecision.offlineNoticeMessage(hasLanCredential: true, hasCloudCredential: false, localWifiEnabled: true)
              == "Connect to the machine to make changes."
              && LanTransportDecision.offlineNoticeMessage(hasLanCredential: true, hasCloudCredential: false, localWifiEnabled: false)
              == "Bring your device near the machine to make changes."
              && LanTransportDecision.offlineNoticeMessage(hasLanCredential: false, hasCloudCredential: false, localWifiEnabled: false)
              == "Bring your device near the machine to make changes.",
              "Offline notice drops proximity wording whenever Cloud Relay or opted-in Local Wi-Fi is available")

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
              "LAN credential provisioning never fires off BLE, before bonding, when present, or twice per link")

        check(LanTransportDecision.shouldRequestCloudCredential(
            transportIsBluetooth: true, transportIsLan: false, trustStandingIsBondedOrTrusted: true,
            unit: "7AFC20", hasCloudCredential: false, alreadyRequestedOnLink: false)
              && LanTransportDecision.shouldRequestCloudCredential(
                transportIsBluetooth: false, transportIsLan: true, trustStandingIsBondedOrTrusted: false,
                unit: "7AFC20", hasCloudCredential: false, alreadyRequestedOnLink: false),
              "Cloud token provisioning fires silently over bonded BLE or an already-authenticated LAN link")
        check(!LanTransportDecision.shouldRequestCloudCredential(
            transportIsBluetooth: true, transportIsLan: false, trustStandingIsBondedOrTrusted: false,
            unit: "7AFC20", hasCloudCredential: false, alreadyRequestedOnLink: false)
              && !LanTransportDecision.shouldRequestCloudCredential(
                transportIsBluetooth: true, transportIsLan: false, trustStandingIsBondedOrTrusted: true,
                unit: "7AFC20", hasCloudCredential: true, alreadyRequestedOnLink: false)
              && !LanTransportDecision.shouldRequestCloudCredential(
                transportIsBluetooth: true, transportIsLan: false, trustStandingIsBondedOrTrusted: true,
                unit: "7AFC20", hasCloudCredential: false, alreadyRequestedOnLink: true)
              && !LanTransportDecision.shouldRequestCloudCredential(
                transportIsBluetooth: false, transportIsLan: false, trustStandingIsBondedOrTrusted: true,
                unit: "7AFC20", hasCloudCredential: false, alreadyRequestedOnLink: false),
              "Cloud token provisioning skips unbonded BLE, already-stored tokens, duplicate requests, and non-BLE/LAN links")
    }
}
