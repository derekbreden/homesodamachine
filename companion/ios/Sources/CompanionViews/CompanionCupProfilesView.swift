import SwiftUI

/// Settings / Machine -> Cup Profiles view for `HardwareKind.companion`.
/// Manages enrolled household vessels (e.g., Derek's 20 oz Navy Yeti -> Diet Mountain Dew
/// 1.05x, 342 g tare) with portrait-first zero-typing controls.
public struct CompanionCupProfilesView: View {
    @Bindable var machine: CompanionDemoMachine

    public init(machine: CompanionDemoMachine) {
        self.machine = machine
    }

    public var body: some View {
        ZStack {
            CompanionBigBlueBackdrop()
            ScrollView {
                VStack(alignment: .leading, spacing: 20) {
                    CompanionNotice(
                        title: "Opaque Tumbler Safety Gate",
                        message: "Enrolled cups carry their exact empty tare weight and strength multiplier. Novel unfingerprinted opaque tumblers always ask for one-tap confirmation rather than blind-dosing.",
                        icon: "cup.and.saucer.fill"
                    )

                    CompanionSectionTitle("Recognized Household Cups")

                    ForEach(machine.cupProfiles) { cup in
                        cupCard(cup)
                    }
                }
                .padding(20)
                .frame(maxWidth: 840)
                .frame(maxWidth: .infinity)
            }
        }
        .preferredColorScheme(.dark)
        .navigationTitle("Cup Profiles")
    }

    private func cupCard(_ cup: CupProfile) -> some View {
        CompanionPanel {
            HStack(spacing: 12) {
                Circle()
                    .fill(Color(
                        red: Double(cup.dominantRGB.r) / 255.0,
                        green: Double(cup.dominantRGB.g) / 255.0,
                        blue: Double(cup.dominantRGB.b) / 255.0
                    ))
                    .frame(width: 34, height: 34)
                    .overlay(Circle().strokeBorder(CompanionTheme.ice.opacity(0.4), lineWidth: 1))

                VStack(alignment: .leading, spacing: 3) {
                    Text(cup.displayName)
                        .font(.headline)
                        .foregroundStyle(CompanionTheme.textPrimary)
                    Text("\(cup.vesselType.label) · \(Int(cup.capacityMl)) mL · \(Int(cup.rimHeightMm)) mm tall")
                        .font(.caption)
                        .foregroundStyle(CompanionTheme.textSecondary)
                }
                Spacer()
                CompanionBadgePill(cup.formattedMultiplier, tint: CompanionTheme.accent)
            }

            HStack(spacing: 14) {
                Label("\(Int(cup.tareGrams)) g tare", systemImage: "scalemass")
                Label("Ø\(Int(cup.mouthDiameterMm)) mm rim", systemImage: "circle.dashed")
                Spacer()
            }
            .font(.caption)
            .foregroundStyle(CompanionTheme.textSecondary)

            Picker("Preferred Flavor", selection: Binding(
                get: { cup.preferredChannel },
                set: { next in
                    var updated = cup
                    updated.preferredChannel = next
                    updated.preferredFlavorName = flavorLabel(for: next)
                    machine.updateCupProfile(updated)
                }
            )) {
                ForEach(CupChannelPreference.allCases, id: \.self) { pref in
                    Text(flavorLabel(for: pref)).tag(pref)
                }
            }
            .pickerStyle(.segmented)

            HStack {
                Text("Strength Multiplier")
                    .font(.subheadline)
                    .foregroundStyle(CompanionTheme.textSecondary)
                Spacer()
                GlassEffectContainer(spacing: 8) {
                    HStack(spacing: 8) {
                        Button {
                            adjustMultiplier(cup, delta: -0.05)
                        } label: {
                            Image(systemName: "minus")
                                .frame(width: 34, height: 30)
                        }
                        .buttonStyle(.glass)

                        Text(cup.formattedMultiplier)
                            .font(.subheadline.weight(.semibold).monospacedDigit())
                            .foregroundStyle(CompanionTheme.textPrimary)
                            .frame(minWidth: 52)

                        Button {
                            adjustMultiplier(cup, delta: 0.05)
                        } label: {
                            Image(systemName: "plus")
                                .frame(width: 34, height: 30)
                        }
                        .buttonStyle(.glass)
                    }
                    .buttonBorderShape(.capsule)
                }
            }

            if machine.trayAttached && machine.transport.isBleProximityVerified {
                CompanionActionButton(
                    title: String(format: "Capture Empty Tare from Scale (%.0f g)", machine.scaleMassGrams),
                    primary: false
                ) {
                    guard machine.scaleMassGrams >= 40.0 else { return }
                    var updated = cup
                    updated.tareGrams = machine.scaleMassGrams.rounded()
                    updated.isEnrolledTare = true
                    machine.updateCupProfile(updated)
                }
            }
        }
    }

    private func adjustMultiplier(_ cup: CupProfile, delta: Double) {
        var updated = cup
        let stepped = ((cup.strengthMultiplier + delta) * 20.0).rounded() / 20.0
        updated.strengthMultiplier = min(
            max(stepped, CompanionConstants.cupMultiplierMin),
            CompanionConstants.cupMultiplierMax
        )
        machine.updateCupProfile(updated)
    }

    private func flavorLabel(for pref: CupChannelPreference) -> String {
        switch pref {
        case .flavorA: machine.flavorA.displayName
        case .flavorB: machine.flavorB.displayName
        case .activeSelection: "Active Selection"
        }
    }
}
