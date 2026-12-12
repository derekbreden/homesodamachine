# Home Soda Machine Companion — iOS Extension Package

Standalone Swift 6 / iOS 27.1+ Liquid Glass package extending the Home Soda Machine iOS app (`ios/SodaMachine/`) for **`HardwareKind.companion`**. Kept isolated under `companion/ios/` so `ios/SodaMachine/SodaMachine.xcodeproj` remains untouched until integration.

---

## Directory Layout

```text
companion/ios/
├── EXPERIENCE_COMPANION.md                  # Full Companion UX & App Store 3.1.3(f) spec
├── README.md                                # Architecture, XcodeGen integration map & live proof
├── Sources/
│   ├── CompanionCore/                       # Pure Foundation/Observation Swift 6 core (UIKit/BLE-free)
│   │   ├── CompanionModels.swift            # HardwareKind.companion, ActiveChannel, Arrhenius freshness,
│   │   │                                    # CupProfile, PrivacyHardwareState, MagicPlanStatus (3.1.3(f)),
│   │   │                                    # PourAuditThumbnail, SettingRevision & CompanionEditSession
│   │   ├── CompanionWireCodec.swift         # Byte-for-byte HDLC + CRC-16/CCITT-FALSE codec matching
│   │   │                                    # companion/firmware/lib/companion_policy/wire_protocol.cpp
│   │   └── CompanionDemoMachine.swift       # Full offline Demo state + 11 -demoPage preview states
│   └── CompanionViews/                      # iOS 27.1+ Liquid Glass SwiftUI views (Big Blue palette)
│       ├── CompanionDesignSystem.swift      # Big Blue Liquid Glass primitives matching Theme.swift/AppShell.swift
│       ├── CompanionMachineView.swift       # Machine tab: dual 440 mL bottles, freshness, Plain Water, shutter, cups
│       ├── CompanionCareView.swift          # Care tab: BLE-gated Swap & Prime, 6.0 s Cup Rinse, Tap Cal, Scale Check
│       ├── CompanionPrivacyView.swift       # Settings -> Camera & Privacy: shutter, CAM_EN, 0 B ZDR, local-RAM 10 pours
│       ├── CompanionMagicPlanView.swift     # Settings -> Magic Plan: 100% read-only Guideline 3.1.3(f) status/coverage
│       └── CompanionCupProfilesView.swift   # Settings/Machine -> Cup Profiles (Derek's 20 oz Navy Yeti, etc.)
└── Tests/
    └── CompanionChecks.swift                # Compiled macOS Swift 6 verification suite (94/94 checks)
```

---

## Integration Map into `ios/SodaMachine/project.yml`

When wiring Companion into the shipping `SodaMachine` app target, no fourth tab is added and all 3 targets keep `SWIFT_VERSION: "6.0"`, `SWIFT_DEFAULT_ACTOR_ISOLATION: MainActor`, and `SWIFT_APPROACHABLE_CONCURRENCY: YES`:

1. **XcodeGen (`ios/SodaMachine/project.yml`):**
   - **`SodaMachine` target:** Add `../../companion/ios/Sources/CompanionCore` and `../../companion/ios/Sources/CompanionViews` under `sources` (or move files into `SodaMachine/Core/Companion/` and `SodaMachine/Views/Companion/` and map `CompanionTheme` / `CompanionPanel` / `CompanionActionButton` / `CompanionNotice` directly to `Theme`, `Panel`, `ActionButton`, and `Notice`).
   - **`SodaMachineWidgets` target:** Add `CompanionModels.swift` (pure `Foundation` + `nonisolated Sendable`, zero `UIKit`/`BLE` imports) to `SodaMachineWidgets.sources` so Status Widgets and Live Activities can display `HardwareKind.companion`, `ActiveChannel.plainWater`, bottle percentages, and shutter state.
   - **`SodaMachineTests` & `hsm-peripheral ios-checks`:** Include `CompanionModels.swift`, `CompanionWireCodec.swift`, `CompanionDemoMachine.swift`, and `CompanionChecks.swift` in the macOS pure-Foundation check invocation.
   - Run `xcodegen generate` inside `ios/SodaMachine/` after adding sources.

2. **Navigation & Shell Wiring (`Core/Navigation.swift`, `Views/AppShell.swift`):**
   - Extend `MachineModel` with `.companion = 3` (matching `HardwareKind.companion`).
   - In `TabStack`, switch root views by `directory.current?.model`:
     - `.machine` -> `CompanionMachineView`
     - `.care` -> `CompanionCareView`
     - `.settings` -> `SettingsHomeView` with three Companion `SettingsRow` entries (`Camera & Privacy`, `Cup Profiles`, `Magic Plan`) inside `Your machine`.
   - Extend `AppRoute` with `.companionPrivacy`, `.companionMagicPlan`, and `.companionCupProfiles`, and register the 11 `CompanionDemoPage` targets (`companion-machine`, `companion-shutter-closed`, `companion-care`, `companion-care-remote`, `companion-rinse-a`, `companion-swap-a`, `companion-tap-cal`, `companion-scale`, `companion-privacy`, `companion-magic`, `companion-cups`) in `RootView.openDemoPage()`.

3. **Transport & Protocol Bridge (`BLE/BLEManager.swift`, `BLE/MachineBridge.swift`):**
   - Route Companion BLE NUS (`6E400001-B5A3-F393-E0A9-E50E24DCCA9E`) and Local Wi-Fi byte streams into `CompanionFrameDecoder`.
   - Set `CareCommandFrame.bleProximityVerified = ble.isNearMachine` so remote LAN/Cloud connections can never trigger wet Care runs.
   - Fetch volatile CM4 RAM pour audit thumbnails (`PourAuditThumbnail`) strictly over BLE or Local Wi-Fi (never via Cloud Relay).

---

## Live Verification Proof

Verified on macOS (`arm64-apple-macosx27.2.0`) with **Apple Swift 6.4.2** (`swift-driver 1.168.6`) and **iPhoneSimulator 27.2 SDK**:

### 1. macOS Swift 6 Core & Firmware-Parity Verification Suite (`94/94 PASS`)

```bash
swiftc -swift-version 6 \
  companion/ios/Sources/CompanionCore/*.swift \
  companion/ios/Tests/CompanionChecks.swift \
  -o /tmp/CompanionChecks && /tmp/CompanionChecks
```

```text
94/94 Companion iOS Swift 6 checks passed
```

Also verified with `-default-isolation MainActor` (matching `ios/SodaMachine/project.yml`):

```bash
swiftc -swift-version 6 -default-isolation MainActor \
  companion/ios/Sources/CompanionCore/*.swift \
  companion/ios/Tests/CompanionChecks.swift \
  -o /tmp/CompanionChecks && /tmp/CompanionChecks
```

```text
94/94 Companion iOS Swift 6 checks passed
```

Covered assertions:
- **Byte-for-byte C++ firmware wire parity:** `crc16Ccitt("123456789") == 0x29B1` and exact encoded payload + HDLC/CRC16 byte vectors verified against compiled `companion/firmware/lib/companion_policy/wire_protocol.cpp` for all 8 `MsgType` frames (`PourAuthLease` w/ `0x7E`/`0x7D` byte stuffing, `Telemetry`, `PrivacyStatus`, `SettingSetIf`, `SettingAck`, `DisplayState`, `DisplayInput`, `CareCommand`), CRC corruption rejection + immediate stream resync, single-`0x7E` back-to-back framing, HDLC abort (`0x7D 0x7E`), and invalid enum rejection.
- **Atomic `SettingRevision` (`SET_IF`) & Conflict Resolution:** Boot-epoch packing, `bootEpoch == 0` storage error, out-of-range rejection, equal-byte ABA revision increment, stale-token immunity, **Use mine** rebase, and **Keep machine’s setting** adoption.
- **Exact Arrhenius & Bottle Freshness Parity:** Pepsi Zero Sugar `pepsiZeroArrheniusFactor` matching `bottle_lifecycle.cpp` to `1e-12` at `4 °C` (`0.124508x`), `23 °C` (`1.000000x`), `28 °C` (`1.656266x`), and `[0, 60] °C` clamps; `degreeCHours` accumulation; Diet Mountain Dew `14 d / 21 d` alerts; Diet Pepsi `60 d`; Full-Sugar `7 d` rinse reminder; low/empty bottle thresholds.
- **Plain Water, Privacy Shutter & BLE-Proximity Guarantees:** `Plain Water` `0.00 mL` bypass; shutter-closed `5V_CM4 = 0.0 V` + volatile RAM wipe + offline Mode D/Scale retention; `0.000 V` detached pogo dead-rail; BLE-proximity enforcement on `6.0 s` Cup Rinse (`< 6.5 s` `ATtiny202` ceiling); local-only RAM thumbnails (empty over Cloud Relay).
- **App Store Guideline 3.1.3(f) Static Audit:** Scans all 6 SwiftUI view files under `Sources/CompanionViews/` and verifies zero Stripe/checkout URLs, external `Link`/`openURL` calls, pricing amounts, or purchase/subscribe CTAs.

### 2. iOS 27.1+ Liquid Glass SwiftUI Typecheck (`0 errors, 0 warnings`)

```bash
swiftc -typecheck -swift-version 6 -default-isolation MainActor \
  -sdk "$(xcrun --sdk iphonesimulator --show-sdk-path)" \
  -target arm64-apple-ios27.1-simulator \
  companion/ios/Sources/CompanionCore/*.swift \
  companion/ios/Sources/CompanionViews/*.swift
```

```text
iOS 27.1+ SwiftUI Liquid Glass typecheck: PASS (0 errors, 0 warnings)
```
