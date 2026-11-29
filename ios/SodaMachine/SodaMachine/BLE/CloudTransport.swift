import CryptoKit
import Foundation
import os

private nonisolated let log = Logger(subsystem: "com.derekbreden.SodaMachine", category: "Cloud")

nonisolated enum CloudCloseReason: Equatable, Sendable {
    case relayAuthRejected
    case machineOffline
    case busy
    case hsmlAuthRejected
    case notReady
    case failed(String)
    case cancelled
}

// ── Zero-knowledge Cloud Relay session (WSS + HSML AES-256-GCM) ──────────

/// One mutually-authenticated, AES-256-GCM encrypted session to a soda machine
/// relayed through `wss://<origin>/ws/relay`.
///
/// The relay only sees the outer JSON auth envelope (unit, per-machine cloud
/// token, keyId, local tzMin) and opaque ciphertext frames. The inner stream is
/// byte-for-byte identical to `LanSession` (`HSML` handshake + AES-256-GCM
/// records over `[type:1][len:2 LE][payload]`).
///
/// Public methods and callbacks run on MainActor; WebSocket I/O, handshake and
/// AES-GCM record framing run on a dedicated serial DispatchQueue.
final class CloudSession {
    static let maxInFlight = 6

    let unit: String
    private(set) var isOpen = false
    var canSendStreamFrame: Bool { isOpen && !cancelled && inFlightWrites < Self.maxInFlight }

    var onOpen: (() -> Void)?
    var onFrame: ((Data) -> Void)?
    var onReadyToSend: (() -> Void)?
    var onClose: ((CloudCloseReason) -> Void)?

    private var cancelled = false
    private var inFlightWrites = 0
    private var core: CloudSessionCore?

    init(origin: URL, unit: String, credential: LanCredential, cloudToken: Data, tzMin: Int) {
        self.unit = unit.uppercased()
        self.core = nil
        guard let relayURL = CloudRelayMessage.relayURL(from: origin),
              let unitBytes = LanCrypto.unitBytes(from: self.unit),
              credential.isValid,
              cloudToken.count == LanProtocol.cloudTokenLen,
              let authJSON = CloudRelayMessage.encodeAuth(
                unit: self.unit,
                cloudToken: cloudToken,
                keyId: credential.keyId,
                tzMin: tzMin
              ) else {
            return
        }
        self.core = CloudSessionCore(
            relayURL: relayURL,
            authJSON: authJSON,
            unitBytes: unitBytes,
            credential: credential,
            onOpen: { [weak self] in
                guard let self, !self.cancelled else { return }
                self.isOpen = true
                self.onOpen?()
            },
            onFrame: { [weak self] frame in
                guard let self, !self.cancelled, self.isOpen else { return }
                self.onFrame?(frame)
            },
            onWriteCompleted: { [weak self] in
                guard let self, !self.cancelled, self.isOpen else { return }
                let wasFull = self.inFlightWrites >= Self.maxInFlight
                self.inFlightWrites = max(0, self.inFlightWrites - 1)
                if wasFull && self.inFlightWrites < Self.maxInFlight {
                    self.onReadyToSend?()
                }
            },
            onClose: { [weak self] reason in
                guard let self, !self.cancelled else { return }
                self.cancelled = true
                self.isOpen = false
                self.core = nil
                self.onClose?(reason)
            }
        )
    }

    func start() {
        guard !cancelled else { return }
        guard let core else {
            cancelled = true
            let close = onClose
            DispatchQueue.main.async {
                MainActor.assumeIsolated { close?(.failed("invalid cloud relay URL or credential")) }
            }
            return
        }
        core.start()
    }

    func sendFrame(_ frame: Data) {
        guard isOpen, !cancelled, let core else { return }
        inFlightWrites += 1
        core.sendFrame(frame)
    }

    func cancel() {
        guard !cancelled else { return }
        cancelled = true
        isOpen = false
        inFlightWrites = 0
        core?.cancel()
        core = nil
    }
}

private nonisolated final class CloudSessionCore: @unchecked Sendable {
    private enum State {
        case idle
        case authenticating
        case handshaking
        case open
        case closed
    }

    private static let handshakeTimeoutSeconds: Double = 10.0
    private static let pingIdleSeconds: Double = 10.0
    private static let rxDeadSeconds: Double = 25.0

    private let queue = DispatchQueue(label: "com.derekbreden.SodaMachine.cloud.session")
    private let relayURL: URL
    private let authJSON: String
    private let unitBytes: Data
    private let credential: LanCredential

    private let onOpen: @MainActor @Sendable () -> Void
    private let onFrame: @MainActor @Sendable (Data) -> Void
    private let onWriteCompleted: @MainActor @Sendable () -> Void
    private let onClose: @MainActor @Sendable (CloudCloseReason) -> Void

    private var state: State = .idle
    private var task: URLSessionWebSocketTask?
    private var handshakeTimer: DispatchSourceTimer?
    private var keepaliveTimer: DispatchSourceTimer?

    private var clientNonce = Data()
    private var handshakeBuffer = Data()
    private var keys: LanSessionKeys?
    private var txSeq: UInt64 = 0
    private var rxSeq: UInt64 = 0
    private var recordStream = LanRecordStream()

    private var lastRxNanos: UInt64 = 0
    private var lastPingNanos: UInt64 = 0
    private var pingSeq: UInt32 = 0

    init(
        relayURL: URL,
        authJSON: String,
        unitBytes: Data,
        credential: LanCredential,
        onOpen: @escaping @MainActor @Sendable () -> Void,
        onFrame: @escaping @MainActor @Sendable (Data) -> Void,
        onWriteCompleted: @escaping @MainActor @Sendable () -> Void,
        onClose: @escaping @MainActor @Sendable (CloudCloseReason) -> Void
    ) {
        self.relayURL = relayURL
        self.authJSON = authJSON
        self.unitBytes = unitBytes
        self.credential = credential
        self.onOpen = onOpen
        self.onFrame = onFrame
        self.onWriteCompleted = onWriteCompleted
        self.onClose = onClose
    }

    func start() {
        queue.async { [weak self] in
            guard let self, self.state == .idle else { return }
            self.state = .authenticating

            var request = URLRequest(url: self.relayURL)
            request.timeoutInterval = 15
            request.cachePolicy = .reloadIgnoringLocalCacheData

            let ws = URLSession.shared.webSocketTask(with: request)
            self.task = ws

            let timer = DispatchSource.makeTimerSource(queue: self.queue)
            timer.schedule(deadline: .now() + Self.handshakeTimeoutSeconds)
            timer.setEventHandler { [weak self] in
                self?.fail(.failed("Cloud relay handshake timed out"))
            }
            self.handshakeTimer = timer
            timer.resume()

            ws.resume()
            ws.send(.string(self.authJSON)) { [weak self] error in
                guard let self else { return }
                self.queue.async {
                    guard self.state == .authenticating else { return }
                    if let error {
                        self.fail(.failed("Cloud relay auth send failed: \(error.localizedDescription)"))
                    }
                }
            }
            self.receiveNextMessage()
        }
    }

    func sendFrame(_ frame: Data) {
        queue.async { [weak self] in
            guard let self, self.state == .open,
                  let keys = self.keys, let ws = self.task else { return }
            let record: Data
            do {
                record = try LanCrypto.sealRecord(
                    key: keys.c2sKey,
                    dir: LanProtocol.dirC2S,
                    seq: self.txSeq,
                    plaintext: frame
                )
            } catch {
                self.fail(.failed("Cloud seal failed: \(error)"))
                return
            }
            self.txSeq &+= 1
            ws.send(.data(record)) { [weak self] error in
                guard let self else { return }
                self.queue.async {
                    guard self.state == .open else { return }
                    if let error {
                        self.fail(.failed("Cloud write failed: \(error.localizedDescription)"))
                        return
                    }
                    let onWriteCompleted = self.onWriteCompleted
                    DispatchQueue.main.async {
                        MainActor.assumeIsolated { onWriteCompleted() }
                    }
                }
            }
        }
    }

    func cancel() {
        queue.async { [weak self] in
            self?.closeInternal(reason: .cancelled, notify: false)
        }
    }

    // ── WebSocket Receive Loop ───────────────────────────────────────────

    private func receiveNextMessage() {
        guard state != .closed, let ws = task else { return }
        ws.receive { [weak self] result in
            guard let self else { return }
            self.queue.async {
                guard self.state != .closed else { return }
                switch result {
                case .failure(let error):
                    self.fail(.failed("Cloud relay closed: \(error.localizedDescription)"))
                case .success(let message):
                    if self.handleMessage(message) && self.state != .closed {
                        self.receiveNextMessage()
                    }
                }
            }
        }
    }

    /// Returns true if the caller should immediately issue the next receive.
    private func handleMessage(_ message: URLSessionWebSocketTask.Message) -> Bool {
        switch state {
        case .authenticating:
            switch message {
            case .string(let text):
                return handleRelayAuthControl(text)
            case .data:
                fail(.failed("Unexpected binary frame before relay auth"))
                return false
            @unknown default:
                return true
            }

        case .handshaking:
            switch message {
            case .string(let text):
                return handleMidSessionControl(text)
            case .data(let chunk):
                return handleHandshakeBinary(chunk)
            @unknown default:
                return true
            }

        case .open:
            switch message {
            case .string(let text):
                return handleMidSessionControl(text)
            case .data(let chunk):
                processEncryptedBytes(chunk)
                return state == .open
            @unknown default:
                return true
            }

        case .idle, .closed:
            return false
        }
    }

    private func handleRelayAuthControl(_ text: String) -> Bool {
        guard let event = CloudRelayMessage.decodeServerEvent(text) else {
            fail(.failed("Cloud relay returned invalid auth reply"))
            return false
        }
        switch event {
        case .ok:
            beginHsmlHandshake()
            return state == .handshaking
        case .error(let code, let message):
            fail(mapRelayError(code: code, message: message))
            return false
        case .other:
            return true
        }
    }

    private func handleMidSessionControl(_ text: String) -> Bool {
        guard let event = CloudRelayMessage.decodeServerEvent(text) else {
            return true
        }
        switch event {
        case .ok:
            return true
        case .error(let code, let message):
            fail(mapRelayError(code: code, message: message))
            return false
        case .other(let type):
            if type == "peer_closed" || type == "closed" || type == "bye" || type == "machine_offline" {
                fail(.machineOffline)
                return false
            }
            return true
        }
    }

    // ── HSML Handshake over Binary WebSocket Frames ──────────────────────

    private func beginHsmlHandshake() {
        guard state == .authenticating, let ws = task else { return }
        state = .handshaking
        handshakeBuffer.removeAll(keepingCapacity: true)
        clientNonce = LanCrypto.randomBytes(LanProtocol.nonceLen)
        let hello = LanCrypto.buildClientHello(keyId: credential.keyId, clientNonce: clientNonce)
        ws.send(.data(hello)) { [weak self] error in
            guard let self else { return }
            self.queue.async {
                guard self.state == .handshaking else { return }
                if let error {
                    self.fail(.failed("Cloud ClientHello send failed: \(error.localizedDescription)"))
                }
            }
        }
    }

    private func handleHandshakeBinary(_ chunk: Data) -> Bool {
        guard !chunk.isEmpty else { return true }
        handshakeBuffer.append(chunk)
        guard let status = handshakeBuffer.first else { return true }

        if status != LanProtocol.helloOK {
            let verified = LanCrypto.verifyServerHello(
                data: Data([status]),
                expectedUnit: unitBytes,
                keyId: credential.keyId,
                secret: credential.secret,
                clientNonce: clientNonce
            )
            if case .failure(let err) = verified {
                fail(mapHandshakeError(err))
            } else {
                fail(.failed("Unexpected ServerHello status \(status)"))
            }
            return false
        }

        guard handshakeBuffer.count >= LanProtocol.serverHelloLen else {
            return true
        }

        let serverHello = Data(handshakeBuffer.prefix(LanProtocol.serverHelloLen))
        let leftover = handshakeBuffer.count > LanProtocol.serverHelloLen
            ? Data(handshakeBuffer.dropFirst(LanProtocol.serverHelloLen))
            : Data()
        handshakeBuffer.removeAll(keepingCapacity: false)
        finishHandshake(serverHello: serverHello, leftover: leftover)
        // Next receive starts once clientMac finishes sending and state transitions to .open.
        return false
    }

    private func finishHandshake(serverHello: Data, leftover: Data) {
        guard state == .handshaking, let ws = task else { return }
        switch LanCrypto.verifyServerHello(
            data: serverHello,
            expectedUnit: unitBytes,
            keyId: credential.keyId,
            secret: credential.secret,
            clientNonce: clientNonce
        ) {
        case .failure(let err):
            fail(mapHandshakeError(err))
        case .success(let result):
            keys = result.keys
            txSeq = 0
            rxSeq = 0
            ws.send(.data(result.clientMac)) { [weak self] error in
                guard let self else { return }
                self.queue.async {
                    guard self.state == .handshaking else { return }
                    if let error {
                        self.fail(.failed("Cloud ClientAuth send failed: \(error.localizedDescription)"))
                        return
                    }
                    self.handshakeTimer?.cancel()
                    self.handshakeTimer = nil
                    self.state = .open
                    let now = DispatchTime.now().uptimeNanoseconds
                    self.lastRxNanos = now
                    self.lastPingNanos = 0
                    self.startKeepaliveTimer()

                    let onOpen = self.onOpen
                    DispatchQueue.main.async {
                        MainActor.assumeIsolated { onOpen() }
                    }

                    if !leftover.isEmpty {
                        self.processEncryptedBytes(leftover)
                    }
                    if self.state == .open {
                        self.receiveNextMessage()
                    }
                }
            }
        }
    }

    // ── Open Encrypted Record Stream & Keepalive ─────────────────────────

    private func processEncryptedBytes(_ chunk: Data) {
        guard state == .open, !chunk.isEmpty else { return }
        recordStream.append(chunk)
        do {
            while let rec = try recordStream.nextRecord() {
                guard let keys else {
                    fail(.failed("Missing session keys"))
                    return
                }
                let plaintext = try LanCrypto.openRecord(
                    key: keys.s2cKey,
                    dir: LanProtocol.dirS2C,
                    seq: rxSeq,
                    plainLen: rec.plainLen,
                    ciphertextAndTag: rec.ciphertextAndTag
                )
                rxSeq &+= 1
                lastRxNanos = DispatchTime.now().uptimeNanoseconds
                lastPingNanos = 0
                let onFrame = self.onFrame
                DispatchQueue.main.async {
                    MainActor.assumeIsolated { onFrame(plaintext) }
                }
            }
        } catch {
            fail(.failed("Cloud decrypt/frame error: \(error)"))
        }
    }

    private func startKeepaliveTimer() {
        keepaliveTimer?.cancel()
        let timer = DispatchSource.makeTimerSource(queue: queue)
        timer.schedule(deadline: .now() + 2, repeating: 2)
        timer.setEventHandler { [weak self] in
            self?.keepaliveTick()
        }
        keepaliveTimer = timer
        timer.resume()
    }

    private func keepaliveTick() {
        guard state == .open, let keys, let ws = task else { return }
        let now = DispatchTime.now().uptimeNanoseconds
        let idleSec = Double(now &- lastRxNanos) / 1_000_000_000.0
        if idleSec >= Self.rxDeadSeconds {
            fail(.failed("Cloud relay keepalive timeout"))
            return
        }
        guard idleSec >= Self.pingIdleSeconds else { return }
        if lastPingNanos != 0 {
            let sincePing = Double(now &- lastPingNanos) / 1_000_000_000.0
            guard sincePing >= Self.pingIdleSeconds else { return }
        }
        pingSeq &+= 1
        var pingFrame = Data([LanProtocol.ping, 0x04, 0x00])
        var seqLE = pingSeq.littleEndian
        withUnsafeBytes(of: &seqLE) { pingFrame.append(contentsOf: $0) }
        guard let record = try? LanCrypto.sealRecord(
            key: keys.c2sKey,
            dir: LanProtocol.dirC2S,
            seq: txSeq,
            plaintext: pingFrame
        ) else {
            fail(.failed("Cloud ping seal failed"))
            return
        }
        txSeq &+= 1
        lastPingNanos = now
        ws.send(.data(record)) { [weak self] error in
            guard let self else { return }
            self.queue.async {
                guard self.state == .open else { return }
                if let error {
                    self.fail(.failed("Cloud ping write failed: \(error.localizedDescription)"))
                }
            }
        }
    }

    // ── Error Mapping & Teardown ─────────────────────────────────────────

    private func mapRelayError(code: String, message: String?) -> CloudCloseReason {
        switch code {
        case "auth_failed", "unauthorized", "invalid_token":
            return .relayAuthRejected
        case "machine_offline", "offline":
            return .machineOffline
        case "busy":
            return .busy
        default:
            let suffix = message.map { " (\($0))" } ?? ""
            return .failed("Cloud relay rejected connection: \(code)\(suffix)")
        }
    }

    private func mapHandshakeError(_ error: LanHandshakeError) -> CloudCloseReason {
        switch error {
        case .authRejected:  return .hsmlAuthRejected
        case .notReady:      return .notReady
        case .busy:          return .busy
        case .badRequest:    return .failed("Machine rejected cloud handshake request")
        case .unitMismatch:  return .failed("Cloud unit mismatch")
        case .macMismatch:   return .failed("Machine MAC verification failed over cloud")
        case .protocolError: return .failed("Cloud HSML handshake protocol error")
        }
    }

    private func fail(_ reason: CloudCloseReason) {
        log.info("Cloud session closing: \(String(describing: reason))")
        closeInternal(reason: reason, notify: true)
    }

    private func closeInternal(reason: CloudCloseReason, notify: Bool) {
        guard state != .closed else { return }
        state = .closed
        handshakeTimer?.cancel()
        handshakeTimer = nil
        keepaliveTimer?.cancel()
        keepaliveTimer = nil
        task?.cancel(with: .normalClosure, reason: nil)
        task = nil
        keys = nil
        handshakeBuffer.removeAll(keepingCapacity: false)
        recordStream.reset()
        guard notify else { return }
        let onClose = self.onClose
        DispatchQueue.main.async {
            MainActor.assumeIsolated { onClose(reason) }
        }
    }
}
