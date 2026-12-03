# Cap-weld tube rotator

The rotator holds carbonator tubes for cap welding. Its revised insert walls
and rail stations require a physical assembly trial.

Printed M5 threaded passages use the shared Ø5.2 mm fit selected in the
[M5 sample comparison](https://github.com/derekbreden/homesodamachine/blob/6e2695bee227cf6ad5ea6089fb934eba0f8d47ec/hardware/print-tests/m5-seam-bearing/physical-result.json).
The [native host reading](m5-pass-fit-reading.json) retains its identified M5 passage scope.
The [fastener reading](fastener-fit-reading.json) binds the current rail access and shoe clearances.
The [2026-12-02 bench record](physical-observations-2026-12-02.json) logs the bench continuity failure (`C045`), the received endcap seam feeler-gauge readings (`C046`), and X1 Pro `AS-12` nozzle alignment (`C047`).

PET-GF fixture that stands a 5-inch 316L carbonator tube vertically and turns
it under the hand-held laser-weld head. The stationary structure is a
 × × mm base, four
 mm riser feet, and a separate motor tower. The feet
leave the already-welded lower plate's two ports reachable from below. The
rotating structure is a large ball-race turntable, an integral
-tooth HTD-5M pulley, and a replaceable tube nest.

The purchased 550-5M-15 belt runs from that pulley to the purchased
-tooth 6.35 mm-bore motor pulley. The reduction is
, and the belt sets a nominal shaft centre distance of
 mm. The motor carriage's slots begin one millimetre inside
that point and run seven millimetres outward, so belt tension is an assembly
adjustment and never a reprint.

## Printed parts

| File | Qty | Function |
|---|---:|---|
| `weld-rotator-base.stl` | 1 | Stationary bed, lower bearing race, bench-clamp holes, motor-tower and ground-tower inserts |
| `weld-rotator-base-foot.stl` | 4 | Raises the base above the bench without obstructing the lower-port service path |
| `weld-rotator-motor-tower.stl` | 1 | Two rails and a rear wall outside the belt's swept path; carries the carriage on four M3 inserts |
| `weld-rotator-motor-carriage.stl` | 1 | Sliding pilot skin, flange-bolt stations and clamp walls for the purchased 23HS30-2804S motor |
| `weld-rotator-motor-clamp-pad.stl` | 2 | Load-spreading pads for the carriage's four M3 side screws |
| `weld-rotator-ground-tower.stl` | 1 | Bolt-on rigid brush housing with 45-degree dovetail channel, rear spring sockets, retract bore, unobstructed M5 base wells, and stationary rear copper clamp-tab pocket |
| `weld-rotator-ground-arm.stl` | 1 | Guided spring-loaded brush carriage that carries the copper shoe, two 6 × 30 mm compression springs, and the rear M3 × 20 retract/stop insert |
| `weld-rotator-turntable-90t.stl` | 1 | Moving disk, 90T pulley, nest register, purge bore; flat underside carries the race ring and spool |
| `weld-rotator-race-ring.stl` | 1 | Upper bearing race, printed groove-up and screwed groove-down to the turntable |
| `weld-rotator-spool.stl` | 1 | Hub and lift-catch flange, inserted through the base and screwed up into the turntable |
| `weld-rotator-ball-cage.stl` | 1 | Spaces the stock Ø mm PP balls |
| `weld-rotator-tube-nest.stl` | 1 | Replaceable dual-surface register for the 5-inch tube end |
| `weld-rotator-ground-shoe.step` | 1 C110 | × × mm stationary contact: one crosscut from the acquired nominal 1/4 × 2 inch bar, with the stock width stood vertically |
| `weld-rotator-assembly.step` | — | Reference assembly with tube, balls, belt, motor, and 20T pulley proxies |
The STLs retain each part's authored print frame. Each has a sibling STEP and
fine model; the assembly pairs its fine model with a separate display surface.

All thirteen printable shapes are PET-GF. The base is deliberately a single
large print: the mm race and the motor-tower mounting
stations read the same uninterrupted bed plane, so no bolted base seam can
become angular runout.

## The moving datum

The tube end lands in one annular pocket:

- a Ø × mm ID pilot, with
  mm nominal radial clearance;
- a Ø outer guide, with
  mm nominal radial clearance;
- three radial M3 × 25 adjusters through heat-set inserts in the outer collar,
  with their tips bearing directly on the tube OD.

The ID pilot is shorter than the welded plate's mm recess, so
the same nest accepts a bare tube end or the already-welded first end. The
outer guide starts the tube without forcing its ovality round. The three
direct-contact screws then take up clearance and provide the indicator
adjustment. Bring each tip only to contact; the screws locate the tube and do
not supply forming or clamp force to its 0.065-inch wall.

A Ø mm passage continues through the nest, turntable,
spool, and base. It clears a 25.4 mm service envelope around either recessed
end-cap port, and the four feet leave mm below the base.
For the second closure, attach the purge hose to one lower port before loading
the vessel, route it through this passage, and leave the other lower port open
as the purge vent.

The nest is the only tube-size-specific printed part. A Ø
annular register centres it on the turntable and three M3 screws retain it.
The socket keeps mm of straight engagement,
then closes through two 45-degree annular roofs rather than a broad horizontal
ceiling; mm of solid cap remains above their ridge. A fit
correction or a later tube size therefore costs one mm part,
not the base, bearing, pulley, or motor mount. The tube-adjuster screws ride on
the turntable, so any screw is brought to an open side of the fixture by
jogging the table before it is adjusted.

Each nest retainer is driven from above. Its Ø mm
straight access well passes through the ID pilot to the recessed head seat in
the mm base.

Each tube adjuster enters from the collar's outside face through a regular M3
heat-set-insert bore. A continuous
Ø mm passage runs from the insert to the tube guide;
the screw tip is the tube contact. The adjuster stations are staggered between
the nest-retainer wells and bear against the tube over the ID pilot.

## Bearing

The turntable runs on of the acquired 10 mm polypropylene
balls. Their centres lie on a mm circle, spaced
 mm apart in a 2 mm cage. Matching toroidal grooves
receive the balls from above and below. Both grooves are printed as top faces:
the lower one is in the base, and the upper one is in a separate
 mm race ring that is printed groove-up and then screwed
groove-down to the turntable's flat underside with three flush M3 × 8 screws.
The ball's running contact is therefore a first-layer flat in both directions,
never a bridged or supported ceiling.

The wide race carries the 2.01 kg finished vessel without asking the centre
hub to locate the axis. The spool — a Ø112 hub with a Ø124 flange — enters the
base's Ø114 bore from below and three M3 × 25 screws draw it up against the
platter. Its flange rim sits inside the base's Ø × 6 mm
recess, 1 mm below the base shoulder, so it catches lift without carrying
running load, and its Ø90 bore continues the purge/service passage.

## Belt plane and drive

The purchased 20T pulley is 20 mm long with Ø35 flanges and no boss, and the
motor shaft is 21 mm. The pulley is gauged mm away
from the front face of the motor's 1.6 mm-long Ø38.1 pilot. With the motor face
at mm, the pulley's 16 mm land runs from
 to mm above the base bottom and is centred
in the printed 90T tooth zone. The pulley's outer face stands
 mm beyond the nominal shaft end; the shaft end is
not its assembly datum. Nothing stands between the motor face and the belt
except the carriage's mm skin. The skin's Ø38.6 hole registers
the face pilot and lets the Ø35 pulley flanges pass. Even the complete 16 mm
land envelope clears the skin by mm; the centred
15 mm belt has another 0.5 mm.

The tower is two rails outside the belt's spans and a rear wall behind the
pulley's wrap, on the base's four M5 stations. Its rail feet seat the M5
heads at the same depth as the ground tower's; above the belt's height the
rails narrow away from the spans. The carriage's arms follow the belt's swept
path with 2 mm of clearance across the whole 8 mm tension travel and land on
the rail tops, retained by the common M3 screws through slots. The wider rails
and arms leave a straight driver path beside the insert walls. Side-wall screws
and pads clamp the motor frame; the face pilot in the skin, not the pads, takes
the belt tension. Two M5 × countersunk screws come
up through the arms and the rear pair of the motor's 47.14 mm flange square
into M5 square nuts in its open corner channels, and hold it down. Their heads
sit flush in the arms' underside. Each verified mm
head sits in a mm 90-degree recess. The front pair
of flange holes stays open: the belt's swept path crosses it at full tension.

The 90T pulley is integral to the turntable. Its 5 mm angular pitch and 2.15 mm
groove depth match the HTD-5M belt; the printed groove is a clearance
trapezoid, mm wide at the tip circle, that accepts the
belt tooth's 3.05 mm root and absorbs the pitch error a printed 142 mm pulley
accumulates over its 45 engaged teeth. It is not a metrology transfer
standard. The installed 20T pulley has
 of wrap, just over seven engaged teeth. That is ample for
bearing drag and the vessel's inertia; it is intentionally not a wire-stick
lock. If filler wire catches, release the deadman pedal and let the belt/motor
yield instead of using the fixture as a rigid puller.

## Fasteners and stock

- 36 × 10 mm PP bearing balls.
- 1 × ESP32-DevKitC-32E, 1 × ESP32 screw-terminal breakout, and 1 ×
  ULN2803A module for the controller.
- The acquired 5 V / 3 A 11-tip adapter with its Micro-USB tip for bench
  power, and the Micro-USB data cable already used to flash the project's
  other DevKitC boards for upload and the stopped serial console.
- Acquired 22 AWG wire, ferrules, 1/4-inch braided sleeve, and heat-shrink for
  the pedal and low-voltage control harness, plus one acquired 3.3 kΩ resistor
  for the pedal input's external pull-up.
- 6 × ruthex M5 × 9.5 inserts in the base: 4 × M5 × 10 SHCS for the motor
  tower and 2 × acquired SVLING M5 × 60 SHCS ([`B0GHNHFYJN`](https://www.amazon.com/dp/B0GHNHFYJN))
  through the ground tower's lower column into the base's two existing M5
  inserts (optional 1 mm M5 flat washers [`B009OK27FI`](https://www.amazon.com/dp/B009OK27FI)).
- 2 × M5 × countersunk screws through the motor's
  own flange holes, each into an M5 square nut in the motor's corner channel.
- Regular ruthex M3 inserts. Screws from acquired stock: 8 × M3 × 25
  base-foot retainers, 3 × M3 × 25 spool screws, 3 × M3 × 8 race-ring screws,
  common M3 screws for the carriage and motor pads,
  common M3 nest retainers, 3 × M3 × 25 tube
  adjusters, 1 × M3 × 12 ground-shoe side-clamp screw into the brush carriage's
  clamp-jaw insert, 1 × M3 × 20 captive stop/retract screw through the ground
  tower's rear wall into the brush carriage's rear insert (optional Ø7 × 0.5 mm
  or Ø9 × 0.8 mm M3 washer under the head), and 1 × M3 × 20 rear clamp-tab
  screw into the ground tower's rear lug insert.
- Two uxcell 6 mm OD × 30 mm free-length 304 stainless compression springs in
  the brush carriage's Ø7.0 mm bores (acquired 0.6 mm wire
  [`B076LRZHP5`](https://www.amazon.com/dp/B076LRZHP5) for ~10 N pair preload,
  or acquired 0.8 mm wire [`B0C33FQDB6`](https://www.amazon.com/dp/B0C33FQDB6)
  for ~25 N pair preload — interchangeable in the same pockets) and a limp
  ~60–80 mm jumper of acquired 18 AWG silicone stranded wire
  ([`B07HGTKQ89`](https://www.amazon.com/dp/B07HGTKQ89)) bridging the sliding
  copper shoe to the stationary rear copper clamp tab.
- Three hex drivers cover the whole fixture: **2.5 mm** for every M3, **4 mm**
  for the four M5 × 10 motor-tower SHCS and two M5 × 60 ground-tower SHCS, and **3 mm** for the two M5 ×
  countersunk motor screws, which are DIN 7991 and
  do not share the SHCS socket. The nest retainers are the one station a
  1/4-inch hex bit body does not reach: its Ø mm
  well is narrower than the 6.35 mm bit stock, so those three take a
  slim-shank bit or a plain L-key.
- The C110 shoe comes from the acquired
  [YTKavq 1/4 × 2 × 12 inch bar](https://www.amazon.com/dp/B0DR2PX6TT), the
  same stock recorded in `hardware/ledger/purchases.md`. If that shop bar is
  unavailable or must remain whole, the compact Prime replacement is the
  [SZLIZHUO 1/4 × 2 × 4 inch C110 bar](https://www.amazon.com/dp/B0FSKZW9DB).
  Crosscut one
  mm slice and stand the bar's uncut
  mm mill width vertically: the result is the required
  × ×
  mm shoe. Cut a second short tab (6 × 25 × ~45 mm) from the same bar for the
  stationary rear clamp pocket on the ground tower. Put the 1/4-inch edge on
  the BA4555 table so
  the 2-inch face stands vertically; the installed 24 TPI M42 blade then has
  about six teeth in the 6 mm cut width. Run the saw at its 125 FPM low setting
  with a light downfeed and let the gullets clear. The factory broad face, not
  the saw cut, is the tube contact. No copper hole or thread is made.
- The NEMA 23 + DM542T kit, 24 V supply, foot pedal, 20T pulley, 550 mm
  belt, and test indicator.

## Print

Material: Polymaker Fiberon PET-GF15, dried and printed with the project's PET-GF
profile through the 0.4 mm nozzle.

This rig is what set that profile's first layer. Its two large parts are the ones in
the tree whose first layer is a single unbroken circle metres long — the
 mm ball race round the base and the 90T pulley round the
turntable — so a point on that loop cools for a full lap before the nozzle returns to
it. Two plates failed there in the first layer or two, while the front-top, the pump
cartridge and the display covers came off the same profile clean. The profile lays its
first layer at the print's own 280 °C and stands the nozzle at a +0.17 mm z-trim
([`/hardware/printed-parts/z-trim.md`](/hardware/printed-parts/z-trim.md)). Both of these
plates are worth watching through their first two layers rather than left alone.

- Base: bottom face on the bed, 6 walls, 6 top/bottom layers, 25% gyroid. Do
  not use a brim inside the race.
- Base feet: broad face on the bed, 5 walls, 40% gyroid. Keep both vertical
  screw bores clear.
- Turntable: flat underside on the bed, pulley and nest pedestal upward, 6
  walls, 30% gyroid. Nothing on it needs support; disable support so none
  lands in the pulley grooves or the insert pockets.
- Race ring: flat back on the bed, groove upward, 100% infill. Deburr the
  groove with a plastic scraper only. Abrasive changes its radius and becomes
  axial runout.
- Spool: flange on the bed, hub upward, 5 walls, 30% gyroid.
- Motor tower: on its feet, rails upward. The four M5 access holes and the
  four rail insert pockets print as vertical bores.
- Motor carriage: broad arm underside on the bed, skin and clamp walls upward;
  the pilot and four rail slots print vertically. Enable build-plate-only tree
  support beneath the two belt-clearance roof faces. Each is fully open from
  below and begins 5.15 mm above the bed; preserving them keeps the Ø38.6 pilot
  ring continuous so it, rather than the mounting screws, carries belt
  tension. The two 90-degree flange countersinks rise from the bed face and
  need no support. Motor clamp pads: print on either 48 × 12 mm face; keep the
  screw-tip sockets clean.
- Ground tower: print flat on its −t side face as exported (6 walls, 40% gyroid,
  support disabled). Every horizontal bore carries a steep support-free teardrop
  roof, the 45-degree dovetail channel opens upward, the rear clamp-tab pocket
  closes through a 45-degree V-roof, and its M3 insert bore prints vertically.
- Ground arm (brush carriage): print flat on its bottom face as exported
  (6 walls, 40% gyroid or 100% infill, support disabled). Its dovetail
  shoulders, full-width copper shelf, and horizontal spring, retract, and
  shoe-clamp teardrop bores print support-free.
- Nest: 0.20 mm layer, 6 walls, 100% infill, on its register face. Keep the
  three radial stepped adjuster passages clear. The annular register socket's
  opposed 45-degree roofs print without support.
- Cage: flat.

Deburr the base race with a plastic scraper only, for the same reason as the
ring.

## Assembly

1. Heat-set six M5 tower inserts in the base. Heat-set M3 inserts: three nest
   inserts down from the turntable's register face; three spool and three
   race-ring inserts up from the turntable's flat underside; three tube-adjuster
   inserts inward from the nest collar's outside face; one in the ground tower's
   rear clamp-tab lug (+t face); two in the ground brush carriage (one centered
   in the rear face between the two spring bores, one inward from the shoe clamp
   jaw's outside face);
   four inward from the carriage's two
   outside walls; four downward into the tower's rail tops; and two downward
   from the top of each base foot.
2. Fasten the four feet from the base top with eight flush M3 × 25 screws. Set
   the fixture on its feet and pass a 25.4 mm test cylinder through both lower
   port positions in the Ø90 mm service opening; neither the base nor spool
   may obstruct it.
3. Screw the race ring to the turntable's underside, groove down, with three
   flush M3 × 8 screws. Check that no screw head stands proud of the ring's
   groove face.
4. Place the base flat. Lay the cage in the lower race and load 36 sorted 10 mm
   balls. Reject any ball that differs visibly or by more than 0.05 mm from the
   median diameter.
5. Lower the turntable onto the balls. From below, pass the spool up through
   the base's Ø114 bore and drive three M3 × 25 screws through its flange into
   the platter. The flange rim stays 1 mm below the base shoulder and nothing
   projects below the base.
6. Bolt the motor tower to its four M5 stations with a 4 mm hex key down the
   access holes. The carriage stays off the tower until the motor is on it.
7. Measure the pulley's actual overall length. Slide it onto the shaft until
   the distance from the front face of the motor's Ø38.1 pilot to the pulley's
   outer face is that length plus mm; a 0.25 mm /
   0.010 inch feeler blade between the motor-side flange and pilot sets the
   same gap. Clock one set screw onto the D-flat, tighten it, then tighten the
   second screw against the round. Withdraw the feeler and spin the pulley by
   hand to verify an air gap to the stationary pilot.
8. Bolt the motor to the carriage on the bench, before either meets the tower:
   the tower's rear wall stands under the two countersinks and no driver
   reaches them once the arms are on the rails. Set the carriage skin-up on
   blocks about 25 mm tall, so the pulley hangs clear of the bench by the
   mm it projects below the arms. Lower the
   23HS30-2804S face-down: the pulley passes the Ø38.6 hole and the Ø38.1
   pilot seats in the skin. Pass two M5 ×
   countersunk screws up through the arms and the rear flange holes, drop an
   M5 square nut into the motor's open corner channel over each, and pull them
   down evenly. Confirm both mm heads sit flush
   inside their mm recesses.
   Slide one pad down each Y side and advance the common M3 side screws
   evenly until the frame cannot rock.
9. Hang the belt on the 90T pulley and hold the free bight open. Lower the
   carriage and motor as one piece: the 20T pulley enters the bight and the
   arms land on the rail tops. Start the common M3 screws through the carriage
   slots at the inboard end; leave them loose.
10. Slide the complete carriage outward until the long belt span twists about
   90 degrees with finger pressure, then tighten the four carriage screws.
11. Seat the nest on its register and drive three M3 ×
   retainers straight down through its access
   wells. They engage the turntable inserts by
   mm. Thread the three M3 × 25 tube adjusters
   into their radial inserts, then back every tip fully clear of the OD guide
   before loading a tube.
12. Run the turntable dry for ten revolutions, clean the race, and re-check
    belt tracking before loading a tube.
13. Bolt the ground tower onto the base's two existing M5 stations with two
    M5 × 60 SHCS (`B0GHNHFYJN`) straight down the shallow top-deck access wells
    (4 mm hex bit on the HOTO PixelDrive). Drop
    two 6 × 30 mm stainless compression springs into the brush carriage's rear
    pockets, slide the carriage into the tower's 45-degree dovetail channel so
    the spring tails land in the 2 mm rear locating sockets, and thread one
    M3 × 20 screw through the tower's rear wall into the carriage's rear insert.
    Tighten that rear screw to retract the carriage up to 4.5 mm clear while
    loading or indicating a tube; back it out once the tube is seated so the
    head floats ~3.5 mm proud behind the tower and the springs drive the shoe
    freely against the tube. Slide the 6 × 25 × 50 mm C110 shoe onto the
    carriage shelf with one factory broad face toward the tube and clamp it
    with the M3 × 12 side screw, pinching one stripped end of the ~60–80 mm
    18 AWG silicone jumper tightly against the copper. Seat the stationary rear
    C110 clamp tab in the tower's rear pocket and clamp it and the jumper's
    other stripped end with the rear M3 × 20 screw. Nothing is drilled or tapped
    in the copper.

## Continuous work contact

Clamp the X1 Pro work lead to the stationary rear C110 clamp tab behind the
ground tower, not to the sliding shoe, the tube, or the PP bearing. That keeps
work-clamp weight and cable pull completely off the brush mechanism. The two
6 × 30 mm compression springs (21 mm nominal working length, 9 mm preload) drive
the guided brush carriage radially so the stationary C110 shoe wipes the tube OD
cleanly through runout, bridged to the rear clamp tab by the limp 18 AWG
silicone jumper. Scuff only that contact stripe and the copper face immediately
before welding. With the welder disabled, meter continuity from the rear clamp
tab to the tube while the pedal turns two complete revolutions. Any blink is a
stop condition: clean the faces (or swap the 0.6 mm-wire springs for the
0.8 mm-wire pair) before enabling the laser.

## Indicating the tube

Drop the tube into the nest until its cut rim seats. Bring all three tube
adjusters to light contact, then advance them in small equal increments. Put
the test indicator on the tube OD close to the working end and adjust the three
screws until radial runout is at or below 0.25 mm TIR. Seat the indicator's
magnetic base on the exposed stationary steel lamination face of the NEMA 23;
it will not hold correctly on the PET-GF base or the 316L tube. Lock both arm
joints and shake-test the base before turning. Read the end-cap face separately;
face runout at the weld circle must be at or below 0.30 mm TIR.

The tube's working rim sits well above the printed brush box (see `numbers.rs`
for exact elevations), keeping bare stainless steel between the closure weld
and the PET-GF structure.

## Control

`firmware/src_weld_rotator/` runs on an acquired ESP32-DevKitC-32E. The foot
pedal is a 3.3 V deadman input. The ESP32 drives DM542T PUL, DIR and ENA through
an acquired ULN2803A module with the driver's logic selector set to 5 V. The
acquired 5 V adapter and its Micro-USB tip power the ESP32/logic side on the
bench; the 24 V brick powers only the DM542T and motor. Flashing and the
stopped-only setup console use the DevKitC's own Micro-USB from the host.

The pedal is the whole of the control: held, the table turns at the stored
speed, 8 mm/s bead travel by default; released, it stops. Nothing counts a lap
and nothing stops the table on its own; the console reports degrees turned as
a readout. `speed 5` through `speed 15` changes the stored travel-speed
setpoint without changing any mechanical part, and `direction cw` or
`direction ccw` the stored direction viewed from above. The driver holds the
motor only while the table turns and for ten seconds after a release.

## Regenerate

```bash
tools/run -- cargo run --release --manifest-path tools/hsm/weld-rotator/Cargo.toml
```

## Reference data

Purchased motor dimensions and winding data:
- [STEPPERONLINE 23HS30-2804S](https://www.omc-stepperonline.com/nema-23-bipolar-1-8deg-1-9nm-269oz-in-2-8a-3-2v-57x57x76mm-4-wires-23hs30-2804s)
