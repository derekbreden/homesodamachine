# JLCPCB parts inventory — reed stick

Parts confirmed in the JLCPCB assembly library (`jlcpcb.com/partdetail/<slug>/<C#>`)
via the live JLCPCB SMT component catalog API. Footprints are imported verbatim
with `tsci import <C#>` into [`imports/`](imports/) — zero hand-drawn land
patterns. Stock and unit prices are point-in-time snapshots dated 2026-11-28.

## Active BOM (2 unique parts, 5 placements per stick)

| Board use | Qty | Manufacturer / MPN | Package / Specs | LCSC | Library | Stock (2026-11-28) | Unit (1+ / 10+ / 30+ / 100+) |
|---|---|---|---|---|---|---|---|
| `S1`–`S4` — level reed switches | 4 | Littelfuse `59170-1-S-00-D` | SMD thermoset overmolded SPST-NO, 10–15 AT, −40..+125 °C, `16.25 × 2.29 × 2.42 mm` (body `11.43 mm`), 200 VDC / 0.5 A / 10 W | `C315909` | Extended | 18,963 | \$0.6414 / \$0.5430 / \$0.4741 / \$0.4167 |
| `J1` — 5-pin harness wafer | 1 | Megastar `ZX-XH2.54-5PWT` | SMD right-angle 5P JST-XH (`2.5 mm` pitch) + 2 SMD anchor tabs, `17.50 × 10.50 × 6.20 mm` | `C7429674` | Extended | 12,595 | \$0.0844 (1+) / \$0.0680 (10+) |

- **Total unique Extended parts:** 2 (`$6.18` Extended components fee on JLCPCB Economic PCBA, verified on order `W2026112914027678`).
- **Per-stick BOM at qty 10 (5 machines):** `4 × $0.4741 + 1 × $0.0680 ≈ $1.96` in components (~`\$3.93` per machine for both sticks).
- **All SMD, top-side only:** zero through-hole parts, zero wave/hand soldering surcharge.

## Verified 3D body bounds and pin-1 orientation (from imported EasyEDA/JLCPCB OBJs)

| Part | LCSC | Imported OBJ bounds at rot 0 (`X × Y × Z`, mm) | Placed `pcbRotation` | Board orientation |
|---|---|---|---|---|
| `A_59170_1_S_00_D` (`S1`–`S4`) | `C315909` | `X ∈ [-8.125, +8.125]` (`16.250`), `Y ∈ [-1.145, +1.145]` (`2.290`), `Z ∈ [0, 2.417]` | `90°` | Long axis vertical along float guide rod (`±Y`); non-polarized SPST-NO |
| `ZX_XH2_54_5PWT` (`J1`) | `C7429674` | `X ∈ [-8.750, +8.750]` (`17.500`), `Y ∈ [-5.250, +5.250]` (`10.500`), `Z ∈ [0, 6.200]`; solder tails at `y = +3.70`, mating shroud mouth faces `−Y` (`y = -5.25`) | `180°` | Mating mouth faces `+Y` (up, toward top of reservoir); pin 1 (`GND`) at `x = +5.0`, pin 5 (`R1`) at `x = -5.0`; `SH1`/`SH2` anchor tabs at `x = ±7.98, y = 47.70` |

## Verified second sources (2026-11-28 live snapshot)

Every second source below was checked on JLCPCB's live SMT catalog and verified
via `tsci import` against the primary footprint.

### Reed switch (`S1`–`S4`) fallbacks

| LCSC | Manufacturer / MPN | AT Band | Library | Stock (2026-11-28) | Unit (1+) | Footprint compatibility |
|---|---|---|---|---|---|---|
| `C5342216` | Littelfuse `59170-1-T-00-D` | 15–20 AT | Extended | 265 | \$0.7798 | Identical Littelfuse 59170 gull-wing package; slightly less sensitive (confirm pull-in margin in wet bench test before substituting) |
| `C5346097` | Littelfuse `59170-1-S-00-C` | 10–15 AT | Extended | 25 | \$0.7937 | Identical 10–15 AT switch, cut-tape/reel variant (low stock; check before use) |

### Right-angle 5-pin SMD JST-XH (`J1`) drop-in fallbacks

| LCSC | Manufacturer / MPN | Library | Stock (2026-11-28) | Unit (1+) | Pad & OBJ verification vs `C7429674` |
|---|---|---|---|---|---|
| `C2681547` | SHOU HAN `2.54-5P WT` | Extended | 10,309 | \$0.0814 | Drop-in same land pattern & pin numbering (`17.50 × 10.20 × 6.10 mm` OBJ — 0.1 mm shorter, clears Res B potting boss by an extra 0.1 mm) |
| `C2905027` | DEALON `XH-5PWB` | Extended | 4,888 | \$0.0991 | Drop-in same land pattern & pin numbering |
| `C3029479` | XUNPU `WAFER-XH2.54-5PWB` | Extended | 905 | \$0.1321 | Imported land pattern matches `C7429674` pads to `0.001 mm` (`17.50 × 10.50 × 6.20 mm` OBJ) |
