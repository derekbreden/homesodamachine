import SwiftUI

/// Big Blue palette. The faucet mark lives in Assets.xcassets/LaunchIcon.
nonisolated enum Theme {
    static let cobalt = Color(red: 23 / 255, green: 73 / 255, blue: 209 / 255) // #1749D1
    static let cobaltHighlight = Color(red: 34 / 255, green: 90 / 255, blue: 228 / 255) // #225AE4
    static let cobaltDepth = Color(red: 17 / 255, green: 56 / 255, blue: 178 / 255) // #1138B2
    static let navy = Color(red: 16 / 255, green: 49 / 255, blue: 156 / 255) // #10319C
    static let deepNavy = Color(red: 11 / 255, green: 35 / 255, blue: 118 / 255) // #0B2376
    static let ice = Color(red: 220 / 255, green: 230 / 255, blue: 255 / 255) // #DCE6FF
    static let orange = Color(red: 255 / 255, green: 145 / 255, blue: 82 / 255) // #FF9152

    static let background = cobalt
    static let surface = navy
    static let cardSurface = Color(red: 13 / 255, green: 42 / 255, blue: 138 / 255).opacity(0.72)
    static let cardStroke = ice.opacity(0.14)
    static let cardHighlightStroke = ice.opacity(0.22)
    static let activeStroke = orange.opacity(0.75)
    static let urgentStroke = error.opacity(0.55)
    static let fieldSurface = deepNavy.opacity(0.68)
    static let glassTint = navy.opacity(0.45)
    static let modalGlassTint = navy.opacity(0.6)

    static let textPrimary = Color.white
    static let textSecondary = ice
    static let accent = orange
    static let onAccent = navy
    static let controlTint = ice
    static let error = Color(red: 1, green: 181 / 255, blue: 181 / 255)

    static let placeholder = navy

    /// Full-bleed Big Blue backdrop with subtle depth so Liquid Glass refracts cleanly.
    static var canvasGradient: LinearGradient {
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

/// Full-bleed Big Blue canvas behind scroll views, sheets, and covers.
struct BigBlueBackdrop: View {
    var body: some View {
        Theme.canvasGradient
            .ignoresSafeArea()
    }
}
