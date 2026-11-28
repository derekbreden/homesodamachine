# ASA Aero float installation

The carbonator and both flavor reservoirs use the same one-piece ASA Aero
float: **36 × 28 mm**, **4.8 mm** open guide bore,
and an RC62 center **14 mm** above its bottom. Each
**3.175 mm** rod stands **20 mm** from the inside
wall. Use the carbonator guide-axis distance to locate the drilled registers. The reservoir registers are printed. The reed-distance limit is
**18 mm from the nearest float edge to the reed center**,
including upright guide play. Liquid switching heights need calibration.

## Rod and drilling datums

| Location | Datum and dimension |
| --- | --- |
| Carbonator, both end caps | Register center **(−41.849 mm, 0)** in the inside-face drawing frame, beyond the negative port on the two-port line |
| Same carbonator position, inches | **(−1.6476 in, 0)**; radius equals half the 4.870 in tube ID minus 20 mm |
| Carbonator installed axis | Rod **(0, −41.849) mm** and reeds **(0, −64.75) mm** in the shell frame; both reservoirs sense at +Y |
| Carbonator register drill | 9/64 in (3.5719 mm), blind **0.100 in (2.54 mm) to drill tip**, on the inside face; 0.150 in (3.81 mm) of plate remains |
| Reservoir body and matching cap | Rod axis **(x = ±106.25 mm, y = +32.5 mm)** in the assembled cold-core frame; sign selects the mirrored reservoir |
| Reservoir local datum | Rod axis is 20 mm inward from its wet far wall, x = ±126.25 mm; body and cap registers share this axis |
| Carbonator rod cut | **5.110 ±0.005 in (129.79 ±0.13 mm)** finished length, per FR-CARB-01; cap inside-face spacing 5.000 ±0.010 in per CV-WLD-01 |
| Reservoir rod cut | **203.750 mm**, with **0.15 mm** axial clearance |

The reservoir rods share [FR-RES-01](/hardware/cut-parts/carbonation/reservoir-float-rod/reservoir-float-rod-drawing.pdf):
finished length **203.75 mm +0.00/−0.10 mm**, with controlled diameter, straightness
and end finish. The table gives nominal seat geometry. Verify **0.05–0.50 mm**
actual axial endplay with the cap and gasket fully seated, and free float travel;
correct out-of-limit seats while retaining the specified rod length.

Use the [end-cap drawing](/hardware/cut-parts/carbonation/endcaps-circular/endcap-circular-2hole-drawing.pdf)
and [pressure-vessel procedure](/hardware/assembly/pressure-vessel.md) for
fabrication. The laser-cut file contains the disc and two port holes; the rod
register is the separate blind drilling operation. The inside-wall datum uses
the tube bore, not the end-cap disc edge. On the 4.860 in disc the register is
19.873 mm inward from that edge. Clock both registers onto the same rod axis.

The reservoirs' lower and upper bosses are already modeled at their matching
positions in [`reservoir.rs`](/hardware/printed-parts/cold-core/reservoir/reservoir.rs). Print the current
body/cap pair; a native project must bind the current STEP and archive hashes before
submission. A saved project alone does not establish that its guide has moved.

## Running room and magnetic path

The 4.8 mm bore gives 0.8125 mm of radial play on the 3.175 mm rod. The nominal float-to-wall clearance is 2 mm, with an upright range of 1.1875–2.8125 mm. Foam expansion,
rod alignment, tilt and finished sliding are physical checks.

| Vessel | Greatest float-edge to reed-center distance | Greatest RC62-edge to reed-center distance |
| --- | --- | --- |
| Carbonator, reed against the bare tube | 5.714 mm | 14.189 mm |
| Reservoir, reed in its foiled wall seat | 11.063 mm | 19.538 mm |

Both distance columns include the float's maximum upright retreat through the
bore. The RC62 edge is 8.475 mm inside the float perimeter. The 20 mm
guide-axis-to-inside-wall datum is neither of these reed distances.

The [printed-float bench report](physical-observations.json) gives a usable
float-edge-to-reed-center limit of 20 mm,
intermittent response at 21–24 mm and consistently absent response at 25 mm.
The provisional 18 mm design maximum keeps below that reported limit. Both
installed layouts meet it; the rod/drill coordinates above retain running room.
The reported reed identity and wall/fixture conditions are unspecified, so the
report does not establish installed directional switching or all-reed acceptance.
Use vertical reeds parallel to the guide and the actual MDSR-7-10-15 stock.
The CAD capture envelope remains 14 × 2.5 mm for glass, tape and leads; the
manufacturer gives 12.7 mm glass length.

## Vertical datums

All carbonator Z values below are measured upward from the **bottom tube rim**.
Reservoir Z values are in the **assembled cold-core frame**, as in the reservoir
CAD; use the assembly datum rather than the local underside of a loose printed cap.

| Quantity | Current design datum |
| --- | --- |
| Carbonator target liquid levels, pump-on / pump-off | **67.098 / 95.250 mm** |
| Carbonator provisional reed centers, CLO / CHI | **58.332 / 86.484 mm** |
| Carbonator magnet-center mechanical travel | **28.200–121.700 mm** |
| Reservoir magnet-center mechanical travel | **25.250–188.150 mm** |
| Reservoir four provisional reed centers | **25.700, 79.700, 133.700, 187.700 mm** (appliance Z45.700, 99.700, 153.700, 207.700) |
| Reservoir provisional reed pitch | **54 mm** |

A 4 mm-long stainless annular stop is tacked around the top plate's rod
register before closure. The stop holds the float below the water-inlet tip.
At the nominal modeled tip projection, the stopped float has 1.746 mm of axial
air to the jet cap over all upright guide play. Verify at least 1 mm with
the actual inlet elbow and jet fitted before closure; attachment, tilt and
finished sliding require physical qualification. The rod's finished cut length
and register depth retain their specified datums.

The carbonator target water-level difference displaces one 338.1 mL water
serving. Its provisional reed centers assume 0.65 g/cm³ foam, a dry pocket,
0.9997 g/cm³ water, and closure at the magnet midplane. That model puts the
magnet below the surface. The actual float
mass, syrup density and reed's directional activation lobes change the offset.
The reservoir centers distribute four reeds over accessible travel; they are
not measured quarter-volume marks or calibrated full/empty thresholds.

Reed closures are pulses as the float passes the sensors. The reservoir
firmware retains the last crossing and flow direction between reeds; it does
not count simultaneously closed reeds as liquid volume. Carbonator low and
high windows may overlap. A valid high signal stops/inhibits refill, including
when low also remains closed; a latched refill timeout still needs a clear.

## Reed calibration

Prove the directional crossings on the bench before covering the glass or pouring the core. The reservoir seat heights are set by the print. If a crossing misses its target, correct the seat height in CAD and reprint before potting. The rod/drill XY
datums above do not depend on this measurement. A short finished-float test
answers the missing question; another long-range magnet bench survey does not.

Use the finished, cooled float, its 1/8 in rod, the existing reeds, a ruler or
calipers, a multimeter in continuity mode, tape/clips, a kitchen measuring cup and plain water. Use the
actual flavoring for the reservoir check. Use the actual vessel wall and reed
mounting position when measuring switch crossings. No new tool is required.

1. Hold the rod vertical and move the float through its usable travel. Include
   motion toward and away from the wall within its bore clearance. It must slide
   freely without wall rubbing, hanging on a boss or catching near a stop.
2. Float it on water and record the liquid surface height and float-bottom
   height from the same datum. Magnet center = bottom + 14 mm. Record center
   minus surface, with its sign. Repeat in the actual flavoring; bubbles must
   clear before reading. Dry mass is useful to check the buoyancy calculation,
   but the direct waterline measurement is sufficient to position the reeds.
3. Tape a vertical reed at its installed radial position. Use the finished
   float's magnet. Sweep the float slowly upward and downward past it, recording
   **every** closure and release height relative to the glass center. Include
   any separate activation lobes. Repeat three times at nominal position and
   with the float at its greatest permitted retreat from the reed. Test the
   intended low/full reeds, not just a spare whose sensitivity may differ.
4. For each control threshold, use the closure encountered in the operating
   direction: rising for pump-off/full, falling for pump-on/empty. If `a` is
   measured magnet-center minus surface, and `d` is magnet-center minus
   reed-center at that directional closure, then **reed center = target liquid
   height + a − d**. Record the release boundary too. Keep the two carbonator
   liquid targets in the table; the glass centers move to achieve them.
5. Confirm the resulting crossings with liquid in the intended vessel. Rising
   must reach the full/pump-off crossing before the mechanical top stop, and
   falling must reach the low/empty crossing before the bottom stop. The
   reservoir's usable full and empty liquid volumes are defined by those
   accessible crossings; locate the two intermediate reeds at measured volume
   fractions. Test all four reservoir switches in their printed seats before and after applying foil, then repeat after the foam cures. [Reed heights and exits](../../reservoir/level-sensing.md)

**Acceptance for height placement:** all three cycles give the intended low/high
order and usable directional crossings at nominal and maximum retreat. The
spread of repeated carbonator liquid crossing heights is at most 2 mm:
12.01 mL/mm makes that 24.02 mL, below 10% of its 338.1 mL refill serving.
For reservoir crossings, use the same 2 mm placement repeatability criterion
and record the corresponding liquid volumes. The gauge's quarter steps are
calibrated from those volumes, not assumed from evenly spaced height marks.
No missed closure or unintended additional pump-trigger crossing is acceptable
in the working range. Overlap is allowed when the high input safely inhibits
refill. Record results in [`reed-calibration.json`](reed-calibration.json).

This establishes guided motion and operating signal placement. Pressure life,
liquid uptake and flavor compatibility are recorded separately with the article.
The 36 mm float cannot pass the carbonator's NPT ports: it is captured before
final end-cap closure. Welding exposure of the ASA body and RC62, and their
post-closure function, have no acceptance record.

## Source

Dimensions and geometry checks, run on request: [`integration.py`](https://github.com/derekbreden/homesodamachine/blob/239a5b9d66dbaa215ea6ebe78ce86b5c255bf417/hardware/printed-parts/cold-core/magnetic-float/all-aero/integration.py),
[`integration-check.json`](integration-check.json), and shared
[`numbers.rs`](/hardware/printed-parts/cold-core/magnetic-float/numbers.rs).
[Littelfuse activation guidance](https://www.littelfuse.com/assetdocs/reed-switch-and-reed-sensor-activation-application-note?assetguid=fa9045a4-e577-4f55-9e9b-4232faacffd9)
distinguishes closure, hold and release regions and the effects of magnet/reed
orientation. The [selection guide](https://www.littelfuse.com/assetdocs/reed-switch-selection-guide?assetguid=91cf50d6-a742-4b6d-9795-b99177e45b72)
gives the MDSR-7 glass length. These sources do not supply this installation's
measured switching heights.

