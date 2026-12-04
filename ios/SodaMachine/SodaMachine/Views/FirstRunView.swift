import SwiftUI

// ────────────────────────────────────────────────────────────
// A device that knows no machine: find one through the system's accessory
// sheet, or open the demo. Add a machine is the same page, over the page it
// was asked from.
// ────────────────────────────────────────────────────────────

struct FirstRunView: View {
    @Environment(BLEManager.self) var ble
    @Environment(MachineDirectory.self) var directory
    @Environment(MachineAccess.self) var access

    var body: some View {
        FindYourMachine(title: "Soda Machine",
                        subtitle: "Choose your flavor images, care for your machine, and keep it up to date.",
                        other: directory.demo == nil ? ("Try the demo", { ble.addDemo() }) : nil)
            .onAppear { access.clearOutcome() }
    }
}

/// Adding a machine, over the page it was asked for from. Cancel returns to
/// that page; a machine added opens.
struct AddMachineSheet: View {
    @Environment(MachineAccess.self) var access
    @Environment(\.dismiss) private var dismiss

    var body: some View {
        FindYourMachine(title: "Add a machine", other: ("Cancel", { dismiss() }))
            .onAppear { access.clearOutcome() }
            .onChange(of: access.added) { dismiss() }
    }
}

/// Finding a machine: what the page is, the picture of where to hold the
/// device, and the button that opens Apple's sheet. Uses iOS 27.1
/// `ArrangementView` so portrait stacks the illustration over the copy and
/// actions, while landscape, iPhone Duo, and iPad split them side-by-side.
struct FindYourMachine: View {
    @Environment(MachineAccess.self) var access
    @Environment(\.dynamicTypeSize) private var typeSize
    let title: String
    var subtitle: String?
    /// The quieter way out, under the button.
    var other: (title: String, action: () -> Void)?

    var body: some View {
        Group {
            if typeSize.isAccessibilitySize {
                ScrollView {
                    VStack(spacing: 24) {
                        heading
                        HoldAtFaucet().frame(maxHeight: 220)
                        instruction
                        actions
                    }
                    .frame(maxWidth: 480)
                    .frame(maxWidth: .infinity)
                    .padding(.vertical, 24)
                }
                .contentMargins(for: .container, edges: .horizontal)
                .scrollBounceBehavior(.basedOnSize)
            } else {
                ArrangementView {
                    FindFaucetArtwork()
                        .splitArrangementLayoutRatio(
                            minHorizontal: 0.42,
                            idealHorizontal: 0.50,
                            maxHorizontal: 0.58,
                            minVertical: 0.28,
                            idealVertical: 0.42,
                            maxVertical: 0.50
                        )
                } secondary: {
                    FindFaucetCopy(
                        heading: heading,
                        instruction: instruction,
                        actions: actions
                    )
                }
                .arrangementViewStyle(.split)
                .contentMargins(for: .container)
            }
        }
        .background(BigBlueBackdrop())
        .foregroundStyle(Theme.textPrimary)
        .tint(Theme.accent)
    }

    private var heading: some View {
        VStack(spacing: 10) {
            Text(title).font(.largeTitle.weight(.semibold))
            if let subtitle {
                Text(subtitle).font(.body).foregroundStyle(Theme.textSecondary)
            }
        }
        .multilineTextAlignment(.center)
        .fixedSize(horizontal: false, vertical: true)
        .accessibilityElement(children: .combine)
        .accessibilityAddTraits(.isHeader)
    }

    private var instruction: some View {
        Text("Hold your \(UIDevice.current.model) up to the faucet display, the way you would at a card reader.")
            .font(.body)
            .multilineTextAlignment(.center)
            .fixedSize(horizontal: false, vertical: true)
    }

    private var actions: some View {
        VStack(spacing: 10) {
            AddOutcome()
            ActionButton(title: "Find your machine", working: access.opening) { access.add() }
                .disabled(access.opening)
            if let other {
                Button(other.title, action: other.action)
                    .font(.body.weight(.medium))
                    .foregroundStyle(Theme.textPrimary)
                    .buttonStyle(.glass)
                    .buttonBorderShape(.capsule)
                    .frame(minHeight: 44)
            }
        }
    }
}

private struct FindFaucetArtwork: View {
    @Environment(\.splitArrangementAxis) private var axis

    var body: some View {
        HoldAtFaucet()
            .frame(maxWidth: 560, maxHeight: axis == .horizontal ? 520 : 380)
            .frame(maxWidth: .infinity, maxHeight: .infinity)
            .padding(.vertical, axis == .horizontal ? 24 : 12)
            .padding(.trailing, axis == .horizontal ? 16 : 0)
    }
}

private struct FindFaucetCopy<Heading: View, Instruction: View, Actions: View>: View {
    @Environment(\.splitArrangementAxis) private var axis
    let heading: Heading
    let instruction: Instruction
    let actions: Actions

    var body: some View {
        VStack(spacing: 0) {
            ScrollView {
                VStack(spacing: 20) {
                    heading
                    instruction
                    if axis == .horizontal {
                        actions
                    }
                }
                .frame(maxWidth: 440)
                .frame(maxWidth: .infinity)
                .padding(.vertical, 20)
            }
            .scrollBounceBehavior(.basedOnSize)

            if axis != .horizontal {
                actions
                    .frame(maxWidth: 440)
                    .frame(maxWidth: .infinity)
                    .padding(.top, 8)
                    .padding(.bottom, 8)
            }
        }
        .padding(.leading, axis == .horizontal ? 16 : 0)
        .frame(maxWidth: .infinity, maxHeight: .infinity)
    }
}

/// What came of the last try: why Apple's sheet did not open, or what to try
/// when it came back empty.
struct AddOutcome: View {
    @Environment(MachineAccess.self) var access

    var body: some View {
        switch access.outcome {
        case .failed(let why)?:
            Text(why).font(.subheadline).foregroundStyle(Theme.textSecondary)
                .multilineTextAlignment(.center)
                .fixedSize(horizontal: false, vertical: true)
                .padding(.bottom, 8)
                .accessibilityAddTraits(.updatesFrequently)
        case .nothingAdded?:
            VStack(alignment: .leading, spacing: 8) {
                Label("Hold your \(UIDevice.current.model) right next to the faucet display", systemImage: "figure.walk")
                Label("Make sure the machine is powered on", systemImage: "power")
                Label("Try turning it off and on", systemImage: "arrow.clockwise")
            }
            .font(.subheadline).foregroundStyle(Theme.textSecondary)
            .fixedSize(horizontal: false, vertical: true)
            .padding(.bottom, 8)
            .accessibilityElement(children: .combine)
        case nil:
            EmptyView()
        }
    }
}

/// A phone held to the faucet display the way people hold one at a card
/// reader, its top corner over the display and the rest toward the hand. It is
/// an outline drawing of the faucet head, in the page's ice. The words beside it
/// say the same, so VoiceOver reads them instead.
struct HoldAtFaucet: View {
    var body: some View {
        Image("HoldAtFaucet").resizable().renderingMode(.template).scaledToFit()
            .foregroundStyle(Theme.ice)
            .frame(maxWidth: .infinity)
            .accessibilityHidden(true)
    }
}
