import AppIntents
import SwiftUI
import WidgetKit

// MARK: - Switch Active Flavor Control

nonisolated struct SwitchFlavorControlValue: Sendable {
    let activeFlavorName: String?
}

nonisolated struct SwitchFlavorControlProvider: ControlValueProvider {
    var previewValue: SwitchFlavorControlValue {
        SwitchFlavorControlValue(activeFlavorName: "Diet Mtn Dew")
    }

    func currentValue() async throws -> SwitchFlavorControlValue {
        let active = WidgetSnapshotStore.load()?.flavors.first(where: \.onTap)?.name
        return SwitchFlavorControlValue(activeFlavorName: active)
    }
}

struct SwitchFlavorControl: ControlWidget {
    static let kind = "com.derekbreden.SodaMachine.control.switchFlavor"

    var body: some ControlWidgetConfiguration {
        StaticControlConfiguration(kind: Self.kind, provider: SwitchFlavorControlProvider()) { value in
            ControlWidgetButton(action: SwitchFlavorControlIntent()) {
                Label("Switch Flavor", systemImage: "arrow.triangle.2.circlepath")
            } actionLabel: { isRunning in
                Text(isRunning ? "Switching…" : (value.activeFlavorName ?? "On tap"))
            }
            .tint(Theme.cobalt)
        }
        .displayName("Switch Flavor")
        .description("Switch the flavor on tap on your Soda Machine.")
    }
}

// MARK: - Silence Leak Alarm Control

nonisolated struct SilenceLeakControlValue: Sendable {
    let leakLatched: Bool
    let leakSilenced: Bool
}

nonisolated struct SilenceLeakControlProvider: ControlValueProvider {
    var previewValue: SilenceLeakControlValue {
        SilenceLeakControlValue(leakLatched: false, leakSilenced: false)
    }

    func currentValue() async throws -> SilenceLeakControlValue {
        let snapshot = WidgetSnapshotStore.load()
        return SilenceLeakControlValue(
            leakLatched: snapshot?.leakLatched ?? false,
            leakSilenced: snapshot?.leakSilenced ?? false
        )
    }
}

struct SilenceLeakControl: ControlWidget {
    static let kind = "com.derekbreden.SodaMachine.control.silenceLeak"

    var body: some ControlWidgetConfiguration {
        StaticControlConfiguration(kind: Self.kind, provider: SilenceLeakControlProvider()) { value in
            ControlWidgetButton(action: SilenceLeakControlIntent()) {
                Label("Silence Alarm", systemImage: "bell.slash.fill")
            } actionLabel: { isRunning in
                if isRunning {
                    Text("Silencing…")
                } else if value.leakLatched && !value.leakSilenced {
                    Text("Alarm active")
                } else if value.leakLatched {
                    Text("Silenced")
                } else {
                    Text("Leak watch")
                }
            }
            .tint(value.leakLatched && !value.leakSilenced ? .red : Theme.cobalt)
        }
        .displayName("Silence Leak Alarm")
        .description("Silence a latched water leak alarm on your Soda Machine.")
    }
}
