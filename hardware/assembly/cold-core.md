# Cold Core Assembly

Build the insulated core on the bench, then populate its equipment lid. The
closed core is **HSM-0557**. The pump, controller, V-B and junctions complete
**HSM-0003**, which goes into **HSM-0552 refrigeration assembly**. Leave the
free tubing and conductors available for the enclosure connections.

Start with a hydro-tested and passivated carbonator with its qualified
water-inlet jet. Join the finished core to the donor in refrigeration
integration. [Pressure vessel](pressure-vessel.md) · [Water-inlet jet](water-inlet-jet.md) · [Refrigeration integration](refrigerant-loop.md) · [Internal layout in 3D](https://homesodamachine.com/parts#step:cold-core-layout%2Fcold-core-assembly.step)

## Inputs per appliance

Check the per-unit parts list for quantities, stock and fasteners and the
purchase ledger for availability. [BOM](../ledger/bom.md) · [Purchase ledger](../ledger/purchases.md)

| Bench operation | Parts and references |
|---|---|
| Instrument and wind the carbonator | GOORY ACR copper, 3M 425 foil tape, coil mandrel, reed bridge and setting gauge, GE Advanced Silicone 2 for the bridge potting well, carbonator and coil probes, reed switches, and the solid green earth lead with its vessel-side ring. [Coil drawing](../cold-core-layout/evaporator-coil-drawing.pdf) · [Reed bridge](../printed-parts/cold-core/reed-bridge/README.md) · [Earth bond](pressure-vessel.md#upper-rim-earth-bond) |
| Prepare the casing | PET-GF shell, equipment lid, two removable pour rails and B-fill holder. Use the specified M5 closure screws and inserts and the M3 PCB inserts and screws. [Shell](../printed-parts/cold-core/foam-shell/README.md) · [Equipment lid and fasteners](../printed-parts/cold-core/foam-cap/README.md) |
| Assemble the reservoirs | PETG bodies and caps, TPU perimeter gaskets and liquid/air grips, ASA Aero floats with RC62 magnets, rods, M3 fasteners, two drop-in `HSM-0588` reed-stick PCBAs, and the two reservoir reed harnesses. [Reservoirs](../printed-parts/cold-core/reservoir/README.md) · [Reed stick PCBA](../pcb/reed-stick/README.md) · [Cable assemblies](cable-assemblies.md) |
| Check for leaks before foam | Clean water, white paper towels, a tray and the shop scale for the two overnight holds. Use the hand-bulb kit, external bubble fluid and stock fittings listed in [the carbonator check](#leak-check-the-plumbed-carbonator). |
| Pour and close the core | The specified FSD closed-cell PU kit, mixing supplies, GE Advanced Silicone 2 for the mated reservoir reed-stick `J1` headers, Reservoir B's front-wall potting boss and the lid cable exits, removable masking tape, 3M 425 foil tape for copper/port collars, 3M 3340 UL 181A-P 2.5" foil tape for the exterior vapor-barrier wrap and lid-underside liner, and a B-fill tube offcut. The relief assembly uses the specified exterior shroud seal. [Foam-fill trials](../print-tests/foam-fill/README.md) · [Shroud seal](../printed-parts/cold-core/prv-shroud/README.md#subassembly-procedure) |
| Populate the lid | PCB and J10 leads, G Ganen pump and its snap cap, V-B, junctions, and the specified fittings and tubes. [Pump installation](../reference/g-ganen-pump/installation/README.md) · [Electronics bay](electronics-bay.md) · [Internal plumbing](internal-plumbing.md) |

## Procedure

### Leak-check the plumbed carbonator

Do this on each carbonator after its [bare-vessel water proof and passivation](pressure-vessel.md#7-hydro-test). Support the vessel clear of the bench so both
end plates are visible. Use the installed shrouded relief assembly, water-inlet jet elbow and
adapter, both bottom elbows and the three **production** risers. Mark the insertion depths and
tug-check the tubes. Test before the shell or foil hides a joint. The relief valve's own
threaded joint is checked before its shroud is fitted. [Relief subassembly](../printed-parts/cold-core/prv-shroud/README.md#subassembly-procedure)

1. **Connect the hand tester.** Use the 0–5 psi gauge and clean hand bulb. Replace the test
   block's ½-inch male nipple with the stock KOOTANS ½ × ¼-inch reducing nipple. Join its ¼-inch
   end to a John Guest PI010822S with a ¼-inch stainless female coupling. Push the free red Port
   1 riser into the adapter. Close the free ends of the Port 2 water-in and Port 3 soda-out
   risers with two stock ¼-inch push-fit ball valves. Port 4 keeps its relief valve and open
   discharge. Seat a clean tube in the shroud outlet for the bench check. The machine and shop
   compressor stay disconnected. [Hand tester](https://www.amazon.com/dp/B0GGXZQ1BX) · [Stock fittings](../ledger/purchases.md)
2. **Check all four ports.** Zero the gauge at atmosphere. Using the bulb, bring the dry vessel slowly to
   **4 psig**, stop pumping and isolate the bulb with the gauge still connected to the
   vessel. After the reading settles, record it and observe for **10 minutes**. Apply a thin
   film of bubble fluid around all four elbow-to-plate threads, the water-inlet adapter thread
   and all three tube sockets. Watch for bubbles that grow or form again after wiping. Keep
   fluid out of the tubing and valve openings. Dip only the free discharge tip just below
   clean water in an open cup and watch
   for repeated bubbles. Lift the end clear before venting. [Bubble fluid](https://www.amazon.com/dp/B002N2T3QK) · [Low-pressure bubble-test method, §6.4.6](https://www1.grc.nasa.gov/wp-content/uploads/chapter_07.pdf)
3. **Release and record.** Pass with no growing bubbles at any joint, no continuing bubbles from
   the relief outlet and no visible gauge fall during the stabilized hold. Record the two
   pressures, times and joints inspected. For a loss, also check the temporary fittings. Bleed
   through a process-line ball valve until the gauge reads zero before touching any joint.
   Correct the leak and repeat the check. Wipe off the fluid with clean water and dry the
   outside. Disconnect only the temporary fittings at the free ends. If a buried joint is
   disturbed during routing, expose it and repeat the test before pouring.

The 4 psig check finds leaks at final assembly. The 180 psi proof belongs only to the
water-filled bare weldment. The service-pressure and relief checks have their own [acceptance procedure](acceptance-and-burn-in.md).

### 1. Dress the carbonator wall, then wind the evaporator coil

This operation takes the **HSM-0004 carbonator** and produces the
**HSM-0554 instrumented carbonator and coil assembly**.

1. Fit the solid green earth lead's closed ring to bare steel on the upper
   vessel rim. Orient the crimp barrel upward and support the lead so it
   cannot load the ring. Leave the free end available for lid threading.
   Record the bond reading before covering the attachment. [Rim attachment](pressure-vessel.md#upper-rim-earth-bond) · [Bond measurement](wiring.md#1-chassis-ground-bonds-single-point-ground-on-the-rear-wall)
2. Fit the DS18B20 flat against bare steel in the winding gap on the west
   flank. Turn its insulated leads along the gap before routing them up.
   Set the carbonator reed bridge with its gauge at the rod-register azimuth.
   Seat the reeds against the steel in their through-pockets, lay the three
   conductors in the lead groove, pack the dovetailed top potting well around
   the exiting leads with clear GE Advanced Silicone 2 and strike flush with
   the plateau face. Once cured, tape the bridge below and above the exit
   with 3M 425 foil and check the float's travel and switching positions while
   the vessel is accessible.
   [Reed bridge](../printed-parts/cold-core/reed-bridge/README.md) · [Float and reed calibration](../printed-parts/cold-core/magnetic-float/all-aero/installation.md#reed-calibration)
3. Rough-form the evaporator winding on the mandrel. Set the final
   right-hand winding and its relief over the reed bridge per EVAP-01.
   Apply the continuous 3M 425 thermal interface to bond the winding to
   the vessel. Form and check both tails against the drawing, including
   each lane's bends, exit station and working length.
   [Coil-forming procedure](handwork.md#bend-copper-around-the-pressure-vessel) · [EVAP-01](../cold-core-layout/evaporator-coil-drawing.pdf)
4. Before closing the foil over the winding's outlet end, bond the DS18S20
   coil probe flat against the copper under the foil. The temperature bus
   feeds the coil probe first, then the vessel-wall probe. Support the
   copper tails and the free leads when moving the assembly.

### 2. Press the casing and PCB inserts

Press RX-M5×9.5 inserts squarely into both faces of the shell until their
mouths are flush. Keep the blind screw-tail passages clear. Press the
RX-M3×5.7 PCB inserts into the equipment lid's integral posts. Keep the
equipment mounts clear for the top closure screws.
[Closure hardware and pilots](../printed-parts/cold-core/foam-cap/README.md#m5-closure-hardware)

### 3. Set up the flat-bottom shell

Set the shell upright on a flat surface. Check the four slotted carbonator supports, all five stands for each reservoir, and the eight cap-rim contacts on the two pour rails. Dry-fit the rails on the shell rim with eight of the equipment lid screws, then lift them off to load the vessels. [Pour fixture in 3D](https://homesodamachine.com/3d#step:cold-core-layout%2Fcold-core-pour.step)

### 4. Reservoir subassembly (both, at the bench)

1. Fit the flush liquid and air spools into the matching cap seats.
   The caps and captured grips form **HSM-0568** and **HSM-0569**.
   [Tube grips and air paths](../printed-parts/cold-core/reservoir/README.md#tube-grips-and-air-paths)
2. Check the float slides freely on its rod. Press the reservoir inserts
   into the wall-top bosses, place the perimeter gasket and lower each
   cap over the guide rod. The rod needs end clearance so the gasket can
   seat. Fasten the caps to complete **HSM-0555** and **HSM-0556**.
   [Float and guide installation](../printed-parts/cold-core/magnetic-float/all-aero/installation.md)
3. Run the overnight water hold below on each closed reservoir before tape covers any part of its wall.
4. Once the outside is dry, slide one populated `HSM-0588` reed-stick PCBA (`TOP` up, components outward) straight down into each reservoir's integral C-rails until it bottoms on the stop shelf (`1.95 mm` below the cup rim, clear of the cap and gasket). Plug the 5-pin JST-XH harness (`HSM-0348` for A, `HSM-0349` for B) into `J1` until the latch clicks, cycle the float through all four stations (`S1`–`S4`) in both directions, and verify continuity on every channel. Pack a thin seal of clear GE Advanced Silicone 2 over the mated `J1` mouth/crimp-wire entry and exposed header solder pads (`SH1`/`SH2`), struck flush with `J1`'s outer face (`|shell X| = 136.40 mm`, preserving Reservoir B's `0.62 mm` vertical drop-in clearance past its front-wall potting boss), and let it skin/cure before lowering the reservoirs into the shell. Leave the upper board ends free for lid/shell threading. [Reed stick layout](../printed-parts/cold-core/reservoir/level-sensing.md) · [Reed stick PCBA](../pcb/reed-stick/README.md) · [Harness procedure](cable-assemblies.md#procedure-per-assembly)

#### Hold both reservoirs overnight

1. Label the actual capped assemblies A and B. Fit the draw and vent tubes and the fill tubes,
   using the same-diameter B-fill offcut for B. Keep all tube ends above the water level and
   each air tube open to the room. Gravity-fill each reservoir with clean room-temperature water
   to its normal full level. Briefly tilt it each way to wet the entire cap gasket and the three
   tube grips, with the open tube ends held high. Watch where water emerges. A bead at a gasket,
   grip or body seam is a leak.
2. Return each upright. Dry the outside, weigh it with its tubes, and put it on its own labeled,
   dry white paper towel in a tray. Record the start mass and time. Leave both full and vented
   overnight, **at least 12 hours**.
3. Inspect each towel and the floor-to-wall seams, walls, cap perimeter and grips. Reweigh with
   the same tubes and record end time, mass and result separately for A and B. Pass with dry
   paper, dry joints and no unexplained water loss. Trace a wet spot or unexplained loss,
   correct the cause and repeat the full hold on the affected reservoir. Repeat the hold if a
   cap, perimeter gasket or grip is remade before pouring. Drain both and let them dry before
   loading. The first trial pour around a spare reservoir also checks wall bow, float switching
   after cure and whether foam reached the reeds.

### 5. Body-side install

Work with the shell upright and its equipment lid off.

1. **Lower the vessel and form the copper exits.** Start with straight,
   deburred tails. Clock the coil to its lanes, feed both tails through
   the shell holes from inside and lower the vessel in stages while
   drawing the tails outward. Support the copper while forming the
   bends. Seat the vessel on its support ring and check the exits and
   working lengths against EVAP-01. Reject kinks, creases and
   flattening. Burnish overlapping 3M 425 collars around the clean
   copper and shell, within the casing's foil allowance. Keep the
   copper mouths and insert pockets clear.
   [Coil drawing](../cold-core-layout/evaporator-coil-drawing.pdf) · [Copper feed-throughs](../printed-parts/cold-core/foam-shell/README.md#copper-feed-throughs)
2. **Route the tested carbonator tubes.** Bring the water inlet up through
   the `water-in` lane. Leave the three tubes seated in their tested
   sockets. Route the bottom CO₂ inlet and soda outlet through their support-ring
   slots and bring the free tubing up to `co2-in` and
   `carb-water-out`. Check the insertion marks and tug-test each joint the pour will cover.
   The tubes continue through the lid to the warm-side fittings.
   [Internal routes](../cold-core-layout/layout/routes.rs) · [Warm-side arrangement](../manifold-layout/above-core.md)
3. **Fit the relief outlet.** Seat the shroud's vent tube flush with the inside floor of the shroud barrel (never protruding proud into the cavity where it could dam condensate), route it down the curved bore through the shell's `+Y` flank, and trim the outlet flush at the shell face. The route falls monotonically (`15.94 mm` drop, exiting at a `9.3%` downward slope) into the west-wall relief chase (`50 mm` vertical drop and `45°` exterior exit ramp). Verify the exterior shroud seal has cured and the relief path is open.
   [Shroud procedure](../printed-parts/cold-core/prv-shroud/README.md#subassembly-procedure)
4. **Seat the reservoirs and stage the straight risers.** Lower the
   closed reservoirs onto their five stands. Check the straight and curved stops and both end stops. Set A's fill and both air
   tubes to their headspace depths. Seat both draw tubes through their
   TPU grips to the floor with the specified angled ends. Locate the
   exposed ends on their lid-hole axes. Reserve B-fill for the
   front feed after lid closure. [Draw and fill seats](../printed-parts/cold-core/reservoir/floor-and-dip-tube.md) · [Air tubes](../printed-parts/cold-core/reservoir/vent.md)
5. **Route the shared sensor and earth loom.** Carry the temperature bus,
   carbonator reed leads and solid green bond into the shared west-side
   sensor passage. Form and support the earth wire along the same run.
   Leave the free ends available for threading. Prove both probes and
   the reed circuits, and repeat the steel-to-free-end bond reading
   while the attachment is accessible. [Installed wire routes](../wiring/README.md) · [Bond measurement](wiring.md#1-chassis-ground-bonds-single-point-ground-on-the-rear-wall)

### 6. Open-body foam pour

Before mixing foam, check the build record for this carbonator's four-port leak test and a passed overnight hold for each reservoir. Resolve any leak or missing result and dry the parts. Keep the existing probe, reed and earth-bond checks in the build record with these results.

1. **Dry-fit B-fill before mixing foam.** Align the bend holder over
   Reservoir B's TPU grip. Thread the loose risers and leads through
   the equipment lid and seat it dry. Feed an offcut of the fill tubing
   lengthwise from the front through the lid, holder and grip. Set a
   witness mark at the front entry for the specified tip projection
   below the reservoir cap. Transfer the mark to the production tube
   from its reservoir end. Withdraw the offcut from the front before
   lifting the lid for the pour. [B-fill route datums](../cold-core-layout/layout/b_fill.rs)
2. **Protect the B-fill approach.** With the lid off, reinsert the marked
   offcut through the holder and grip as a locator. Keep its pull end
   accessible at the fore entry. Use removable masking to keep foam
   out of the straight approach and the gap between the guide exit and
   grip. The pour captures the lower holder. Keep the locator free
   to withdraw after cure.
3. **Secure both cap rims and the carbonator, and seal B's lead exit.** Route A's free leads above the future lid seat and feed B's five leads out through the front-wall dovetailed potting boss, setting their interior length between the reservoir well and the wall. Pack the dovetailed boss from the outside with clear GE Advanced Silicone 2 around all five conductors, strike flush with the shell's front face, and let it skin/cure before mixing foam. Mask ports, riser lumens, the shell rim, the B-fill approach and exposed insert mouths. Coat the four tapered carbonator hold-down legs and eight reservoir feet on both pour rails with paste wax or release tape so they withdraw cleanly from cured foam. Fit both rails over the wall tops with eight of the ten upper M5 × 100 screws. Seat the rails on the bosses and verify all four feet per reservoir bear on the cap perimeter and all four tapered carbonator legs seat firmly on the recessed stainless top plate, holding the vessel down on its bottom support ring. The rails lift away vertically after cure.
4. **Pour with the lid off.** Distribute the measured charge into both ends and the open passages between stands, within the foam kit's working time. Monitor the cap rims, carbonator legs, and riser and locator positions during the rise.
5. After cure, remove the eight screws and lift both rails straight up to withdraw the tapered feet and carbonator legs. Withdraw the B-fill locator from the front. Remove masks and trim the foam clear of the lid, its inserts and B-fill entry. Cycle the floats and check the leads and tubes.

### 7. Close and populate the top lid

1. **Wrap the dry shell exterior in vapor-barrier foil.** Apply 3M 3340 2.5" UL 181A-P aluminum foil tape (`4.0 mil / 0.102 mm`) over all four exterior walls of the shell in five horizontal courses (~12–18 mm laps), shingling vertical splice overlaps aft so enclosure slide-in cannot catch an edge. Burnish smoothly into the `R11.7` corners and the `+Y` seam channel, and keep double-layer overlaps clear of the front corner locating stops (`0.55 mm` radial clearance) and rear retaining holds (`0.54 mm`). Cover the flat underside of the shell with four longitudinal strips, trimming cleanly around all ten lower M5 insert mouths and keeping strip overlaps off the ten boss seats (`0.35 mm` nominal floor slide). Leave the PRV discharge mouth, Reservoir B's cured silicone potting boss, and the copper mouths open, burnishing flush collars around the two copper exits within the `0.30 mm` casing foil allowance.
2. **Line the flat underside of the equipment lid.** Apply four longitudinal single-layer strips of 3M 3340 across the dry underside of `foam-cap-lid-top` inside the shell footprint, trimmed ~2.5 mm inside the shell perimeter (`|X| ≤ 87.7 mm`) so the lid's 2.38 mm rim clamps flat plastic-to-plastic against the shell rim (`0.15 mm` nominal clearance, preserving the `Z253.40` deck height). Punch clean openings for the straight risers, B-fill holder window, Reservoir A cable bore, and shared sensor/earth loom bore.
3. Thread A's free conductors, the straight risers, and the shared sensor and earth loom through their lid openings. Dress B's free leads upward outside the sealed front-wall boss toward J7.
4. Orient the lid with its B-fill opening at the front. Lower it over
   the holder's flush top and align the shell's screw pattern. Install
   the closure screws while the equipment mounts are empty and check
   that the heads seat below the lid face.
5. **Feed the final B-fill tube from the front.** With the lid seated,
   push the tube lengthwise through the round inlet and bend holder
   into the TPU grip to the marked depth. Leave the valve end free
   for connection to V-I during plumbing assembly.
   [Internal plumbing](internal-plumbing.md) · [B-fill passage in 3D](https://homesodamachine.com/parts#step:manifold-layout%2Fenclosure-assembly.step?find=solid%3A%20cold-core%2Fline-reservoir-b-fill%0Asolid%3A%20cold-core%2Freservoir-b-fill-guide)
6. **Seal the lid seam and penetrations.** Pack clear GE Advanced Silicone 2 into Reservoir A's 5P reed-ribbon lid bore and the 7-core carbonator sensor/earth loom lid bore, bedding between conductors to close the valleys in the silicone ribbon jackets, and let skin before handling. Seal the dry lid-to-shell exterior perimeter seam with one continuous horizontal course of 3M 3340 lapped onto the top wall course — folding cleanly into a 90° inside L-lap against the flat `Z246.0` underside of the outboard east and west gutter wings along the `±X` flanks — and burnish 3M 3340 or 3M 425 collars around the B-fill holder seam and straight tube penetrations.
   Leave the reservoir air-tube lumens and the relief discharge open.
   This completes **HSM-0557**.
7. Terminate J10 on the loose PCB before mounting it. Seat the bare
   pump and snap cap, install V-B, then fit their plumbing and dress
   the harness branches. Complete the J6 and J7 housings and J7's common
   junction after threading. Leave the free solid earth lead for direct landing
   at the rear PE WAGO when back-top is open.
   [Pump installation](../reference/g-ganen-pump/installation/README.md) · [Electronics bay](electronics-bay.md#assembly) · [Bond landing](wiring.md#1-chassis-ground-bonds-single-point-ground-on-the-rear-wall)

For lid service, release the fore-entry seal, disconnect V-I and withdraw
B-fill lengthwise from the front before lifting the lid. Free the other
tubes and loom ends as needed for access and restore the foil seals on
closure. [Plumbing](internal-plumbing.md) · [Wiring](wiring.md)

### 8. Fasten the core to the enclosure

Slide the core into the bottom enclosure and bring the front-bottom joint home. Install ten M5 × 100 screws upwards from the printed counterbores into the lower shell inserts. Seven enter through back-bottom and three enter through front-bottom. Remove the three front screws before withdrawing the front quadrant. The nominal 0.35 mm clearance is the assembly allowance before tightening.

## Warm-side check valves

The water-side stem check sits at the pump discharge elbow. The gas-side
stem check seats in the PISCO outlet. Use their specified flow directions
and receiving depths from the [above-core layout](../manifold-layout/above-core.md)
and [plumbing procedure](internal-plumbing.md).

## Output condition

The equipment lid seats on the rim. The casing sits on its flat underside and all ten lower screw heads sit inside the enclosure counterbores. The coil tails retain their EVAP-01 working lengths. Both reservoirs have free float travel, eight working reed signals, clear air paths and tubes seated to their marked depths. Record the results before handing **HSM-0003** to [refrigeration integration](refrigerant-loop.md).

## Bench verification

- The axial B-fill path has CAD clearance. The dry fit and first pour establish
  printed threading, locator withdrawal and post-cure alignment.
- Establish the charges, distribution and cleanup for the selected kit in
  the foam-fill trials. Use the batch instructions for handling and cure.
  [Foam-fill trials](../print-tests/foam-fill/README.md)
- The finished float and vessel establish the calibrated reed heights.
  Reservoir release depends on the water and syrup-dwell results.
  [Reed calibration](../printed-parts/cold-core/magnetic-float/all-aero/installation.md#reed-calibration) · [Wetted-surface test](../printed-parts/cold-core/reservoir/wetted-surface-test.md)
