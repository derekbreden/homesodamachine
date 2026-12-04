import CoreBluetooth
import Foundation
import os

private let log = Logger(subsystem: "com.derekbreden.SodaMachine", category: "BLE")

/// Seamless foreground Cloud Relay -> Bluetooth proximity handback: probes for
/// nearby advertisements in short bursts, stages a verified NUS connection, and
/// atomically promotes it over the live Cloud session.
extension BLEManager {
    var handbackEligible: Bool {
        activeTransport == .cloud
            && connectionState == .connected
            && !inBackground
            && !demoMode
            && radioAllowed
            && !transferInFlight
            && centralManager?.state == .poweredOn
            && current?.supported == true
    }

    func updateHandbackProbe() {
        guard handbackEligible else {
            stopHandbackProbe(cancelConnect: true)
            return
        }
        guard handbackProbeTask == nil else { return }
        handbackProbeTask = Task { [weak self] in
            try? await Task.sleep(for: .seconds(3))
            while !Task.isCancelled {
                guard let self, self.handbackEligible else { return }
                await self.runHandbackScanBurst()
                try? await Task.sleep(for: .seconds(9))
            }
        }
    }

    private func runHandbackScanBurst() async {
        guard handbackEligible, handbackPeripheral == nil, !browsing, !handbackScanning,
              let centralManager else { return }
        handbackScanning = true
        centralManager.scanForPeripherals(withServices: [Self.nusServiceUUID], options: [
            CBCentralManagerScanOptionAllowDuplicatesKey: true
        ])
        defer {
            if handbackScanning {
                handbackScanning = false
                if !browsing && connectionState == .connected {
                    centralManager.stopScan()
                }
            }
        }
        try? await Task.sleep(for: .seconds(3))
    }

    func beginHandbackConnect(_ machine: KnownMachine, peripheralID: String) {
        guard handbackEligible, handbackPeripheral == nil,
              let centralManager,
              let uuid = UUID(uuidString: peripheralID),
              let peripheral = centralManager.retrievePeripherals(withIdentifiers: [uuid]).first else { return }
        handbackScanning = false
        if !browsing { centralManager.stopScan() }

        handbackPeripheral = peripheral
        handbackRxCharacteristic = nil
        handbackNusReady = false
        handbackMachineID = machine.id
        handbackBufferedFrames = []
        machine.peripheralID = peripheralID

        handbackConnectTimeoutTask?.cancel()
        handbackConnectTimeoutTask = Task { [weak self] in
            try? await Task.sleep(for: .seconds(6))
            guard !Task.isCancelled, let self, self.handbackPeripheral != nil else { return }
            log.info("Handback: BLE connect timed out after 6 s; keeping Cloud Relay alive")
            self.cancelHandbackConnect()
        }

        log.info("Handback: connecting over BLE to \(machine.displayName) while keeping Cloud Relay active")
        centralManager.connect(peripheral, options: nil)
    }

    func handbackDidConnect(_ peripheral: CBPeripheral, delegate: CBPeripheralDelegate) {
        guard peripheral === handbackPeripheral else { return }
        guard handbackEligible, current?.id == handbackMachineID else {
            cancelHandbackConnect()
            return
        }
        peripheral.delegate = delegate
        peripheral.discoverServices([Self.nusServiceUUID])
    }

    func handbackNusOpened() {
        guard handbackEligible,
              current?.id == handbackMachineID,
              let peripheral = handbackPeripheral,
              let rx = handbackRxCharacteristic else {
            cancelHandbackConnect()
            return
        }
        let identity = Data("IDENTITY".utf8)
        var frame = Data([0x01, UInt8(identity.count & 0xFF), UInt8((identity.count >> 8) & 0xFF)])
        frame.append(identity)
        peripheral.writeValue(frame, for: rx, type: .withResponse)
    }

    func handleHandbackIncomingFrames(_ value: Data) {
        guard handbackEligible, current?.id == handbackMachineID else {
            cancelHandbackConnect()
            return
        }
        if handbackBufferedFrames.count < 24 {
            handbackBufferedFrames.append(value)
        }
        var buf = value
        while buf.count >= 3 {
            let type = buf[buf.startIndex]
            let payloadLen = Int(buf[buf.startIndex + 1]) | (Int(buf[buf.startIndex + 2]) << 8)
            let frameLen = 3 + payloadLen
            guard buf.count >= frameLen else { break }
            let payload = buf.subdata(in: (buf.startIndex + 3)..<(buf.startIndex + frameLen))
            buf = buf.subdata(in: (buf.startIndex + frameLen)..<buf.endIndex)

            if type == Self.bleIdentity && payload.count > 25 {
                let b = payload.startIndex
                let unit = payload[(b + 1)..<(b + 4)].map { String(format: "%02X", $0) }.joined()
                let reported = unit == "000000" ? "" : unit
                if let m = current, !m.unit.isEmpty {
                    if reported.isEmpty { continue }
                    if reported != m.unit {
                        log.info("Handback: peripheral reported unit \(reported), expected \(m.unit); keeping Cloud")
                        cancelHandbackConnect()
                        return
                    }
                }
                promoteHandbackToBluetooth()
                return
            }
        }
    }

    private func promoteHandbackToBluetooth() {
        guard handbackEligible,
              current?.id == handbackMachineID,
              let peripheral = handbackPeripheral,
              let rx = handbackRxCharacteristic else {
            cancelHandbackConnect()
            return
        }
        let buffered = handbackBufferedFrames
        stopHandbackProbe(cancelConnect: false)
        handbackConnectTimeoutTask?.cancel()
        handbackConnectTimeoutTask = nil
        handbackPeripheral = nil
        handbackRxCharacteristic = nil
        handbackNusReady = false
        handbackMachineID = nil
        handbackBufferedFrames = []

        // Finish in-flight Cloud bridge requests cleanly without dropping bridgeVersion.
        let timeouts = bridgeTimeouts
        bridgeTimeouts = [:]
        for (_, task) in timeouts { task.cancel() }
        let waiting = bridgeWaiting
        bridgeWaiting = [:]
        for (_, w) in waiting { w.resume(returning: .failure(.noAnswer)) }

        linkGeneration += 1
        phoneNameSentGen = -1
        lanCredRequestedGen = -1
        cloudCredRequestedGen = -1
        stopCloud()

        connectedPeripheral = peripheral
        rxCharacteristic = rx
        nusReady = true
        unverified = false
        activeTransport = .bluetooth
        connectionState = .connected
        log.info("Handback: atomically promoted Cloud Relay -> Bluetooth")

        for chunk in buffered {
            handleIncomingFrames(chunk)
        }
        sendPhoneNameIfNeeded()
        maybeRequestLanCredential()
        queryDirectOtaStatus()
    }

    func cancelHandbackConnect() {
        handbackConnectTimeoutTask?.cancel()
        handbackConnectTimeoutTask = nil
        let peripheral = handbackPeripheral
        handbackPeripheral = nil
        handbackRxCharacteristic = nil
        handbackNusReady = false
        handbackMachineID = nil
        handbackBufferedFrames = []
        if let peripheral {
            centralManager?.cancelPeripheralConnection(peripheral)
        }
    }

    func stopHandbackProbe(cancelConnect: Bool) {
        handbackProbeTask?.cancel()
        handbackProbeTask = nil
        if handbackScanning {
            handbackScanning = false
            if !browsing && connectionState == .connected {
                centralManager?.stopScan()
            }
        }
        if cancelConnect {
            cancelHandbackConnect()
        }
    }
}
