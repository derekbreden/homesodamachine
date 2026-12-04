import Foundation
import CoreBluetooth
import Network
import UIKit
import SwiftUI
import os

private let log = Logger(subsystem: "com.derekbreden.SodaMachine", category: "BLE")

enum ConnectionState: Equatable {
    case bluetoothOff
    case searching
    case searchingLong  // been searching a while, show hints
    case connecting
    case connected
}

enum LinkTransport: Equatable {
    case none
    case bluetooth
    case wifi
    case cloud
}

// ────────────────────────────────────────────────────────────
// BLEManager — @Observable so SwiftUI only re-renders views
// that read the specific property that changed.
// ────────────────────────────────────────────────────────────

@Observable
class BLEManager {
    /// Nordic UART Service UUIDs (must match S3 firmware).
    static let nusServiceUUID = CBUUID(string: "6E400001-B5A3-F393-E0A9-E50E24DCCA9E")
    static let nusRxUUID = CBUUID(string: "6E400002-B5A3-F393-E0A9-E50E24DCCA9E")
    static let nusTxUUID = CBUUID(string: "6E400003-B5A3-F393-E0A9-E50E24DCCA9E")

    static let bleOtaBegin: UInt8 = 0x10
    static let bleOtaNeed: UInt8 = 0x11
    static let bleOtaData: UInt8 = 0x12
    static let bleOtaEnd: UInt8 = 0x13
    static let bleIdentity: UInt8 = 0x14
    static let bleVersions: UInt8 = 0x15

    /// How long to keep asking after an OTA run reboots the machine.
    static let otaSettleGiveUp: TimeInterval = 120
    /// Minimum elapsed time before a version reply counts as post-reboot.
    static let otaSettleFloor: TimeInterval = 15

    enum LanEndpointKind { case none, cachedHost, bonjour }

    var connectionState: ConnectionState = .bluetoothOff { didSet { updateHandbackProbe() } }
    var activeTransport: LinkTransport = .none { didSet { updateTransferKeepAwake(); updateHandbackProbe() } }
    /// Short grace window after a local transport drops while a remote
    /// transport is available, preventing an "Offline" flash during handoff.
    var reconnectingGrace = false

    // ── The machine this phone is pointed at ──────────────────────────────
    let directory: MachineDirectory
    let lanCredentials = LanCredentialStore()
    @ObservationIgnored weak var pushManager: CloudPushManager?
    var current: KnownMachine? { directory.current }

    /// Up, to the machine this phone is pointed at. The demo counts: it is
    /// always in range.
    var linked: Bool { connectionState == .connected }

    /// True when connected directly over Bluetooth (or in demo mode), enabling
    /// physical proximity-gated actions like wet cycles, trust revocation, and reset.
    var isNearMachine: Bool { demoMode || (linked && activeTransport == .bluetooth) }

    /// True when connected remotely over Cloud Relay or Local Wi-Fi.
    var isRemoteTransport: Bool { !demoMode && linked && (activeTransport == .cloud || activeTransport == .wifi) }

    /// True when the active transport has a live bidirectional channel open.
    var hasActiveLink: Bool {
        switch activeTransport {
        case .bluetooth: return connectedPeripheral != nil && rxCharacteristic != nil
        case .wifi:      return lanSession?.isOpen == true
        case .cloud:     return cloudSession?.isOpen == true
        case .none:      return false
        }
    }

    // ── The bridge to the main board (MachineBridge.swift) ───────────────
    var bridgeVersion: Int?
    var bridgeMissing = false
    var statusReceivedOnLink = false
    var temperatureUnitSupportedOnLink: Bool?
    var flavorNameSupportedOnLink: Bool?
    var autoUpdateSupportedOnLink: Bool?
    var protectionSupportedOnLink: Bool?
    @ObservationIgnored var temperatureUnitQuery: UUID?
    @ObservationIgnored var temperatureUnitLastQuery: TimeInterval?
    @ObservationIgnored var bridgeNextID: UInt8 = 0
    @ObservationIgnored var bridgeWaiting: [UInt8: CheckedContinuation<Result<BridgeAnswer, BridgeError>, Never>] = [:]
    @ObservationIgnored var bridgeTimeouts: [UInt8: Task<Void, Never>] = [:]
    @ObservationIgnored var bridgeMissingTask: Task<Void, Never>?
    @ObservationIgnored var demoRunTask: Task<Void, Never>?
    @ObservationIgnored var demoCoolingStart: Date?

    // ── Trusted phones management (BLEManager+TrustedPhones.swift) ───────
    var trustedPhones: [TrustedPhoneEntry] = []
    var trustedPhonesLoading = false
    var trustedPhonesError: String? = nil
    @ObservationIgnored var phoneNameSentGen = -1
    @ObservationIgnored var trustListBuffer: [TrustedPhoneEntry] = []
    @ObservationIgnored var trustListTimeoutTask: Task<Void, Never>?
    @ObservationIgnored var trustRevokeWaiter: CheckedContinuation<TrustRevokeReply?, Never>?
    @ObservationIgnored var trustRevokeTimeoutTask: Task<Void, Never>?

    // ── Trust (MachineTrust.swift) ───────────────────────────────────────
    var trust: TrustStanding?
    var trustAsk: TrustAsk?
    var trustGrantedAt: Date?
    @ObservationIgnored var trustWaiters: [CheckedContinuation<TrustOutcome, Never>] = []
    @ObservationIgnored var trustPulse: Task<Void, Never>?
    @ObservationIgnored var trustGrantedClearTask: Task<Void, Never>?
    @ObservationIgnored var trustContext: String?
    @ObservationIgnored var trustForeground = true
    @ObservationIgnored var trustAskSeq = 0
    @ObservationIgnored var trustAskOnLink = false

    var demoMode: Bool { current?.isDemo ?? false }

    // ── The user's own pictures (ImageUpload.swift) ──────────────────────
    var imageSlots: ImageSlots {
        get { current?.imageSlots ?? ImageSlots() }
        set { current?.imageSlots = newValue; directory.touch() }
    }
    var flavorArt: FlavorArt {
        get { current?.flavorArt ?? FlavorArt() }
        set { current?.flavorArt = newValue; directory.touch() }
    }
    var imageQueue: [QueuedImage] = []
    var failedUploads: [UUID: (machine: String, image: QueuedImage)] = [:]
    var faces: [UInt32: UIImage] {
        get { current?.faces ?? [:] }
        set { current?.faces = newValue }
    }
    @ObservationIgnored var facePixels = Data()
    @ObservationIgnored var faceHave = Set<Int>()
    @ObservationIgnored var faceReceived = 0
    @ObservationIgnored var facePixelStride = 0
    @ObservationIgnored var faceSlot = -1
    @ObservationIgnored var faceCrc: UInt32 = 0
    @ObservationIgnored var faceAskedAt = Date.distantPast
    @ObservationIgnored var faceResumes = 0
    @ObservationIgnored var faceTotal = 0
    @ObservationIgnored var facePumpTask: Task<Void, Never>?
    @ObservationIgnored var imageAdvanceTask: Task<Void, Never>?
    @ObservationIgnored var faceSaidAt = Date.distantPast
    @ObservationIgnored var faceSweptAt = Date.distantPast
    @ObservationIgnored var saidStanding = ""
    @ObservationIgnored var pendingCrc: [Int: UInt32] = [:]
    var activeUpload: QueuedImage?
    @ObservationIgnored var uploadWaiters: [UUID: CheckedContinuation<UploadEnd, Never>] = [:]
    @ObservationIgnored var uploadEnds: [UUID: UploadEnd] = [:]
    @ObservationIgnored var imageBegun: UUID?
    @ObservationIgnored var artChain: Task<SettingReply, Never>?
    @ObservationIgnored var artHistory: [String: ArtLineage] = [:]
    @ObservationIgnored var artAssigning: [Int: Int] = [:]
    @ObservationIgnored var artHeardAt: Date?
    var imageUploadState: ImageUploadState = .idle { didSet { updateTransferKeepAwake() } }
    @ObservationIgnored var imageBundle = Data()
    @ObservationIgnored var imageSlotSending = 0
    @ObservationIgnored var imageSentOffset = 0
    @ObservationIgnored var imageStartedAt = Date()
    @ObservationIgnored var uploadHeardAt = Date.distantPast
    @ObservationIgnored var uploadAsks = 0

    // ── Which machines are in range ──────────────────────────────────────
    var discovered: [DiscoveredMachine] = []
    var browsing = false
    var radioOff = false
    @ObservationIgnored var lastRssiPush: [String: Date] = [:]
    @ObservationIgnored var linkGeneration = 0
    @ObservationIgnored var namePushed = false

    // ── Firmware updates (BLEManager+FirmwareOTA.swift) ──────────────────
    var otaProgress: OTAProgress? = nil { didSet { updateTransferKeepAwake() } }
    var radioBoardVersion: String {
        get { current?.radioBoardVersion ?? "" }
        set { current?.radioBoardVersion = newValue; directory.touch() }
    }
    var machineVersions: MachineVersions {
        get { current?.versions ?? MachineVersions() }
        set { current?.versions = newValue; directory.touch() }
    }
    @ObservationIgnored var otaImage: FirmwareImage? = nil
    @ObservationIgnored var otaData: Data = Data()
    var otaQueue: [FirmwareImage] = [] { didSet { updateTransferKeepAwake() } }
    var otaQueueDone: Int = 0
    var otaSettlingSince: Date? = nil { didSet { updateTransferKeepAwake() } }
    @ObservationIgnored var otaModel: MachineModel = .unknown
    @ObservationIgnored var otaRun: [FirmwareImage] = []
    @ObservationIgnored var otaFetch: ((FirmwareImage) async throws -> Data)? = nil
    @ObservationIgnored var otaNextImageTask: Task<Void, Never>?
    @ObservationIgnored var otaSettleTask: Task<Void, Never>?

    var directOtaStatus: DirectOtaStatus? = nil

    var canDirectOta: Bool {
        guard !demoMode, linked, let status = directOtaStatus else { return false }
        return status.canDirectOta
    }

    var directOtaActive: Bool {
        directOtaStatus?.isActive == true
    }

    var isAppliance: Bool { current?.model == .appliance }

    // ── Internal state (not observed by SwiftUI) ─────────────────────────
    @ObservationIgnored var nusReady = false
    @ObservationIgnored var rxCharacteristic: CBCharacteristic?
    @ObservationIgnored var cbAdapter: CBDelegateAdapter!
    @ObservationIgnored var centralManager: CBCentralManager!
    @ObservationIgnored var connectedPeripheral: CBPeripheral?
    @ObservationIgnored var scanTimeoutTask: Task<Void, Never>?
    @ObservationIgnored var unverified = false
    @ObservationIgnored var identityAskTask: Task<Void, Never>?
    @ObservationIgnored var connectingWatchTask: Task<Void, Never>?
    @ObservationIgnored var reconnectTask: Task<Void, Never>?

    @ObservationIgnored let lanDiscovery = LanDiscovery()
    @ObservationIgnored var lanSession: LanSession?
    @ObservationIgnored var cloudSession: CloudSession?
    @ObservationIgnored var lanSessionEndpointKind: LanEndpointKind = .none
    @ObservationIgnored var lanCredRequestedGen = -1
    @ObservationIgnored var cloudCredRequestedGen = -1
    @ObservationIgnored var lanCredRetryTask: Task<Void, Never>?
    @ObservationIgnored var cloudCredRetryTask: Task<Void, Never>?
    @ObservationIgnored var lanRetryTask: Task<Void, Never>?
    @ObservationIgnored var cloudRetryTask: Task<Void, Never>?
    @ObservationIgnored var remoteGraceTask: Task<Void, Never>?
    @ObservationIgnored var reconnectingGraceTask: Task<Void, Never>?
    @ObservationIgnored let transferKeeper = BackgroundTransferKeeper()

    // Background Cloud -> Bluetooth handback probe & staging connection
    @ObservationIgnored var handbackProbeTask: Task<Void, Never>?
    @ObservationIgnored var handbackScanning = false
    @ObservationIgnored var handbackPeripheral: CBPeripheral?
    @ObservationIgnored var handbackRxCharacteristic: CBCharacteristic?
    @ObservationIgnored var handbackNusReady = false
    @ObservationIgnored var handbackConnectTimeoutTask: Task<Void, Never>?
    @ObservationIgnored var handbackMachineID: String?
    @ObservationIgnored var handbackBufferedFrames: [Data] = []

    /// The radio may come up once AccessorySetupKit has reported the authorized list.
    @ObservationIgnored var radioAllowed = false

    init(directory: MachineDirectory) {
        self.directory = directory
        BackgroundTransferKeeper.register()
        cbAdapter = CBDelegateAdapter(self)
        lanDiscovery.onChange = { [weak self] endpoints in
            self?.handleLanDiscovery(endpoints)
        }
    }

    // MARK: - Lifecycle

    func activateBluetooth() {
        guard connectionState != .connected, connectionState != .connecting else { return }
        point()
    }

    func handleReturnToForeground() {
        guard !demoMode, radioAllowed, current != nil else { return }

        if connectionState == .searching || connectionState == .searchingLong || connectionState == .bluetoothOff {
            point()
        } else if connectionState == .connected && activeTransport == .cloud {
            updateHandbackProbe()
        }
    }

    func handleEnterBackground() {
        setTrustContext(trustContext, foreground: false)
        stopHandbackProbe(cancelConnect: true)
        endReconnectingGrace()
        guard !demoMode, current != nil, !transferInFlight else { return }
        guard centralManager != nil || lanSession != nil || cloudSession != nil || lanDiscovery.isRunning else { return }
        dropLink()
    }

    /// Keeps the phone awake and holds a continued background task while a
    /// phone-relayed OTA or custom image transfer crosses Wi-Fi/Cloud.
    func updateTransferKeepAwake() {
        updateHandbackProbe()
        let keepAwake = (activeTransport == .wifi || activeTransport == .cloud) && transferInFlight
        if keepAwake {
            let info = currentTransferStatus()
            if !transferKeeper.isActive {
                transferKeeper.begin(title: info.title, subtitle: info.subtitle)
            }
            transferKeeper.updateProgress(title: info.title, subtitle: info.subtitle, fraction: info.fraction)
        } else if transferKeeper.isActive {
            let succeeded: Bool
            if let p = otaProgress, p.failure != nil {
                succeeded = false
            } else if case .failed = imageUploadState {
                succeeded = false
            } else {
                succeeded = true
            }
            transferKeeper.end(success: succeeded)
        }
    }

    /// Reports live transfer progress to the active `BackgroundTransferKeeper`.
    func updateTransferProgress(title: String, subtitle: String, fraction: Double) {
        guard transferKeeper.isActive else { return }
        transferKeeper.updateProgress(title: title, subtitle: subtitle, fraction: fraction)
    }

    private func currentTransferStatus() -> (title: String, subtitle: String, fraction: Double) {
        let machineName = current?.displayName ?? "Soda Machine"
        if let p = otaProgress, !p.finished, p.failure == nil {
            let pct = Int((p.fraction * 100).rounded())
            let subtitle = p.sent > 0 ? "Installing \(p.what) (\(pct)%)" : "Preparing \(p.what)…"
            return ("Updating \(machineName)", subtitle, p.fraction)
        }
        if otaSettlingSince != nil {
            return ("Updating \(machineName)", "Restarting machine…", 0.95)
        }
        if !otaQueue.isEmpty {
            return ("Updating \(machineName)", "Preparing next update…", 0)
        }
        switch imageUploadState {
        case .preparing:
            return ("Uploading Display Image", "Preparing image…", 0)
        case .sending(let sent, let total):
            let fraction = total > 0 ? Double(sent) / Double(total) : 0
            let pct = Int((fraction * 100).rounded())
            return ("Uploading Display Image", "Sending to \(machineName) (\(pct)%)", fraction)
        default:
            return ("Soda Machine Transfer", "Transferring…", 0)
        }
    }

    var updateRunning: Bool {
        if let p = otaProgress, !p.finished, p.failure == nil { return true }
        return !otaQueue.isEmpty || otaSettlingSince != nil
    }

    var transferInFlight: Bool {
        if let p = otaProgress, !p.finished, p.failure == nil { return true }
        if !otaQueue.isEmpty || otaSettlingSince != nil { return true }
        switch imageUploadState {
        case .preparing, .sending: return true
        default: return false
        }
    }

    var inBackground: Bool { UIApplication.shared.applicationState == .background }

    var radioDown: Bool {
        switch centralManager?.state {
        case .poweredOff, .unauthorized, .unsupported: return true
        default: return false
        }
    }

    // MARK: - Public API

    /// Send a text command to the S3 via the active link (`[type:1][len:2 LE][payload]`).
    func send(_ text: String) {
        guard let payload = text.data(using: .utf8) else { return }
        sendBLEFrame(type: 0x01, payload: payload)
        log.debug("TX: \(text)")
    }

    /// Send a framed message over the active link: `[type:1][len:2 LE][payload...]`.
    func sendBLEFrame(type: UInt8, payload: Data, withResponse: Bool = true) {
        var frame = Data([type, UInt8(payload.count & 0xFF), UInt8((payload.count >> 8) & 0xFF)])
        frame.append(payload)
        switch activeTransport {
        case .wifi:
            lanSession?.sendFrame(frame)
        case .cloud:
            cloudSession?.sendFrame(frame)
        case .bluetooth, .none:
            if let rx = rxCharacteristic, let p = connectedPeripheral {
                p.writeValue(frame, for: rx, type: withResponse ? .withResponse : .withoutResponse)
            }
        }
    }

    // MARK: - Machine selection & radio ownership

    func select(_ machine: KnownMachine) {
        guard current?.id != machine.id else { return }
        directOtaStatus = nil
        dropLink()
        clearTrustContext()
        directory.select(machine)
        point()
    }

    @discardableResult
    func add(peripheralID: String) -> KnownMachine {
        directOtaStatus = nil
        dropLink()
        clearTrustContext()
        let m = directory.add(peripheralID: peripheralID)
        directory.select(m)
        point()
        return m
    }

    func addDemo() {
        directOtaStatus = nil
        dropLink()
        clearTrustContext()
        directory.select(directory.addDemo())
        point()
    }

    func forget(_ machine: KnownMachine) {
        let wasCurrent = current?.id == machine.id
        let unit = machine.unit
        if wasCurrent {
            directOtaStatus = nil
            dropLink()
            clearTrustContext()
        }
        directory.forget(machine)
        if !unit.isEmpty, directory.machine(unit: unit) == nil {
            let cloudToken = lanCredentials.loadCloudToken(unit: unit)
            let lanCred = lanCredentials.load(unit: unit)
            if let cloudToken, let keyId = lanCred?.keyId {
                pushManager?.unregisterPush(unit: unit, cloudToken: cloudToken, keyId: keyId)
            }
            lanCredentials.deleteAll(unit: unit)
        }
        if wasCurrent { point() }
    }

    // MARK: - Transport racing & session lifecycle

    func point() {
        guard let m = current else {
            centralManager?.stopScan()
            cancelScanTimeout()
            stopLan()
            stopCloud()
            connectionState = radioDown ? .bluetoothOff : .searching
            return
        }
        if m.isDemo {
            centralManager?.stopScan()
            cancelScanTimeout()
            cancelReconnect()
            stopLan()
            stopCloud()
            seedDemo(m)
            connectionState = .connected
            return
        }
        guard m.supported else {
            centralManager?.stopScan()
            cancelScanTimeout()
            cancelReconnect()
            stopLan()
            stopCloud()
            connectionState = radioDown ? .bluetoothOff : .searching
            return
        }
        if connectionState == .connected && hasActiveLink { return }

        ensureRadio()
        let lanCred = m.unit.isEmpty ? nil : lanCredentials.load(unit: m.unit)
        let cloudToken = m.unit.isEmpty ? nil : lanCredentials.loadCloudToken(unit: m.unit)
        let localWifi = lanCredentials.localWifiEnabled
        let lanEligible = LanTransportDecision.shouldUseLan(
            isDemo: m.isDemo, supported: m.supported, unit: m.unit,
            hasCredential: lanCred != nil, localWifiEnabled: localWifi
        )
        let cloudEligible = LanTransportDecision.shouldUseCloud(
            isDemo: m.isDemo, supported: m.supported, unit: m.unit,
            hasLanCredential: lanCred != nil, hasCloudCredential: cloudToken != nil
        )
        let remoteEligible = lanEligible || cloudEligible
        let idleDisplay = LanTransportDecision.initialStateWhenPointing(
            radioDown: radioDown, remoteEligible: remoteEligible
        )
        if connectionState != .connecting {
            connectionState = idleDisplay == .bluetoothOff ? .bluetoothOff : .searching
        }
        if radioDown && remoteEligible {
            startRemoteGraceTimer()
        } else {
            cancelRemoteGraceTimer()
        }
        startScan()
        if radioAllowed, cloudEligible, let lanCred, let cloudToken {
            startCloudSearch(for: m, credential: lanCred, cloudToken: cloudToken)
        } else {
            stopCloud()
        }
        if radioAllowed, lanEligible, let lanCred {
            startLanSearch(for: m, credential: lanCred)
        } else {
            stopLan()
        }
    }

    func dropLink() {
        linkGeneration += 1
        unverified = false
        identityAskTask?.cancel()
        identityAskTask = nil
        connectingWatchTask?.cancel()
        connectingWatchTask = nil
        stopHandbackProbe(cancelConnect: true)
        endReconnectingGrace()
        centralManager?.stopScan()
        cancelScanTimeout()
        cancelReconnect()
        cancelRemoteGraceTimer()
        lanCredRetryTask?.cancel()
        lanCredRetryTask = nil
        cloudCredRetryTask?.cancel()
        cloudCredRetryTask = nil
        stopLan()
        stopCloud()
        stopFacePump()
        let peripheral = connectedPeripheral
        connectedPeripheral = nil
        rxCharacteristic = nil
        nusReady = false
        if let peripheral { centralManager?.cancelPeripheralConnection(peripheral) }
        activeTransport = .none
        if connectionState != .bluetoothOff { connectionState = .searching }
        namePushed = false
        abandonBridgeRequests()
        abandonTrust()
        abandonTrustManagement()
        interruptUploads()
        imageUploadState = .idle
        otaNextImageTask?.cancel()
        otaNextImageTask = nil
        otaQueue = []
        otaProgress = nil
        otaImage = nil
        otaData = Data()
        otaFetch = nil
        if !directOtaActive { directOtaStatus = nil }
        imageBundle = Data()
        pendingCrc = [:]
        faceSlot = -1
        facePixels = Data()
        faceHave.removeAll()
        faceReceived = 0
        updateTransferKeepAwake()
    }

    func resetPerLinkState() {
        faceSlot = -1
        facePixels = Data()
        faceHave.removeAll()
        faceReceived = 0
        stopFacePump()
        namePushed = false
        abandonBridgeRequests()
        abandonTrust()
        abandonTrustManagement()
        interruptUploads()
    }

    func linkReady() {
        endReconnectingGrace()
        connectingWatchTask?.cancel()
        connectingWatchTask = nil
        connectionState = .connected
        if let machine = current {
            machine.lastConnected = Date()
            send("IDENTITY")
            directory.save()
        }
        sendPhoneNameIfNeeded()
        maybeRequestLanCredential()
        guard current?.supported == true else { return }
        saidStanding = ""
        queryDirectOtaStatus()
        queryImageSlots()
        queryFlavorArt()
        startFacePump()
    }

    // MARK: - Identity & incoming frame dispatch

    func handleIdentity(_ payload: Data) {
        // [model:1][unit:3][name:21][version…NUL]
        guard payload.count > 25 else { return }
        let b = payload.startIndex
        let versionBytes = payload[(b + 25)...].prefix { $0 != 0 }
        let version = String(data: Data(versionBytes), encoding: .utf8) ?? ""
        let name = String(data: Data(payload[(b + 4)..<(b + 25)].prefix { $0 != 0 }),
                          encoding: .utf8) ?? ""
        let unit = payload[(b + 1)..<(b + 4)].map { String(format: "%02X", $0) }.joined()

        guard let m = current else { return }
        let reported = unit == "000000" ? "" : unit
        if !m.unit.isEmpty, !reported.isEmpty, reported != m.unit {
            log.info("Peripheral \(m.peripheralID ?? "?") is unit \(reported), not \(m.unit)")
            m.peripheralID = nil
            directory.save()
            dropLink()
            point()
            return
        }
        if unverified, reported.isEmpty { return }
        defer {
            if unverified {
                unverified = false
                bleLinkWon()
            }
            sendPhoneNameIfNeeded()
            maybeRequestLanCredential()
            if let unit = current?.unit, !unit.isEmpty, hasCloudCredential(for: current) {
                Task { await self.pushManager?.syncTimezoneIfNeeded(unit: unit) }
            }
        }
        let pending = m.pendingName
        let settled = pending == nil || pending == name || namePushed
        let said = directory.introduce(m, unit: unit == "000000" ? "" : unit,
                                       name: settled ? name : "")
        said.radioBoardVersion = version
        if settled { said.pendingName = nil }
        namePushed = false
        directory.save()
        noteIdentityAnswered()
    }

    /// Parses and dispatches one or more framed messages (`[type:1][len:2 LE][payload]`)
    /// delivered over BLE NUS, direct LAN, or Cloud Relay.
    func handleIncomingFrames(_ value: Data) {
        let gen = linkGeneration
        var frameBuffer = value

        while frameBuffer.count >= 3, gen == linkGeneration {
            let type = frameBuffer[frameBuffer.startIndex]
            let lenLo = frameBuffer[frameBuffer.startIndex + 1]
            let lenHi = frameBuffer[frameBuffer.startIndex + 2]
            let payloadLen = Int(lenLo) | (Int(lenHi) << 8)
            let frameLen = 3 + payloadLen

            guard frameBuffer.count >= frameLen else {
                log.error("dropped a frame claiming \(payloadLen) bytes with \(frameBuffer.count - 3) delivered")
                break
            }

            let payload = frameBuffer.subdata(in: (frameBuffer.startIndex + 3)..<(frameBuffer.startIndex + frameLen))
            frameBuffer = frameBuffer.subdata(in: (frameBuffer.startIndex + frameLen)..<frameBuffer.endIndex)

            switch type {
            case 0x01:
                if let text = String(data: payload, encoding: .utf8), text.hasPrefix("ERR:") {
                    log.error("Error response: \(text)")
                    if text == "ERR:IDENTITY:UNTRUSTED" { namePushed = false }
                }
            case Self.bleOtaNeed:
                handleOtaNeed(payload)
            case Self.bleOtaEnd:
                handleOtaEnd(payload)
            case Self.bleIdentity:
                handleIdentity(payload)
            case Self.bleVersions:
                handleVersions(payload)
            case ImageFrame.state:
                handleImageState(payload)
            case ImageFrame.ack:
                handleImageAck(payload)
            case ImageFrame.pix:
                handleImagePix(payload)
            case ImageFrame.artState:
                handleFlavorArt(payload)
            case BridgeFrame.answer:
                handleBridgeAnswer(payload)
            case BridgeFrame.version:
                handleBridgeVersion(payload)
            case TrustFrame.state:
                handleTrust(payload)
            case LanProtocol.lanCred:
                handleLanCred(payload)
            case LanProtocol.lanHint:
                handleLanHint(payload)
            case LanProtocol.cloudCred:
                handleCloudCred(payload)
            case LanProtocol.directOtaStatus:
                handleDirectOtaStatus(payload)
            case LanProtocol.trustListResp:
                handleTrustListResp(payload)
            case LanProtocol.trustRevokeResp:
                handleTrustRevokeResp(payload)
            case LanProtocol.ping:
                sendBLEFrame(type: LanProtocol.pong, payload: Data(payload.prefix(16)))
            case LanProtocol.pong:
                break
            default:
                break
            }
        }
    }
}
