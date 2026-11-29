# JLCPCB parts inventory — leak stick

Parts confirmed in the JLCPCB assembly library (`jlcpcb.com/partdetail/<slug>/<C#>`)
via the live JLCPCB SMT component catalog API. Footprints are imported verbatim
with `tsci import <C#>` into [`imports/`](imports/) — zero hand-drawn land
patterns. Stock and unit prices are point-in-time snapshots dated 2026-11-28.

## Active BOM (8 unique parts, 11 placements per stick)

| Board use | Qty | Manufacturer / MPN | Package / Specs | LCSC | Library | Stock (2026-11-28) | Unit (1+ / 10+ / 30+) |
|---|---|---|---|---|---|---|---|
| `U1` — quad Schmitt NAND | 1 | Nexperia `74HC132D,653` | SO-14 (`8.60 × 6.01 × 2.00 mm`), 2.0–6.0 V, −40..+125 °C | `C5601` | Extended | 16,686 | \$0.2779 / \$0.2184 / \$0.1928 |
| `J1` — 4-pin harness wafer | 1 | Megastar `ZX-XH2.54-4PWT` | SMD right-angle 4P JST-XH (`2.5 mm` pitch) + 2 SMD anchor tabs, `15.00 × 10.50 × 6.20 mm` | `C7429673` | Extended | 69,860 | \$0.0785 / \$0.0663 / \$0.0601 |
| `D1`, `D2` — 3.3 V TVS clamp | 2 | onsemi `ESD9B3.3ST5G` | SOD-923 (`1.00 × 0.60 × 0.42 mm`), bidirectional 3.3 V working, 15 pF (same part as `pcba.tsx`) | `C96512` | Extended | 87,330 | \$0.0442 / \$0.0350 / \$0.0304 |
| `R1` — `C_sense` timing | 1 | UNI-ROYAL `0603WAF3003T5E` | 0603 `300 kΩ` ±1%, 100 mW | `C23024` | **Basic** | 431,512 | \$0.0024 / \$0.0018 / \$0.0016 |
| `R2` — `C_ref` timing | 1 | UNI-ROYAL `0603WAF2003T5E` | 0603 `200 kΩ` ±1%, 100 mW | `C25811` | **Basic** | 1,478,630 | \$0.0019 / \$0.0015 / \$0.0012 |
| `R4` — `SEL` fail-safe pull-down | 1 | UNI-ROYAL `0603WAF1003T5E` | 0603 `100 kΩ` ±1%, 100 mW | `C25803` | **Basic** | 13,669,075 | \$0.0026 / \$0.0020 / \$0.0017 |
| `R3`, `R5`, `R6` — series damping & `3V3` filter | 3 | UNI-ROYAL `0603WAF2200T5E` | 0603 `220 Ω` ±1%, 100 mW | `C22962` | **Basic** | 2,571,489 | \$0.0016 / \$0.0013 / \$0.0011 |
| `C1` — `U1.VCC` HF bypass | 1 | YAGEO `CC0603KRX7R9BB104` | 0603 `100 nF` 50 V X7R ±10% | `C14663` | **Basic** | 43,474,437 | \$0.0048 / \$0.0037 / \$0.0032 |

- **Total unique Extended parts:** 3 (three \$3 Extended feeder fees = \$9 one-time per assembly order; all 5 passive SKUs are Basic at \$0 feeder fee).
- **Per-stick component BOM at qty 10:** `\$0.2184 + \$0.0663 + 2×\$0.0350 + \$0.0129 ≈ \$0.37` in parts (`~\$4.80/stick` delivered at qty 10 under JLCPCB Economic PCBA including bare 2-layer `0.8 mm` PCB, assembly, stencil, 3 Extended feeders, and DDP shipping).
- **All SMD, top-side only:** zero through-hole parts, zero bottom placements, zero wave/hand soldering surcharge.

## Verified 3D body bounds and pin-1 orientation (from imported EasyEDA/JLCPCB OBJs)

| Part | LCSC | Imported OBJ bounds at rot 0 (`X × Y × Z`, mm) | Placed `pcbRotation` | Board orientation |
|---|---|---|---|---|
| `A_74HC132D_653` (`U1`) | `C5601` | `X ∈ [-4.300, +4.300]` (`8.600`), `Y ∈ [-3.003, +3.003]` (`6.006`), `Z ∈ [-0.099, +1.900]` (`1.999`) | `0°` | Pin 1 (`1A`) bottom-left `(x - 3.81, y - 2.619)`, pin 14 (`VCC`) top-left; clears compressor by `2.10 mm` |
| `ZX_XH2_54_4PWT` (`J1`) | `C7429673` | `X ∈ [-7.500, +7.500]` (`15.000`), `Y ∈ [-5.250, +5.250]` (`10.500`), `Z ∈ [-0.400, +5.800]` (`6.200`); open mating shroud faces `−Y`, solder tails sit at `+Y` | `180°` | Mating mouth faces `+Y` (straight up `+Z` in enclosure); pins west→east: `FREQ (4)`, `SEL (3)`, `3V3 (2)`, `GND (1)`; `SH1`/`SH2` anchor tabs at `(24.23, 24.93)` / `(10.77, 24.93)` |
| `ESD9B3_3ST5G` (`D1`, `D2`) | `C96512` | `X ∈ [-0.500, +0.500]` (`1.000`), `Y ∈ [-0.300, +0.300]` (`0.600`), `Z ∈ [-0.140, +0.280]` (`0.420`) | `0°` | Bidirectional SOD-923 (0° and 180° electrically identical) |

## Verified drop-in second sources (2026-11-28 live snapshot)

Every second source below was checked on JLCPCB's live SMT catalog and verified
against the primary footprint.

### Quad Schmitt-trigger NAND (`U1`) fallbacks

| LCSC | Manufacturer / MPN | Package | Library | Stock (2026-11-28) | Unit (10+) | Footprint compatibility |
|---|---|---|---|---|---|---|
| `C350560` | Texas Instruments `SN74HC132DR` | SOIC-14 | Extended | 5,373 | \$0.1605 | Verified via `tsci import C350560`: identical pad coordinates to `0.000001 mm` and identical 3D OBJ UUID |
| `C232781` | onsemi `MM74HC132MX` | SOIC-14 | Extended | 2,503 | \$0.2953 | Standard JEDEC MS-012 3.9 mm narrow SOIC-14, pin-compatible |

### Right-angle 4-pin SMD JST-XH (`J1`) fallback

| LCSC | Manufacturer / MPN | Library | Stock (2026-11-28) | Unit (10+) | Pad & OBJ verification vs `C7429673` |
|---|---|---|---|---|---|
| `C52037460` | XUNPU `XH2.54-4PWT` | Extended | 2,464 | \$0.0858 | Verified via `tsci import C52037460`: `14.90 × 10.50 × 6.20 mm` OBJ, same `2.5 mm` pin order & `+Y` mouth at `rot 180°` (note: anchor tabs sit `0.24 mm` wider at `±6.97 mm`; re-import if substituting) |

### 3.3 V bidirectional TVS (`D1`, `D2`) fallback

| LCSC | Manufacturer / MPN | Package | Library | Stock (2026-11-28) | Unit (10+) | Compatibility |
|---|---|---|---|---|---|---|
| `C2682285` | TECH PUBLIC `TPESD9B3.3ST5G` | SOD-923 | Extended | 18,469 | \$0.0311 | Drop-in SOD-923 3.3 V bidirectional TVS |
