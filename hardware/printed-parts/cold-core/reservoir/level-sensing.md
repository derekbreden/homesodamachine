# Flavor reservoir level sensing

Each reservoir carries an ASA Aero float with an RC62 magnet on a 3.175 mm stainless rod. Four thermoset-overmolded Littelfuse `59170-1-S-00-D` (`C315909`, 10–15 AT) SMD reed switches and a right-angle 5-pin SMD JST-XH header (`J1`, `C7429674`) arrive factory-assembled on a `20.0 × 187.0 × 0.8 mm` 2-layer PCBA ([`HSM-0588`](/hardware/pcb/reed-stick/README.md)) that slides into integral PETG C-rails on the dry face of the reservoir. The continuous 3 mm wet wall separates the reed stick from the syrup. [Float installation](../magnetic-float/all-aero/installation.md)

## Guide and float

In shell coordinates the rod axes are X±106.25, Y32.5 mm. The Ø36 mm float has a 4.8 mm bore and 2 mm nominal radial clearance to the flat wall. The 203.75 mm rod spans the two register bosses with 0.15 mm nominal axial clearance when the cap seats on its gasket. Check the complete travel with the printed float.

The four magnet-centre stations are **45.7, 99.7, 153.7 and 207.7 mm** in appliance Z (`25.7, 79.7, 133.7, 187.7 mm` shell Z). They are 54 mm apart. Calibrate the directional crossings with the actual float and liquid before ordering a production batch of sticks or potting the core.

## Reed stick, C-rails and wiring

One identical unmirrored PCBA (`hardware/pcb/reed-stick/reed-stick.tsx`) serves both Reservoir A (`+X` wall) and Reservoir B (`−X` wall, rotated 180° around Z so components face outward and `J1`'s mouth points `+Z` up). The board spans `shell Z = 13.20..200.20 mm` (`1.95 mm` below the cup rim at `202.15 mm`), leaving the gasket and removable cap unobstructed.

The cup prints two vertical `1.6 mm` PETG C-rails (`slot 20.30 × 1.10 mm`, `0.15 mm` slip fit on all faces, `19.00 mm` open front window clearing `J1`'s `17.50 mm` shroud by `0.75 mm` per side) seated on a `45°`-corbeled bottom stop shelf at `shell Z = 13.05 mm` — support-free in the mouth-up print orientation. The overmolded switches sit at `|shell X| = 130.20..132.62 mm` (`6.20 mm` foam gap to the shell wall at `138.82 mm`); `J1` sits at `shell Z = 150.70 mm` (`22.4 mm` insertion room below `S4`, outer face `|shell X| = 136.40 mm`, clearing the shell wall by `2.42 mm` and Reservoir B's inward potting boss by `0.62 mm` on vertical drop-in).

Crimp an identical 5-pin `XHP-5` plug onto the reservoir end of each 22 AWG 5P silicone ribbon (`1:GND, 2:R4, 3:R3, 4:R2, 5:R1` — uncrossed to both main-board `J6` and `J7`), slide the stick into the C-rails, plug into `J1`, and cycle the float through all four stations before sealing the mated `J1` mouth/crimp-wire entry and exposed header pads with clear GE Advanced Silicone 2 struck flush with `J1`'s outer face (`|shell X| = 136.40 mm`, preserving Reservoir B's `0.62 mm` vertical drop-in clearance past its front-wall potting boss). Once cured, install the reservoirs into the shell and bring the free upper leads up through the foam during the pour: A leaves through the lid bore at appliance `X−32.5, Y458.3`; B exits through the flush-front dovetailed potting boss in the shell wall (`Y182.6`, sealed with GE Advanced Silicone 2 before pouring). Complete the main-board `J6`/`J7` housings and B's lid common junction after threading.

The fluid draw is a dip tube down through the reservoir's own cap
([floor and dip tube](floor-and-dip-tube.md)).

The greatest float-edge-to-reed-center distance is **7.97 mm** (`|shell X|` reed center `131.41 mm` vs worst-case float edge `123.44 mm`, including upright bore play) — well inside the **18 mm** initial design maximum from the [printed-float report](../magnetic-float/README.md#reed-reach) of a usable 20 mm limit. Actual installed directional crossings and all-reed acceptance remain unmeasured.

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

Each build uses three printed ASA Aero floats and three RC62 rings (including
the carbonator), two JLCPCB-assembled `HSM-0588` reservoir reed sticks (4× SMD
`59170-1-S-00-D` each), and two bare `MDSR-7-10-15` reeds on the carbonator
bridge. Rods, silicone ribbon, reed sticks and purchased parts are in
[BOM §12](/hardware/ledger/bom.md).

On the bench, removing the reservoir's own cap releases the rod's upper
register. Lift the rod and float out of the lower boss, or leave the rod
standing and lift the float off it.

The reed sticks and harness runs below the foam surface are permanent after
cure. The exposed lead ends and board-side terminations remain accessible.
Verify rise and fall through all four stations on each reservoir before the pour
and again after cure.

Reservoir leak acceptance applies to the reservoir prints that were tested; it does not establish foam-float immersion,
pressure life or flavor compatibility.

## Sources

Reed evidence and calibration are kept beside the [float](../magnetic-float/README.md).
