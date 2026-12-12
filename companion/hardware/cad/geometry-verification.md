# Home Soda Machine Companion — Quantitative Geometry Verification Report

**Generator:** `companion/hardware/cad/companion_cad.rs` (`hsm-kernel` native Rust CAD)  
**Verification Method:** Exhaustive all-pairs AABB-proximate `hsm overlap` & `hsm gap` checks across all 3 operating scenes (`500` pairs), continuous kinematic B-rep sweep suite (`HSM_VERIFY_SWEEPS=1`), `Solid::check()` + full topological triangle/edge audit across all `23` exported `.stl` files and `25` exported `.glb` files, `hsm_kernel::dxf::outline` round-trip closure checks, `360°` ray-cast optical baffle / fluid / bulkhead / sightline audits (`hsm ray`), and full visual inspection of all `15` GPU renders (`hsm render`).

---

## 1. Executive Summary

| Verification Gate | Result | Notes |
|---|---|---|
| **Fabricable Part Topology (`.stl` / `.glb`)** | **23 / 23 STLs · 25 / 25 GLBs PASS** | `0` boundary edges, `0` non-manifold edges, `0` zero-area triangles; every single-material part has `shells = 1`; AMS multi-color parts export `.3mf` + disjoint per-filament STLs |
| **SendCutSend DXF Round-Trip (`hsm_kernel::dxf`)** | **2 / 2 PASS** | `ballast-plate-a36.dxf` (5× decoupled holes, `Ø10.5 → Ø5.5` 90° CNC countersinks modeled in 3D) & `drip-tray-grate-316l.dxf` close within `1e-6 mm` |
| **Exhaustive All-Pairs Overlap Audit (Scenes 1–3)** | **500 / 500 PASS (`0` rigid overlaps)** | Only intentional compliant 40A silicone bung elastomeric neck compression seals (`411.57 mm³` Gen-1, `2517.93 mm³` Gen-2) and untouched imported Touch-Flo seated-cover preload (`35.62 mm³`) |
| **Continuous Kinematic Sweeps (`HSM_VERIFY_SWEEPS=1`)** | **4 / 4 PASS (`0.0000 mm³`)** | 26-angle `0°..25°` bay-door sweep, 90-config gooseneck reach/yaw/shutter sweep + `±114°` hard-stop engagement (`24.2 / 24.2 mm³`), full `0..206 mm` Gen-1 & Gen-2 extraction sweep, and `90°` collar rotation sweep |
| **360° Optical Baffles (`hsm ray`, Cam 1 & Cam 2)** | **4 / 4 PASS** | Cam 1 center & `R = 2.5` rim `α ≥ 30.0°`, Cam 2 center & `R = 1.0` rim `α ≥ 25.0°` across all 360° azimuths; `0` exposed PCB corners; `0` Brand Orange leaks while OPEN |
| **Internal Passages, Bulkhead Ports & Hard Stop** | **PASS** | Unobstructed upper arched fluid tunnel above both cameras into twin snout bores (`Y = -117.6`, `Z = 289.0`); open whip (`Z = 213`) & Hall (`Z = 122`) bulkhead ports; solid `125°` turret stop boss (`R = 18.2 / 22.4`) |
| **Light-Tight Doors, Display & Rear Louver Sightlines** | **PASS** | `0` UV light leaks onto bottles across closed door sill; `4 / 4` standing/bent/level sightlines unobstructed to offset `X = -35` display; `0` LED or green CM4 PCB leaks through any side or top rear exhaust louver (`0° / -15° / -28°`) |
| **Yeti 20 oz Clear Cup Height (`174 mm` in `181 mm` zone)** | **PASS (+7.00 mm Z / 33.141 mm 3D)** | Yeti rim at `Z = 209.0 mm`, 40A silicone nozzle exit boot at `Z = 216.0 mm` |
| **Touch-Flo Sink-Side Alignment (`-68.81°`, `L = 190.91 mm`)** | **PASS (+15.632 mm min clearance)** | Nozzle at `(X_tf = +22.0, Y_tf = -162.0, Z = 216.0)`, `0.0000 mm³` overlap on both fluid preview streams |
| **Visual Render Inspection (`hsm render`, 15 PNGs)** | **15 / 15 INSPECTED** | Orthographic elevations + 3/4 + cutaway + closeups verified: authentic scannable `21×21` V1 QR nameplate, hidden `TAL220B` load cell behind `Z = 19.0` eave, flush matte-black optics pod, 2-stage captive bottle-swap rail |

---

## 2. Exhaustive All-Pairs Overlap Audit (`500` AABB-Proximate Pairs)

Every pair of bodies with intersecting AABBs (expanded by `0.5 mm`) across all three operating scenes is tested with exact `hsm overlap`:

| Scene | Bodies | Proximate Pairs | Rigid Overlaps | Compliant Elastomeric / Imported Reference Overlaps |
|---|---:|---:|---:|---|
| `companion-standalone.step.mesh` | `70` | `172` | **`0`** | `dock-head-left-bung` vs `bottle-gen1-left` (`411.57 mm³`), `dock-head-right-bung` vs `bottle-gen2-right` (`2517.93 mm³`) — intentional 40A silicone tapered neck compression seals |
| `companion-sinkside-touchflo.step.mesh` | `68` | `160` | **`0`** | `dock-head-left-bung` vs `bottle-gen1-left` (`411.57 mm³`), `dock-head-right-bung` vs `bottle-gen2-right` (`2517.93 mm³`), imported Touch-Flo `shell_tip` vs `display-cover-seated` (`35.62 mm³`) |
| `companion-bottle-swap.step.mesh` | `68` | `168` | **`0`** | `dock-head-right-bung` vs `bottle-gen2-right` (`2517.93 mm³` — docked Bay B seal); **0.0000 mm³** across all tilted Bay A, raised 2-stage rail, unlocked collar, swung `-105°` dock head, PTFE lance, and tilted `184 mm` Gen-2 bottle pairs |

---

## 3. Continuous Kinematic Sweeps (`HSM_VERIFY_SWEEPS=1`)

All four moving mechanisms are swept continuously in B-rep (`hsm-kernel` exact Boolean interference + distance checks):

1. **Bay Door & Cradle Tilt (`0°..25°`, 26 angles @ `1°` step):** `0.0000 mm³` overlap against `companion-lower`, `companion-upper`, `drip-tray-grate-316l`, and both Gen-1 (`168 mm`) & Gen-2 (`184 mm`) bottles. Minimum door-to-lower clearance = `0.200 mm` at `0°` (`0.389 mm` at `25°`); minimum tilted door-to-tray clearance = `0.452 mm` at `25°`.
2. **Gooseneck Reach × Yaw × Privacy Shutter (`5` reaches `150 / 170 / 190 / 210 / 230 mm` × `9` yaws `-110°..+110°` × `2` shutter states `OPEN / CLOSED` = `90` configs):** Single rigid translating `gooseneck-arm-tip` (`20.5..100.5 mm` shaft engagement inside balanced turret barrel) produces `0.0000 mm³` overlap across all `90` configurations; minimum pod-to-roof clearance = `1.200 mm` (`Z_pod_bot = 261.2` vs `Z_roof = 260.0`); over-traveling to `±114°` positively engages the integral `125°` upper-shell hard-stop boss (`24.2 mm³` / `24.2 mm³`).
3. **Full Bottle Extraction (`Gen-1 168 mm` & `Gen-2 184 mm`, `0..206 mm` lift + forward exit in `25°` tilted bay):** With `dock-slide-mid` raised `+95 mm` (`42 mm` engagement in door spine), `dock-head-carriage` raised `+190 mm` (`30 mm` engagement in `dock-slide-mid`), `dock-head-collar` unlocked `+90°`, and head + bung + `178 mm` PTFE lance swung `-105°` outward around the vertical clevis pivot `(bx, 77.5)`, both bottles lift and clear the bay completely with `0.0000 mm³` overlap (`+28.535 mm` min clearance between swung PTFE lance and tilted Gen-2 bottle).
4. **Bayonet Collar Quarter-Turn Rotation (`0°..-90°`):** `dock-head-collar` rotates concentrically on `dock-head-body` (`0.40 mm` radial running fit) with `0.0000 mm³` overlap throughout its full locking arc.

---

## 4. Key Measured Clearances (`hsm gap` / `hsm overlap`)

| Scene | Part Pair | Clearance (mm) | Overlap (mm³) | Verdict |
|---|---|---:|---:|---|
| Standalone | `yeti-20oz-rim` vs `nozzle-tip-boot` | `33.141` (`+7.00` Z) | `0.0000` | PASS |
| Standalone | `drip-tray-base` vs `drip-tray-silicone-basin` | `1.100` (rear relief; `2.00` radial eave gap, `3.0` vertical labyrinth) | `0.0000` | PASS |
| Standalone | `drip-tray-base` vs `drip-tray-frame` | `0.800` (corner overload air gap) | `0.0000` | PASS |
| Standalone | `pogo-female` vs `companion-lower` | `0.150` (stepped front shoulder + `2× Ø1.4` screw pilots) | `0.0000` | PASS |
| Standalone | `pogo-male` vs `drip-tray-base` | `0.150` (stepped front shoulder + `2× Ø1.4` screw pilots) | `0.0000` | PASS |
| Standalone | `front-amber-led` (`WP7113SYC`, `X=+32`) vs `companion-upper` | `0.100` (`Ø5.1 mm` bore + rear pocket) | `0.0000` | PASS |
| Standalone | `front-tactile-button` (`PV5S64011`, `X=+56`) vs `companion-upper` | `0.200` (`Ø12.2 mm` bore + `Ø15.4` land) | `0.0000` | PASS |
| Standalone | `companion-mainboard-pcb` vs `companion-lower` (`±39×±29` M3 standoffs) | `0.100` (`R=4.0` boss, `Ø4.0` M3 pilot) | `0.0000` | PASS |
| Standalone | `gooseneck-arm-base` vs `gooseneck-arm-tip` | `0.250` (telescoping running fit) | `0.0000` | PASS |
| Sink-Side | `touchflo-faucet-display-cover-seated` vs `nozzle-tip-boot` | `15.632` | `0.0000` | PASS |
| Sink-Side | `gooseneck-arm-base` vs `gooseneck-arm-tip` | `0.250` | `0.0000` | PASS |
| Sink-Side | `companion-upper` vs `privacy-shutter-slider` | `3.400` (`Z = 263.4` vs `260.0` roof) | `0.0000` | PASS |
| Bottle-Swap | `bay-door-left-tilted` vs `drip-tray-grate-316l` | `0.452` | `0.0000` | PASS |
| Bottle-Swap | `bay-door-left-tilted` vs `companion-lower` | `0.389` | `0.0000` | PASS |
| Bottle-Swap | `bay-door-left-tilted` vs `dock-slide-mid-left-raised` | `0.300` (Stage-1 captive T-slot) | `0.0000` | PASS |
| Bottle-Swap | `dock-slide-mid-left-raised` vs `dock-head-left-raised-carriage` | `0.300` (Stage-2 captive rail) | `0.0000` | PASS |
| Bottle-Swap | `dock-head-left-raised-carriage` vs `dock-head-left-raised-body` | `0.249` (vertical swing-clear clevis) | `0.0000` | PASS |
| Bottle-Swap | `dock-head-left-raised-carriage` vs `dock-head-left-raised-collar` | `0.597` (`+90°` unlocked bayonet lugs) | `0.0000` | PASS |
| Bottle-Swap | `dock-head-left-raised-ptfe` vs `bottle-gen2-left-tilted` | `28.535` (unobstructed bottle lift) | `0.0000` | PASS |
| Bottle-Swap | `dock-head-left-raised-body` vs `gooseneck-arm-tip` | `148.097` (swiveled `-68.8°` boom) | `0.0000` | PASS |

---

## 5. Optical Baffles, Internal Passages & Sightline Ray-Cast Proofs (`hsm ray`)

- **Cam 1 Downward-Only Baffle (`Z_pupil = 272.0`, `14°` forward):** `0` escaping rays above `α = 30.0°` downward across all `360°` azimuths from both lens center (`R = 0`) and full `R = 2.5 mm` rim; unobstructed view of tray pint center & Yeti back rim.
- **Cam 2 Downward-Only Baffle (`Z_pupil = 267.4`, `38°` forward):** `0` escaping rays above `α = 25.0°` downward across all `360°` azimuths from both lens center (`R = 0`) and `R = 1.0 mm` rim; unobstructed view of Yeti rim center (`39.0°`), Yeti back rim, and pint glass; all external side/rear flank rays hit matte-black `gooseneck-arm-tip` (`0` exposed PCB).
- **Privacy Shutter Open-State Indicator (`C-06`):** `0` hits on `privacy-shutter-orange-flag` across both `-X` and `+X` flanks when `OPEN` (`slide_dy = +20.0`, flags parked at `y_tip + 49.0..58.5`, `+10.0 mm` behind reveal windows and `+5.5 mm` ahead of the right-flank thumb slot); both reveal windows (`Z = 263.45..264.75`) stay strictly within rail height (`Z = 263.4..264.8`) with zero daylight pass-through. When `CLOSED` (`slide_dy = 0.0`), both windows show solid Brand Orange `#FF9152` and blades overlap both camera apertures by `≥ 3.0 mm`.
- **Upper Fluid Tunnel & Snout Manifold (`C-07`):** Rays along `-Y` at `x = ±2.4, Z = 285.0` run unobstructed above both cameras to `Y = -117.6`; vertical snout rays along `+Z` at `x = ±2.4, Y = -114.0` run unobstructed to `Z = 289.0`.
- **Internal Bulkhead Routing (`C-08`):** Rays along `+Y` through high-elevation whip ports `(±42, 88, 213)` and Hall wire bores `(±72, 88, 122)` pass straight across the `Y = 90..95` thermal bulkhead to the `Y = 172.0` wet/dry chimney divider.
- **Turret Hard Stop (`C-09`):** `360°` radial rays inside `companion-upper` at `Z = 245.5` confirm exact bore radii `[18.2, 22.4] mm` with a solid `125°` integral hard-stop boss spanning `207.5°..332.5°` (plus `C`-clip retention shoulder at `Z = 242.0` and `0°` spring-detent pocket).
- **Closed-Door UV Light Seal (`M-04`):** `0` horizontal rays across `Z = 39.0..44.5 mm` reach either bottle behind the stepped `Z = 41.4 / 41.7` sill labyrinth.
- **Front-Brow Display Sightlines (`M-05`):** Offset display at `DISPLAY_X = -35.0 mm` clears the `0°` nozzle snout across all 4 tested eye heights (`5'10` standing, closer standing, bent-over, level front — `4 / 4` hit `waveshare-147-screen` first).
- **Rear Exhaust Louver Visual Baffles (`M-07`):** `0` hits on `front-on-led`, `waveshare-147-body`, or `cm4-io-base-a` across all side and top rear exhaust louvers at `0°`, `-15°`, and `-28°` pitch (blocked by the full-height `Y = 172..176` wet/dry divider, twin `X = ±43.5` side cheek baffles, and integral `Y = 219.0..220.8` top exhaust screen preserving a `6.2 mm` vertical chimney duct).

---

## 6. Topological Mesh, Mass & Center-of-Gravity Summary

- **STLs (`23 / 23 PASS`):** Every single-body part (`21` STLs) has `shells = 1`, `bnd = 0`, `nm = 0`, `zero = 0`; AMS secondary-filament STLs (`companion-nameplate-ink.stl` = 45 crisp white glyphs + real `21×21` V1 Reed-Solomon QR modules for `HTTPS://HOSM.US/C001`; `privacy-shutter-orange-flag.stl` = 2 L/R flags) are watertight manifold with `bnd = 0`, `nm = 0`, `zero = 0`.
- **GLBs (`25 / 25 PASS`):** All `21` part GLBs and all `4` assembled scene GLBs have `0` boundary edges, `0` non-manifold edges, and `0` degenerate triangles.
- **Mass & Stability (`M-09`):** `companion-upper` solid volume is `1,256.7 cm³` (`~629 g` at 35% Bambu H2C sliced infill, down `-170 cm³` from prior upper shell), `companion-lower` is `1,571.5 cm³` (`~786 g` at 35% sliced infill, carrying the rising `6.0 mm` rabbet tongue to shift mass lower and let `companion-upper` print dead flat on `Z = 136.0`), anchored over the `1,274.3 g` (`4.76 mm` A36 steel) `ballast-plate-a36` at `Z = 5.0..9.76 mm`. Total printed+steel+internal dry machine mass keeps `CG_Z` low for stable full-reach `230 mm` operation.
