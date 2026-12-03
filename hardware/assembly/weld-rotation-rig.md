# Cap-weld rotation rig

This bench fixture stands the 5-inch 316L carbonator tube vertically and turns
it under the hand-held XLaserlab X1 Pro head while either end-cap closure
is welded. The tube end in the fixture may be bare or already closed; the
replaceable nest registers on both its ID and OD without reaching an installed
end plate.

The fixture is the tooling for steps 3 and 5 of
[`pressure-vessel.md`](/hardware/assembly/pressure-vessel.md). It rotates the
work only; it does not carry the welding head. The foot pedal never commands
the laser.

## The built system

| Element | Current part |
|---|---|
| Motion | STEPPERONLINE 23HS30-2804S NEMA 23, 2.8 A/phase, with DM542T driver |
| Power | BTF-LIGHTING 24 V, 4 A Class 2 adapter and its included female barrel-to-wire connector |
| Logic power | Acquired universal 5 V, 3 A adapter using its Micro-USB tip |
| Deadman | HimaPro 50122 cast-aluminum SPDT pedal, wired as a low-voltage `COM`–`NO` contact |
| Reduction | Purchased 20T × 15 mm HTD-5M pulley, purchased 550-5M-15 belt, integral printed 90T pulley |
| Controller | Acquired ESP32-DevKitC-32E and ULN2803A module |
| Indicating | Ordered Neoteck 0.0005-inch test indicator and magnetic base |
| Structure | PET-GF base and four riser feet, rail motor tower, sliding motor carriage and pads, turntable with a screwed-on upper race ring and spool, tube nest, bearing cage, bolt-on guided brush tower and spring-loaded brush carriage |
| Rotary bearing | 36 acquired 10 mm PP balls on a 165 mm pitch circle |
| Work contact | Stationary 6 × 25 × 50 mm C110 shoe driven radially by two 6 × 30 mm stainless compression springs inside the guided brush tower, bridged by a limp 18 AWG silicone jumper to a stationary rear C110 clamp tab; no copper drilling |

The order records and ownership status are in
[`purchases.md`](/hardware/ledger/purchases.md). Printable geometry, individual
STEP files, assembly STEP and print instructions are in
[`fixtures/weld-rotator/`](/hardware/printed-parts/fixtures/weld-rotator/README.md).
The dedicated controller is
[`src_weld_rotator/`](/firmware/src_weld_rotator/README.md).

## Joint and speed

The end plate is an ID-fit plug recessed. Its outer face and
the tube bore make a circular corner fillet:

| Quantity | Value |
|---|---:|
| Weld-circle diameter | |
| One revolution at the bead | |
| Rotating mass, first / second closure | / |
| Allowed bead travel | – |
| Corresponding table range | |

Travel speed is the recipe setting; table rpm follows from `v = ωr` at the
tube ID. The current 12 mm/s wire-feed setting is shown only to make deposited
area visible during process iteration:

| Travel | Table rpm | 360° | Step pulses/s | Calculated triangular fillet leg at wire |
|---:|---:|---:|---:|---:|
| 5 mm/s | | s | | mm |
| 6 mm/s | | s | | mm |
| **8 mm/s** | | ** s** | | ** mm** |
| 10 mm/s | | s | | mm |
| 12 mm/s | | s | | mm |
| 15 mm/s | | s | | mm |

The 5–15 mm/s bounds keep the calculated wire-only triangular leg between
0.85 and 1.48 mm and keep a full revolution between 25.9 and 77.7 seconds.
The drive has more speed available, but the controller clamps commands to this
process-development window; changing speed outside it requires an explicit
firmware and procedure review.

Start at . It is centered inside the useful window, runs
the table at, and turns 360° in s. Keep laser power, wobble, wire feed, standoff and
shielding fixed while changing one variable. Use 1 mm/s speed increments after
the first 316L coupon; record PT, section and hydro results beside the exact
stored setpoint. This is the commissioning window for iteration, not a
qualified weld schedule; coupon evidence sets the production value.

At 3,200 pulses per motor revolution and a reduction, the table
has pulses/revolution. One pulse is
, or at the bead — the
resolution the console's turned-so-far readout is quantised to. The motor turns
only at the nominal recipe.

## Mechanical fixture

The stationary base is one 300 × 250 × 12 mm PET-GF print. Four 10 mm bench
holes make clamping part of setup, and the rotary race and motor-tower inserts
share the same uninterrupted printed datum. Four printed feet hold the base
 above the bench. A concentric
passage through the nest, turntable, retainer, and base exposes both recessed
ports in an already-welded lower end plate, so the second closure has a real
purge inlet and outlet rather than trapping the connections against the bench.

The 36-ball, 165 mm diameter race carries the vessel load near the tube wall
rather than through a flexible center spindle. Both grooves are printed as top
faces: the lower one in the base, the upper one in a separate race ring that
is screwed groove-down to the turntable's flat underside. A spool enters the
base from below and screws up into the turntable; its flange rim sits inside a
126 × 6 mm base recess with a 1 mm axial running gap to the base shoulder, so
it catches lift without carrying running load.

The turntable carries an integral 90T HTD-5M pulley. With the purchased 20T
pulley and 550 mm belt, nominal shaft center distance is
. The purchased pulley is 20 mm long on the motor's
21 mm shaft. Its motor-side flange is gauged 0.25 mm off the front face of the
motor's 1.6 mm-long Ø38.1 pilot, placing its 16 mm land from 33.5 to 49.5 mm
above the base bottom and centered in the printed tooth zone. The outer flange
stands 0.85 mm beyond the nominal shaft end, so the shaft tip is not an axial
datum. The motor hangs face-down in a printed carriage whose 2 mm skin
registers the face pilot and clears the complete land envelope by 1.85 mm; two
side pads clamp the 57.3 mm frame, and four slotted M3 screws into the tower's
rail tops supply 8 mm of outward tension adjustment. The tower is two rails
and a rear wall that stay outside the belt's swept path across that whole
travel. Two M5 × 20 countersunk screws pass through 10.2 mm 90-degree recesses
in the carriage arms and the rear pair of the motor's flange holes into M5
square nuts in its open corner channels; the front pair stays open because the
belt's swept path crosses it at full tension.
Small-pulley wrap is, or
 engaged teeth.

The direct belt train is backdrivable. Releasing the pedal removes step motion,
and a wire catch can yield through the motor rather than pulling against a
self-locking gearbox.

## Tube datum and runout

The replaceable 150 mm nest uses three surfaces:

- a 123.30 mm × 4.5 mm ID pilot, giving 0.20 mm nominal radial clearance;
- a 127.80 mm OD guide, giving 0.40 mm nominal radial clearance;
- three direct-contact M3 adjusters at 120°, installed through radial heat-set
  inserts in the outer collar.

The pilot is shorter than the 6.35 mm end-cap recess. A welded plate therefore
clears it, while a bare tube still supplies the same ID datum. The loose guides
load the part repeatably without forcing a thin, slightly oval tube round; the
three screws supply the final indicator adjustment through continuous radial
passages to the tube OD. Their stations are staggered between the nest-retainer
wells, with the ID pilot backing the tube at each contact.

The common M3 screws retain the nest to the turntable in regular inserts. Each is installed from above through a straight Ø6.2 mm well in
the nest's ID pilot and seats in a recess in the 10 mm base. The underside
register socket preserves 3.2 mm of straight engagement, then its annular
cavity closes through opposed 45-degree roofs instead of a broad unsupported
ceiling.

With the tube seated, seat the indicator's magnetic base on the exposed
stationary steel lamination face of the NEMA 23, lock both arm joints, and
shake-test it. PET-GF and the 316L tube are not magnetic-base datums. Indicate
the OD as close to the working end as the head clearance permits. Acceptance
is:

- radial runout at the weld end **≤ 0.25 mm TIR**;
- end-cap face runout at the weld circle **≤ 0.30 mm TIR**.

A part outside either limit is not corrected with more screw force. Verify that
the lower rim is seated, then square the tube end or correct the end-cap seat.
The adjusters touch lightly; they do not deform the 0.065-inch wall.

## Continuous work contact

The X1 Pro's work lead clamps to a stationary C110 copper tab locked in the rear
pocket behind the bolt-on ground tower, isolating clamp weight and cable pull
from the brush mechanism. A limp 18 AWG silicone jumper
([`B07HGTKQ89`](https://www.amazon.com/dp/B07HGTKQ89)) bridges that rear clamp
tab to the sliding 6 × 25 × 50 mm C110 contact shoe, pinched under the clamp
screw at each end so no copper drilling or tapping is needed.

The shoe sits with its factory broad face vertical inside a PET-GF brush
carriage guided by a 45-degree dovetail channel in the ground tower. Two
acquired uxcell 6 mm OD × 30 mm stainless compression springs (0.6 mm wire
[`B076LRZHP5`](https://www.amazon.com/dp/B076LRZHP5) or stiffer 0.8 mm wire
[`B0C33FQDB6`](https://www.amazon.com/dp/B0C33FQDB6), interchangeable in the
same pockets) drive the carriage radially against the 5-inch tube through
runout. A centered rear M3 × 20 screw through the tower back wall into the
carriage's rear insert captures the carriage when no tube is loaded and retracts
the shoe clear of the tube during loading and indicating; during welding it is
backed off so its head floats clear and the springs supply free radial follow.
Both copper pieces are crosscuts from the acquired
[YTKavq 1/4 × 2 × 12 inch C110 bar](https://www.amazon.com/dp/B0DR2PX6TT). The
PP balls and printed races are not part of the electrical path, and no cable
turns with the vessel.

Scuff the tube contact stripe and copper immediately before use. With the laser
disabled, meter continuity from the rear clamp tab to the tube through two dry
revolutions. Any blink fails setup. This contact exists for the welder's
conductance interlock; it is not a protective-earth connection.

The [2026-12-02 bench record](/hardware/printed-parts/fixtures/weld-rotator/physical-observations-2026-12-02.json)
(`C045`) documents the earlier cantilevered leaf-arm failure that drove this
guided spring-loaded brush tower; physical assembly and continuity verification
of the new tower and carriage remain to be run on the bench.

## Driver, pedal and wiring

Set the DM542T logic selector to **5 V** and use three acquired ULN2803A channels
as open-collector sinks. The module's silk carries the chip's pin names: `nB`
is input n and `nC` is output n.

| Connection | Destination |
|---|---|
| ESP32 GPIO25 → ULN IN1 (`1B`); ULN OUT1 (`1C`) | DM542T `PUL-` |
| ESP32 GPIO26 → ULN IN2 (`2B`); ULN OUT2 (`2C`) | DM542T `DIR-` |
| ESP32 GPIO32 → ULN IN3 (`3B`); ULN OUT3 (`3C`) | DM542T `ENA-` |
| ESP32 `VIN/5V` | DM542T `PUL+`, `DIR+` and `ENA+` |
| ESP32 GND | ULN GND and pedal `COM` |
| ESP32 GPIO27 with internal pull-up | pedal `NO` |
| ESP32 3V3 through acquired 3.3 kΩ resistor | ESP32 GPIO27 |
| acquired 5 V adapter, Micro-USB tip | ESP32 Micro-USB power input |
| motor black / green | DM542T `A+` / `A-` |
| motor red / blue | DM542T `B+` / `B-` |
| included female barrel connector + / − | DM542T `VDC` / `GND` |

Leave ULN `COM` unconnected. The acquired 5 V adapter
powers the ESP32 and 5 V signal loops. The 24 V adapter powers only the
optically isolated driver power stage; never connect 24 V to the ESP32.

For flashing and setup, plug the DevKitC's own Micro-USB into the host. Its
onboard CP2102 carries the upload, the automatic bootloader reset and the
115200 baud console, and it powers the board while connected. Store the
settings, then move the Micro-USB to the acquired 5 V adapter's tip for bench
use. The onboard bridge drives `RX0/TX0` whenever the board is USB-powered, so
no external TTL adapter is connected to those pins.

The driver settings are 3.76 A peak, 50% standstill current and 3,200
pulses/revolution:

| Switch | SW1 | SW2 | SW3 | SW4 | SW5 | SW6 | SW7 | SW8 |
|---|---|---|---|---|---|---|---|---|
| Position | ON | OFF | OFF | OFF | ON | ON | OFF | ON |

The pedal is a dry contact on 3.3 V, not a motor-power switch. Twist its `COM`
and `NO` conductors together; the external 3.3 kΩ pull-up gives the long bench
lead a firm released state in the welder's electrical environment. Opening the
contact always stops new pulses. The controller also refuses motion at boot
until it has observed the pedal released. The pull-up is one resistor from the
acquired Chanzon 3.3 kΩ pack: a small blue cylinder banded orange, orange,
black, brown, brown. The pedal's WAGO holds GPIO27, one resistor lead and `NO`,
and nothing else; the other lead meets 3V3 in its own WAGO. With the board on
the host's USB and the pedal held, the DevKitC's power LED stays lit and the
console prints `RUN`.

## Stored controls

**The pedal is the whole of the control.** Held, the table turns at the stored
speed; released, it stops. Nothing counts a revolution and nothing takes the
table away from Derek mid-bead — the lap length is a judgement made at
the index mark, watching the puddle, not a number the controller enforces.

The driver holds the motor while the table turns and for ten seconds after a
release. Then it lets go: the motor is cold and the table turns by hand until
the next press, which energises the coils before the first pulse. An `ENA`
left unwired holds the motor whenever the driver has power.

The console reports how far the table has come in degrees, and says so again
when the pedal is released. That readout is Derek's, and is never a
limit.

Connect the ESP32 USB serial console at 115200 baud. Commands are accepted only
while stopped and persist in NVS:

```text
status
speed 8.0
direction cw
direction ccw
dirinvert on
defaults
```

`speed 5` through `speed 15` changes the process window without a pulley,
gearbox or printed-part change.

During dry commissioning, mark the table and verify `direction cw` from above.
If it moves counterclockwise, issue `dirinvert on` once. Wire lead/trail
orientation is set only after this direction convention is true.

## Build and commissioning gates

1. Generate the fixture's printable parts.
2. Print the base, four riser feet, and rotating parts; install heat-set
   inserts, the race ring, sorted balls, the spool, motor tower, carriage,
   motor pads, pulley and belt per the fixture README. Prove a 25.4 mm service
   envelope at both end-cap port positions through the raised base before
   loading a tube.
3. With no tube, run ten revolutions in each direction. The belt must stay
   between both flanges, the race must not bind, and the spool flange must
   remain unloaded.
4. Install the tube and indicate it to the radial/face limits above.
5. Install the copper contact. Meter two complete revolutions without one
   continuity dropout.
6. Time one dry revolution at 5, 8 and 15 mm/s: targets are 77.7, 48.6 and
   25.9 s. Each must be within ±1%; a stall, skipped tooth or audible step loss
   fails the drive.
7. Hold the pedal at boot; the table must remain still. Release, press to
   turn, then unplug one pedal lead; the table must stop.
8. With a paper index mark, hold the pedal through more than one full
   revolution. The table must not stop, pause or change speed as the mark comes
   round, and the console's degrees must agree with the mark within one pass.
9. Run a complete disabled-laser rehearsal with head, wire guide, purge hose,
   work lead in place and Derek in his welding position. Nothing may enter the belt or wrap
   around the tube.

## Per-weld sequence

1. Clamp the base to the bench. Confirm laser disabled and pedal released.
2. Seat the tube's opposite end in the nest. Bring all three tube adjusters to
   light contact and indicate the working end to ≤0.25 mm radial TIR.
3. Seat and tack the end plate per `pressure-vessel.md`; verify ≤0.30 mm face
   TIR. For the first closure, feed back-purge argon through the open held end.
   For the second, connect purge to one completed lower-plate port through the
   raised Ø90 mm passage and leave the other lower port open as the outlet.
4. Clean and engage the copper shoe. Prove uninterrupted continuity for one dry
   revolution.
5. Set the selected speed while stopped. Return the index to the first tack.
   Establish shielding and place the wire on the arriving side of the puddle
   for the verified direction.
6. Hold the head at the qualified angle and standoff, then press and hold the
   pedal. Once rotation is steady, hold the laser trigger for the bead. Carry
   the bead past the first tack by about — judged at the
   index mark, with the console's degrees as a check — and stop there.
7. Release the trigger, then the pedal. A wire that sticks in the puddle is
   snipped, not lasered off: keep the head where it stopped and cut the wire
   between the wire nozzle and the bead, per step 3 of `pressure-vessel.md`.
8. Continue with PT and hydrostatic inspection in `pressure-vessel.md`. Record
   speed, direction, the degrees the console reported at release, and runout
   with the result.

This sequence does not relax laser guarding, eye protection, extraction,
argon-asphyxiation controls or pressure-vessel inspection. Rotation is an
additional bench motion and receives its own pinch-point clearance before the
laser is enabled.

## Regenerate

```bash
tools/run -- hsm-print-build -- //:weld-rotator
~/.platformio/penv/bin/pio test -e native -f test_weld_rotator_policy
~/.platformio/penv/bin/pio run -e weld_rotator
```

## Reference data

Purchased drive data:
- [STEPPERONLINE 23HS30-2804S motor](https://www.omc-stepperonline.com/nema-23-bipolar-1-8deg-1-9nm-269oz-in-2-8a-3-2v-57x57x76mm-4-wires-23hs30-2804s)
- [STEPPERONLINE DM542T V4.0 manual](https://www.omc-stepperonline.com/download/DM542T_V4.0.pdf)
