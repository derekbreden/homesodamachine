import Foundation
import Testing
@testable import SodaMachine

@Suite("Shared Snapshots & Deep Links")
struct SharedSnapshotTests {
    @Test("WidgetMachineSnapshot round-trips through WidgetSnapshotStore")
    func snapshotStoreRoundTrip() throws {
        let suiteName = "com.derekbreden.SodaMachineTests.\(UUID().uuidString)"
        let defaults = try #require(UserDefaults(suiteName: suiteName))
        defer { defaults.removePersistentDomain(forName: suiteName) }

        let now = Date(timeIntervalSince1970: 1_800_000_000)
        let original = WidgetMachineSnapshot(
            machineID: "m-1",
            unit: "7AFC20",
            name: "Kitchen",
            isDemo: false,
            connected: true,
            transport: "wifi",
            updatedAt: now,
            tankTenthsC: 39,
            temperatureUnitRaw: MachineTemperatureUnit.fahrenheit.rawValue,
            coolingLabel: "Compressor running",
            coolingSymbol: "snowflake",
            coolingUrgent: false,
            startupCoolingEndDate: nil,
            activeChannel: 1,
            flavors: [
                WidgetFlavorSnapshot(channel: 0, name: "Diet Mtn Dew", ratio: 20, level: 3, onTap: false),
                WidgetFlavorSnapshot(channel: 1, name: "Pepsi Zero", ratio: 18, level: 1, onTap: true),
            ],
            gasAlarm: false,
            leakLatched: true,
            leakSilenced: false,
            refillLocked: false,
            noticeTitle: "Water leak detected",
            activeOperation: WidgetOperationSnapshot(
                kind: .clean,
                title: "Cleaning Pepsi Zero",
                subtitle: "Round 2 of 3 · Flushing",
                symbol: "sparkles",
                progress: 0.55,
                targetDate: now.addingTimeInterval(120),
                elapsedStartDate: now,
                isUrgent: false
            )
        )

        WidgetSnapshotStore.save(original, to: defaults)
        let loaded = WidgetSnapshotStore.load(from: defaults)
        #expect(loaded == original)
        #expect(loaded?.hasUrgentAlert == true)
        #expect(loaded?.urgentTitle == "Water leak detected")
        #expect(loaded?.formattedTankTemperature == "39°F")

        WidgetSnapshotStore.save(nil, to: defaults)
        #expect(WidgetSnapshotStore.load(from: defaults) == nil)
    }

    @Test(
        "AppDeepLink round-trips URLs across every destination",
        arguments: [
            AppDeepLink.machine(unit: "7AFC20"),
            .flavor(channel: 0, unit: "7AFC20"),
            .flavor(channel: 1, unit: nil),
            .care(unit: "7AFC20"),
            .fill(channel: 0, unit: "7AFC20"),
            .clean(channel: 1, unit: "7AFC20"),
            .prime(channel: 0, unit: nil),
            .settings(unit: "7AFC20"),
            .waterSensors(unit: "7AFC20"),
            .update(unit: "7AFC20"),
            .notifications(unit: nil),
        ]
    )
    func deepLinkRoundTrip(link: AppDeepLink) {
        let parsed = AppDeepLink(url: link.url)
        #expect(parsed == link)
    }

    @Test("AppDeepLink ignores unrelated schemes and clamps unknown hosts")
    func deepLinkRejectsForeignSchemes() {
        #expect(AppDeepLink(url: URL(string: "https://homesodamachine.com/0001")!) == nil)
        #expect(AppDeepLink(url: URL(string: "sodamachine://unknown-route")!) == nil)
    }
}

@Suite("Navigator & Experience Contracts")
@MainActor
struct NavigatorTests {
    @Test("Stale task entry cannot close a newer opening of the same route")
    func staleEntryCannotCloseReopenedRoute() {
        let nav = Navigator()
        let first = nav.push(.rename)
        nav.back()
        let second = nav.push(.rename)

        #expect(first != nil && second != nil && first != second)
        if let first { nav.finish(first) }
        #expect(nav.top == second)

        if let second { nav.finish(second) }
        #expect(nav.top == nil)
    }

    @Test("Locked navigation refuses tab switches, pushes, pops, and deep links")
    func lockedNavigationBlocksChanges() {
        let nav = Navigator()
        let entry = nav.push(.fill(0))
        nav.locked = true

        nav.select(.settings)
        #expect(nav.tab == .machine)

        nav.back()
        #expect(nav.top == entry)

        nav.navigate(to: .settings, route: .update)
        #expect(nav.tab == .machine)
        #expect(nav.top == entry)

        nav.locked = false
        nav.navigate(to: .settings, route: .waterSensors)
        #expect(nav.tab == .settings)
        #expect(nav.top?.route == .waterSensors)
    }
}

@Suite("Settings & LAN Cryptography")
struct ProtocolTests {
    @Test("Temperature formatting converts tenths of Celsius accurately")
    func temperatureUnitFormatting() {
        #expect(MachineTemperatureUnit.celsius.format(tenthsC: 35, compact: false) == "3.5°C")
        #expect(MachineTemperatureUnit.celsius.format(tenthsC: 35, compact: true) == "4°C")
        #expect(MachineTemperatureUnit.fahrenheit.format(tenthsC: 0, compact: true) == "32°F")
        #expect(MachineTemperatureUnit.fahrenheit.format(tenthsC: nil, compact: true) == "--")
    }

    @Test("HSML AES-256-GCM record sealing and stream parsing round-trips")
    func hsmlRecordRoundTrip() throws {
        let unit = try #require(LanCrypto.unitBytes(from: "7AFC20"))
        let keyId = Data([0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08])
        let secret = Data(repeating: 0xAB, count: 32)
        let clientNonce = Data(repeating: 0x11, count: LanProtocol.nonceLen)
        let serverNonce = Data(repeating: 0x22, count: LanProtocol.nonceLen)

        let keys = LanCrypto.deriveKeys(secret: secret, unit: unit, clientNonce: clientNonce, serverNonce: serverNonce)
        let plaintext = Data([0x24, 0x00, 0x01, 0x18, 0x42])
        let wire = try LanCrypto.sealRecord(key: keys.c2sKey, dir: LanProtocol.dirC2S, seq: 0, plaintext: plaintext)

        var stream = LanRecordStream()
        stream.append(wire.prefix(5))
        #expect(try stream.nextRecord() == nil)
        stream.append(wire.dropFirst(5))

        let record = try #require(try stream.nextRecord())
        let opened = try LanCrypto.openRecord(
            key: keys.c2sKey,
            dir: LanProtocol.dirC2S,
            seq: 0,
            plainLen: record.plainLen,
            ciphertextAndTag: record.ciphertextAndTag
        )
        #expect(opened == plaintext)
        #expect(unit.count == 3)
        #expect(keyId.count == LanProtocol.keyIdLen)
    }

    @Test("Notification category identifiers stay aligned with server APNs payloads")
    func notificationCategoryConstants() {
        #expect(MachineNotificationCategory.leakAlert == "LEAK_ALERT")
        #expect(MachineNotificationCategory.silenceLeakAction == "SILENCE_LEAK_ALARM")
    }
}

@Suite("Live Activities, Control Actions & Notifications")
struct SystemIntegrationTests {
    private static func baseSnapshot(
        operation: WidgetOperationSnapshot? = nil,
        startupEnd: Date? = nil,
        gasAlarm: Bool = false
    ) -> WidgetMachineSnapshot {
        WidgetMachineSnapshot(
            machineID: "m-1",
            unit: "7AFC20",
            name: "Kitchen",
            isDemo: false,
            connected: true,
            transport: "bluetooth",
            updatedAt: Date(timeIntervalSince1970: 1_800_000_000),
            tankTenthsC: 39,
            temperatureUnitRaw: MachineTemperatureUnit.fahrenheit.rawValue,
            coolingLabel: startupEnd != nil ? "Cooling soon" : "Holding temperature",
            coolingSymbol: startupEnd != nil ? "hourglass" : "checkmark.circle",
            coolingUrgent: false,
            startupCoolingEndDate: startupEnd,
            activeChannel: 0,
            flavors: [
                WidgetFlavorSnapshot(channel: 0, name: "Diet Mtn Dew", ratio: 20, level: 3, onTap: true),
                WidgetFlavorSnapshot(channel: 1, name: "Pepsi Zero", ratio: 18, level: 2, onTap: false),
            ],
            gasAlarm: gasAlarm,
            leakLatched: false,
            leakSilenced: false,
            refillLocked: false,
            noticeTitle: nil,
            activeOperation: operation
        )
    }

    @Test("LiveActivityController derives Fill, Clean, Update, and Cooling activities cleanly")
    func liveActivityDerivations() throws {
        let now = Date(timeIntervalSince1970: 1_800_000_000)

        let fillSnap = Self.baseSnapshot(
            operation: WidgetOperationSnapshot(
                kind: .fill,
                title: "Filling Diet Mtn Dew",
                subtitle: "Drawing from the funnel",
                symbol: "arrow.down.to.line",
                progress: 0.4,
                targetDate: now.addingTimeInterval(48),
                elapsedStartDate: now.addingTimeInterval(-32),
                isUrgent: false
            )
        )
        let fill = try #require(LiveActivityController.deriveActivity(from: fillSnap, operationChannel: 0, now: now))
        #expect(fill.0.kind == .fill)
        #expect(fill.1.deepLinkURL.contains("sodamachine://fill/0"))

        let cleanSnap = Self.baseSnapshot(
            operation: WidgetOperationSnapshot(
                kind: .clean,
                title: "Cleaning Pepsi Zero",
                subtitle: "Round 2 of 3 · Flushing",
                symbol: "sparkles",
                progress: 0.6,
                targetDate: now.addingTimeInterval(90),
                elapsedStartDate: now,
                isUrgent: false
            )
        )
        let clean = try #require(LiveActivityController.deriveActivity(from: cleanSnap, operationChannel: 1, now: now))
        #expect(clean.0.kind == .clean)
        #expect(clean.1.deepLinkURL.contains("sodamachine://clean/1"))

        let updateSnap = Self.baseSnapshot(
            operation: WidgetOperationSnapshot(
                kind: .directUpdate,
                title: "Installing board 2 of 3",
                subtitle: "Main board",
                symbol: "arrow.down.circle",
                progress: 0.5,
                targetDate: nil,
                elapsedStartDate: nil,
                isUrgent: false
            )
        )
        let update = try #require(LiveActivityController.deriveActivity(from: updateSnap, now: now))
        #expect(update.0.kind == .update)
        #expect(update.1.deepLinkURL.contains("sodamachine://update"))

        let coolSnap = Self.baseSnapshot(startupEnd: now.addingTimeInterval(120))
        let cool = try #require(LiveActivityController.deriveActivity(from: coolSnap, now: now))
        #expect(cool.0.kind == .cooling)
        #expect(cool.1.targetDate == now.addingTimeInterval(120))

        let idleSnap = Self.baseSnapshot()
        #expect(LiveActivityController.deriveActivity(from: idleSnap, now: now) == nil)
    }

    @Test("PendingNotificationAction parses Silence alarm, tap, and dismiss accurately")
    func notificationActionParsing() {
        let silence = PendingNotificationAction.from(
            actionIdentifier: MachineNotificationCategory.silenceLeakAction,
            unit: "7afc20",
            code: "water_leak"
        )
        #expect(silence == .silenceLeak(unit: "7AFC20"))

        let open = PendingNotificationAction.from(
            actionIdentifier: "com.apple.UNNotificationDefaultActionIdentifier",
            unit: "7afc20",
            code: "low_flavor_b"
        )
        #expect(open == .open(PushNotificationTap(unit: "7AFC20", code: "low_flavor_b")))

        let dismissed = PendingNotificationAction.from(
            actionIdentifier: "com.apple.UNNotificationDismissActionIdentifier",
            unit: "7AFC20",
            code: "water_leak"
        )
        #expect(dismissed == nil)
    }

    @Test("PendingControlAction round-trips and clears on consume")
    func pendingControlActionConsume() throws {
        let suiteName = "com.derekbreden.SodaMachineTests.ctrl.\(UUID().uuidString)"
        let defaults = try #require(UserDefaults(suiteName: suiteName))
        defer { defaults.removePersistentDomain(forName: suiteName) }

        PendingControlAction.save(.switchFlavor, to: defaults)
        #expect(PendingControlAction.load(from: defaults) == .switchFlavor)
        #expect(PendingControlAction.consume(from: defaults) == .switchFlavor)
        #expect(PendingControlAction.load(from: defaults) == nil)
    }

    @Test("CheckSodaMachineIntent formats spoken status clearly")
    func spokenStatusDialog() {
        let dialog = CheckSodaMachineIntent.formatStatusDialog(for: Self.baseSnapshot(gasAlarm: true))
        #expect(dialog.contains("Gas alarm"))
        #expect(dialog.contains("39°F"))
        #expect(dialog.contains("Diet Mtn Dew"))
    }
}
