import Foundation
import Observation

// Core domain models, Arrhenius freshness math, cup profiles, privacy/plan
// states, and atomic SettingRevision (SET_IF) editing sessions for Companion.
// Matches companion/firmware/lib/companion_policy/{companion_config.h,
// bottle_lifecycle.cpp, dosing_controller.h, safety_interlocks.cpp}.

public typealias SettingRevision = UInt64

public nonisolated enum CompanionConstants {
    public static let ratioWaterToConc: Float = 19.0
    public static let defaultTapFlowMlPerSec: Float = 43.7
    public static let laminarRateMlPerSec: Float = 2.30
    public static let fullSpeedRateMlPerSec: Float = 14.30
    public static let rinseRateMlPerSec: Float = 13.33
    public static let lineStandingVolumeMl: Float = 7.8

    public static let softMaxDoseMl: Float = 65.0
    public static let hwMaxDoseMl: Float = 93.0
    public static let hwWatchdogCeilingSec: Double = 6.50
    public static let hwWatchdogCeilingMs: UInt32 = 6_500
    public static let hwWatchdogIdleResetMs: UInt32 = 3_000

    public static let brakeMs: UInt32 = 15
    public static let relaxReverseMs: UInt32 = 35
    public static let airClearReverseMs: UInt32 = 1_500
    public static let reprimeForwardMs: UInt32 = 900
    public static let postIdlePreprimeMs: UInt32 = 700
    public static let rinseMaxMs: UInt32 = 6_000
    public static let rinseAirClearMs: UInt32 = 2_000
    public static let stagnantIdleSec: UInt64 = 48 * 3_600

    public static let authTtlMs: UInt16 = 1_500
    public static let cloudPreAuthProbMin: Float = 0.92
    public static let modeCUncertaintyAskPct: Float = 22.0

    public static let defaultBottleMl: Float = 440.0
    public static let lowBottleWarnPct: Float = 15.0
    public static let emptyBottleFloorMl: Float = 5.0
    public static let secondsPerDay: UInt64 = 86_400

    public static let dietMtnDewAmberDays: UInt32 = 14
    public static let dietMtnDewSwapDays: UInt32 = 21
    public static let pepsiZeroRefTempC: Double = 23.0
    public static let pepsiZeroAmberEquivDays: Double = 21.0
    public static let pepsiZeroSwapEquivDays: Double = 35.0
    public static let pepsiZeroArrheniusEaOverR: Double = 9_000.0
    public static let dietPepsiFreshnessDays: UInt32 = 60
    public static let fullSugarRinseDays: UInt32 = 7

    public static let cupMultiplierMin: Double = 0.50
    public static let cupMultiplierMax: Double = 2.00
    public static let settingValueMax: Int = 24
    public static let localRamAuditCapacity: Int = 10
    public static let v12NominalMv: UInt16 = 12_000
}

/// Appliance family identifier extending `MachineModel` without breaking existing values.
public nonisolated enum HardwareKind: UInt8, Codable, Hashable, Sendable, CaseIterable {
    case unknown = 0
    case appliance = 1
    case prototype = 2
    case companion = 3

    public var label: String {
        switch self {
        case .appliance: "Soda Machine"
        case .prototype: "Prototype"
        case .companion: "Companion"
        case .unknown: "Soda Machine"
        }
    }
}

/// Transport currently carrying readings; physical Care commands require BLE proximity.
public nonisolated enum CompanionTransport: String, Codable, Hashable, Sendable {
    case ble
    case localWifi
    case cloudRelay
    case demo
    case offline

    /// Direct Bluetooth proximity (or simulated Demo) required for wet Care operations.
    public var isBleProximityVerified: Bool {
        self == .ble || self == .demo
    }

    /// Volatile CM4 RAM thumbnails are strictly local (BLE/LAN/Demo); never served over Cloud.
    public var canReadLocalRamThumbnails: Bool {
        self == .ble || self == .localWifi || self == .demo
    }

    public var label: String {
        switch self {
        case .ble: "Bluetooth"
        case .localWifi: "Local Wi-Fi"
        case .cloudRelay: "Cloud"
        case .demo: "Demo"
        case .offline: "Offline"
        }
    }
}

/// Active selection mirrored identically across front button (GPIO21), 1.47" brow display, and app.
public nonisolated enum ActiveChannel: UInt8, Codable, Hashable, Sendable, CaseIterable {
    case flavorA = 0
    case plainWater = 1
    case flavorB = 2

    public var next: ActiveChannel {
        switch self {
        case .flavorA: .plainWater
        case .plainWater: .flavorB
        case .flavorB: .flavorA
        }
    }

    public var pumpChannel: PumpChannel {
        switch self {
        case .flavorA: .a
        case .plainWater: .none
        case .flavorB: .b
        }
    }

    public var isPlainWaterBypass: Bool { self == .plainWater }

    /// Plain Water guarantees 0.00 mL concentrate across Modes A, B, C, and D.
    public var guaranteesZeroConcentrateDose: Bool { self == .plainWater }

    public var shortLabel: String {
        switch self {
        case .flavorA: "Flavor A"
        case .plainWater: "Plain Water"
        case .flavorB: "Flavor B"
        }
    }
}

public nonisolated enum PumpChannel: UInt8, Codable, Hashable, Sendable {
    case a = 0
    case b = 1
    case none = 255

    public var index: Int? {
        switch self {
        case .a: 0
        case .b: 1
        case .none: nil
        }
    }

    public var bayLabel: String {
        switch self {
        case .a: "Bay A"
        case .b: "Bay B"
        case .none: "None"
        }
    }
}

public nonisolated enum OperatingMode: UInt8, Codable, Hashable, Sendable {
    case idle = 0
    case modeALiveCoDispense = 1
    case modeBOfflineScale = 2
    case modeBVisionScale = 3
    case modeCPreFilledMagic = 4
    case modeDOfflineButton = 5
    case maintenance = 6

    public var label: String {
        switch self {
        case .idle: "Ready"
        case .modeALiveCoDispense: "Live Co-Dispense"
        case .modeBOfflineScale: "Offline Scale"
        case .modeBVisionScale: "Vision + Scale"
        case .modeCPreFilledMagic: "Pre-Filled Magic"
        case .modeDOfflineButton: "Offline Button"
        case .maintenance: "Care Active"
        }
    }
}

public nonisolated enum DosingState: UInt8, Codable, Hashable, Sendable {
    case idle = 0
    case pouring = 1
    case braking = 2
    case relaxReverse = 3
    case faultCoast = 4
}

public nonisolated enum StopReason: UInt8, Codable, Hashable, Sendable {
    case none = 0
    case streamEnded = 1
    case tofPullAway = 2
    case scaleLiftOff = 3
    case cloudVeto = 4
    case authTtlExpired = 5
    case softCapReached = 6
    case hwFault = 7
    case shutterClosed = 8
    case bottleDoorOpen = 9
    case plainWaterBypass = 10
    case targetDoseReached = 11
    case buttonReleased = 12
    case userCancelled = 13
    case maintenancePreempt = 14
}

public nonisolated enum CloudVerdict: UInt8, Codable, Hashable, Sendable {
    case none = 0
    case authorizePour = 1
    case askUserConfirm = 2
    case vetoNonDrinkware = 3
    case vetoAlreadyFlavored = 4

    public var label: String {
        switch self {
        case .none: "Idle"
        case .authorizePour: "Authorized"
        case .askUserConfirm: "Asked Confirmation"
        case .vetoNonDrinkware: "Vetoed (Non-Drinkware)"
        case .vetoAlreadyFlavored: "Vetoed (Already Flavored)"
        }
    }
}

public nonisolated enum TrapKind: UInt8, Codable, Hashable, Sendable {
    case none = 0
    case bareHandOnly = 1
    case kitchenSponge = 2
    case dishOrPot = 3
    case petBowl = 4
    case emptySinkOrStaticGlass = 5
    case pitcherOrAlreadyFlavored = 6

    public var label: String {
        switch self {
        case .none: "None"
        case .bareHandOnly: "Bare hand"
        case .kitchenSponge: "Kitchen sponge"
        case .dishOrPot: "Dish or pot"
        case .petBowl: "Pet bowl"
        case .emptySinkOrStaticGlass: "Empty sink / static glass"
        case .pitcherOrAlreadyFlavored: "Pitcher / already flavored"
        }
    }
}

public nonisolated enum FlavorKind: UInt8, Codable, Hashable, Sendable, CaseIterable {
    case dietMountainDew = 0
    case pepsiZeroSugar = 1
    case dietPepsi = 2
    case fullSugarSyrup = 3
    case genericZeroSugar = 4

    public var defaultName: String {
        switch self {
        case .dietMountainDew: "Diet Mtn Dew"
        case .pepsiZeroSugar: "Pepsi Zero"
        case .dietPepsi: "Diet Pepsi"
        case .fullSugarSyrup: "Regular Syrup"
        case .genericZeroSugar: "Zero Sugar"
        }
    }

    public var storageNote: String {
        switch self {
        case .dietMountainDew:
            "Amber nudge at 14 days unchilled; swap or chill in fridge at 21 days."
        case .pepsiZeroSugar:
            "Arrhenius LM75A timer: 21 d amber / 35 d swap equivalent at 23 °C."
        case .dietPepsi, .genericZeroSugar:
            "Freshness check at 60 days unchilled."
        case .fullSugarSyrup:
            "Weekly 6.0 s warm-water Cup Rinse reminder every 7 days."
        }
    }
}

public nonisolated enum FreshnessAlert: UInt8, Codable, Hashable, Sendable {
    case fresh = 0
    case amberNudge = 1
    case swapRecommended = 2
    case rinseReminder = 3

    public var shortLabel: String {
        switch self {
        case .fresh: "Fresh"
        case .amberNudge: "Check freshness"
        case .swapRecommended: "Swap or chill"
        case .rinseReminder: "Rinse due"
        }
    }
}

public nonisolated enum PogoState: UInt8, Codable, Hashable, Sendable {
    case detached = 0
    case powered = 1
    case faultCooldown = 2
    case faultLatched = 3

    public var label: String {
        switch self {
        case .detached: "Detached · 0.000 V Dead-Rail"
        case .powered: "Scale Tray Attached · 3.3 V"
        case .faultCooldown: "Pogo Moisture Cooldown · 0.000 V"
        case .faultLatched: "Pogo Short Latched · Wipe & Reseat"
        }
    }
}

public nonisolated enum MaintenanceAction: UInt8, Codable, Hashable, Sendable {
    case none = 0
    case doorAirClear = 1
    case doorReprime = 2
    case idleAirClear = 3
    case cupRinseForward = 4
    case cupRinseBrake = 5
    case cupRinseSettlePause = 6
    case cupRinseAirClear = 7

    public var label: String {
        switch self {
        case .none: "Idle"
        case .doorAirClear: "Door Air-Clear (1.5 s)"
        case .doorReprime: "Quiet Re-Prime (0.9 s)"
        case .idleAirClear: "48 h Stagnant Air-Clear (1.5 s)"
        case .cupRinseForward: "Warm-Water Flush (6.0 s)"
        case .cupRinseBrake: "Active Brake (15 ms)"
        case .cupRinseSettlePause: "Watchdog Settle Pause (3.0 s)"
        case .cupRinseAirClear: "Post-Rinse Air-Clear (2.0 s)"
        }
    }
}

public nonisolated enum RinseStartResult: UInt8, Codable, Hashable, Sendable {
    case started = 0
    case bleProximityRequired = 1
    case doorOpen = 2
    case busy = 3
    case hwFault = 4
    case invalidChannel = 5

    public var message: String {
        switch self {
        case .started: "Warm-water Cup Rinse started."
        case .bleProximityRequired: "Stand next to Companion over Bluetooth to start a wet rinse."
        case .doorOpen: "Close the bottle bay door before starting Cup Rinse."
        case .busy: "Another maintenance step is already running."
        case .hwFault: "Hardware safety interlock is latched. Check power and sensors first."
        case .invalidChannel: "Select Bay A or Bay B to rinse."
        }
    }
}

/// Exact Swift mirror of `bottle_lifecycle.cpp` freshness & Arrhenius degradation math.
public nonisolated struct BottleFreshnessStatus: Codable, Hashable, Sendable {
    public var flavor: FlavorKind
    public var doorClosed: Bool
    public var remainingMl: Float
    public var lineAirCleared: Bool
    public var needsPostIdlePreprime: Bool
    public var ageSec: UInt64
    public var idleSec: UInt64
    public var sinceRinseSec: UInt64
    public var arrheniusEquiv23CSec: Double
    public var degreeCHours: Double

    public init(
        flavor: FlavorKind = .dietMountainDew,
        doorClosed: Bool = true,
        remainingMl: Float = CompanionConstants.defaultBottleMl,
        lineAirCleared: Bool = false,
        needsPostIdlePreprime: Bool = false,
        ageSec: UInt64 = 0,
        idleSec: UInt64 = 0,
        sinceRinseSec: UInt64 = 0,
        arrheniusEquiv23CSec: Double = 0,
        degreeCHours: Double = 0
    ) {
        self.flavor = flavor
        self.doorClosed = doorClosed
        self.remainingMl = remainingMl
        self.lineAirCleared = lineAirCleared
        self.needsPostIdlePreprime = needsPostIdlePreprime
        self.ageSec = ageSec
        self.idleSec = idleSec
        self.sinceRinseSec = sinceRinseSec
        self.arrheniusEquiv23CSec = arrheniusEquiv23CSec
        self.degreeCHours = degreeCHours
    }

    /// Computes Arrhenius acceleration factor relative to 23.0 C for Pepsi Zero Sugar
    /// aspartame hydrolysis (`Ea/R = 9000 K`), matching `pepsiZeroArrheniusFactor()` verbatim.
    public static func pepsiZeroArrheniusFactor(bayTempC: Float) -> Double {
        let clampedC = min(max(bayTempC, 0.0), 60.0)
        let tRefK = CompanionConstants.pepsiZeroRefTempC + 273.15
        let tCurK = Double(clampedC) + 273.15
        let exponent = CompanionConstants.pepsiZeroArrheniusEaOverR * ((1.0 / tRefK) - (1.0 / tCurK))
        return exp(exponent)
    }

    public var ageDays: Double {
        Double(ageSec) / Double(CompanionConstants.secondsPerDay)
    }

    public var rinseDays: Double {
        Double(sinceRinseSec) / Double(CompanionConstants.secondsPerDay)
    }

    public var arrheniusEquiv23CDays: Double {
        arrheniusEquiv23CSec / Double(CompanionConstants.secondsPerDay)
    }

    public var remainingPct: UInt8 {
        let raw = (remainingMl / CompanionConstants.defaultBottleMl) * 100.0
        let clamped = min(max(raw, 0.0), 100.0)
        return UInt8(clamping: Int(clamped + 0.5))
    }

    public var lowBottle: Bool {
        let pct = (remainingMl / CompanionConstants.defaultBottleMl) * 100.0
        return pct <= CompanionConstants.lowBottleWarnPct
    }

    public var emptyBottle: Bool {
        remainingMl <= CompanionConstants.emptyBottleFloorMl
    }

    public var rinseDue: Bool {
        flavor == .fullSugarSyrup && rinseDays >= Double(CompanionConstants.fullSugarRinseDays)
    }

    /// Matches `BottleLifecycle::refreshAlerts()` thresholds without imposing any nanny lockout.
    public var alert: FreshnessAlert {
        switch flavor {
        case .dietMountainDew:
            if ageDays >= Double(CompanionConstants.dietMtnDewSwapDays) {
                return .swapRecommended
            }
            if ageDays >= Double(CompanionConstants.dietMtnDewAmberDays) {
                return .amberNudge
            }
            return .fresh

        case .pepsiZeroSugar:
            if arrheniusEquiv23CDays >= CompanionConstants.pepsiZeroSwapEquivDays {
                return .swapRecommended
            }
            if arrheniusEquiv23CDays >= CompanionConstants.pepsiZeroAmberEquivDays {
                return .amberNudge
            }
            return .fresh

        case .dietPepsi, .genericZeroSugar:
            if ageDays >= Double(CompanionConstants.dietPepsiFreshnessDays) {
                return .amberNudge
            }
            return .fresh

        case .fullSugarSyrup:
            if rinseDue {
                return .rinseReminder
            }
            if ageDays >= Double(CompanionConstants.dietPepsiFreshnessDays) {
                return .amberNudge
            }
            return .fresh
        }
    }

    public var badgeSummary: String {
        switch flavor {
        case .dietMountainDew:
            let days = Int(ageDays.rounded(.down))
            switch alert {
            case .fresh: return "Fresh · \(days)d"
            case .amberNudge: return "\(days)d unchilled"
            case .swapRecommended: return "Swap or chill · \(days)d"
            case .rinseReminder: return "Rinse due"
            }
        case .pepsiZeroSugar:
            let equiv = Int(arrheniusEquiv23CDays.rounded())
            switch alert {
            case .fresh: return "Fresh · \(equiv)d eq."
            case .amberNudge: return "Taste check · \(equiv)d eq."
            case .swapRecommended: return "Swap · \(equiv)d eq."
            case .rinseReminder: return "Rinse due"
            }
        case .dietPepsi, .genericZeroSugar:
            let days = Int(ageDays.rounded(.down))
            return alert == .amberNudge ? "Check · \(days)d" : "Fresh · \(days)d"
        case .fullSugarSyrup:
            return alert == .rinseReminder ? "Cup Rinse due" : "Fresh · \(Int(ageDays.rounded(.down)))d"
        }
    }

    public mutating func advance(dtSec: UInt64, bayTempC: Float) {
        guard dtSec > 0 else { return }
        let k = Self.pepsiZeroArrheniusFactor(bayTempC: bayTempC)
        ageSec += dtSec
        idleSec += dtSec
        sinceRinseSec += dtSec
        degreeCHours += (Double(bayTempC) * Double(dtSec)) / 3_600.0
        arrheniusEquiv23CSec += Double(dtSec) * k
    }

    public mutating func recordDispense(ml: Float) {
        guard ml > 0 else { return }
        remainingMl = max(0, remainingMl - ml)
        idleSec = 0
        lineAirCleared = false
        needsPostIdlePreprime = false
    }

    public mutating func installFresh(flavor: FlavorKind, initialMl: Float = CompanionConstants.defaultBottleMl) {
        self.flavor = flavor
        self.remainingMl = initialMl > 0 ? initialMl : CompanionConstants.defaultBottleMl
        self.ageSec = 0
        self.idleSec = 0
        self.sinceRinseSec = 0
        self.arrheniusEquiv23CSec = 0
        self.degreeCHours = 0
        self.needsPostIdlePreprime = false
    }
}

/// One upright 440 mL bottle bay on Companion.
public nonisolated struct CompanionFlavor: Identifiable, Codable, Hashable, Sendable {
    public var channel: PumpChannel
    public var customName: String
    public var mixRatio: Int
    public var freshness: BottleFreshnessStatus

    public var id: UInt8 { channel.rawValue }

    public var displayName: String {
        let trimmed = customName.trimmingCharacters(in: .whitespacesAndNewlines)
        return trimmed.isEmpty ? freshness.flavor.defaultName : trimmed
    }

    public var activeChannelValue: ActiveChannel {
        channel == .b ? .flavorB : .flavorA
    }

    public init(
        channel: PumpChannel,
        customName: String = "",
        mixRatio: Int = 20,
        freshness: BottleFreshnessStatus
    ) {
        self.channel = channel
        self.customName = customName
        self.mixRatio = mixRatio
        self.freshness = freshness
    }
}

/// RGB color tuple for Swift-native cup profile swatch rendering.
public nonisolated struct CupSwatchRGB: Codable, Hashable, Sendable {
    public var r: UInt8
    public var g: UInt8
    public var b: UInt8

    public init(r: UInt8, g: UInt8, b: UInt8) {
        self.r = r
        self.g = g
        self.b = b
    }
}

public nonisolated enum VesselType: String, Codable, Hashable, Sendable {
    case opaqueTumbler = "opaque_tumbler"
    case clearPint = "clear_pint"
    case rocksGlass = "rocks_glass"

    public var label: String {
        switch self {
        case .opaqueTumbler: "Opaque Tumbler"
        case .clearPint: "Clear Pint Glass"
        case .rocksGlass: "Rocks Glass"
        }
    }
}

public nonisolated enum CupChannelPreference: String, Codable, Hashable, Sendable, CaseIterable {
    case flavorA = "A"
    case flavorB = "B"
    case activeSelection = "SCREEN_DEFAULT"

    public var label: String {
        switch self {
        case .flavorA: "Flavor A"
        case .flavorB: "Flavor B"
        case .activeSelection: "Active Selection"
        }
    }
}

/// Enrolled household vessel profile matching `companion/ai/cup_profiles.py`.
public nonisolated struct CupProfile: Identifiable, Codable, Hashable, Sendable {
    public var id: String
    public var displayName: String
    public var vesselType: VesselType
    public var tareGrams: Double
    public var capacityMl: Double
    public var rimHeightMm: Double
    public var mouthDiameterMm: Double
    public var preferredChannel: CupChannelPreference
    public var preferredFlavorName: String
    public var strengthMultiplier: Double
    public var dominantRGB: CupSwatchRGB
    public var visualDescription: String
    public var isEnrolledTare: Bool

    public init(
        id: String,
        displayName: String,
        vesselType: VesselType,
        tareGrams: Double,
        capacityMl: Double,
        rimHeightMm: Double,
        mouthDiameterMm: Double,
        preferredChannel: CupChannelPreference,
        preferredFlavorName: String,
        strengthMultiplier: Double,
        dominantRGB: CupSwatchRGB,
        visualDescription: String,
        isEnrolledTare: Bool = true
    ) {
        self.id = id
        self.displayName = displayName
        self.vesselType = vesselType
        self.tareGrams = tareGrams
        self.capacityMl = capacityMl
        self.rimHeightMm = rimHeightMm
        self.mouthDiameterMm = mouthDiameterMm
        self.preferredChannel = preferredChannel
        self.preferredFlavorName = preferredFlavorName
        self.strengthMultiplier = min(
            max(strengthMultiplier, CompanionConstants.cupMultiplierMin),
            CompanionConstants.cupMultiplierMax
        )
        self.dominantRGB = dominantRGB
        self.visualDescription = visualDescription
        self.isEnrolledTare = isEnrolledTare
    }

    public var formattedMultiplier: String {
        String(format: "%.2f×", strengthMultiplier)
    }

    public static let dereksNavyYeti20oz = CupProfile(
        id: "dereks_navy_yeti_20oz",
        displayName: "Derek’s 20 oz Navy Yeti",
        vesselType: .opaqueTumbler,
        tareGrams: 342.0,
        capacityMl: 591.0,
        rimHeightMm: 174.0,
        mouthDiameterMm: 88.0,
        preferredChannel: .flavorA,
        preferredFlavorName: "Diet Mountain Dew",
        strengthMultiplier: 1.05,
        dominantRGB: CupSwatchRGB(r: 22, g: 42, b: 78),
        visualDescription: "Opaque dark navy powder-coated 20 oz stainless tumbler with brushed steel lip."
    )

    public static let matteBlackYeti20oz = CupProfile(
        id: "matte_black_yeti_20oz",
        displayName: "Matte Black 20 oz Yeti",
        vesselType: .opaqueTumbler,
        tareGrams: 345.0,
        capacityMl: 591.0,
        rimHeightMm: 174.0,
        mouthDiameterMm: 88.0,
        preferredChannel: .activeSelection,
        preferredFlavorName: "Active Selection",
        strengthMultiplier: 1.00,
        dominantRGB: CupSwatchRGB(r: 28, g: 30, b: 33),
        visualDescription: "Opaque matte black 20 oz stainless tumbler with brushed steel rim."
    )

    public static let clearPintGlass16oz = CupProfile(
        id: "clear_pint_16oz",
        displayName: "16 oz Clear Pint Glass",
        vesselType: .clearPint,
        tareGrams: 310.0,
        capacityMl: 473.0,
        rimHeightMm: 148.0,
        mouthDiameterMm: 86.0,
        preferredChannel: .activeSelection,
        preferredFlavorName: "Active Selection",
        strengthMultiplier: 1.00,
        dominantRGB: CupSwatchRGB(r: 196, g: 214, b: 238),
        visualDescription: "Clear tapered 16 oz mixing glass."
    )

    public static let defaults: [CupProfile] = [
        .dereksNavyYeti20oz,
        .matteBlackYeti20oz,
        .clearPintGlass16oz,
    ]
}

/// Hardware privacy rail, shutter, CAM_EN activity LED, and 0 B ZDR state.
public nonisolated struct PrivacyHardwareState: Codable, Hashable, Sendable {
    public var shutterClosed: Bool
    public var cm4Powered: Bool
    public var camStreaming: Bool
    public var cloudPaused: Bool
    public var zdrZeroBytesOk: Bool
    public var ramRingCount: UInt8
    public var wakeCounter: UInt32

    public init(
        shutterClosed: Bool = false,
        cm4Powered: Bool = true,
        camStreaming: Bool = false,
        cloudPaused: Bool = false,
        zdrZeroBytesOk: Bool = true,
        ramRingCount: UInt8 = 0,
        wakeCounter: UInt32 = 0
    ) {
        self.shutterClosed = shutterClosed
        // Hardware AND gate (CM4_PWR_EN && SHUTTER_OPEN) forces 5V_CM4 = 0.0 V when shutter closed.
        self.cm4Powered = shutterClosed ? false : cm4Powered
        self.camStreaming = (shutterClosed || !self.cm4Powered) ? false : camStreaming
        self.cloudPaused = cloudPaused
        self.zdrZeroBytesOk = zdrZeroBytesOk
        self.ramRingCount = min(ramRingCount, UInt8(CompanionConstants.localRamAuditCapacity))
        self.wakeCounter = wakeCounter
    }

    public var effectiveCm4RailVolts: Double {
        (!shutterClosed && cm4Powered) ? 5.08 : 0.0
    }

    /// Unspoofable front amber LED driven directly by CAM0_EN OR CAM1_EN.
    public var camEnableLedLit: Bool {
        !shutterClosed && cm4Powered && camStreaming
    }

    /// Mode D physical button always works even with shutter closed and 5V_CM4 = 0.0 V.
    public var offlineButtonReady: Bool { true }

    /// Mode B-Basic local NAU7802 scale dosing works offline whenever tray is attached.
    public func offlineScaleReady(trayAttached: Bool) -> Bool { trayAttached }

    public var opticalDosingActive: Bool {
        !shutterClosed && cm4Powered && !cloudPaused
    }
}

/// Volatile CM4 RAM pour audit entry (last 10 pours, strictly local LAN/BLE preview, 0 B cloud).
public nonisolated struct PourAuditThumbnail: Identifiable, Codable, Hashable, Sendable {
    public var id: UUID
    public var sequenceNumber: UInt32
    public var capturedAt: Date
    public var operatingMode: OperatingMode
    public var verdict: CloudVerdict
    public var trap: TrapKind
    public var channel: ActiveChannel
    public var matchedCupId: String?
    public var matchedCupName: String?
    public var estimatedWaterMl: Double
    public var dispensedConcentrateMl: Double
    public var dHashHex: String
    public let storedInVolatileRamOnly: Bool

    public init(
        id: UUID = UUID(),
        sequenceNumber: UInt32,
        capturedAt: Date,
        operatingMode: OperatingMode,
        verdict: CloudVerdict,
        trap: TrapKind = .none,
        channel: ActiveChannel,
        matchedCupId: String? = nil,
        matchedCupName: String? = nil,
        estimatedWaterMl: Double,
        dispensedConcentrateMl: Double,
        dHashHex: String
    ) {
        self.id = id
        self.sequenceNumber = sequenceNumber
        self.capturedAt = capturedAt
        self.operatingMode = operatingMode
        self.verdict = verdict
        self.trap = trap
        self.channel = channel
        self.matchedCupId = matchedCupId
        self.matchedCupName = matchedCupName
        self.estimatedWaterMl = estimatedWaterMl
        self.dispensedConcentrateMl = dispensedConcentrateMl
        self.dHashHex = dHashHex
        self.storedInVolatileRamOnly = true
    }
}

/// Strictly read-only App Store Guideline 3.1.3(f) Magic plan and coverage status.
/// Carries zero payment URLs, zero pricing fields, and zero external purchase calls to action.
public nonisolated struct MagicPlanStatus: Codable, Hashable, Sendable {
    public nonisolated enum Tier: String, Codable, Hashable, Sendable {
        case founderEdition
        case magicActive
        case offlineFreeForever

        public var title: String {
            switch self {
            case .founderEdition: "Magic · Founder Edition"
            case .magicActive: "Magic · Active"
            case .offlineFreeForever: "Offline Mode"
            }
        }

        public var isMagicEnabled: Bool {
            self == .founderEdition || self == .magicActive
        }
    }

    public var unitSerial: String
    public var tier: Tier
    public var memberSince: Date?
    public var coverageTitle: String
    public var coverageStart: Date
    public var coverageEnd: Date
    public var years4To10FactorySwapEligible: Bool

    public init(
        unitSerial: String,
        tier: Tier,
        memberSince: Date?,
        coverageStart: Date,
        coverageEnd: Date,
        years4To10FactorySwapEligible: Bool
    ) {
        self.unitSerial = unitSerial
        self.tier = tier
        self.memberSince = memberSince
        self.coverageTitle = tier.isMagicEnabled
            ? "3-Year Full Replacement Coverage"
            : "2-Year Standard Hardware Warranty"
        self.coverageStart = coverageStart
        self.coverageEnd = coverageEnd
        self.years4To10FactorySwapEligible = years4To10FactorySwapEligible
    }

    public static let offlineCapabilities: [String] = [
        "Physical front control: tap to cycle Flavor A, Plain Water, or Flavor B; hold to pour.",
        "Countertop Scale Mode: automatic 1:19 gravimetric dosing whenever the magnetic scale tray is attached.",
        "Direct Bluetooth and Local Wi-Fi app control with bottle freshness tracking and Care workflows.",
    ]

    public static let magicCapabilities: [String] = [
        "Hands-free optical co-dispensing beside any cold carbonated faucet.",
        "Ice-void, Diet Cola foam immunity, and opaque tumbler dosing intelligence.",
        "Household Cup Profiles with automatic tare and per-cup flavor strength memory.",
        "Automatic server-side vision router improvements without reflashing the hardware.",
    ]
}

// MARK: - Atomic SettingRevision (SET_IF) Authority & Edit Sessions

/// Matches `companion_policy::SettingKey` in `safety_interlocks.h` byte-for-byte.
public nonisolated enum CompanionSettingKey: UInt8, Codable, Hashable, Sendable, CaseIterable {
    case activeChannel = 0
    case flavorKindA = 1
    case flavorKindB = 2
    case mixRatioA = 3
    case mixRatioB = 4
    case flavorNameA = 5
    case flavorNameB = 6
    case cloudPaused = 7
    case unitName = 8
    case soundVolume = 9
    case autoUpdate = 10

    public var label: String {
        switch self {
        case .activeChannel: "Active selection"
        case .flavorKindA: "Bay A flavor type"
        case .flavorKindB: "Bay B flavor type"
        case .mixRatioA: "Bay A mix ratio"
        case .mixRatioB: "Bay B mix ratio"
        case .flavorNameA: "Bay A name"
        case .flavorNameB: "Bay B name"
        case .cloudPaused: "Cloud Pause"
        case .unitName: "Machine name"
        case .soundVolume: "Sound volume"
        case .autoUpdate: "Automatic updates"
        }
    }

    public func isValidValue(_ value: CompanionSettingValue) -> Bool {
        let bytes = value.bytes
        guard bytes.count <= CompanionConstants.settingValueMax else { return false }
        switch self {
        case .activeChannel:
            return bytes.count == 1 && bytes[0] <= ActiveChannel.flavorB.rawValue
        case .flavorKindA, .flavorKindB:
            return bytes.count == 1 && bytes[0] <= FlavorKind.genericZeroSugar.rawValue
        case .mixRatioA, .mixRatioB:
            return bytes.count == 1 && (6...30).contains(bytes[0])
        case .cloudPaused, .autoUpdate:
            return bytes.count == 1 && bytes[0] <= 1
        case .soundVolume:
            return bytes.count == 1 && bytes[0] <= 100
        case .flavorNameA, .flavorNameB, .unitName:
            return !bytes.contains(0) && String(bytes: bytes, encoding: .utf8) != nil
        }
    }
}

/// Matches `companion_policy::SettingResult` in `safety_interlocks.h` byte-for-byte.
public nonisolated enum CompanionSettingResult: UInt8, Codable, Hashable, Sendable {
    case ok = 0
    case conflict = 1
    case outOfRange = 2
    case storageError = 3
    case invalidKey = 4
}

/// Fixed-cap (24 B) setting payload matching `companion_policy::SettingValue`.
public nonisolated struct CompanionSettingValue: Codable, Hashable, Sendable {
    public let bytes: [UInt8]

    public init(bytes: [UInt8]) {
        self.bytes = Array(bytes.prefix(CompanionConstants.settingValueMax))
    }

    public static func uint8(_ value: UInt8) -> CompanionSettingValue {
        CompanionSettingValue(bytes: [value])
    }

    public static func bool(_ value: Bool) -> CompanionSettingValue {
        CompanionSettingValue(bytes: [value ? 1 : 0])
    }

    public static func text(_ string: String) -> CompanionSettingValue {
        CompanionSettingValue(bytes: Array(string.utf8.prefix(CompanionConstants.settingValueMax)))
    }

    public var uint8Value: UInt8? {
        bytes.count == 1 ? bytes[0] : nil
    }

    public var boolValue: Bool? {
        guard bytes.count == 1, bytes[0] <= 1 else { return nil }
        return bytes[0] == 1
    }

    public var textValue: String {
        String(bytes: bytes, encoding: .utf8) ?? ""
    }
}

public nonisolated struct CompanionSettingSnapshot: Codable, Hashable, Sendable {
    public let key: CompanionSettingKey
    public let result: CompanionSettingResult
    public let revision: SettingRevision
    public let value: CompanionSettingValue

    public init(
        key: CompanionSettingKey,
        result: CompanionSettingResult = .ok,
        revision: SettingRevision,
        value: CompanionSettingValue
    ) {
        self.key = key
        self.result = result
        self.revision = revision
        self.value = value
    }

    public var hasUsableStamp: Bool {
        revision != 0 && key.isValidValue(value)
    }
}

/// Exact Swift mirror of `companion_policy::SettingAuthority` in `safety_interlocks.cpp`.
public nonisolated struct CompanionSettingAuthority: Sendable {
    public private(set) var bootEpoch: UInt32
    private var counters: [CompanionSettingKey: UInt32]
    private var values: [CompanionSettingKey: CompanionSettingValue]
    public private(set) var dirty: Bool

    public init(bootEpoch: UInt32 = 1) {
        self.bootEpoch = bootEpoch
        self.counters = [:]
        self.values = [:]
        self.dirty = false
        loadDefaults()
    }

    public static func makeRevision(epoch: UInt32, counter: UInt32) -> SettingRevision {
        (UInt64(epoch) << 32) | UInt64(counter)
    }

    public mutating func begin(bootEpoch: UInt32) {
        self.bootEpoch = bootEpoch
        for key in CompanionSettingKey.allCases {
            counters[key] = 1
        }
        dirty = false
    }

    public mutating func loadDefaults() {
        for key in CompanionSettingKey.allCases {
            counters[key] = 1
        }
        values[.activeChannel] = .uint8(ActiveChannel.flavorA.rawValue)
        values[.flavorKindA] = .uint8(FlavorKind.dietMountainDew.rawValue)
        values[.flavorKindB] = .uint8(FlavorKind.pepsiZeroSugar.rawValue)
        values[.mixRatioA] = .uint8(20)
        values[.mixRatioB] = .uint8(20)
        values[.flavorNameA] = .text("Diet Mtn Dew")
        values[.flavorNameB] = .text("Pepsi Zero")
        values[.cloudPaused] = .bool(false)
        values[.unitName] = .text("Companion")
        values[.soundVolume] = .uint8(50)
        values[.autoUpdate] = .bool(true)
        dirty = false
    }

    public func snapshot(
        for key: CompanionSettingKey,
        result: CompanionSettingResult = .ok
    ) -> CompanionSettingSnapshot {
        let rev = bootEpoch != 0 ? Self.makeRevision(epoch: bootEpoch, counter: counters[key] ?? 1) : 0
        return CompanionSettingSnapshot(
            key: key,
            result: result,
            revision: rev,
            value: values[key] ?? CompanionSettingValue(bytes: [])
        )
    }

    /// Atomic compare-and-set matching `SettingAuthority::setIf`.
    /// Advances revision on every accepted write, including equal bytes (ABA protection).
    public mutating func setIf(
        key: CompanionSettingKey,
        expectedRevision: SettingRevision,
        value: CompanionSettingValue
    ) -> CompanionSettingSnapshot {
        guard bootEpoch != 0 else {
            return snapshot(for: key, result: .storageError)
        }
        let liveRev = Self.makeRevision(epoch: bootEpoch, counter: counters[key] ?? 1)
        guard expectedRevision == liveRev else {
            return snapshot(for: key, result: .conflict)
        }
        guard key.isValidValue(value) else {
            return snapshot(for: key, result: .outOfRange)
        }
        values[key] = value
        counters[key] = (counters[key] ?? 1) &+ 1
        dirty = true
        return snapshot(for: key, result: .ok)
    }

    /// Local physical mutation (e.g. front button tap); advances revision so phones see Conflict.
    public mutating func setLocal(
        key: CompanionSettingKey,
        value: CompanionSettingValue
    ) -> CompanionSettingSnapshot {
        guard bootEpoch != 0 else {
            return snapshot(for: key, result: .storageError)
        }
        guard key.isValidValue(value) else {
            return snapshot(for: key, result: .outOfRange)
        }
        values[key] = value
        counters[key] = (counters[key] ?? 1) &+ 1
        dirty = true
        return snapshot(for: key, result: .ok)
    }
}

/// Per-(machine, setting) edit session kept above page presentation for `Use mine` / `Keep machine's setting`.
public nonisolated struct CompanionEditSession: Equatable, Sendable {
    public nonisolated enum Phase: Equatable, Sendable {
        case draft
        case saving
        case accepted(CompanionSettingSnapshot)
        case conflict(machine: CompanionSettingSnapshot)
        case trustNeeded
        case offlineQueued
        case unconfirmed
        case failed(String)
    }

    public let machineId: String
    public let key: CompanionSettingKey
    public var base: CompanionSettingSnapshot
    public var desired: CompanionSettingValue
    public var writeToken: UUID
    public var phase: Phase

    public init(
        machineId: String,
        base: CompanionSettingSnapshot,
        desired: CompanionSettingValue
    ) {
        self.machineId = machineId
        self.key = base.key
        self.base = base
        self.desired = desired
        self.writeToken = UUID()
        self.phase = .draft
    }

    public var hasConflict: Bool {
        if case .conflict = phase { return true }
        return false
    }

    public mutating func beginWrite() -> UUID {
        let token = UUID()
        writeToken = token
        phase = .saving
        return token
    }

    /// Applies an authoritative reply only if its token matches the newest in-flight write.
    @discardableResult
    public mutating func applyReply(_ reply: CompanionSettingSnapshot, token: UUID) -> Bool {
        guard token == writeToken else { return false }
        switch reply.result {
        case .ok:
            guard reply.hasUsableStamp else {
                phase = .failed("Machine returned an invalid setting stamp.")
                return true
            }
            base = reply
            phase = .accepted(reply)
        case .conflict:
            phase = .conflict(machine: reply)
        case .outOfRange:
            phase = .failed("The machine did not accept that value.")
        case .storageError:
            phase = .failed("The machine could not persist that setting.")
        case .invalidKey:
            phase = .failed("This setting is unsupported by the machine.")
        }
        return true
    }

    public mutating func markUnconfirmed(token: UUID) {
        guard token == writeToken else { return }
        phase = .unconfirmed
    }

    public mutating func markOfflineQueued(token: UUID) {
        guard token == writeToken else { return }
        phase = .offlineQueued
    }

    public mutating func markTrustNeeded(token: UUID) {
        guard token == writeToken else { return }
        phase = .trustNeeded
    }

    /// **Use mine:** rebases the conditional write onto the machine's newer revision
    /// without bypassing any future conflict.
    public mutating func rebaseUseMine() -> SettingRevision? {
        guard case .conflict(let machine) = phase, machine.hasUsableStamp else { return nil }
        base = machine
        phase = .draft
        return base.revision
    }

    /// **Keep machine's setting:** adopts the machine's authoritative value and clears conflict.
    public mutating func adoptMachineSetting() -> CompanionSettingSnapshot? {
        guard case .conflict(let machine) = phase else { return nil }
        base = machine
        desired = machine.value
        phase = .accepted(machine)
        return machine
    }
}

/// Machine-scoped edit store preserved across tab switches, rotations, and resizes.
@Observable
public final class CompanionEditStore {
    public nonisolated struct Key: Hashable, Sendable {
        public let machineId: String
        public let setting: CompanionSettingKey

        public init(machineId: String, setting: CompanionSettingKey) {
            self.machineId = machineId
            self.setting = setting
        }
    }

    public private(set) var sessions: [Key: CompanionEditSession] = [:]

    public init() {}

    public func session(machineId: String, setting: CompanionSettingKey) -> CompanionEditSession? {
        sessions[Key(machineId: machineId, setting: setting)]
    }

    public func upsert(_ session: CompanionEditSession) {
        sessions[Key(machineId: session.machineId, setting: session.key)] = session
    }

    public func discard(machineId: String, setting: CompanionSettingKey) {
        sessions[Key(machineId: machineId, setting: setting)] = nil
    }

    public func forget(machineId: String) {
        sessions = sessions.filter { $0.key.machineId != machineId }
    }
}

/// Trust ask state mirroring `EXPERIENCE.md` 15 s presence lease and backoff ladders.
public nonisolated struct CompanionTrustAsk: Equatable, Sendable {
    public nonisolated enum Outcome: String, Equatable, Sendable {
        case trusted
        case declined
        case timedOut
        case busy
        case unpaired
        case lostLink
        case canceled
    }

    public static let presenceLeaseSeconds: Int = 15
    public static let renewalIntervalSeconds: Int = 5
    public static let absoluteCapSeconds: Int = 60
    public static let perIdentityDeclineBackoffSec: [Int] = [30, 120, 600, 1_800]
    public static let machinePhysicalDeclineBackoffSec: [Int] = [15, 60, 300, 1_800]

    public var purpose: String
    public var askingConfirmedByDisplay: Bool
    public var remainingSeconds: Int
    public var retryAfterSeconds: Int
    public var ended: Outcome?

    public init(
        purpose: String,
        askingConfirmedByDisplay: Bool = false,
        remainingSeconds: Int = CompanionTrustAsk.presenceLeaseSeconds,
        retryAfterSeconds: Int = 0,
        ended: Outcome? = nil
    ) {
        self.purpose = purpose
        self.askingConfirmedByDisplay = askingConfirmedByDisplay
        self.remainingSeconds = remainingSeconds
        self.retryAfterSeconds = retryAfterSeconds
        self.ended = ended
    }

    public var title: String {
        switch ended {
        case nil: askingConfirmedByDisplay ? "Tap Trust on Companion" : "Requesting Trust…"
        case .trusted?: "Trusted"
        case .declined?: "Trust was declined"
        case .timedOut?: "Trust request expired"
        case .busy?: "Trust request is waiting"
        case .unpaired?: "Pair this iPhone first"
        case .lostLink?: "Connection lost"
        case .canceled?: "Trust request canceled"
        }
    }
}
