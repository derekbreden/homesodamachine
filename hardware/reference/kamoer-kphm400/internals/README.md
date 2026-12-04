# Kamoer KPHM600-SW3B17 Internal Breakdown Model

Parametric multi-body CAD model of the KPHM600-SW3B17 pump internals captured from Canon EOS R50 V teardown footage (`A_0001C048` and `A_0001C049`, 2026-12-03), aligned 1:1 to the coordinate frame and exterior scan datums of [`../scan_model.rs`](../scan_model.rs).

## Separable sub-assemblies

1. **Stationary drive base (`flange_drive_base`, `flange_brass_inserts`, `flange_gearbox_screws`, `drive_hub_8slot`, `gearbox_housing`, `motor_body`)** — The square mounting flange (`62.6 × 62.6 mm`, `Z = -8.0..0.0`) stays bolted to the planetary gearbox and 12 V DC motor via four Phillips screws. Its front face carries **four brass M3 inserts** (`X = ±17.0, Y = ±18.7`) and a central `Ø25.8 mm` recess holding a white POM **8-slot radial dog-clutch drive hub** (45° slot pitch).
2. **Rear pump-head body (`head_back`)** — Spans `Z = -28.5..-8.0`. Carries the rear half of the `R = 20.0 mm` (`Ø40.0 mm`) occlusion track, the rear half of both dual-ribbed outlet tube clamping saddles (`X = ±29.875`), four through-screw passages, and the rear shaft bushing. Because the same four long front M3 screws clamp `head_cover → head_back → flange_drive_base`, undoing the cover screws releases `head_back` straight off the dog clutch.
3. **Rotor assembly (`rotor_plates`, `rotor_rollers`, `rotor_shaft_and_pins`, `bearing_688z`)** — Two yellow flanged plates (`Ø31.0 mm`) holding three flanged white POM rollers on `Ø3.0 mm` stainless pins (`PCD 23.0 mm`, outer sweep `R ≈ 17.1 mm` for `~2.9 mm` occlusion gap on the `3.2 mm` double BPT wall). A slip-on **ISO `688Z` shielded ball bearing** (`8 × 16 × 5 mm`) rides on the front yellow D-bore spigot; a rear steel shaft with a transverse `Ø2.5 × 22 mm` stainless cross-pin engages the white 8-slot drive hub.
4. **Tubing & clamped stubs (`bpt_tube_loop`, `lldpe_stubs`)** — `6.4 mm ID × 9.6 mm OD` PharMed BPT (`B17`) U-loop with two straight `1/4"` (`6.35 mm OD`) black LLDPE stubs clamped inside the dual-ribbed casing troughs.
5. **Front cover (`head_cover`, `head_screws_m3x45`)** — Deep molded half-shell (`Z = -48.65..-28.5`) providing the front `Ø16.0 mm` bearing cup for the `688Z` bearing (reacting radial roller load), the front half of the `Ø40.0 mm` occlusion track, the front half of both dual-ribbed outlet clamping channels, two internal outlet-side screw towers, and two outer arch-side screw bosses.

## Photogrammetry limits

See [`photo-landmarks.json`](photo-landmarks.json) for per-feature calibration anchors and uncertainty bounds (`±0.3–0.5 mm` for optically measured internal features; verify `688Z` bore fit, `R20.0` track occlusion, and `Z` parting stackup with calipers before committing a printed replacement cover).

## Generation

```sh
tools/run -- cargo run --release --locked -j2 --manifest-path tools/hsm/Cargo.toml \
    -p hsm-sandbox --example kamoer-internals -- hardware/reference/kamoer-kphm400/internals
```

Generates four STEP / NPZ / `.step.mesh` payloads:
- `kphm600-internals-assembled`
- `kphm600-internals-exploded`
- `kphm600-head-cover-interior`
- `kphm600-open-head`
