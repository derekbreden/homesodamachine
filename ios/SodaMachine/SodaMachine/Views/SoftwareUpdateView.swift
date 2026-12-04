import SwiftUI

// ────────────────────────────────────────────────────────────
// Whether this machine runs what is published, and the one button that makes
// it so.
//
// When the machine is on Wi-Fi and supports direct OTA, Update now tells the
// machine to download, verify and install directly from homesodamachine.com
// while showing live progress without locking navigation or keeping the phone
// nearby. Otherwise it automatically falls back to the phone-relayed flow.
// ────────────────────────────────────────────────────────────

struct SoftwareUpdateView: View {
    @Environment(BLEManager.self) var ble
    @Environment(Navigator.self) var nav
    @Environment(FirmwareCatalog.self) var catalog
    @Environment(SettingWriter.self) var writer
    let entry: RouteEntry
    @State private var checking = false
    @State private var directOtaStarted = false
    @State private var sawDirectOtaActive = false
    @State private var directOtaDismissedFailure = false

    private var model: MachineModel { ble.current?.model ?? .unknown }
    private var published: [FirmwareImage] { catalog.manifest?.images(for: model) ?? [] }
    private var assessment: UpdateAssessment {
        UpdateAssessment(published: published, versions: ble.machineVersions, model: model)
    }
    private var settling: Bool { ble.otaSettlingSince != nil }

    private var showingDirectOta: Bool {
        guard !ble.demoMode else { return false }
        if let status = ble.directOtaStatus {
            if status.isActive { return true }
            if status.phase == .failed && !directOtaDismissedFailure { return true }
            if status.phase == .done && directOtaStarted { return true }
        }
        return directOtaStarted
    }

    private var directOtaPollActive: Bool {
        !ble.demoMode && ble.linked && showingDirectOta && ble.directOtaStatus?.phase != .failed
    }

    var body: some View {
        VStack(alignment: .center, spacing: 24) {
            Image(systemName: icon)
                .font(.system(size: 56, weight: .light)).foregroundStyle(Theme.accent).padding(.top, 24)
                .accessibilityHidden(true)
            content
            if !ble.demoMode && ble.otaProgress == nil {
                autoUpdateSection
            }
        }
        .multilineTextAlignment(.center)
        .frame(maxWidth: 460).frame(maxWidth: .infinity).padding(.vertical, 20)
        .task { await check() }
        .task(id: directOtaPollActive) {
            guard directOtaPollActive else { return }
            while !Task.isCancelled {
                ble.queryDirectOtaStatus()
                if ble.directOtaStatus?.phase == .done || (sawDirectOtaActive && ble.directOtaStatus?.phase == .idle) {
                    ble.send("IDENTITY")
                }
                try? await Task.sleep(for: .seconds(2))
            }
        }
        .onChange(of: ble.directOtaStatus?.phase) { _, phase in
            guard let phase else { return }
            if phase.isActive {
                sawDirectOtaActive = true
                directOtaDismissedFailure = false
            } else if sawDirectOtaActive && (phase == .idle || phase == .done) {
                Task { await verifyAfterDirectOta(phase: phase) }
            }
        }
        .onChange(of: ble.linked) { _, isLinked in
            guard isLinked, !ble.demoMode else { return }
            ble.queryDirectOtaStatus()
            if directOtaStarted && sawDirectOtaActive {
                ble.send("IDENTITY")
            }
        }
    }

    /// Phone-relayed bytes on their way, or the machine restarting into them.
    private var running: Bool {
        if let p = ble.otaProgress, !p.finished, p.failure == nil { return true }
        return !ble.otaQueue.isEmpty || settling
    }

    private var icon: String {
        if ble.demoMode { return "checkmark.circle" }
        if showingDirectOta {
            if ble.directOtaStatus?.phase == .failed { return "exclamationmark.circle" }
            if ble.directOtaStatus?.phase == .done && assessment.verdict == .upToDate { return "checkmark.circle" }
            return "arrow.down.circle"
        }
        if catalog.manifest != nil, !running, !checking, assessment.verdict == .upToDate { return "checkmark.circle" }
        return "arrow.down.circle"
    }

    @ViewBuilder private var content: some View {
        if ble.demoMode {
            title("The demo is up to date")
            Note("Software Update installs on a real machine.")
            ActionButton(title: "Done") { done() }
        } else if let push = ble.otaProgress {
            pushing(push)
        } else if showingDirectOta {
            directOtaView
        } else if catalog.loading || checking {
            title("Checking for updates")
            ProgressView().tint(Theme.accent)
        } else if catalog.error != nil || catalog.manifest == nil {
            title("Couldn’t check for updates")
            Note("Connect this device to the internet and try again.")
            ActionButton(title: "Check again") { Task { await check() } }
            if catalog.hasPendingUpdateBadge(for: ble) {
                ActionButton(title: "Not now", primary: false) {
                    catalog.dismissUpdateBadge(for: ble)
                    done()
                }
            }
        } else {
            verdict
        }
    }

    @ViewBuilder private var verdict: some View {
        let a = assessment
        let remoteAccess = ble.hasRemoteTransport(for: ble.current)
        switch a.verdict {
        case .upToDate:
            title("Your machine is up to date")
            Note(["Every part of the machine reports the published software.", installed].filter { !$0.isEmpty }.joined(separator: " "))
            ActionButton(title: "Done") { done() }
            if ble.linked { ActionButton(title: "Check again", primary: false) { Task { await check() } } }
        case .updateAvailable:
            title("An update is ready")
            if let summary = catalog.manifest?.summary, !summary.isEmpty {
                Note(summary)
            }
            if let notes = catalog.manifest?.releaseNotes, !notes.isEmpty {
                Panel {
                    Text("What’s new").font(.headline)
                    VStack(alignment: .leading, spacing: 8) {
                        ForEach(Array(notes.enumerated()), id: \.offset) { _, line in
                            HStack(alignment: .top, spacing: 8) {
                                Text("•").foregroundStyle(Theme.accent)
                                Text(line).font(.subheadline).foregroundStyle(Theme.textSecondary)
                                    .fixedSize(horizontal: false, vertical: true)
                            }
                        }
                    }
                }
                .multilineTextAlignment(.leading)
            }
            if let mins = catalog.manifest?.estimatedMinutes(for: a.behind) {
                Note("Takes about \(mins == 1 ? "1 minute" : "\(mins) minutes") · pouring pauses briefly")
            }
            if ble.canDirectOta {
                Note("Your machine will download and install this update over Wi-Fi. You don’t need to keep this \(BLEManager.deviceWord) nearby—leave the machine plugged in.")
            } else {
                Note("This usually takes a few minutes. Keep your device near the machine and leave the machine plugged in.")
            }
            if !a.unknown.isEmpty { Note(unheard(a.unknown)) }
            GlassEffectContainer(spacing: 12) {
                VStack(spacing: 12) {
                    ActionButton(title: "Update now") { install(a.behind) }
                        .disabled(!ble.linked)
                    if catalog.hasPendingUpdateBadge(for: ble) {
                        ActionButton(title: "Not now", primary: false) {
                            catalog.dismissUpdateBadge(for: ble)
                            done()
                        }
                    }
                }
            }
            if !ble.linked {
                Note(remoteAccess ? "Can’t reach your machine right now. Check Wi-Fi or move closer."
                                  : "Bring your device near the machine to install it.")
            }
        case .unverified:
            title(ble.linked || ble.current?.versionsReadAt != nil ? "Couldn’t check every part" : "Waiting for your machine")
            Note(ble.linked ? unheard(a.unknown)
                            : (remoteAccess ? "Can’t reach your machine right now. Check Wi-Fi or move closer."
                                            : "Bring your device near the machine to check it."))
            if ble.linked { ActionButton(title: "Check again") { Task { await check() } } }
            if catalog.hasPendingUpdateBadge(for: ble) {
                ActionButton(title: "Not now", primary: false) {
                    catalog.dismissUpdateBadge(for: ble)
                    done()
                }
            }
        case .nothingPublished:
            title("No updates for this machine")
            Note("Nothing is published for this machine’s software.")
            ActionButton(title: "Done") { done() }
        }
    }

    @ViewBuilder private var directOtaView: some View {
        if !ble.linked {
            let rebooting = ble.directOtaStatus?.phase == .rebooting
            title(rebooting ? "Restarting your machine" : "Updating your machine")
            ProgressView().tint(Theme.accent)
            Note(rebooting
                 ? "Your machine is restarting into the new software. You can leave this screen—just keep the machine plugged in."
                 : "Your machine is downloading and installing the update over Wi-Fi. You can leave this screen—just keep the machine plugged in.")
        } else if let status = ble.directOtaStatus {
            switch status.phase {
            case .checking:
                title("Checking for updates")
                ProgressView().tint(Theme.accent)
                Note("Your machine is checking homesodamachine.com over Wi-Fi.")
            case .downloading:
                title("Downloading update")
                if status.percent > 0 {
                    ProgressView(value: Double(status.percent) / 100.0).tint(Theme.accent)
                    Text("\(status.percent)%").font(.title3.monospacedDigit())
                } else {
                    ProgressView().tint(Theme.accent)
                }
                if let detail = directStepDetail(status) { Note(detail) }
                Note("You can leave this screen or lock your \(BLEManager.deviceWord). Leave the machine plugged in.")
            case .verifying:
                title("Verifying update")
                ProgressView().tint(Theme.accent)
                if let detail = directStepDetail(status) { Note(detail) }
                Note("Checking the downloaded software before installing.")
            case .installing:
                title(directInstallTitle(status))
                if status.percent > 0 {
                    ProgressView(value: Double(status.percent) / 100.0).tint(Theme.accent)
                    Text("\(status.percent)%").font(.title3.monospacedDigit())
                } else {
                    ProgressView().tint(Theme.accent)
                }
                if let part = directTargetName(status) { Note(part) }
                Note("You can leave this screen. Do not unplug the machine.")
            case .rebooting:
                title("Restarting your machine")
                ProgressView().tint(Theme.accent)
                Note("Your machine is restarting into the new software. Leave it plugged in.")
            case .done:
                if assessment.verdict == .upToDate {
                    title("Your machine is up to date")
                    if !installed.isEmpty { Note(installed) }
                    ActionButton(title: "Done") { done() }
                } else {
                    title("Checking your machine")
                    ProgressView().tint(Theme.accent)
                    Note("Confirming the software each part of the machine is running.")
                    ActionButton(title: "Check again", primary: false) {
                        directOtaStarted = false
                        sawDirectOtaActive = false
                        Task { await check() }
                    }
                    ActionButton(title: "Done", primary: false) { done() }
                }
            case .failed:
                title("The update didn’t finish")
                Note(status.err.message)
                GlassEffectContainer(spacing: 12) {
                    VStack(spacing: 12) {
                        ActionButton(title: "Try again") { retryDirect() }
                            .disabled(!ble.linked)
                        ActionButton(title: "Done", primary: false) { done() }
                    }
                }
            case .idle:
                title(sawDirectOtaActive ? "Checking your machine" : "Starting update")
                ProgressView().tint(Theme.accent)
                Note(sawDirectOtaActive ? "Confirming the software each part of the machine is running."
                                        : "Starting the Wi-Fi update on your machine.")
            }
        } else {
            title("Starting update")
            ProgressView().tint(Theme.accent)
            Note("Starting the Wi-Fi update on your machine.")
        }
    }

    @ViewBuilder private func pushing(_ push: OTAProgress) -> some View {
        if let why = push.failure {
            title("The update didn’t finish")
            Note(why)
            GlassEffectContainer(spacing: 12) {
                VStack(spacing: 12) {
                    ActionButton(title: "Try again") { retry() }
                        .disabled(!ble.linked)
                    ActionButton(title: "Done", primary: false) { done() }
                }
            }
        } else if push.finished && ble.otaQueue.isEmpty && !settling {
            let a = assessment
            switch a.verdict {
            case .upToDate:
                title("Your machine is up to date")
                Note(installed)
                ActionButton(title: "Done") { done() }
            case .nothingPublished:
                title("Couldn’t verify the update")
                Note("The published software for this machine couldn’t be read, so this device can’t tell what the machine runs now.")
                ActionButton(title: "Check again") { Task { await check() } }
                    .disabled(!ble.linked)
                ActionButton(title: "Done", primary: false) { done() }
            case .updateAvailable:
                title("The update didn’t finish")
                Note("Part of your machine is still running the software it was. You can try again.")
                ActionButton(title: "Try again") { retry() }
                    .disabled(!ble.linked)
                ActionButton(title: "Done", primary: false) { done() }
            case .unverified:
                title("Couldn’t verify the update")
                Note(unheard(a.unknown))
                ActionButton(title: "Check again") { Task { await check() } }
                    .disabled(!ble.linked)
                ActionButton(title: "Done", primary: false) { done() }
            }
        } else if settling {
            title(ble.linked ? "Checking your machine" : "Restarting your machine")
            ProgressView().tint(Theme.accent)
            Note(ble.linked ? "Checking the software the machine is running. Waiting for every part to answer."
                            : "Restarting the machine. Keep it plugged in.")
        } else {
            title("Updating your machine")
            ProgressView(value: overall).tint(Theme.accent)
            Text("\(Int(overall * 100))%").font(.title3.monospacedDigit())
            Note("Sending software")
            Note("Keep your device near the machine. Do not unplug it.")
            ActionButton(title: "Cancel update", primary: false) { ble.cancelUpdate() }
        }
    }

    private var autoUpdateBinding: Binding<Bool> {
        Binding(
            get: {
                if let pending = writer.commit(.autoUpdate), let byte = pending.desired.first {
                    return byte == 1
                }
                return ble.autoUpdateEnabled
            },
            set: { enabled in
                guard ble.autoUpdateWritable,
                      let base = ble.settingSnapshot(.autoUpdate) else { return }
                writer.submit(.autoUpdate, base: base, desired: Data([enabled ? 1 : 0]))
            }
        )
    }

    @ViewBuilder private var autoUpdateSection: some View {
        VStack(alignment: .leading, spacing: 12) {
            Panel {
                Toggle("Automatic overnight updates", isOn: autoUpdateBinding)
                    .tint(Theme.accent)
                    .disabled(!ble.autoUpdateWritable || writer.commit(.autoUpdate) != nil)
                Note("Installs updates automatically overnight when the machine is idle.")
                if ble.autoUpdateUnavailable {
                    Note("Update the machine’s software to enable automatic overnight updates.")
                } else if ble.current?.settingStorageProblem == true {
                    Note("The machine can’t save settings right now.")
                } else if !ble.autoUpdateWritable && ble.settingSnapshot(.autoUpdate) == nil {
                    Note(ble.canChange ? "Waiting for the machine’s saved setting."
                                       : (ble.hasRemoteTransport(for: ble.current)
                                          ? "Can’t reach your machine right now. Check Wi-Fi or move closer."
                                          : "Bring your device near the machine to change this setting."))
                }
            }
            FormSaveOutcome(setting: .autoUpdate, discard: {}, submitted: { _ in })
        }
        .multilineTextAlignment(.leading)
        .padding(.top, 8)
    }

    private func title(_ text: String) -> some View {
        Text(text).font(.title2.weight(.semibold)).fixedSize(horizontal: false, vertical: true)
    }

    private func directInstallTitle(_ status: DirectOtaStatus) -> String {
        guard status.stepTotal > 0 else { return "Installing update" }
        let currentBoard = min(Int(status.stepDone) + 1, Int(status.stepTotal))
        return "Installing board \(currentBoard) of \(status.stepTotal)"
    }

    private func directTargetName(_ status: DirectOtaStatus) -> String? {
        switch status.target {
        case OTATarget.mainBoard.rawValue:  return "Main board"
        case OTATarget.radioBoard.rawValue: return "Faucet display"
        case OTATarget.farDisplay.rawValue:
            return status.kind == OTAKind.art.rawValue ? "Display artwork" : "Enclosure display"
        default: return nil
        }
    }

    private func directStepDetail(_ status: DirectOtaStatus) -> String? {
        var parts: [String] = []
        if status.stepTotal > 0 {
            let currentBoard = min(Int(status.stepDone) + 1, Int(status.stepTotal))
            parts.append("Board \(currentBoard) of \(status.stepTotal)")
        }
        if let name = directTargetName(status) {
            parts.append(name)
        }
        return parts.isEmpty ? nil : parts.joined(separator: " · ")
    }

    /// The parts that haven't said what they run.
    private func unheard(_ parts: [FirmwareImage]) -> String {
        let names = parts.map(\.what).joined(separator: ", ")
        return "\(names.isEmpty ? "Part of the machine" : names) didn’t report what \(parts.count == 1 ? "it runs" : "they run"), so this device can’t tell whether \(parts.count == 1 ? "it needs" : "they need") an update."
    }

    /// One bar for the whole run, across every board's image.
    private var overall: Double {
        let total = ble.otaQueueDone + ble.otaQueue.count
        guard total > 0, let push = ble.otaProgress else { return 0 }
        let inFlight = ble.otaQueue.isEmpty ? 0 : push.fraction
        return min(1, (Double(ble.otaQueueDone) + inFlight) / Double(total))
    }

    /// The date the running software was built, and how old that reading is.
    /// The main board's build speaks for the machine; a display's stands in
    /// only when the main board has not said.
    private var installed: String {
        let v = [OTATarget.mainBoard, .radioBoard, .farDisplay].lazy
            .compactMap { ble.machineVersions.byBoard[$0.rawValue] }
            .first { !$0.isEmpty } ?? ""
        let date = v.split(separator: " ").first.map(String.init) ?? ""
        var line = date.isEmpty ? "" : "Installed \(date)."
        if !ble.linked, let t = ble.current?.versionsReadAt {
            line += (line.isEmpty ? "" : " ") + "As of \(said(t))."
        }
        return line
    }

    /// For the machine this was asked on, over the link it was asked on.
    private func install(_ images: [FirmwareImage]) {
        guard let machine = ble.current?.id, ble.linked else { return }
        let model = self.model
        let preferDirect = ble.canDirectOta
        Task {
            guard await ble.ensureTrusted(.update) else { return }
            guard ble.current?.id == machine, ble.linked, ble.current?.model == model else { return }
            if preferDirect && ble.canDirectOta {
                directOtaDismissedFailure = false
                directOtaStarted = true
                sawDirectOtaActive = false
                let mask = DirectOtaStatus.targetMask(forTargets: images.map(\.target))
                ble.startDirectUpdate(targetMask: mask)
            } else {
                ble.startUpdateAll(images, on: model) { try await catalog.payload(for: $0) }
            }
        }
    }

    /// The same run again, for whatever is still behind.
    private func retry() {
        ble.otaProgress = nil
        let behind = assessment.behind
        guard !behind.isEmpty else { Task { await check() }; return }
        install(behind)
    }

    private func retryDirect() {
        directOtaDismissedFailure = true
        directOtaStarted = false
        sawDirectOtaActive = false
        let behind = assessment.behind
        if !behind.isEmpty {
            install(behind)
        } else if ble.canDirectOta {
            directOtaDismissedFailure = false
            directOtaStarted = true
            ble.startDirectUpdate(targetMask: LanProtocol.directOtaMaskAll)
        } else {
            Task { await check() }
        }
    }

    private func verifyAfterDirectOta(phase: DirectOtaPhase) async {
        if ble.linked { ble.send("IDENTITY") }
        await catalog.refresh()
        try? await Task.sleep(for: .milliseconds(1200))
        if phase == .idle {
            directOtaStarted = false
            sawDirectOtaActive = false
        }
    }

    /// The result is read: back to the page this was opened from.
    private func done() {
        ble.otaProgress = nil
        directOtaStarted = false
        sawDirectOtaActive = false
        directOtaDismissedFailure = true
        nav.finish(entry)
    }

    private func check() async {
        guard !ble.demoMode else { return }
        checking = true
        if ble.otaProgress?.finished == true || ble.otaProgress?.failure != nil { ble.otaProgress = nil }
        if ble.linked {
            ble.send("IDENTITY")   // the faucet answers with what every board runs
            ble.queryDirectOtaStatus()
            if ble.canChange && !ble.autoUpdateUnavailable {
                _ = await ble.readSetting(.autoUpdate)
            }
        }
        await catalog.refresh()
        try? await Task.sleep(for: .milliseconds(900))
        checking = false
    }
}
