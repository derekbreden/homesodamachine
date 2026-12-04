import CoreBluetooth
import Foundation
import os

private let log = Logger(subsystem: "com.derekbreden.SodaMachine", category: "BLE")
private let scanTimeoutSeconds = 10

/// CoreBluetooth radio lifecycle, scanning, peripheral connection, and NUS verification.
extension BLEManager {
    func ensureRadio() {
        guard centralManager == nil, radioAllowed else { return }
        centralManager = CBCentralManager(delegate: cbAdapter, queue: nil)
    }

    func holdRadio() {
        radioAllowed = false
        dropLink()
        centralManager = nil
    }

    func allowRadio() {
        guard !radioAllowed else { return }
        radioAllowed = true
        point()
    }

    func beginBrowsing() {
        browsing = true
        ensureRadio()
        startScan()
    }

    func endBrowsing() {
        browsing = false
        if connectionState == .connected || connectionState == .connecting || current == nil {
            centralManager?.stopScan()
        }
    }

    func dropBleOnRadioDown() {
        stopHandbackProbe(cancelConnect: true)
        let hadActiveBle = activeTransport == .bluetooth
        connectedPeripheral = nil
        rxCharacteristic = nil
        nusReady = false
        unverified = false
        identityAskTask?.cancel()
        identityAskTask = nil
        connectingWatchTask?.cancel()
        connectingWatchTask = nil
        lanCredRetryTask?.cancel()
        lanCredRetryTask = nil
        cloudCredRetryTask?.cancel()
        cloudCredRetryTask = nil
        guard hadActiveBle else { return }
        linkGeneration += 1
        activeTransport = .none
        resetPerLinkState()
    }

    func startScan() {
        guard let centralManager, centralManager.state == .poweredOn else { return }
        let idle = connectionState != .connected && connectionState != .connecting
        if idle { connectionState = .searching }
        discovered = []
        lastRssiPush = [:]
        centralManager.scanForPeripherals(withServices: [Self.nusServiceUUID], options: [
            CBCentralManagerScanOptionAllowDuplicatesKey: true
        ])
        log.info("Scanning for machines...")

        guard idle else { return }
        reachKnown()
        cancelScanTimeout()
        scanTimeoutTask = Task { [weak self] in
            try? await Task.sleep(for: .seconds(scanTimeoutSeconds))
            guard !Task.isCancelled, let self, self.connectionState == .searching else { return }
            self.scanTimeoutTask = nil
            self.connectionState = .searchingLong
            log.info("Still scanning, showing hints")
        }
    }

    func cancelScanTimeout() {
        scanTimeoutTask?.cancel()
        scanTimeoutTask = nil
    }

    func noteSighting(_ seen: DiscoveredMachine) {
        guard var known = directory.machine(matching: seen) else {
            log.info("\(seen.id) is none of this phone's machines")
            return
        }
        known.lastSeen = seen.lastSeen
        if known.peripheralID != seen.id {
            known.peripheralID = seen.id
            directory.touch()
        }
        if known.unit.isEmpty, !seen.unit.isEmpty {
            known = directory.introduce(known, unit: seen.unit, name: "")
        }
        if !seen.name.isEmpty, known.pendingName == nil, known.name != seen.name {
            known.name = seen.name
            directory.touch()
        }
        if seen.model != .unknown, known.model != seen.model {
            known.model = seen.model
            directory.touch()
        }
        if let m = current, m.id == known.id, m.supported {
            if connectionState == .searching || connectionState == .searchingLong {
                connect(m, peripheralID: seen.id, unit: seen.unit)
            } else if activeTransport == .cloud && connectionState == .connected,
                      !inBackground, !transferInFlight,
                      handbackPeripheral == nil,
                      (-78...0).contains(seen.rssi) {
                beginHandbackConnect(m, peripheralID: seen.id)
            }
        }
    }

    func connect(_ machine: KnownMachine, peripheralID: String, unit: String) {
        guard let centralManager,
              let peripheral = centralManager.retrievePeripherals(withIdentifiers:
                  [UUID(uuidString: peripheralID)].compactMap { $0 }).first
        else { return }

        cancelScanTimeout()
        if !browsing { centralManager.stopScan() }
        machine.peripheralID = peripheralID
        let waiting = connectedPeripheral
        connectedPeripheral = peripheral
        if let waiting, waiting !== peripheral { centralManager.cancelPeripheralConnection(waiting) }
        unverified = unit.isEmpty
        connectionState = .connecting
        centralManager.connect(peripheral, options: nil)
        watchConnecting()
    }

    func watchConnecting() {
        connectingWatchTask?.cancel()
        connectingWatchTask = Task { [weak self] in
            try? await Task.sleep(for: .seconds(15))
            guard !Task.isCancelled, let self, self.connectionState == .connecting else { return }
            log.info("Connection did not finish in 15 s; looking again")
            self.dropLink()
            self.point()
        }
    }

    func nusOpened() {
        if connectionState == .connected && (activeTransport == .wifi || activeTransport == .cloud) {
            let peripheral = connectedPeripheral
            connectedPeripheral = nil
            rxCharacteristic = nil
            nusReady = false
            if let peripheral { centralManager?.cancelPeripheralConnection(peripheral) }
            return
        }
        if unverified, let machine = current, !machine.unit.isEmpty {
            send("IDENTITY")
            startIdentityVerificationLoop(on: connectedPeripheral)
            return
        }
        unverified = false
        bleLinkWon()
    }

    private func startIdentityVerificationLoop(on peripheral: CBPeripheral?) {
        identityAskTask?.cancel()
        identityAskTask = Task { [weak self] in
            for remaining in stride(from: 3, through: 0, by: -1) {
                try? await Task.sleep(for: .seconds(2))
                guard !Task.isCancelled, let self, self.unverified,
                      let peripheral, peripheral === self.connectedPeripheral,
                      peripheral.state == .connected, self.nusReady else { return }
                if remaining > 0 {
                    self.send("IDENTITY")
                } else {
                    log.info("No identity from \(self.current?.displayName ?? "?"); taking it at its id")
                    self.unverified = false
                    self.bleLinkWon()
                }
            }
        }
    }

    func bleLinkWon() {
        if connectionState == .connected && (activeTransport == .wifi || activeTransport == .cloud) {
            let peripheral = connectedPeripheral
            connectedPeripheral = nil
            rxCharacteristic = nil
            nusReady = false
            if let peripheral { centralManager?.cancelPeripheralConnection(peripheral) }
            return
        }
        connectingWatchTask?.cancel()
        connectingWatchTask = nil
        identityAskTask?.cancel()
        identityAskTask = nil
        cancelRemoteGraceTimer()
        stopLan()
        stopCloud()
        activeTransport = .bluetooth
        linkReady()
    }

    func reachKnown() {
        guard !inBackground, let centralManager, centralManager.state == .poweredOn,
              let machine = current, !machine.isDemo, machine.supported,
              let id = machine.peripheralID.flatMap(UUID.init(uuidString:)),
              let peripheral = centralManager.retrievePeripherals(withIdentifiers: [id]).first
        else { return }
        if let held = connectedPeripheral, held.state == .connecting || held.state == .connected { return }
        connectedPeripheral = peripheral
        unverified = true
        centralManager.connect(peripheral, options: nil)
        log.info("Waiting on \(machine.displayName) by its peripheral id")
    }

    func scheduleReconnect() {
        cancelReconnect()
        reconnectTask = Task { [weak self] in
            try? await Task.sleep(for: .seconds(2))
            guard !Task.isCancelled, let self, !self.inBackground else { return }
            self.reconnectTask = nil
            guard self.connectionState != .connected && self.connectionState != .connecting else { return }
            self.point()
        }
    }

    func cancelReconnect() {
        reconnectTask?.cancel()
        reconnectTask = nil
    }
}

/// Thin NSObject bridging CoreBluetooth delegates to `@Observable` `BLEManager`.
/// `CBCentralManager` runs on the main queue (`queue: nil`) alongside MainActor.
final class CBDelegateAdapter: NSObject, CBCentralManagerDelegate, CBPeripheralDelegate {
    unowned let ble: BLEManager

    init(_ ble: BLEManager) {
        self.ble = ble
        super.init()
    }

    // MARK: - CBCentralManagerDelegate

    func centralManagerDidUpdateState(_ central: CBCentralManager) {
        log.debug("Central state: \(central.state.rawValue)")
        if central.state == .poweredOn {
            ble.radioOff = false
            if ble.connectionState != .connected && ble.connectionState != .connecting {
                ble.point()
            }
            if ble.browsing { ble.startScan() }
            ble.updateHandbackProbe()
        } else {
            ble.radioOff = true
            ble.stopHandbackProbe(cancelConnect: true)
            if (ble.activeTransport == .wifi || ble.activeTransport == .cloud) && ble.connectionState == .connected {
                return
            }
            if ble.activeTransport == .bluetooth || ble.connectedPeripheral != nil {
                ble.dropBleOnRadioDown()
            }
            ble.point()
        }
    }

    func centralManager(_ central: CBCentralManager, didDiscover peripheral: CBPeripheral,
                        advertisementData: [String: Any], rssi RSSI: NSNumber) {
        guard let seen = MachineAdvert.read(peripheral: peripheral,
                                            advertisementData: advertisementData,
                                            rssi: RSSI) else { return }

        if let i = ble.discovered.firstIndex(where: { $0.id == seen.id }) {
            let due = Date().timeIntervalSince(ble.lastRssiPush[seen.id] ?? .distantPast) >= 0.5
            let fills = (!seen.name.isEmpty && ble.discovered[i].name != seen.name)
                     || (!seen.unit.isEmpty && ble.discovered[i].unit != seen.unit)
                     || (seen.model != .unknown && ble.discovered[i].model != seen.model)
            guard due || fills else { return }
            ble.lastRssiPush[seen.id] = Date()
            var entry = ble.discovered[i]
            entry.rssi = (entry.rssi * 3 + seen.rssi) / 4
            entry.lastSeen = seen.lastSeen
            if !seen.name.isEmpty { entry.name = seen.name }
            if !seen.unit.isEmpty { entry.unit = seen.unit }
            if seen.model != .unknown { entry.model = seen.model }
            ble.discovered[i] = entry
            ble.noteSighting(entry)
            return
        }

        log.info("Found \(seen.displayName) at \(seen.rssi) dBm: unit \(seen.unit.isEmpty ? "none" : seen.unit), model \(seen.model.rawValue), peripheral \(seen.id)")
        ble.discovered.append(seen)
        ble.lastRssiPush[seen.id] = Date()
        ble.discovered.sort { $0.rssi > $1.rssi }
        ble.noteSighting(seen)
    }

    func centralManager(_ central: CBCentralManager, didConnect peripheral: CBPeripheral) {
        if peripheral === ble.handbackPeripheral {
            ble.handbackDidConnect(peripheral, delegate: self)
            return
        }
        guard peripheral === ble.connectedPeripheral else { return }
        if (ble.activeTransport == .wifi || ble.activeTransport == .cloud) && ble.connectionState == .connected {
            ble.connectedPeripheral = nil
            central.cancelPeripheralConnection(peripheral)
            return
        }
        log.info("Connected to \(peripheral.name ?? "device")")
        peripheral.delegate = self
        peripheral.discoverServices([BLEManager.nusServiceUUID])
        ble.cancelScanTimeout()
        if !ble.browsing { ble.centralManager?.stopScan() }
        if ble.connectionState == .searching || ble.connectionState == .searchingLong {
            ble.connectionState = .connecting
        }
        ble.watchConnecting()
    }

    func centralManager(_ central: CBCentralManager, didFailToConnect peripheral: CBPeripheral, error: Error?) {
        if peripheral === ble.handbackPeripheral {
            ble.cancelHandbackConnect()
            return
        }
        guard peripheral === ble.connectedPeripheral else { return }
        log.error("Connection failed: \(error?.localizedDescription ?? "unknown")")
        ble.connectedPeripheral = nil
        let remoteEligible = ble.hasRemoteTransport(for: ble.current)
        ble.connectionState = (ble.radioOff && !remoteEligible) ? .bluetoothOff : .searching
        ble.scheduleReconnect()
    }

    func centralManager(_ central: CBCentralManager, didDisconnectPeripheral peripheral: CBPeripheral, error: Error?) {
        if peripheral === ble.handbackPeripheral {
            ble.cancelHandbackConnect()
            return
        }
        guard peripheral === ble.connectedPeripheral else { return }
        log.info("Disconnected")
        ble.linkGeneration += 1
        ble.connectedPeripheral = nil
        ble.rxCharacteristic = nil
        ble.nusReady = false
        ble.lanCredRetryTask?.cancel()
        ble.lanCredRetryTask = nil
        ble.cloudCredRetryTask?.cancel()
        ble.cloudCredRetryTask = nil
        ble.activeTransport = .none
        ble.resetPerLinkState()
        let remoteEligible = ble.hasRemoteTransport(for: ble.current)
        ble.connectionState = (ble.radioOff && !remoteEligible) ? .bluetoothOff : .searching
        if remoteEligible && !ble.inBackground {
            ble.beginReconnectingGrace()
            ble.point()
        } else {
            ble.scheduleReconnect()
        }
    }

    // MARK: - CBPeripheralDelegate (GATT discovery & NUS notifications)

    func peripheral(_ peripheral: CBPeripheral, didDiscoverServices error: Error?) {
        let isPrimary = peripheral === ble.connectedPeripheral
        let isHandback = peripheral === ble.handbackPeripheral
        guard (isPrimary || isHandback), error == nil, let services = peripheral.services else { return }
        for service in services where service.uuid == BLEManager.nusServiceUUID {
            peripheral.discoverCharacteristics([BLEManager.nusRxUUID, BLEManager.nusTxUUID], for: service)
        }
    }

    func peripheral(_ peripheral: CBPeripheral, didDiscoverCharacteristicsFor service: CBService, error: Error?) {
        if peripheral === ble.handbackPeripheral {
            guard error == nil, let chars = service.characteristics else {
                ble.cancelHandbackConnect()
                return
            }
            for char in chars {
                if char.uuid == BLEManager.nusTxUUID {
                    peripheral.setNotifyValue(true, for: char)
                } else if char.uuid == BLEManager.nusRxUUID {
                    ble.handbackRxCharacteristic = char
                }
            }
            if ble.handbackRxCharacteristic != nil {
                ble.handbackNusReady = true
                ble.handbackNusOpened()
            }
            return
        }
        guard peripheral === ble.connectedPeripheral, error == nil, let chars = service.characteristics else { return }
        for char in chars {
            if char.uuid == BLEManager.nusTxUUID {
                peripheral.setNotifyValue(true, for: char)
            } else if char.uuid == BLEManager.nusRxUUID {
                ble.rxCharacteristic = char
            }
        }
        if ble.rxCharacteristic != nil {
            ble.nusReady = true
            log.info("NUS ready")
            ble.nusOpened()
        }
    }

    func peripheralIsReady(toSendWriteWithoutResponse peripheral: CBPeripheral) {
        guard peripheral === ble.connectedPeripheral else { return }
        ble.pumpImageFrames()
    }

    func peripheral(_ peripheral: CBPeripheral, didUpdateValueFor characteristic: CBCharacteristic, error: Error?) {
        guard error == nil, let value = characteristic.value, characteristic.uuid == BLEManager.nusTxUUID else { return }
        if peripheral === ble.handbackPeripheral {
            ble.handleHandbackIncomingFrames(value)
            return
        }
        guard peripheral === ble.connectedPeripheral else { return }
        ble.handleIncomingFrames(value)
    }
}
