# Sculpted faucet on Textured PEI, Mark2

The [print plate](https://homesodamachine.com/print-archive/2845f82dbf0e6e1586147ad05f8b231b53316272/2026-12-11-sculpted-faucet-textured-pei-mark2.gcode.3mf) and
[editable project](https://homesodamachine.com/print-archive/e49a30bc0fa81c295a6088851bd3639e2147647a/faucet-petgf.3mf) hold the complete black Polymaker Fiberon PET-GF15
Sculpted faucet: the Sculpted shell base (`HSM-0094`), shared shell tip (`HSM-0095`),
display cover (`HSM-0096`), 6 mm countertop mounting plate (`HSM-0092`) and side-down
handle (`HSM-0268`). `faucet-plate sculpted --production --printer Mark2 --filament-colour '#161616'`
prepared them from the current checkout (`75f22b107`) on a bare **Textured PEI Plate**
with Mark2's left hardened 0.4 mm Standard nozzle (`+0.10 mm` requested Z trim,
`G29.1 Z0.08` emitted).

The [launch receipt](launch.json) records Mark2 accepting task **`1552729987`**
(`RUNNING`, `print_error: 0`, `1,315` printer layers, `409 min` reported, all AI
detectors on at `high`; Mark1 was `IDLE` with no shared-circuit conflict).
The [package record](package.json) binds the archive's G-code and acceleration-planner
estimate (`24,498.2 s`, `153.17 g`, `2,261` course groups).

The [verification record](verification.json) summarizes the pre-send checks read from
the archive:

- All five embedded meshes match `hardware/cad-artifacts.json` byte-for-byte, including
  the deepened regular-M3 insert pods on the base (`local_solid_regions` through `Z = 14.01 mm`)
  and the 6 mm mounting plate with 13 counterbore support-ring courses (`0.12 mm` below the
  `3.20 mm` shoulder).
- `petgf-cooling` normalized `754` internal top-shell bridges (`103.18 mm`), seeded
  `11,929` bridge-foundation paths and cooled `19,177` tip-end moves at 70% fan
  ([cooling receipt](cooling.json)).
- `sculpted-trial replay` reports `54.189 mm` minimum shared bed-edge inset, `0` initial
  travel anomalies, `0` unknown extrusion samples, `3.424 mm` cross-object clearance
  witness while depositing and `>= 1.340 mm` minimum head-body clearance across all phases.
- `hsm-gcode harm --object 1902` reports `0` travels below a bead top.

The [foundation record](foundation.json), [tip courses report](tip-courses.json),
[warp](tip-warp.json), [cooling receipt](cooling.json) and [flow cap](flow-cap.json)
are the run's own.
