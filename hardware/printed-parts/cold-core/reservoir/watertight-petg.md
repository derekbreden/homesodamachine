# Printing the reservoir in PETG

The current three-plate Mark1 project prints each upright body with its corbeled reed seats and top silicone potting well on a separate plate. The two caps share the third plate. Water-hold results below belong to the earlier articles. [Current print plan](prints/2026-11-28-foiled-seats-mark1/print-plan.json)

## Earlier print trials

The [completed left 50% article](prints/2026-10-26-mark1-left-engineering-flow105-overlap50-temp260-left08-z000/physical-result/physical-result.json)
is reported holding water so far. The
[right body and current matching lid](https://github.com/derekbreden/homesodamachine/blob/eca139d1b8d5b45c1e6e73a818144b5683fae003/hardware/printed-parts/cold-core/reservoir/prints/2026-10-26-mark1-right-engineering-flow105-overlap50-temp260-left08-z000/README.md)
were launched as **Mark1 task 1378532609** with the same saved recipe: **50%
overlap, 255/260 °C, Engineering Plate / left 0.8 mm**, A2 with Auto Refill,
zero added/effective Z trim and ironing Off. Native slicing is reviewed;
startup has no error/HMS. Physical right-article water holding and current
flush-grip lid fit remain unassessed.

The [left body and matching lid](https://github.com/derekbreden/homesodamachine/blob/eca139d1b8d5b45c1e6e73a818144b5683fae003/hardware/printed-parts/cold-core/reservoir/prints/2026-10-25-mark1-left-engineering-flow105-overlap30-temp260-left08-z000/README.md)
have recorded launch **Mark1 task 1375878568**, accepted **22:03:53 CDT October 25 /
03:03:53 UTC October 26**, on the fixed **left 0.8 mm Standard** hotend,
glued **Engineering Plate**, **0.00 mm Z compensation**, A2 and automatic refill.
The preceding [right reservoir](prints/2026-10-25-mark1-right-engineering-flow105-overlap30-temp260-left08-z000/physical-result/physical-result.json)
completed 833/833 layers and has a reported water hold. The current body uses the same float-guide location and adds the external reed seats. Its matching lid carries the flush tube grips. This plate
contains one left body and its matching lid.

The [preceding right-hotend Engineering Plate article](https://github.com/derekbreden/homesodamachine/blob/eca139d1b8d5b45c1e6e73a818144b5683fae003/hardware/printed-parts/cold-core/reservoir/prints/2026-10-25-mark1-right-engineering-flow105-overlap30-temp260-right08-z000/physical-result/physical-result.json)
has reported polymer buildup and a photographed motion-step-loss warning.
Fresh retained status is FAILED with no current error/HMS. The failure's
cause and actual stop layer are unestablished.

That print's [complete settings](https://github.com/derekbreden/homesodamachine/blob/eca139d1b8d5b45c1e6e73a818144b5683fae003/hardware/printed-parts/cold-core/reservoir/prints/2026-10-25-mark1-left-engineering-flow105-overlap30-temp260-left08-z000/settings.json)
retain **255/260 °C**, flow 1.05, five walls, 30% overlap and **70 °C** bed.
The complete recipe is retained for the opposite-side body/lid pair. **A2**
starts before matching A3/A4, with A1 empty. Send verifies Timelapse On,
bed leveling On, flow dynamics Auto
and nozzle offset calibration Auto. Runtime timelapse activation at deposition
is unobserved during layer 0 preparation.

The completed [255/260 °C left article](https://github.com/derekbreden/homesodamachine/blob/eca139d1b8d5b45c1e6e73a818144b5683fae003/hardware/printed-parts/cold-core/reservoir/prints/2026-10-24-mark1-flow105-overlap30-temp260-right08-z000/physical-result/physical-result.json)
and older 265/270 °C article are reported holding water on October 25. Both
used Textured PEI with zero added user trim. The table describes the selected
50% Engineering Plate right repeat; its physical adhesion and sealing are unassessed.
The root project and print-settings.json retain the 265/270 °C Textured PEI reference.

[reservoir.3mf](https://homesodamachine.com/print-archive/28bc36a87e2bc18a620492abcec3dfd787122283/reservoir.3mf) uses the **five-wall May Water adaptation**
through Mark1's right 0.8 mm Standard nozzle: **flow 1.05, 30% Infill/Wall overlap,
265/270 °C, no brim, zero added user Z trim and ironing Off**. Arachne uses its
10° default transition threshold. Mark1 task **1365626370** has a **reported
one-hour water hold** on its intentionally partially printed left body,
reported October 23, 2026. [Physical result](https://github.com/derekbreden/homesodamachine/blob/eca139d1b8d5b45c1e6e73a818144b5683fae003/hardware/printed-parts/cold-core/reservoir/prints/2026-10-22-mark1-flow105-overlap30-right08-z000/physical-result/physical-result.json) ·
[Launch and startup](https://github.com/derekbreden/homesodamachine/blob/eca139d1b8d5b45c1e6e73a818144b5683fae003/hardware/printed-parts/cold-core/reservoir/prints/2026-10-22-mark1-flow105-overlap30-right08-z000/README.md).
[Adaptation, wall-count comparison and installed preset facts](https://github.com/derekbreden/homesodamachine/blob/2fe626524a2af57d1b057789d2359bd71bab89c9/hardware/printed-parts/cold-core/reservoir/recipe-reviews/2026-10-22-flow105-overlap30/README.md).

The three-plate production project includes both reservoir bodies and both caps. [print-settings.json](print-settings.json) holds every saved machine,
filament and process setting; [reservoir.print.json](reservoir.print.json)
identifies the current geometry and project. The baseline water-hold acceptance source is
`may-30-clear-06` in [water-hold-acceptance.json](water-hold-acceptance.json).
Its water hold belongs to the historical May article. The 59° article [still leaks at the bottom and has a new vertical-edge defect](https://github.com/derekbreden/homesodamachine/blob/eca139d1b8d5b45c1e6e73a818144b5683fae003/hardware/printed-parts/cold-core/reservoir/prints/2026-10-22-mark1-walls-t59-right08-z000/physical-result/physical-result.json). The preceding walls-only article has [reported seam leakage](https://github.com/derekbreden/homesodamachine/blob/eca139d1b8d5b45c1e6e73a818144b5683fae003/hardware/printed-parts/cold-core/reservoir/prints/2026-10-21-mark1-walls-only-right08-z000-a4/physical-result/physical-result.json); corner-flatness and adhesion are not separately reported for that article.

## Current Engineering Plate trial

| Parameter | Value |
| --- | --- |
| Active nozzle | Mark1 left 0.8 mm, Standard flow |
| Filament | Bambu PETG Translucent Clear, GFG01 |
| Layer height, first / subsequent | 0.30 / 0.24 mm |
| Nozzle temperature, first / subsequent | 255 / 260 °C |
| Build plate | Engineering Plate, glued as reported by Derek |
| Bed, first / subsequent | 70 / 70 °C |
| Flow ratio / maximum volumetric speed | 1.05 / 21 mm³/s |
| Requested outer / inner wall speeds | 200 / 300 mm/s |
| Requested solid fill / sparse fill / top speeds | 250 / 350 / 200 mm/s |
| Requested wall width / wall loops | 0.80 mm / 5, Arachne; ordinary walls and curved corners entirely wall paths |
| Arachne wall transition angle | 10°, the Arachne default |
| Fill / top / first-layer width | 0.80 mm |
| Model fill | 100% zig-zag; top 3 layers with 0.8 mm minimum thickness; bottom 3 layers |
| Infill / Wall overlap | 50%; physical result pending |
| Floor construction | Modeled 3 mm floor, perimeter loops and solid fill |
| Top / bottom pattern | Zig-zag |
| Ironing, model and supports | Off |
| Wall order | Inner then outer |
| Seam | Random, scarf on all walls; inner walls included; conditional; gap 15% |
| Ordinary cooling | Part fan 10–20%; first three layers off; auxiliary off |
| Overhang cooling | 90% override |
| Supports | Tree auto, bed only, 30° threshold |
| Support top / bottom gap | 0.18 / 0.18 mm |
| Support interface top / bottom layers | Two / two |
| Saved printer trim | Zero added user trim; Engineering Plate emits 0.00 mm |
| Brim | None; no native brim paths |

The Engineering Plate start block clears trim and emits **`G29.1 Z0`**:
zero added user trim and **0.00 mm** plate compensation. The preceding Textured
PEI right print used zero added user trim with stock **`G29.1 Z-0.02`**
compensation. The earlier [first-layer failure record](https://github.com/derekbreden/homesodamachine/blob/eca139d1b8d5b45c1e6e73a818144b5683fae003/hardware/printed-parts/cold-core/reservoir/prints/2026-10-20-mark1-right08/physical-result/physical-result.json)
and [retry](https://github.com/derekbreden/homesodamachine/blob/eca139d1b8d5b45c1e6e73a818144b5683fae003/hardware/printed-parts/cold-core/reservoir/prints/2026-10-21-mark1-right08-z000/README.md) bind the correction to
this material and article. PET-GF profiles retain their own trim settings.

The project uses the May Water controls, with ironing disabled according to the
[flat-square finish selection](https://github.com/derekbreden/homesodamachine/blob/eca139d1b8d5b45c1e6e73a818144b5683fae003/hardware/printed-parts/cold-core/reservoir/ironing-study/prints/2026-10-06-mark2-squares-v1/physical-result.json).
Its process and filament display names identify the current reservoir recipe.
The trial plates explicitly assign the left nozzle in Manual mode; the root reference project retains its right-nozzle assignment. Use the matching
spool with the least filament remaining first and automatic refill to the other
matching stock; [printer guidance](../../../../tools/bambu-printers.md#mark1-clear-petg-spool-order)
records the consumption policy. Refresh actual slots before a future Send.
Bodies print mouth up with the floor underside on the bed; caps print exterior
face down with their gasket rims up. The matching cap belongs with its named
left or right body.

## Layer heights and wall generator

The recipe uses **0.24 mm** ordinary layers and a **0.30 mm** first layer.
Installed H2C 0.8 mm presets offer **0.24 mm Balanced Quality**, **0.32 mm Balanced
Quality/Strength** and **0.40 mm Standard**. Their first-layer height is 0.40 mm.
The machine profile allows custom layer heights from **0.16 to 0.56 mm**.
[Installed preset inheritance and hashes](https://github.com/derekbreden/homesodamachine/blob/2fe626524a2af57d1b057789d2359bd71bab89c9/hardware/printed-parts/cold-core/reservoir/recipe-reviews/2026-10-22-flow105-overlap30/installed-presets.json).

Those stock process presets inherit **Classic**. The recovered May project
selects **Arachne**, which varies bead widths and counts to fit the geometry.
Its **10°** wall-transition threshold is the [source-defined Arachne default](https://github.com/bambulab/BambuStudio/blob/v02.08.02.61/src/libslic3r/PrintConfig.cpp#L6395).

## The part and its seal

The reservoir is a vented cup with 3 mm walls/floor and 6 mm internal corner
fillets. Six M3 fasteners clamp a separate cap through a TPU gasket. The independent 4 mm air
tube equalizes headspace pressure. Cold service is 8–15 °C.

Nothing pierces the cup below its rim: both lines enter through the cap, and the
draw line goes on down to the floor as its own dip tube. The printed floor and
walls are the whole fluid barrier. [Floor and dip tube](floor-and-dip-tube.md)
describes them.

Five requested wall loops are the lowest tested count with only wall features
through both bodies' ordinary straight walls and thick curved corners. Counts
two through four retain fill there. Broad floor/cap faces and locally thicker
bosses retain solid fill. The [native comparison](https://github.com/derekbreden/homesodamachine/blob/2fe626524a2af57d1b057789d2359bd71bab89c9/hardware/printed-parts/cold-core/reservoir/recipe-reviews/2026-10-22-flow105-overlap30/wall-count-review.json)
examines the complete ordinary wall band, not just a nominal wall-width estimate.
Native coverage does not establish deposited fusion or water holding. Ironing
is disabled on every model and support surface.

Dry the actual stock using the [shop drying table](../../../ledger/tools.md)
and keep it dry during printing. A dry-box humidity reading describes the
surrounding air rather than residual moisture in the filament.

## Evidence and print records

October five-wall / solid-floor articles reported **holding water** include
the completed **255/260 °C** left reservoir on Textured PEI, the completed
**255/260 °C** right reservoir on glued Engineering Plate, and the intentionally
shortened **265/270 °C** reservoir. The older article's initial report was a
one-hour hold. Total ongoing durations, water head and cap/gasket assembly
sealing are unspecified. The completed left 50% article is also reported
holding water so far. The selected right 50% repeat uses the same saved recipe
and has no physical sealing result.
The October 26 report records leakage after two hours on the most recent article
without an explicit task ID.
[Right Engineering Plate result](prints/2026-10-25-mark1-right-engineering-flow105-overlap30-temp260-left08-z000/physical-result/physical-result.json) ·
[Left Textured PEI result](https://github.com/derekbreden/homesodamachine/blob/eca139d1b8d5b45c1e6e73a818144b5683fae003/hardware/printed-parts/cold-core/reservoir/prints/2026-10-24-mark1-flow105-overlap30-temp260-right08-z000/physical-result/physical-result.json) ·
[Older physical result](https://github.com/derekbreden/homesodamachine/blob/eca139d1b8d5b45c1e6e73a818144b5683fae003/hardware/printed-parts/cold-core/reservoir/prints/2026-10-22-mark1-flow105-overlap30-right08-z000/physical-result/physical-result.json).

The preceding walls-only article has reported seam leakage. Its underside photograph shows
droplets along a branching floor junction resembling the native perimeter
convergence regions. [Physical result](https://github.com/derekbreden/homesodamachine/blob/eca139d1b8d5b45c1e6e73a818144b5683fae003/hardware/printed-parts/cold-core/reservoir/prints/2026-10-21-mark1-walls-only-right08-z000-a4/physical-result/physical-result.json).

The printed 59° transition trial adds center-wall paths at those junctions. The
[native comparison](https://github.com/derekbreden/homesodamachine/blob/eca139d1b8d5b45c1e6e73a818144b5683fae003/hardware/printed-parts/cold-core/reservoir/prints/2026-10-21-mark1-walls-only-right08-z000-a4/physical-result/seam-comparison.json)
shows about 72% less nominal layer-12 pocket area, with residual modeled pockets.
The printed article still leaks at the same reported location. The calculation supplies no demonstrated sealing benefit. A [wall-path reading](https://github.com/derekbreden/homesodamachine/blob/eca139d1b8d5b45c1e6e73a818144b5683fae003/hardware/printed-parts/cold-core/reservoir/prints/2026-10-22-mark1-walls-t59-right08-z000/physical-result/wall-junction-review.json) identifies additional short extrusion segments near the curved-wall ends; their causal relation to the edge defect is unverified.

The preceding May-adapted left article has [reported floor-fill/perimeter leakage](https://github.com/derekbreden/homesodamachine/blob/eca139d1b8d5b45c1e6e73a818144b5683fae003/hardware/printed-parts/cold-core/reservoir/prints/2026-10-21-mark1-may-water-right08-z000/physical-result/physical-result.json). The earlier zero-user-trim left article leaks at many places, as reported by
Derek. Its corner photographs show a distorted band near the floor-to-wall
transition. Neither the finished shape nor the limited live camera views
establishes an onset layer. The stopped job's
[terminal record](https://github.com/derekbreden/homesodamachine/blob/eca139d1b8d5b45c1e6e73a818144b5683fae003/hardware/printed-parts/cold-core/reservoir/prints/2026-10-21-mark1-right08-z000/terminal-observation.json)
records the visibility limit and paused task-bound monitor.

The September 0.24 mm article held water, as reported by Derek. Its recovered
Mark2 slice estimated 20 h 7 min and 414.76 g; those estimates belong to that
historical geometry. The [current native slice review](slice-review.json)
estimates **5 h 42 min and 444 g** per body/cap plate, with **zero ironing**,
833 layers and an empty plate-warning field. The model/support/brim full bead
envelope stays at least **70.5 mm from the nearest right-nozzle usable bed edge**, including
arc extrema and bead width. The matching body and cap envelopes are 10.04 mm
apart.
The historical May and September results and complete source identifiers are
in the [print log](print-log.md), [September inspection](https://github.com/derekbreden/homesodamachine/blob/2fe626524a2af57d1b057789d2359bd71bab89c9/hardware/printed-parts/cold-core/reservoir/history/seal-trial.md)
and [acceptance record](water-hold-acceptance.json).

The reported water hold establishes the result for its printed article and
recipe. It supplies no measured pressure rating, specified cold hold duration
or aging result for the current geometry. Report observed seepage with its
location and hold conditions beside the part. Bare-print wetted acceptance is
addressed by [wetted-surface-test.md](wetted-surface-test.md).

## Research basis

- [Prusa: open water-holding models](https://blog.prusa3d.com/watertight-3d-printing-pt1-vases-cups-and-other-open-models_48949/).
- [Gordeev et al.: extrusion amount, wall structure and connected pores](https://journals.plos.org/plosone/article?id=10.1371/journal.pone.0198370).
- [Separate float pressure investigation](../magnetic-float/pressure-printing-research.md).
