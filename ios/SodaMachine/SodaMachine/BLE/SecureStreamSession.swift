import CryptoKit
import Foundation
import os

private nonisolated let log = Logger(subsystem: "com.derekbreden.SodaMachine", category: "SecureStream")

/// One binary chunk delivered by an underlying transport wire (`LanTransport` TCP
/// or `CloudTransport` WebSocket), paired with whether the peer signalled EOF.
nonisolated struct WireChunk: Sendable {
    let data: Data
    let isEndOfStream: Bool
}

/// Binary stream wire abstraction shared by LAN TCP and Cloud Relay WebSocket transports.
nonisolated protocol SecureStreamWire: Sendable {
    /// Writes raw bytes (ClientHello, ClientAuth MAC, or an AES-256-GCM record).
    func sendBinary(_ data: Data) async throws
    /// Reads the next binary chunk from the peer.
    func receiveBinaryChunk() async throws -> WireChunk
}

/// Outbound items queued sequentially for encryption and transmission in strict `txSeq` order.
nonisolated enum SecureStreamOutboundItem: Sendable {
    case frame(Data)
    case ping
}

/// Wire-level failures produced by the shared HSML handshake, record cipher, and keepalive engine.
nonisolated enum SecureStreamError: Error, Sendable {
    case handshake(LanHandshakeError)
    case handshakeTimedOut
    case keepaliveTimedOut
    case peerClosed(String)
    case protocolFailure(String)
    case sendFailed(String)
    case receiveFailed(String)
}

/// Timing and identity parameters for one HSML AES-256-GCM session.
nonisolated struct SecureStreamConfig: Sendable {
    let label: String
    let unitBytes: Data
    let credential: LanCredential
    let handshakeTimeout: Duration
    let pingIdleInterval: Duration
    let rxDeadInterval: Duration
    let keepalivePollInterval: Duration

    init(
        label: String,
        unitBytes: Data,
        credential: LanCredential,
        handshakeTimeout: Duration,
        pingIdleInterval: Duration = .seconds(10),
        rxDeadInterval: Duration = .seconds(25),
        keepalivePollInterval: Duration = .seconds(2)
    ) {
        self.label = label
        self.unitBytes = unitBytes
        self.credential = credential
        self.handshakeTimeout = handshakeTimeout
        self.pingIdleInterval = pingIdleInterval
        self.rxDeadInterval = rxDeadInterval
        self.keepalivePollInterval = keepalivePollInterval
    }
}

/// Shared HSML mutual-authentication handshake, AES-256-GCM record framing,
/// and keepalive engine used identically by `LanSession` and `CloudSession`.
nonisolated enum SecureStreamSession {
    private struct HandshakeOutcome: Sendable {
        let keys: LanSessionKeys
        let leftover: Data
        let sawEndOfStream: Bool
    }

    private enum KeepaliveAction: Sendable {
        case none
        case sendPing
        case timeout
    }

    /// Monotonic keepalive state shared between the inbound reader and keepalive timer task.
    private actor KeepaliveClock {
        private var lastRx: ContinuousClock.Instant = .now
        private var lastPing: ContinuousClock.Instant?

        func noteRx() {
            lastRx = .now
            lastPing = nil
        }

        func evaluate(pingIdle: Duration, rxDead: Duration) -> KeepaliveAction {
            let now = ContinuousClock.now
            let idle = lastRx.duration(to: now)
            if idle >= rxDead {
                return .timeout
            }
            guard idle >= pingIdle else { return .none }
            if let lastPing, lastPing.duration(to: now) < pingIdle {
                return .none
            }
            self.lastPing = now
            return .sendPing
        }
    }

    /// Runs the full HSML session lifecycle off the main actor:
    /// optional transport preamble (e.g. Cloud Relay JSON auth) -> HSML handshake
    /// (bounded by `config.handshakeTimeout`) -> concurrent encrypted RX, sequential
    /// `txSeq`-ordered TX, and monotonic keepalive until close or cancellation.
    @concurrent
    static func run<Wire: SecureStreamWire>(
        wire: Wire,
        config: SecureStreamConfig,
        outboundStream: AsyncStream<SecureStreamOutboundItem>,
        outboundContinuation: AsyncStream<SecureStreamOutboundItem>.Continuation,
        beforeHandshake: (@Sendable () async throws -> Void)? = nil,
        onOpen: @escaping @MainActor @Sendable () -> Void,
        onFrame: @escaping @MainActor @Sendable (Data) -> Void,
        onWriteCompleted: @escaping @MainActor @Sendable () -> Void
    ) async throws {
        let handshake = try await withTimeout(
            config.handshakeTimeout,
            timeoutError: .handshakeTimedOut
        ) {
            if let beforeHandshake {
                try await beforeHandshake()
            }
            return try await performHandshake(wire: wire, config: config)
        }

        try Task.checkCancellation()
        await onOpen()
        try Task.checkCancellation()

        let keepalive = KeepaliveClock()
        let keys = handshake.keys

        try await withThrowingTaskGroup(of: Void.self) { group in
            // Reader task: owns LanRecordStream and rxSeq exclusively.
            group.addTask {
                var recordStream = LanRecordStream()
                var rxSeq: UInt64 = 0

                func decryptAndDeliver(_ chunk: Data) async throws {
                    guard !chunk.isEmpty else { return }
                    recordStream.append(chunk)
                    while true {
                        let record: (plainLen: UInt16, ciphertextAndTag: Data)?
                        do {
                            record = try recordStream.nextRecord()
                        } catch {
                            throw SecureStreamError.protocolFailure("\(config.label) decrypt/frame error: \(error)")
                        }
                        guard let rec = record else { break }
                        let plaintext: Data
                        do {
                            plaintext = try LanCrypto.openRecord(
                                key: keys.s2cKey,
                                dir: LanProtocol.dirS2C,
                                seq: rxSeq,
                                plainLen: rec.plainLen,
                                ciphertextAndTag: rec.ciphertextAndTag
                            )
                        } catch {
                            throw SecureStreamError.protocolFailure("\(config.label) decrypt/frame error: \(error)")
                        }
                        rxSeq &+= 1
                        await keepalive.noteRx()
                        try Task.checkCancellation()
                        await onFrame(plaintext)
                    }
                }

                if !handshake.leftover.isEmpty {
                    try await decryptAndDeliver(handshake.leftover)
                }
                if handshake.sawEndOfStream {
                    throw SecureStreamError.peerClosed("\(config.label) peer closed connection")
                }

                while !Task.isCancelled {
                    let chunk = try await wire.receiveBinaryChunk()
                    if !chunk.data.isEmpty {
                        try await decryptAndDeliver(chunk.data)
                    }
                    if chunk.isEndOfStream {
                        throw SecureStreamError.peerClosed("\(config.label) peer closed connection")
                    }
                }
            }

            // Writer task: owns txSeq and pingSeq exclusively so records hit the wire in strict order.
            group.addTask {
                var txSeq: UInt64 = 0
                var pingSeq: UInt32 = 0

                for await item in outboundStream {
                    try Task.checkCancellation()
                    switch item {
                    case .frame(let plaintext):
                        let record: Data
                        do {
                            record = try LanCrypto.sealRecord(
                                key: keys.c2sKey,
                                dir: LanProtocol.dirC2S,
                                seq: txSeq,
                                plaintext: plaintext
                            )
                        } catch {
                            throw SecureStreamError.protocolFailure("\(config.label) seal failed: \(error)")
                        }
                        txSeq &+= 1
                        try await wire.sendBinary(record)
                        await onWriteCompleted()

                    case .ping:
                        pingSeq &+= 1
                        var pingFrame = Data([LanProtocol.ping, 0x04, 0x00])
                        var seqLE = pingSeq.littleEndian
                        withUnsafeBytes(of: &seqLE) { pingFrame.append(contentsOf: $0) }
                        let record: Data
                        do {
                            record = try LanCrypto.sealRecord(
                                key: keys.c2sKey,
                                dir: LanProtocol.dirC2S,
                                seq: txSeq,
                                plaintext: pingFrame
                            )
                        } catch {
                            throw SecureStreamError.protocolFailure("\(config.label) ping seal failed: \(error)")
                        }
                        txSeq &+= 1
                        try await wire.sendBinary(record)
                    }
                }
            }

            // Keepalive task: sends ping after 10s idle and drops session at 25s idle.
            group.addTask {
                while !Task.isCancelled {
                    try await Task.sleep(for: config.keepalivePollInterval)
                    switch await keepalive.evaluate(
                        pingIdle: config.pingIdleInterval,
                        rxDead: config.rxDeadInterval
                    ) {
                    case .none:
                        break
                    case .sendPing:
                        outboundContinuation.yield(.ping)
                    case .timeout:
                        log.info("\(config.label) keepalive timeout")
                        throw SecureStreamError.keepaliveTimedOut
                    }
                }
            }

            defer {
                group.cancelAll()
                outboundContinuation.finish()
            }
            try await group.next()
        }
    }

    private static func performHandshake<Wire: SecureStreamWire>(
        wire: Wire,
        config: SecureStreamConfig
    ) async throws -> HandshakeOutcome {
        let clientNonce = LanCrypto.randomBytes(LanProtocol.nonceLen)
        let hello = LanCrypto.buildClientHello(
            keyId: config.credential.keyId,
            clientNonce: clientNonce
        )
        try await wire.sendBinary(hello)

        var buffer = Data()
        var sawEndOfStream = false

        // Inspect byte 0 (status) immediately: on rejection the server sends only 1 byte and closes.
        while true {
            let chunk = try await wire.receiveBinaryChunk()
            if !chunk.data.isEmpty {
                buffer.append(chunk.data)
            }
            if let status = buffer.first, status != LanProtocol.helloOK {
                let verified = LanCrypto.verifyServerHello(
                    data: Data([status]),
                    expectedUnit: config.unitBytes,
                    keyId: config.credential.keyId,
                    secret: config.credential.secret,
                    clientNonce: clientNonce
                )
                if case .failure(let err) = verified {
                    throw SecureStreamError.handshake(err)
                }
                throw SecureStreamError.protocolFailure("Unexpected ServerHello status \(status)")
            }
            if buffer.count >= LanProtocol.serverHelloLen {
                sawEndOfStream = chunk.isEndOfStream
                break
            }
            if chunk.isEndOfStream {
                throw SecureStreamError.peerClosed(
                    buffer.isEmpty ? "ServerHello EOF" : "ServerHello truncated"
                )
            }
        }

        let serverHello = Data(buffer.prefix(LanProtocol.serverHelloLen))
        let leftover = buffer.count > LanProtocol.serverHelloLen
            ? Data(buffer.dropFirst(LanProtocol.serverHelloLen))
            : Data()

        let verified = LanCrypto.verifyServerHello(
            data: serverHello,
            expectedUnit: config.unitBytes,
            keyId: config.credential.keyId,
            secret: config.credential.secret,
            clientNonce: clientNonce
        )
        switch verified {
        case .failure(let err):
            throw SecureStreamError.handshake(err)
        case .success(let result):
            try await wire.sendBinary(result.clientMac)
            return HandshakeOutcome(
                keys: result.keys,
                leftover: leftover,
                sawEndOfStream: sawEndOfStream
            )
        }
    }

    private static func withTimeout<T: Sendable>(
        _ duration: Duration,
        timeoutError: SecureStreamError,
        operation: @escaping @Sendable () async throws -> T
    ) async throws -> T {
        try await withThrowingTaskGroup(of: T.self) { group in
            group.addTask {
                try await operation()
            }
            group.addTask {
                try await Task.sleep(for: duration)
                throw timeoutError
            }
            defer { group.cancelAll() }
            guard let value = try await group.next() else {
                throw timeoutError
            }
            return value
        }
    }
}
