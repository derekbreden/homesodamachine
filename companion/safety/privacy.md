# Home Soda Machine Companion — Hardware-Enforced Camera Privacy & `0 B` ZDR

**Applies To:** [`companion/ARCHITECTURE.md`](../ARCHITECTURE.md) (§0, §2.3, §4.4, §5.2, §6.1), [`companion/DESIGN_DECISIONS.md`](../DESIGN_DECISIONS.md) (`DD-04`, `DD-08`, `DD-10`), [`gooseneck.rs`](../hardware/cad/gooseneck.rs), [`companion-mainboard.tsx`](../hardware/pcb/companion-mainboard/companion-mainboard.tsx), [`edge_gate.py`](../ai/edge_gate.py), and [`safety_interlocks.cpp`](../firmware/lib/companion_policy/safety_interlocks.cpp)  
**Design Ethos ([`business/regulatory.md`](../../business/regulatory.md)):** Privacy on a kitchen counter cannot rest on a Terms-of-Service sentence. Enforce viewing geometry in opaque baffles, enforce power-off and activity indication in copper and mechanical switches, retain `0 B` in cloud storage, and state the physical limits of the optical cone with complete honesty.

---

## 1. Exact 3D Ray-Cone Trigonometry & Optical Baffle Geometry

Both cameras are identical **`Raspberry Pi Camera Module 3 Wide`** (`SC1224`, Sony IMX708 12 MP, PDAF `≥ 50 mm`) mounted inside the swiveled matte-black `PET-GF15` gooseneck boom (`2304 × 1296 @ 30 fps` Quad-Bayer HDR).

### 1.1 Coordinate Frame & Human Anthropometry Reference
- **Countertop Plane:** `Z = 0.0 mm` (`914 mm` / `36.0 in` above kitchen floor).
- **Standing 5th-Percentile Adult Woman (`152 cm` / `5'0"`):** Eye elevation `1,420 mm` above floor → **`Z_eye = +506.0 mm`** above countertop; chin **`Z_chin = +410.0 mm`**.
- **50th–95th Percentile Adult (`170–188 cm`):** **`Z_eye = +680 to +850 mm`** above countertop.
- **Young Child (`4 yr`, `102 cm` / `3'4"`):** Eye elevation `930 mm` above floor → **`Z_eye = +16.0 mm`** standing on floor, or **`Z_eye = +216.0 mm`** standing on a `200 mm` (`8 in`) kitchen step-stool.

### 1.2 Downward Ray-Cone Equations (Cam 1 & Cam 2)

Any photon entering a baffled lens with minimum downward depression angle $\alpha_{\min}$ below horizontal has vertical unit direction $d_z \le -\sin(\alpha_{\min})$. At horizontal radial distance $r = \sqrt{(x - x_p)^2 + (y - y_p)^2}$ from the entrance pupil at height $Z_p$, the maximum visible elevation is strictly bounded by:

$$Z_{\max}(r) = Z_p - r \tan(\alpha_{\min}), \qquad r_0 = \frac{Z_p}{\tan(\alpha_{\min})} \quad (\text{where } Z_{\max}(r_0) = 0)$$

| Optical Parameter | Camera 1 — Overhead Canopy | Camera 2 — Oblique Air-Gap Pod |
|---|---|---|
| **Boom Position & Pupil Height ($Z_p$)** | `18.0 mm` aft of nozzle; **`Z_p = +272.0 mm`** (`1,186 mm` / `46.7"` above floor) | `72.0 mm` aft of nozzle; **`Z_p = +267.4 mm`** (`1,181 mm` / `46.5"` above floor; `266.0 mm` in the Blender benchmark rig) |
| **Optical Axis Aim & Sensor Orientation** | **`14.0°`** forward of nadir (`76.0°` below horiz.); `102°` fore-aft × `67°` lateral | **`38.0°`** forward of nadir (`52.0°` below horiz.); `102°` lateral × `67°` vertical |
| **Unbaffled Forward Upper Ray** | `76.0° − 51.0° = 25.0°` below horizontal | `52.0° − 33.5° = 18.5°` below horizontal |
| **Locked Baffle Clip Angle ($\alpha_{\min}$)** | **`α ≥ 30.0°`** below horizontal ($d_z \le -0.5000$, clips `5.0°` off unbaffled top edge) | **`α ≥ 25.0°`** spec (`25.45°` as-built pupil-rim baffle in `gooseneck.rs`, $d_z \le -0.4226$, clips `≥ 6.5°` off unbaffled top edge) |
| **Absolute Room Ceiling ($r \ge 0$)** | **`Z ≤ +272.0 mm`** (**`+234 mm` below** 5th-pct adult eyes; **`+138 mm` below** chin) | **`Z ≤ +267.4 mm`** (**`+239 mm` below** 5th-pct adult eyes; **`+143 mm` below** chin) |
| **Countertop Termination ($Z = 0$)** | $r_{0,1} = 272.0 / \tan(30.0^\circ) = \mathbf{471.1\text{ mm}}$ (`18.55 in`) | **At `25.0°` spec:** $r_{0,2} = 267.4 / \tan(25.0^\circ) = \mathbf{573.4\text{ mm}}$ (`22.57 in`)<br>**At as-built `25.45°` rim baffle:** $r_{0,2} = 267.4 / \tan(25.45^\circ) = \mathbf{562.0\text{ mm}}$ (`22.13 in`) |
| **Shallowest Required Beverage Target** | `45.5°` down (Tray 20 oz Yeti front rim) — **`+15.5°` margin** | `26.7°` down (Tray 20 oz Yeti front rim from `Z = 267.4`) — **`+1.7°` margin** at `25.0°` (`+1.25°` at `25.45°`) |

### 1.3 Maximum Visible Elevation Envelope vs. Radial Distance from Entrance Pupil

| Radial Distance $r$ from Pupil | Cam 1 $Z_{\max,1}(r)$ (`Z=272.0`, `α=30.0°`) | Cam 2 $Z_{\max,2}(r)$ (`Z=267.4`, `α=25.0°` spec) | Physical Reference at Distance $r$ |
|---:|---:|---:|---|
| **`0 mm`** *(directly beneath lens)* | `+272.0 mm` | `+267.4 mm` | `234–239 mm` below standing 5th-pct adult eye (`+506 mm`) |
| **`100 mm`** *(dispense rim zone)* | `+214.3 mm` | `+220.8 mm` | Cup rim & gripping hand; `285–292 mm` below standing adult eye |
| **`200 mm`** *(leaning halfway over sink)* | `+156.5 mm` | `+174.1 mm` | Wrist / lower forearm height |
| **`300 mm`** *(front sink lip zone)* | `+98.8 mm` | `+127.5 mm` | Countertop mug height |
| **`450 mm`** *(typical counter edge)* | `+12.2 mm` | `+57.6 mm` | Near countertop surface |
| **`471.1 mm`** *(Cam 1 termination)* | **`0.0 mm`** | `+47.7 mm` | Cam 1 cone terminates on countertop / sink bowl |
| **`562.0 mm`** *(Cam 2 as-built rim @ `25.45°`)* | `< 0` | `+5.3 mm` (`0.0 mm` @ `25.45°`) | As-built `gooseneck.rs` 360° baffle termination |
| **`573.4 mm`** *(Cam 2 exact @ `25.0°` spec)* | `< 0` | **`0.0 mm`** | Strict `25.0°` Cam 2 cone terminates on countertop |

```text
SIDE ELEVATION — DOWNWARD OPTICAL BAFFLE EXCLUSION (mm ABOVE COUNTER Z = 0)

  Standing 5th-Pct Adult Eye (Z = +506 mm; 1,420 mm floor)  [100% PHYSICALLY EXCLUDED — ZERO UPWARD RAYS]
  ───────────────────────────────────────────────────────────────────────────────────────────────────────
  Standing 5th-Pct Adult Chin (Z = +410 mm)                 [+138 mm minimum vertical dead zone]
                               ▲  >138 mm below lowest standing adult chin
                               ▼
  ┌──Gooseneck Crown──[Cam 2: Z=267.4]─[Cam 1: Z=272.0]─┐  ◄── Physical PET-GF15 Baffles (α1≥30°, α2≥25°)
  │                    \ (α2 ≥ 25°)    \ (α1 ≥ 30°)     │
  │                     \               \               │  Nozzle Tip (Z = 216 mm)
  │   Companion          \   [Glass]     \              │
  │   Body                \  (Y=-166)     \             │
  └────────────────────────\───────────────▼────────────▼────────────────────────────── Z = 0 Countertop
                                        r=471.1 mm   r=562.0 mm (25.45° rim) / 573.4 mm (25.0° spec)
```

### 1.4 Honest Exclusion Boundary Statement (Zero Dishonest Claims)
- **What is 100% physically excluded:** Every standing adult's face (`Z_eye ≥ +506 mm`, `Z_chin ≥ +410 mm`) at **every** distance in the kitchen, plus all kitchen walls, hallways, and rooms above `Z = +272.0 mm`. No firmware compromise or remote command can tilt the fixed lenses or steer a ray above the matte-black baffle horizon.
- **What CAN enter the lower cone (disclosed explicitly in the Quick-Start guide and iOS app):**
  1. Hands and wrists gripping a glass under the tap or on the tray.
  2. An adult **leaning deeply down over the sink bowl** (dropping head below `Z = +267.4 mm` inside `r < 471–573 mm`).
  3. A **young child on a kitchen step-stool directly at the sink edge** (e.g., a 4-yr child on a `200 mm` step-stool sits at `Z_eye ≈ +216 mm`, which enters the cone inside `r ≤ 97–110 mm`; a toddler standing directly against the counter edge at `Z_eye ≈ +16 mm` enters inside `r ≤ 443–539 mm`).
- **Rule:** Companion documentation and marketing never claim *"100% impossible to ever capture a face."*

### 1.5 Verified 360° CAD Baffle Proof (`companion/hardware/cad/gooseneck.rs`)
Direct 360° ray-cast verification (`hsm ray`, documented in [`geometry-verification.md`](../hardware/cad/geometry-verification.md) §5) on the final exported `gooseneck-arm-tip` mesh confirms **COMPLETE — 4/4 PASS**:
- **Cam 1 (`Z_pupil = 272.0 mm`, `gooseneck.rs:275–280`):** 360° closed horizontal-circle lofted baffle well (`Z = 271.5 → 261.2 mm`) guarantees `α_down ≥ 30.0°` from both lens center (`R = 0`) and full `R = 2.5 mm` rim across all 360° azimuths (`0` escaping rays).
- **Cam 2 (`Z_pupil = 267.4 mm`, `gooseneck.rs:314–323`):** 360° closed horizontal-circle lofted baffle (`Z = 267.4 → 261.2 mm`, `ΔZ = 6.20 mm`, worst-case forward radius `12.4 mm`) guarantees `α_min = 26.57°` at lens center and **`25.45° ≥ 25.0°`** from the `R = 0.625–1.0 mm` entrance pupil rim across all 360° azimuths (`0` escaping rays, `r_0 = 562.0 mm` as-built / `573.4 mm` @ `25.0°` spec) while passing the shallowest target (`26.7°` Tray Yeti front rim) cleanly and holding all rotating pod geometry strictly `Z ≥ 261.2 mm` (`+1.2 mm` over roof).

---

## 2. Triple-Lock Hardware Privacy Architecture

```text
LOCK 1: PHYSICAL SLIDE SHUTTER + HARDWARE 5V_CM4 KILL (companion-mainboard.tsx)
  Omron D2F-01L (J11.SHUT, R29 10k PD) ──┬──► D11 (1N4148W) ──► R30 (1k) + R62 (100k PD) ──► ESP32 GPIO43 (SHUTTER_STAT)
  (CLOSED = 0V / unplug = fail-safe 0V)  └──► [U10 SN74LVC1G08 AND] ──► R31 (100k PD) ──► U14.EN (TPS54302 #2)
  ESP32 GPIO18 (CM4_PWR_EN, R28 100k PD) ───►                                                │
                                                                                             ▼
                                                                             V5_CM4 = 0.000 V (CM4 + 2× IMX708 OFF)
                                                                             (V5_SYS stays ON: Mode D + Free Scale work!)

LOCK 2: UNSPOOFABLE FRONT AMBER ACTIVITY LED (ZERO ESP32 GPIO IN PATH)
  CM4 CAM0_EN (J4.CAM0) ──► [D4 1N4148W] ──┐
                                           ├──► R52 (100k PD) ──► R53 (1k) ──► Q6 (S8050 NPN)
  CM4 CAM1_EN (J4.CAM1) ──► [D5 1N4148W] ──┘                                       │  (open-collector sink Q6.C)
                             V5_CM4 ─┬─► R54 (470R) ──► LED2 (onboard amber) ──────┤
                                     └─► R63 (470R) ──► J11.CAM_A ──► WP7113SYC ───┴──► J11.CAM_K (J11 7P)
```

### Lock 1 — Physical Matte-Black Slide Shutter & Hardware `5V_CM4 = 0.0 V` Kill
- **Mechanical Block & Zero-Power Visual Flag:** [`privacy-shutter`](../hardware/cad/gooseneck.rs) slides **`20.0 mm`** (`slide_dy = +20.0 mm` OPEN → `0.0 mm` CLOSED) inside the flush canopy channel (`Z = 263.4–264.8 mm`), positioning solid opaque matte-black blades across both Cam 1 and Cam 2 (`≥ 3.0 mm` overlap) while exposing inlaid **Brand Orange (`#FF9152`)** PETG mechanical indicator flags in both side reveal windows (100% concealed when OPEN; readable across the kitchen with zero power when CLOSED).
- **Hardware Power Severance (`5V_CM4 = 0.0 V`):** Closing the shutter releases the **`Omron D2F-01L`** snap switch (`SW154-ND`, `J11.SHUT`), letting `R29` (`10 kΩ` pull-down) force `SHUTTER_OPEN = LOW` (an unplugged harness also fails-safe LOW). `U10` (`SN74LVC1G08`) forces `U14.EN` (`TPS54302DDCR #2`) LOW, cutting **`V5_CM4 = 0.000 V`** cleanly — completely unpowering the `CM4102000` and both `IMX708` sensors with zero CSI back-powering or `libcamera` hang.
- **Full Offline Continuity While Shutter Is Closed:** `ESP32-S3` remains powered on independent `V5_SYS` (`U13`), reads `SHUTTER_STAT` via unidirectional **`D11` (`1N4148W`) + `R30` (`1 kΩ`) + `R62` (`100 kΩ` PD)** on `GPIO43` (`gpio_reset_pin(43)` detaches ROM UART0 at boot; zero back-drive into `U10.B`), displays `PrivacyClosed` on the `1.47"` brow screen, and keeps **100% of offline features working forever (`$0/mo`)**:
  - **Mode D (Physical Button):** Short-tap cycles `Flavor A → Plain Water → Flavor B`; press-and-hold dispenses calibrated `2.30 mL/s` (`20 kHz` PWM).
  - **Mode B-Basic (Free Countertop Scale Mode):** Full local `NAU7802` `80 SPS` gravimetric `1:19` (`grams × 1/19`) auto-dosing whenever the Scale Tray is attached.

### Lock 2 — Unspoofable Hardwired Front Amber Activity LED
- **Exact Circuit (`companion-mainboard.tsx`):** `CM4` hardware sensor-enable lines `CAM0_EN` (`J4.CAM0`) and `CAM1_EN` (`J4.CAM1`) feed a dual `1N4148W` diode-OR (`D4`, `D5`, `R52 = 100 kΩ` PD) into `R53` (`1 kΩ`) → `Q6` (`S8050` NPN). `Q6.C` sinks both the onboard amber indicator (`V5_CM4 → R54 470 Ω → LED2 → Q6.C`) and the external front-brow **`Kingbright WP7113SYC`** (`X = +32.0 mm`, `V5_CM4 → R63 470 Ω → J11.CAM_A → WP7113SYC → J11.CAM_K → Q6.C`, `J11` 7P) in parallel.
- **Behavioral Guarantee:**
  - **Idle (shutter open, no cup):** `CAM0_EN = CAM1_EN = 0` → `R52` (`100 kΩ`) holds `Q6` OFF → **amber LED is OFF** (unlike a naive `5V_PI` LED that glows 24/7).
  - **Streaming:** Whenever either `IMX708` sensor is enabled (`CAM0_EN OR CAM1_EN = HIGH`), `Q6` saturates and illuminates the front amber LED directly in hardware — zero `ESP32-S3` GPIO sits in the path or can suppress it.
  - **Shutter Closed:** `V5_CM4 = 0.0 V` unpowers the `CM4`, forcing `CAM0_EN = CAM1_EN = 0 V` (`R52` pulls `Q6.B` LOW) so both `LED2` and `J11.CAM_K` are dead-off.

### Lock 3 — True `0 B` Cloud Zero-Data-Retention (ZDR) & Local-Only Media

| Data Surface | Retention & Storage Rule | Technical Enforcement |
|---|---|---|
| **Cloud Object Storage (S3 / R2 / GCS)** | **`0 B` (Zero Storage)** | No customer image bucket exists. `companion/ai/cloud_router.py` streams cropped pour frames over pinned TLS 1.3 strictly to enterprise **Zero-Data-Retention (ZDR)** endpoints (zero disk write, zero model training, zero human review). |
| **Microphone Audio (`MSM261S4030H0R`)** | **`0 B` Upload / `0 B` Flash** | `I2S0` (`GPIO15/16/17`, `16 kHz / 24-bit`) runs a 64-sample Goertzel/FFT splash-band energy check strictly on the `ESP32-S3` RAM stack while pumps are idle, emits a 1-bit onset flag, and zeroes the stack buffer immediately (`companion/firmware/README.md`). Zero raw or compressed audio leaves the `ESP32-S3` (not even over `UART1` to `CM4`). |
| **Local Pour Preview Thumbnails** | **≤ 10 Cropped Frames in Volatile CM4 RAM Only** | `LocalRamAuditBuffer` (`companion/ai/edge_gate.py`, `deque(maxlen=10)`) keeps at most the last 10 cropped pour thumbnails strictly in volatile `CM4` LPDDR4 RAM over a **read-only OverlayFS microSD rootfs** (`0` disk writes, `0` temp files). Closing the shutter or removing power erases all 10 frames instantaneously. |
| **Local iOS Inspection (`Settings → Camera & Privacy`)** | **Direct BLE + Local LAN Only** | Owner can verify live hardware shutter/`CAM_EN` state, view hardware-counted `PrivacyStatus` (`opcode 0x12`: `shutter_closed`, `cm4_powered`, `cam_streaming`, `cloud_paused`, `zdr_zero_bytes_ok`, `ram_ring_count`, `wake_counter`), inspect *"See What Your Cameras See"* live baffle overlay and the last-10 local-RAM cards over BLE/LAN, or toggle one-tap `CloudPaused` (`SettingRevision` `SET_IF`). |
| **Support Ticket Attachment** | **Explicit Single-Frame User Opt-In Only** | Only if the user manually taps *"Report a Bad Pour"* does the iOS app preview the exact cropped frame on-screen first and require explicit one-time confirmation before transmitting that single frame. |

---

## 3. Privacy Verification Matrix

| Privacy Invariant | Automated / Source Verification | Factory Commissioning / CAD Gate |
|---|---|---|
| **Shutter Kills `5V_CM4 = 0.0 V` & Blocks Cloud Calls (`0.00 mL` Vision)** | [`test_safety_interlocks.cpp`](../firmware/test/test_safety_interlocks/test_safety_interlocks.cpp)`::test_shutter_stat_kills_5v_cm4_cleanly`; [`test_ai_pipeline.py`](../ai/tests/test_ai_pipeline.py)`::test_plain_water_and_closed_shutter_always_return_zero_with_zero_cloud_calls` | Commissioning Gate 6: slide shutter closed → DMM verifies `V5_CM4 < 0.05 V`, `CAM_EN` amber LED OFF, Orange `#FF9152` flag visible, Mode D button & Mode B-Basic scale still dispense cleanly |
| **Offline Mode D & Scale Active While Shutter Closed** | [`test_dosing_modes.cpp`](../firmware/test/test_dosing_modes/test_dosing_modes.cpp)`::test_mode_d_offline_button_cycle_and_shutter_closed_dispense`, `test_mode_b_magic_falls_back_gracefully_offline` | Commissioning Gate 6 |
| **Volatile RAM Ring Buffer (`≤ 10` Frames, `0` Disk Writes, `0 B` Cloud)** | [`test_ai_pipeline.py`](../ai/tests/test_ai_pipeline.py)`::test_ring_buffer_caps_at_10_frames_with_zero_disk_writes`, `test_edge_gate_blocks_plain_water_with_zero_audit_entries` | Commissioning Gate 6: verify read-only OverlayFS mount, zero persisted JPEGs on microSD, and `zdr_zero_bytes_ok = true` |
| **Downward Optical Baffle Ray-Cone (`α_1 ≥ 30.0°`, `α_2 ≥ 25.0°`)** | **VERIFIED (`4/4 PASS`):** `hsm ray` 360° audit on [`gooseneck.rs`](../hardware/cad/gooseneck.rs) (`Cam 1 Z = 272.0 mm`, `Cam 2 Z = 267.4 mm`, `α_min = 25.45°`, `0` escaping rays — [`geometry-verification.md`](../hardware/cad/geometry-verification.md) §5) | Commissioning Gate 4: ChArUco intrinsics/extrinsics & live beacon baffle audit |
