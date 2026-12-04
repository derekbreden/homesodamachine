import SwiftUI

// ────────────────────────────────────────────────────────────
// Trusted phones management and BLE-only factory reset.
//
// Viewing trusted phones works over any trusted link; revoking a phone,
// forgetting all phones, and factory resetting the machine require standing
// near the machine over Bluetooth.
// ────────────────────────────────────────────────────────────

struct TrustedPhonesView: View {
    @Environment(BLEManager.self) var ble
    let entry: RouteEntry

    @State private var revokingEntry: TrustedPhoneEntry?
    @State private var confirmForgetAll = false
    @State private var busy = false
    @State private var actionError: String?

    var body: some View {
        VStack(alignment: .leading, spacing: 20) {
            if ble.demoMode {
                Notice(
                    title: "Trusted phones in the demo",
                    message: "On a real machine, this lists every phone and iPad allowed to change settings and run cycles.",
                    icon: "iphone.radiowaves.left.and.right"
                )
            }

            if !ble.linked && !ble.demoMode {
                if !ble.reconnectingGrace {
                    Notice(
                        title: "Machine unavailable",
                        message: ble.hasRemoteTransport(for: ble.current)
                            ? "Can’t reach your machine right now. Check Wi-Fi or move closer."
                            : "Bring your device near the machine to view trusted phones.",
                        icon: "antenna.radiowaves.left.and.right.slash"
                    )
                }
            } else if !ble.demoMode && ble.trust != .trusted {
                VStack(alignment: .leading, spacing: 12) {
                    Notice(
                        title: "Trust required",
                        message: "Ask the machine to trust this \(BLEManager.deviceWord), then tap Trust on the machine to see trusted phones.",
                        icon: "lock"
                    )
                    if let ask = ble.trustAsk, ask.quiet, ask.reason == .anything {
                        Panel { TrustStatusView(ask: ask) }
                    } else {
                        ActionButton(title: "Ask the machine to trust this \(BLEManager.deviceWord)", primary: false) {
                            Task {
                                guard await ble.requestTrust(.anything) == .trusted else { return }
                                ble.requestTrustedPhones()
                            }
                        }
                    }
                }
            } else {
                if ble.isRemoteTransport {
                    Notice(
                        title: "Bluetooth required to manage",
                        message: "Stand near the machine over Bluetooth to manage trusted phones.",
                        icon: "wave.3.right"
                    )
                }

                if let error = actionError ?? ble.trustedPhonesError {
                    Notice(title: "Trusted phones", message: error, icon: "exclamationmark.triangle.fill")
                }

                if ble.trustedPhonesLoading && ble.trustedPhones.isEmpty {
                    HStack(spacing: 12) {
                        ProgressView()
                        Text("Loading trusted phones…").font(.subheadline).foregroundStyle(Theme.textSecondary)
                    }
                    .frame(maxWidth: .infinity, minHeight: 72)
                } else if ble.trustedPhones.isEmpty {
                    Note("No trusted phones are saved on this machine.")
                } else {
                    GroupedPanel {
                        ForEach(Array(ble.trustedPhones.enumerated()), id: \.element.id) { idx, phone in
                            if idx > 0 { RowDivider(inset: 0) }
                            phoneRow(phone)
                        }
                    }
                    Note("Removing a phone revokes its Bluetooth and remote access until it is trusted at the machine again.")
                    ActionButton(title: "Forget all trusted phones", primary: false, working: busy) {
                        confirmForgetAll = true
                    }
                    .disabled(busy || !ble.isNearMachine)
                }

                if ble.linked && !ble.trustedPhonesLoading {
                    Button("Refresh list") {
                        actionError = nil
                        ble.requestTrustedPhones()
                    }
                    .font(.subheadline.weight(.medium))
                    .foregroundStyle(Theme.textPrimary)
                    .buttonStyle(.glass)
                    .buttonBorderShape(.capsule)
                    .frame(minHeight: 44)
                }
            }
        }
        .frame(maxWidth: 560).frame(maxWidth: .infinity, alignment: .leading)
        .task(id: "\(ble.linked)-\(ble.trust?.rawValue ?? 255)-\(ble.current?.id ?? "")") {
            guard ble.demoMode || (ble.linked && ble.trust == .trusted) else { return }
            ble.requestTrustedPhones()
        }
        .confirmationDialog(
            "Remove \(revokingEntry?.displayName ?? "this phone")?",
            isPresented: Binding(get: { revokingEntry != nil }, set: { if !$0 { revokingEntry = nil } }),
            titleVisibility: .visible
        ) {
            Button("Remove", role: .destructive) {
                if let target = revokingEntry {
                    revokingEntry = nil
                    revoke(target)
                }
            }
            Button("Cancel", role: .cancel) { revokingEntry = nil }
        } message: {
            if revokingEntry?.isCurrent == true {
                Text("This \(BLEManager.deviceWord) will lose permission to change settings and connect remotely until you tap Trust on the machine again.")
            } else {
                Text("That device will need to be trusted on the machine again to make changes or connect remotely.")
            }
        }
        .confirmationDialog(
            "Forget all trusted phones?",
            isPresented: $confirmForgetAll,
            titleVisibility: .visible
        ) {
            Button("Forget all phones", role: .destructive) { revokeAll() }
            Button("Cancel", role: .cancel) {}
        } message: {
            Text("Every phone and iPad — including this \(BLEManager.deviceWord) — will lose access until trusted at the machine again.")
        }
    }

    private func phoneRow(_ phone: TrustedPhoneEntry) -> some View {
        HStack(spacing: 12) {
            Image(systemName: phone.isCurrent ? "iphone" : "iphone.gen3")
                .frame(width: 24)
                .foregroundStyle(phone.isCurrent ? Theme.accent : Theme.textSecondary)
                .accessibilityHidden(true)
            VStack(alignment: .leading, spacing: 3) {
                HStack(spacing: 8) {
                    Text(phone.displayName).font(.body.weight(.medium))
                    if phone.isCurrent {
                        Text("This \(BLEManager.deviceWord)")
                            .font(.caption.weight(.semibold))
                            .foregroundStyle(Theme.accent)
                    }
                }
                Text(phone.hasKey ? "Bluetooth & remote" : "Bluetooth only")
                    .font(.caption)
                    .foregroundStyle(Theme.textSecondary)
            }
            Spacer(minLength: 8)
            Button {
                revokingEntry = phone
            } label: {
                Image(systemName: "trash")
                    .frame(width: 44, height: 44)
            }
            .buttonStyle(BigBlueRowButtonStyle())
            .foregroundStyle(ble.isNearMachine ? Theme.error : Theme.textSecondary.opacity(0.4))
            .disabled(busy || !ble.isNearMachine)
            .accessibilityLabel("Remove \(phone.displayName)")
        }
        .padding(.horizontal, 6)
        .padding(.vertical, 10)
    }

    private func revoke(_ entry: TrustedPhoneEntry) {
        guard ble.isNearMachine, !busy else { return }
        busy = true
        actionError = nil
        Task {
            defer { busy = false }
            let reply = await ble.revokeTrustedPhone(entry)
            if reply?.ok == true {
                if !entry.isCurrent {
                    ble.requestTrustedPhones()
                }
            } else {
                actionError = "Couldn’t remove \(entry.displayName). Move closer over Bluetooth and try again."
            }
        }
    }

    private func revokeAll() {
        guard ble.isNearMachine, !busy else { return }
        busy = true
        actionError = nil
        Task {
            defer { busy = false }
            let reply = await ble.revokeAllTrustedPhones()
            if reply?.ok == true {
                ble.trustedPhones = []
            } else {
                actionError = "Couldn’t forget trusted phones. Move closer over Bluetooth and try again."
            }
        }
    }
}

struct FactoryResetView: View {
    @Environment(BLEManager.self) var ble
    @Environment(Navigator.self) var nav
    let entry: RouteEntry

    @State private var confirmingStep = false
    @State private var confirmationText = ""
    @State private var resetting = false
    @State private var resetError: String?

    private var phraseMatches: Bool {
        confirmationText.trimmingCharacters(in: .whitespacesAndNewlines).uppercased() == "RESET"
    }

    var body: some View {
        VStack(alignment: .leading, spacing: 20) {
            Notice(
                title: "Erase all machine settings",
                message: "Factory reset erases Wi-Fi credentials, all trusted phones, custom flavor names and logos, mix ratios, sound and machine settings, and the cloud link. The machine restarts as new.",
                icon: "exclamationmark.triangle.fill",
                urgent: true
            )

            if ble.demoMode {
                Note("Factory reset runs only on a real machine.")
            } else if !ble.linked {
                if !ble.reconnectingGrace {
                    Notice(
                        title: "Machine unavailable",
                        message: ble.hasRemoteTransport(for: ble.current)
                            ? "Can’t reach your machine right now. Stand near the machine over Bluetooth to factory reset it."
                            : "Bring your device near the machine over Bluetooth to factory reset it.",
                        icon: "antenna.radiowaves.left.and.right.slash"
                    )
                }
            } else if ble.isRemoteTransport {
                Notice(
                    title: "Move closer to reset",
                    message: "Stand near the machine over Bluetooth to factory reset it.",
                    icon: "wave.3.right"
                )
            }

            if let resetError {
                Notice(title: "Couldn’t reset machine", message: resetError, icon: "exclamationmark.circle", urgent: true)
            }

            if !confirmingStep {
                ActionButton(title: "Continue to factory reset…", primary: false) {
                    resetError = nil
                    confirmationText = ""
                    confirmingStep = true
                }
                .disabled(ble.demoMode || !ble.isNearMachine || resetting)
            } else {
                Panel {
                    Text("Confirm factory reset").font(.headline)
                    Note("Type RESET below to permanently erase this machine and disconnect every phone.")
                    TextField("RESET", text: $confirmationText, prompt: Text("Type RESET to confirm"))
                        .textInputAutocapitalization(.characters)
                        .autocorrectionDisabled()
                        .padding(14)
                        .background(Theme.fieldSurface, in: RoundedRectangle(cornerRadius: 12, style: .continuous))
                        .overlay(
                            RoundedRectangle(cornerRadius: 12, style: .continuous)
                                .strokeBorder(Theme.cardStroke, lineWidth: 1)
                        )
                        .disabled(resetting)
                    GlassEffectContainer(spacing: 12) {
                        VStack(spacing: 12) {
                            Button {
                                performReset()
                            } label: {
                                ZStack {
                                    Text("Factory reset machine").opacity(resetting ? 0 : 1)
                                    if resetting { ProgressView().tint(Theme.onAccent) }
                                }
                                .font(.body.weight(.semibold))
                                .frame(maxWidth: .infinity, minHeight: 30)
                                .foregroundStyle(Theme.onAccent)
                            }
                            .buttonStyle(.glassProminent)
                            .tint(Theme.error)
                            .buttonBorderShape(.roundedRectangle(radius: 14))
                            .controlSize(.large)
                            .disabled(!phraseMatches || !ble.isNearMachine || resetting)
                            Button("Cancel") {
                                confirmingStep = false
                                confirmationText = ""
                            }
                            .font(.subheadline.weight(.medium))
                            .foregroundStyle(Theme.textPrimary)
                            .buttonStyle(.glass)
                            .buttonBorderShape(.capsule)
                            .frame(minHeight: 44)
                            .disabled(resetting)
                        }
                    }
                }
            }
        }
        .frame(maxWidth: 560).frame(maxWidth: .infinity, alignment: .leading)
    }

    private func performReset() {
        guard !ble.demoMode, ble.isNearMachine, phraseMatches, !resetting else { return }
        resetting = true
        resetError = nil
        Task {
            defer { resetting = false }
            let ok = await ble.sendFactoryReset()
            if ok {
                nav.finish(entry)
            } else {
                resetError = "Stand near the machine over Bluetooth and make sure this \(BLEManager.deviceWord) is trusted, then try again."
            }
        }
    }
}
