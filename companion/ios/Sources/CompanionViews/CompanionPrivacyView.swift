import SwiftUI

/// Settings -> Camera & Privacy view for `HardwareKind.companion`.
/// Displays live physical shutter & 5V_CM4 rail state, unspoofable CAM0/1_EN
/// Activity LED status, 0 B Cloud ZDR verification, honest optical baffle scope,
/// BLE/LAN local-RAM last-10-pours audit thumbnails, wake counter, and one-tap Cloud Pause.
public struct CompanionPrivacyView: View {
    @Bindable var machine: CompanionDemoMachine

    public init(machine: CompanionDemoMachine) {
        self.machine = machine
    }

    public var body: some View {
        ZStack {
            CompanionBigBlueBackdrop()
            ScrollView {
                VStack(alignment: .leading, spacing: 20) {
                    hardwareShutterCard
                    zdrVerificationCard
                    cloudPauseControl
                    localRamAuditSection
                    honestBaffleCard
                }
                .padding(20)
                .frame(maxWidth: 840)
                .frame(maxWidth: .infinity)
            }
        }
        .preferredColorScheme(.dark)
        .navigationTitle("Camera & Privacy")
    }

    private var hardwareShutterCard: some View {
        CompanionPanel(highlighted: machine.privacy.shutterClosed) {
            HStack {
                Label("Physical Privacy Shutter", systemImage: machine.privacy.shutterClosed ? "eye.slash.fill" : "eye")
                    .font(.headline)
                    .foregroundStyle(CompanionTheme.textPrimary)
                Spacer()
                CompanionBadgePill(
                    machine.privacy.shutterClosed ? "Closed · Orange Flag" : "Open",
                    tint: machine.privacy.shutterClosed ? CompanionTheme.accent : CompanionTheme.mint
                )
            }

            statusRow(
                label: "5V_CM4 Vision Rail",
                value: String(format: "%.2f V (%@)", machine.privacy.effectiveCm4RailVolts, machine.privacy.cm4Powered ? "Powered" : "Hardware Cut")
            )
            statusRow(
                label: "CAM0/1_EN Activity LED",
                value: machine.privacy.shutterClosed
                    ? "Dead-Off (Shutter Cut)"
                    : (machine.privacy.camEnableLedLit ? "Amber ON (Streaming)" : "OFF (Idle)")
            )
            statusRow(
                label: "CM4 Hardware Wake Counter",
                value: "\(machine.privacy.wakeCounter) wakes"
            )
            statusRow(
                label: "Offline Button & Scale Mode",
                value: "Always Active"
            )
        }
    }

    private var zdrVerificationCard: some View {
        CompanionPanel {
            HStack {
                Label("0 B Cloud Zero-Data-Retention", systemImage: "lock.shield.fill")
                    .font(.headline)
                    .foregroundStyle(CompanionTheme.textPrimary)
                Spacer()
                CompanionBadgePill(
                    machine.privacy.zdrZeroBytesOk ? "0 B Verified" : "Check Status",
                    tint: CompanionTheme.mint
                )
            }
            CompanionNote(
                "Zero images are written to cloud object storage, zero frames are used for model training, and zero microphone audio ever leaves the unit (local RAM FFT only)."
            )
        }
    }

    private var cloudPauseControl: some View {
        VStack(alignment: .leading, spacing: 12) {
            CompanionSectionTitle("One-Tap Cloud Pause")
            CompanionPanel {
                Toggle(isOn: Binding(
                    get: { machine.privacy.cloudPaused },
                    set: { _ = machine.setCloudPaused($0) }
                )) {
                    VStack(alignment: .leading, spacing: 4) {
                        Text("Pause Cloud Vision")
                            .font(.body.weight(.semibold))
                            .foregroundStyle(CompanionTheme.textPrimary)
                        Text("Cuts CM4_PWR_EN without touching the physical shutter. Offline button hold and Countertop Scale Mode stay active.")
                            .font(.caption)
                            .foregroundStyle(CompanionTheme.textSecondary)
                    }
                }
                .tint(CompanionTheme.accent)
            }

            if let session = machine.editStore.session(machineId: machine.machineId, setting: .cloudPaused),
               case .conflict(let snap) = session.phase {
                let stateText = snap.value.boolValue == true ? "Cloud Pause on" : "Cloud Pause off"
                CompanionSettingConflictCard(
                    settingTitle: "Cloud Pause",
                    machineSummary: stateText,
                    useMine: { _ = machine.resolveConflictUseMine(for: .cloudPaused) },
                    keepMachine: { _ = machine.resolveConflictKeepMachine(for: .cloudPaused) }
                )
            }
        }
    }

    private var localRamAuditSection: some View {
        VStack(alignment: .leading, spacing: 12) {
            HStack {
                CompanionSectionTitle("Local-RAM Last 10 Pours")
                CompanionBadgePill(
                    "\(machine.visibleLocalThumbnails.count) / 10 in RAM",
                    tint: CompanionTheme.ice
                )
            }

            if machine.privacy.shutterClosed {
                CompanionNotice(
                    title: "Volatile RAM Cleared",
                    message: "Closing the physical privacy shutter cut 5V_CM4 to 0.0 V, clearing the local volatile RAM ring buffer.",
                    icon: "memorychip"
                )
            } else if !machine.transport.canReadLocalRamThumbnails {
                CompanionNotice(
                    title: "Local Network or Bluetooth Required",
                    message: "Pour verification thumbnails never pass through cloud storage. Connect over home Wi-Fi or Bluetooth to inspect the last 10 volatile RAM frames.",
                    icon: "wifi.slash"
                )
            } else if machine.visibleLocalThumbnails.isEmpty {
                CompanionPanel {
                    CompanionNote("No pours captured in volatile RAM since last wake.")
                }
            } else {
                VStack(spacing: 10) {
                    ForEach(machine.visibleLocalThumbnails) { item in
                        CompanionPanel {
                            HStack {
                                Text("Pour #\(item.sequenceNumber)")
                                    .font(.subheadline.weight(.semibold).monospacedDigit())
                                    .foregroundStyle(CompanionTheme.textPrimary)
                                Spacer()
                                CompanionBadgePill(
                                    item.verdict.label,
                                    tint: item.verdict == .authorizePour ? CompanionTheme.mint : CompanionTheme.accent
                                )
                            }
                            Text(thumbnailDetail(item))
                                .font(.caption)
                                .foregroundStyle(CompanionTheme.textSecondary)
                            HStack {
                                Text("Volatile CM4 RAM · dHash \(item.dHashHex.prefix(8))")
                                    .font(.caption2.monospaced())
                                    .foregroundStyle(CompanionTheme.textSecondary.opacity(0.85))
                                Spacer()
                                Text(item.capturedAt, style: .relative)
                                    .font(.caption2)
                                    .foregroundStyle(CompanionTheme.textSecondary)
                            }
                        }
                    }
                }
            }
        }
    }

    private var honestBaffleCard: some View {
        CompanionPanel {
            Label("Honest Optical Baffle Scope", systemImage: "viewfinder")
                .font(.headline)
                .foregroundStyle(CompanionTheme.textPrimary)
            CompanionNote(
                "Matte-black baffles lock Cam 1 (Z = 272.0 mm) strictly below 30° and Cam 2 (Z = 267.4 mm) strictly below 25° downward, physically excluding 100% of standing adult faces at every distance and terminating on the counter at 471–573 mm (562 mm as-built rim). Hands, cups, an adult leaning deeply over the sink bowl, or a young child on a step-stool right at the sink edge can enter the lower cone while pouring."
            )
        }
    }

    private func statusRow(label: String, value: String) -> some View {
        HStack {
            Text(label)
                .font(.subheadline)
                .foregroundStyle(CompanionTheme.textSecondary)
            Spacer()
            Text(value)
                .font(.subheadline.weight(.semibold).monospacedDigit())
                .foregroundStyle(CompanionTheme.textPrimary)
        }
    }

    private func thumbnailDetail(_ item: PourAuditThumbnail) -> String {
        if item.trap != .none {
            return "\(item.operatingMode.label) · Blocked trap: \(item.trap.label) · 0.00 mL dispensed."
        }
        let cupPart = item.matchedCupName.map { "\($0) · " } ?? ""
        return String(
            format: "%@%@ · %.0f mL water -> %.2f mL concentrate",
            cupPart,
            item.operatingMode.label,
            item.estimatedWaterMl,
            item.dispensedConcentrateMl
        )
    }
}
