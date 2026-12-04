import Foundation

// ────────────────────────────────────────────────────────────
// Shared snapshots and pure Live Activity derivations.
//
// Compiled into the main app, the WidgetKit / ActivityKit
// extension, the Swift Testing target, and the macOS
// Foundation checks (hsm-peripheral ios-checks).
// ────────────────────────────────────────────────────────────

nonisolated enum AppGroup {
    static let identifier = "group.com.derekbreden.SodaMachine"
    static let snapshotKey = "widget.machineSnapshot.v1"
    static let pendingIntentActionKey = "widget.pendingIntentAction.v1"

    static var sharedDefaults: UserDefaults {
        UserDefaults(suiteName: identifier) ?? .standard
    }
}

nonisolated struct WidgetFlavorSnapshot: Codable, Equatable, Hashable, Sendable {
    var channel: Int
    var name: String
    var ratio: Int?
    var level: Int?
    var onTap: Bool
}

nonisolated enum WidgetOperationKind: String, Codable, Equatable, Hashable, Sendable {
    case fill
    case clean
    case prime
    case directUpdate
    case phoneUpdate
    case coolingHold
}

nonisolated struct WidgetOperationSnapshot: Codable, Equatable, Hashable, Sendable {
    var kind: WidgetOperationKind
    var title: String
    var subtitle: String
    var symbol: String
    var progress: Double?
    var targetDate: Date?
    var elapsedStartDate: Date?
    var isUrgent: Bool
}

nonisolated struct WidgetMachineSnapshot: Codable, Equatable, Sendable {
    var machineID: String
    var unit: String
    var name: String
    var isDemo: Bool
    var connected: Bool
    var transport: String
    var updatedAt: Date
    var tankTenthsC: Int?
    var temperatureUnitRaw: UInt8
    var coolingLabel: String
    var coolingSymbol: String
    var coolingUrgent: Bool
    var startupCoolingEndDate: Date?
    var activeChannel: Int?
    var flavors: [WidgetFlavorSnapshot]
    var gasAlarm: Bool
    var leakLatched: Bool
    var leakSilenced: Bool
    var refillLocked: Bool
    var noticeTitle: String?
    var activeOperation: WidgetOperationSnapshot?

    var hasUrgentAlert: Bool {
        gasAlarm || leakLatched || refillLocked
    }

    var urgentTitle: String? {
        if gasAlarm { return "Gas alarm" }
        if leakLatched { return leakSilenced ? "Leak latched (silenced)" : "Water leak detected" }
        if refillLocked { return "Refill lockout" }
        return noticeTitle
    }

    var formattedTankTemperature: String {
        let unit = MachineTemperatureUnit(rawValue: temperatureUnitRaw) ?? .fahrenheit
        return unit.format(tenthsC: tankTenthsC, compact: true)
    }

    static let placeholder = WidgetMachineSnapshot(
        machineID: "placeholder",
        unit: "0001",
        name: "Kitchen",
        isDemo: true,
        connected: true,
        transport: "wifi",
        updatedAt: Date(),
        tankTenthsC: 38,
        temperatureUnitRaw: MachineTemperatureUnit.fahrenheit.rawValue,
        coolingLabel: "Holding temperature",
        coolingSymbol: "checkmark.circle",
        coolingUrgent: false,
        startupCoolingEndDate: nil,
        activeChannel: 0,
        flavors: [
            WidgetFlavorSnapshot(channel: 0, name: "Diet Mtn Dew", ratio: 20, level: 3, onTap: true),
            WidgetFlavorSnapshot(channel: 1, name: "Pepsi Zero", ratio: 18, level: 2, onTap: false),
        ],
        gasAlarm: false,
        leakLatched: false,
        leakSilenced: false,
        refillLocked: false,
        noticeTitle: nil,
        activeOperation: nil
    )
}

nonisolated enum WidgetSnapshotStore {
    static func save(_ snapshot: WidgetMachineSnapshot?, to defaults: UserDefaults = AppGroup.sharedDefaults) {
        guard let snapshot else {
            defaults.removeObject(forKey: AppGroup.snapshotKey)
            return
        }
        let encoder = JSONEncoder()
        encoder.dateEncodingStrategy = .iso8601
        if let data = try? encoder.encode(snapshot) {
            defaults.set(data, forKey: AppGroup.snapshotKey)
        }
    }

    static func load(from defaults: UserDefaults = AppGroup.sharedDefaults) -> WidgetMachineSnapshot? {
        guard let data = defaults.data(forKey: AppGroup.snapshotKey) else { return nil }
        let decoder = JSONDecoder()
        decoder.dateDecodingStrategy = .iso8601
        return try? decoder.decode(WidgetMachineSnapshot.self, from: data)
    }
}

/// Deep links shared across Widgets, Live Activities, Control Center, and Notifications.
nonisolated enum AppDeepLink: Equatable, Sendable {
    case machine(unit: String?)
    case flavor(channel: Int, unit: String?)
    case care(unit: String?)
    case fill(channel: Int, unit: String?)
    case clean(channel: Int, unit: String?)
    case prime(channel: Int, unit: String?)
    case settings(unit: String?)
    case waterSensors(unit: String?)
    case update(unit: String?)
    case notifications(unit: String?)

    var url: URL {
        var components = URLComponents()
        components.scheme = "sodamachine"
        var queryItems: [URLQueryItem] = []
        switch self {
        case .machine(let unit):
            components.host = "machine"
            if let unit, !unit.isEmpty { queryItems.append(URLQueryItem(name: "unit", value: unit)) }
        case .flavor(let ch, let unit):
            components.host = "flavor"
            components.path = "/\(ch)"
            if let unit, !unit.isEmpty { queryItems.append(URLQueryItem(name: "unit", value: unit)) }
        case .care(let unit):
            components.host = "care"
            if let unit, !unit.isEmpty { queryItems.append(URLQueryItem(name: "unit", value: unit)) }
        case .fill(let ch, let unit):
            components.host = "fill"
            components.path = "/\(ch)"
            if let unit, !unit.isEmpty { queryItems.append(URLQueryItem(name: "unit", value: unit)) }
        case .clean(let ch, let unit):
            components.host = "clean"
            components.path = "/\(ch)"
            if let unit, !unit.isEmpty { queryItems.append(URLQueryItem(name: "unit", value: unit)) }
        case .prime(let ch, let unit):
            components.host = "prime"
            components.path = "/\(ch)"
            if let unit, !unit.isEmpty { queryItems.append(URLQueryItem(name: "unit", value: unit)) }
        case .settings(let unit):
            components.host = "settings"
            if let unit, !unit.isEmpty { queryItems.append(URLQueryItem(name: "unit", value: unit)) }
        case .waterSensors(let unit):
            components.host = "sensors"
            if let unit, !unit.isEmpty { queryItems.append(URLQueryItem(name: "unit", value: unit)) }
        case .update(let unit):
            components.host = "update"
            if let unit, !unit.isEmpty { queryItems.append(URLQueryItem(name: "unit", value: unit)) }
        case .notifications(let unit):
            components.host = "notifications"
            if let unit, !unit.isEmpty { queryItems.append(URLQueryItem(name: "unit", value: unit)) }
        }
        if !queryItems.isEmpty { components.queryItems = queryItems }
        return components.url ?? URL(string: "sodamachine://machine")!
    }

    init?(url: URL) {
        guard let components = URLComponents(url: url, resolvingAgainstBaseURL: false),
              components.scheme?.lowercased() == "sodamachine" else {
            return nil
        }
        let host = (components.host ?? "").lowercased()
        let unit = components.queryItems?.first(where: { $0.name == "unit" })?.value?
            .trimmingCharacters(in: .whitespacesAndNewlines).uppercased()
        let cleanUnit = (unit?.isEmpty == false) ? unit : nil
        let pathInt = components.path
            .split(separator: "/")
            .first
            .flatMap { Int($0) }
            .flatMap { (0...1).contains($0) ? $0 : nil }

        switch host {
        case "machine", "": self = .machine(unit: cleanUnit)
        case "flavor": self = .flavor(channel: pathInt ?? 0, unit: cleanUnit)
        case "care": self = .care(unit: cleanUnit)
        case "fill": self = .fill(channel: pathInt ?? 0, unit: cleanUnit)
        case "clean": self = .clean(channel: pathInt ?? 0, unit: cleanUnit)
        case "prime": self = .prime(channel: pathInt ?? 0, unit: cleanUnit)
        case "settings": self = .settings(unit: cleanUnit)
        case "sensors": self = .waterSensors(unit: cleanUnit)
        case "update": self = .update(unit: cleanUnit)
        case "notifications": self = .notifications(unit: cleanUnit)
        default: return nil
        }
    }

    var destination: (tab: AppTab, route: AppRoute?) {
        switch self {
        case .machine: (.machine, nil)
        case .flavor(let ch, _): (.machine, .flavor(ch))
        case .care: (.care, nil)
        case .fill(let ch, _): (.care, .fill(ch))
        case .clean(let ch, _): (.care, .clean(ch))
        case .prime(let ch, _): (.care, .prime(ch))
        case .settings: (.settings, nil)
        case .waterSensors: (.settings, .waterSensors)
        case .update: (.settings, .update)
        case .notifications: (.settings, .notifications)
        }
    }

    var unit: String? {
        switch self {
        case .machine(let u), .flavor(_, let u), .care(let u),
             .fill(_, let u), .clean(_, let u), .prime(_, let u),
             .settings(let u), .waterSensors(let u), .update(let u),
             .notifications(let u):
            return u
        }
    }
}

/// Notification category and action identifiers shared by push registration and response handling.
nonisolated enum MachineNotificationCategory {
    static let leakAlert = "LEAK_ALERT"
    static let silenceLeakAction = "SILENCE_LEAK_ALARM"
    static let openMachineAction = "OPEN_MACHINE"
}
