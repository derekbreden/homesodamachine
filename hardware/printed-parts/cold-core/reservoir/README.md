# Flavor reservoirs

Current bodies and matching caps carry the ASA Aero float guide at
**(x = ±106.25, y = +32.5) mm** in the assembled cold-core frame,
**20 mm inward from the wet far wall**. Use a 36 × 28 mm ASA Aero float with
a midplane RC62 on the 3.175 mm rod.

Five lipped stands support each flat 3 mm reservoir floor. Integral support-free PETG C-rails on the dry outer wall receive a drop-in JLCPCB-assembled `HSM-0588` reed-stick PCBA (`20.0 × 187.0 × 0.8 mm`, stopping `1.95 mm` below the cup rim) with its 5-pin JST-XH harness plugged into `J1`. The fixed 0.8 mm left nozzle prints both bodies mouth up with supports off. [Current slice review](slice-review.json) · [Reed stick PCBA](/hardware/pcb/reed-stick/README.md)

[Float installation and reed calibration](../magnetic-float/all-aero/installation.md) ·
[Level sensing](level-sensing.md) · [Floor and dip tube](floor-and-dip-tube.md) ·
[Vent](vent.md)

## Tube grips and air paths

The 4 mm lid plate carries matched 45° countersinks for flush TPU spools:
two 1/4-inch tube grips and one 4 mm air-tube grip per reservoir. Each air
tube passes through its own integral foam-cap passage and opens 6 mm above
the insulation. [Open air tubes and grommets](vent.md) ·
[Tube insertion and grip](floor-and-dip-tube.md).

Print four [liquid-tube grips](reservoir-tube-grip.step) and two
[air-tube grips](reservoir-air-grip.step) in TPU 90A per machine. The
[approved review](https://github.com/derekbreden/homesodamachine/blob/2fe626524a2af57d1b057789d2359bd71bab89c9/hardware/printed-parts/cold-core/reservoir/tube-vent-proposal/README.md) defines their geometry;
printed grip awaits a bench fit. The [October integration check](tube-grip-integration.json) covers the original flush seats and air paths. The [current three-plate slice](slice-review.json) includes both corbeled bodies and the matching caps.

## Previously printed lid pair

The [left/right open-port lids](prints/2026-10-26-mark1-lids-flush-grips-no-supports/README.md)
are accepted as **Mark1 task 1379263645**, starting **23:52:01 CDT October 26**
on A3 through the left 0.8 mm nozzle. Each lid has two liquid-tube grommet
seats and one smaller air-tube grommet seat, open through the plate. The
4 mm air tube opens directly into the headspace. Supports are Off for this
lid-only plate. Native estimate: **1 h 38 min 9 s, 118.64 g, 46 layers**.
The emitted toolpaths leave all six tube-port cores clear.

## 50% overlap prints

The [completed left reservoir, task 1377101665](prints/2026-10-26-mark1-left-engineering-flow105-overlap50-temp260-left08-z000/physical-result/physical-result.json)
turned out well and is **holding water so far**, as reported by Derek.
Completion is FINISH 833/833 with no error/HMS. Duration, water head and
cap/gasket assembly sealing are unspecified.

The [right reservoir and its matching lid at launch](https://github.com/derekbreden/homesodamachine/blob/eca139d1b8d5b45c1e6e73a818144b5683fae003/hardware/printed-parts/cold-core/reservoir/prints/2026-10-26-mark1-right-engineering-flow105-overlap50-temp260-left08-z000/README.md)
completed as **Mark1 task 1378532609**, with **50% overlap** and every other
saved setting retained from the left article. Use **255/260 °C**, glued
**Engineering Plate**, fixed **left 0.8 mm Standard**, A2 with Auto Refill,
zero added/effective Z trim and ironing Off. Native estimate: **5 h 41 min,
443.37 g, 833 layers**. Completion is FINISH 833/833 with no error/HMS. The
[printed-lid report](https://github.com/derekbreden/homesodamachine/blob/eca139d1b8d5b45c1e6e73a818144b5683fae003/hardware/printed-parts/cold-core/reservoir/prints/2026-10-26-mark1-right-engineering-flow105-overlap50-temp260-left08-z000/physical-result/lid-port-supports.json)
records support through the air opening beneath its baffle. Right-article
water holding and TPU fit remain unassessed.

The [two-hour leak report](water-hold-evidence/2026-10-26-two-hour-leak/physical-result.json)
retains its unconfirmed task identity and reported floor-fill/wall location.
The 50% left trial retains its saved earlier-port lid. The right print includes
its matching flush-grip lid with a baffle beneath the air port. Earlier observations
retain their identified article and recipe scope.

## Recorded Engineering Plate left reservoir and lid

The [left body and matching lid](https://github.com/derekbreden/homesodamachine/blob/eca139d1b8d5b45c1e6e73a818144b5683fae003/hardware/printed-parts/cold-core/reservoir/prints/2026-10-25-mark1-left-engineering-flow105-overlap30-temp260-left08-z000/README.md)
have recorded launch **Mark1 task 1375878568**, accepted **22:03:53 CDT October 25 /
03:03:53 UTC October 26**, through the fixed **left 0.8 mm Standard** nozzle.
The glued **Engineering Plate** recipe retains flow 1.05, five Arachne walls,
30% overlap, 255/260 °C nozzle, 70 °C bed and **0.00 mm Z compensation**.
**A2** is the recorded starting spool with automatic refill; A1 is recorded empty.
The retained startup observation is RUNNING, layer 0/833, print error 0 and no HMS.
The October 26 leak report identifies the most recent reservoir without an
explicit task ID.

The preceding [right reservoir, task 1374963298](prints/2026-10-25-mark1-right-engineering-flow105-overlap30-temp260-left08-z000/physical-result/physical-result.json)
completed 833/833 layers and **turned out well and is holding water**, as
reported by Derek. Duration and water head are unspecified. Its body and float-guide datums
match current CAD. The recorded plate includes its matching left lid; current
lids carry the flush tube grips described above.

The preceding Engineering Plate **task 1374272357** has [reported right-hotend
polymer buildup and a motion-step-loss warning](https://github.com/derekbreden/homesodamachine/blob/eca139d1b8d5b45c1e6e73a818144b5683fae003/hardware/printed-parts/cold-core/reservoir/prints/2026-10-25-mark1-right-engineering-flow105-overlap30-temp260-right08-z000/physical-result/physical-result.json).
It is FAILED with no current error/HMS. Four photographs do not establish a
fault-onset layer or a general right-hotend defect. The left-hotend retry is
selected by Derek.

The preceding **task 1372664582** has [reported persistent lifting](https://github.com/derekbreden/homesodamachine/blob/eca139d1b8d5b45c1e6e73a818144b5683fae003/hardware/printed-parts/cold-core/reservoir/prints/2026-10-25-mark1-right-flow105-overlap30-temp260-right08-z000/physical-result/physical-result.json)
on Textured PEI, documented in two photographs. It reports FAILED with no
print error/HMS. Its submitted G-code has zero added user trim and the stock
**−0.02 mm Textured PEI compensation**. The Engineering Plate trial emits zero.

The completed [left article, task 1371867808](https://github.com/derekbreden/homesodamachine/blob/eca139d1b8d5b45c1e6e73a818144b5683fae003/hardware/printed-parts/cold-core/reservoir/prints/2026-10-24-mark1-flow105-overlap30-temp260-right08-z000/physical-result/physical-result.json)
is **holding water**, as reported by Derek on October 25. He reports it turned
out well so far and requests the other side with the same settings. The older
265/270 °C article is also still holding water. Total hold durations and water
heads are unspecified. [Acceptance records](water-hold-acceptance.json).

The recorded 30% repeat recipe uses **1.05 flow, five requested Arachne wall loops,
30% Infill/Wall overlap and 255/260 °C** first/subsequent nozzle temperatures.
The [Engineering Plate repeat settings](https://github.com/derekbreden/homesodamachine/blob/eca139d1b8d5b45c1e6e73a818144b5683fae003/hardware/printed-parts/cold-core/reservoir/prints/2026-10-25-mark1-left-engineering-flow105-overlap30-temp260-left08-z000/settings.json)
and [native source](https://github.com/derekbreden/homesodamachine/blob/eca139d1b8d5b45c1e6e73a818144b5683fae003/hardware/printed-parts/cold-core/reservoir/prints/2026-10-25-mark1-left-engineering-flow105-overlap30-temp260-left08-z000/packaging.json)
identify this 30% print through Mark1's left **0.8 mm Standard** nozzle. The completed
left water-hold article used Textured PEI.

The [current Mark1 project](https://homesodamachine.com/print-archive/20a8edb381d841285dbd8187d27ebf94ba383a00/reservoir.3mf) contains the left body, right body and cap pair on three plates, all using the 50% infill/wall overlap Engineering Plate recipe. The [sliced archive](https://homesodamachine.com/print-archive/4eaa006b2b4ca8fe7236162a9c986eb7fed0d6eb/reservoir.gcode.3mf) uses those unified settings. The earlier 265/270 °C reference article, task **1365626370**, had a reported one-hour hold on October 23 and still held water on October 25.
[Physical result](https://github.com/derekbreden/homesodamachine/blob/eca139d1b8d5b45c1e6e73a818144b5683fae003/hardware/printed-parts/cold-core/reservoir/prints/2026-10-22-mark1-flow105-overlap30-right08-z000/physical-result/physical-result.json) ·
[Wall-count comparison and installed presets](https://github.com/derekbreden/homesodamachine/blob/2fe626524a2af57d1b057789d2359bd71bab89c9/hardware/printed-parts/cold-core/reservoir/recipe-reviews/2026-10-22-flow105-overlap30/README.md).
The [255/260 °C comparison](https://github.com/derekbreden/homesodamachine/blob/eca139d1b8d5b45c1e6e73a818144b5683fae003/hardware/printed-parts/cold-core/reservoir/prints/2026-10-24-mark1-flow105-overlap30-temp260-right08-z000/native-review.json)
changes only temperature-related executable commands from that reference.

The ordinary body walls and their thick curved corners contain only native
wall paths. Five is the lowest tested requested count that achieves this on
both bodies; counts two through four retain fill in the corner sections.
Broad floor and cap faces use **100% solid zig-zag fill**, with May's three
bottom and three top layers (0.8 mm minimum top thickness). Arachne uses its
**10° default transition threshold**. The installed Bambu H2C 0.8 presets
select **Classic**; Arachne is a recovered May recipe selection.

Retain **0.30/0.24 mm** first/subsequent layers, **0.80 mm** nominal lines,
**70 °C** bed and a **21 mm³/s** ceiling. May's requested wall speeds are
**200/300 mm/s** outer/inner, with **250/200 mm/s** solid/top speeds; actual
motion is flow/acceleration limited. Ordinary cooling is **10–20%**, first
three layers off, with 90% local overhang cooling and auxiliary off. Random
conditional scarf seams retain the May 15% gap. The corbeled bodies and the caps print with supports off.

**No brim, zero added user Z trim and ironing Off** are explicit selections.
The Engineering Plate trial emits **`G29.1 Z0`**; the Textured PEI reference
emits stock **`G29.1 Z-0.02`** compensation.
[Complete settings](print-settings.json) · [Printing guide](watertight-petg.md) ·
[Project verification](reservoir.print.json) · [Native slice review](slice-review.json).
The left and right body estimates are **4 h 59 min / 387 g** and **4 h 58 min / 386 g** (833 layers, 0 supports). The cap pair takes **1 h 38 min / 119 g**. The smallest full-bead bed margin is 89.75 mm for either body and 80.52 mm for the caps.

The 59° walls-only article, task **1364550539**, has [reported bottom leakage
and a vertical-edge strand defect](https://github.com/derekbreden/homesodamachine/blob/eca139d1b8d5b45c1e6e73a818144b5683fae003/hardware/printed-parts/cold-core/reservoir/prints/2026-10-22-mark1-walls-t59-right08-z000/physical-result/physical-result.json).
Its exact 59° walls-only settings and launch belong to that print record.
The preceding walls-only article has [reported seam leakage](https://github.com/derekbreden/homesodamachine/blob/eca139d1b8d5b45c1e6e73a818144b5683fae003/hardware/printed-parts/cold-core/reservoir/prints/2026-10-21-mark1-walls-only-right08-z000-a4/physical-result/physical-result.json).
The preceding May-adapted article has [reported leakage between floor fill and walls](https://github.com/derekbreden/homesodamachine/blob/eca139d1b8d5b45c1e6e73a818144b5683fae003/hardware/printed-parts/cold-core/reservoir/prints/2026-10-21-mark1-may-water-right08-z000/physical-result/physical-result.json).
The earlier zero-trim article has [reported corner curl and leaks at many places](https://github.com/derekbreden/homesodamachine/blob/eca139d1b8d5b45c1e6e73a818144b5683fae003/hardware/printed-parts/cold-core/reservoir/prints/2026-10-21-mark1-right08-z000/physical-result/physical-result.json).
The [historical review](https://github.com/derekbreden/homesodamachine/blob/2fe626524a2af57d1b057789d2359bd71bab89c9/hardware/printed-parts/cold-core/reservoir/corner-lifting/historical-recipe-review.json) identifies
the successful May source and limits of the recovered sphere record.
Historical May and September water holds remain scoped to their tested articles
in [water-hold-acceptance.json](water-hold-acceptance.json).

## Current print geometry

| Pair | Body | Cap |
| --- | --- | --- |
| Left | [STEP](reservoir-left.step) | [STEP](reservoir-cap-left.step) |
| Right | [STEP](reservoir-right.step) | [STEP](reservoir-cap-right.step) |

[`numbers.rs`](numbers.rs) holds the reservoir's dimensions and its tube ports,
taking the float's from the [Aero float's numbers](../magnetic-float/all-aero/numbers.rs)
and the casing's from the [cold core's interface](../interface/lib.rs).
[`reservoir.rs`](reservoir.rs), the build step, writes the two bodies, both caps,
gasket and liquid/air grips as STEP files, f64 models, print meshes and payloads.
[`prepare_print.rs`](prepare_print.rs), the `reservoir-print-project` program, gives each
current body its own plate and puts the open-port caps on a shared plate. It takes the
Engineering Plate profiles from [`print-settings.json`](print-settings.json), including the
documented water-hold recipe for each body and support-free caps. The
[integration record](../magnetic-float/all-aero/integration-check.json) binds the print meshes
to the current STEP and full-precision models.

```sh
tools/run -- cargo build --release --locked -j 2 --manifest-path tools/hsm/Cargo.toml -p hsm-print-prep --bin reservoir-print-project
tools/hsm/target/release/reservoir-print-project
```

[`review_slice.rs`](review_slice.rs), the `reservoir-slice-review` program, slices the project and
audits its supports when its folder holds no slice of it. It records each plate's process,
left-nozzle assignment, Engineering Plate trim, full bead inset, bed-rooted body supports
and support-free caps in
[`slice-review.json`](slice-review.json):

```sh
tools/run -- cargo build --release --locked -j 2 --manifest-path tools/hsm/Cargo.toml -p hsm-print-prep --bin reservoir-slice-review
tools/run -- tools/hsm/target/release/reservoir-slice-review
```

Past settings, reported outcomes and source commits are in the
[print log](print-log.md) and [September inspection record](https://github.com/derekbreden/homesodamachine/blob/2fe626524a2af57d1b057789d2359bd71bab89c9/hardware/printed-parts/cold-core/reservoir/history/seal-trial.md).
Historical 3MFs are retained in Git.

Reservoir leak results belong to the articles and process tested. Reported October
water holds include the completed 255/260 °C left article on Textured PEI,
the completed 255/260 °C right article on glued Engineering Plate and the
shortened 265/270 °C article. Total ongoing durations and water heads are unspecified.
CAD clearance does not establish a print's sealing or finished float sliding.
