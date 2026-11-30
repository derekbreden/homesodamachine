import SwiftUI

// ────────────────────────────────────────────────────────────
// The machine: its two flavors, and how it is doing.
//
// Everything here is what the machine last said. A reading carries the moment
// it was read, and one the phone is no longer hearing shows that moment. A
// reading the machine has not given shows as unknown.
// ────────────────────────────────────────────────────────────

extension BLEManager {
    /// Changes can reach the machine: it is in range and its faucet carries
    /// the bridge. The demo is always reachable.
    var canChange: Bool { demoMode || (linked && bridgeReady) }

    var appliance: ApplianceState { current?.appliance ?? ApplianceState() }

    /// A status read in the last ten seconds, from a machine the phone hears.
    var statusIsLive: Bool {
        guard let at = appliance.status?.at else { return false }
        return (demoMode || linked) && Date().timeIntervalSince(at) < 10
    }
}

extension BridgeError {
    var message: String { message(remoteCapable: false) }

    func message(remoteCapable: Bool) -> String {
        switch self {
        case .refused: "The machine turned that down."
        case .linkDown: "The faucet can’t reach the rest of the machine right now."
        case .busy: "The machine is busy. Try again in a moment."
        case .noAnswer: "The machine didn’t answer. Check it, then try again."
        case .needsUpdate: "Update the machine’s software to do this from the app."
        case .offline: remoteCapable
            ? "Can’t reach your machine right now. Check Wi-Fi or move closer."
            : "Bring your device near the machine."
        case .rejected: "The machine turned that down."
        case .untrusted: "Nothing changed."
        case .proximityRequired: "Stand near the machine over Bluetooth to start this."
        }
    }
}

/// The machine's readings while this page is up, and nothing while it is not.
struct StatusPolling: ViewModifier {
    @Environment(BLEManager.self) var ble
    @Environment(Navigator.self) var nav
    let visible: Bool

    func body(content: Content) -> some View {
        let machine = visible && !nav.managing && ble.canChange ? ble.current?.id : nil
        content.task(id: machine) {
            guard machine != nil else { return }
            while !Task.isCancelled {
                await ble.readStatus()
                let countdown = nav.top == nil && ble.appliance.status?.value.coolingState == .startupWait
                try? await Task.sleep(for: .seconds(countdown ? 1 : 3))
            }
        }
    }
}

struct MachineHomeView: View {
    @Environment(BLEManager.self) var ble
    @Environment(Navigator.self) var nav
    @Environment(\.dynamicTypeSize) private var typeSize
    let width: CGFloat
    let height: CGFloat

    var body: some View {
        let compact = !typeSize.isAccessibilitySize && (height < 520 || (width >= 360 && width < 552 && height < 740))
        VStack(alignment: .leading, spacing: 20) {
            MachineNotices()
            if width >= 760 && !typeSize.isAccessibilitySize {
                HStack(alignment: .top, spacing: 24) {
                    flavorPair(compact: compact, artHeight: 200).frame(maxWidth: .infinity)
                    VStack(spacing: 12) {
                        MachineCoolingButton()
                        history
                    }.frame(width: min(280, width * 0.34))
                }
            } else {
                MachineCoolingButton()
                flavorPair(compact: compact, artHeight: 152)
                history
            }
        }
        .modifier(StatusPolling(visible: nav.tab == .machine && nav.top == nil))
    }

    private var history: some View {
        GroupedPanel {
            SettingsRow(title: "History", icon: "clock.arrow.circlepath") { nav.push(.history) }
        }
    }

    private func flavorPair(compact: Bool, artHeight: CGFloat) -> some View {
        VStack(alignment: .leading, spacing: 12) {
            SectionTitle("Flavors")
            LazyVGrid(columns: typeSize.isAccessibilitySize ? [GridItem(.flexible())]
                                                            : [GridItem(.flexible(), spacing: 12), GridItem(.flexible())],
                      spacing: 12) {
                FlavorCard(channel: 0, compact: compact, artHeight: artHeight)
                FlavorCard(channel: 1, compact: compact, artHeight: artHeight)
            }
        }
    }
}

/// What stands between someone and the machine right now, above everything else.
struct MachineNotices: View {
    @Environment(BLEManager.self) var ble
    @Environment(Navigator.self) var nav
    @State private var adding = false

    var body: some View {
        if ble.demoMode {
            VStack(spacing: 12) {
                Notice(title: "This is the demo",
                       message: "Its readings and runs are simulated. Nothing here reaches a machine.",
                       icon: "play.rectangle")
                ActionButton(title: "Add your machine", primary: false) { adding = true }
                    .disabled(nav.locked)
            }
            .sheet(isPresented: $adding) { AddMachineSheet() }
        }
        if ble.connectionState == .bluetoothOff && !ble.demoMode {
            Notice(title: "Turn on Bluetooth", message: "Bluetooth connects this device to your machine.",
                   icon: "antenna.radiowaves.left.and.right.slash")
        } else if !ble.linked && !ble.reconnectingGrace && !ble.demoMode && ble.appliance.status != nil {
            Notice(title: "Last known readings",
                   message: LanTransportDecision.offlineNoticeMessage(
                       hasLanCredential: ble.hasLanCredential(for: ble.current),
                       hasCloudCredential: ble.hasCloudCredential(for: ble.current),
                       localWifiEnabled: ble.lanCredentials.localWifiEnabled
                   ))
        }
        if ble.linked && ble.bridgeMissing {
            VStack(spacing: 12) {
                Notice(title: "Update your machine",
                       message: "Its software can’t share readings or take changes from this app yet.",
                       icon: "arrow.down.circle")
                ActionButton(title: "Software Update", primary: false) { nav.push(.update) }
            }
        }
        if let ask = ble.trustAsk, ask.quiet, ask.reason == .anything {
            Panel { TrustStatusView(ask: ask) }
        } else if ble.trustGrantedAt != nil {
            Notice(title: "Trusted", message: "This \(BLEManager.deviceWord) can change settings and run cycles.", icon: "checkmark.circle")
        }
        if let s = ble.appliance.status?.value {
            // What the machine's own glasses say now: a reading the phone is still hearing.
            if ble.statusIsLive, let title = s.machineNotice.title, let message = s.machineNotice.message {
                Notice(title: title, message: message, icon: s.machineNotice.icon, urgent: s.machineNotice.urgent)
                if s.machineNotice == .leak || s.machineNotice == .refillLeak {
                    LeakProtectionActions()
                }
            }
            if s.gasAlarm {
                Notice(title: "Gas alarm",
                       message: "Check the machine now. Filling, cleaning and flavor injection are unavailable.",
                       icon: "exclamationmark.triangle.fill", urgent: true)
            }
            if ble.statusIsLive, let p = ble.appliance.protection?.value, p.foamStatus == .degraded {
                Notice(title: "Cold-core insulation degraded",
                       message: "The cold core is warming faster than its dry baseline. Check for moisture or condensation around the core.",
                       icon: "snowflake")
            }
            if s.simulated || ble.appliance.protection?.value.simulated == true {
                Notice(title: "Simulated readings",
                       message: "The machine’s console is supplying these readings, not its sensors.",
                       icon: "wrench.and.screwdriver")
            }
        }
    }
}

/// Direct Silence / Reset controls for latched sump leaks and unexplained-refill lockouts,
/// available over BLE, local Wi-Fi, or Cloud from anywhere.
struct LeakProtectionActions: View {
    @Environment(BLEManager.self) var ble
    @State private var busyAction: LeakClearAction?
    @State private var feedback: String?

    private var status: MachineStatus? { ble.appliance.status?.value }
    private var protection: ProtectionStatus? { ble.appliance.protection?.value }
    private var sumpLatched: Bool {
        status?.machineNotice == .leak || protection?.leakLatched == true
    }
    private var refillLocked: Bool {
        status?.machineNotice == .refillLeak || protection?.refillLocked == true
    }
    private var silenced: Bool { protection?.leakSilenced == true }
    private var wetNow: Bool { protection.map { !$0.leakLiveDry } ?? false }

    var body: some View {
        if sumpLatched || refillLocked {
            VStack(alignment: .leading, spacing: 10) {
                if sumpLatched {
                    HStack(spacing: 12) {
                        ActionButton(
                            title: silenced ? "Alarm silenced" : "Silence alarm",
                            primary: !silenced,
                            working: busyAction == .silence
                        ) { send(.silence) }
                        .disabled(busyAction != nil || silenced || !ble.canChange)

                        ActionButton(
                            title: "Reset leak alert",
                            primary: false,
                            working: busyAction == .clearSump
                        ) { send(.clearSump) }
                        .disabled(busyAction != nil || wetNow || !ble.canChange)
                    }
                    if wetNow {
                        Note("The sump sensor still reads wet. Dry the base before resetting.")
                    }
                }
                if refillLocked {
                    ActionButton(
                        title: "Reset refill lockout",
                        primary: !sumpLatched,
                        working: busyAction == .clearRefill
                    ) { send(.clearRefill) }
                    .disabled(busyAction != nil || !ble.canChange)
                }
                if let feedback {
                    Note(feedback)
                }
            }
        }
    }

    private func send(_ action: LeakClearAction) {
        guard busyAction == nil else { return }
        busyAction = action
        feedback = nil
        Task {
            let result = await ble.sendLeakClear(action)
            busyAction = nil
            switch result {
            case .success:
                if action == .clearSump && ble.appliance.protection?.value.leakLatched == true {
                    feedback = "Still wet — dry the sump before resetting."
                }
            case .failure(let err):
                feedback = err.message(remoteCapable: ble.hasRemoteTransport(for: ble.current))
            }
        }
    }
}

struct FlavorCard: View {
    @Environment(BLEManager.self) var ble
    @Environment(Navigator.self) var nav
    let channel: Int
    let compact: Bool
    let artHeight: CGFloat

    private var state: ApplianceState { ble.appliance }
    private var active: Bool { state.selection?.value.channel == channel }
    private var level: Int? { state.status?.value.level(channel) }
    private var ratioText: String { state.ratio(channel).map { "1:\($0)" } ?? "—" }
    private var levelText: String { level.map(LevelGauge.word) ?? "—" }
    private var art: Int { ble.flavorArt.art.indices.contains(channel) ? ble.flavorArt.art[channel] : channel }
    private var label: String { ble.flavorDisplayName(channel: channel) }

    var body: some View {
        Button { nav.push(.flavor(channel)) } label: {
            Group {
                if compact {
                    HStack(spacing: 12) {
                        FlavorArtView(art: art, height: 110)
                        VStack(alignment: .leading, spacing: 10) {
                            HStack(spacing: 4) {
                                Text(label).font(.headline).lineLimit(1)
                                Spacer(minLength: 0)
                                Image(systemName: "chevron.right").font(.caption.weight(.semibold))
                            }
                            Text(ratioText).font(.title3.weight(.medium).monospacedDigit())
                            LevelGauge(level: level)
                            Text(level == nil ? (active ? "On tap" : "Unknown") : "\(levelText)\(active ? " · On tap" : "")")
                                .font(.caption).foregroundStyle(active ? Theme.accent : Theme.textSecondary)
                        }
                    }
                } else {
                    VStack(alignment: .leading, spacing: 14) {
                        HStack {
                            Text(label).font(.subheadline.weight(.semibold)).lineLimit(1)
                            Spacer(minLength: 2)
                            Image(systemName: "chevron.right").font(.caption.weight(.semibold))
                        }
                        FlavorArtView(art: art, height: artHeight).frame(maxWidth: .infinity).padding(.vertical, 4)
                        HStack {
                            if active {
                                Label("On tap", systemImage: "checkmark.circle.fill")
                                    .font(.caption2.weight(.medium)).foregroundStyle(Theme.accent)
                            }
                            Spacer(minLength: 0)
                            Text(ratioText).font(.subheadline.weight(.medium).monospacedDigit())
                        }
                        LevelGauge(level: level)
                        HStack {
                            Text("Reservoir").font(.caption).foregroundStyle(Theme.textSecondary)
                            Spacer(minLength: 2)
                            Text(levelText).font(.caption.weight(.medium))
                        }
                    }
                }
            }
            .padding(16).frame(maxWidth: .infinity, alignment: .leading)
            .background(Theme.surface, in: RoundedRectangle(cornerRadius: 18))
            .overlay(RoundedRectangle(cornerRadius: 18)
                .strokeBorder(active ? Theme.accent.opacity(0.7) : Theme.ice.opacity(0.08), lineWidth: active ? 1.25 : 0.5))
            .contentShape(Rectangle())
        }
        .buttonStyle(.plain)
        .accessibilityElement(children: .combine)
        .accessibilityLabel("\(label)\(active ? ", on tap" : ""), ratio \(ratioText), reservoir \(levelText)")
    }
}

extension MachineStatus {
    /// Where the carbonator's water is, by its notice, its two reeds, and its refill.
    var waterDescription: String {
        if let water = machineNotice.water { return water }
        switch RefillState(rawValue: refillState) {
        case .filling: return "Refilling with water"
        case .queued: return "Refill waiting"
        case .timeout: return "Refill stopped · check the water supply"
        case .fault: return "Water level fault"
        case .idle, nil: break
        }
        guard levelsRead else { return "Water level unknown" }
        if carbonatorHighReed { return "Water level high" }
        if carbonatorLowReed { return "Water level low" }
        return "Water level normal"
    }
}

// ── One flavor ──────────────────────────────────────────────────────────

/// Mix changes are applied by the root-owned synchronizer; controls stay
/// together while permission, connection and save outcomes appear below them.
struct FlavorDetailView: View {
    @Environment(BLEManager.self) var ble
    @Environment(Navigator.self) var nav
    @Environment(MixController.self) var mix
    @Environment(\.dynamicTypeSize) private var typeSize
    let channel: Int
    let width: CGFloat
    let entry: RouteEntry
    @State private var selecting = false
    @State private var selectionProblem: String?
    @State private var selectionConflict: SettingSnapshot?

    private var ratio: Int? { mix.value(channel: channel) }
    private var pending: MixChanges.Pending? { mix.pending(channel: channel) }
    private var confirmed: Int? { ble.settingSnapshot(.ratio(channel: channel))?.byte }
    private var active: Bool { ble.appliance.selection?.value.channel == channel }
    private var art: Int { ble.flavorArt.art.indices.contains(channel) ? ble.flavorArt.art[channel] : channel }

    private var mixHeader: String {
        if ble.current?.settingStorageProblem == true { return "Not kept" }
        guard let pending else { return ratio == nil ? "Waiting" : (ble.canChange ? "Saved" : "Last saved") }
        return pending.phase == .queued || pending.phase == .saving ? "Saving…" : "Not saved"
    }

    var body: some View {
        let wide = width >= 600 && !typeSize.isAccessibilitySize
        FlexibleColumns(wide: wide, spacing: 24) {
            VStack(spacing: 12) {
                if wide {
                    FlavorArtView(art: art, height: 240)
                    Button("Change image") { nav.push(.images(channel)) }.font(.subheadline.weight(.medium)).frame(minHeight: 44)
                } else {
                    HStack(spacing: 20) {
                        FlavorArtView(art: art, height: 132)
                        VStack(alignment: .leading, spacing: 12) {
                            Text("Display image").font(.headline)
                            Note("Shown on both machine displays.")
                            Button("Change image") { nav.push(.images(channel)) }.font(.subheadline.weight(.medium)).frame(minHeight: 44)
                        }
                    }.frame(maxWidth: .infinity, alignment: .leading)
                }
            }.frame(maxWidth: .infinity)
        } right: {
            VStack(alignment: .leading, spacing: 16) {
                Panel {
                    HStack {
                        Text("Mix ratio").font(.headline)
                        Spacer()
                        Label(mixHeader,
                              systemImage: pending == nil && ble.current?.settingStorageProblem != true ? "checkmark.circle" : "exclamationmark.circle.fill")
                            .font(.caption.weight(.medium))
                            .foregroundStyle(pending == nil && ble.current?.settingStorageProblem != true ? Theme.textSecondary : Theme.accent)
                    }
                    HStack(alignment: .top, spacing: 10) {
                        VStack(spacing: 8) {
                            Button { if let ratio { mix.changed(channel: channel, to: max(6, ratio - 1)) } } label: {
                                Image(systemName: "minus").frame(width: 44, height: 44)
                                    .background(Theme.ice.opacity(0.10), in: Circle())
                            }.accessibilityLabel("Stronger mix").disabled(ratio == 6)
                            Text("More flavor").font(.caption).foregroundStyle(Theme.textSecondary)
                        }.frame(maxWidth: .infinity)
                        Text(ratio.map { "1:\($0)" } ?? "—")
                            .font(.largeTitle.weight(.medium).monospacedDigit())
                            .frame(maxWidth: .infinity, minHeight: 44)
                            .accessibilityLabel(ratio.map { "1 to \($0)" } ?? "Mix unavailable")
                        VStack(spacing: 8) {
                            Button { if let ratio { mix.changed(channel: channel, to: min(24, ratio + 1)) } } label: {
                                Image(systemName: "plus").frame(width: 44, height: 44)
                                    .background(Theme.ice.opacity(0.10), in: Circle())
                            }.accessibilityLabel("Lighter mix").disabled(ratio == 24)
                            Text("Lighter").font(.caption).foregroundStyle(Theme.textSecondary)
                        }.frame(maxWidth: .infinity)
                    }
                    .padding(.vertical, 8).disabled(!mix.canEdit(channel: channel))
                    Text("1:6–1:24 · Match your concentrate bottle.")
                        .font(.caption).foregroundStyle(Theme.textSecondary)
                    Divider().overlay(Theme.ice.opacity(0.15))
                    MixOutcome(channel: channel)
                }
                if active {
                    Label(confirmed.map { ble.canChange ? "On tap · machine pours 1:\($0)" : "Last known on tap · 1:\($0)" } ?? "On tap at the faucet", systemImage: "checkmark.circle.fill")
                        .font(.subheadline).foregroundStyle(Theme.accent).padding(.vertical, 4)
                } else {
                    ActionButton(title: selecting ? "Waiting for saved mix…" : "Use at faucet", working: selecting) { use() }
                        .disabled(!ble.canChange || selecting || ratio == nil || pending?.phase == .conflict)
                }
                if let selectionProblem {
                    Notice(title: selectionConflict == nil ? "Couldn’t put this flavor on tap" : "Flavor on tap changed elsewhere", message: selectionProblem, icon: "exclamationmark.triangle.fill")
                    if selectionConflict != nil {
                        HStack(spacing: 20) {
                            Button("Use this flavor") { use(expected: ble.settingSnapshot(.selection)) }
                            Button("Keep machine’s choice") { self.selectionProblem = nil; selectionConflict = nil }
                        }.frame(minHeight: 44)
                    }
                }
                if !ble.flavorNamesUnavailable {
                    let customName = ble.flavorCustomName(channel: channel)
                    GroupedPanel {
                        SettingsRow(
                            title: "Name",
                            detail: customName.isEmpty ? "Optional" : customName,
                            icon: "tag"
                        ) { nav.push(.flavorName(channel)) }
                    }
                }
                VStack(alignment: .leading, spacing: 12) {
                    SectionTitle("Care")
                    HStack(spacing: 12) {
                        ActionButton(title: "Fill", primary: false) { nav.push(.fill(channel)) }
                        ActionButton(title: "Clean", primary: false) { nav.push(.clean(channel)) }
                        ActionButton(title: "Prime", primary: false) { nav.push(.prime(channel)) }
                    }
                }.padding(.top, 8)
            }.frame(maxWidth: .infinity)
        }
        .modifier(StatusPolling(visible: nav.top == entry))
    }

    private func use(expected: SettingSnapshot? = nil) {
        guard let machine = ble.current?.id, let base = expected ?? ble.settingSnapshot(.selection) else { return }
        selecting = true
        selectionProblem = nil
        selectionConflict = nil
        Task {
            defer { selecting = false }
            guard await mix.flush(channel: channel), ble.current?.id == machine else {
                selectionProblem = "The mix needs to be saved first. Its status appears above."; return
            }
            guard await ble.ensureTrusted(.flavor, channel: channel), ble.current?.id == machine else { return }
            switch await ble.writeSetting(.selection, expected: base.revision, value: Data([UInt8(channel)])) {
            case .accepted: break
            case .conflict(let current):
                selectionConflict = current
                selectionProblem = "The machine is now using \(ble.flavorDisplayName(channel: current.byte ?? 0)). Choose whether to replace it."
            case .failure(let failure): selectionProblem = failure.message
            }
        }
    }
}

/// Optional per-channel flavor label. Clearing it reverts to "Flavor 1" / "Flavor 2".
struct FlavorNameView: View {
    @Environment(BLEManager.self) var ble
    @Environment(Navigator.self) var nav
    @Environment(EditSessions.self) var edits
    @Environment(SettingWriter.self) var writer
    let channel: Int
    let entry: RouteEntry
    @FocusState private var focused: Bool
    @State private var submittedToken: UUID?
    @State private var submittedValue: String?

    private var settingKey: SettingKey { .flavorName(channel: channel) }
    private var key: EditKey? { ble.current.map { EditKey(machine: $0.id, field: .flavorName(channel: channel)) } }
    private var snapshot: SettingSnapshot? { ble.settingSnapshot(settingKey) }
    private var standing: String {
        snapshot.flatMap { String(data: $0.value, encoding: .utf8) }?
            .trimmingCharacters(in: .whitespacesAndNewlines) ?? ""
    }
    private var text: Binding<String> {
        Binding(get: {
            writer.commit(settingKey).flatMap { String(data: $0.desired, encoding: .utf8) }
                ?? key.flatMap { edits.draft($0) }
                ?? standing
        }, set: { value in
            if let key { edits.capture(snapshot, for: key); edits.setDraft(value, for: key) }
        })
    }
    private var trimmed: String { text.wrappedValue.trimmingCharacters(in: .whitespacesAndNewlines) }
    private var waiting: Bool { writer.commit(settingKey) != nil }
    private var conflict: Bool { key.flatMap(edits.base).map { base in snapshot.map { base.revision != $0.revision } ?? false } ?? false }
    private var accepted: UUID? { ble.current.flatMap { writer.accepted[FormSettingID(machine: $0.id, setting: settingKey)] } }

    var body: some View {
        VStack(alignment: .leading, spacing: 20) {
            if ble.flavorNamesUnavailable {
                Notice(
                    title: "Flavor names unavailable",
                    message: "Update the machine’s software to set custom flavor names.",
                    icon: "arrow.down.circle"
                )
            }
            TextField("Name", text: text, prompt: Text("Flavor \(channel + 1) (optional)"))
                .textInputAutocapitalization(.words).autocorrectionDisabled()
                .submitLabel(.done).focused($focused).onSubmit(save)
                .padding(16).background(Theme.surface, in: RoundedRectangle(cornerRadius: 12))
                .disabled(waiting || snapshot == nil || ble.flavorNamesUnavailable)
            Note("Optional. Leave blank to show Flavor \(channel + 1).")
            if trimmed.utf8.count > 20 { Note("This name is too long. Try a shorter name.") }
            if snapshot == nil && !ble.flavorNamesUnavailable {
                Note(ble.hasRemoteTransport(for: ble.current)
                     ? "Can’t reach your machine right now. Check Wi-Fi or move closer."
                     : "Connect to the machine to read its saved flavor name.")
            }
            FormSaveOutcome(setting: settingKey, discard: { if let key { edits.discard(key) } }, submitted: { token in
                submittedToken = token
                submittedValue = text.wrappedValue
            })
            if !waiting && !ble.flavorNamesUnavailable {
                if let key, let base = edits.base(key), let current = snapshot, current.revision != base.revision {
                    DraftSettingConflict(setting: settingKey, base: base, desired: Data(trimmed.utf8), keepMachine: { edits.discard(key) }, submitted: { token in
                        submittedToken = token; submittedValue = text.wrappedValue
                    })
                }
                if !conflict {
                    ActionButton(title: trimmed.isEmpty && !standing.isEmpty ? "Clear name" : "Save name") { save() }
                        .disabled(snapshot == nil || trimmed.utf8.count > 20 || trimmed == standing)
                }
                if !conflict && key.flatMap({ edits.draft($0, as: String.self) }) != nil {
                    Button("Discard changes") { if let key { edits.discard(key) } }.frame(minHeight: 44)
                }
            }
        }
        .frame(maxWidth: 460).frame(maxWidth: .infinity)
        .onAppear { focused = true }
        .task(id: ble.canChange) { if ble.canChange && !ble.flavorNamesUnavailable { _ = await ble.readSetting(settingKey) } }
        .onChange(of: accepted) { _, token in
            guard let token, token == submittedToken, nav.isOpen(entry), let key, let value = submittedValue else { return }
            edits.settle(key, saved: value)
            nav.finish(entry)
        }
    }

    private func save() {
        guard let key, let base = edits.base(key) ?? snapshot, trimmed.utf8.count <= 20, trimmed != standing else { return }
        focused = false
        submittedValue = text.wrappedValue
        submittedToken = writer.submit(settingKey, base: base, desired: Data(trimmed.utf8))
    }
}

struct MixOutcome: View {
    @Environment(BLEManager.self) var ble
    @Environment(MixController.self) var mix
    let channel: Int

    var body: some View {
        VStack(alignment: .leading, spacing: 12) {
            if let pending = mix.pending(channel: channel) {
                if let ask = ble.trustAsk, ask.quiet, ask.reason == .ratio, ask.channel == channel {
                    TrustStatusView(ask: ask, offersClose: false) { mix.retry(channel: channel) }
                } else if let outcome = pending.trustEnd, pending.requiresTrustRetry == true {
                    KeptTrustOutcome(outcome: outcome, retryAt: pending.trustRetryAt) { mix.retry(channel: channel) }
                } else if pending.phase == .conflict {
                    Label(pending.conflictFromUncertainty == true ? "Save not confirmed" : "Changed from another device", systemImage: "exclamationmark.triangle.fill").font(.headline)
                    Text("Machine: 1:\(ble.settingSnapshot(.ratio(channel: channel))?.byte ?? pending.elsewhere?.byte ?? 0) · Yours: 1:\(pending.desired)")
                        .font(.subheadline.monospacedDigit())
                    HStack(spacing: 24) {
                        Button("Use mine") { mix.useMine(channel: channel) }
                        Button("Keep machine’s mix") { mix.keepTheirs(channel: channel) }
                    }.frame(minHeight: 44)
                } else if ble.reconnectingGrace && (!ble.canChange || pending.phase == .held) {
                    HStack { ProgressView(); Text("Reconnecting…").font(.subheadline.weight(.semibold)) }
                    Note("Your mix is kept here. It sends automatically when the machine reconnects.")
                } else if !ble.canChange || pending.phase == .held {
                    let remote = ble.hasRemoteTransport(for: ble.current)
                    let offlineTitle = ble.connectionState == .bluetoothOff
                        ? "Not sent · Bluetooth is off"
                        : (remote ? "Not sent · offline" : "Not sent · out of range")
                    Label(offlineTitle, systemImage: "antenna.radiowaves.left.and.right.slash").font(.headline)
                    Note(ble.connectionState == .bluetoothOff ? "Turn on Bluetooth. Your mix sends automatically when the machine reconnects." : "Your mix is kept here. It sends automatically when the machine reconnects.")
                } else if pending.phase == .waitingForTrust {
                    Label("Trust needed to save", systemImage: "exclamationmark.triangle.fill").font(.headline)
                    Note("Your mix is kept here. Ask the machine to trust this \(BLEManager.deviceWord).")
                    Button("Ask for Trust") { mix.retry(channel: channel) }.frame(minHeight: 44)
                } else if pending.phase == .uncertain || pending.phase == .failed || pending.phase == .unsupported {
                    Label(pending.phase == .uncertain ? "Save not confirmed" : "Couldn’t save mix", systemImage: "exclamationmark.triangle.fill").font(.headline)
                    Note(pending.problem ?? mix.status(channel: channel))
                    Button("Try again") { mix.retry(channel: channel) }.frame(minHeight: 44)
                } else {
                    HStack { ProgressView(); Text("Saving…").font(.subheadline.weight(.semibold)) }
                    Note(ble.settingSnapshot(.ratio(channel: channel))?.byte.map { "The machine currently pours 1:\($0)." } ?? "Waiting for the machine.")
                }
                if pending.phase != .saving && pending.phase != .conflict {
                    Button(pending.phase == .uncertain ? "Stop retrying" : "Discard changes") {
                        if ble.trustAsk?.reason == .ratio { ble.withdrawTrustAsk() }
                        mix.discard(channel: channel)
                    }.font(.subheadline.weight(.medium)).frame(minHeight: 44)
                }
            } else if ble.current?.settingStorageProblem == true {
                Notice(title: "The machine couldn’t keep its settings", message: "Its current settings still apply, but may not survive a restart. The machine will try saving them again.", icon: "exclamationmark.triangle.fill")
            } else if let ratio = mix.value(channel: channel) {
                Text("1 part concentrate · \(ratio) parts water").font(.subheadline).foregroundStyle(Theme.textSecondary)
            } else {
                Note(mix.status(channel: channel))
            }
            if let problem = mix.changes.persistenceProblem { Note(problem) }
        }
        .frame(maxWidth: .infinity, minHeight: 44, alignment: .topLeading)
        .accessibilityElement(children: .contain)
    }
}
