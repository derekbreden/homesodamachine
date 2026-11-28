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
| Instrument and wind the carbonator | GOORY ACR copper, 3M 425 foil tape, coil mandrel, reed bridge and setting gauge, carbonator and coil probes, reed switches, and the solid green earth lead with its vessel-side ring. [Coil drawing](../cold-core-layout/evaporator-coil-drawing.pdf) · [Reed bridge](../printed-parts/cold-core/reed-bridge/README.md) · [Earth bond](pressure-vessel.md#upper-rim-earth-bond) |
| Prepare the casing | PET-GF shell, equipment lid, two removable pour rails and B-fill holder. Use the specified M5 closure screws and inserts and the M3 PCB inserts and screws. [Shell](../printed-parts/cold-core/foam-shell/README.md) · [Equipment lid and fasteners](../printed-parts/cold-core/foam-cap/README.md) |
| Assemble the reservoirs | PETG bodies and caps, TPU perimeter gaskets and liquid/air grips, ASA Aero floats with RC62 magnets, rods, M3 fasteners and the two reservoir reed harnesses. [Reservoirs](../printed-parts/cold-core/reservoir/README.md) · [Cable assemblies](cable-assemblies.md) |
| Pour and close the core | The specified FSD closed-cell PU kit, mixing supplies, removable masking tape, 3M 425 foil tape and a B-fill tube offcut. The relief assembly uses the specified exterior shroud seal. [Foam-fill trials](../print-tests/foam-fill/README.md) · [Shroud seal](../printed-parts/cold-core/prv-shroud/README.md#subassembly-procedure) |
| Populate the lid | PCB and J10 leads, G Ganen pump and its snap cap, V-B, junctions, and the specified fittings and tubes. [Pump installation](../reference/g-ganen-pump/installation/README.md) · [Electronics bay](electronics-bay.md) · [Internal plumbing](internal-plumbing.md) |

## Procedure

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
   Seat the reeds against the steel in their through-pockets. Check the
   float's travel and switching positions while the vessel is accessible.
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
3. Fit the four reeds of each harness into the corbeled seats on its reservoir. Sleeve the solder joints, lay the five conductors flat in the groove, and cycle the float through all four stations in both directions. Cover the seats and the groove with 3M 425, burnishing the tape on the lands. Verify switching again and check electrical isolation between each conductor and the foil. Leave the upper ends free. [Reed seat layout](../printed-parts/cold-core/reservoir/level-sensing.md) · [Harness procedure](cable-assemblies.md#procedure-per-assembly)
4. Water-test the printed bodies and assembled cap seals before placing them in the shell. The first trial pour around a spare reservoir should check wall bow at the float path, switching after cure and whether the tape kept foam off the glass.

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
2. **Route the carbonator tubes.** Seat the water inlet in the top
   elbow's adapter and bring it up through the `water-in` lane. The
   bottom CO₂ inlet and soda outlet use the push-fit elbows made up
   at the bench. Route them through their respective support-ring
   slots and bring the free tubing up to `co2-in` and
   `carb-water-out`. Seat and tug-test each joint the pour will cover.
   The tubes continue through the lid to the warm-side fittings.
   [Internal routes](../cold-core-layout/layout/routes.rs) · [Warm-side arrangement](../manifold-layout/above-core.md)
3. **Fit the relief outlet.** Install the shroud's vent tube, trim the
   outlet at its shell face and leave the discharge chase clear. Verify
   the exterior shroud seal has cured and the relief path is open.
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
3. **Secure both cap rims.** Route A's free leads above the future lid seat and B's through the peaked fore window. Close around the leads and mask ports, riser lumens, the shell rim, the B-fill approach and exposed insert mouths. Fit both rails over the wall tops with eight of the ten upper M5 × 100 screws. Seat the rails on the bosses and check all four feet per reservoir bear on the cap perimeter. The rails lift away vertically after cure.
4. **Pour with the lid off.** Distribute the measured charge into both ends and the open passages between stands, within the foam kit's working time. Keep the fixture clear of the foam surface. Monitor the cap rims and the riser and locator positions during the rise.
5. After cure, remove the eight screws and lift both rails. Withdraw the B-fill locator from the front. Remove masks and trim the foam clear of the lid, its inserts and B-fill entry. Cycle the floats and check the leads and tubes.

### 7. Close and populate the top lid

1. Thread A's free conductors, the straight risers, and the shared sensor and earth loom through their lid openings. Take up the slack in B's free leads outside the fore window.
2. Orient the lid with its B-fill opening at the front. Lower it over
   the holder's flush top and align the shell's screw pattern. Install
   the closure screws while the equipment mounts are empty and check
   that the heads seat below the lid face.
3. **Feed the final B-fill tube from the front.** With the lid seated,
   push the tube lengthwise through the round inlet and bend holder
   into the TPU grip to the marked depth. Leave the valve end free
   for connection to V-I during plumbing assembly.
   [Internal plumbing](internal-plumbing.md) · [B-fill passage in 3D](https://homesodamachine.com/parts#step:manifold-layout%2Fenclosure-assembly.step?find=solid%3A%20cold-core%2Fline-reservoir-b-fill%0Asolid%3A%20cold-core%2Freservoir-b-fill-guide)
4. Seal the dry lid perimeter, the seam around the B-fill holder
   and the cable and tube penetrations with the specified foil tape.
   Leave the reservoir air tubes and the relief discharge open.
   This completes **HSM-0557**.
5. Terminate J10 on the loose PCB before mounting it. Seat the bare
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
