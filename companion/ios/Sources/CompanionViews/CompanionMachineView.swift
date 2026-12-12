import SwiftUI

/// Machine overview for `HardwareKind.companion` inside the existing Machine tab.
/// Shows both upright 440 mL bottles, Arrhenius freshness badges, active flavor vs
/// Plain Water bypass parity, magnetic Scale Tray state, privacy shutter banner,
/// and quick household Cup Profiles.
public struct CompanionMachineView: View {
    @Bindable var machine: CompanionDemoMachine
    public var onSelectFlavor: ((PumpChannel) -> Void)?
    public var onOpenCupProfiles: (() -> Void)?
    public var onOpenPrivacy: (() -> Void)?
    public var onOpenHistory: (() -> Void)?

    public init(
        machine: CompanionDemoMachine,
        onSelectFlavor: ((PumpChannel) -> Void)? = nil,
        onOpenCupProfiles: (() -> Void)? = nil,
        onOpenPrivacy: (() -> Void)? = nil,
        onOpenHistory: (() -> Void)? = nil
    ) {
        self.machine = machine
        self.onSelectFlavor = onSelectFlavor
        self.onOpenCupProfiles = onOpenCupProfiles
        self.onOpenPrivacy = onOpenPrivacy
        self.onOpenHistory = onOpenHistory
    }

    public var body: some View {
        ZStack {
            CompanionBigBlueBackdrop()
            ScrollView {
                VStack(alignment: .leading, spacing: 20) {
                    statusBanners
                    hardwareSummaryStrip
                    activeChannelControl
                    conflictSectionIfNeeded
                    bottleCardsSection
                    quickCupProfilesSection
                    historyRow
                }
                .padding(20)
                .frame(maxWidth: 840)
                .frame(maxWidth: .infinity)
            }
            if let ask = machine.trustAsk {
                CompanionTrustOverlay(
                    ask: ask,
                    onRetry: { machine.trustAsk?.ended = nil },
                    onCancel: { machine.trustAsk = nil }
                )
            }
        }
        .preferredColorScheme(.dark)
        .navigationTitle(machine.unitName)
    }

    @ViewBuilder
    private var statusBanners: some View {
        if machine.isDemo {
            CompanionNotice(
                title: "Companion Demo · Unit \(machine.unitSerial)",
                message: "Simulated ESP32-S3 telemetry, Arrhenius freshness, and atomic SET_IF settings. Nothing reaches hardware.",
                icon: "play.rectangle"
            )
        }
        if machine.privacy.shutterClosed {
            CompanionNotice(
                title: "Physical Privacy Shutter Closed",
                message: "Both lenses are mechanically blocked and 5V_CM4 is hardware-cut to 0.0 V. Offline button pouring and Countertop Scale Mode remain active.",
                icon: "eye.slash.fill",
                urgent: true
            )
        } else if machine.privacy.cloudPaused {
            CompanionNotice(
                title: "Cloud Pause Active",
                message: "Optical co-dispensing is paused. Offline button hold and Countertop Scale Mode continue working.",
                icon: "pause.circle.fill"
            )
        }
    }

    private var hardwareSummaryStrip: some View {
        CompanionPanel {
            HStack(spacing: 10) {
                CompanionBadgePill(
                    machine.trayAttached
                        ? String(format: "Scale Tray · %.0f g", machine.scaleMassGrams)
                        : "Sink-Side · Tray Detached",
                    icon: machine.trayAttached ? "scalemass.fill" : "drop.triangle",
                    tint: machine.trayAttached ? CompanionTheme.mint : CompanionTheme.ice
                )
                Spacer(minLength: 8)
                CompanionBadgePill(
                    machine.operatingMode.label,
                    icon: "sparkles",
                    tint: CompanionTheme.accent
                )
            }
            HStack(spacing: 16) {
                Label(
                    String(format: "Bay %.1f °C", machine.bayTempC),
                    systemImage: "thermometer.medium"
                )
                Label(
                    machine.trayAttached ? "3.3 V Pogo Live" : "0.000 V Dead-Rail",
                    systemImage: "bolt.shield"
                )
                Spacer()
                Text(machine.transport.label)
                    .font(.caption.weight(.medium))
            }
            .font(.caption)
            .foregroundStyle(CompanionTheme.textSecondary)
        }
    }

    private var activeChannelControl: some View {
        VStack(alignment: .leading, spacing: 10) {
            CompanionSectionTitle("On Tap · Mirrors Front Button")
            CompanionPanel(highlighted: machine.activeChannel.isPlainWaterBypass) {
                GlassEffectContainer(spacing: 8) {
                    HStack(spacing: 8) {
                        channelButton(.flavorA, title: machine.flavorA.displayName, icon: "drop.fill")
                        channelButton(.plainWater, title: "Plain Water", icon: "water.waves")
                        channelButton(.flavorB, title: machine.flavorB.displayName, icon: "drop.fill")
                    }
                }
                CompanionNote(
                    machine.activeChannel.isPlainWaterBypass
                        ? "Plain Water bypass active: 0.00 mL concentrate guaranteed across all modes."
                        : "Ready to dose \(activeFlavorLabel) at 1:\(activeFlavorRatio). Tap Plain Water anytime for unflavored sparkling water."
                )
            }
        }
    }

    private func channelButton(_ channel: ActiveChannel, title: String, icon: String) -> some View {
        let selected = machine.activeChannel == channel
        return Group {
            if selected {
                Button {
                    _ = machine.submitEdit(key: .activeChannel, desired: .uint8(channel.rawValue))
                } label: {
                    channelButtonLabel(title: title, icon: icon, selected: true)
                }
                .buttonStyle(.glassProminent)
                .tint(CompanionTheme.accent)
            } else {
                Button {
                    _ = machine.submitEdit(key: .activeChannel, desired: .uint8(channel.rawValue))
                } label: {
                    channelButtonLabel(title: title, icon: icon, selected: false)
                }
                .buttonStyle(.glass)
            }
        }
        .buttonBorderShape(.roundedRectangle(radius: 12))
    }

    private func channelButtonLabel(title: String, icon: String, selected: Bool) -> some View {
        VStack(spacing: 4) {
            Image(systemName: icon)
                .font(.caption.weight(.semibold))
            Text(title)
                .font(.caption.weight(.semibold))
                .lineLimit(1)
                .minimumScaleFactor(0.8)
        }
        .frame(maxWidth: .infinity, minHeight: 42)
        .foregroundStyle(selected ? CompanionTheme.onAccent : CompanionTheme.textPrimary)
    }

    @ViewBuilder
    private var conflictSectionIfNeeded: some View {
        if let session = machine.editStore.session(machineId: machine.machineId, setting: .activeChannel),
           case .conflict(let machineSnap) = session.phase {
            let currentLabel = machineSnap.value.uint8Value
                .flatMap(ActiveChannel.init(rawValue:))?.shortLabel ?? "a newer selection"
            CompanionSettingConflictCard(
                settingTitle: "Active selection",
                machineSummary: currentLabel,
                useMine: { _ = machine.resolveConflictUseMine(for: .activeChannel) },
                keepMachine: { _ = machine.resolveConflictKeepMachine(for: .activeChannel) }
            )
        }
    }

    private var bottleCardsSection: some View {
        VStack(alignment: .leading, spacing: 12) {
            CompanionSectionTitle("Upright 440 mL Bottle Bays")
            LazyVGrid(
                columns: [GridItem(.flexible(), spacing: 12), GridItem(.flexible())],
                spacing: 12
            ) {
                bottleCard(machine.flavorA, isSelected: machine.activeChannel == .flavorA)
                bottleCard(machine.flavorB, isSelected: machine.activeChannel == .flavorB)
            }
        }
    }

    private func bottleCard(_ flavor: CompanionFlavor, isSelected: Bool) -> some View {
        Button {
            onSelectFlavor?(flavor.channel)
        } label: {
            CompanionPanel(highlighted: isSelected) {
                HStack {
                    Text(flavor.channel.bayLabel)
                        .font(.caption.weight(.semibold))
                        .foregroundStyle(CompanionTheme.textSecondary)
                    Spacer()
                    if isSelected {
                        CompanionBadgePill("Active", tint: CompanionTheme.accent)
                    } else if machine.activeChannel.isPlainWaterBypass {
                        CompanionBadgePill("Bypassed", tint: CompanionTheme.ice)
                    }
                }

                Text(flavor.displayName)
                    .font(.headline)
                    .foregroundStyle(CompanionTheme.textPrimary)
                    .lineLimit(2)

                VStack(alignment: .leading, spacing: 6) {
                    HStack {
                        Text("\(Int(flavor.freshness.remainingMl.rounded())) mL")
                            .font(.subheadline.weight(.semibold).monospacedDigit())
                            .foregroundStyle(CompanionTheme.textPrimary)
                        Spacer()
                        Text("\(flavor.freshness.remainingPct)%")
                            .font(.caption.monospacedDigit())
                            .foregroundStyle(
                                flavor.freshness.lowBottle ? CompanionTheme.accent : CompanionTheme.textSecondary
                            )
                    }
                    ProgressView(value: Double(flavor.freshness.remainingPct), total: 100.0)
                        .tint(flavor.freshness.lowBottle ? CompanionTheme.accent : CompanionTheme.ice)
                }

                CompanionBadgePill(
                    flavor.freshness.badgeSummary,
                    icon: freshnessIcon(flavor.freshness.alert),
                    tint: freshnessTint(flavor.freshness.alert)
                )

                Text(flavor.freshness.doorClosed ? "Door closed · 1:\(flavor.mixRatio)" : "Door open · Air-cleared")
                    .font(.caption)
                    .foregroundStyle(CompanionTheme.textSecondary)
            }
        }
        .buttonStyle(.plain)
    }

    private var quickCupProfilesSection: some View {
        VStack(alignment: .leading, spacing: 12) {
            HStack {
                CompanionSectionTitle("Quick Cup Profiles")
                Button("Manage") { onOpenCupProfiles?() }
                    .font(.subheadline.weight(.semibold))
                    .foregroundStyle(CompanionTheme.accent)
            }
            CompanionPanel {
                ForEach(machine.cupProfiles.prefix(2)) { cup in
                    HStack(spacing: 12) {
                        Circle()
                            .fill(Color(
                                red: Double(cup.dominantRGB.r) / 255.0,
                                green: Double(cup.dominantRGB.g) / 255.0,
                                blue: Double(cup.dominantRGB.b) / 255.0
                            ))
                            .frame(width: 28, height: 28)
                            .overlay(Circle().strokeBorder(CompanionTheme.ice.opacity(0.35), lineWidth: 1))
                        VStack(alignment: .leading, spacing: 2) {
                            Text(cup.displayName)
                                .font(.subheadline.weight(.semibold))
                                .foregroundStyle(CompanionTheme.textPrimary)
                            Text("\(cup.preferredFlavorName) · \(cup.formattedMultiplier) · \(Int(cup.tareGrams)) g tare")
                                .font(.caption)
                                .foregroundStyle(CompanionTheme.textSecondary)
                        }
                        Spacer()
                    }
                }
            }
        }
    }

    private var historyRow: some View {
        CompanionPanel {
            Button { onOpenHistory?() } label: {
                HStack(spacing: 12) {
                    Image(systemName: "clock.arrow.circlepath")
                        .foregroundStyle(CompanionTheme.textSecondary)
                    Text("Pour History")
                        .font(.body.weight(.medium))
                        .foregroundStyle(CompanionTheme.textPrimary)
                    Spacer()
                    Image(systemName: "chevron.right")
                        .font(.caption.weight(.semibold))
                        .foregroundStyle(CompanionTheme.textSecondary)
                }
            }
            .buttonStyle(.plain)
        }
    }

    private var activeFlavorLabel: String {
        machine.activeChannel == .flavorB ? machine.flavorB.displayName : machine.flavorA.displayName
    }

    private var activeFlavorRatio: Int {
        machine.activeChannel == .flavorB ? machine.flavorB.mixRatio : machine.flavorA.mixRatio
    }

    private func freshnessIcon(_ alert: FreshnessAlert) -> String {
        switch alert {
        case .fresh: "checkmark.circle.fill"
        case .amberNudge: "clock.badge.exclamationmark"
        case .swapRecommended: "arrow.triangle.2.circlepath"
        case .rinseReminder: "drop.degreesign"
        }
    }

    private func freshnessTint(_ alert: FreshnessAlert) -> Color {
        switch alert {
        case .fresh: CompanionTheme.mint
        case .amberNudge: CompanionTheme.accent
        case .swapRecommended: CompanionTheme.error
        case .rinseReminder: CompanionTheme.accent
        }
    }
}
