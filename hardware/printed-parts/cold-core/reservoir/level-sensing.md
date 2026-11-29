# Flavor reservoir level sensing

Each reservoir carries an ASA Aero float with an RC62 magnet on a 3.175 mm stainless rod. Four upright MDSR-7-10-15 reed switches sit in individual seats on the dry face of the reservoir. The continuous 3 mm wet wall separates the switches from the syrup. [Float installation](../magnetic-float/all-aero/installation.md)

## Guide and float

In shell coordinates the rod axes are X±106.25, Y32.5 mm. The Ø36 mm float has a 4.8 mm bore and 2 mm nominal radial clearance to the flat wall. The 203.75 mm rod spans the two register bosses with 0.15 mm nominal axial clearance when the cap seats on its gasket. Check the complete travel with the printed float.

The four magnet-centre stations are **45.7, 99.7, 153.7 and 207.7 mm** in appliance Z. They are 54 mm apart. Calibrate the directional crossings with the actual float and liquid before potting. A change to the printed heights requires a revised reservoir.

## Reed seats and wiring

The baseline is the switch seat used on the carbonator reed bridge. Each reservoir seat accepts a 14 × 2.5 mm wrapped envelope. It is 2.8 mm wide, 14.3 mm tall at the bearing surface and 3.25 mm deep. The switch centre sits 5.25 mm outside the reservoir wall. The bottom of the pad and the roofs of the seat and cross notches rise at 45° in the mouth-up print orientation.

Lay the four signal wires and continuous common flat in the neighbouring 9.55 × 2.3 mm groove. Solder and sleeve every joint. The lower notch of each seat reaches the common lane. Its upper notch reaches the corresponding signal lane behind the passing conductors. Keep the joints clear of the glass and check continuity and switching before sealing the pad. Above a 1.5 mm choke throat past the top reed corbel, the groove opens into a 5.5 mm tall dovetailed potting well (4.1 mm deep, widened laterally behind a 9.55 mm front mouth, with 45° top retention corbels). Pack clear GE Advanced Silicone 2 around both faces of the exiting 5P ribbon in the well, strike it flush with the pad face and let it cure so foam cannot enter the groove or cross-notches. Burnish one continuous strip of 3M 425 onto the lands around all four openings, the groove and the flush cured plug face. The foil spans the glass with 0.75 mm nominal clearance. Repeat the electrical checks with the foil on.

Bring the free leads up through the foam during the pour. A leaves through the existing lid bore at appliance X−32.5, Y458.3. B exits the peaked shell window at Y182.6, between X−36.5 and −28.5. Close the window around the leads for the pour and keep A's free ends clear of the lid seat. Complete J6, J7 and B's common junction after threading.

The fluid draw is a dip tube down through the reservoir's own cap
([floor and dip tube](floor-and-dip-tube.md)).

The greatest float-edge-to-reed-center distance is **11.063 mm**, including
upright bore play; the corresponding RC62-edge distance is 19.538 mm. The
initial design maximum is **18 mm from float edge to reed center**, based on
the [printed-float report](../magnetic-float/README.md#reed-reach) of a usable
20 mm limit. The 20 mm rod-to-inside-wall datum supplies running room. Actual
installed directional crossings and all-reed acceptance remain unmeasured.

Reservoir A's four signals use MCP23017 0x20 PB[0:3]; reservoir B's use 0x21
PB[0:3]. They reach the main board on the J6/J7 looms; there is no expander
inside the cold core. [Wiring map](/hardware/wiring/valve-control.mmd) and
[cable assemblies](/hardware/assembly/cable-assemblies.md) define terminations.

## Level interpretation and calibration

One moving magnet closes a reed as it passes. The firmware tracks the last
crossing and whether the machine is filling or drawing; the highest active reed
wins if windows overlap. It retains the level between sensors. It does not
interpret all reeds below the water surface as closed.

The display has five states from empty through full. Locate the end thresholds
at reachable liquid crossings, then place the two intermediate reeds at measured
volume fractions. Equal height spacing is an initial layout, not proof of equal
volume or servings. The float's immersed volume matters at the bottom of its
travel, where it comes to rest on its boss above the flat floor. The finished-float
[calibration procedure](../magnetic-float/all-aero/installation.md#reed-calibration)
gives the tools, direction-dependent measurements and placement criteria.

## Parts and service

Each build uses three printed ASA Aero floats and three RC62 rings, including
the carbonator, and ten MDSR-7-10-15 reeds. Rods, silicone ribbon and those
purchased parts are in [BOM §12](/hardware/ledger/bom.md).

On the bench, removing the reservoir's own cap releases the rod's upper
register. Lift the rod and float out of the lower boss, or leave the rod
standing and lift the float off it.

The switches, their taps and the leads below the foam surface are permanent after cure. The exposed lead ends and board-side terminations remain accessible. Verify rise and fall through all four stations on each reservoir before the pour and again after cure.

Reservoir leak acceptance applies to the reservoir prints that were tested; it does not establish foam-float immersion,
pressure life or flavor compatibility.

## Sources

Reed evidence and calibration are kept beside the [float](../magnetic-float/README.md).
