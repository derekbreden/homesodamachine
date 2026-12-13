# Bambu printers

Mark1 and Mark2 are Bambu Lab H2C printers. Their names identify the individual machines.
Mark1 retains `H2C` as its local connection key.

Use [Printing the Machine](../hardware/printing-the-machine/README.md) for what each
plastic and these printers have taught, print by print. Its index links the part and
filament recipes.

## Status and chamber lights

`hsm-printer` reads the printer names, hosts and access codes from
`~/.config/h2c-gc/run.sh`. It matches each code to its serial in Bambu Studio's saved
configuration. Credentials stay outside the repository and command output.

```sh
hsm-printer status
hsm-printer status H2C
hsm-printer light Mark2 on
```

The light command takes `on` or `off`, and `--node chamber_light2` selects the second
chamber light. It verifies both the command acknowledgment and the reported light state.
Chamber illumination supports the printer's camera-based detection during a print.

[Print-process recordings](bambu-recordings.md) covers automatic chamber video
and compact playback archived in iCloud Drive.

## AI monitoring

Both H2Cs keep every supported AI camera monitor **on at `high` sensitivity** —
with one standing exception: **Mark2 keeps `nozzle_clumping` (`clump_detector`)
at `low`** until Mark2's left hotend/nozzle replacement is confirmed (set on
2026-12-13 after clumping detection kept false-firing on Mark2 even at `medium`,
so prints finish reliably even if the nozzle swap has not happened yet; see the
[Canon C058 macro nozzle diagnosis](../hardware/printed-parts/enclosure/enclosure/prints/2026-12-13-back-top-brim-mark2/ai-alert-nozzle-clumping-c058.json),
which measured a baked-on ~6.1–6.2 mm PET-GF15 crust skirt around the left cone
and silicone sock lip vs ~2.8 mm on the clean right cone). Leave Mark2's
`nozzle_clumping` at `low` until Derek or an agent confirms the new hotend and
sock are installed; keep spaghetti detection (`spaghetti_detector`), air
printing (`airprint_detector`), purge chute pile-up (`pileup_detector`),
first-layer inspection (`first_layer_inspector`), build-plate marker detection
(`buildplate_marker_detector`), build-plate alignment (`plate_offset_switch`),
and every detector on Mark1 at `high`.

```sh
hsm-printer ai
hsm-printer ai Mark2 high
hsm-printer ai all high
```

`hsm-printer status` and `hsm-printer ai` decode `xcam.cfg`, `cfg`, `fun` and
`fun2` from LAN MQTT telemetry into `ai_monitoring`, including `full_throttle`
and `not_at_full_throttle` (treating `nozzle_clumping: low` as the standing
target on Mark2 until its nozzle replacement is confirmed). `hsm-printer ai
<printer> high` sets every supported monitor to its standing target (`high`, and
`low` for `clump_detector` on Mark2) via `xcam_control_set` and verifies the
updated bitmask from a fresh `pushall` report. `hsm-printer send` and
`hsm-printer print` print a preflight warning whenever any supported monitor
differs from its standing target, and record `ai_monitoring` in the launch
receipt.

Treat every AI firing as a diagnostic signal, never an annoyance to silence:

1. **Do not lower sensitivity or switch a detector off** when an alert fires and
   the plate looks fine at a glance. Keep every monitor at on / `high`.
2. **Capture the evidence while paused:** record the alert type, layer number
   and HMS/error state from `hsm-printer status`, take a close photo of the
   nozzle tip and suspect area if paused, and pull the corresponding `/ipcam`
   segment (1 fps compact playback in `Bambu-recordings`, full 30 fps segment
   on the printer under `/ipcam`).
3. **Diagnose what the camera saw and fix the cause:** separate an early
   physical failure (edge lift, curling beads on the nozzle, ooze on arrival,
   wobbling support tips, unseasoned or contaminated plate zone) from a
   repeatable visual trigger (glare on dark PET-GF, seam wisps, support
   geometry) and resolve it in the slice, plate preparation, chamber lighting
   or part geometry.

The [Mark 1 job 1514896109 failure record](../hardware/printed-parts/enclosure/rear-equipment-caps/prints/2026-12-02-production-accessories-full-coupon8-mark1/physical-result.json)
records a first-layer front-row detachment that climbed onto the left hotend
while `clump_detector` was off and `spaghetti_detector` was on `low`, damaging
Mark 1's left hotend heating assembly.

## Maintenance

The [H2C maintenance log](bambu-maintenance.md) records completed service on
Mark1 and Mark2.

`hsm-printer status` reads active HMS alerts, which can include maintenance
reminders. Full LAN MQTT status reports also contain packed `print.care`
counters whose units are unverified.

On the printer touchscreen, **Settings → Toolbox** shows maintenance progress
under **XYZ Axis Cleaning** and **Lead Screws Lubrication**. Each has a
**Complete** button to acknowledge service. [H2C screen operation guide](https://wiki.bambulab.com/en/h2c/manual/screen-operation#h-6-toolbox)

## What ready looks like from software

Derek's request to start a print on a printer confirms that its bed is clear.
Proceed without a separate bed-clear question. Check the printer's current job,
material and nozzle mapping, print errors, AI monitoring state, and
shared-circuit startup spacing.

`status` reports the job state and task number (`job_id`) and, for each machine, its two
external spools and every nozzle it knows.

- `gcode_state` is the state of the last job until the next one starts. `FINISH` and
  `FAILED` (a cancelled print) are both idle: the machine takes a job and the send dialog
  offers it. `PREPARE`, `RUNNING` and `PAUSE` are busy, and Send is disabled.
- `external_spools` are the MQTT `vir_slot` trays: `254` is the left external spool and
  `255` the right. Read both `type` and `colour` when present and verify the physical
  material from Derek's loading report. PET-GF reads PET-CF in the printer. Loading
  changes between jobs: on 2026-10-04 Mark2 carries white PET-GF on the left (`FFFFFF`)
  and blue PET-GF on the right (`46A8F9`). A slice's filament colours are the reported
  colours, because the sender compares each active nozzle's type and colour with its spool.
- `nozzles` lists every nozzle the machine knows, racked or mounted; `nozzle_type` names
  one of them, not the printing head. The send dialog checks the sliced diameter against
  the head and shows a mismatch on the filament tile.

An unresolved filament tile can read `? ?` or `? R`. The sender identifies
its nozzle column, opens that tile and reads the visible **External → Ext
<type>** choice using macOS Vision. The popover can open above, below or beside
the card; its location differs between the left and right nozzle. The sender
uses the captured choice's position and verifies the resulting external-spool
tile in the same nozzle column. Missing or ambiguous choices stop the operation.
Window resizing and fullscreen are not part of filament selection.
Mark1's dialog opened with the left tile unresolved both times it was opened for the
[2026-11-20 aft-snap coupon](https://github.com/derekbreden/homesodamachine/blob/62ee60e57a37209f04aed1586ca333b5fc9a9c97/hardware/print-tests/reservoir-a-aft-snaps/prints/2026-11-20-mark1/launch.json),
whose sliced type and colour matched the spool; Mark2's send the same day mapped by itself.

## Placement on unseasoned plates

Keep deposited model, support and brim beads **at least 20 mm inside the usable
bed boundary** when its outer regions have not been seasoned. Center small test
plates and aim for **80 mm** where the complete comparison fits. Choose the
inset for the part and occupied footprint; keep calibration conditions together.
Verify the emitted bead envelope, including bead width and arc extrema, before
sending. CAD containment alone does not establish adhesion.

For TPU and ASA Aero, keep multiple objects close together to shorten travel
between extrusion stops and starts, while retaining clearance between their
native model/support/brim beads. Derek reports increasing problems with greater
object separation on these filaments. The
[TPU liner observation](https://github.com/derekbreden/homesodamachine/blob/eca139d1b8d5b45c1e6e73a818144b5683fae003/hardware/printed-parts/fixtures/tube-insertion/prints/2026-10-12-tpu-liners-mark1/failure.json)
records a fallen liner; the
[compact retry](../hardware/printed-parts/fixtures/tube-insertion/prints/2026-10-12-tpu-liners-close-z000-mark1/README.md)
uses a 2 mm model gap. The effect of spacing on failure risk is unmeasured.

The [liner wall-start observation](https://github.com/derekbreden/homesodamachine/blob/eca139d1b8d5b45c1e6e73a818144b5683fae003/hardware/printed-parts/fixtures/tube-insertion/prints/2026-10-12-liners-d775-mark1/wall-start-observation.json)
records intermittent projecting strands appearing on arrival from the other
object as a wall starts. Derek identifies the second object's end on layer N
to the first object's start on layer N+1 as the transition of concern.
The record does not establish an outward departure pulling the reported strand.
The [two-elbow travel review](https://github.com/derekbreden/homesodamachine/blob/8112a4e02c43f6f9d145bab5348a53ffa6eae24d/future/pump-elbow-exploration/prints/2026-10-14-compact-two-siraya85a-overhang10-engineering-z000-mark1/travel-review.json)
distinguishes that return from transfers within a layer, including the
firmware timelapse detour. A path above wall material alone does not establish
that ooze contacts it or becomes buried.

Mark2's [edge-adhesion report](https://github.com/derekbreden/homesodamachine/blob/2fe626524a2af57d1b057789d2359bd71bab89c9/hardware/printed-parts/enclosure/enclosure/support-bottom-gap/mark2-v2/physical-result.json)
records poor first layers near unseasoned edges. The
[centered fit trial](https://github.com/derekbreden/homesodamachine/blob/2fe626524a2af57d1b057789d2359bd71bab89c9/hardware/printed-parts/enclosure/enclosure/magnet-retention/fit-coupons/centered-trial-v4/README.md)
uses at least 86.7 mm of full-bead edge clearance. The
[reservoir comparison placement record](https://github.com/derekbreden/homesodamachine/blob/eca139d1b8d5b45c1e6e73a818144b5683fae003/hardware/printed-parts/cold-core/reservoir/ironing-study/prints/2026-10-06-mark2/physical-result.json)
records Derek's requirement to move that complete test plate toward the center.

## Mark1 clear PETG spool order

Use up the **most depleted suitable spool first**, then progress toward fuller
spools. Remaining quantity is not a launch condition; no weighing is required.

Mark1's AMS 2 Pro A feeds the fixed **left 0.8 mm Standard-flow** hotend.
**A1 and A2 are empty**. A3/A4 carry Bambu PETG Translucent Clear (`GFG01`, transparent
`00000000`). At the October 26 lid-pair preflight, A1 and A2 report empty, **A3 reports
73%** and A4 reports 100%. The
[current left/right open-port lids](../hardware/printed-parts/cold-core/reservoir/prints/2026-10-26-mark1-lids-flush-grips-no-supports/README.md)
start on **A3**, with Auto Refill visible, as **task 1379263645**. The preceding
right reservoir, task 1378532609, completed 833/833. Refresh actual depletion
before selecting later starting slots.

AMS unit `0` addresses A1–A4 as trays `0`–`3`. **AMS filament backup is On**,
freshly checked in Mark1's AMS Settings. A specific automatic backup priority
sequence is unverified; apply depletion preference when choosing a replacement
or the next starting slot. Use each spool fully and refresh actual depletion
before later launches.

## Mark2 clear PETG spool order

Mark2's current AMS A load is Bambu PETG Translucent Clear (`GFG01`, transparent
`00000000`) in **A4, A3 and A1**; A2 is empty. The preferred consumption order is
**A4 → A3 → A1**, as specified by Derek. Use depletion as the basis for future choices when fresh remaining-material information is available. Start this group on A4
and use A3 before A1 when selecting a replacement or the next spool. Use each
spool fully; remaining quantity is not a launch condition.

The AMS telemetry addresses are unit `0`, tray `3` for A4, tray `2` for A3 and
tray `0` for A1. AMS Auto-Refill is enabled. Bambu Connect's send dialog selects
the starting slot but does not display a backup sequence or priority editor.
Automatic **A4 → A3 → A1** priority is unverified; apply the preferred order when
selecting a replacement or a later job's starting slot.
The current left hotend is **0.8 mm Standard-flow**, confirmed
by Derek for the [reservoir ironing comparison](https://github.com/derekbreden/homesodamachine/blob/2fe626524a2af57d1b057789d2359bd71bab89c9/hardware/printed-parts/cold-core/reservoir/ironing-study/README.md).

That comparison expects Mark2's **+0.04 mm user Z trim** over stock plate
compensation. Its verified native G-code clears the trim with `G29.1 Z0` and
then emits **`G29.1 Z0.02`** on textured PEI with the 0.8 mm nozzle.

## Z trim

Each first-layer trim belongs to its recorded part, printer, material, nozzle and plate.
The printer preset's start G-code carries it. When a job name includes a trim, that is
the requested value above the plate's stock compensation.

For PET-GF on textured PEI through the enclosure hotend, both printers use `textured_pei_z_trim`
when every part on the plate is listed for its large contact area on the print bed.
The funnel frame is on that list. Other jobs on that setup use the printer's `z_trim_mm`.
[`pieces.json`](../hardware/printed-parts/enclosure/trial-preparation/pieces.json) owns the settings.

The other textured-plate nozzle setups have their own recipes.

| printer | nozzle | requested | emitted on Textured PEI | preset on current jobs |
| --- | --- | --- | --- | --- |
| Mark2 | 0.8 mm | +0.04 mm | `G29.1 Z0.02` | `Bambu Lab H2C 0.8 Standard +0.04 Z trim` |
| Mark1, clear PETG reservoir | 0.8 mm | 0.00 mm | `G29.1 Z-0.02` | `Bambu Lab H2C 0.8 Standard PETG zero Z trim` |

PET-GF on the glued Engineering Plate takes the printer's `engineering_plate_z_trim_mm`,
added over Bambu's other-plate compensation.

The [Engineering Plate clear-PETG reservoir retry](https://github.com/derekbreden/homesodamachine/blob/eca139d1b8d5b45c1e6e73a818144b5683fae003/hardware/printed-parts/cold-core/reservoir/prints/2026-10-25-mark1-right-engineering-flow105-overlap30-temp260-right08-z000/README.md)
retains zero added user trim and emits **`G29.1 Z0`** for its plate compensation.
The preceding Textured PEI print emitted **−0.02 mm**, the stock compensation.

The [accepted identification set](../hardware/printed-parts/enclosure/display-cover/prints/2026-11-08-identification-set-mark1-right-z005/physical-result.json)
owns the PETG Engineering Plate settings for its nozzle arrangement. Its filament
hooks apply the right-side clearance while the left retains its baseline, and
clear the trim before tool changes and maintenance. The clear PETG reservoir
keeps its own recorded recipe. Other trim changes require explicit authorization
for their specific print.

The enclosure, faucet and tube-collar preparers read the trim from the print setup and
write it over the trim the shared [`petgf.profile.json`](../hardware/printed-parts/petgf.profile.json)
working profile carries. The fixture preparers and the
lever replica keep each recorded job's own trim in their variant tables and layouts, and
a project or archive named for a trim holds that trim.

Bambu's Textured PEI compensation subtracts 0.02 mm from the requested trim with
the 0.4 and 0.8 mm nozzles above; other plates emit the requested value.
A sliced archive holds `G29.1 Z0` and exactly one trim line; read that line before
sending. [z-trim.md](../hardware/printed-parts/z-trim.md) describes the mechanism.

## Recorded two-nozzle alignment

Mark2's two 0.4 mm hotends use the
[coplanar registration coupon](../hardware/printed-parts/calibration/dual-nozzle-registration/README.md)
to measure residual XY alignment. Record the exact job,
native archive, launch settings, selected X/Y indices, coordinate correction and
validation result. The correction is printer/nozzle-pair specific; keep the CAD
artwork aligned. The measurement state is in `mark2-registration.json` beside
the coupon source: the right nozzle's paths move X −0.50 mm and Y +0.70 mm (native
right `extruder_offset` `0.5x-0.7`), with the raised-artwork nameplate appearance
accepted by the user. The record's `white_correction_mm` names the spool the right
nozzle carried at measurement. The correction follows the nozzle: the
[SODA ring](https://github.com/derekbreden/homesodamachine/blob/c4c14e076dc4b541a01bf724889156f60828bf2b/hardware/printed-parts/enclosure/tee-readiness/full-enclosure-print/native-slice-reviews/2026-10-04-bulkhead-soda-raised-mark2-v1/README.md)
applies it to blue. Residual XY error is unmeasured; the original
Y choice was tentative. Use the native
slice's verified tool-coordinate correction; keep the part geometry nominal.

The coupon uses the usual **Auto** Nozzle Offset Calibration option in Bambu
Connect, as do validation and product prints. The procedure does not depend on
touchscreen-managed high-precision calibration. A replacement hotend or changed
calibration condition requires a new alignment check.

## Power-loss recovery

On 2026-09-25 Derek reported accidentally unplugging both printers by tripping on
their power cord. H2C lost power mid-print, mid-extrusion, and recovered with no
visible defect at the interruption point. The active job was
[front-bottom, task 1279923918](https://github.com/derekbreden/homesodamachine/blob/c4c14e076dc4b541a01bf724889156f60828bf2b/hardware/printed-parts/enclosure/tee-readiness/full-enclosure-print/native-slice-reviews/2026-09-24-enclosure-front-bottom-h2c-v7/README.md).
This is Derek's visual observation of that recovery.

## Extrusion overload after sitting loaded

Derek reports recurring extrusion overloads after the printers sit loaded and idle.
His working recovery sequence for this condition is:

1. Cut the filament at the spool side.
2. Unload through the printer's touchscreen.
3. Pull out the entire cut segment.
4. Reload from the freshly cut spool end, then resume.

The [H2C receiver trial](https://github.com/derekbreden/homesodamachine/blob/c4c14e076dc4b541a01bf724889156f60828bf2b/hardware/printed-parts/enclosure/tee-readiness/full-enclosure-print/native-slice-reviews/2026-09-28-display-receiver-retention-h2c-v2/startup-recovery.json)
records this recovery from extrusion-motor overload 0300-801E. Moisture is Derek's
suspected cause of the recurring idle-time pattern; no moisture measurement or
controlled comparison establishes the cause. A resume is a printer start for the
shared-circuit spacing rule below.

## Purge and wipe

The [H2C purge maintenance job](h2c-purge/README.md) provides a repeatable Connect
archive for the loaded fixed left hardened 0.4 mm nozzle with black PET-GF. It
retains the native homing/material preparation and chute purge/wipe sequence,
contains no part, and ends with heater targets off. Filament-blob ejection is
physically confirmed. The blob can land on the bed: check and clear any loose,
cold blob before the next print. Consider the cycle when loaded PET-GF has been
idle for a while, before printing or another known idle period. There is no fixed
interval or measured prevention of idle-time overload. Use it only with the
documented idle-printer configuration; the package is not a general mid-print
G-code command.

## Work allocation

For one job that can run on either ready printer, prefer the one that has been
idle with suitable filament loaded longer. This compares the period spent both
idle and loaded, not idle time alone. Check material suitability first; PET-GF
is not always loaded in both printers. Use known print/load history rather than
inferring a loading time from current temperature or idle status alone.

Use both printers when Derek has them loaded, cleared and ready and the authorized
parts can be split between them with the correct materials and nozzles. Prepare
separate plates with each machine's established settings and Z trim. Derek prefers
this distribution because leaving a loaded printer idle is associated with his
reported cut-and-refeed recovery; it is not a measured diagnosis of the cause.
Keep the three-minute spacing between starts.

## Shared-circuit startup spacing

H2C and Mark2 share a circuit. Leave **at least 180 seconds between print starts**:
after the first machine accepts its job, wait three minutes before sending or resuming
the other machine. Read both machines after a power interruption; a job already running
does not need another send. Apply the spacing to recovery starts as well.

The interval is Derek's proposed trial based on his previous experience. The sender's
foreground lock serializes app access but does not enforce this interval; keep it by
hand and record both launch times.

The [2026-09-28 startup trial](https://github.com/derekbreden/homesodamachine/blob/c4c14e076dc4b541a01bf724889156f60828bf2b/hardware/printed-parts/enclosure/tee-readiness/full-enclosure-print/native-slice-reviews/2026-09-28-shared-circuit-stagger/README.md)
records Derek's report of repeated breaker trips when both machines start close together,
including during his own manual starts. The two cover-job launch receipts are
54.421746 seconds apart; both machines subsequently report FAILED at layer 0 after
power restoration. Electrical load and the exact trip time were not measured.

## Print submission

Bambu Connect is installed at `/Applications/Bambu Connect.app`, signed in to the account
holding both printers. Its application identifier is `com.bambulab.bambu-connect`.

```sh
hsm-printer print <file.gcode.3mf> Mark2
hsm-printer print <file.gcode.3mf> Mark2 --dry-run
```

`hsm-printer print` imports a separate copy of the reviewed archive, brings Bambu Connect
forward, reads its controls and clicks them with mouse input. Its own Swift input process
is `bambu-ui/main.swift`; the command compiles it into `.cache/printer-control/` as needed.
The filament picker captures only
Bambu Connect’s window using ScreenCaptureKit; macOS Screen Recording access is
required for unresolved mappings. The previous application and pointer are
restored when the transaction ends. Input stops if another application takes focus.

macOS gives these commands the privacy permissions of the application it holds
responsible for the shell that runs them: Codex for a Codex task, Claude Code for a
session in the Claude desktop application, the terminal for a shell opened there.
Claude Code has its own rows in System Settings, apart from Claude's, and they read
`claude` in lower case. That application needs Accessibility for every step and Screen
Recording for the filament picker. A refusal names the application that lacks one as
System Settings lists it. Without Screen Recording the filament tile is left unclicked
and the helper asks macOS for the access. macOS shows its request once for an
application and lists it under Privacy & Security, where Derek switches it on. A shell
started after the switch has the access, with nothing restarted.

macOS can also answer a capture with its own acknowledgement alert for that application,
and the alert takes the front of the screen. On 2026-11-20 it came up at the first
capture after Screen Recording was switched on for `claude`, and at none of the captures
in the dry runs that followed.

The sender checks the archive's embedded G-code checksum, the target printer, each active
nozzle's external spool type and colour, and the standing print options. It supports one
external filament per active nozzle on a single sliced H2C plate. Spool quantity is not a
launch condition.

On a two-nozzle Mark2 plate the dialog's left tile reads `Ext PET-CF` and the right
`Ext PET-CF R`. For about a second after the dialog opens, the right tile reads
`Ext PET-CF ?` and Send is disabled while Connect reads the printer's nozzles; the
sender waits until every tile names its side. The dialog's note “Please check if the
required nozzle diameter and flow rate match the current display.” does not block Send.

`--dry-run` performs the import and dialog checks, then cancels without clicking Send. It
also runs while a printer is busy, when Send is disabled. Connect can disable
filament selection while busy; an unresolved mapping then stops the dry run. An ordinary run refuses a busy
printer before opening the application. A Send click is made only once per dialog.

Success requires a new printer job ID, the archive's name, and PREPARE or RUNNING with no
print error. The MQTT connection stays open throughout the transaction. A fresh-dialog
retry is allowed only when no command reply, upload or new job was observed, the printer
is still idle on its original job, and the app shows no transfer. Errors and ambiguous
results stop the sender. Up to three attempts are made; `--attempts 1` selects one.
The acceptance wait samples Connect's visible text for short-lived request and upload
errors, including “Resource does not exist,” and stops without a repeat send when one
appears.

Successful launches write `.cache/printer-control/<printer>-<job-id>-launch.json`, including
the original archive and G-code hashes. Bambu Connect's imported copy is separate because
the application can rewrite the file it imports.

### Bambu Studio send from an existing slice

`hsm-printer archive source.gcode.3mf output.gcode.3mf` creates a separate
print-only archive. It removes editable geometry and its model references while
preserving every G-code byte, checksum, preview, slice metadata and print setting.
The source stays intact. Open the output with Bambu Studio's **Open Project**;
it opens in Preview with **Print plate** enabled. Do not reslice it.

Choose the target printer and external-spool mapping, and explicitly verify
Timelapse On, Bed Leveling On, Flow Calibration Auto and Nozzle Offset Calibration
Auto in Studio's own send dialog. The accepted printer name can come from the
plate name rather than the archive filename. Record that reported name, the new
task ID, the submitted archive hash and the unchanged G-code hash. The
[Mark2 back-bottom launch](https://github.com/derekbreden/homesodamachine/blob/2fe626524a2af57d1b057789d2359bd71bab89c9/hardware/printed-parts/enclosure/bottom-grip-print/mark2/launch.json)
records an accepted Studio send with LAN acceleration using this packaging.

### Background accessibility sender

```sh
hsm-printer send <file.gcode.3mf> H2C
hsm-printer send <file.gcode.3mf> Mark2 --dry-run
```

`hsm-printer send` performs the procedure below and reads each step back before the next.
It takes the connection key, `H2C` or `Mark2`, and finds the printer in Bambu Connect by
the name the application shows for it, Mark1 or Mark2. When Bambu Connect is not running
it starts it with `open -g` and waits for its window.
`--dry-run` stops at the Send button and cancels the dialog. `--timelapse Off` departs
from the standing options. It exits non-zero, with the dialog cancelled, on any reading
that is not the one expected, and it ends with the printer's own MQTT report of the job.

`bambu-ax` drives Bambu Connect in place, leaving the screen to whatever is using it.
Bambu Connect is an Electron application: setting `AXManualAccessibility` on it exposes
the Chromium accessibility tree, and `AXUIElementPerformAction` presses a control where
it stands. The window never comes forward, and the file chooser — an `AXSheet` on the
main window — is driven the same way, by selecting a row and pressing **Open**. No
keystroke is involved.

```sh
tools/bambu-ax/build.sh                     # once, writes the binary beside the script
tools/bambu-ax/bambu-ax state               # every static text on the current page
tools/bambu-ax/bambu-ax import <file.gcode.3mf>
tools/bambu-ax/bambu-ax tree                # every labelled or actionable element
tools/bambu-ax/bambu-ax press "Print" --role AXButton
tools/bambu-ax/bambu-ax click <x> <y> [x y ...]
```

`press`, `act` and `value` take a label substring or a `#n` from `tree`, narrowed with
`--role` and `--nth`. Each one reports whether the frontmost application changed, so a step
that costs the screen says so. Accessibility trust comes from the application responsible
for the calling shell, as [Print submission](#print-submission) describes.

### The procedure

1. **Open the target's device page.** `press "Devices" --role AXLink`, then
   `press "<name>" --role AXLink`. The send dialog offers, as its printer, the machine
   whose device page was opened last while that machine was idle.
2. **Import.** `import <file.gcode.3mf>` opens the Print tab, walks the chooser to the
   file and opens it. `state` then reads the summary: compatible printer, bed type,
   filament, nozzle diameter, time and weight. A path through a hidden directory is
   staged as a visible copy first, in a folder of `~/bambu-ax-staging` named for the
   file's bytes (pruned automatically by `repo-tools cache-gc`), and a path inside
   the working tree walks fastest.
3. **Open the dialog.** `press "Print" --role AXButton`. In `tree`, the group labelled
   `<name> chevron_down` is the printer offered. When it is not the target, the selector's
   popover chooses it: `click <x+70> <y+32> <x+81> <y+91+36n>` from the selector's `@x,y`,
   its name text and then row `n` of the popover, the printers in `PRINTERS` order, in one
   call. One call is the point: an AXPress opens the popover too, but the front borrow
   of the click that follows closes it, so the row click lands on the dialog. The
   popover is not in the tree; the selector afterwards is, and it must read the target
   before anything else is pressed. The borrow holds the front for a second or two, and a
   keystroke typed elsewhere in that window takes the popover with it, so the two clicks
   are retried, up to three times, until the selector reads the target. The device page
   opened in step 1 does not decide it:
   on 2026-09-20 the dialog offered Mark1 three times after Mark2's page was opened and
   settled.
4. **Map the filament.** Both senders use [the native external-spool mapper](hsm/printer-tools/src/ui.rs).
   It selects the card in the required nozzle column, reads the opened popover’s
   **External → Ext <type>** labels and clicks the visible matching choice.
   Its position is measured from the captured window, with no filament-popover
   offsets. `send` reads the dialog in the background and brings Bambu Connect
   forward only when a tile is unresolved, for the two clicks this step makes. A
   click goes out only while Bambu Connect holds the front and is what sits under
   the pointer. When a system alert or the person at the keyboard takes the front
   mid-step, the step is made again: it reads the list first and clicks the tile
   only when the list is not showing, and its report names what stopped the
   earlier tries. It checks that the window has not moved and reads the resolved
   external-spool tile before continuing. The source type and colour also have
   to match the printer’s external-spool telemetry.
5. **Read the print options.** Each option is a row of `AXRadioButton`s and the chosen
   one carries an `AXImage "radio"` as its first child in `tree`. The standing settings
   are Timelapse On, Auto bed leveling On, Flow dynamic calibration Auto and Nozzle
   Offset Calibration Auto; the dialog remembers the last send. `press "#n" --expect On`
   changes one.
6. **Send.** `press "confirm" --role AXButton` — the button is labelled `confirm`. It is
   disabled until the dialog has finished loading the printer, while the tile reads
   `? ?`, and while the target is busy; `tree` and `find` mark a disabled control
   `(disabled)`, and an `AXPress` on one does nothing. The dialog closes when the
   application has taken the job, so a dialog still open after the press is a press
   that did not land.
7. **Verify with the printer.** `hsm-printer status <name>` reports `PREPARE` within
   seconds and then `RUNNING` with the archive's name as `subtask_name` and the new task
   as `job_id`. A 47 MB archive took under ten seconds to land. Record the reading with
   the job.

   The dialog can close and no job arrive: the job id does not move, the printer's
   `upload` block stays idle, and nothing lands late. This happened to three Mark2 sends
   (twice on 2026-09-22, once on 2026-09-23) with the file, printer and procedure the same
   as sends that landed. `hsm-printer send` presses Send once per dialog and holds the
   printer's report topic open across it, printing any command reply (`project_file` with
   its result and reason), upload, error or HMS it hears, and the application's page text at
   the close, a second later and five seconds later. A send that has not landed is watched a
   further pause, and longer while the page reads Sending, Uploading or Downloading. Only then
   is it made again from a fresh dialog, up to three rounds, and only while the printer reads
   the job id it had before the first send, idle, with no upload and no new error or HMS. A
   command the printer answered is not sent again.

### What the application will not show

The printer selector and filament popover are outside the accessibility tree: with
the printer list open on screen, the tree holds the dialog alone and none of the
list's rows. An `AXPress` on the selector's or the filament tile's `AXGroup` opens its
list, which stays open while Bambu Connect stays in the background. A row of it has no
element to press and takes mouse input alone, and only while Bambu Connect is in front:
a click posted to its process in the background does nothing, with Command held or the
window named in the event or neither.
The shared filament picker combines foreground mouse input, a capture of the
Bambu Connect window and native Vision text recognition. It requires a single
matching external choice under the External heading, retains every visible
nozzle-column check, and refuses to click an unreadable or ambiguous choice.
The selected tile’s accessibility text is the final mapping readback.

Run its tests manually:

```sh
tools/run -- hsm-printer picker-check
```

The tests use generated popover images in different positions and scales,
including wrong-type and duplicate choices, plus two-nozzle accessibility
fixtures. [Archived validation scope](https://github.com/derekbreden/homesodamachine/blob/7d8de0840a172b0d6a0896033d029f3d8a1b0bd2/tools/bambu-ui/filament-picker-review.json) distinguishes
those results from the live dry run on a busy printer.

Changing the printer in the selector clears the filament mapping.

`#n` indices renumber whenever the tree changes, so `press` and `act` refuse a bare `#n`
and require `--expect <label or role>`, checked against the element found there. A number
carried over from an earlier dump then reports what now holds it instead of pressing it.
Matching by label, narrowed with `--role`, needs no `--expect`. A label match is a
substring match: `press "Print" --role AXLink` also matches `My Printers`, so pass
`--nth 0` on a device page.

A chooser acts on its selection, not on a click. `AXOpen` on the row's cell is refused
with -25205, `AXConfirm` reports success and does nothing, and a click lands without the
panel taking it; setting `AXSelected` on the row's `AXRow` and pressing **Open** works with
the application in the background. A sidebar row is the exception — it navigates on
`AXOpen`, and that action sits on its `AXCell`, not on the `AXStaticText` holding the name.
`select "<row name>"` chooses a row in a chooser that is already open.

**Open** acts on whichever row holds the selection, so `import` and `select` press it only
once the wanted row reads selected, and `import` cancels the chooser otherwise. A file
replaced under the chooser's listing keeps its row, and that row takes no selection, so a
staged copy is written once and left alone.

Synthesized keyboard input cannot reach the application at all. `CGEvent` delivery to
`.cghidEventTap` follows the frontmost application, so a keystroke needs the window in
front and takes the screen for every step after it. `open -g -j -a 'Bambu Connect'`
starts the application without the screen if it is not already running.

Two sessions in the application at once cancel each other's dialogs.

The signed printer-control application handles protected operations. Bambu's network
library checks the calling application's signature for those operations; loading the
library in a standalone helper does not provide print-start authorization
([Bambu authorization controls](https://blog.bambulab.com/firmware-update-introducing-new-authorization-control-system-2/)).
The printer ignores MQTT `stop` from an unsigned client. On 2026-10-12 Mark2 also ignored
`clean_print_error` from one; each of those two commands raised HMS attr 83887360, code
65543, and changed nothing. A send needs no cleared error: `FAILED` takes the next job.

The `.gcode.3mf` carries the sliced machine G-code, including the printer's
[Z trim](#z-trim). The
enclosure jobs' profiles, offsets and file hashes are recorded in
`hardware/printed-parts/enclosure/enclosure/print-jobs.json`, and the lever's in
`hardware/printed-parts/faucet/lever-replica/print-jobs.json`.

A print sent while the printer is loading filament or purging, which is a nozzle or bed
target above zero with no job, starts nothing and says nothing: the dialog closes, the
printer stays on its last state, and its `job_id` does not move. `hsm-printer send` reads the
targets before it sends and waits for them to fall, and when a send is dropped anyway it
reads them again and makes the whole pass again, up to three times. The job id moving is
what says a job reached the printer; the file name alone cannot, because the last job can
carry the same one.

Right after a filament load from the touchscreen, a send can instead be refused outright.
The printer answers `project_file` with `ERROR STATE`, err_code 84033549 (0502400D,
"Failed to start a new task: filament loading/unloading not completed"). Its nozzle and
bed targets already read zero while the loaded nozzle is still hot. The same archive is
accepted once that nozzle has cooled
([CO2 ring](https://github.com/derekbreden/homesodamachine/blob/c4c14e076dc4b541a01bf724889156f60828bf2b/hardware/printed-parts/enclosure/tee-readiness/full-enclosure-print/native-slice-reviews/2026-10-04-bulkhead-co2-raised-mark2-v1/rejected-send.json)).
`ams_status` 0x300 and an extruder `stat` with 0x0300 set also appear while a printer
prints normally, so neither marks an open load.

On 2026-10-12 Mark2 twice answered `project_file` with `ERROR STATE`, err_code 83902534
(05004046, "The print has stopped because the 3MF file is invalid…"), for a 36-object plate:
once while a cancellation error was pending and once after it was cleared. A 35-object
version under a new file name was then accepted (task 1331779977). Later the same day, a
complete faucet archive accepted as task 1333499862 and then cancelled was refused with the
same code on resend under its original name, with the error cleared, the nozzle at 44 °C
and no HMS. The byte-identical archive under a new name was accepted as task 1333551449.
The object-count comparison is therefore confounded by the file name. Why the printer
refuses is unknown, and Mark1 is untested.


## Printer storage

The existing `hsm-printer gc` connects to the LAN FTPS service. Its listing, archive
and retention commands are described in [h2c-timelapse-gc.md](h2c-timelapse-gc.md).
