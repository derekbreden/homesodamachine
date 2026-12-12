import SwiftUI

/// Settings -> Magic Plan view for `HardwareKind.companion`.
/// Strictly App Store Guideline 3.1.3(f) compliant: 100% read-only status,
/// hardware replacement coverage dates, and Offline capability breakdown.
/// Displays read-only registration status with zero external actions or commercial offers.
public struct CompanionMagicPlanView: View {
    let status: MagicPlanStatus

    public init(status: MagicPlanStatus) {
        self.status = status
    }

    public var body: some View {
        ZStack {
            CompanionBigBlueBackdrop()
            ScrollView {
                VStack(alignment: .leading, spacing: 20) {
                    planStatusCard
                    hardwareCoverageCard
                    offlineCapabilitiesCard
                    magicCapabilitiesCard
                }
                .padding(20)
                .frame(maxWidth: 840)
                .frame(maxWidth: .infinity)
            }
        }
        .preferredColorScheme(.dark)
        .navigationTitle("Magic Plan")
    }

    private var planStatusCard: some View {
        CompanionPanel(highlighted: status.tier.isMagicEnabled) {
            HStack {
                Label(status.tier.title, systemImage: status.tier.isMagicEnabled ? "sparkles" : "bolt.horizontal.circle")
                    .font(.headline)
                    .foregroundStyle(CompanionTheme.textPrimary)
                Spacer()
                CompanionBadgePill(
                    status.tier.isMagicEnabled ? "Active" : "Offline Only",
                    tint: status.tier.isMagicEnabled ? CompanionTheme.mint : CompanionTheme.ice
                )
            }

            infoRow("Unit Serial", value: status.unitSerial)
            if let since = status.memberSince {
                infoRow("Active Since", value: since.formatted(date: .abbreviated, time: .omitted))
            }
            CompanionNote(
                "Plan status is synced automatically from your Companion hardware registration. This screen is read-only."
            )
        }
    }

    private var hardwareCoverageCard: some View {
        VStack(alignment: .leading, spacing: 12) {
            CompanionSectionTitle("Hardware Coverage")
            CompanionPanel {
                Label(status.coverageTitle, systemImage: "checkmark.seal.fill")
                    .font(.headline)
                    .foregroundStyle(CompanionTheme.textPrimary)
                infoRow("Coverage Start", value: status.coverageStart.formatted(date: .abbreviated, time: .omitted))
                infoRow("Coverage Through", value: status.coverageEnd.formatted(date: .abbreviated, time: .omitted))
                infoRow(
                    "Years 4–10 Factory Swap",
                    value: status.years4To10FactorySwapEligible ? "Eligible (Flat-Rate Swap)" : "Standard Service"
                )
            }
        }
    }

    private var offlineCapabilitiesCard: some View {
        VStack(alignment: .leading, spacing: 12) {
            CompanionSectionTitle("Offline Forever (Always Included)")
            CompanionPanel {
                ForEach(MagicPlanStatus.offlineCapabilities, id: \.self) { item in
                    HStack(alignment: .top, spacing: 10) {
                        Image(systemName: "checkmark.circle.fill")
                            .foregroundStyle(CompanionTheme.mint)
                        Text(item)
                            .font(.subheadline)
                            .foregroundStyle(CompanionTheme.textPrimary)
                    }
                }
            }
        }
    }

    private var magicCapabilitiesCard: some View {
        VStack(alignment: .leading, spacing: 12) {
            CompanionSectionTitle("Magic Optical Features")
            CompanionPanel {
                ForEach(MagicPlanStatus.magicCapabilities, id: \.self) { item in
                    HStack(alignment: .top, spacing: 10) {
                        Image(systemName: status.tier.isMagicEnabled ? "sparkles" : "circle.dashed")
                            .foregroundStyle(status.tier.isMagicEnabled ? CompanionTheme.accent : CompanionTheme.textSecondary)
                        Text(item)
                            .font(.subheadline)
                            .foregroundStyle(CompanionTheme.textSecondary)
                    }
                }
            }
        }
    }

    private func infoRow(_ label: String, value: String) -> some View {
        HStack {
            Text(label)
                .font(.subheadline)
                .foregroundStyle(CompanionTheme.textSecondary)
            Spacer()
            Text(value)
                .font(.subheadline.weight(.semibold))
                .foregroundStyle(CompanionTheme.textPrimary)
        }
    }
}
