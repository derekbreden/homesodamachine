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

    private var browseTask: Task<Void, Never>?
    private var runGeneration = 0

    func endpoint(for unit: String) -> NWEndpoint? {
        endpoints[unit.uppercased()]
    }

    func start() {
        guard !isRunning else { return }
        isRunning = true
        runGeneration += 1
        let generation = runGeneration
        browseTask = Task { [weak self] in
            await self?.runBrowser(generation: generation)
        }
    }

    func stop() {
        guard isRunning || browseTask != nil else { return }
        isRunning = false
        runGeneration += 1
        browseTask?.cancel()
        browseTask = nil
        endpoints = [:]
    }

    private func runBrowser(generation: Int) async {
        let params = NWParameters.tcp
        params.includePeerToPeer = false
        let browser = NetworkBrowser(
            for: .bonjour(LanProtocol.bonjourType, includeTxtRecord: true),
            using: params
        )
        browser.onStateUpdate { _, state in
            if case .waiting(let err) = state {
                log.debug("Bonjour browser waiting: \(err.localizedDescription)")
            }
        }
        log.info("Started Bonjour discovery for \(LanProtocol.bonjourType)")

        do {
            try await browser.run { [weak self] (discovered: [Bonjour.Endpoint]) async throws -> Void in
                guard let self, self.isRunning, self.runGeneration == generation, !Task.isCancelled else {
                    return
                }
                let found = Self.extractEndpoints(discovered)
                self.endpoints = found
                self.onChange?(found)
            }
        } catch is CancellationError {
            return
        } catch {
            guard isRunning, runGeneration == generation, !Task.isCancelled else { return }
            log.error("Bonjour browser failed: \(error.localizedDescription)")
            isRunning = false
            browseTask = nil
        }
    }

    private nonisolated static func extractEndpoints(_ discovered: [Bonjour.Endpoint]) -> [String: NWEndpoint] {
        var found: [String: NWEndpoint] = [:]
        for item in discovered {
            guard let entry = item.txtRecord.getEntry(for: "u") else { continue }
            let raw: String?
            switch entry {
            case .string(let s): raw = s
            case .data(let d): raw = String(data: d, encoding: .utf8)
            default: raw = nil
            }
            guard let unit = raw?.trimmingCharacters(in: .whitespacesAndNewlines).uppercased(),
                  LanCrypto.unitBytes(from: unit) != nil else { continue }
            found[unit] = item.nwEndpoint
        }
        return found
    }
}

// ── Authenticated AES-256-GCM TCP session ────────────────────────────────

/// One authenticated, encrypted LAN TCP connection to a soda machine.
/// Public methods and callbacks run on MainActor; TCP I/O, handshake and
/// AES-GCM record framing run off the main actor via `SecureStreamSession`.
final class LanSession {
    static let maxInFlight = 6

    let unit: String
    private(set) var isOpen = false
    var canSendStreamFrame: Bool { isOpen && !cancelled && inFlightWrites < Self.maxInFlight }

    var onOpen: (() -> Void)?
    var onFrame: ((Data) -> Void)?
    var onReadyToSend: (() -> Void)?
    var onClose: ((LanCloseReason) -> Void)?

    private struct LaunchConfig: Sendable {
        let endpoint: NWEndpoint
        let streamConfig: SecureStreamConfig
    }

    private let launchConfig: LaunchConfig?
    private var cancelled = false
    private var inFlightWrites = 0
    private var outboundContinuation: AsyncStream<SecureStreamOutboundItem>.Continuation?
    private var runTask: Task<Void, Never>?

    init(endpoint: NWEndpoint, unit: String, credential: LanCredential) {
        self.unit = unit.uppercased()
        if let unitBytes = LanCrypto.unitBytes(from: self.unit), credential.isValid {
            self.launchConfig = LaunchConfig(
                endpoint: endpoint,
                streamConfig: SecureStreamConfig(
                    label: "LAN",
                    unitBytes: unitBytes,
                    credential: credential,
                    handshakeTimeout: .seconds(5)
                )
            )
        } else {
            self.launchConfig = nil
        }
    }

    convenience init?(host: String, port: UInt16, unit: String, credential: LanCredential) {
        guard !host.isEmpty,
              let nwPort = NWEndpoint.Port(rawValue: port == 0 ? LanProtocol.tcpPort : port) else {
            return nil
        }
        self.init(
            endpoint: .hostPort(host: NWEndpoint.Host(host), port: nwPort),
            unit: unit,
            credential: credential
        )
    }

    func start() {
        guard !cancelled, runTask == nil else { return }
        guard let launchConfig else {
            cancelled = true
            let close = onClose
            Task { @MainActor in
                close?(.failed("invalid LAN endpoint or credential"))
            }
            return
        }

        let (stream, continuation) = AsyncStream.makeStream(of: SecureStreamOutboundItem.self)
        outboundContinuation = continuation

        let onOpenCallback: @MainActor @Sendable () -> Void = { [weak self] in
            guard let self, !self.cancelled else { return }
            self.isOpen = true
            self.onOpen?()
        }
        let onFrameCallback: @MainActor @Sendable (Data) -> Void = { [weak self] frame in
            guard let self, !self.cancelled, self.isOpen else { return }
            self.onFrame?(frame)
        }
        let onWriteCompletedCallback: @MainActor @Sendable () -> Void = { [weak self] in
            guard let self, !self.cancelled, self.isOpen else { return }
            let wasFull = self.inFlightWrites >= Self.maxInFlight
            self.inFlightWrites = max(0, self.inFlightWrites - 1)
            if wasFull && self.inFlightWrites < Self.maxInFlight {
                self.onReadyToSend?()
            }
        }

        runTask = Task { [weak self] in
            let reason = await Self.runConnection(
                endpoint: launchConfig.endpoint,
                config: launchConfig.streamConfig,
                outboundStream: stream,
                outboundContinuation: continuation,
                onOpen: onOpenCallback,
                onFrame: onFrameCallback,
                onWriteCompleted: onWriteCompletedCallback
            )
            guard let self, !self.cancelled else { return }
            self.cancelled = true
            self.isOpen = false
            self.inFlightWrites = 0
            self.outboundContinuation = nil
            self.runTask = nil
            self.onClose?(reason)
        }
    }

    func sendFrame(_ frame: Data) {
        guard isOpen, !cancelled, let outboundContinuation else { return }
        inFlightWrites += 1
        outboundContinuation.yield(.frame(frame))
    }

    func cancel() {
        guard !cancelled else { return }
        cancelled = true
        isOpen = false
        inFlightWrites = 0
        outboundContinuation?.finish()
        outboundContinuation = nil
        runTask?.cancel()
        runTask = nil
    }

    @concurrent
    private nonisolated static func runConnection(
        endpoint: NWEndpoint,
        config: SecureStreamConfig,
        outboundStream: AsyncStream<SecureStreamOutboundItem>,
        outboundContinuation: AsyncStream<SecureStreamOutboundItem>.Continuation,
        onOpen: @escaping @MainActor @Sendable () -> Void,
        onFrame: @escaping @MainActor @Sendable (Data) -> Void,
        onWriteCompleted: @escaping @MainActor @Sendable () -> Void
    ) async -> LanCloseReason {
        let parameters = NWParametersBuilder<TCP>.parameters {
            TCP()
                .noDelay(true)
                .keepalive(idleTimeInSeconds: 10, count: 3, intervalInSeconds: 3)
                .connectionTimeout(5)
        }.peerToPeerIncluded(false)

        do {
            try await withNetworkConnection(to: endpoint, using: parameters) { connection in
                let wire = TcpStreamWire(connection: connection)
                try await SecureStreamSession.run(
                    wire: wire,
                    config: config,
                    outboundStream: outboundStream,
                    outboundContinuation: outboundContinuation,
                    onOpen: onOpen,
                    onFrame: onFrame,
                    onWriteCompleted: onWriteCompleted
                )
            }
            return .cancelled
        } catch is CancellationError {
            return .cancelled
        } catch let error as SecureStreamError {
            return mapStreamError(error)
        } catch {
            if Task.isCancelled { return .cancelled }
            return .failed("LAN connection failed: \(error.localizedDescription)")
        }
    }

    private nonisolated static func mapStreamError(_ error: SecureStreamError) -> LanCloseReason {
        switch error {
        case .handshake(let err):
            switch err {
            case .authRejected:  return .authRejected
            case .notReady:      return .notReady
            case .busy:          return .busy
            case .badRequest:    return .failed("LAN server rejected request")
            case .unitMismatch:  return .failed("LAN unit mismatch")
            case .macMismatch:   return .failed("LAN server MAC verification failed")
            case .protocolError: return .failed("LAN handshake protocol error")
            }
        case .handshakeTimedOut:
            return .failed("LAN handshake timed out")
        case .keepaliveTimedOut:
            return .failed("LAN keepalive timeout")
        case .peerClosed(let detail),
             .protocolFailure(let detail),
             .sendFailed(let detail),
             .receiveFailed(let detail):
            return .failed(detail)
        }
    }
}

private nonisolated struct TcpStreamWire: SecureStreamWire {
    let connection: NetworkConnection<TCP>

    func sendBinary(_ data: Data) async throws {
        do {
            try await connection.send(data)
        } catch is CancellationError {
            throw CancellationError()
        } catch {
            if Task.isCancelled { throw CancellationError() }
            throw SecureStreamError.sendFailed("LAN write failed: \(error.localizedDescription)")
        }
    }

    func receiveBinaryChunk() async throws -> WireChunk {
        do {
            let message = try await connection.receive(atLeast: 1, atMost: 16384)
            return WireChunk(data: message.content, isEndOfStream: message.metadata.endOfStream)
        } catch is CancellationError {
            throw CancellationError()
        } catch {
            if Task.isCancelled { throw CancellationError() }
            throw SecureStreamError.receiveFailed("LAN read error: \(error.localizedDescription)")
        }
    }
}
