import CryptoKit
import Foundation
import Network
import os

private nonisolated let log = Logger(subsystem: "com.derekbreden.SodaMachine", category: "LAN")

nonisolated enum LanCloseReason: Equatable, Sendable {
    case authRejected
    case notReady
    case busy
    case failed(String)
    case cancelled
}

// ── Bonjour discovery ────────────────────────────────────────────────────

/// Browses `_sodamachine._tcp` on the local network while searching for a known
/// machine that has a stored LAN credential.
final class LanDiscovery {
    private(set) var isRunning = false
    private(set) var endpoints: [String: NWEndpoint] = [:]

    var onChange: (([String: NWEndpoint]) -> Void)?

    private var core: LanDiscoveryCore?

    func endpoint(for unit: String) -> NWEndpoint? {
        endpoints[unit.uppercased()]
    }

    func start() {
        guard !isRunning else { return }
        isRunning = true
        let core = LanDiscoveryCore { [weak self] found in
            guard let self, self.isRunning else { return }
            self.endpoints = found
            self.onChange?(found)
        } onFailed: { [weak self] in
            guard let self else { return }
            self.isRunning = false
            self.core = nil
        }
        self.core = core
        core.start()
    }

    func stop() {
        guard isRunning || core != nil else { return }
        isRunning = false
        core?.stop()
        core = nil
        endpoints = [:]
    }
}

private nonisolated final class LanDiscoveryCore: @unchecked Sendable {
    private let queue = DispatchQueue(label: "com.derekbreden.SodaMachine.lan.discovery")
    private var browser: NWBrowser?
    private var stopped = false
    private let onResults: @MainActor @Sendable ([String: NWEndpoint]) -> Void
    private let onFailed: @MainActor @Sendable () -> Void

    init(
        onResults: @escaping @MainActor @Sendable ([String: NWEndpoint]) -> Void,
        onFailed: @escaping @MainActor @Sendable () -> Void
    ) {
        self.onResults = onResults
        self.onFailed = onFailed
    }

    func start() {
        queue.async { [weak self] in
            guard let self, !self.stopped, self.browser == nil else { return }
            let params = NWParameters.tcp
            params.includePeerToPeer = false
            let browser = NWBrowser(
                for: .bonjourWithTXTRecord(type: LanProtocol.bonjourType, domain: nil),
                using: params
            )
            browser.browseResultsChangedHandler = { [weak self] results, _ in
                self?.handleResults(results)
            }
            browser.stateUpdateHandler = { [weak self] state in
                guard let self, !self.stopped else { return }
                switch state {
                case .failed(let err):
                    log.error("Bonjour browser failed: \(err.localizedDescription)")
                    self.stopped = true
                    self.browser?.cancel()
                    self.browser = nil
                    let onFailed = self.onFailed
                    DispatchQueue.main.async {
                        MainActor.assumeIsolated { onFailed() }
                    }
                case .waiting(let err):
                    log.debug("Bonjour browser waiting: \(err.localizedDescription)")
                default:
                    break
                }
            }
            self.browser = browser
            browser.start(queue: self.queue)
            log.info("Started Bonjour discovery for \(LanProtocol.bonjourType)")
        }
    }

    func stop() {
        queue.async { [weak self] in
            guard let self, !self.stopped else { return }
            self.stopped = true
            self.browser?.cancel()
            self.browser = nil
        }
    }

    private func handleResults(_ results: Set<NWBrowser.Result>) {
        guard !stopped else { return }
        var found: [String: NWEndpoint] = [:]
        for result in results {
            guard case .bonjour(let txt) = result.metadata,
                  let entry = txt.getEntry(for: "u") else { continue }
            let raw: String?
            switch entry {
            case .string(let s): raw = s
            case .data(let d): raw = String(data: d, encoding: .utf8)
            default: raw = nil
            }
            guard let unit = raw?.trimmingCharacters(in: .whitespacesAndNewlines).uppercased(),
                  LanCrypto.unitBytes(from: unit) != nil else { continue }
            found[unit] = result.endpoint
        }
        let onResults = self.onResults
        DispatchQueue.main.async {
            MainActor.assumeIsolated { onResults(found) }
        }
    }
}

// ── Authenticated AES-256-GCM TCP session ────────────────────────────────

/// One authenticated, encrypted LAN TCP connection to a soda machine.
/// Public methods and callbacks run on MainActor; TCP I/O, handshake and
/// AES-GCM record framing run on a dedicated serial DispatchQueue.
final class LanSession {
    static let maxInFlight = 6

    let unit: String
    private(set) var isOpen = false
    var canSendStreamFrame: Bool { isOpen && !cancelled && inFlightWrites < Self.maxInFlight }

    var onOpen: (() -> Void)?
    var onFrame: ((Data) -> Void)?
    var onReadyToSend: (() -> Void)?
    var onClose: ((LanCloseReason) -> Void)?

    private var cancelled = false
    private var inFlightWrites = 0
    private var core: LanSessionCore?

    init(endpoint: NWEndpoint, unit: String, credential: LanCredential) {
        self.unit = unit.uppercased()
        self.core = nil
        guard let unitBytes = LanCrypto.unitBytes(from: self.unit), credential.isValid else {
            return
        }
        self.core = LanSessionCore(
            endpoint: endpoint,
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

    convenience init?(host: String, port: UInt16, unit: String, credential: LanCredential) {
        guard !host.isEmpty, let nwPort = NWEndpoint.Port(rawValue: port == 0 ? LanProtocol.tcpPort : port) else {
            return nil
        }
        self.init(endpoint: .hostPort(host: NWEndpoint.Host(host), port: nwPort), unit: unit, credential: credential)
    }

    func start() {
        guard !cancelled else { return }
        guard let core else {
            cancelled = true
            let close = onClose
            DispatchQueue.main.async {
                MainActor.assumeIsolated { close?(.failed("invalid LAN endpoint or credential")) }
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

private nonisolated final class LanSessionCore: @unchecked Sendable {
    private enum State {
        case idle
        case connecting
        case handshaking
        case open
        case closed
    }

    private static let handshakeTimeoutSeconds: Double = 5.0
    private static let pingIdleSeconds: Double = 10.0
    private static let rxDeadSeconds: Double = 25.0

    private let queue = DispatchQueue(label: "com.derekbreden.SodaMachine.lan.session")
    private let endpoint: NWEndpoint
    private let unitBytes: Data
    private let credential: LanCredential

    private let onOpen: @MainActor @Sendable () -> Void
    private let onFrame: @MainActor @Sendable (Data) -> Void
    private let onWriteCompleted: @MainActor @Sendable () -> Void
    private let onClose: @MainActor @Sendable (LanCloseReason) -> Void

    private var state: State = .idle
    private var connection: NWConnection?
    private var handshakeTimer: DispatchSourceTimer?
    private var keepaliveTimer: DispatchSourceTimer?

    private var clientNonce = Data()
    private var keys: LanSessionKeys?
    private var txSeq: UInt64 = 0
    private var rxSeq: UInt64 = 0
    private var recordStream = LanRecordStream()

    private var lastRxNanos: UInt64 = 0
    private var lastPingNanos: UInt64 = 0
    private var pingSeq: UInt32 = 0

    init(
        endpoint: NWEndpoint,
        unitBytes: Data,
        credential: LanCredential,
        onOpen: @escaping @MainActor @Sendable () -> Void,
        onFrame: @escaping @MainActor @Sendable (Data) -> Void,
        onWriteCompleted: @escaping @MainActor @Sendable () -> Void,
        onClose: @escaping @MainActor @Sendable (LanCloseReason) -> Void
    ) {
        self.endpoint = endpoint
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
            self.state = .connecting

            let tcp = NWProtocolTCP.Options()
            tcp.noDelay = true
            tcp.enableKeepalive = true
            tcp.keepaliveIdle = 10
            tcp.keepaliveInterval = 3
            tcp.keepaliveCount = 3
            tcp.connectionTimeout = 5

            let params = NWParameters(tls: nil, tcp: tcp)
            params.includePeerToPeer = false

            let conn = NWConnection(to: self.endpoint, using: params)
            self.connection = conn

            let timer = DispatchSource.makeTimerSource(queue: self.queue)
            timer.schedule(deadline: .now() + Self.handshakeTimeoutSeconds)
            timer.setEventHandler { [weak self] in
                self?.fail(.failed("LAN handshake timed out"))
            }
            self.handshakeTimer = timer
            timer.resume()

            conn.stateUpdateHandler = { [weak self] newState in
                self?.handleConnectionState(newState)
            }
            conn.start(queue: self.queue)
        }
    }

    func sendFrame(_ frame: Data) {
        queue.async { [weak self] in
            guard let self, self.state == .open,
                  let keys = self.keys, let conn = self.connection else { return }
            let record: Data
            do {
                record = try LanCrypto.sealRecord(
                    key: keys.c2sKey,
                    dir: LanProtocol.dirC2S,
                    seq: self.txSeq,
                    plaintext: frame
                )
            } catch {
                self.fail(.failed("LAN seal failed: \(error)"))
                return
            }
            self.txSeq &+= 1
            conn.send(content: record, completion: .contentProcessed { [weak self] error in
                guard let self, self.state == .open else { return }
                if let error {
                    self.fail(.failed("LAN write failed: \(error.localizedDescription)"))
                    return
                }
                let onWriteCompleted = self.onWriteCompleted
                DispatchQueue.main.async {
                    MainActor.assumeIsolated { onWriteCompleted() }
                }
            })
        }
    }

    func cancel() {
        queue.async { [weak self] in
            self?.closeInternal(reason: .cancelled, notify: false)
        }
    }

    // ── Handshake ────────────────────────────────────────────────────────

    private func handleConnectionState(_ newState: NWConnection.State) {
        guard state != .closed else { return }
        switch newState {
        case .ready:
            guard state == .connecting else { return }
            beginHandshake()
        case .failed(let error):
            fail(.failed("LAN connection failed: \(error.localizedDescription)"))
        case .cancelled:
            if state != .closed {
                fail(.cancelled)
            }
        default:
            break
        }
    }

    private func beginHandshake() {
        guard state == .connecting, let conn = connection else { return }
        state = .handshaking
        clientNonce = LanCrypto.randomBytes(LanProtocol.nonceLen)
        let hello = LanCrypto.buildClientHello(keyId: credential.keyId, clientNonce: clientNonce)
        conn.send(content: hello, completion: .contentProcessed { [weak self] error in
            guard let self, self.state == .handshaking else { return }
            if let error {
                self.fail(.failed("ClientHello send failed: \(error.localizedDescription)"))
            }
        })
        // Read byte 0 (status) first: on rejection the server sends only 1 byte and closes.
        conn.receive(minimumIncompleteLength: 1, maximumLength: 1) { [weak self] content, _, isComplete, error in
            guard let self, self.state == .handshaking else { return }
            if let error {
                self.fail(.failed("ServerHello read failed: \(error.localizedDescription)"))
                return
            }
            guard let data = content, let status = data.first else {
                self.fail(.failed(isComplete ? "ServerHello EOF" : "ServerHello empty"))
                return
            }
            if status != LanProtocol.helloOK {
                let verified = LanCrypto.verifyServerHello(
                    data: Data([status]),
                    expectedUnit: self.unitBytes,
                    keyId: self.credential.keyId,
                    secret: self.credential.secret,
                    clientNonce: self.clientNonce
                )
                if case .failure(let err) = verified {
                    self.fail(self.mapHandshakeError(err))
                } else {
                    self.fail(.failed("unexpected ServerHello status \(status)"))
                }
                return
            }
            self.receiveExact(count: LanProtocol.serverHelloLen - 1, accumulated: Data([status])) { [weak self] fullHello in
                self?.finishHandshake(serverHello: fullHello)
            }
        }
    }

    private func receiveExact(count: Int, accumulated: Data, completion: @escaping @Sendable (Data) -> Void) {
        guard state == .handshaking, let conn = connection else { return }
        if count == 0 {
            completion(accumulated)
            return
        }
        conn.receive(minimumIncompleteLength: 1, maximumLength: count) { [weak self] content, _, isComplete, error in
            guard let self, self.state == .handshaking else { return }
            if let error {
                self.fail(.failed("ServerHello body read failed: \(error.localizedDescription)"))
                return
            }
            var next = accumulated
            if let content, !content.isEmpty {
                next.append(content)
            }
            let remaining = count - (content?.count ?? 0)
            if remaining <= 0 {
                completion(next)
            } else if isComplete {
                self.fail(.failed("ServerHello truncated"))
            } else {
                self.receiveExact(count: remaining, accumulated: next, completion: completion)
            }
        }
    }

    private func finishHandshake(serverHello: Data) {
        guard state == .handshaking, let conn = connection else { return }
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
            conn.send(content: result.clientMac, completion: .contentProcessed { [weak self] error in
                guard let self, self.state == .handshaking else { return }
                if let error {
                    self.fail(.failed("ClientAuth send failed: \(error.localizedDescription)"))
                    return
                }
                self.handshakeTimer?.cancel()
                self.handshakeTimer = nil
                self.state = .open
                let now = DispatchTime.now().uptimeNanoseconds
                self.lastRxNanos = now
                self.lastPingNanos = 0
                self.startKeepaliveTimer()
                self.receiveRecordsLoop()
                let onOpen = self.onOpen
                DispatchQueue.main.async {
                    MainActor.assumeIsolated { onOpen() }
                }
            })
        }
    }

    // ── Open stream I/O & keepalive ──────────────────────────────────────

    private func receiveRecordsLoop() {
        guard state == .open, let conn = connection else { return }
        conn.receive(minimumIncompleteLength: 1, maximumLength: 16384) { [weak self] content, _, isComplete, error in
            guard let self, self.state == .open else { return }
            if let content, !content.isEmpty {
                self.recordStream.append(content)
                do {
                    while let rec = try self.recordStream.nextRecord() {
                        guard let keys = self.keys else {
                            self.fail(.failed("missing session keys"))
                            return
                        }
                        let plaintext = try LanCrypto.openRecord(
                            key: keys.s2cKey,
                            dir: LanProtocol.dirS2C,
                            seq: self.rxSeq,
                            plainLen: rec.plainLen,
                            ciphertextAndTag: rec.ciphertextAndTag
                        )
                        self.rxSeq &+= 1
                        self.lastRxNanos = DispatchTime.now().uptimeNanoseconds
                        self.lastPingNanos = 0
                        let onFrame = self.onFrame
                        DispatchQueue.main.async {
                            MainActor.assumeIsolated { onFrame(plaintext) }
                        }
                    }
                } catch {
                    self.fail(.failed("LAN decrypt/frame error: \(error)"))
                    return
                }
            }
            if let error {
                self.fail(.failed("LAN read error: \(error.localizedDescription)"))
                return
            }
            if isComplete {
                self.fail(.failed("LAN peer closed connection"))
                return
            }
            self.receiveRecordsLoop()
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
        guard state == .open, let keys, let conn = connection else { return }
        let now = DispatchTime.now().uptimeNanoseconds
        let idleSec = Double(now &- lastRxNanos) / 1_000_000_000.0
        if idleSec >= Self.rxDeadSeconds {
            fail(.failed("LAN keepalive timeout"))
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
            fail(.failed("LAN ping seal failed"))
            return
        }
        txSeq &+= 1
        lastPingNanos = now
        conn.send(content: record, completion: .contentProcessed { [weak self] error in
            guard let self, self.state == .open else { return }
            if let error {
                self.fail(.failed("LAN ping write failed: \(error.localizedDescription)"))
            }
        })
    }

    private func mapHandshakeError(_ error: LanHandshakeError) -> LanCloseReason {
        switch error {
        case .authRejected: return .authRejected
        case .notReady:     return .notReady
        case .busy:         return .busy
        case .badRequest:   return .failed("LAN server rejected request")
        case .unitMismatch: return .failed("LAN unit mismatch")
        case .macMismatch:  return .failed("LAN server MAC verification failed")
        case .protocolError: return .failed("LAN handshake protocol error")
        }
    }

    private func fail(_ reason: LanCloseReason) {
        closeInternal(reason: reason, notify: true)
    }

    private func closeInternal(reason: LanCloseReason, notify: Bool) {
        guard state != .closed else { return }
        state = .closed
        handshakeTimer?.cancel()
        handshakeTimer = nil
        keepaliveTimer?.cancel()
        keepaliveTimer = nil
        connection?.stateUpdateHandler = nil
        connection?.cancel()
        connection = nil
        keys = nil
        recordStream.reset()
        guard notify else { return }
        let onClose = self.onClose
        DispatchQueue.main.async {
            MainActor.assumeIsolated { onClose(reason) }
        }
    }
}
