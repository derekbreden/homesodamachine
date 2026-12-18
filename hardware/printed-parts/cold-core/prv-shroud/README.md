# Carbonator pressure-relief valve shroud

3D-printed PET-GF cup that surrounds the Control Devices SV-125
pressure-relief valve on Port 4 of the carbonator
during the cold-core body foam pour. The shroud preserves the air
cavity the open-port pop-off PRV needs to function.

[`numbers.rs`](numbers.rs) holds the dimensions, and
[`prv_shroud.rs`](prv_shroud.rs), the build step, writes the STEP, f64 model,
STL and viewer payload from them.

The SV-125 (per [`assembly/pressure-vessel.md`](/hardware/assembly/pressure-vessel.md)
step 9) is installed via a TAISHER 316L 90° street elbow on Port 4
with the SV-125's body extending laterally inside the ~30 mm above-carbonator
elbow envelope. The body foam pour ([`/hardware/printed-parts/cold-core/foam-shell/`](/hardware/printed-parts/cold-core/foam-shell/))
fills the surrounding foam zone with closed-cell polyurethane.

The SV-125 is an open-port pop-off design: the discharge gas exits
**radially through a single side port** in the smooth body cylinder
between the NPT threads and the hex, and the spring chamber above
the hex is open to atmosphere through **two large bonnet windows**.
Both features require ambient-pressure air around them.

The line downstream of the PRV seat is unpressurized in normal
operation, only briefly elevated during a relief event.

## Geometry

 ID × OD × overall length, wall and cap,
single ⌀ vent bored radially through the barrel's −Y wall
 from the open end.

Reference dimensions measured at the install (SV-125 hand-tight in
the TAISHER M×F 90° elbow, no PTFE torque applied):

| Surface | Diameter |
|---|---|
| TAISHER elbow smooth cylinder OD (the seat surface) | 18.8 mm |
| SV-125 hex outer corners (across points) | 16.0 mm |
| Shroud ID | |

ID is sized for a 0.15 mm radial slip-fit over the elbow's
controlled-OD smooth cylinder at the seat end (the only good
sealing surface in the stack). Above that, the shroud floats around
the SV-125's body with ~1.5 mm radial gap at the hex and larger gaps
above.

The cavity length matches the measured stack from the bottom
of the elbow's smooth cylinder to the very tip of the SV-125
pull-ring with the valve hand-tight in the elbow. After full PTFE
torque the stack shortens by a turn or two; the cap thickness
gives a few mm of clearance above the pull-ring at full torque.

Print with the closed cap on the bed and supports off. The radial vent bridges
at its print-up crown using the designed clearance. The axial cavity opens upward.

## Subassembly procedure

The TAISHER elbow, SV-125 and printed shroud form a bench subassembly.
Clear GE Advanced Silicone 2 Window & Door on the exterior
shroud-to-elbow joint keeps insulation foam out of the relief cavity.
Use the [GE data sheet](https://gesealants.com/wp-content/uploads/2020/06/TD-GE-Advanced-Silicone-2-WD-June-1-2024.pdf)
for working and cure conditions.

The LLDPE vent tube and the foam-shell pass-through are not part of
this subassembly — the LLDPE is pushed into the shroud's barrel hole
during cold-core build, after the subassembly is threaded into Port 4
and the carbonator is lowered into the foam shell.

1. Thread the SV-125 into the TAISHER M×F 90° street elbow's
   lateral F outlet with Millrose PTFE tape on the threads. Snug
   hand-tight + a turn or two with a wrench on the SV-125's hex.
2. **Pull-test the SV-125.** With the elbow held in the bench vise
   on its M-end shank (no pressure source), pull the SV-125's
   stainless-steel pull-ring straight up against the spring with
   light force. The disc should lift cleanly off the seat and snap
   back when released. A free, snappy pull-ring confirms the disc
   and spring move without binding. This is the **last opportunity
   for manual access to the pull-ring** — the shroud in step 3
   encloses it permanently. If the pull-ring binds or doesn't
   return cleanly, replace the SV-125 before proceeding.
   While the valve-to-elbow threads are still visible, connect the elbow's
   male inlet to the [4 psig hand tester](../../../assembly/cold-core.md#leak-check-the-plumbed-carbonator)
   through a spare ¼-inch stainless coupling, PI010822S and tube offcut.
   Tee a spare push-fit ball valve into the test line as a bleed. Close
   that valve for the hold and leave the discharge and bonnet windows open.
   Check the threads with bubble fluid, open the bleed until the gauge
   reads zero, then rinse and dry the exterior. Correct any leak and
   repeat before covering the joint. Remove
   the bench adapter while holding the elbow so the tested joint stays made up.
3. Slip the shroud over the SV-125 from the pull-ring end, sliding
   it down past the cap-side opening, past the hex, past the
   discharge side port, until the open end of the shroud seats on
   the smooth ⌀18.8 mm cylindrical section of the elbow.
4. Prove adhesion on scrap printed PET-GF and stainless before applying
   the sealant. Seal the exterior shroud-to-elbow joint and verify that
   the relief cavity and vent stay clear. Let the sealant cure fully before
   the foam pour. Record sealant usage per joint after the trial.

The prepared subassembly threads into Port 4 of the
[carbonator](/hardware/assembly/pressure-vessel.md#9-install-elbows-and-prv).

The LLDPE push-in and routing through the foam-shell’s +Y flank happen
later, at [`/hardware/assembly/cold-core.md`](/hardware/assembly/cold-core.md)
step 5.

The shroud keeps the discharge side port and spring-chamber bonnet windows
clear of the foam. Its flush downward barrel bore opens into a short LLDPE
tube seated flush with the inside cavity floor (no proud lip to trap
condensate). The tube drops `2.00 mm` vertically, turns along its `R = 14.0 mm`
bend arc across the `12.7 mm` west lane, and exits the cold core’s `+Y` flank
`15.94 mm` below the shroud underside while still pitching `9.3%` (`5.3°`)
downward at its flush-cut mouth. Across the `0.55 mm` gap it opens into the
enclosure’s west-wall relief chase (`2.88 mm` below the tube bottom), which
drops `50.0 mm` vertically and exits outside the cabinet down a `45°` ramp,
giving a continuous downward path from the cold shroud cavity out of the
machine.

The cavity is vented during ordinary operation. Its pressure during a relief
event, and the installed valve’s discharge capacity with this shroud, tube and
chase, remain unqualified. Once foam is poured around the shroud, the SV-125
cannot be unscrewed without destroying the foam shell; the cold-core foam pour
is the serviceable boundary.

## Regression baseline

Geometry is parametric on five scalars (the bore, wall, cap, cavity
length and vent socket) in [`numbers.rs`](numbers.rs). Any change to those is a deliberate
geometry shift and should land with a measured rationale.

| metric | value |
|---|---|
| bbox X | |
| bbox Z | |
| bbox Y | |
| volume | |
