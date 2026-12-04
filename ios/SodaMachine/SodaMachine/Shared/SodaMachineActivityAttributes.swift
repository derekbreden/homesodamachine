import ActivityKit
import Foundation

/// Live Activity attributes shared by the SodaMachine app and SodaMachineWidgets extension.
/// Covers Fill, Clean, Software Update (direct Wi-Fi or phone-relayed), and startup cooling hold.
nonisolated struct SodaMachineActivityAttributes: ActivityAttributes {
    enum Kind: String, Codable, Hashable, Sendable {
        case fill
        case clean
        case update
        case cooling
    }

    struct ContentState: Codable, Hashable, Sendable {
        var title: String
        var subtitle: String
        var symbol: String
        var progress: Double?
        var targetDate: Date?
        var elapsedStartDate: Date?
        var isUrgent: Bool
        var isFinished: Bool
        var outcomeLabel: String?
        var deepLinkURL: String
    }

    var machineID: String
    var machineUnit: String
    var machineName: String
    var kind: Kind
}
