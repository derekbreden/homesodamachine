# Reed Stick PCBA Review Checklist

Closed pre-order review checklist for [`reed-stick.tsx`](reed-stick.tsx),
following the same seven-section structure as
[`../pcba/review-checklist.md`](../pcba/review-checklist.md). Verified against
the rendered fabrication set and automated audits (`render-board.ts` scorecard,
`hsm-pcb orientation`, `hsm-pcb silk-audit`, and `hsm-pcb model`).

---

## 1. Electrical correctness

- [x] **Net connectivity** — 0 open nets (`scorecard.ts` connectivity gate). Each switch (`S1`–`S4`) closes its dedicated sense line (`R1`–`R4`) to `GND` (`J1` pin 1).
- [x] **Power rail topology** — N/A (passive switch array; no supply rail on board).
- [x] **Pull-ups / pull-downs** — Handled on main board (`pcba.tsx` MCP23017 100 kΩ internal pull-ups to 3.3 V on `RA1`–`RA4` / `RB1`–`RB4`); switches pull active-LOW to `GND`.
- [x] **Decoupling / bypass caps** — N/A (no active silicon on board).
- [x] **Reference / analog integrity** — N/A (digital switch closures only).
- [x] **Reset & boot straps** — N/A.
- [x] **Unused pins** — `J1` mechanical hold-down anchor tabs (`SH1`, `SH2`) are tied to `net.GND` and stitched through the FR4 via dedicated through-vias (`±7.98, 50.8` and `-7.98, 52.8`); zero floating metal.

## 2. Current, power, and thermal

- [x] **Trace ampacity** — `ampacity-audit.ts`: 0 narrow traces. All signal traces are `0.35 mm` (`> 0.30 mm` rule) carrying `~33 µA` (3.3 V / 100 kΩ); `GND` return spines are `0.80 mm` (1 oz Cu).
- [x] **Copper-weight assumption** — 1 oz outer copper, matching [`order.md`](order.md).
- [x] **Connector / terminal current ratings** — `C7429674` JST-XH 5P rated 3 A / 250 V; `C315909` reed rated 0.5 A / 200 VDC / 10 W. Actual load is `3.3 V / 33 µA` (> 10,000× margin).
- [x] **Component dissipation & heat** — Negligible (`< 1 µW`). Operating environment `2 °C..40 °C` inside chilled cold core; Littelfuse `59170` rated `−40 °C..+125 °C`.
- [x] **Inrush / transient current** — N/A.
- [x] **Voltage drop** — Longest sense trace (`S1` → `J1.R1`, `~130 mm` × `0.35 mm` 1 oz Cu) is `~0.18 Ω`, negligible against 100 kΩ pull-up.

## 3. Protection & fault tolerance

- [x] **Reverse polarity / Overvoltage / ESD / Overcurrent / Inductive kickback** — N/A on stick (passive reed contacts; 3.3 V logic-level inputs terminate on main board MCP23017).
- [x] **Fail-safe behavior** — Unplugged connector or broken wire reads HIGH (open = no magnet detected) on all four stations; firmware detects invalid/zero-reed state rather than falsely reporting full.
- [x] **Environmental & mechanical protection** — All four reed switches (`C315909`) are factory thermoset-overmolded (no exposed fragile glass envelope); mounted on the dry outer wall of the PETG reservoir cup, sliding into integral C-rails so expanding PU foam cannot crack or displace the reeds.

## 4. Signal integrity & EMC

- [x] **Ground strategy** — Continuous top `GND` copper pour (`GNDTOP`) stitched across the board's full length to symmetric dual bottom `GND` return rails (`x = −7.6 mm` and `x = +6.8 mm`) via 12 through-vias.
- [x] **Return-current paths** — Top `GND` pour borders all four sense traces directly; low-speed DC switch transitions (`< 10 Hz`).
- [x] **Crosstalk** — `1.000 mm` minimum copper-to-copper clearance floor across the entire board with grounded pour separating adjacent sense lines where space allows.
- [x] **I/O filtering / Clock / Emissions** — Software debounce on MCP23017 reads; no clocks or high-speed switching on board.

## 5. Layout & manufacturability (DFM)

- [x] **Clearances** — `1.000 mm` realized copper-to-copper floor (7× JLCPCB's `0.127 mm` minimum); `1.979 mm` minimum IPC-7351 courtyard spacing.
- [x] **Trace width / spacing vs. fab minimums** — `0.35 mm` min signal trace, `0.80 mm` `GND` spines, `0.40 mm` pour clearance.
- [x] **Via sizes & annular rings** — 12 plated through-vias at `0.60 mm` pad / `0.30 mm` drill (`0.15 mm` annular ring vs `0.10 mm` JLCPCB min). **0 via-in-pad** — standard tented vias, no POFV needed.
- [x] **Solder-mask slivers & silk-on-pad** — `hsm-pcb silk-audit`: **0 silk-on-bare-copper, 0 silk-on-silk-path, 0 silk-on-silk-text**. Scorecard: **0 slivers, 0 shadows, 0 errors**.
- [x] **Single- vs. double-sided assembly** — 100% top-side SMD (0 bottom parts, 0 THT parts) → JLCPCB Economic PCBA.
- [x] **Component courtyards & keep-outs** — `connector-audit`: 0 flagged; `J1` sits `22.4 mm` clear below `S4` for comfortable vertical plug/unplug access.
- [x] **Board edge margins** — `0.50 mm` copper pour pullback on all four edges; `J1` body (`17.50 mm` wide) sits `1.25 mm` inside each long board edge (`±10.0 mm`).
- [x] **Fiducials & tooling** — 3 non-collinear global vision fiducials (`FID1`–`FID3`, 1.0 mm copper / 2.0 mm mask opening).
- [x] **Paste / stencil coverage** — `18/18` top SMD pads covered (`scorecard.ts` paste gate).

## 6. Component sourcing, BOM, and footprint fidelity

- [x] **Every part sourced** — `5/5` placements carry verified JLCPCB part numbers (`C315909` ×4, `C7429674` ×1).
- [x] **Stock & lifecycle risk** — Verified live 2026-11-28: `C315909` = 18,963 in stock, `C7429674` = 12,595 in stock. Drop-in second sources verified and imported (`C2681547` 10,309 stock, `C2905027` 4,888 stock, `C3029479` 905 stock). See [`jlcpcb-parts.md`](jlcpcb-parts.md).
- [x] **Basic vs. Extended** — 2 unique Extended parts (`$6.18` total Extended fee on Economic PCBA, verified on `W2026112914027678`).
- [x] **Footprint matches the real part** — Both footprints imported verbatim via `tsci import C315909` and `tsci import C7429674` (`0` hand-drawn footprints gate). 3D OBJ bounds verified against physical datasheets and cold-core clearances (`J1` `6.20 mm` tall clears Reservoir B's inward potting boss by `0.62 mm`).
- [x] **Polarity & pin-1 orientation** — `hsm-pcb orientation`: **5 placed parts, 0 flagged**. Verified `J1` at `pcbRotation={180}` points mating mouth `+Y` (up) with monotonic pin order `[1:GND, 2:R4, 3:R3, 4:R2, 5:R1]`.
- [x] **Voltage / temp / tolerance ratings** — `C315909` 10–15 AT, −40..+125 °C, 200 VDC; `C7429674` −25..+85 °C, 250 V / 3 A.

## 7. Documentation — driven from the board

- [x] **BOM matches the board** — `hardware/ledger/bom.md` and `hardware/ledger/materials.json` updated alongside the board.
- [x] **Wiring & cable-assembly docs match the board** — `hardware/assembly/cable-assemblies.md`, `hardware/assembly/cold-core.md`, `hardware/wiring/installed/bundle-routes.json`, and `tools/hsm/assembly-docs/src/wiring/terminals.rs` land directly on `J1`.
- [x] **Pinout / interface notes reflect actual copper** — [`README.md`](README.md) table matches `reed-stick.tsx` and `reed-stick.picks.json`.
- [x] **Snapshots are honest & dated** — Stock snapshot in [`jlcpcb-parts.md`](jlcpcb-parts.md) dated 2026-11-28.
- [x] **No decision-narrative drift** — All docs state current design only.

---

## Sign-off

All static checks pass (`12/12` scorecard gates, `100%` manual routing, `0` orientation flags, `0` silk overlaps, `0` via-in-pad). Live JLCPCB 3D placement preview verified `J1` mouth direction (`+Y`, toward `TOP`) and `S1`–`S4` alignment (`0` manual rotation changes) on first batch `W2026112914027678`. Remaining physical validation: run a wet float pull-in/drop-out height test in a printed cup before locking a larger production batch.
