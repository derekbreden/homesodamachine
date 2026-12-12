import SwiftUI

// Big Blue Liquid Glass primitives mirroring `ios/SodaMachine/SodaMachine/Theme.swift`
// and `Views/AppShell.swift` so Companion views compile standalone and drop into
// `ios/SodaMachine/` with identical palette, strokes, and Liquid Glass buttons.

public nonisolated enum CompanionTheme {
    public static let cobalt = Color(red: 23 / 255, green: 73 / 255, blue: 209 / 255)
    public static let cobaltHighlight = Color(red: 34 / 255, green: 90 / 255, blue: 228 / 255)
    public static let cobaltDepth = Color(red: 17 / 255, green: 56 / 255, blue: 178 / 255)
    public static let navy = Color(red: 16 / 255, green: 49 / 255, blue: 156 / 255)
    public static let deepNavy = Color(red: 11 / 255, green: 35 / 255, blue: 118 / 255)
    public static let ice = Color(red: 220 / 255, green: 230 / 255, blue: 255 / 255)
    public static let orange = Color(red: 255 / 255, green: 145 / 255, blue: 82 / 255)

    public static let cardSurface = Color(red: 13 / 255, green: 42 / 255, blue: 138 / 255).opacity(0.72)
    public static let cardStroke = ice.opacity(0.14)
    public static let activeStroke = orange.opacity(0.80)
    public static let urgentStroke = error.opacity(0.60)
    public static let modalGlassTint = navy.opacity(0.60)

    public static let textPrimary = Color.white
    public static let textSecondary = ice
    public static let accent = orange
    public static let onAccent = navy
    public static let error = Color(red: 1, green: 181 / 255, blue: 181 / 255)
    public static let mint = Color(red: 142 / 255, green: 240 / 255, blue: 194 / 255)

    public static var canvasGradient: LinearGradient {
        LinearGradient(
            stops: [
                .init(color: cobaltHighlight, location: 0.0),
                .init(color: cobalt, location: 0.42),
                .init(color: cobaltDepth, location: 1.0),
            ],
            startPoint: .topLeading,
            endPoint: .bottomTrailing
        )
    }
}

public struct CompanionBigBlueBackdrop: View {
    public init() {}
    public var body: some View {
        CompanionTheme.canvasGradient
            .ignoresSafeArea()
    }
}

public struct CompanionSectionTitle: View {
    let text: String
    public init(_ text: String) { self.text = text }
    public var body: some View {
        Text(text)
            .font(.subheadline.weight(.medium))
            .foregroundStyle(CompanionTheme.textSecondary)
            .frame(maxWidth: .infinity, alignment: .leading)
            .accessibilityAddTraits(.isHeader)
    }
}

public struct CompanionNote: View {
    let text: String
    public init(_ text: String) { self.text = text }
    public var body: some View {
        Text(text)
            .font(.subheadline)
            .foregroundStyle(CompanionTheme.textSecondary)
            .fixedSize(horizontal: false, vertical: true)
            .frame(maxWidth: .infinity, alignment: .leading)
    }
}

public struct CompanionPanel<Content: View>: View {
    var highlighted: Bool = false
    @ViewBuilder let content: () -> Content

    public init(highlighted: Bool = false, @ViewBuilder content: @escaping () -> Content) {
        self.highlighted = highlighted
        self.content = content
    }

    public var body: some View {
        VStack(alignment: .leading, spacing: 14, content: content)
            .padding(20)
            .frame(maxWidth: .infinity, alignment: .leading)
            .background(
                CompanionTheme.cardSurface,
                in: RoundedRectangle(cornerRadius: 20, style: .continuous)
            )
            .overlay(
                RoundedRectangle(cornerRadius: 20, style: .continuous)
                    .strokeBorder(
                        highlighted ? CompanionTheme.activeStroke : CompanionTheme.cardStroke,
                        lineWidth: highlighted ? 1.5 : 1
                    )
            )
    }
}

public struct CompanionNotice: View {
    let title: String
    let message: String
    var icon: String = "info.circle"
    var urgent: Bool = false

    public init(title: String, message: String, icon: String = "info.circle", urgent: Bool = false) {
        self.title = title
        self.message = message
        self.icon = icon
        self.urgent = urgent
    }

    public var body: some View {
        HStack(alignment: .top, spacing: 12) {
            Image(systemName: icon)
                .font(.body.weight(.semibold))
                .foregroundStyle(urgent ? CompanionTheme.error : CompanionTheme.accent)
            VStack(alignment: .leading, spacing: 5) {
                Text(title)
                    .font(.body.weight(.semibold))
                    .foregroundStyle(CompanionTheme.textPrimary)
                CompanionNote(message)
            }
        }
        .padding(16)
        .frame(maxWidth: .infinity, alignment: .leading)
        .background {
            ZStack {
                RoundedRectangle(cornerRadius: 18, style: .continuous)
                    .fill(CompanionTheme.cardSurface)
                if urgent {
                    RoundedRectangle(cornerRadius: 18, style: .continuous)
                        .fill(CompanionTheme.error.opacity(0.08))
                }
            }
        }
        .overlay(
            RoundedRectangle(cornerRadius: 18, style: .continuous)
                .strokeBorder(
                    urgent ? CompanionTheme.urgentStroke : CompanionTheme.cardStroke,
                    lineWidth: urgent ? 1.25 : 1
                )
        )
        .accessibilityElement(children: .combine)
    }
}

public struct CompanionBadgePill: View {
    let text: String
    var icon: String? = nil
    var tint: Color = CompanionTheme.ice

    public init(_ text: String, icon: String? = nil, tint: Color = CompanionTheme.ice) {
        self.text = text
        self.icon = icon
        self.tint = tint
    }

    public var body: some View {
        HStack(spacing: 6) {
            if let icon {
                Image(systemName: icon)
                    .font(.caption.weight(.semibold))
            }
            Text(text)
                .font(.caption.weight(.semibold))
        }
        .foregroundStyle(tint)
        .padding(.horizontal, 10)
        .padding(.vertical, 5)
        .background(tint.opacity(0.14), in: Capsule())
        .overlay(Capsule().strokeBorder(tint.opacity(0.28), lineWidth: 0.75))
    }
}

public struct CompanionActionButton: View {
    let title: String
    var primary: Bool = true
    var working: Bool = false
    let action: () -> Void

    public init(title: String, primary: Bool = true, working: Bool = false, action: @escaping () -> Void) {
        self.title = title
        self.primary = primary
        self.working = working
        self.action = action
    }

    public var body: some View {
        Group {
            if primary {
                Button(action: action) { buttonLabel }
                    .buttonStyle(.glassProminent)
                    .tint(CompanionTheme.accent)
            } else {
                Button(action: action) { buttonLabel }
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
            if working {
                ProgressView().tint(primary ? CompanionTheme.onAccent : CompanionTheme.textPrimary)
            }
        }
        .font(.body.weight(.semibold))
        .multilineTextAlignment(.center)
        .frame(maxWidth: .infinity, minHeight: 30)
        .foregroundStyle(primary ? CompanionTheme.onAccent : CompanionTheme.textPrimary)
    }
}

/// Inline conflict resolution matching `EXPERIENCE.md`: **Use mine** vs **Keep machine’s setting**.
public struct CompanionSettingConflictCard: View {
    let settingTitle: String
    let machineSummary: String
    let useMine: () -> Void
    let keepMachine: () -> Void

    public init(
        settingTitle: String,
        machineSummary: String,
        useMine: @escaping () -> Void,
        keepMachine: @escaping () -> Void
    ) {
        self.settingTitle = settingTitle
        self.machineSummary = machineSummary
        self.useMine = useMine
        self.keepMachine = keepMachine
    }

    public var body: some View {
        CompanionPanel(highlighted: true) {
            Label("Changed from another source", systemImage: "exclamationmark.triangle.fill")
                .font(.headline)
                .foregroundStyle(CompanionTheme.accent)
            CompanionNote("Companion now has \(machineSummary) for \(settingTitle). Your choice is kept here.")
            GlassEffectContainer(spacing: 12) {
                HStack(spacing: 12) {
                    Button("Use mine", action: useMine)
                        .buttonStyle(.glassProminent)
                        .tint(CompanionTheme.accent)
                        .foregroundStyle(CompanionTheme.onAccent)
                    Button("Keep machine’s setting", action: keepMachine)
                        .buttonStyle(.glass)
                        .foregroundStyle(CompanionTheme.textPrimary)
                }
                .buttonBorderShape(.capsule)
                .frame(minHeight: 44)
            }
        }
    }
}

/// Liquid Glass Trust modal mirroring `ios/SodaMachine/SodaMachine/Views/TrustAskOverlay.swift`.
public struct CompanionTrustOverlay: View {
    let ask: CompanionTrustAsk
    let onRetry: () -> Void
    let onCancel: () -> Void

    public init(ask: CompanionTrustAsk, onRetry: @escaping () -> Void, onCancel: @escaping () -> Void) {
        self.ask = ask
        self.onRetry = onRetry
        self.onCancel = onCancel
    }

    public var body: some View {
        ZStack {
            Color.black.opacity(0.45).ignoresSafeArea()
            GlassEffectContainer(spacing: 16) {
                VStack(alignment: .leading, spacing: 12) {
                    Label(ask.title, systemImage: ask.ended == .declined ? "exclamationmark.octagon.fill" : "hand.raised")
                        .font(.headline)
                        .foregroundStyle(ask.ended == .declined ? CompanionTheme.accent : CompanionTheme.textPrimary)
                    CompanionNote("Tap Trust on Companion’s 1.47\" brow display \(ask.purpose).")
                    if ask.askingConfirmedByDisplay, ask.ended == nil {
                        Text("Request ends in \(ask.remainingSeconds) seconds")
                            .font(.caption.monospacedDigit())
                            .foregroundStyle(CompanionTheme.textSecondary)
                    }
                    HStack(spacing: 12) {
                        if ask.ended != nil {
                            Button(ask.retryAfterSeconds > 0 ? "Ask again in \(ask.retryAfterSeconds)s" : "Ask again", action: onRetry)
                                .buttonStyle(.glassProminent)
                                .tint(CompanionTheme.accent)
                                .foregroundStyle(CompanionTheme.onAccent)
                                .disabled(ask.retryAfterSeconds > 0)
                        }
                        Button(ask.ended == nil ? "Cancel request" : "Close", action: onCancel)
                            .buttonStyle(.glass)
                            .foregroundStyle(CompanionTheme.textPrimary)
                    }
                    .buttonBorderShape(.capsule)
                }
                .padding(24)
                .frame(maxWidth: 420)
                .glassEffect(.regular.tint(CompanionTheme.modalGlassTint), in: .rect(cornerRadius: 24))
            }
            .padding(24)
        }
    }
}
