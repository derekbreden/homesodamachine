# Flavor reservoir reed stick — full SMD PCBA

A single-sided JLCPCB-assembled SMD sensor strip that replaces hand-soldered
bare glass reed switches on the flavor reservoirs. One identical
`20.0 × 187.0 × 0.8 mm` 2-layer board serves both Reservoir A (`+X` shell wall)
and Reservoir B (`−X` shell wall, rotated 180° around Z so the component face
points outward and the `J1` connector opening points `+Z` up).

## Building

```sh
cd hardware/pcb/reed-stick
bun render-board.ts reed-stick.tsx
```

regenerates the fabrication package (`out/reed-stick.gerbers.zip`,
`out/reed-stick.bom.csv`, `out/reed-stick.cpl.csv`), the 2D copper/mask views
(`out/reed-stick.{top,bottom,overlay,topmask,bottommask}.{svg,png}`), the
routed `out/reed-stick.circuit.json`, and `out/reed-stick.picks.json` (which
carries the executable scorecard shown in the site viewer's Board-checks panel).

The 3D assembly (`out/reed-stick.glb` + `top3d`/`bottom3d` textures) and the
automated part-orientation and silkscreen checks run via `hsm-pcb` from the
repository root:

```sh
tools/run -- hsm-pcb model hardware/pcb/reed-stick/out/reed-stick.circuit.json
tools/run -- hsm-pcb orientation hardware/pcb/reed-stick/out/reed-stick.circuit.json
tools/run -- hsm-pcb silk-audit hardware/pcb/reed-stick/out/reed-stick.circuit.json
```

## Geometry and pinout

Board coordinates map to the cold-core shell frame as `shell Z = board y + 106.70 mm`
and `shell Y = +32.50 mm ± board x` (`+x` toward `+Y` on Reservoir A, `−x` toward
`+Y` on Reservoir B). The board spans `shell Z = 13.20..200.20 mm` (`1.95 mm`
below the reservoir cup rim at `202.15 mm`), sliding vertically into integral
support-free PETG C-rails on the reservoir cup's outer flat wall (`|shell X| = 129.40..130.20 mm`).

| Ref | Part | Board Y (mm) | Shell Z (mm) | Appliance Z (mm) | Net / Role |
|---|---|---|---|---|---|
| `S1` | Littelfuse `59170-1-S-00-D` (`C315909`) | −81.0 | 25.70 | 45.70 | Empty / low (`R1` → `GND`) |
| `S2` | Littelfuse `59170-1-S-00-D` (`C315909`) | −27.0 | 79.70 | 99.70 | 1/3 level (`R2` → `GND`) |
| `S3` | Littelfuse `59170-1-S-00-D` (`C315909`) | +27.0 | 133.70 | 153.70 | 2/3 level (`R3` → `GND`) |
| `S4` | Littelfuse `59170-1-S-00-D` (`C315909`) | +81.0 | 187.70 | 207.70 | Full (`R4` → `GND`) |
| `J1` | Megastar `ZX-XH2.54-5PWT` (`C7429674`) | +44.0 | 150.70 | 170.70 | 5-pin RA SMD JST-XH (mouth `+Z` up; mated mouth and pads sealed flush with GE Advanced Silicone 2 before the pour) |

### `J1` pinout (monotonic, uncrossed to both `J6` and `J7`)

| `J1` Pin | Silk | Net | Mates to main board |
|---|---|---|---|
| 1 | `G` | `GND` | `J6` pin 5 (`GND`, Reservoir A) / lid GND WAGO (Reservoir B) |
| 2 | `R4` | `R4` | `J6` pin 4 (`RA4`) / `J7` pin 4 (`RB4`) |
| 3 | `R3` | `R3` | `J6` pin 3 (`RA3`) / `J7` pin 3 (`RB3`) |
| 4 | `R2` | `R2` | `J6` pin 2 (`RA2`) / `J7` pin 2 (`RB2`) |
| 5 | `R1` | `R1` | `J6` pin 1 (`RA1`) / `J7` pin 1 (`RB1`) |
| 6, 7 | — | `GND` (`SH1`/`SH2`) | SMD mechanical hold-down anchor tabs, stitched through FR4 |

## Files

- [`reed-stick.tsx`](reed-stick.tsx) — board source, placement, 100% hand-authored `pcbPath` routing, and top `GND` pour.
- [`parts.tsx`](parts.tsx) — wrappers binding verbatim `tsci import` footprints and JLCPCB supplier part numbers.
- [`imports/`](imports/) — verbatim `tsci import` land patterns (`A_59170_1_S_00_D.tsx`, `ZX_XH2_54_5PWT.tsx`).
- [`jlcpcb-parts.md`](jlcpcb-parts.md) — JLCPCB library inventory, live stock snapshot, pricing, and verified drop-in second sources.
- [`order.md`](order.md) — exact JLCPCB order-form parameters, Economic PCBA settings, panelization notes, and orientation check table.
- [`review-checklist.md`](review-checklist.md) — closed pre-order design review checklist.
