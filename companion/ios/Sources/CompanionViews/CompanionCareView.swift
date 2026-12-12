import SwiftUI

/// Care destination for `HardwareKind.companion`.
/// Every wet or physical workflow is strictly gated on direct Bluetooth proximity
/// (`transport.isBleProximityVerified`) so remote LAN/Cloud connections can never
/// initiate unattended fluid dispensing.
public struct CompanionCareView: View {
    @Bindable var machine: CompanionDemoMachine
    @State private var tapSampleMl: Double = 131.0

    public init(machine: CompanionDemoMachine) {
        self.machine = machine
    }

    private var nearMachine: Bool {
        machine.transport.isBleProximityVerified
    }

    public var body: some View {
        ZStack {
            CompanionBigBlueBackdrop()
            ScrollView {
                VStack(alignment: .leading, spacing: 20) {
                    proximityBanner
                    if let error = machine.lastCareError {
                        CompanionNotice(
                            title: "Care paused",
                            message: error,
                            icon: "exclamationmark.triangle.fill",
                            urgent: true
                        )
                    }
                    if let run = machine.activeCareRun {
                        activeRunCard(run)
                    }
                    swapAndPrimeCard
                    cupRinseCard
                    tapCalibrationCard
                    scaleCheckCard
                }
                .padding(20)
                .frame(maxWidth: 840)
                .frame(maxWidth: .infinity)
            }
        }
        .preferredColorScheme(.dark)
        .navigationTitle("Care")
    }

    @ViewBuilder
    private var proximityBanner: some View {
        if !nearMachine {
            CompanionNotice(
                title: "Bluetooth Proximity Required",
                message: "Connected over \(machine.transport.label). Stand beside Companion over Bluetooth to start Swap & Prime, Cup Rinse, Tap Calibration, or Scale Zero.",
                icon: "antenna.radiowaves.left.and.right.slash",
                urgent: true
            )
        } else {
            CompanionNotice(
                title: "One Operation at a Time",
                message: "Bluetooth proximity verified. All wet runs stay inside the independent 6.5 s hardware safety ceiling.",
                icon: "checkmark.shield"
            )
        }
    }

    private func activeRunCard(_ run: CompanionCareRun) -> some View {
        CompanionPanel(highlighted: run.active) {
            HStack {
                Label(title(for: run.kind), systemImage: run.active ? "gearshape.2.fill" : "checkmark.circle.fill")
                    .font(.headline)
                    .foregroundStyle(CompanionTheme.textPrimary)
                Spacer()
                if run.channel != .none {
                    CompanionBadgePill(run.channel.bayLabel, tint: CompanionTheme.accent)
                }
            }
            ProgressView(value: run.progress)
                .tint(CompanionTheme.accent)
            CompanionNote(run.stepSummary)
            if let note = run.completedNote {
                Text(note)
                    .font(.caption.weight(.semibold))
                    .foregroundStyle(CompanionTheme.mint)
            }
            if run.active {
                GlassEffectContainer(spacing: 10) {
                    HStack(spacing: 10) {
                        if run.kind == .cupRinse {
                            CompanionActionButton(title: "Finish Demo Rinse", primary: true) {
                                machine.completeCupRinse()
                            }
                        } else if run.kind == .swapAndPrime {
                            CompanionActionButton(title: "Confirm Bottle Seated", primary: true) {
                                let kind = run.channel == .b
                                    ? machine.flavorB.freshness.flavor
                                    : machine.flavorA.freshness.flavor
                                machine.confirmSwapAndPrime(channel: run.channel, flavor: kind)
                            }
                        }
                        CompanionActionButton(title: "Stop", primary: false) {
                            machine.abortActiveCareRun()
                        }
                    }
                }
            } else {
                CompanionActionButton(title: "Done", primary: false) {
                    machine.activeCareRun = nil
                }
            }
        }
    }

    private var swapAndPrimeCard: some View {
        CompanionPanel {
            Label("Swap & Prime Bottle", systemImage: "arrow.triangle.2.circlepath")
                .font(.headline)
                .foregroundStyle(CompanionTheme.textPrimary)
            CompanionNote(
                "Opening a 25° tilt-out bay automatically runs a 1.5 s reverse air-clear. Drop in an upright 440 mL bottle, twist-lock the dock head, and close the door for a 0.9 s quiet re-prime."
            )
            GlassEffectContainer(spacing: 10) {
                HStack(spacing: 10) {
                    CompanionActionButton(title: "Swap Bay A", primary: true) {
                        _ = machine.startSwapAndPrime(channel: .a)
                    }
                    .disabled(!nearMachine || machine.isCareLocked)

                    CompanionActionButton(title: "Swap Bay B", primary: false) {
                        _ = machine.startSwapAndPrime(channel: .b)
                    }
                    .disabled(!nearMachine || machine.isCareLocked)
                }
            }
        }
    }

    private var cupRinseCard: some View {
        CompanionPanel {
            Label("6.0 s Warm-Water Cup Rinse", systemImage: "sparkles")
                .font(.headline)
                .foregroundStyle(CompanionTheme.textPrimary)
            CompanionNote(
                "Dock the RINSE bottle with warm tap water and set a mug under the nozzle. Runs 6.0 s forward (~80 mL, >10× line volume, inside the 6.5 s hardware cap), 3.0 s watchdog settle, and 2.0 s air-clear."
            )
            GlassEffectContainer(spacing: 10) {
                HStack(spacing: 10) {
                    CompanionActionButton(title: "Rinse Bay A", primary: true) {
                        _ = machine.startCupRinse(channel: .a)
                    }
                    .disabled(!nearMachine || machine.isCareLocked)

                    CompanionActionButton(title: "Rinse Bay B", primary: false) {
                        _ = machine.startCupRinse(channel: .b)
                    }
                    .disabled(!nearMachine || machine.isCareLocked)
                }
            }
        }
    }

    private var tapCalibrationCard: some View {
        CompanionPanel {
            HStack {
                Label("3-Second Tap Calibration", systemImage: "timer")
                    .font(.headline)
                    .foregroundStyle(CompanionTheme.textPrimary)
                Spacer()
                CompanionBadgePill(
                    String(format: "%.1f mL/s", machine.calibratedTapFlowMlPerSec),
                    tint: CompanionTheme.ice
                )
            }
            CompanionNote(
                "Measures your sibling carbonated faucet flow for Sink-Side Mode A co-dispensing. Adjust measured 3-second volume below with zero typing."
            )
            Stepper(
                value: $tapSampleMl,
                in: 60.0...250.0,
                step: 1.0
            ) {
                Text(String(format: "3.0 s sample: %.0f mL (%.1f mL/s)", tapSampleMl, tapSampleMl / 3.0))
                    .font(.subheadline.monospacedDigit())
                    .foregroundStyle(CompanionTheme.textPrimary)
            }
            .tint(CompanionTheme.accent)

            CompanionActionButton(title: "Save Tap Calibration", primary: false) {
                if machine.startTapCalibration() {
                    _ = machine.applyTapCalibration(measuredMlIn3Seconds: tapSampleMl)
                }
            }
            .disabled(!nearMachine || machine.isCareLocked)
        }
    }

    private var scaleCheckCard: some View {
        CompanionPanel {
            HStack {
                Label("Scale Tray Check & Zero", systemImage: "scalemass")
                    .font(.headline)
                    .foregroundStyle(CompanionTheme.textPrimary)
                Spacer()
                CompanionBadgePill(
                    machine.trayAttached ? String(format: "%.1f g", machine.scaleMassGrams) : "Detached",
                    tint: machine.trayAttached ? CompanionTheme.mint : CompanionTheme.ice
                )
            }
            CompanionNote(machine.pogoState.label)
            CompanionActionButton(title: "Zero Empty Scale Tray", primary: false) {
                _ = machine.zeroScaleTray()
            }
            .disabled(!nearMachine || !machine.trayAttached || machine.isCareLocked)
        }
    }

    private func title(for kind: CompanionCareKind) -> String {
        switch kind {
        case .swapAndPrime: "Swap & Prime"
        case .cupRinse: "Warm-Water Cup Rinse"
        case .tapCalibration: "3-Second Tap Calibration"
        case .scaleCheck: "Scale Tray Check"
        }
    }
}
