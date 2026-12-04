import Foundation
import Network
import os

private let log = Logger(subsystem: "com.derekbreden.SodaMachine", category: "BLE")

/// Cloud Relay and opt-in Local Wi-Fi LAN transport orchestration, silent
/// credential provisioning, and remote grace-window handling.
extension BLEManager {
    func hasLanCredential(for machine: KnownMachine?) -> Bool {
        _ = lanCredentials.version
        guard let machine, !machine.isDemo, !machine.unit.isEmpty else { return false }
        return lanCredentials.load(unit: machine.unit) != nil
    }

    func hasCloudCredential(for machine: KnownMachine?) -> Bool {
        _ = lanCredentials.version
        guard let machine, !machine.isDemo, !machine.unit.isEmpty else { return false }
        return lanCredentials.loadCloudToken(unit: machine.unit) != nil
    }

    func hasRemoteTransport(for machine: KnownMachine?) -> Bool {
        _ = lanCredentials.version
        guard let machine else { return false }
        let hasLan = !machine.unit.isEmpty && lanCredentials.load(unit: machine.unit) != nil
        let hasCloud = !machine.unit.isEmpty && lanCredentials.loadCloudToken(unit: machine.unit) != nil
        return LanTransportDecision.hasRemoteTransport(
            isDemo: machine.isDemo,
            supported: machine.supported,
            unit: machine.unit,
            hasLanCredential: hasLan,
            hasCloudCredential: hasCloud,
            localWifiEnabled: lanCredentials.localWifiEnabled
        )
    }

    func setLocalWifiEnabled(_ enabled: Bool) {
        guard lanCredentials.localWifiEnabled != enabled else { return }
        lanCredentials.localWifiEnabled = enabled
        if !enabled {
            let wasOnWifi = activeTransport == .wifi
            stopLan()
            if wasOnWifi {
                linkGeneration += 1
                activeTransport = .none
                resetPerLinkState()
                connectionState = .searching
                point()
            }
        } else if connectionState != .connected && !demoMode {
            point()
        }
    }

    // ── Silent credential provisioning ───────────────────────────────────

    /// Requests per-bond LAN (`0x28`) and per-machine Cloud Relay (`0x2D`)
    /// credentials once per link after bonding is confirmed.
    func maybeRequestLanCredential() {
        defer { maybeRequestCloudCredential() }
        let bondedOrTrusted = trust == .trusted || trust == .viewer
        let unit = current?.unit ?? ""
        let alreadyHave = !unit.isEmpty && lanCredentials.load(unit: unit) != nil
        guard LanTransportDecision.shouldRequestCredential(
            transportIsBluetooth: activeTransport == .bluetooth,
            trustStandingIsBondedOrTrusted: bondedOrTrusted,
            unit: unit,
            hasCredential: alreadyHave,
            alreadyRequestedOnLink: lanCredRequestedGen == linkGeneration
        ) else { return }

        lanCredRequestedGen = linkGeneration
        let gen = linkGeneration
        sendBLEFrame(type: LanProtocol.lanCredReq, payload: Data())
        log.info("Requested LAN credential for unit \(unit)")

        lanCredRetryTask?.cancel()
        lanCredRetryTask = Task { [weak self] in
            try? await Task.sleep(for: .seconds(3))
            guard !Task.isCancelled, let self, self.linkGeneration == gen,
                  self.activeTransport == .bluetooth,
                  self.trust == .trusted || self.trust == .viewer,
                  let unit = self.current?.unit, !unit.isEmpty,
                  self.lanCredentials.load(unit: unit) == nil else { return }
            self.sendBLEFrame(type: LanProtocol.lanCredReq, payload: Data())
            log.info("Retried LAN credential request for unit \(unit)")
        }
    }

    /// Requests the per-machine 32-byte Cloud Relay / Push token (`0x2D`) over
    /// a bonded BLE link or an authenticated LAN session.
    func maybeRequestCloudCredential() {
        let bondedOrTrusted = trust == .trusted || trust == .viewer
        let unit = current?.unit ?? ""
        let alreadyHave = !unit.isEmpty && lanCredentials.loadCloudToken(unit: unit) != nil
        guard LanTransportDecision.shouldRequestCloudCredential(
            transportIsBluetooth: activeTransport == .bluetooth,
            transportIsLan: activeTransport == .wifi,
            trustStandingIsBondedOrTrusted: bondedOrTrusted,
            unit: unit,
            hasCloudCredential: alreadyHave,
            alreadyRequestedOnLink: cloudCredRequestedGen == linkGeneration
        ) else { return }

        cloudCredRequestedGen = linkGeneration
        let gen = linkGeneration
        sendBLEFrame(type: LanProtocol.cloudCredReq, payload: Data())
        log.info("Requested Cloud credential for unit \(unit)")

        cloudCredRetryTask?.cancel()
        cloudCredRetryTask = Task { [weak self] in
            try? await Task.sleep(for: .seconds(3))
            guard !Task.isCancelled, let self, self.linkGeneration == gen,
                  self.activeTransport == .bluetooth || self.activeTransport == .wifi,
                  self.activeTransport == .wifi || self.trust == .trusted || self.trust == .viewer,
                  let unit = self.current?.unit, !unit.isEmpty,
                  self.lanCredentials.loadCloudToken(unit: unit) == nil else { return }
            self.sendBLEFrame(type: LanProtocol.cloudCredReq, payload: Data())
            log.info("Retried Cloud credential request for unit \(unit)")
        }
    }

    func handleLanCred(_ payload: Data) {
        guard let reply = LanCredReply(payload: payload),
              let m = current, !m.isDemo, !m.unit.isEmpty else { return }
        if let host = reply.host {
            m.lastLanHost = host
            m.lastLanPort = reply.effectivePort
            directory.touch()
        }
        if let cred = reply.credential {
            lanCredentials.save(cred, unit: m.unit)
            lanCredRetryTask?.cancel()
            lanCredRetryTask = nil
            log.info("Stored LAN credential for unit \(m.unit) (wifiUp=\(reply.wifiUp), host=\(reply.host ?? "none"))")
            maybeRequestCloudCredential()
            let unit = m.unit
            Task { await self.pushManager?.syncIfNeeded(unit: unit) }
        }
    }

    func handleCloudCred(_ payload: Data) {
        guard let reply = CloudCredReply(payload: payload),
              let m = current, !m.isDemo, !m.unit.isEmpty else { return }
        if let token = reply.cloudToken {
            lanCredentials.saveCloudToken(token, unit: m.unit)
            cloudCredRetryTask?.cancel()
            cloudCredRetryTask = nil
            log.info("Stored Cloud token for unit \(m.unit) (online=\(reply.cloudOnline), wifiUp=\(reply.wifiUp))")
            let unit = m.unit
            Task {
                await self.pushManager?.syncTimezoneIfNeeded(unit: unit)
                await self.pushManager?.syncIfNeeded(unit: unit)
            }
        }
    }

    func handleLanHint(_ payload: Data) {
        guard let hint = LanHint(payload: payload),
              let m = current, !m.isDemo else { return }
        if let host = hint.host {
            let port = hint.effectivePort
            if m.lastLanHost != host || m.lastLanPort != port {
                m.lastLanHost = host
                m.lastLanPort = port
                directory.touch()
            }
        } else if !hint.wifiUp, m.lastLanHost != nil {
            m.lastLanHost = nil
            directory.touch()
        }
    }

    func startRemoteGraceTimer() {
        guard remoteGraceTask == nil else { return }
        remoteGraceTask = Task { [weak self] in
            try? await Task.sleep(for: .seconds(5))
            guard !Task.isCancelled, let self else { return }
            self.remoteGraceTask = nil
            if LanTransportDecision.stateAfterRemoteGraceExpired(
                radioDown: self.radioDown,
                connected: self.connectionState == .connected
            ) == .bluetoothOff {
                self.connectionState = .bluetoothOff
            }
        }
    }

    func cancelRemoteGraceTimer() {
        remoteGraceTask?.cancel()
        remoteGraceTask = nil
    }

    func beginReconnectingGrace() {
        reconnectingGraceTask?.cancel()
        reconnectingGrace = true
        reconnectingGraceTask = Task { [weak self] in
            try? await Task.sleep(for: .milliseconds(3500))
            guard !Task.isCancelled, let self else { return }
            self.reconnectingGraceTask = nil
            self.reconnectingGrace = false
        }
    }

    func endReconnectingGrace() {
        reconnectingGraceTask?.cancel()
        reconnectingGraceTask = nil
        reconnectingGrace = false
    }

    // ── Cloud Relay session ──────────────────────────────────────────────

    func startCloudSearch(for machine: KnownMachine, credential: LanCredential, cloudToken: Data) {
        guard !inBackground else { return }
        let unit = machine.unit.uppercased()
        if let existing = cloudSession, existing.unit == unit {
            return
        }
        cloudRetryTask?.cancel()
        cloudRetryTask = nil
        cancelCloudSession()

        let session = CloudSession(
            origin: FirmwareCatalog.origin,
            unit: unit,
            credential: credential,
            cloudToken: cloudToken,
            tzMin: CloudPushManager.currentTzMin
        )
        cloudSession = session
        session.onOpen = { [weak self, weak session] in
            guard let self, let session else { return }
            self.cloudSessionOpened(session)
        }
        session.onFrame = { [weak self, weak session] frame in
            guard let self, let session, self.cloudSession === session, self.activeTransport == .cloud else { return }
            self.handleIncomingFrames(frame)
        }
        session.onReadyToSend = { [weak self, weak session] in
            guard let self, let session, self.cloudSession === session, self.activeTransport == .cloud else { return }
            self.pumpImageFrames()
        }
        session.onClose = { [weak self, weak session] reason in
            guard let self, let session else { return }
            self.cloudSessionClosed(session, reason: reason)
        }
        session.start()
        log.info("Opening Cloud Relay session to unit \(unit)")
    }

    private func cloudSessionOpened(_ session: CloudSession) {
        guard cloudSession === session else { return }
        if connectionState == .connected && (activeTransport == .bluetooth || activeTransport == .wifi) {
            cancelCloudSession()
            return
        }
        guard let m = current, !m.isDemo, m.supported,
              m.unit.uppercased() == session.unit else {
            cancelCloudSession()
            return
        }
        log.info("Cloud Relay session open for unit \(session.unit)")
        cancelScanTimeout()
        cancelReconnect()
        cancelRemoteGraceTimer()
        cloudRetryTask?.cancel()
        cloudRetryTask = nil
        if !browsing { centralManager?.stopScan() }
        if let peripheral = connectedPeripheral {
            connectedPeripheral = nil
            rxCharacteristic = nil
            nusReady = false
            centralManager?.cancelPeripheralConnection(peripheral)
        }
        stopLan()
        unverified = false
        activeTransport = .cloud
        linkReady()
    }

    private func cloudSessionClosed(_ session: CloudSession, reason: CloudCloseReason) {
        guard cloudSession === session else { return }
        let wasActive = activeTransport == .cloud
        let unit = session.unit
        cloudSession = nil

        switch reason {
        case .relayAuthRejected:
            log.info("Cloud Relay rejected token for unit \(unit); deleting stale cloud token")
            lanCredentials.deleteCloudToken(unit: unit)
        case .hsmlAuthRejected:
            log.info("Cloud HSML auth rejected for unit \(unit); deleting stale LAN credential")
            lanCredentials.delete(unit: unit)
        case .machineOffline:
            log.info("Cloud Relay reports unit \(unit) is offline")
        default:
            log.info("Cloud Relay session closed for unit \(unit): \(String(describing: reason))")
        }

        if wasActive {
            linkGeneration += 1
            cloudCredRetryTask?.cancel()
            cloudCredRetryTask = nil
            activeTransport = .none
            resetPerLinkState()
            let remoteEligible = hasRemoteTransport(for: current)
            connectionState = (radioDown && !remoteEligible) ? .bluetoothOff : .searching
            scheduleReconnect()
            return
        }

        guard !inBackground, radioAllowed, connectionState != .connected,
              let m = current, m.unit.uppercased() == unit,
              lanCredentials.load(unit: unit) != nil,
              lanCredentials.loadCloudToken(unit: unit) != nil else { return }

        let delaySeconds = reason == .machineOffline ? 8 : 5
        cloudRetryTask?.cancel()
        cloudRetryTask = Task { [weak self] in
            try? await Task.sleep(for: .seconds(delaySeconds))
            guard !Task.isCancelled, let self, !self.inBackground, self.radioAllowed,
                  self.connectionState != .connected, self.cloudSession == nil,
                  let m = self.current, m.unit.uppercased() == unit,
                  let lanCred = self.lanCredentials.load(unit: unit),
                  let cloudToken = self.lanCredentials.loadCloudToken(unit: unit) else { return }
            self.cloudRetryTask = nil
            self.startCloudSearch(for: m, credential: lanCred, cloudToken: cloudToken)
        }
    }

    func cancelCloudSession() {
        let session = cloudSession
        cloudSession = nil
        session?.cancel()
    }

    func stopCloud() {
        cloudRetryTask?.cancel()
        cloudRetryTask = nil
        cancelCloudSession()
    }

    // ── Opt-in Direct Local Wi-Fi LAN session ────────────────────────────

    func startLanSearch(for machine: KnownMachine, credential: LanCredential) {
        guard !inBackground, lanCredentials.localWifiEnabled else { return }
        lanDiscovery.start()
        let unit = machine.unit.uppercased()
        if let existing = lanSession, existing.unit == unit {
            if lanSessionEndpointKind == .cachedHost, !existing.isOpen,
               let bonjourEndpoint = lanDiscovery.endpoint(for: unit) {
                openLanSession(endpoint: bonjourEndpoint, kind: .bonjour, unit: unit, credential: credential)
            }
            return
        }
        if let bonjourEndpoint = lanDiscovery.endpoint(for: unit) {
            openLanSession(endpoint: bonjourEndpoint, kind: .bonjour, unit: unit, credential: credential)
        } else if let host = machine.lastLanHost, !host.isEmpty {
            openLanSession(host: host, port: machine.lastLanPort ?? LanProtocol.tcpPort,
                           unit: unit, credential: credential)
        }
    }

    func handleLanDiscovery(_ endpoints: [String: NWEndpoint]) {
        guard lanCredentials.localWifiEnabled else { return }
        let now = Date()
        for unit in endpoints.keys {
            if let known = directory.machine(unit: unit) {
                known.lastSeen = now
            }
        }
        guard !inBackground, radioAllowed,
              let m = current, !m.isDemo, m.supported, !m.unit.isEmpty,
              connectionState != .connected,
              let endpoint = endpoints[m.unit.uppercased()],
              let cred = lanCredentials.load(unit: m.unit) else { return }

        if let existing = lanSession, existing.unit == m.unit.uppercased() {
            if lanSessionEndpointKind == .cachedHost && !existing.isOpen {
                openLanSession(endpoint: endpoint, kind: .bonjour, unit: m.unit, credential: cred)
            }
            return
        }
        openLanSession(endpoint: endpoint, kind: .bonjour, unit: m.unit, credential: cred)
    }

    private func openLanSession(host: String, port: UInt16, unit: String, credential: LanCredential) {
        guard lanCredentials.localWifiEnabled else { return }
        guard let session = LanSession(host: host, port: port, unit: unit, credential: credential) else { return }
        attachAndStartLanSession(session, kind: .cachedHost)
    }

    private func openLanSession(endpoint: NWEndpoint, kind: LanEndpointKind, unit: String, credential: LanCredential) {
        guard lanCredentials.localWifiEnabled else { return }
        let session = LanSession(endpoint: endpoint, unit: unit, credential: credential)
        attachAndStartLanSession(session, kind: kind)
    }

    private func attachAndStartLanSession(_ session: LanSession, kind: LanEndpointKind) {
        lanRetryTask?.cancel()
        lanRetryTask = nil
        cancelLanSession()
        lanSession = session
        lanSessionEndpointKind = kind
        session.onOpen = { [weak self, weak session] in
            guard let self, let session else { return }
            self.lanSessionOpened(session)
        }
        session.onFrame = { [weak self, weak session] frame in
            guard let self, let session, self.lanSession === session, self.activeTransport == .wifi else { return }
            self.handleIncomingFrames(frame)
        }
        session.onReadyToSend = { [weak self, weak session] in
            guard let self, let session, self.lanSession === session, self.activeTransport == .wifi else { return }
            self.pumpImageFrames()
        }
        session.onClose = { [weak self, weak session] reason in
            guard let self, let session else { return }
            self.lanSessionClosed(session, reason: reason)
        }
        session.start()
        log.info("Opening LAN session to unit \(session.unit)")
    }

    private func lanSessionOpened(_ session: LanSession) {
        guard lanSession === session else { return }
        if connectionState == .connected && (activeTransport == .bluetooth || activeTransport == .cloud) {
            cancelLanSession()
            lanDiscovery.stop()
            return
        }
        guard lanCredentials.localWifiEnabled,
              let m = current, !m.isDemo, m.supported,
              m.unit.uppercased() == session.unit else {
            cancelLanSession()
            return
        }
        log.info("LAN session open for unit \(session.unit)")
        cancelScanTimeout()
        cancelReconnect()
        cancelRemoteGraceTimer()
        lanRetryTask?.cancel()
        lanRetryTask = nil
        stopCloud()
        if !browsing { centralManager?.stopScan() }
        if let peripheral = connectedPeripheral {
            connectedPeripheral = nil
            rxCharacteristic = nil
            nusReady = false
            centralManager?.cancelPeripheralConnection(peripheral)
        }
        lanDiscovery.stop()
        unverified = false
        activeTransport = .wifi
        linkReady()
    }

    private func lanSessionClosed(_ session: LanSession, reason: LanCloseReason) {
        guard lanSession === session else { return }
        let wasActive = activeTransport == .wifi
        let failedKind = lanSessionEndpointKind
        let unit = session.unit
        lanSession = nil
        lanSessionEndpointKind = .none

        if reason == .authRejected {
            log.info("LAN auth rejected for unit \(unit); deleting stale credential")
            lanCredentials.delete(unit: unit)
        } else {
            log.info("LAN session closed for unit \(unit): \(String(describing: reason))")
        }

        if wasActive {
            linkGeneration += 1
            cloudCredRetryTask?.cancel()
            cloudCredRetryTask = nil
            activeTransport = .none
            resetPerLinkState()
            let remoteEligible = hasRemoteTransport(for: current)
            connectionState = (radioDown && !remoteEligible) ? .bluetoothOff : .searching
            if remoteEligible && !inBackground {
                beginReconnectingGrace()
                point()
            } else {
                scheduleReconnect()
            }
            return
        }

        guard !inBackground, radioAllowed, lanCredentials.localWifiEnabled,
              connectionState != .connected,
              let m = current, m.unit.uppercased() == unit,
              let cred = lanCredentials.load(unit: unit) else { return }

        if failedKind == .cachedHost, let bonjour = lanDiscovery.endpoint(for: unit) {
            openLanSession(endpoint: bonjour, kind: .bonjour, unit: unit, credential: cred)
            return
        }

        lanRetryTask?.cancel()
        lanRetryTask = Task { [weak self] in
            try? await Task.sleep(for: .seconds(4))
            guard !Task.isCancelled, let self, !self.inBackground, self.radioAllowed,
                  self.lanCredentials.localWifiEnabled,
                  self.connectionState != .connected, self.lanSession == nil,
                  let m = self.current, m.unit.uppercased() == unit,
                  let cred = self.lanCredentials.load(unit: unit) else { return }
            self.lanRetryTask = nil
            if let bonjour = self.lanDiscovery.endpoint(for: unit) {
                self.openLanSession(endpoint: bonjour, kind: .bonjour, unit: unit, credential: cred)
            } else if let host = m.lastLanHost, !host.isEmpty {
                self.openLanSession(host: host, port: m.lastLanPort ?? LanProtocol.tcpPort,
                                    unit: unit, credential: cred)
            }
        }
    }

    func cancelLanSession() {
        let session = lanSession
        lanSession = nil
        lanSessionEndpointKind = .none
        session?.cancel()
    }

    func stopLan() {
        lanRetryTask?.cancel()
        lanRetryTask = nil
        cancelLanSession()
        lanDiscovery.stop()
    }
}
