# Circuit boards

Three JLCPCB-assembled SMD boards ship in the machine:

- **Main control board** ([`pcba/`](/hardware/pcb/pcba/)) — 4-layer ESP32 /
  MCP23017 / TBD62083A / DRV8870 controller with through-hole field connectors.
- **Flavor reservoir reed stick** ([`reed-stick/`](/hardware/pcb/reed-stick/)) —
  2-layer single-sided SMD sensor strip carrying four overmolded Littelfuse
  `59170-1-S-00-D` reed switches (`S1`–`S4`) and a right-angle 5-pin SMD JST-XH
  header (`J1`). Two identical boards slide into the integral C-rails on
  Reservoirs A and B.
- **Front-bay sump leak stick** ([`leak-stick/`](/hardware/pcb/leak-stick/)) —
  2-layer single-sided SMD differential sealed-capacitive blade (`HSM-0589`)
  carrying matched dual-face soldermask-sealed `C_sense`/`C_ref` combs, a
  mutually gated `74HC132D` quad Schmitt-trigger NAND oscillator, 3.3 V ESD
  clamps, and a right-angle 4-pin SMD JST-XH header (`J1`). Slides vertically
  into integral PET-GF C-rails over the front-bottom drainage sump.

The main board is a **full PCBA**: JLCPCB-assembled SMD silicon with
through-hole field connectors, no plug-in modules. It lives in
[`pcba/`](/hardware/pcb/pcba/) — `pcba.tsx` is the board, built in
[tscircuit](https://tscircuit.com); see
[`pcba/README.md`](/hardware/pcb/pcba/README.md) for the toolchain and the
render/verify loop.

`pcba.tsx` is the **canonical source of truth for the pin map** — the ESP32 GPIO
assignments and the MCP23017 I²C bank usage (which MCP / port drives which valves
+ condenser fan, and reads which reeds). Those choices are layout-driven and the
board is what gets fabricated, so the wiring diagrams are **derived views kept in
sync with the board**, not the other way round:

- [`esp32-pinout.mmd`](/hardware/wiring/esp32-pinout.mmd) — the ESP32 GPIO map
  (a view of the board).
- [`valve-control.mmd`](/hardware/wiring/valve-control.mmd) — the MCP23017 I²C
  banks (0x20/0x21) and the valve / reed / condenser-fan wiring (a view of the
  board).
- [`ac-wiring-schedule.md`](/hardware/wiring/ac-wiring-schedule.md) — the
  run-by-run field-harness schedule (its own concern, not derived from the pin map).
- [`power.mmd`](/hardware/wiring/power.mmd) — the power topology (likewise).

"Canonical" here means *the single source everyone derives from* — not a claim the
pins are bring-up-validated (they are provisional until the board is tested). A pin
change lands in `pcba.tsx` first, then propagates to these views.

The explicit [`repo-tools check pinmap`](/tools/hsm/repo-tools/src/integrity.rs) reading compares the
canonical pin map from `pcba.tsx` and fails if `esp32-pinout.mmd`, the GPIO constants
of the assembly documents' Rust program, or the BOM disagree — a board pin missing from
the docs, a document's GPIO on the wrong role, or an electrical BOM part with no pad
(the failure that left the piezo buzzer and the MQ-6 gas sensor wired to nothing). Run `repo-tools check pinmap` when reviewing a pin change or preparing a board order. Its exit status reports agreement or drift.

Before uploading a fab set to a vendor, push the stamped commit to `origin/main` so the
revision printed on the board always resolves; never amend or rewrite that commit afterward.

Module part numbers are in [`/hardware/ledger/bom.md`](/hardware/ledger/bom.md) §1.
