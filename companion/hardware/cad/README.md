# Home Soda Machine Companion — Native Rust CAD (`hsm-kernel`)

Single-source native Rust CAD system for **Home Soda Machine Companion**, matching `companion/ARCHITECTURE.md` (§0–§2), `companion/DESIGN_DECISIONS.md` (`DD-01`–`DD-06`), and the main Home Soda Machine's Matte Black Fiberon PET-GF15 fluted industrial design language (`164` continuous vertical flutes @ `4.9476 mm` pitch, `5.0 mm` / `14°` smooth flute runouts, `R12.0` smooth vertical corners, `Z_SEAM = 136.0 mm`, `Ø27.0 mm` Touch-Flo gooseneck aesthetic).

---

## 1. Quick Build, Verify & Render Commands

```sh
# 1. Build & export all 21 fabricable parts (23 STLs, 2 AMS .3mfs, 21 .step/.npz/.mesh/.glb/.json, 2 DXFs)
#    and all 4 complete multi-body assembled scenes (.step.mesh + .glb):
tools/run -- env PATH="/opt/homebrew/opt/rustup/bin:$PATH" \
  cargo run --release --locked -j2 \
  --manifest-path tools/hsm/Cargo.toml \
  -p hsm-sandbox --example companion-cad \
  -- companion/hardware/cad/out

# 1b. Optional continuous B-rep kinematic sweep verification (26-angle door, 90-config gooseneck, bottle extraction, collar rotation):
tools/run -- env PATH="/opt/homebrew/opt/rustup/bin:$PATH" HSM_VERIFY_SWEEPS=1 \
  cargo run --release --locked -j2 \
  --manifest-path tools/hsm/Cargo.toml \
  -p hsm-sandbox --example companion-cad \
  -- companion/hardware/cad/out

# 2. Query bounds, gaps, overlaps, and rays directly on exported scene payloads:
hsm --scene companion/hardware/cad/out/scenes/companion-standalone.step.mesh where ""
hsm --scene companion/hardware/cad/out/scenes/companion-standalone.step.mesh gap yeti-20oz-rim nozzle-tip-boot
hsm --scene companion/hardware/cad/out/scenes/companion-sinkside-touchflo.step.mesh gap touchflo-faucet-display-cover-seated nozzle-tip-boot
```

---

## 2. Source Architecture (`companion/hardware/cad/`)

| Module | Responsibility |
|---|---|
| [`numbers.rs`](numbers.rs) | Canonical locked datums, envelope (`180×236×260`), `164`-flute pitch (`5.0 mm` / `14°` smooth runouts), `Z_SEAM = 136`, `25°` pivot, gooseneck reach/optics, offset front brow (`ON_LED_X = -68`, `DISPLAY_X = -35`, `AMBER_LED_X = +32`, `BUTTON_X = +56` `PV5S64011` `12.2 mm`), `35 mm` tray stack, Touch-Flo sink-side alignment, and linear RGB materials |
| [`flutes.rs`](flutes.rs) | Exact 2D closed CCW perimeter loop generator for `164` vertical flutes (`4.0 × 1.2 mm` circular arcs @ `4.9476 mm` pitch, smooth `R12.0` corners, matching bay door flute strips) |
| [`body.rs`](body.rs) | `companion-lower` (inverted drip-skirt rabbet tongue, stepped UV-tight sill, underside-loading magnet chutes, stepped pogo pocket, Hall wire bores, `(±39.0, ±29.0)` M3 mainboard standoffs matching `MH1..MH4`), `companion-upper` (flat mouth-down print on `Z = 136`, offset brow w/ `PV5S64011` `12.2 mm` + `WP7113SYC` `Ø5.1 mm` bores, full-height wet/dry chimney divider, corbeled vertical CM4 standoffs, cheek + top exhaust visual baffles, integral `125°` turret hard-stop boss), `ballast-plate-a36` (5× decoupled `90°` CNC countersinks), `companion-nameplate` (2-color AMS with real `21×21` V1 QR via repo `qr.rs`), and `silicone-foot` |
| [`docks.rs`](docks.rs) | `bay-door-left` & `bay-door-right` (`25°` bottom-hinged tilt-out cradles, UV-tight stepped sill lip, Stage-1 captive T-slot spine + bayonet catches) plus per-process single-material dock assembly (`dock-slide-mid`, `dock-head-carriage`, `dock-head-body`, `dock-head-collar`, `dock-head-bung`) & `L = 178 mm` PTFE dip tube |
| [`gooseneck.rs`](gooseneck.rs) | `gooseneck-turret` (`±7°` stop lug, bottom C-clip retention groove, balanced rear barrel), `gooseneck-arm-base` (`45°` M3 clamp boss), `gooseneck-arm-tip` (single rigid translating solid across `L = 150..230 mm`, 3× index detents, continuous upper arched fluid tunnel + staggered check-valve bays above completely enclosed tilted Cam 1 `α ≥ 30°` & Cam 2 `α ≥ 25°` downward-only baffles, internal shutter track + SPST pocket), `nozzle-tip-boot`, and `privacy-shutter` (AMS 2-color flat slide, Brand Orange `#FF9152` concealed when OPEN and centered in both side reveal windows when CLOSED) |
| [`tray.rs`](tray.rs) | `drip-tray-base` (top-loading magnet slots, stepped pogo pocket, `45°` alignment cones), `drip-tray-frame`, `drip-tray-silicone-basin` (`Z = 19.0` splash-labyrinth overhanging eave hiding the `TAL220B` load cell, `129.8 mL` wet basin), and `drip-tray-grate-316l` (15 harmonic `4.0 mm` slots on `2×4.9476 = 9.895 mm` pitch) |
| [`replicas.rs`](replicas.rs) | Imports real repo meshes (`kamoer-kphm400.step.npz`, `pogo-4p-female.step.mesh`, `pogo-4p-male.step.mesh`, `faucet-shell.step.mesh`, `above-counter-plate.step.mesh`, `faucet-display-cover-seated.step.mesh`) + analytic replicas (CM4+IO+heatsink, `companion-mainboard`, `TAL220B`, `Waveshare 1.47"`, clean revolved `front-on-led` & `front-amber-led`, `PV5S64011` button, tilted `2× IMX708`, true `168 mm` Gen-1 & `184 mm` Gen-2 440 mL bottles, `174 mm` 20 oz Yeti, `140 mm` pint glass) |
| [`dxf_writer.rs`](dxf_writer.rs) | Standard ASCII mm DXF exporter with automatic round-trip closure verification via `hsm_kernel::dxf::outline` |
| [`scenes.rs`](scenes.rs) | Assembles and exports all 4 multi-body scenes to `.step.mesh` and `.glb` |
| [`companion_cad.rs`](companion_cad.rs) | Main binary (`[[example]] name = "companion-cad"` in `tools/hsm/sandbox/Cargo.toml`) + optional `HSM_VERIFY_SWEEPS=1` continuous kinematic verification suite |

---

## 3. Fabricable Parts Inventory (`out/parts/` — 21 Parts · 23 STLs · 2 AMS `.3mf`s · 2 DXFs)

Every single-material part exports `<name>.stl`, `<name>.step`, `<name>.step.npz`, `<name>.step.mesh`, `<name>.glb`, and `<name>.step.json` (plus `.dxf` for both SendCutSend sheet parts). Both AMS 2-color parts (`companion-nameplate`, `privacy-shutter`) export a Bambu Studio `.3mf`, `.step`, `.step.mesh`, `.glb`, `.step.json`, and two strictly-manifold per-filament `.stl`s.

| Part | Envelope `X×Y×Z` (mm) | Solid Vol / Mass | Material | Process / Print Profile |
|---|---:|---:|---|---|
| `companion-lower` | `180.0 × 236.0 × 136.8` | `1,571.5 cm³` (`2,247 g`*) | Fiberon PET-GF15 Matte Black | Bambu H2C, floor-down, `0.24 mm` walls, 15% gyroid (`~786 g` sliced) |
| `companion-upper` | `180.0 × 236.0 × 124.0` | `1,256.7 cm³` (`1,797 g`*) | Fiberon PET-GF15 Matte Black | Bambu H2C, flat mouth-down (`Z = 136` on bed), `0.08 mm` top crown (`~629 g` sliced) |
| `bay-door-left` | `72.4 × 89.8 × 210.3` | `121.7 cm³` (`174 g`*) | Fiberon PET-GF15 Matte Black | Bambu H2C, upright on saucer base, `45°` self-supporting gussets & catches |
| `bay-door-right` | `72.4 × 89.8 × 210.3` | `121.7 cm³` (`174 g`*) | Fiberon PET-GF15 Matte Black | Bambu H2C, mirror of `bay-door-left` |
| `dock-slide-mid` | `16.8 × 4.0 × 135.0` | `4.6 cm³` (`5.9 g`) | FDA Natural/Black PETG | Bambu H2C, flat on bed (Stage-2 telescoping rail, `2×`/unit) |
| `dock-head-carriage` | `8.4 × 13.8 × 138.5` | `2.7 cm³` (`3.5 g`) | FDA Natural/Black PETG | Bambu H2C, flat on bed (Stage-3 rail + vertical swing-clear clevis, `2×`/unit) |
| `dock-head-body` | `42.0 × 53.6 × 13.0` | `12.3 cm³` (`15.6 g`) | FDA Food-Contact PETG/PP | Bambu H2C, flat top (`Z = 213.5`) on bed (`2×`/unit, zero PET-GF15 wetted) |
| `dock-head-collar` | `46.6 × 49.5 × 9.3` | `4.7 cm³` (`6.0 g`) | FDA Food-Contact PETG/PP | Bambu H2C, flat on bed (independent concentric quarter-turn bayonet ring, `2×`/unit) |
| `dock-head-bung` | `38.0 × 38.0 × 31.9` | `21.5 cm³` (`24.1 g`) | BBDINO 40A Platinum Silicone | Cast 2-part mold (`4 h @ 200 °C` post-cure), seals both `168 mm` Gen-1 & `184 mm` Gen-2 necks |
| `gooseneck-turret` | `42.0 × 94.5 × 55.0` | `46.1 cm³` (`65.9 g`*) | Fiberon PET-GF15 Matte Black | Bambu H2C, `±7°` stop lug + bottom C-clip retention groove + balanced barrel |
| `gooseneck-arm-base` | `28.7 × 24.3 × 28.7` | `5.2 cm³` (`7.4 g`*) | Fiberon PET-GF15 Matte Black | Bambu H2C, vertical on aft end, `45°` underside M3 clamp boss |
| `gooseneck-arm-tip` | `34.0 × 217.5 × 71.5` | `96.2 cm³` (`137.5 g`*) | Fiberon PET-GF15 Matte Black | Bambu H2C, single rigid translating solid (`L = 150..230 mm`), Support D |
| `nozzle-tip-boot` | `13.8 × 15.8 × 10.0` | `1.2 cm³` (`1.4 g`) | BBDINO 40A Platinum Silicone | Cast 2-part mold (`4 h @ 200 °C` post-cure) + `8°` exit bores |
| `privacy-shutter` (`.3mf` + 2 STLs) | `33.0 × 74.3 × 1.4` | `1.9 cm³` (`2.5 g`) | PETG Matte Black + Brand Orange `#FF9152` | Bambu H2C AMS 2-color flat print, zero supports |
| `drip-tray-base` | `180.0 × 175.6 × 18.9` | `208.1 cm³` (`297.6 g`*) | Fiberon PET-GF15 Matte Black | Bambu H2C, floor-down, top-loading magnet slots & stepped pogo pocket |
| `drip-tray-frame` | `172.0 × 163.0 × 4.5` | `51.1 cm³` (`73.1 g`*) | Fiberon PET-GF15 Matte Black | Bambu H2C, top-down, 3 walls |
| `drip-tray-silicone-basin` | `180.0 × 171.6 × 16.0` | `99.9 cm³` (`111.9 g`) | BBDINO 40A Platinum Silicone | Cast 2-part mold (`4 h @ 200 °C` post-cure), `Z = 19.0` eave, `129.8 mL` basin |
| `drip-tray-grate-316l` (+`.dxf`) | `166.0 × 156.0 × 1.5` | `27.9 cm³` (`223.6 g`) | Brushed 316L Stainless Steel | SendCutSend `0.060"` laser cut + brush finish |
| `ballast-plate-a36` (+`.dxf`) | `162.0 × 212.0 × 4.8` | `162.3 cm³` (`1,274.3 g`) | A36 Hot-Rolled Steel (black powder-coat) | SendCutSend `3/16"` laser cut + 5× `90°` CNC countersinks + matte black powder coat |
| `companion-nameplate` (`.3mf` + 2 STLs) | `80.0 × 3.8 × 90.9` | `24.5 cm³` (`31.2 g`) | 2-Color PETG Black + White Inlay | Bambu H2C AMS flat back on bed, real scannable `21×21` V1 QR (`HTTPS://HOSM.US/C001`) |
| `silicone-foot` | `16.0 × 16.0 × 5.0` | `0.9 cm³` (`1.0 g`) | BBDINO 40A Platinum Silicone (`8×`/unit) | Cast silicone mold |

*\*Solid-volume mass before 15% gyroid infill (`~35%` of solid mass when sliced on Bambu H2C).*

---

## 4. Complete Assembled Scenes (`out/scenes/` — `.step.mesh` & `.glb`)

1. **`companion-standalone`** (`70` bodies) — Countertop mode with attached `35.0 mm` magnetic scale tray, `0°` boom (`L = 200 mm`), Gen-1 (`168 mm`) & Gen-2 (`184 mm`) 440 mL bottles, real Kamoer KPHM600 & YYFKGCP pogo imports, and `174 mm` 20 oz Yeti tumbler clearing `Z_tip = 216.0 mm` by `+7.00 mm` vertically (`33.141 mm` 3D).
2. **`companion-sinkside-touchflo`** (`68` bodies) — Tray detached, Companion on right sink wing (`X_tf = +200, Y_rear = +57`) beside real imported Touch-Flo faucet, boom swiveled `-68.81°` (`L = 190.91 mm`), nozzle at `(+22, -162, +216)` with smooth gravity-curved cyan water jet and angled `8°` orange flavor jet converging inside a `140 mm` pint glass (`+15.632 mm` min hardware clearance).
3. **`companion-bottle-swap`** (`68` bodies) — Bay A tilted `+25.0°`, 2-stage captive telescoping rail extended `+190.0 mm` (`42 mm` + `30 mm` overlap), bayonet collar unlocked `+90°`, head + bung + `178 mm` PTFE lance swung `-105°` clear of the real `184 mm` Gen-2 bottle while clearing both the attached `35.0 mm` tray (`+0.452 mm`) and the swiveled `-68.8°` gooseneck (`+148.097 mm`).
4. **`companion-cutaway`** (`65` bodies) — Right-half architectural cutaway (`X > 0` exterior shells removed) exposing the countersunk `4.76 mm` A36 steel ballast, 2× real Kamoer KPHM600 pumps, upright `184 mm` bottle + 40A silicone bung + PTFE lance, CM4 + finned heatsink + vertical wet/dry chimney divider, `85×65` mainboard, `TAL220B` load cell + `NAU7802` (`companion-tray-scale`) + golden spring pogo pair, and upper arched fluid tunnel above dual tilted baffled IMX708 cameras.

*(Pre-P5 hardware fit gate: reconcile `gooseneck.rs`'s `21.6 × 11.0 mm` canopy optics pocket inside the `34.0 mm` head with the as-built `44.0 × 48.0 mm` `companion-optics-ring` PCB before slicing Plate P5 or ordering `companion-subpanel`, and confirm `CM4-IO-BASE-A` physical M2.5 mounting pitch on the bench board before slicing Plate P2.)*

---

## 5. Verification & Rendered Visuals (`renders/` — 15 Inspected PNGs)

See [`geometry-verification.md`](geometry-verification.md) for the complete **500 / 500 all-pairs**, **23 / 23 STL**, **25 / 25 GLB**, **4 / 4 kinematic sweep**, and **360° ray-cast** verification report.

- **Standalone:** [`standalone-iso.png`](renders/standalone-iso.png) · [`standalone-rear-iso.png`](renders/standalone-rear-iso.png) · [`standalone-front.png`](renders/standalone-front.png) · [`standalone-right.png`](renders/standalone-right.png)
- **Sink-Side Touch-Flo:** [`sinkside-iso.png`](renders/sinkside-iso.png) · [`sinkside-front.png`](renders/sinkside-front.png) · [`sinkside-closeup-nozzle.png`](renders/sinkside-closeup-nozzle.png)
- **25° Bottle Swap:** [`bottle-swap-iso.png`](renders/bottle-swap-iso.png) · [`bottle-swap-left.png`](renders/bottle-swap-left.png)
- **Architectural Cutaway:** [`cutaway-iso.png`](renders/cutaway-iso.png) · [`cutaway-right.png`](renders/cutaway-right.png)
- **Focused Close-Ups:** [`closeup-front-brow.png`](renders/closeup-front-brow.png) · [`closeup-rear-nameplate.png`](renders/closeup-rear-nameplate.png) · [`closeup-pogo-tray.png`](renders/closeup-pogo-tray.png) · [`closeup-optics-hood.png`](renders/closeup-optics-hood.png)
