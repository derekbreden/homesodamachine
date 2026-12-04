import SwiftUI

// ────────────────────────────────────────────────────────────
// What the app opens on, at every size.
//
// Three destinations — Machine, Care and Settings — each its own stack of
// pages, in the system's tab bar: floating along the bottom of an iPhone,
// adapting to the vertical side bar on iPhone Duo, and top bar or sidebar
// on iPad. The stacks and the drafts live above the layout, so a window that
// changes shape keeps where someone is and what they were changing.
//
// Your machines belongs to the device, not to a machine: it opens over
// whatever is showing, whether or not a machine is in use.
// ────────────────────────────────────────────────────────────

struct RootView: View {
    @Environment(BLEManager.self) var ble
    @Environment(MachineDirectory.self) var directory
    @Environment(CloudPushManager.self) var push
    @Environment(MachineAccess.self) var access
    @Environment(MixController.self) var mix
    @Environment(SettingWriter.self) var writer
    @Environment(LiveActivityController.self) var liveActivities
    @Environment(\.scenePhase) private var scenePhase
    @State private var foreground = true
    @State private var nav = Navigator()
    @State private var edits = EditSessions()
    @State private var runs = RunLog()
    @State private var suppressNextReset = false
    @State private var pendingDeepLink: AppDeepLink?

    var body: some View {
        lifecycle.environment(nav).environment(edits).environment(runs)
    }

    private var pages: some View {
        Group {
            if let machine = directory.current {
                if !machine.supported {
                    UnsupportedMachineView(machine: machine)
                } else {
                    AppShell()
                }
            } else if directory.known.isEmpty {
                FirstRunView()
            } else {
                ChooseMachineView()
            }
        }
        .sheet(isPresented: Binding(get: { nav.managing }, set: { nav.managing = $0 })) { MachinesSheet() }
        .onOpenURL { url in
            if let link = AppDeepLink(url: url) {
                applyDeepLink(link)
            }
        }
        .onChange(of: directory.current?.id) {
            if suppressNextReset {
                suppressNextReset = false
            } else {
                nav.reset()
            }
            mix.connectionChanged()
            writer.poke()
            liveActivities.sync(ble: ble, directory: directory)
        }
        .onReceive(NotificationCenter.default.publisher(for: PendingControlAction.didEnqueueNotification)) { _ in
            consumePendingIntentAction()
        }
        .onChange(of: push.pendingTap, initial: true) { _, tap in
            if let tap { applyNotificationTap(tap) }
        }
        .onChange(of: nav.locked) { _, locked in
            guard !locked else { return }
            if let tap = push.pendingTap {
                applyNotificationTap(tap)
            } else if let link = pendingDeepLink {
                pendingDeepLink = nil
                applyDeepLink(link)
            } else {
                consumePendingIntentAction()
            }
        }
        .onChange(of: pageContext, initial: true) { updateContext() }
        .onChange(of: scenePhase) { _, phase in
            if phase == .background { foreground = false }
            else if phase == .active {
                foreground = true
                consumePendingIntentAction()
            }
            updateContext()
        }
    }

    private var connections: some View {
        pages.onChange(of: writer.acceptedCommits) { _, records in
            for (id, record) in records {
                let field: EditField
                switch id.setting.kind {
                case .name: field = .name
                case .sound: field = .sound
                case .flavorName: field = .flavorName(channel: Int(id.setting.channel))
                default: continue
                }
                let key = EditKey(machine: id.machine, field: field)
                guard edits.base(key)?.revision == record.base.revision else { continue }
                if id.setting == .name || id.setting.kind == .flavorName,
                   let draft = edits.draft(key, as: String.self),
                   Data(draft.trimmingCharacters(in: .whitespacesAndNewlines).utf8) == record.desired {
                    edits.settle(key, saved: draft)
                } else if id.setting == .sound, let draft = edits.draft(key, as: SoundSettings.self),
                          let saved = SoundSettings(record.desired), saved.sameChoices(as: draft) {
                    edits.settle(key, saved: draft)
                }
            }
        }
        .onChange(of: ble.bridgeVersion) { mix.connectionChanged(); writer.poke() }
        .onChange(of: ble.trust) { mix.connectionChanged(); writer.poke() }
        .onChange(of: ble.current?.settingSnapshots) {
            mix.connectionChanged()
            writer.poke()
            liveActivities.sync(ble: ble, directory: directory)
        }
        .onChange(of: ble.temperatureUnitWritable) { writer.poke() }
        .onChange(of: ble.autoUpdateWritable) { writer.poke() }
        // A machine added from anywhere opens, even one already in use; Your
        // machines closes over it.
        .onChange(of: access.added) {
            nav.managing = false
            nav.reset()
            liveActivities.sync(ble: ble, directory: directory)
        }
        // Every reading reaches the runs a page has opened, whether or not
        // that page is still up.
        .onChange(of: ble.appliance) { _, now in
            if let id = ble.current?.id { runs.observe(machine: id, appliance: now) }
            liveActivities.sync(ble: ble, directory: directory)
        }
        .onChange(of: ble.linked) { _, up in
            if !up, let id = ble.current?.id { runs.lostLink(machine: id) }
            mix.connectionChanged()
            liveActivities.sync(ble: ble, directory: directory)
        }
        .onChange(of: ble.connectionState) { liveActivities.sync(ble: ble, directory: directory) }
        .onChange(of: ble.activeTransport) { liveActivities.sync(ble: ble, directory: directory) }
        .onChange(of: ble.directOtaStatus) { liveActivities.sync(ble: ble, directory: directory) }
        .onChange(of: ble.otaProgress) { liveActivities.sync(ble: ble, directory: directory) }
    }

    private var operations: some View {
        connections.onChange(of: holding, initial: true) { _, now in nav.locked = now }
        // The one place an operation that hasn't ended is asked about, every
        // two seconds, whichever page is up: its progress, its ending, or what
        // an unanswered start did, all reach the runs through `observe`.
        .task(id: outstanding) {
            let kinds = outstanding
            guard !kinds.isEmpty else { return }
            while !Task.isCancelled {
                if kinds.contains(.fill) { await ble.readFill() }
                if kinds.contains(.clean) { await ble.readClean() }
                if kinds.contains(.prime) { await ble.readPrime() }
                try? await Task.sleep(for: .seconds(2))
            }
        }
    }

    private var lifecycle: some View {
        operations.onChange(of: directory.known.map(\.id)) { before, after in
            for id in Set(before).subtracting(after) {
                edits.forget(machine: id)
                mix.changes.forget(machine: id)
                writer.forget(machine: id)
                runs.forget(machine: id)
                ble.forgetUploads(machine: id)
            }
        }
        .task {
            while !Task.isCancelled {
                writer.poke()
                try? await Task.sleep(for: .seconds(2))
            }
        }
        .onAppear {
            // A phone pointed at a machine turns toward it as soon as the
            // system has said which machines it may reach. The radio comes up
            // only for a machine that needs it: a phone with none, or with only
            // the demo, leaves the looking to the system's sheet.
            ble.activateBluetooth()
            liveActivities.sync(ble: ble, directory: directory)
            consumePendingIntentAction()
            #if DEBUG
            openDemoPage()
            #endif
        }
    }
}

#if DEBUG
extension RootView {
    /// A debug build opened on the demo at one page, so a page can be photographed from the
    /// shell with no finger on the glass:
    /// `xcrun simctl launch <device> com.derekbreden.SodaMachine -demoPage history`.
    fileprivate func openDemoPage() {
        guard let page = UserDefaults.standard.string(forKey: "demoPage") else { return }
        let routes: [String: AppRoute] = [
            "history": .history,
            "sound": .sound,
            "notifications": .notifications,
            "update": .update,
            "rename": .rename,
            "sensors": .waterSensors,
            "trusted": .trustedPhones,
            "reset": .factoryReset,
            "flavor1": .flavor(0),
            "flavor2": .flavor(1),
            "fill1": .fill(0),
            "fill2": .fill(1),
            "clean1": .clean(0),
            "clean2": .clean(1),
            "prime1": .prime(0),
            "prime2": .prime(1),
        ]
        let tabs: [String: AppTab] = [
            "machine": .machine,
            "care": .care,
            "settings": .settings,
            "sensors": .settings,
            "notifications": .settings,
            "sound": .settings,
            "update": .settings,
            "rename": .settings,
            "trusted": .settings,
            "reset": .settings,
            "fill1": .care,
            "fill2": .care,
            "clean1": .care,
            "clean2": .care,
            "prime1": .care,
            "prime2": .care,
        ]
        let route = routes[page]
        let tab = tabs[page]
        guard route != nil || tab != nil else { return }
        if !ble.demoMode {
            suppressNextReset = true
            ble.addDemo()
        }
        nav.navigate(to: tab ?? .machine, route: route)
    }
}
#endif

extension RootView {
    fileprivate var pageContext: String? {
        guard let id = directory.current?.id, !nav.managing else { return nil }
        return "\(id)/\(nav.tab.rawValue)/\(nav.top?.id.uuidString ?? "root")"
    }

    fileprivate func updateContext() {
        ble.setTrustContext(pageContext, foreground: foreground)
        let mixContext: String?
        if case .flavor? = nav.top?.route, !nav.managing { mixContext = pageContext }
        else { mixContext = nil }
        mix.contextChanged(context: mixContext, foreground: foreground)
        let setting: SettingKey?
        switch nav.top?.route {
        case .sound?: setting = .sound
        case .rename?: setting = .name
        case .flavorName(let ch)?: setting = .flavorName(channel: ch)
        case .update?: setting = .autoUpdate
        case nil where nav.tab == .settings: setting = .temperatureUnit
        default: setting = nil
        }
        writer.contextChanged(setting: nav.managing ? nil : setting, foreground: foreground)
    }

    fileprivate func selectUnitIfNeeded(_ unit: String?) {
        guard let unit, !unit.isEmpty,
              let target = directory.machine(unit: unit),
              target.supported,
              directory.current?.id != target.id else { return }
        suppressNextReset = true
        ble.select(target)
    }

    fileprivate func applyNotificationTap(_ tap: PushNotificationTap) {
        guard !nav.locked else { return }
        _ = push.consumePendingTap()
        let dest = tap.destination
        nav.managing = false
        selectUnitIfNeeded(tap.unit)
        nav.navigate(to: dest.tab, route: dest.route)
    }

    fileprivate func applyDeepLink(_ link: AppDeepLink) {
        guard !nav.locked else {
            pendingDeepLink = link
            return
        }
        nav.managing = false
        selectUnitIfNeeded(link.unit)
        let dest = link.destination
        nav.navigate(to: dest.tab, route: dest.route)
    }

    fileprivate func consumePendingIntentAction() {
        liveActivities.consumePendingControlAction(ble: ble, nav: nav)
    }

    /// The page in front is minding what it shows: a run this phone started
    /// and can hear, or an update under way. Elsewhere nothing is held, so the
    /// way back to that page is always open.
    fileprivate var holding: Bool {
        guard let id = ble.current?.id, let route = nav.top?.route else { return false }
        let hearing = ble.linked || ble.demoMode
        switch route {
        case .fill(let ch): return hearing && runs.minding(RunLog.Key(machine: id, kind: .fill, channel: ch))
        case .clean(let ch): return hearing && runs.minding(RunLog.Key(machine: id, kind: .clean, channel: ch))
        // Only phone-relayed updates lock navigation; direct machine-side OTA runs on the appliance.
        case .update: return ble.updateRunning
        default: return false
        }
    }

    /// Operations that haven't ended, or whose start went unanswered, that the
    /// machine can be asked about now.
    fileprivate var outstanding: Set<RunLog.Kind> {
        ble.canChange ? runs.outstanding(machine: ble.current?.id) : []
    }
}

// ── Top-level shell ──────────────────────────────────────────────────────

struct AppShell: View {
    @Environment(BLEManager.self) var ble
    @Environment(Navigator.self) var nav
    @Environment(FirmwareCatalog.self) var firmwareCatalog

    var body: some View {
        let selection = Binding(get: { nav.tab }, set: { nav.select($0) })
        let updateBadge = firmwareCatalog.hasPendingUpdateBadge(for: ble) ? 1 : 0
        let accessory = bottomAccessory

        TabView(selection: selection) {
            Tab(AppTab.machine.title, systemImage: AppTab.machine.icon, value: AppTab.machine) {
                TabStack(tab: .machine)
            }
            .disabled(nav.locked && nav.tab != .machine)
            Tab(AppTab.care.title, systemImage: AppTab.care.icon, value: AppTab.care) {
                TabStack(tab: .care)
            }
            .disabled(nav.locked && nav.tab != .care)
            Tab(AppTab.settings.title, systemImage: AppTab.settings.icon, value: AppTab.settings) {
                TabStack(tab: .settings)
            }
            .badge(updateBadge)
            .disabled(nav.locked && nav.tab != .settings)
        }
        .tabViewStyle(.sidebarAdaptable)
        .tabBarMinimizeBehavior(.onScrollDown)
        .toolbarVerticalBehavior(.automatic)
        .toolbarVerticalCompressionBehavior(.prefersTabBar)
        .tabViewBottomAccessory(isEnabled: accessory != nil) {
            if let accessory {
                TabBottomStatusAccessory(accessory: accessory) {
                    openAccessory(accessory)
                }
                .disabled(nav.locked)
            }
        }
        .tabViewSidebarBottomBar {
            Button { nav.managing = true } label: {
                Label("Your machines", systemImage: "square.stack").frame(minHeight: 44)
            }
            .disabled(nav.locked)
        }
        .tint(Theme.accent)
        .overlay {
            if let ask = ble.trustAsk, !ask.quiet {
                TrustAskOverlay(ask: ask)
            }
        }
        .animation(.snappy(duration: 0.24), value: ble.trustAsk?.quiet == false)
    }

    private var bottomAccessory: TabStatusAccessory? {
        if ble.appliance.status?.value.gasAlarm == true {
            guard !(nav.tab == .machine && nav.top == nil) else { return nil }
            return TabStatusAccessory(
                title: "Gas alarm",
                subtitle: "Check the machine now",
                symbol: "exclamationmark.triangle.fill",
                urgent: true,
                destination: .machine
            )
        }

        if ble.statusIsLive {
            let status = ble.appliance.status?.value
            let protection = ble.appliance.protection?.value
            let onLeakSurface = (nav.tab == .machine && nav.top == nil) || nav.top?.route == .waterSensors
            if !onLeakSurface && (status?.machineNotice == .leak || protection?.leakLatched == true) {
                return TabStatusAccessory(
                    title: "Water leak detected",
                    subtitle: protection?.leakSilenced == true
                        ? "Alarm silenced · Dry to reset"
                        : "Tap to silence or reset",
                    symbol: "drop.triangle.fill",
                    urgent: true,
                    destination: .waterSensors
                )
            }
            if !onLeakSurface && (status?.machineNotice == .refillLeak || protection?.refillLocked == true) {
                return TabStatusAccessory(
                    title: "Refill lockout",
                    subtitle: "Tap to inspect or reset",
                    symbol: "drop.triangle.fill",
                    urgent: true,
                    destination: .waterSensors
                )
            }
        }

        if let blocker = Blocker.active(ble.appliance, flavorName: ble.flavorDisplayName(channel:)) {
            guard nav.top?.route != blocker.route else { return nil }
            return TabStatusAccessory(
                title: blocker.title,
                subtitle: blocker.action,
                symbol: blocker.icon,
                urgent: false,
                destination: .careRoute(blocker.route)
            )
        }

        if !ble.demoMode, let ota = ble.directOtaStatus, ota.isActive {
            guard nav.top?.route != .update else { return nil }
            let title: String
            switch ota.phase {
            case .checking: title = "Checking for updates"
            case .downloading: title = "Downloading update"
            case .verifying: title = "Verifying update"
            case .installing: title = "Installing update"
            case .rebooting: title = "Restarting machine"
            default: title = "Updating machine"
            }
            let subtitle = ota.percent > 0 ? "\(ota.percent)% · View progress" : "View software update"
            return TabStatusAccessory(
                title: title,
                subtitle: subtitle,
                symbol: "arrow.down.circle.fill",
                urgent: false,
                destination: .update
            )
        }

        return nil
    }

    private func openAccessory(_ accessory: TabStatusAccessory) {
        guard !nav.locked else { return }
        switch accessory.destination {
        case .machine: nav.navigate(to: .machine)
        case .waterSensors: nav.navigate(to: .settings, route: .waterSensors)
        case .careRoute(let route): nav.navigate(to: .care, route: route)
        case .update: nav.navigate(to: .settings, route: .update)
        }
    }
}

private struct TabStatusAccessory: Equatable {
    enum Destination: Equatable {
        case machine
        case waterSensors
        case careRoute(AppRoute)
        case update
    }

    let title: String
    let subtitle: String
    let symbol: String
    let urgent: Bool
    let destination: Destination
}

private struct TabBottomStatusAccessory: View {
    @Environment(\.tabViewBottomAccessoryPlacement) private var placement
    let accessory: TabStatusAccessory
    let action: () -> Void

    var body: some View {
        Button(action: action) {
            if placement == .inline {
                HStack(spacing: 8) {
                    Image(systemName: accessory.symbol)
                        .foregroundStyle(accessory.urgent ? Theme.error : Theme.accent)
                    Text(accessory.title)
                        .font(.subheadline.weight(.semibold))
                        .foregroundStyle(Theme.textPrimary)
                        .lineLimit(1)
                    Spacer(minLength: 4)
                    Image(systemName: "chevron.right")
                        .font(.caption.weight(.semibold))
                        .foregroundStyle(Theme.textSecondary)
                }
                .padding(.horizontal, 14)
                .contentShape(Rectangle())
            } else {
                HStack(spacing: 12) {
                    Image(systemName: accessory.symbol)
                        .font(.title3)
                        .foregroundStyle(accessory.urgent ? Theme.error : Theme.accent)
                    VStack(alignment: .leading, spacing: 2) {
                        Text(accessory.title)
                            .font(.subheadline.weight(.semibold))
                            .foregroundStyle(Theme.textPrimary)
                            .lineLimit(1)
                        Text(accessory.subtitle)
                            .font(.caption)
                            .foregroundStyle(accessory.urgent ? Theme.error : Theme.textSecondary)
                            .lineLimit(1)
                    }
                    Spacer(minLength: 8)
                    Image(systemName: "chevron.right")
                        .font(.caption.weight(.semibold))
                        .foregroundStyle(Theme.textSecondary)
                }
                .padding(.horizontal, 16)
                .padding(.vertical, 8)
                .contentShape(Rectangle())
            }
        }
        .buttonStyle(TabAccessoryButtonStyle())
        .accessibilityElement(children: .combine)
        .accessibilityLabel("\(accessory.title). \(accessory.subtitle)")
    }
}

private struct TabAccessoryButtonStyle: ButtonStyle {
    func makeBody(configuration: Configuration) -> some View {
        configuration.label
            .opacity(configuration.isPressed ? 0.72 : 1)
            .scaleEffect(configuration.isPressed ? 0.985 : 1)
            .animation(.snappy(duration: 0.16), value: configuration.isPressed)
    }
}

// ── A destination's pages ────────────────────────────────────────────────

/// One destination: its top page with native navigation chrome, and the pages
/// opened from it, each with the system's Back and edge swipe — both of which
/// wait, like everything else, while a page minds a run.
struct TabStack: View {
    @Environment(Navigator.self) var nav
    let tab: AppTab

    var body: some View {
        NavigationStack(path: Binding(get: { nav.path(on: tab) }, set: { nav.setPath($0, on: tab) })) {
            TopPage(tab: tab)
                .navigationDestination(for: RouteEntry.self) { entry in RoutePage(entry: entry) }
        }
        .foregroundStyle(Theme.textPrimary)
        .font(.body)
    }
}

extension EnvironmentValues {
    /// Available horizontal width inside `PageScroll`, after iOS 27.1 container
    /// margins (camera cutouts, vertical side bars, and iPad sidebars) and the
    /// 840 pt reading column cap.
    @Entry var pageContentWidth: CGFloat = 0

    /// The axis `AdaptiveSplit` is currently laying out on.
    @Entry var adaptiveSplitAxis: Axis = .vertical
}

/// A page's own scrolling region: a column at most 840 wide, centered,
/// respecting iOS 27.1 container margins (asymmetric camera cutouts, folds,
/// and vertical side bars).
struct PageScroll<Content: View>: View {
    @State private var contentWidth: CGFloat = 0
    @ViewBuilder let content: () -> Content

    var body: some View {
        ScrollView {
            content()
                .environment(\.pageContentWidth, contentWidth)
                .frame(maxWidth: 840, alignment: .topLeading)
                .frame(maxWidth: .infinity, alignment: .top)
                .onGeometryChange(for: CGFloat.self) { min($0.size.width, 840) } action: { width in
                    if abs(contentWidth - width) > 1 {
                        contentWidth = width
                    }
                }
                .padding(.top, 12)
                .padding(.bottom, 28)
        }
        .contentMargins(for: .container, edges: .horizontal)
        .scrollIndicators(.automatic)
        .background(BigBlueBackdrop())
    }
}

struct TopPage: View {
    @Environment(BLEManager.self) var ble
    @Environment(MachineDirectory.self) var directory
    @Environment(Navigator.self) var nav
    let tab: AppTab
    @State private var adding = false

    private var several: Bool { directory.known.count > 1 }
    private var switcherDisabled: Bool { nav.locked || ble.transferInFlight }

    private var pageTitle: String {
        tab == .machine ? (ble.current?.displayName ?? AppTab.machine.title) : tab.title
    }

    private var pageSubtitle: String {
        if tab == .machine {
            return ble.current?.isDemo == true ? "Simulated machine" : ble.linkText
        }
        return ble.machineLine
    }

    var body: some View {
        PageScroll {
            switch tab {
            case .machine: MachineHomeView()
            case .care: CareHomeView()
            case .settings: SettingsHomeView()
            }
        }
        .navigationTitle(pageTitle)
        .navigationSubtitle(pageSubtitle)
        .toolbarTitleDisplayMode(.large)
        .modifier(MachineTitleMenu(enabled: tab == .machine && several, adding: $adding))
        .toolbar {
            if several {
                ToolbarItem(placement: .topBarTrailing) {
                    Menu {
                        MachineMenuContent(adding: $adding)
                    } label: {
                        if tab == .machine {
                            Label("Switch machine", systemImage: "chevron.up.chevron.down")
                        } else {
                            HStack(spacing: 5) {
                                Text(ble.current?.displayName ?? "Machine")
                                    .lineLimit(1)
                                Image(systemName: "chevron.down")
                                    .font(.caption2.weight(.semibold))
                            }
                            .font(.subheadline.weight(.medium))
                        }
                    }
                    .disabled(switcherDisabled)
                    .accessibilityLabel("Switch machine, current \(ble.current?.displayName ?? "")")
                }
            }
        }
        .sheet(isPresented: $adding) { AddMachineSheet() }
    }
}

private struct MachineTitleMenu: ViewModifier {
    let enabled: Bool
    @Binding var adding: Bool

    func body(content: Content) -> some View {
        if enabled {
            content.toolbarTitleMenu {
                MachineMenuContent(adding: $adding)
            }
        } else {
            content
        }
    }
}

/// Native machine-switcher menu items shared by the title menu and trailing toolbar menu.
private struct MachineMenuContent: View {
    @Environment(BLEManager.self) var ble
    @Environment(MachineDirectory.self) var directory
    @Environment(Navigator.self) var nav
    @Binding var adding: Bool

    private var locked: Bool { nav.locked || ble.transferInFlight }

    var body: some View {
        Picker("Machine", selection: chosen) {
            ForEach(directory.known) { m in
                Text(directory.label(for: m)).tag(Optional(m.id))
            }
        }
        .pickerStyle(.inline)
        .disabled(locked)

        Button { adding = true } label: {
            Label("Add a machine", systemImage: "plus")
        }
        .disabled(locked)
    }

    private var chosen: Binding<String?> {
        Binding(get: { directory.current?.id },
                set: { id in
                    guard id != directory.current?.id,
                          let m = directory.known.first(where: { $0.id == id }) else { return }
                    ble.select(m)
                })
    }
}

struct RoutePage: View {
    @Environment(BLEManager.self) var ble
    @Environment(Navigator.self) var nav
    let entry: RouteEntry

    var body: some View {
        PageScroll {
            switch entry.route {
            case .flavor(let ch): FlavorDetailView(channel: ch, entry: entry)
            case .flavorName(let ch): FlavorNameView(channel: ch, entry: entry)
            case .images(let ch): ImageLibraryView(channel: ch, entry: entry)
            case .fill(let ch): FillView(channel: ch, entry: entry)
            case .clean(let ch): CleanView(channel: ch, entry: entry)
            case .prime(let ch): PrimeView(channel: ch, entry: entry)
            case .sound: SoundView(entry: entry)
            case .notifications: NotificationsView(entry: entry)
            case .update: SoftwareUpdateView(entry: entry)
            case .rename: RenameView(entry: entry)
            case .history: HistoryView(entry: entry)
            case .waterSensors: WaterSensorsView(entry: entry)
            case .trustedPhones: TrustedPhonesView(entry: entry)
            case .factoryReset: FactoryResetView(entry: entry)
            }
        }
        .navigationTitle(ble.routeTitle(for: entry.route))
        .navigationSubtitle(ble.machineLine)
        .toolbarTitleDisplayMode(.inline)
        .navigationBarBackButtonHidden(nav.locked)
    }
}

extension AppRoute {
    var title: String {
        switch self {
        case .flavor(let ch): "Flavor \(ch + 1)"
        case .flavorName(let ch): "Flavor \(ch + 1) name"
        case .images(let ch): "Flavor \(ch + 1) image"
        case .fill(let ch): "Fill Flavor \(ch + 1)"
        case .clean(let ch): "Clean Flavor \(ch + 1)"
        case .prime(let ch): "Prime Flavor \(ch + 1)"
        case .sound: "Sound"
        case .notifications: "Notifications"
        case .update: "Software Update"
        case .rename: "Machine name"
        case .history: "History"
        case .waterSensors: "Water & sensors"
        case .trustedPhones: "Trusted phones"
        case .factoryReset: "Factory reset"
        }
    }
}

extension BLEManager {
    func routeTitle(for route: AppRoute) -> String {
        switch route {
        case .flavor(let ch): flavorDisplayName(channel: ch)
        case .images(let ch): "\(flavorDisplayName(channel: ch)) image"
        case .fill(let ch): "Fill \(flavorDisplayName(channel: ch))"
        case .clean(let ch): "Clean \(flavorDisplayName(channel: ch))"
        case .prime(let ch): "Prime \(flavorDisplayName(channel: ch))"
        default: route.title
        }
    }
}

extension MachineDirectory {
    /// A machine's name where two on this device share it: with its unit.
    func label(for m: KnownMachine) -> String {
        let twins = known.filter { $0.displayName == m.displayName }.count > 1
        return twins && !m.unit.isEmpty ? "\(m.displayName) · Unit \(m.unit)" : m.displayName
    }
}

extension BLEManager {
    /// Which machine, and whether the phone can hear it. The demo is just
    /// the demo.
    var machineLine: String {
        guard let m = current else { return "" }
        return m.isDemo ? linkText : "\(m.displayName) · \(linkText)"
    }

    /// Whether the phone can hear the machine, and if not, since when; and,
    /// once it can, whether the machine lets it change anything.
    var linkText: String {
        guard let m = current else { return "" }
        if m.isDemo { return "Demo" }
        if reconnectingGrace && (connectionState == .searching || connectionState == .connecting) {
            return "Reconnecting…"
        }
        switch connectionState {
        case .connected:
            return trust == .viewer || trust == .unpaired ? "Connected · View only" : "Connected"
        case .connecting: return "Connecting…"
        case .bluetoothOff: return "Bluetooth is off"
        case .searching: return "Looking for it…"
        case .searchingLong:
            let unavailable = hasRemoteTransport(for: m) ? "Offline" : "Out of range"
            if let t = m.lastConnected { return "\(unavailable) · last connected \(said(t))" }
            return unavailable
        }
    }
}

/// When something was read, the way a person says it: relative within the
/// day, dated past it.
func said(_ date: Date) -> String {
    if Date().timeIntervalSince(date) < 24 * 3600 {
        return date.formatted(.relative(presentation: .named))
    }
    return date.formatted(date: .abbreviated, time: .shortened)
}

// ── Tactile button styles & adaptive split ───────────────────────────────

/// Subtle scale + specular ice highlight so interactive cards feel alive on touch.
struct BigBlueCardButtonStyle: ButtonStyle {
    var cornerRadius: CGFloat = 20

    func makeBody(configuration: Configuration) -> some View {
        configuration.label
            .overlay {
                RoundedRectangle(cornerRadius: cornerRadius, style: .continuous)
                    .fill(Theme.ice.opacity(configuration.isPressed ? 0.11 : 0))
                    .allowsHitTesting(false)
            }
            .scaleEffect(configuration.isPressed ? 0.985 : 1)
            .animation(.snappy(duration: 0.18), value: configuration.isPressed)
    }
}

/// Subtle highlight for rows inside a `GroupedPanel`.
struct BigBlueRowButtonStyle: ButtonStyle {
    func makeBody(configuration: Configuration) -> some View {
        configuration.label
            .background(
                RoundedRectangle(cornerRadius: 12, style: .continuous)
                    .fill(Theme.ice.opacity(configuration.isPressed ? 0.10 : 0))
            )
            .animation(.snappy(duration: 0.15), value: configuration.isPressed)
    }
}

/// Adaptive two-region split for scrollable pages inside `PageScroll`.
/// Splits side-by-side on wide canvases (unfolded iPhone Duo, landscape phones,
/// and iPad) and stacks vertically on compact widths and Accessibility Dynamic Type.
struct AdaptiveSplit<Primary: View, Secondary: View>: View {
    @Environment(\.pageContentWidth) private var pageWidth
    @Environment(\.horizontalSizeClass) private var horizontalSizeClass
    @Environment(\.dynamicTypeSize) private var typeSize
    var spacing: CGFloat = 24
    var minHorizontalWidth: CGFloat = 560
    var primaryIdealRatio: CGFloat = 0.5
    var secondaryMinWidth: CGFloat? = nil
    var secondaryIdealWidth: CGFloat? = nil
    var secondaryMaxWidth: CGFloat? = nil
    @ViewBuilder let primary: () -> Primary
    @ViewBuilder let secondary: () -> Secondary

    private var isHorizontal: Bool {
        guard !typeSize.isAccessibilitySize else { return false }
        if pageWidth > 0 { return pageWidth >= minHorizontalWidth }
        return horizontalSizeClass == .regular
    }

    private var resolvedSecondaryWidth: CGFloat? {
        guard pageWidth > 0 else { return secondaryIdealWidth }
        let available = max(pageWidth - spacing, 0)
        var target = secondaryIdealWidth ?? (available * (1 - primaryIdealRatio))
        if let lo = secondaryMinWidth { target = max(target, lo) }
        if let hi = secondaryMaxWidth { target = min(target, hi) }
        let minPrimary = available * min(primaryIdealRatio, 0.34)
        return min(target, max(available - minPrimary, 160))
    }

    var body: some View {
        if isHorizontal {
            HStack(alignment: .top, spacing: spacing) {
                primary()
                    .frame(maxWidth: .infinity, alignment: .topLeading)
                if let width = resolvedSecondaryWidth {
                    secondary()
                        .frame(width: width, alignment: .topLeading)
                } else {
                    secondary()
                        .frame(maxWidth: .infinity, alignment: .topLeading)
                }
            }
            .environment(\.adaptiveSplitAxis, .horizontal)
            .frame(maxWidth: .infinity, alignment: .topLeading)
        } else {
            VStack(alignment: .leading, spacing: spacing) {
                primary()
                    .frame(maxWidth: .infinity, alignment: .topLeading)
                secondary()
                    .frame(maxWidth: .infinity, alignment: .topLeading)
            }
            .environment(\.adaptiveSplitAxis, .vertical)
            .frame(maxWidth: .infinity, alignment: .topLeading)
        }
    }
}

// ── What every page is built from ────────────────────────────────────────

struct SectionTitle: View {
    let text: String
    init(_ text: String) { self.text = text }
    var body: some View {
        Text(text).font(.subheadline.weight(.medium)).foregroundStyle(Theme.textSecondary)
            .frame(maxWidth: .infinity, alignment: .leading)
            .accessibilityAddTraits(.isHeader)
    }
}

struct Note: View {
    let text: String
    init(_ text: String) { self.text = text }
    var body: some View {
        Text(text).font(.subheadline).foregroundStyle(Theme.textSecondary)
            .fixedSize(horizontal: false, vertical: true)
            .frame(maxWidth: .infinity, alignment: .leading)
    }
}

struct Panel<Content: View>: View {
    @ViewBuilder let content: () -> Content
    var body: some View {
        VStack(alignment: .leading, spacing: 16, content: content)
            .padding(20)
            .frame(maxWidth: .infinity, alignment: .leading)
            .background(Theme.cardSurface, in: RoundedRectangle(cornerRadius: 20, style: .continuous))
            .overlay(
                RoundedRectangle(cornerRadius: 20, style: .continuous)
                    .strokeBorder(Theme.cardStroke, lineWidth: 1)
            )
    }
}

/// The page's one commitment, or a quieter way out of it.
struct ActionButton: View {
    let title: String
    var primary = true
    var working = false
    let action: () -> Void

    var body: some View {
        Group {
            if primary {
                Button(action: action) {
                    buttonLabel
                }
                .buttonStyle(.glassProminent)
                .tint(Theme.accent)
            } else {
                Button(action: action) {
                    buttonLabel
                }
                .buttonStyle(.glass)
            }
        }
        .buttonBorderShape(.roundedRectangle(radius: 14))
        .controlSize(.large)
        .accessibilityLabel(title)
    }

    private var buttonLabel: some View {
        ZStack {
            Text(title).opacity(working ? 0 : 1)
            if working { ProgressView().tint(primary ? Theme.onAccent : Theme.textPrimary) }
        }
        .font(.body.weight(.semibold))
        .multilineTextAlignment(.center)
        .frame(maxWidth: .infinity, minHeight: 30)
        .foregroundStyle(primary ? Theme.onAccent : Theme.textPrimary)
    }
}

struct SettingsRow: View {
    @Environment(\.dynamicTypeSize) private var typeSize
    let title: String
    var detail: String?
    var badge: Int = 0
    var icon: String?
    let action: () -> Void

    var body: some View {
        Button(action: action) {
            HStack(spacing: 12) {
                if let icon {
                    Image(systemName: icon).dynamicTypeSize(...DynamicTypeSize.xLarge)
                        .frame(width: 24).foregroundStyle(Theme.textSecondary).accessibilityHidden(true)
                }
                let textLayout = typeSize.isAccessibilitySize ? AnyLayout(VStackLayout(alignment: .leading, spacing: 2))
                                                             : AnyLayout(HStackLayout(spacing: 12))
                textLayout {
                    Text(title).font(.body)
                    if !typeSize.isAccessibilitySize { Spacer(minLength: 12) }
                    if let detail {
                        Text(detail).font(.subheadline).foregroundStyle(Theme.textSecondary)
                            .lineLimit(1)
                    }
                }.frame(maxWidth: .infinity, alignment: .leading)
                if badge > 0 {
                    Text("\(badge)")
                        .font(.caption.weight(.bold)).monospacedDigit()
                        .foregroundStyle(.white)
                        .padding(.horizontal, 6)
                        .frame(minWidth: 22, minHeight: 22)
                        .background(Color.red, in: Capsule())
                        .fixedSize()
                        .accessibilityLabel("\(badge) pending")
                }
                Image(systemName: "chevron.right").font(.caption.weight(.semibold))
                    .dynamicTypeSize(...DynamicTypeSize.xxxLarge).foregroundStyle(Theme.textSecondary)
                    .accessibilityHidden(true)
            }
            .padding(.horizontal, 6)
            .padding(.vertical, typeSize.isAccessibilitySize ? 8 : 0)
            .frame(minHeight: 52)
            .contentShape(Rectangle())
        }
        .buttonStyle(BigBlueRowButtonStyle())
    }
}

struct GroupedPanel<Content: View>: View {
    @ViewBuilder let content: () -> Content
    var body: some View {
        VStack(spacing: 0, content: content)
            .padding(.horizontal, 12)
            .padding(.vertical, 6)
            .frame(maxWidth: .infinity)
            .background(Theme.cardSurface, in: RoundedRectangle(cornerRadius: 20, style: .continuous))
            .overlay(
                RoundedRectangle(cornerRadius: 20, style: .continuous)
                    .strokeBorder(Theme.cardStroke, lineWidth: 1)
            )
    }
}

struct RowDivider: View {
    var inset: CGFloat = 42
    var body: some View { Theme.ice.opacity(0.12).frame(height: 0.5).padding(.leading, inset) }
}

/// A condition worth stopping for: what it is, and what to do about it.
struct Notice: View {
    let title: String
    let message: String
    var icon = "info.circle"
    var urgent = false

    var body: some View {
        HStack(alignment: .top, spacing: 12) {
            Image(systemName: icon)
                .font(.body.weight(.semibold))
                .foregroundStyle(urgent ? Theme.error : Theme.accent)
            VStack(alignment: .leading, spacing: 5) {
                Text(title).font(.body.weight(.semibold))
                Note(message)
            }
        }
        .padding(16)
        .frame(maxWidth: .infinity, alignment: .leading)
        .background {
            ZStack {
                RoundedRectangle(cornerRadius: 18, style: .continuous)
                    .fill(Theme.cardSurface)
                if urgent {
                    RoundedRectangle(cornerRadius: 18, style: .continuous)
                        .fill(Theme.error.opacity(0.08))
                }
            }
        }
        .overlay(
            RoundedRectangle(cornerRadius: 18, style: .continuous)
                .strokeBorder(urgent ? Theme.urgentStroke : Theme.cardStroke, lineWidth: urgent ? 1.25 : 1)
        )
        .accessibilityElement(children: .combine)
    }
}

/// A reservoir's four segments, from the machine's reed column.
struct LevelGauge: View {
    let level: Int?

    var body: some View {
        HStack(spacing: 4) {
            ForEach(0..<MachineStatus.segments, id: \.self) { i in
                Capsule().fill(level.map { i < $0 } == true ? Theme.ice : Theme.ice.opacity(0.18)).frame(height: 5)
            }
        }
        .accessibilityElement()
        .accessibilityLabel(level.map { "Reservoir \(Self.word($0).lowercased()), \($0) of 4" } ?? "Reservoir level unknown")
    }

    static func word(_ level: Int) -> String {
        switch level {
        case ...0: "Empty"
        case 1: "Low"
        case 2: "Half"
        case 3: "High"
        default: "Full"
        }
    }
}

/// A flavor's face, in the 43:80 shape both machine displays wear it in.
struct FlavorArtView: View {
    @Environment(BLEManager.self) var ble
    let art: Int
    var height: CGFloat? = nil

    private var cornerRadius: CGFloat {
        guard let height else { return 10 }
        return max(8, min(12, height * 0.06))
    }

    var body: some View {
        Group {
            if let height {
                artContent
                    .frame(width: height * 43 / 80, height: height)
                    .clipped()
            } else {
                Color.clear
                    .aspectRatio(43.0 / 80.0, contentMode: .fit)
                    .overlay { artContent }
                    .clipped()
            }
        }
        .clipShape(RoundedRectangle(cornerRadius: cornerRadius, style: .continuous))
        .overlay(
            RoundedRectangle(cornerRadius: cornerRadius, style: .continuous)
                .strokeBorder(Theme.ice.opacity(0.14), lineWidth: 0.75)
        )
        .accessibilityLabel(art < ble.flavorArt.factory ? "Image \(art + 1)" : "Your picture")
    }

    @ViewBuilder private var artContent: some View {
        if let image = ble.picture(art: art) {
            Image(uiImage: image).resizable().scaledToFill()
        } else {
            ZStack {
                Theme.placeholder
                Image(systemName: "photo").foregroundStyle(Theme.textSecondary)
            }
        }
    }
}

extension BLEManager {
    /// A face by its art index: one of the four this app ships with, or one of
    /// the machine's own pictures as this phone holds it.
    func picture(art: Int) -> UIImage? {
        if art < flavorArt.factory { return UIImage(named: "flavor_\(art + 1)") }
        guard let slot = flavorArt.customSlot(art: art) else { return nil }
        return faces[imageSlots.crc(of: slot)]
    }
}
