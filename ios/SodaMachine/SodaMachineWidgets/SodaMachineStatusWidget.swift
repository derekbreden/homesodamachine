import SwiftUI
import WidgetKit

nonisolated struct SodaMachineStatusEntry: TimelineEntry, Sendable {
    let date: Date
    let snapshot: WidgetMachineSnapshot?
    let isPlaceholder: Bool
}

nonisolated struct SodaMachineStatusProvider: TimelineProvider {
    func placeholder(in context: Context) -> SodaMachineStatusEntry {
        SodaMachineStatusEntry(date: .now, snapshot: .placeholder, isPlaceholder: true)
    }

    func getSnapshot(in context: Context, completion: @escaping @Sendable (SodaMachineStatusEntry) -> Void) {
        let snapshot = WidgetSnapshotStore.load() ?? (context.isPreview ? .placeholder : nil)
        completion(SodaMachineStatusEntry(date: .now, snapshot: snapshot, isPlaceholder: false))
    }

    func getTimeline(in context: Context, completion: @escaping @Sendable (Timeline<SodaMachineStatusEntry>) -> Void) {
        let now = Date()
        let snapshot = WidgetSnapshotStore.load()
        let entry = SodaMachineStatusEntry(date: now, snapshot: snapshot, isPlaceholder: false)

        var nextRefresh = now.addingTimeInterval(15 * 60)
        if let coolingEnd = snapshot?.startupCoolingEndDate, coolingEnd > now {
            nextRefresh = min(nextRefresh, coolingEnd.addingTimeInterval(2))
        }
        if let opEnd = snapshot?.activeOperation?.targetDate, opEnd > now {
            nextRefresh = min(nextRefresh, opEnd.addingTimeInterval(2))
        }

        completion(Timeline(entries: [entry], policy: .after(nextRefresh)))
    }
}

struct SodaMachineStatusWidget: Widget {
    static let kind = "com.derekbreden.SodaMachine.statusWidget"

    var body: some WidgetConfiguration {
        StaticConfiguration(kind: Self.kind, provider: SodaMachineStatusProvider()) { entry in
            SodaMachineStatusWidgetView(entry: entry)
        }
        .configurationDisplayName("Soda Machine")
        .description("Tank temperature, cooling status, active flavor, reservoir levels, and urgent alerts.")
        .supportedFamilies([
            .systemSmall,
            .systemMedium,
            .accessoryRectangular,
            .accessoryCircular,
            .accessoryInline,
        ])
    }
}

// MARK: - Views

private struct SodaMachineStatusWidgetView: View {
    @Environment(\.widgetFamily) private var family
    @Environment(\.widgetRenderingMode) private var renderingMode
    let entry: SodaMachineStatusEntry

    private var isFullColor: Bool { renderingMode == .fullColor }

    private var deepLinkURL: URL {
        guard let snapshot = entry.snapshot else {
            return AppDeepLink.machine(unit: nil).url
        }
        if snapshot.hasUrgentAlert {
            return AppDeepLink.waterSensors(unit: snapshot.unit).url
        }
        return AppDeepLink.machine(unit: snapshot.unit).url
    }

    var body: some View {
        Group {
            if let snapshot = entry.snapshot {
                content(for: snapshot)
            } else {
                emptyState
            }
        }
        .widgetURL(deepLinkURL)
        .containerBackground(for: .widget) {
            widgetBackground
        }
    }

    @ViewBuilder
    private var widgetBackground: some View {
        if isFullColor {
            LinearGradient(
                colors: [Theme.cobalt, Theme.navy],
                startPoint: .topLeading,
                endPoint: .bottomTrailing
            )
        } else {
            Color.clear
        }
    }

    @ViewBuilder
    private func content(for snapshot: WidgetMachineSnapshot) -> some View {
        switch family {
        case .systemSmall:
            SmallStatusView(snapshot: snapshot, isFullColor: isFullColor)
        case .systemMedium:
            MediumStatusView(snapshot: snapshot, isFullColor: isFullColor)
        case .accessoryRectangular:
            AccessoryRectangularView(snapshot: snapshot)
        case .accessoryCircular:
            AccessoryCircularView(snapshot: snapshot)
        case .accessoryInline:
            AccessoryInlineView(snapshot: snapshot)
        default:
            SmallStatusView(snapshot: snapshot, isFullColor: isFullColor)
        }
    }

    @ViewBuilder
    private var emptyState: some View {
        switch family {
        case .accessoryCircular:
            ZStack {
                AccessoryWidgetBackground()
                VStack(spacing: 2) {
                    Image(systemName: "drop.fill")
                        .font(.callout)
                        .widgetAccentable()
                    Text("Soda")
                        .font(.caption2.weight(.medium))
                }
            }
        case .accessoryInline:
            Label("Open Soda Machine", systemImage: "drop.fill")
        case .accessoryRectangular:
            VStack(alignment: .leading, spacing: 2) {
                Label("Soda Machine", systemImage: "drop.fill")
                    .font(.caption.weight(.semibold))
                    .widgetAccentable()
                Text("Open Soda Machine to connect")
                    .font(.caption2)
                    .foregroundStyle(.secondary)
                    .lineLimit(2)
            }
            .frame(maxWidth: .infinity, alignment: .leading)
        default:
            VStack(alignment: .leading, spacing: 8) {
                HStack {
                    Image(systemName: "drop.fill")
                        .font(.title3)
                        .foregroundStyle(isFullColor ? Theme.accent : .primary)
                        .widgetAccentable()
                    Spacer()
                }
                Spacer(minLength: 0)
                Text("Soda Machine")
                    .font(.headline)
                    .foregroundStyle(isFullColor ? Theme.textPrimary : .primary)
                Text("Open Soda Machine to connect")
                    .font(.caption)
                    .foregroundStyle(isFullColor ? Theme.ice : .secondary)
                    .fixedSize(horizontal: false, vertical: true)
            }
            .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .leading)
        }
    }
}

// MARK: - System Small

private struct SmallStatusView: View {
    let snapshot: WidgetMachineSnapshot
    let isFullColor: Bool

    private var activeFlavor: WidgetFlavorSnapshot? {
        snapshot.flavors.first(where: \.onTap) ?? snapshot.flavors.first
    }

    var body: some View {
        VStack(alignment: .leading, spacing: 6) {
            HStack(spacing: 6) {
                Text(snapshot.name)
                    .font(.caption.weight(.semibold))
                    .foregroundStyle(isFullColor ? Theme.ice : .secondary)
                    .lineLimit(1)
                Spacer(minLength: 2)
                Image(systemName: snapshot.hasUrgentAlert ? "exclamationmark.triangle.fill" : snapshot.coolingSymbol)
                    .font(.caption.weight(.semibold))
                    .foregroundStyle(headerIconColor)
                    .widgetAccentable()
            }

            if snapshot.hasUrgentAlert {
                UrgentBannerCompact(title: snapshot.urgentTitle ?? "Check machine", isFullColor: isFullColor)
            }

            HStack(alignment: .firstTextBaseline, spacing: 4) {
                Text(snapshot.formattedTankTemperature)
                    .font(.system(size: snapshot.hasUrgentAlert ? 24 : 30, weight: .semibold, design: .rounded))
                    .monospacedDigit()
                    .foregroundStyle(isFullColor ? Theme.textPrimary : .primary)
                    .minimumScaleFactor(0.75)
                    .lineLimit(1)
                    .widgetAccentable()
                if !snapshot.hasUrgentAlert && !snapshot.connected && !snapshot.isDemo {
                    Text("Last")
                        .font(.caption2)
                        .foregroundStyle(isFullColor ? Theme.ice.opacity(0.8) : .secondary)
                }
            }

            Spacer(minLength: 0)

            if let op = snapshot.activeOperation, !snapshot.hasUrgentAlert {
                HStack(spacing: 5) {
                    Image(systemName: op.symbol)
                        .font(.caption2.weight(.semibold))
                        .foregroundStyle(isFullColor ? Theme.accent : .primary)
                        .widgetAccentable()
                    Text(op.title)
                        .font(.caption2.weight(.medium))
                        .foregroundStyle(isFullColor ? Theme.textPrimary : .primary)
                        .lineLimit(1)
                }
            } else if let flavor = activeFlavor {
                VStack(alignment: .leading, spacing: 4) {
                    HStack(spacing: 4) {
                        Text(flavor.name)
                            .font(.caption.weight(.semibold))
                            .foregroundStyle(isFullColor ? Theme.textPrimary : .primary)
                            .lineLimit(1)
                        Spacer(minLength: 2)
                        if let ratio = flavor.ratio {
                            Text("1:\(ratio)")
                                .font(.caption2.weight(.medium))
                                .monospacedDigit()
                                .foregroundStyle(isFullColor ? Theme.accent : .secondary)
                                .widgetAccentable()
                        }
                    }
                    WidgetLevelGauge(level: flavor.level, highlight: flavor.onTap, isFullColor: isFullColor)
                }
            }
        }
        .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .leading)
    }

    private var headerIconColor: Color {
        if !isFullColor { return .primary }
        if snapshot.hasUrgentAlert { return .red }
        if snapshot.coolingUrgent { return Theme.accent }
        return Theme.ice
    }
}

// MARK: - System Medium

private struct MediumStatusView: View {
    let snapshot: WidgetMachineSnapshot
    let isFullColor: Bool

    var body: some View {
        VStack(alignment: .leading, spacing: 8) {
            HStack(alignment: .center, spacing: 10) {
                VStack(alignment: .leading, spacing: 2) {
                    HStack(spacing: 6) {
                        Text(snapshot.name)
                            .font(.subheadline.weight(.semibold))
                            .foregroundStyle(isFullColor ? Theme.textPrimary : .primary)
                            .lineLimit(1)
                        if !snapshot.connected && !snapshot.isDemo {
                            Text("Last known")
                                .font(.caption2)
                                .foregroundStyle(isFullColor ? Theme.ice.opacity(0.75) : .secondary)
                        }
                    }
                    HStack(spacing: 5) {
                        Image(systemName: snapshot.coolingSymbol)
                            .font(.caption2.weight(.semibold))
                            .foregroundStyle(coolingTint)
                            .widgetAccentable()
                        Text(snapshot.activeOperation?.title ?? snapshot.coolingLabel)
                            .font(.caption)
                            .foregroundStyle(isFullColor ? Theme.ice : .secondary)
                            .lineLimit(1)
                    }
                }

                Spacer(minLength: 4)

                Text(snapshot.formattedTankTemperature)
                    .font(.system(size: 32, weight: .semibold, design: .rounded))
                    .monospacedDigit()
                    .foregroundStyle(isFullColor ? Theme.textPrimary : .primary)
                    .minimumScaleFactor(0.75)
                    .lineLimit(1)
                    .widgetAccentable()
            }

            if snapshot.hasUrgentAlert {
                UrgentBannerWide(title: snapshot.urgentTitle ?? "Attention needed", isFullColor: isFullColor)
            }

            if !snapshot.flavors.isEmpty {
                HStack(spacing: 8) {
                    ForEach(Array(snapshot.flavors.prefix(2)), id: \.channel) { flavor in
                        FlavorTileView(
                            flavor: flavor,
                            compact: snapshot.hasUrgentAlert,
                            isFullColor: isFullColor
                        )
                    }
                }
            } else {
                Spacer(minLength: 0)
            }
        }
        .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .leading)
    }

    private var coolingTint: Color {
        if !isFullColor { return .primary }
        return snapshot.coolingUrgent ? Theme.accent : Theme.ice
    }
}

private struct FlavorTileView: View {
    let flavor: WidgetFlavorSnapshot
    let compact: Bool
    let isFullColor: Bool

    var body: some View {
        VStack(alignment: .leading, spacing: compact ? 4 : 6) {
            HStack(spacing: 4) {
                if flavor.onTap {
                    Image(systemName: "drop.fill")
                        .font(.caption2)
                        .foregroundStyle(isFullColor ? Theme.accent : .primary)
                        .widgetAccentable()
                }
                Text(flavor.name)
                    .font(.caption.weight(.semibold))
                    .foregroundStyle(isFullColor ? Theme.textPrimary : .primary)
                    .lineLimit(1)
                Spacer(minLength: 2)
                if let ratio = flavor.ratio {
                    Text("1:\(ratio)")
                        .font(.caption2.weight(.semibold))
                        .monospacedDigit()
                        .foregroundStyle(isFullColor ? (flavor.onTap ? Theme.accent : Theme.ice) : .secondary)
                        .widgetAccentable(flavor.onTap)
                }
            }

            WidgetLevelGauge(level: flavor.level, highlight: flavor.onTap, isFullColor: isFullColor)

            if !compact {
                HStack {
                    Text(flavor.onTap ? "On tap" : "Standby")
                        .font(.caption2.weight(flavor.onTap ? .semibold : .regular))
                        .foregroundStyle(isFullColor ? (flavor.onTap ? Theme.accent : Theme.ice.opacity(0.75)) : .secondary)
                        .widgetAccentable(flavor.onTap)
                    Spacer(minLength: 2)
                    Text(WidgetLevelGauge.word(for: flavor.level))
                        .font(.caption2)
                        .foregroundStyle(isFullColor ? Theme.ice : .secondary)
                }
            }
        }
        .padding(.horizontal, 10)
        .padding(.vertical, compact ? 6 : 8)
        .frame(maxWidth: .infinity, alignment: .leading)
        .background(tileBackground, in: RoundedRectangle(cornerRadius: 12, style: .continuous))
        .overlay(
            RoundedRectangle(cornerRadius: 12, style: .continuous)
                .strokeBorder(tileBorder, lineWidth: flavor.onTap ? 1.2 : 0.6)
        )
    }

    private var tileBackground: Color {
        if isFullColor {
            return Theme.navy.opacity(0.65)
        }
        return Color.primary.opacity(0.08)
    }

    private var tileBorder: Color {
        if isFullColor {
            return flavor.onTap ? Theme.accent.opacity(0.8) : Theme.ice.opacity(0.18)
        }
        return flavor.onTap ? Color.primary.opacity(0.55) : Color.primary.opacity(0.18)
    }
}

// MARK: - Lock Screen Accessories

private struct AccessoryRectangularView: View {
    let snapshot: WidgetMachineSnapshot

    private var activeFlavor: WidgetFlavorSnapshot? {
        snapshot.flavors.first(where: \.onTap) ?? snapshot.flavors.first
    }

    var body: some View {
        VStack(alignment: .leading, spacing: 3) {
            HStack(spacing: 4) {
                Image(systemName: snapshot.hasUrgentAlert ? "exclamationmark.triangle.fill" : snapshot.coolingSymbol)
                    .font(.caption.weight(.semibold))
                    .widgetAccentable()
                Text(snapshot.name)
                    .font(.caption.weight(.semibold))
                    .lineLimit(1)
                Spacer(minLength: 2)
                Text(snapshot.formattedTankTemperature)
                    .font(.caption.weight(.bold))
                    .monospacedDigit()
                    .widgetAccentable()
            }

            if snapshot.hasUrgentAlert {
                Text(snapshot.urgentTitle ?? "Check machine")
                    .font(.caption2.weight(.semibold))
                    .lineLimit(1)
                    .widgetAccentable()
            } else if let flavor = activeFlavor {
                HStack(spacing: 4) {
                    Text(flavor.name)
                        .font(.caption2)
                        .lineLimit(1)
                    if let ratio = flavor.ratio {
                        Text("1:\(ratio)")
                            .font(.caption2.weight(.medium))
                            .monospacedDigit()
                            .foregroundStyle(.secondary)
                    }
                }
                WidgetLevelGauge(level: flavor.level, highlight: true, isFullColor: false)
            } else {
                Text(snapshot.coolingLabel)
                    .font(.caption2)
                    .foregroundStyle(.secondary)
                    .lineLimit(1)
            }
        }
        .frame(maxWidth: .infinity, alignment: .leading)
    }
}

private struct AccessoryCircularView: View {
    let snapshot: WidgetMachineSnapshot

    var body: some View {
        ZStack {
            AccessoryWidgetBackground()
            if snapshot.hasUrgentAlert {
                VStack(spacing: 2) {
                    Image(systemName: "exclamationmark.triangle.fill")
                        .font(.body)
                        .widgetAccentable()
                    Text("Alert")
                        .font(.caption2.weight(.semibold))
                }
            } else {
                VStack(spacing: 1) {
                    Image(systemName: snapshot.coolingSymbol)
                        .font(.caption2.weight(.semibold))
                        .widgetAccentable()
                    Text(snapshot.formattedTankTemperature)
                        .font(.system(.headline, design: .rounded).weight(.semibold))
                        .monospacedDigit()
                        .minimumScaleFactor(0.65)
                        .lineLimit(1)
                        .widgetAccentable()
                }
                .padding(.horizontal, 4)
            }
        }
    }
}

private struct AccessoryInlineView: View {
    let snapshot: WidgetMachineSnapshot

    private var activeFlavor: WidgetFlavorSnapshot? {
        snapshot.flavors.first(where: \.onTap) ?? snapshot.flavors.first
    }

    var body: some View {
        if snapshot.hasUrgentAlert {
            Label("\(snapshot.name): \(snapshot.urgentTitle ?? "Alert")", systemImage: "exclamationmark.triangle.fill")
        } else if let flavor = activeFlavor {
            Label("\(snapshot.formattedTankTemperature) · \(flavor.name)", systemImage: snapshot.coolingSymbol)
        } else {
            Label("\(snapshot.name) \(snapshot.formattedTankTemperature)", systemImage: snapshot.coolingSymbol)
        }
    }
}

// MARK: - Shared Widget Components

private struct UrgentBannerCompact: View {
    let title: String
    let isFullColor: Bool

    var body: some View {
        HStack(spacing: 4) {
            Image(systemName: "exclamationmark.triangle.fill")
                .font(.caption2)
                .widgetAccentable()
            Text(title)
                .font(.caption2.weight(.semibold))
                .lineLimit(1)
        }
        .foregroundStyle(isFullColor ? Color.white : .primary)
        .padding(.horizontal, 7)
        .padding(.vertical, 3)
        .frame(maxWidth: .infinity, alignment: .leading)
        .background(
            isFullColor ? Color.red.opacity(0.85) : Color.primary.opacity(0.16),
            in: Capsule()
        )
    }
}

private struct UrgentBannerWide: View {
    let title: String
    let isFullColor: Bool

    var body: some View {
        HStack(spacing: 6) {
            Image(systemName: "exclamationmark.triangle.fill")
                .font(.caption.weight(.semibold))
                .widgetAccentable()
            Text(title)
                .font(.caption.weight(.semibold))
                .lineLimit(1)
            Spacer(minLength: 4)
            Text("Inspect")
                .font(.caption2.weight(.medium))
                .opacity(0.9)
        }
        .foregroundStyle(isFullColor ? Color.white : .primary)
        .padding(.horizontal, 10)
        .padding(.vertical, 5)
        .frame(maxWidth: .infinity, alignment: .leading)
        .background(
            isFullColor ? Color.red.opacity(0.85) : Color.primary.opacity(0.16),
            in: RoundedRectangle(cornerRadius: 9, style: .continuous)
        )
    }
}

private struct WidgetLevelGauge: View {
    let level: Int?
    let highlight: Bool
    let isFullColor: Bool

    private static let segments = 4

    var body: some View {
        HStack(spacing: 3) {
            ForEach(0..<Self.segments, id: \.self) { index in
                let filled = level.map { index < $0 } == true
                Capsule()
                    .fill(segmentColor(filled: filled))
                    .frame(height: 4)
                    .widgetAccentable(filled && highlight)
            }
        }
        .accessibilityElement()
        .accessibilityLabel(
            level.map { "Reservoir \(Self.word(for: $0).lowercased()), \($0) of 4" }
                ?? "Reservoir level unknown"
        )
    }

    private func segmentColor(filled: Bool) -> Color {
        if !isFullColor {
            return filled ? .primary : .primary.opacity(0.22)
        }
        if !filled {
            return Theme.ice.opacity(0.2)
        }
        if let level, level <= 1 {
            return Theme.accent
        }
        return highlight ? Theme.accent : Theme.ice
    }

    static func word(for level: Int?) -> String {
        guard let level else { return "—" }
        switch level {
        case ...0: return "Empty"
        case 1: return "Low"
        case 2: return "Half"
        case 3: return "High"
        default: return "Full"
        }
    }
}
