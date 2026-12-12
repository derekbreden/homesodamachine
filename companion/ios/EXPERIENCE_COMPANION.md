# Home Soda Machine Companion — iOS App Experience

Extends [`ios/SodaMachine/EXPERIENCE.md`](../../ios/SodaMachine/EXPERIENCE.md) for **`HardwareKind.companion`** inside the existing three-tab iOS 27.1+ Liquid Glass app (**Machine**, **Care**, **Settings**). Companion never adds a fourth tab and never weakens the navigation, draft, revision, Trust, or proximity invariants of the integrated machine.

Every screen uses the Big Blue palette (`BigBlueBackdrop`), `PageScroll`, `AdaptiveSplit`, `Panel`, `GroupedPanel`, `SettingsRow`, `ActionButton`, `Notice`, and Liquid Glass `.glass` / `.glassProminent` controls across iPhone, unfolded iPhone Duo, and iPad. The portrait-first flow requires zero typing for daily operation.

---

## 1. Hardware Identity & Navigation Integration

`HardwareKind` extends `MachineModel` with `.companion` (`rawValue = 3`) alongside `.appliance` (`1`) and `.prototype` (`2`).

- **Three fixed destinations:** `Machine`, `Care`, and `Settings` inside `.tabViewStyle(.sidebarAdaptable)`. All Companion-specific screens push onto those three stacks via `AppRoute`:
  - **Machine stack:** `CompanionMachineView` (root when `current.hardwareKind == .companion`), Flavor detail (`Flavor A` / `Flavor B`), `CompanionCupProfilesView`, and `History`.
  - **Care stack:** `CompanionCareView` (root for Companion) hosting `Swap & Prime`, `6.0 s Warm-Water Cup Rinse`, `3-Second Tap Calibration`, and `Scale Tray Check`.
  - **Settings stack:** `SettingsHomeView` with Companion rows for `Camera & Privacy` (`CompanionPrivacyView`), `Cup Profiles` (`CompanionCupProfilesView`), and `Magic Plan` (`CompanionMagicPlanView`), plus shared `Name`, `Sound`, `Notifications`, `Software Update`, `Trusted phones`, and `Factory reset`.
- **Multi-machine switching:** Households owning both an integrated under-counter Home Soda Machine and a Companion switch between them using the native machine title menu (`MachineTitleMenu`) or `Your machines`. Each machine keeps isolated navigation stacks, `CompanionEditSession` drafts, `SettingRevision` snapshots, and Care run logs.
- **Persistent status:** While a phone-started Care run (Cup Rinse, Swap & Prime, Tap Calibration) is active and heard, `nav.locked` holds Back, edge-pop, tab switching, and machine switching consistently with `EXPERIENCE.md`.

---

## 2. Machine Overview & Plain Water (Bypass) Parity

`CompanionMachineView` shows the Companion's live state as last reported by the ESP32-S3 safety MCU (`TelemetryFrame` + `PrivacyStatusFrame`):

1. **Physical Privacy Shutter Banner (Top Priority when Closed):**
   - When the physical matte-black slide shutter is closed (`shutterClosed == true`, Brand Orange `#FF9152` indicator visible on the canopy), `5V_CM4 = 0.0 V` is hardware-cut.
   - A clear banner explains that optical dosing and cloud streaming are hardware-off (`5V_CM4 = 0.0 V`), while offline press-and-hold dispensing (`Mode D`) and Countertop Scale Mode (`Mode B-Basic`) remain active.
2. **Active Channel & Plain Water (Bypass) Control:**
   - Mirrors the physical front tactile control (`GPIO21`) and `1.47"` brow display one-for-one: **`Flavor A` · `Plain Water` · `Flavor B`**.
   - Selecting `Plain Water` writes `SettingKey.activeChannel = .plainWater` via atomic `SET_IF`. When `Plain Water` is active, **dosing is guaranteed `0.00 mL` across Modes A, B, C, and D**, and neither bottle card shows the active accent border.
   - Tapping a bottle card opens that channel's flavor detail (mix ratio, custom name, artwork, quick Care links); it does not silently switch the active flavor without an explicit selection.
3. **Hardware Mode & Scale Tray Status:**
   - **Scale Tray pill:** Shows `Scale Tray Attached` (with live `NAU7802` reading in grams and `Mode B / C` ready) or `Sink-Side Mode · Tray Detached` (confirming Hall-gated `0.000 V` dead-rail on the exposed base pogo pads and `Mode A` optical co-dispense readiness).
   - **Operating Mode & Bay Temperature:** Shows the active mode (`Live Co-Dispense`, `Offline Scale`, `Vision + Scale`, `Pre-Filled Magic`, `Offline Button`) and `LM75A` unchilled bottle bay temperature (`≤ +1.5 °C` above ambient).
4. **Both Upright 440 mL Bottle Cards (Channels A & B):**
   - Displays flavor name, remaining volume in `mL` and `%` (`0–440 mL`, low-bottle warning at `≤ 15%`, empty floor at `≤ 5 mL`), bay door Hall sensor state (`Closed` vs `Open · Air-Clear`), and an **honest per-flavor freshness badge** with **zero nanny lockouts**:
     - **Diet Mountain Dew:** `Fresh` (`< 14 d`), amber `"14+ days unchilled"` nudge (`14–20 d`), `"Swap or refrigerate"` badge (`≥ 21 d`, highlighting the 2-second upright fridge stash).
     - **Pepsi Zero Sugar:** Real-time Arrhenius `°C-hour` integration from bay `LM75A` (`Ea/R = 9000 K`, reference `23.0 °C`): `1.00×` at `23 °C` (`21 d` amber / `35 d` swap), `~1.66×` faster at `28 °C`, `~0.125×` slower at `4 °C` refrigerator stash.
     - **Diet Pepsi / Generic Zero Sugar:** Freshness check badge at `60 days`.
     - **Full-Sugar Syrups:** Weekly `6.0 s` warm-water Cup Rinse reminder at `7 days` since last rinse.
5. **Quick Cup Profiles Strip & History:**
   - Shows enrolled household cups (e.g., `Derek's 20 oz Navy Yeti · Diet Mtn Dew · 1.05×`) with one-tap entry to `Cup Profiles`, followed by the standard `History` row.

---

## 3. Atomic Settings (`SettingRevision` / `SET_IF`), Drafts & `TrustAskOverlay`

Companion shares the exact compare-and-set revision discipline of `ios/SodaMachine/EXPERIENCE.md`, matched byte-for-byte with `companion/firmware/lib/companion_policy/safety_interlocks.h`:

- **Opaque 64-Bit Revision (`SettingRevision = UInt64`):** Packed by the ESP32-S3 as `(boot_epoch << 32) | counter`. A durable `boot_epoch` prevents stale writes from matching after a reboot (`boot_epoch == 0` reports `.storageError`, never a usable stamp).
- **Every Mutation Advances Revision:** Local physical inputs (such as tapping the front `Flavor A · Plain Water · Flavor B` button), display touches, and equal-byte writes all increment `counter`, surfacing ABA conflicts instead of silently overwriting another person's choice.
- **Draft Preservation (`CompanionEditSession`):** Drafts are keyed by `(machineID, SettingKey)` above presentation so tab switches, Back navigation, rotation, and iPad/Duo resizes never discard pending edits. Explicit **Discard changes** restores the confirmed machine snapshot.
- **Conflict Resolution:** When `SET_IF` returns `SettingResult.conflict` with the machine's authoritative value and `current_revision`, the outcome card keeps the user's desired value and presents two equal-clarity Liquid Glass buttons:
  - **Use mine:** Rebases the pending edit's `expected_revision` onto the latest `current_revision` and re-sends one conditional `SET_IF` (never bypasses a subsequent conflict).
  - **Keep machine’s setting:** Discards the draft and adopts the machine's confirmed snapshot.
- **Unconfirmed Writes:** A timed-out or disconnected write remains `.unconfirmed` until a fresh readback confirms the authoritative revision. The app never infers success from matching value bytes.
- **`TrustAskOverlay` & `TrustStatusView`:**
  - Connecting and machine Trust remain separate states.
  - A Trust request carries a **15-second presence lease** renewed every 5 seconds up to a **60-second absolute cap**, displays `DisplayScreen.trustAsk` on Companion's `1.47"` front brow display without covering an active manual hold or fault banner, and withdraws automatically if the user leaves the page, opens `Your machines`, discards the edit, or backgrounds the app.
  - Per-identity decline backoff (`30 s`, `2 m`, `10 m`, `30 m`) and machine-wide physical decline backoff (`15 s`, `1 m`, `5 m`, `30 m`) match `EXPERIENCE.md` verbatim.

---

## 4. Care & BLE-Proximity Gating

`CompanionCareView` coordinates all four physical maintenance and calibration workflows. **One maintenance operation runs at a time across the whole unit.**

### Proximity Rule (Hard Safety Interlock)
Starting any wet or physical Care command requires **direct Bluetooth proximity (`transport == .ble` or `.demo`)**. The wire frame (`CareCommandFrame`) carries `ble_proximity_verified`, and the ESP32-S3 rejects remote starts with `RinseStartResult.bleProximityRequired`. When connected over **Local Wi-Fi (LAN)** or **Cloud Relay**, Care shows a `Notice` explaining that Bluetooth proximity at the machine is required and disables Start buttons — never initiating unattended liquid flow.

### Care Workflows
1. **Swap & Prime (Bay A / Bay B):**
   - Guides the zero-spill upright `25°` tilt-out cradle swap: opening the fluted door automatically runs a `1.5 s` reverse air-clear (emptying the `~7.8 mL` standing dip tube back into the bottle).
   - User gives the one-piece captive dock head a quarter-turn unlock, lifts it to its upper park detent (clears `17"` cabinets by `+53.1 mm` and swiveled gooseneck by `+90.4..+143.7 mm`), drops in a fresh Gen-1 or Gen-2 upright 440 mL bottle, locks the dock head, selects the installed flavor kind, and closes the door (triggering an automatic `0.9 s` quiet re-prime and resetting remaining mL & freshness timers).
2. **6.0 s Warm-Water Cup Rinse (Bay A / Bay B):**
   - User docks the included `RINSE` bottle filled with warm tap water and places a mug under the nozzle.
   - Executes the exact firmware sequence that stays safely below the frozen non-OTA `ATtiny202` `6.50 s` hardware ceiling:
     1. `6.0 s` forward flush (`~80 mL`, `>10×` the `7.8 mL` wetted line volume)
     2. `15 ms` active brake
     3. `3.0 s` idle settle pause (cleanly resets the `ATtiny202` per-channel cumulative ON-time counter)
     4. `2.0 s` reverse air-clear
   - Tapping **Stop** or opening the bay door immediately brakes (`15 ms`) and exits cleanly without running the post-rinse air-clear.
3. **3-Second Tap Calibration (Sink-Side Mode A):**
   - Calibrates the sibling carbonated tap's flow rate `Q_tap` (default `43.7 mL/s`, valid `15.0–90.0 mL/s`) so Mode A co-dispensing stays within `≤ ±8%` even under thick Diet Cola foam.
   - Guides a 3.0-second timed tap pull into a measuring cup (or weighed on the attached scale tray) and confirms the computed `mL/s` rate.
4. **Scale Tray Zero & Verification (Countertop Mode B/C):**
   - Verifies Hall-gated pogo status (`Powered`, `Detached · 0.000 V Dead-Rail`, `Fault Cooldown`, or `Wet Short Latched`), confirms `NAU7802` `80 SPS` liveliness, zeroes empty tare (`ScaleTare`), and checks `≤ ±0.5 g` repeatability and `129.8 mL` silicone basin clearance.

---

## 5. Settings Extensions

All Companion-specific settings live as rows inside the existing **Settings** tab — preserving the three-tab structure.

### 5.1 `Settings → Camera & Privacy` (`CompanionPrivacyView`)
Reflects the exact hardware privacy architecture (`ARCHITECTURE.md §6.1`) with zero euphemisms:
- **Physical Privacy Shutter & `5V_CM4` Rail Card:** Live readout of the mechanical slide switch (`GPIO43 SHUTTER_STAT`) and `5V_CM4` power rail. Closed shutter shows the Brand Orange `#FF9152` indicator badge and `5V_CM4 = 0.0 V (Hardware Cut)`.
- **Unspoofable Camera Activity LED (`CAM0_EN OR CAM1_EN`):** Displays whether the amber front LED / IMX708 camera rail is `OFF (Idle)`, `STREAMING (Active Pour)`, or `DEAD-OFF (Shutter Closed)`.
- **`0 B` Cloud Zero-Data-Retention (ZDR) Card:** Confirms `0 B` cloud image storage (zero R2/S3 retention, zero model training, zero audio upload — local `MSM261S4030H0R` mic stays strictly in local RAM FFT).
- **Honest Optical Baffle Coverage Statement:** Explicitly states that Cam 1 (`Z = 272.0 mm`, `α ≥ 30.0°`) and Cam 2 (`Z = 267.4 mm`, `α ≥ 25.0°` spec / `25.45°` as-built rim) physically exclude 100% of standing adult faces (`Z_eye ≥ 506 mm`) and terminate on the counter at `471–573 mm` (`471.1 mm` Cam 1; `562.0 mm` as-built rim / `573.4 mm` @ `25.0°` spec Cam 2), while honestly disclosing that hands, cups, an adult leaning deeply over the sink bowl, or a young child on a step-stool at the sink edge can enter the lower cone while pouring.
- **Local-RAM Last-10-Pours Audit Thumbnails (BLE / Local Wi-Fi Only):**
  - Displays up to 10 cropped pour verification cards stored **strictly in volatile CM4 RAM** (lost on reboot or shutter close; never uploaded to cloud storage).
  - Each card shows timestamp, operating mode, verdict (`Authorized`, `Vetoed — Bare Hand`, `Vetoed — Sponge`, `Ask Confirm`, etc.), matched cup profile (if any), estimated water mL, and dispensed concentrate mL.
  - When viewing remotely over Cloud Relay, thumbnails are **unavailable by design** (never proxied through cloud storage) and the view explains to connect on home Wi-Fi or Bluetooth to inspect local RAM frames.
- **Wake Counter & One-Tap Cloud Pause:** Shows total CM4 wake count (`wake_counter`) and a single toggle for **Cloud Pause** (`SettingKey.cloudPaused` via `SET_IF`), cutting `CM4_PWR_EN` software-side while keeping offline Mode D and Countertop Scale Mode active.

### 5.2 `Settings → Cup Profiles` (`CompanionCupProfilesView`)
Manages enrolled household vessels matching `companion/ai/cup_profiles.py`:
- Lists each enrolled vessel with its color swatch, display name (e.g., `Derek's 20 oz Navy Yeti Rambler`), vessel geometry (`174 mm` H · `Ø88 mm` mouth · `591 mL`), enrolled tare mass (`342 g`), preferred channel (`Flavor A · Diet Mtn Dew`, `Flavor B`, or `Active Selection`), and per-cup strength multiplier (`0.50× – 2.00×`, e.g., `1.05×`).
- Portrait-first controls adjust preferred channel and strength multiplier (`−` / `+` in `0.05×` steps) with zero required typing.
- Scale-assisted tare re-weighing is available when `trayAttached == true` and connected over BLE proximity.
- Clearly documents the Mode C safety rule: **novel unfingerprinted opaque tumblers** with uncertainty `σ > 22%` always prompt `ASK_USER_CONFIRM` (`0.00 mL` blind fire) until enrolled or confirmed.

### 5.3 `Settings → Magic Plan` (`CompanionMagicPlanView`) — Strict App Store Guideline 3.1.3(f) Compliance
`CompanionMagicPlanView` is **100% read-only status and hardware coverage information**:
- Displays:
  - Current plan status (`Magic Active`, `Founder Edition`, or `Offline Free Forever`), member start date, and unit serial (`C011`).
  - Hardware Coverage readout: `3-Year Full Replacement Coverage` (active start/end dates) + `Years 4–10 Factory Swap Eligible` for active Magic members, or `2-Year Standard Hardware Warranty` for offline-only units.
  - Complete **Offline Free Forever** capability breakdown: physical front button (`Flavor A · Plain Water · Flavor B` + hold-to-pour laminar dispense), Bluetooth & Local Wi-Fi app control, and Countertop Gravimetric Scale Mode (`grams × 1/19`).
  - Factual summary of active Magic capabilities (hands-free optical co-dispensing beside any tap, ice/foam/opaque-tumbler estimation, Household Cup Profiles, and automatic cloud vision improvements).
- **Hard App Store Guideline 3.1.3(f) Invariants (Verified by Static Check):**
  - **ZERO** Stripe links or external web checkout URLs.
  - **ZERO** in-app purchase, subscribe, renew, or upgrade buttons or CTAs.
  - **ZERO** pricing tables, dollar amounts, or instructions telling the user to leave the app to buy a subscription.
  - Magic is provisioned strictly outside the app on `homesodamachine.com` via the physical box QR card; the iOS app only reads and displays the resulting hardware/account status.

---

## 6. Demo Mode Parity & `-demoPage` Preview Routes

`CompanionDemoMachine` mirrors `DemoMachine.swift` so every Companion screen, setting conflict, Care run, shutter state, and local-RAM pour audit thumbnail works offline with zero hardware attached.

Supported Debug launch arguments (`-demoPage <target>`):

| `-demoPage` Target | Tab | Destination / Seeded State |
|---|---|---|
| `companion-machine` | `Machine` | `CompanionMachineView` (Diet Mtn Dew Bay A @ 82% / Fresh, Pepsi Zero Bay B @ 47% / Arrhenius 23 °C, Scale Tray Attached) |
| `companion-shutter-closed` | `Machine` | `CompanionMachineView` with Physical Privacy Shutter Closed (`5V_CM4 = 0.0 V`) and `Plain Water` bypass active |
| `companion-care` | `Care` | `CompanionCareView` (BLE-proximity simulated, all 4 workflows ready) |
| `companion-care-remote` | `Care` | `CompanionCareView` over simulated Cloud Relay (verifies BLE proximity lockouts) |
| `companion-rinse-a` | `Care` | Active `6.0 s Warm-Water Cup Rinse` progress on Channel A |
| `companion-swap-a` | `Care` | Guided `25°` Tilt-Out Swap & Prime on Channel A |
| `companion-tap-cal` | `Care` | `3-Second Tap Calibration` flow |
| `companion-scale` | `Care` | `Scale Tray Zero & Verification` (`342.0 g` seated Yeti check) |
| `companion-privacy` | `Settings` | `CompanionPrivacyView` (live shutter, `CAM_EN` rail, `0 B` ZDR, 10 local-RAM thumbnails, wake counter) |
| `companion-magic` | `Settings` | `CompanionMagicPlanView` (read-only Founder Edition + 3-Year Replacement Coverage + Offline Free Forever) |
| `companion-cups` | `Settings` | `CompanionCupProfilesView` (`dereks_navy_yeti_20oz` + `matte_black_yeti_20oz` + clear pint glass) |

---

## 7. Verification Matrix

1. **Automated macOS Swift 6 Checks (`companion/ios/Tests/CompanionChecks.swift`):**
   - Byte-for-byte HDLC + CRC-16/CCITT-FALSE parity against C++ `companion/firmware/lib/companion_policy/wire_protocol.cpp` across all 8 `MsgType` frames, `0x7E`/`0x7D` byte-stuffing, CRC corruption rejection + stream resync, back-to-back single-flag framing, HDLC abort (`0x7D 0x7E`), and invalid enum rejection.
   - `SettingRevision` (`SET_IF`) atomic compare-and-set, ABA conflict detection on equal-byte mutation, boot-epoch invalidation, and `Use mine` rebase vs `Keep machine’s setting`.
   - Exact Arrhenius Pepsi Zero Sugar degradation parity at `4 °C`, `23 °C`, and `28 °C`, Diet Mountain Dew `14 d / 21 d` thresholds, Diet Pepsi `60 d`, Full-Sugar `7 d` rinse reminder, and remaining mL / low-bottle floor math.
   - `Plain Water` (`0.00 mL` guarantee) and Physical Privacy Shutter Closed (`5V_CM4 = 0.0 V`, offline Mode D & Scale active) invariants.
   - BLE-proximity Care gating (`BleProximityRequired` over LAN/Cloud; `Started` over BLE/Demo; `6.0 s` rinse stays inside `6.50 s` `ATtiny202` ceiling).
   - Static Guideline 3.1.3(f) scan asserting zero Stripe/checkout URLs, purchase links, or pricing tables in `Sources/CompanionViews/`.
2. **Physical Device Journeys (iPhone / iPad / iPhone Duo):**
   - Switch between integrated `HardwareKind.appliance` and `HardwareKind.companion` while preserving independent drafts and tab state.
   - Toggle `Flavor A ↔ Plain Water ↔ Flavor B` from the physical front button while editing in-app and resolve the resulting `SET_IF` conflict via both **Use mine** and **Keep machine’s setting**.
   - Slide the physical privacy shutter closed and verify `5V_CM4 = 0.0 V` banner updates live while offline button hold and scale tray remain responsive.
   - Attempt Cup Rinse over Wi-Fi/Cloud (blocked with proximity explanation), then step within BLE range and complete the full `6.0 s + 15 ms + 3.0 s + 2.0 s` cycle.
   - Inspect `Settings → Camera & Privacy` over local Wi-Fi (local-RAM thumbnails visible) vs cellular Cloud Relay (thumbnails explicitly hidden / zero cloud storage).
