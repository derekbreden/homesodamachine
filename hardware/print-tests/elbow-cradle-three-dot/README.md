# Elbow Cradle Three-Dot Snap Test Pair

Bench test pair combining the [`equipment_snap`](../../printed-parts/enclosure/enclosure/numbers/equipment_snap.rs) three-dot catch section with the [`elbow-cradle`](../../printed-parts/zone-c/funnel/README.md) (`HSM-0073`) and `funnel-frame` underside.

## Design

- **Shared three-dot catch section**: [`coupon.rs`](coupon.rs) imports `equipment_snap::CHEEK`, `equipment_snap::wing`, `WALL = 2.0 mm`, `FREE_BIAS = 0.80 mm`, `LIP_Z = 0.36 mm`, and `CAPTURE = 1.57 mm` directly without duplicating profiles.
- **Continuous XY-plane L-arm wings**: Each `2.00 mm` spring leaf exits the central elbow block at `Z_world = 288.71..290.71` (`+1.59 mm` above `yb-stem-elbow/1`) through `R2.0 mm` root fillets, turns through a concentric $G^1$ `R2.50 / R4.50 mm` elbow, and feeds directly into `equipment_snap::wing(-28.40)`. Across the `19.0 mm` wing span (`Y_world = 178..197`), Castigliano beam stiffness matches the accepted three-dot enclosure snaps (`0.918` vs `0.931 N/mm/mm`, `40.1 N/side` insertion force) at `1.00%` nominal peak bending strain (`34%` below the `1.52%` enclosure snap baseline), and downward load generates a net closing moment that resists cam-out.
- **Zero-support print poses**:
  - `elbow-cradle` prints aft-face down (`X -90°`, `Y_world = 197.00` on bed), `3` Classic wall loops + `100%` zig-zag infill, keeping continuous glass-filled fibers wrapping around the roots, L-elbows, leaves, and noses in every XY layer.
  - `funnel-frame-receiver` prints upright on its underside (`Z_world = 299.90` on bed) with `100%` solid zig-zag modifiers on both `3.01 mm` cheek backing walls and `bridge_angle = 180` so both `5.82 × 19.50 mm` pocket ceilings bridge across the short `5.82 mm` X span (`7.22 mm` anchored roads).
- **Slotless drain floor and flush seating**: Placing the catch pockets outboard (`OUTER = 25.30 mm`, `3.01 mm` outside the unchanged `36.6 × 41.6 mm` silicone funnel socket) removes all wing slots from the `6.15 mm` drain floor. The NeoFit `ATEU44W` elbow slides in from the aft mouth (`0.000 mm³` interference, `+0.537 mm` min slide clearance) under `2.32 mm` upper retaining C-cheeks that seat flush against the receiver underside (`Z_world = 299.90`) while the wing crests stop `0.23 mm` short of the pocket roof (`0.43 mm` with elastic coupling).
- **Full-assembly clearance**: Checked against all `733` machine solids in world coordinates — minimum clearance is `1.93 mm` (`drain-outlet-stem/1`: `1.93 mm`, `yb-stem-elbow/1`: `1.99 mm`, `tube-fluid-16`: `2.31 mm`, `funnel`: `2.35 mm`).

## Rebuild

```sh
tools/run -- cargo run --release --locked --manifest-path tools/hsm/sandbox/Cargo.toml --example elbow-cradle-three-dot
tools/run -- tools/hsm/target/release/enclosure-print-prep elbow-cradle-three-dot --slice --review --output hardware/print-tests/elbow-cradle-three-dot/prints/mark2
```

## Mark 2 Test Print (2026-12-01)

- **Job**: Mark 2 task [`1512004271`](prints/mark2/2026-12-01-elbow-cradle-three-dot-mark2-1472afe5/launch.json), launched `2026-12-01T23:07:28Z`, finished `120/120` layers (`FINISH`, `print_error: 0`, `hms: []`, `39.32 g`).
- **Archive**: [`2026-12-01-elbow-cradle-three-dot-mark2-1472afe5.gcode.3mf`](prints/mark2/2026-12-01-elbow-cradle-three-dot-mark2-1472afe5/2026-12-01-elbow-cradle-three-dot-mark2-1472afe5.gcode.3mf) (`PET-CF #161616`, left `0.4 mm` hardened nozzle, Textured PEI, `G29.1 Z0` + `G29.1 Z0.08`, `0` supports, `93.7 mm` min bed margin).
- **Physical result** ([`physical-result.json`](prints/mark2/2026-12-01-elbow-cradle-three-dot-mark2-1472afe5/physical-result.json)): Accepted by Derek in hand — *"Turned out perfectly - worked perfectly - snapped together tight and firm all around - resists \*a lot\* of force pushing on the stem."*

## Bench Check

1. **Dry-fit NeoFit `ATEU44W` elbow**: Slide the elbow straight forward into the cradle's open aft mouth with the stem pointing up through the `7.05 mm` slot. Confirm smooth slide-in, radial retention under the `2.32 mm` upper C-cheeks, and zero binding.
2. **Snap engagement**: Hold the receiver upright (`Ø6.75 mm` bore down, silicone pocket up) and push the loaded cradle straight up into the twin outboard pockets. Check for an audible/tactile three-dot click and flush underside seating with no vertical play.
3. **Retention under load**: Pull straight down on the cradle body and tug lightly on the elbow stem/tube to confirm the self-locking L-arms tighten rather than camming out.
4. **Tool-free finger release**: Reach into the open `10.3 × 9.2 mm` fore/aft U-bays, pinch both wings outward slightly, and pull straight down. Cycle 5–10 times and inspect the `R2.0` roots and `R2.5/R4.5` L-elbows for stress whitening or looseness.
