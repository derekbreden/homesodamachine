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
/// AES-GCM record framing run off the main actor via `SecureStreamSession`.
final class CloudSession {
    static let maxInFlight = 6

    let unit: String
    private(set) var isOpen = false
    var canSendStreamFrame: Bool { isOpen && !cancelled && inFlightWrites < Self.maxInFlight }

    var onOpen: (() -> Void)?
    var onFrame: ((Data) -> Void)?
    var onReadyToSend: (() -> Void)?
    var onClose: ((CloudCloseReason) -> Void)?

    private struct LaunchConfig: Sendable {
        let relayURL: URL
        let authJSON: String
        let streamConfig: SecureStreamConfig
    }

    private let launchConfig: LaunchConfig?
    private var cancelled = false
    private var inFlightWrites = 0
    private var outboundContinuation: AsyncStream<SecureStreamOutboundItem>.Continuation?
    private var runTask: Task<Void, Never>?

    init(origin: URL, unit: String, credential: LanCredential, cloudToken: Data, tzMin: Int) {
        self.unit = unit.uppercased()
        if let relayURL = CloudRelayMessage.relayURL(from: origin),
           let unitBytes = LanCrypto.unitBytes(from: self.unit),
           credential.isValid,
           cloudToken.count == LanProtocol.cloudTokenLen,
           let authJSON = CloudRelayMessage.encodeAuth(
               unit: self.unit,
               cloudToken: cloudToken,
               keyId: credential.keyId,
               tzMin: tzMin
           ) {
            self.launchConfig = LaunchConfig(
                relayURL: relayURL,
                authJSON: authJSON,
                streamConfig: SecureStreamConfig(
                    label: "Cloud",
                    unitBytes: unitBytes,
                    credential: credential,
                    handshakeTimeout: .seconds(10)
                )
            )
        } else {
            self.launchConfig = nil
        }
    }

    func start() {
        guard !cancelled, runTask == nil else { return }
        guard let launchConfig else {
            cancelled = true
            let close = onClose
            Task { @MainActor in
                close?(.failed("invalid cloud relay URL or credential"))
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
            let reason = await Self.runRelaySession(
                launchConfig: launchConfig,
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
    private nonisolated static func runRelaySession(
        launchConfig: LaunchConfig,
        outboundStream: AsyncStream<SecureStreamOutboundItem>,
        outboundContinuation: AsyncStream<SecureStreamOutboundItem>.Continuation,
        onOpen: @escaping @MainActor @Sendable () -> Void,
        onFrame: @escaping @MainActor @Sendable (Data) -> Void,
        onWriteCompleted: @escaping @MainActor @Sendable () -> Void
    ) async -> CloudCloseReason {
        var request = URLRequest(url: launchConfig.relayURL)
        request.timeoutInterval = 15
        request.cachePolicy = .reloadIgnoringLocalCacheData

        let webSocket = URLSession.shared.webSocketTask(with: request)
        webSocket.resume()
        defer { webSocket.cancel(with: .normalClosure, reason: nil) }

        let wire = CloudWebSocketWire(webSocket: webSocket)
        let reason: CloudCloseReason
        do {
            try await SecureStreamSession.run(
                wire: wire,
                config: launchConfig.streamConfig,
                outboundStream: outboundStream,
                outboundContinuation: outboundContinuation,
                beforeHandshake: {
                    try await wire.authenticateRelay(authJSON: launchConfig.authJSON)
                },
                onOpen: onOpen,
                onFrame: onFrame,
                onWriteCompleted: onWriteCompleted
            )
            reason = .cancelled
        } catch is CancellationError {
            reason = .cancelled
        } catch let error as CloudWireError {
            reason = mapCloudWireError(error)
        } catch let error as SecureStreamError {
            reason = mapStreamError(error)
        } catch {
            if Task.isCancelled {
                reason = .cancelled
            } else {
                reason = .failed("Cloud relay closed: \(error.localizedDescription)")
            }
        }

        if reason != .cancelled {
            log.info("Cloud session closing: \(String(describing: reason))")
        }
        return reason
    }

    private nonisolated static func mapCloudWireError(_ error: CloudWireError) -> CloudCloseReason {
        switch error {
        case .relayError(let code, let message):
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
        case .machineOffline:
            return .machineOffline
        case .protocolFailure(let detail), .closed(let detail):
            return .failed(detail)
        }
    }

    private nonisolated static func mapStreamError(_ error: SecureStreamError) -> CloudCloseReason {
        switch error {
        case .handshake(let err):
            switch err {
            case .authRejected:  return .hsmlAuthRejected
            case .notReady:      return .notReady
            case .busy:          return .busy
            case .badRequest:    return .failed("Machine rejected cloud handshake request")
            case .unitMismatch:  return .failed("Cloud unit mismatch")
            case .macMismatch:   return .failed("Machine MAC verification failed over cloud")
            case .protocolError: return .failed("Cloud HSML handshake protocol error")
            }
        case .handshakeTimedOut:
            return .failed("Cloud relay handshake timed out")
        case .keepaliveTimedOut:
            return .failed("Cloud relay keepalive timeout")
        case .peerClosed(let detail),
             .protocolFailure(let detail),
             .sendFailed(let detail),
             .receiveFailed(let detail):
            return .failed(detail)
        }
    }
}

private nonisolated enum CloudWireError: Error, Sendable {
    case relayError(code: String, message: String?)
    case machineOffline
    case protocolFailure(String)
    case closed(String)
}

private nonisolated struct CloudWebSocketWire: SecureStreamWire {
    let webSocket: URLSessionWebSocketTask

    func authenticateRelay(authJSON: String) async throws {
        try await sendText(authJSON)
        while !Task.isCancelled {
            let message = try await receiveMessage()
            switch message {
            case .string(let text):
                guard let event = CloudRelayMessage.decodeServerEvent(text) else {
                    throw CloudWireError.protocolFailure("Cloud relay returned invalid auth reply")
                }
                switch event {
                case .ok:
                    return
                case .error(let code, let message):
                    throw CloudWireError.relayError(code: code, message: message)
                case .other:
                    continue
                }
            case .data:
                throw CloudWireError.protocolFailure("Unexpected binary frame before relay auth")
            @unknown default:
                continue
            }
        }
        throw CancellationError()
    }

    func sendBinary(_ data: Data) async throws {
        try await withTaskCancellationHandler {
            do {
                try await webSocket.send(.data(data))
            } catch is CancellationError {
                throw CancellationError()
            } catch {
                if Task.isCancelled { throw CancellationError() }
                throw SecureStreamError.sendFailed("Cloud write failed: \(error.localizedDescription)")
            }
        } onCancel: {
            webSocket.cancel(with: .normalClosure, reason: nil)
        }
    }

    func receiveBinaryChunk() async throws -> WireChunk {
        while !Task.isCancelled {
            let message = try await receiveMessage()
            switch message {
            case .string(let text):
                guard let event = CloudRelayMessage.decodeServerEvent(text) else { continue }
                switch event {
                case .ok:
                    continue
                case .error(let code, let message):
                    throw CloudWireError.relayError(code: code, message: message)
                case .other(let type):
                    if type == "peer_closed" || type == "closed" || type == "bye" || type == "machine_offline" {
                        throw CloudWireError.machineOffline
                    }
                    continue
                }
            case .data(let chunk):
                if chunk.isEmpty { continue }
                return WireChunk(data: chunk, isEndOfStream: false)
            @unknown default:
                continue
            }
        }
        throw CancellationError()
    }

    private func sendText(_ text: String) async throws {
        try await withTaskCancellationHandler {
            do {
                try await webSocket.send(.string(text))
            } catch is CancellationError {
                throw CancellationError()
            } catch {
                if Task.isCancelled { throw CancellationError() }
                throw CloudWireError.closed("Cloud relay auth send failed: \(error.localizedDescription)")
            }
        } onCancel: {
            webSocket.cancel(with: .normalClosure, reason: nil)
        }
    }

    private func receiveMessage() async throws -> URLSessionWebSocketTask.Message {
        try await withTaskCancellationHandler {
            do {
                return try await webSocket.receive()
            } catch is CancellationError {
                throw CancellationError()
            } catch {
                if Task.isCancelled { throw CancellationError() }
                throw CloudWireError.closed("Cloud relay closed: \(error.localizedDescription)")
            }
        } onCancel: {
            webSocket.cancel(with: .normalClosure, reason: nil)
        }
    }
}
