import Foundation
import os

private let log = Logger(subsystem: "com.derekbreden.SodaMachine", category: "BLE")

/// Direct-to-machine Wi-Fi OTA controls (`0x2F..0x31`) and phone-relayed
/// firmware image pulls (`0x10..0x13`).
extension BLEManager {
    // ── Direct-to-Machine Wi-Fi/Cloud OTA (0x2F..0x31) ──────────────────

    /// Queries whether the machine supports direct Wi-Fi OTA and any active
    /// machine-side update progress (`BLE_FRAME_DIRECT_OTA_QUERY = 0x31`).
    func queryDirectOtaStatus() {
        guard !demoMode, linked, hasActiveLink else { return }
        sendBLEFrame(type: LanProtocol.directOtaQuery, payload: Data())
    }

    /// Asks the machine to check homesodamachine.com directly over Wi-Fi.
    func checkDirectUpdate() {
        guard !demoMode, linked, hasActiveLink else { return }
        sendBLEFrame(
            type: LanProtocol.directOtaStart,
            payload: DirectOtaStatus.commandPayload(
                action: LanProtocol.directOtaActCheck,
                targetMask: LanProtocol.directOtaMaskAll
            )
        )
        log.info("Requested direct OTA check")
    }

    /// Starts a machine-side Wi-Fi/cloud OTA download & install (`0x2F`).
    func startDirectUpdate(targetMask: UInt8 = LanProtocol.directOtaMaskAll) {
        guard !demoMode, linked, hasActiveLink else { return }
        let mask = targetMask == 0 ? LanProtocol.directOtaMaskAll : targetMask
        sendBLEFrame(
            type: LanProtocol.directOtaStart,
            payload: DirectOtaStatus.commandPayload(
                action: LanProtocol.directOtaActInstall,
                targetMask: mask
            )
        )
        log.info("Started direct OTA install (mask=0x\(String(mask, radix: 16)))")
    }

    func handleDirectOtaStatus(_ payload: Data) {
        guard let status = DirectOtaStatus(payload: payload) else { return }
        let prev = directOtaStatus
        directOtaStatus = status
        if prev?.phase != status.phase || prev?.err != status.err {
            log.info("Direct OTA: phase=\(status.phase.rawValue) target=\(status.target) step=\(status.stepDone)/\(status.stepTotal) pct=\(status.percent)% err=\(status.err.rawValue) flags=0x\(String(status.flags, radix: 16))")
        }
        if status.phase == .done && prev?.phase != .done && linked {
            send("IDENTITY")
        }
    }

    // ── Phone-relayed image push ─────────────────────────────────────────

    /// Start pushing one image. `data` has already been verified against the
    /// manifest sha256; crc32 goes onto the wire for the board to verify.
    func startUpdate(image: FirmwareImage, data: Data, on model: MachineModel) {
        guard otaProgress == nil else { return }
        guard let target = image.otaTarget(on: model) else { return }

        otaImage = image
        otaData = data
        otaProgress = OTAProgress(target: image.target, what: image.what,
                                  sent: 0, total: data.count)

        var payload = Data([target.rawValue, image.otaKind.rawValue])
        payload.append(contentsOf: withUnsafeBytes(of: UInt32(data.count).littleEndian, Array.init))
        payload.append(contentsOf: withUnsafeBytes(of: image.crc32.littleEndian, Array.init))
        sendBLEFrame(type: Self.bleOtaBegin, payload: payload)
        log.info("OTA \(image.target): \(data.count) bytes, crc \(image.crc32)")
    }

    /// Push every outdated image in dependency order (far display, main board, radio board last).
    func startUpdateAll(_ images: [FirmwareImage], on model: MachineModel,
                        fetch: @escaping (FirmwareImage) async throws -> Data) {
        guard otaQueue.isEmpty, otaProgress == nil, !images.isEmpty else { return }
        otaModel = model
        otaRun = images
        otaFetch = fetch
        otaQueueDone = 0
        func order(_ i: FirmwareImage) -> Int {
            switch i.otaTarget(on: model) {
            case .farDisplay: return 0
            case .mainBoard:  return 1
            case .radioBoard: return 2
            case nil:         return 3
            }
        }
        otaQueue = images.sorted { (order($0), $0.kind == "art" ? 0 : 1)
                                 < (order($1), $0.kind == "art" ? 0 : 1) }
        pumpQueue()
    }

    func pumpQueue() {
        guard let next = otaQueue.first, let fetch = otaFetch else {
            otaFetch = nil
            return
        }
        Task { [weak self] in
            guard let self else { return }
            do {
                let data = try await fetch(next)
                guard self.otaQueue.first?.target == next.target else { return }
                self.startUpdate(image: next, data: data, on: self.otaModel)
            } catch {
                self.otaProgress = OTAProgress(target: next.target, what: next.what,
                                               sent: 0, total: next.bytes,
                                               failure: error.localizedDescription)
                self.otaQueue = []
                self.otaFetch = nil
            }
        }
    }

    func cancelUpdate() {
        guard let image = otaImage else { return }
        log.info("OTA \(image.target): cancelled")
        otaNextImageTask?.cancel()
        otaNextImageTask = nil
        otaQueue = []
        otaFetch = nil
        finishUpdate(failure: "cancelled")
    }

    func finishUpdate(failure: String?) {
        if var p = otaProgress {
            p.failure = failure
            p.finished = failure == nil
            otaProgress = p
        }
        otaImage = nil
        otaData = Data()

        guard failure == nil else {
            otaNextImageTask?.cancel()
            otaNextImageTask = nil
            otaQueue = []
            otaFetch = nil
            return
        }
        if !otaQueue.isEmpty { otaQueue.removeFirst(); otaQueueDone += 1 }
        guard !otaQueue.isEmpty else {
            otaFetch = nil
            otaSettlingSince = Date()
            machineVersions = MachineVersions()
            startSettleLoop()
            return
        }
        // Wait for the board that just flashed to reboot and re-establish its relay link.
        otaNextImageTask?.cancel()
        otaNextImageTask = Task { [weak self] in
            try? await Task.sleep(for: .seconds(12))
            guard !Task.isCancelled, let self, !self.otaQueue.isEmpty else { return }
            self.otaNextImageTask = nil
            self.otaProgress = nil
            self.pumpQueue()
        }
    }

    private func startSettleLoop() {
        otaSettleTask?.cancel()
        otaSettleTask = Task { [weak self] in
            while !Task.isCancelled {
                guard let self, let began = self.otaSettlingSince else { return }
                guard Date().timeIntervalSince(began) < Self.otaSettleGiveUp else {
                    self.otaSettlingSince = nil
                    self.otaSettleTask = nil
                    return
                }
                if self.linked { self.send("IDENTITY") }
                try? await Task.sleep(for: .seconds(3))
            }
        }
    }

    func handleOtaNeed(_ payload: Data) {
        guard payload.count >= 6, !otaData.isEmpty else { return }
        let b = payload.startIndex
        let offset = Int(UInt32(payload[b]) | (UInt32(payload[b + 1]) << 8) |
                         (UInt32(payload[b + 2]) << 16) | (UInt32(payload[b + 3]) << 24))
        let want = Int(UInt16(payload[b + 4]) | (UInt16(payload[b + 5]) << 8))
        guard offset >= 0, offset < otaData.count, want > 0 else { return }
        let end = min(offset + want, otaData.count)

        var frame = Data()
        frame.append(contentsOf: withUnsafeBytes(of: UInt32(offset).littleEndian, Array.init))
        frame.append(otaData[offset..<end])
        sendBLEFrame(type: Self.bleOtaData, payload: frame)

        if var p = otaProgress, end > p.sent {
            p.sent = end
            otaProgress = p
            let pct = Int((p.fraction * 100).rounded())
            updateTransferProgress(
                title: "Updating \(current?.displayName ?? "Soda Machine")",
                subtitle: "Installing \(p.what) (\(pct)%)",
                fraction: p.fraction
            )
        }
    }

    func handleOtaEnd(_ payload: Data) {
        guard payload.count >= 6 else { return }
        let b = payload.startIndex
        let state = payload[b]
        let err = OTAError(rawValue: payload[b + 1]) ?? .none
        // OTA_STATE_DONE is 3 (proto_msg.h).
        if state == 3 {
            log.info("OTA \(self.otaImage?.target ?? "?"): verified and set to boot")
            finishUpdate(failure: nil)
        } else {
            log.error("OTA failed: state \(state), \(err.detail)")
            finishUpdate(failure: err.message)
        }
    }

    private static let versionCoreBytes = 29
    private static let versionEpochBytes = 33

    func handleVersions(_ payload: Data) {
        guard payload.count >= 1 else { return }
        let b = payload.startIndex
        let count = min(Int(payload[b]), 3)
        guard count > 0 else { return }
        let stride = (payload.count - 1) / count
        guard stride >= Self.versionCoreBytes else { return }
        var found = MachineVersions()
        for i in 0..<count {
            let o = b + 1 + i * stride
            guard payload.count >= (o - b) + Self.versionCoreBytes else { break }
            let board = payload[o]
            let raw = payload[(o + 1)..<(o + 25)].prefix { $0 != 0 }
            found.byBoard[board] = String(data: Data(raw), encoding: .utf8) ?? ""
            found.artCrc[board] = UInt32(payload[o + 25]) | (UInt32(payload[o + 26]) << 8)
                                | (UInt32(payload[o + 27]) << 16) | (UInt32(payload[o + 28]) << 24)
            guard stride >= Self.versionEpochBytes,
                  payload.count >= (o - b) + Self.versionEpochBytes else { continue }
            found.buildEpoch[board] = UInt32(payload[o + 29]) | (UInt32(payload[o + 30]) << 8)
                                    | (UInt32(payload[o + 31]) << 16) | (UInt32(payload[o + 32]) << 24)
        }
        guard let m = current else { return }
        m.versions = found
        m.versionsReadAt = Date()
        if let began = otaSettlingSince,
           Date().timeIntervalSince(began) >= Self.otaSettleFloor,
           otaRun.allSatisfy({ UpdateAssessment.standing(of: $0, versions: found, model: otaModel) != .unknown }) {
            otaSettlingSince = nil
            otaSettleTask?.cancel()
            otaSettleTask = nil
        }
        directory.touch()
    }
}
