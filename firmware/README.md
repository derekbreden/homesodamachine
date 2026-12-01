# Firmware

Six source trees, each its own PlatformIO environment in [`/platformio.ini`](/platformio.ini), each running on its own board.

| Tree | Env | Runs on | Machine |
|---|---|---|---|
| `src_appliance/` | `appliance` | the main board's WROOM (U1) | the soda machine |
| `src_pcba_bench/` | `pcba_bench` | the main board's WROOM (U1) | none — a bare board on the bench |
| `src_front/` | `esp32s3_front` | Waveshare ESP32-S3-Touch-LCD-4.3B | the soda machine |
| `src_faucet/` | `esp32s3_faucet` | Waveshare ESP32-S3-Touch-LCD-1.47 | the soda machine |
| `src_weld_rotator/` | `weld_rotator` | ESP32-DevKitC-32E + DM542T | the cap-weld bench fixture |
| `src_reed_rig/` | `reed_rig` | ESP32 dev board + TMC2209 on its carrier | the reed sweep bench rig |

Two of them run on the main board, and only one of the two ships inside a machine.

**`src_appliance/` is the soda machine's own firmware** — the state machine, the thermal loop, the dispense, persistence, the links to both displays ([`src_appliance/README.md`](src_appliance/README.md)). It boots to the state [`acceptance-and-burn-in.md`](/hardware/assembly/acceptance-and-burn-in.md) opens against — build ID printed, every actuator parked dark — and brings up J9 and J3. What runs at the glass today is one flavor pump, the funnel fill and the clean cycle: a prime held from the 4.3B, `pump <a|b> [ms]` bounded from the console, a fill that opens a channel's funnel path and draws with its pump — held from the machine display's FILL page or run by `fill <a|b> [s]` — a clean cycle that draws the funnel through the channel to the faucet, then puts tap water through it in rounds, pumped into its reservoir and out through the faucet — started from the machine display's CLEAN page or by `clean <a|b> [rounds] [s]` — and the dry cycle that dries the flavor lines at the bench or the factory, air swept through both channels to the faucet, by `dry` or by the machine display's `AIR:DRY`. Beside all of that the cold loop cycles relay #1 and the condenser fan against the two 1-wire probes on IO26, and the refill closes relay #2 on V-K against the carbonator's two reeds; `status` and `thermal` read both, and `sim` puts a reading at the top of either so the loops can be walked with no probe on the bench. Flavor selection from either display reaches the main board, which persists it, pours with it and mirrors it to the other display. `machine.cpp` owns every actuator request; `pcba_expanders.cpp` clears and verifies both MCP23017 output banks, enables the reed pull-ups and owns the physical V-A–V-K map; `link.cpp` turns a J9 frame into a machine intent. The USB `status` command reads both expanders and all ten reeds; Prime, the pour, the fill, the clean cycle and the dry cycle are the runtime operations that open valves, one topology state at a time and at most three valves at once. The procedure it fills in is [`/hardware/assembly/firmware-and-commissioning.md`](/hardware/assembly/firmware-and-commissioning.md) §3, §6, §7 and §9; the pin map is [`pcba.tsx`](/hardware/pcb/pcba/pcba.tsx), drawn as [`/hardware/wiring/esp32-pinout.mmd`](/hardware/wiring/esp32-pinout.mmd).

Shared libraries sit under `lib/`, compiled into whichever trees include them:
[`lib/proto_link`](lib/proto_link/proto_msg.h) is the inter-board wire contract;
[`lib/machine_policy`](lib/machine_policy/machine_policy.h) is the Arduino-free actuator-plan,
safety-transition and pump-timing policy; [`lib/machine_log`](lib/machine_log/machine_log.h) is
the machine's record of what it did — the entry, the flash ring it is kept in and the line it
reads as; [`lib/flavor_selection`](lib/flavor_selection/flavor_selection.h) is main board authority and persistence policy; [`lib/weld_rotator_policy`](lib/weld_rotator_policy/weld_rotator_policy.h) holds the rotator's physical ratio and every deadman transition; [`lib/reed_rig_policy`](lib/reed_rig_policy/reed_rig_policy.h) holds the reed sweep rig's moves, its homing, its sweep's legs and when a reed's change counts; and [`lib/sound`](lib/sound/sound.h) is U8 — the drive on IO13, the machine's sound vocabulary,
and the volume/quiet-hours settings behind it. The machine and the bench share that one
table on purpose: a board on the line makes exactly the sounds a customer's machine makes.
Neither display carries a sounder, so every sound the machine makes is made on the main board.

Two of those libraries have their decision in a library of its own, so a host can ask it:
[`lib/sound_policy`](lib/sound_policy/sound_policy.h) is what a volume setting and a quiet
window do to a sound — including the exemption that keeps the gas alarm out of their reach —
and [`lib/echo_policy`](lib/echo_policy/echo_policy.h) is which byte off J9 is the main board's
own echo, and what a byte that is not one means. Neither reaches Arduino.

`src_pcba_bench/` is the bench rig for a **bare** board, one board per fab batch, and goes no further than the bench. It answers whether the fab built what [`pcba.tsx`](/hardware/pcb/pcba/pcba.tsx) describes — it reads every device, and behind `arm` it drives both relays, both DRV8870 pumps and the buzzer, one output at a time for 120 s so each can be metered at its connector. It also carries the buzzer's range — `ladder`, `duty`, `palette`, played once at boot — which is where the machine's alarms and acks get designed ([`src_pcba_bench/README.md`](src_pcba_bench/README.md)). It never writes `IODIR` or `GPPU` on either MCP23017, so the ten manifold valves, V-K and the condenser fan — everything behind the two expanders — stay dark, and no reed is ever read on a pull-up. It answered batch 2 on the bench: [`/hardware/pcb/pcba/bench-log.md`](/hardware/pcb/pcba/bench-log.md).

## J9 is one pair, and both ends take turns

The display link is a single differential pair — J9 is `[B, A, GND, V12]` — carrying half-duplex RS485 between the main board and the 4.3B. **Nothing arbitrates it.** U7 on the main board is an auto-direction transceiver with `/RE` tied to GND, so the main board's receiver runs while its driver does and it hears every byte it sends; [`lib/proto_link/rs485_echo.h`](lib/proto_link/rs485_echo.h) exists to strip that echo before the framer sees it.

That echo cancellation is only sound while the two ends do not talk at once. If the glass sends while the main board is replying, the two collide, the main board reads back something other than what it wrote, and the echo it is waiting for never arrives. A canceller that merely counted bytes would stay in deficit from that moment and swallow real traffic as its own echo — the main board goes quietly deaf, and the frame that gets lost is whichever one arrived next. That failure looks exactly like latency, because the sender's retry eventually gets through.

So the rule, and it is a rule rather than an optimisation:

- **The main board answers; it never interrupts.** Every frame it puts on the pair goes out inside the window immediately after one arrives. Anything the machine wants to volunteer — a prime that timed out, a bounded run that finished, the image reconcile asking both stores what they hold — is queued in [`src_appliance/link.cpp`](src_appliance/link.cpp) and flushed in that window, and so is every question the console puts to the glass. `linkPing` is the one deliberate exception, and it is a bench command with nobody expected to answer.
- **The glass sends one frame at a time.** Everything posts to the outbound queue in [`src_front/main.cpp`](src_front/main.cpp), and the next frame waits for the answer or for the turnaround window to lapse. The exception is a reply made from inside the turn that asked for it — `MSG_RESP_UI_SHOW`, `MSG_RESP_TEST_SCREEN` and `MSG_RESP_DISPLAY_USB_REATTACH` answer on the wire the main board is still holding open. One press is one frame — a button that already speaks for itself sends no separate click, and the main board makes the tick off the command it received.
- **The glass polls on an interval,** because that poll is the only window the main board has to speak in. It is the ceiling on how stale news from the base can be.

HOME's flavor query is one of those turns: 250 ms while lit and 500 ms while dark.
It carries main board flavor truth and durability to the machine display, including selections
that arrived from the faucet over J3. A selection on the machine display is an absolute, tokenized J9
request; main board revision publication carries the result to the faucet over full-duplex J3.

`link` on the main board console reports `desyncs`: collisions that reached the wire in spite of all that. On a healthy pair it stays at zero. Rising under load means the discipline is being violated somewhere, and the place to look is whatever recently learned to transmit.

## J3 is the faucet's direct UART

J3/SIG-6 is a separate full-duplex 3.3 V TTL link to the 1.47-inch faucet display. The
main board uses IO33 TX / IO35 RX; the faucet uses GPIO43 TX / GPIO44 RX, crossed TX to RX,
at 921600 baud — direct TTL, with no transceiver ceiling over it. TinyProto Fd supplies
framing, CRC, acknowledgements and keepalives. J3 has
independent TX and RX conductors, so none of J9's half-duplex turn-taking or echo cancellation
belongs on this link.

A faucet tap changes the local logo first, then queues `MSG_FLAVOR_SELECT` with an absolute
flavor and request token. The main board acknowledges its authoritative value and persists it
in NVS. Repeating a token cannot repeat the selection or its sound. At first installation only,
a main board with no stored flavor adopts the faucet's cached selection; every established
main board wins reconciliation. Both boards defer flash writes away from the touch path.

## Home Wi-Fi and what the links carry

The faucet display carries the machine's 2.4 GHz Wi-Fi station (`src_faucet/wifi_sta.cpp`) in
open air above the counter alongside NimBLE (`WIFI_PS_MIN_MODEM` coexistence), keeping the radio
powered off when unconfigured. The main board (`src_appliance/wifi_store.cpp`) holds durable
credentials in NVS (`hsmwifi`, written only while idle and silent), caches scan results and link
status, auto-provisions the faucet on boot/reconnect, and bridges J9 (`src_front` Settings → Wi-Fi)
to J3. When a custom picture crosses from the faucet to the enclosure (`relayImageOnce`), the
faucet temporarily pauses home Wi-Fi, pushes the bundle over `hsm-bench`, and resumes home Wi-Fi
when the transfer ends.

`wifi` and `bench j3` on the main board console also measure the inter-display links. All four
numbers below are one bench, one room, `RSSI -40 dBm`.

| Path | Rate | What is in it |
|---|---|---|
| J3, OTA pull | 9.2 KB/s | the shipping path: 1 KB asked for, waited on, written to flash |
| J9, OTA pull | 11.2 KB/s | the same, across the half-duplex pair |
| J3, `bench j3` | 71–74 KB/s | the wire itself — TinyProto's window, nothing written |
| WiFi, BLE advertising | 99–135 KB/s | faucet display to machine display, SoftAP and one TCP socket |
| WiFi, BLE off the air | 299–349 KB/s | the same run with `wifi <KB>q` |

**The pull is most of what the wired numbers are.** J3 runs at 921600 and
carries 82% of that when nothing is taking turns on it; the OTA path gets 12%
of the same wire. What the difference buys is a receiver that stores no more
than a frame — the property that lets a phone update four boards through a
main board holding one chunk — and it costs a round trip per kilobyte.

**The radio is one antenna and BLE is on it.** The faucet advertises to the
phone with the same PHY it would forward over, and coexistence takes about two
thirds of the throughput. A trailing `q` stops advertising for the length of a
run, which is what the two WiFi rows are.

**The machine display's radio and its panel cannot both be up.** Its scan-out DMA
refills a bounce buffer out of PSRAM and bringing WiFi up writes flash, which
suspends the cache PSRAM is reached through — the conflict that already blanks
this glass for an arriving image. `wifi on` takes the panel down the same way
an OTA does, and the board reboots when the run ends. The faucet drives SPI and
has no such conflict.

```
wifi on | off        raise or drop the machine display's bench AP
wifi <KB>[q]         the faucet joins it and sends; q takes BLE off the air
bench j3 [<KB>]      push at J3 as fast as its window will take frames
```

Both are refused unless the machine is dark: each holds the main board's loop
for the length of a run.

## A user's own pictures

Eight faces a channel can wear. The low four are the factory faces: they sit in the
image store's factory slots, laid out by [`hsm-marketing make-logos`](/tools/hsm/marketing/src/art.rs)
and written by a firmware update (`OTA_KIND_LOGOS`), never by the owner, so a machine
whose owner deleted everything they added still has four. The high four are theirs,
and only ever arrive from a phone.

Factory portraits are authored in [`images/`](../images/).
`hsm-marketing make-logos` reads those PNGs, fits the required renditions through
the [shared native conversion](../tools/hsm/display-assets/src/lib.rs), and writes
the display bundle or factory store image. `tools/build_flavor_assets.sh` packages
the portraits and copies their source PNGs into the iOS demo assets.

**The phone sends pixels, not photographs.** A picture crossing BLE is already
cropped, resampled and dithered to RGB565 at exactly the sizes each panel draws
— three renditions, `IMAGE_BUNDLE` in [`proto_msg.h`](lib/proto_link/proto_msg.h):
172x320, 129x240 and 86x160. Neither board decodes or scales anything; each is
handed a pointer into mapped flash and renders straight out of it, the way
`board_art` already renders the loading animation.

**One shape, at three scales.** Every rendition is 43:80 — the faucet's glass —
so a photograph gives the machine one rectangle and every surface that shows a
logo shows the same picture. The faucet fills its glass with the largest; the
machine display keeps the same bundle and caches complete portraits at its Big Blue rail,
selected-image and picker sizes. Both boards keep all three, so a
slot's own crc32 is its identity on either of them and the reconcile below has
one number to compare.

**Both stores live in the partition nothing was using.** `spiffs` — 9.94 MB on
the faucet, 6.94 MB on the machine display — needed no table change, which matters
because a partition table is the one thing an update cannot install. A slot
stands on its own erase boundary and carries its own header, written last, so a
transfer cut short costs that one picture and leaves the slot reading empty
rather than showing half a face.

**The faucet is the master copy.** It has the radio and the space, so it keeps
every rendition either glass draws — a machine display can be replaced and
re-provisioned from it with no phone in the room.

**Writing is the rare case and it is what costs.** Reading is a pointer, which
is why this is flash and not PSRAM: re-sending on every boot would trade a cost
paid once for a cost paid always. A picture chosen months ago is on both
glasses the instant they boot.

```
phone  ──BLE──▶  faucet display  ──WiFi──▶  machine display
                       │                             │
                       └── all three, byte for byte ──┘
```

The last hop is the radio rather than J9 because the machine display's panel has to
come down for a flash write either way — so the transport that costs nothing
extra at that moment is the fast one. A bundle is 199,520 bytes; measured at
**180 KB/s**, against the 15 s J9 would take. The access point stands only for
that burst and the board reboots into its new face when it drops.

```
images                 what each display holds
images test <slot>     have the faucet make itself a picture, with no phone
images relay <slot>    carry one to the machine display over the radio
```

## What the machine firmware must hold

Three constraints the main board and the supply impose, each carried by a part that pays for a violation. They are in [`firmware-and-commissioning.md`](/hardware/assembly/firmware-and-commissioning.md) §9 as well, where Derek confirms them per unit.

- **At most 3 solenoid valves energized at once.** Eight coils on MANIFOLD A draw 2.4–3.7 A through J1's `COM` contact, rated ~3 A, and dissipate it in one SOIC-18 (U4). The canonical valve states open at most three ([`/hardware/topology/fluid-topology.md`](/hardware/topology/fluid-topology.md)); the ceiling is [`/hardware/wiring/ac-wiring-schedule.md`](/hardware/wiring/ac-wiring-schedule.md) "Solenoid COM current budget".
- **Relay #1 (`IO19`) and the condenser fan follow the cold loop.** [`lib/machine_policy/cold_policy.h`](lib/machine_policy/cold_policy.h) is the whole decision — the band on the carbonator wall, the freeze cutout on the suction line, the compressor's minimum off-time, and both parked on a reading that is missing or stale. The fan shares its write with every valve, so `machine.cpp` routes all of them through one `applyOutputs()`: a valve change during a compressor run does not stop the condenser. The fan is written first and relay #1 closes only once that write has verified; with the valve drivers unverified the compressor stands down.
- **Relay #2 (`IO2`) off while a dispense is open.** The main board peaks at 3.33 A and the G Ganen diaphragm pump is budgeted at 5 A on the same 12 V rail — 8.32 A together, against a 6.7 A supply. The carbonator's low reed asserts mid-pour, so the refill it queues waits for the dispense window to close ([`/hardware/assembly/acceptance-and-burn-in.md`](/hardware/assembly/acceptance-and-burn-in.md) step 5). Nothing in hardware enforces this. `machine_policy::kRefillDuringDispense` is the policy that refuses such a plan and `machineDispenseWindowOpen()` is the accessor that asks. [`lib/machine_policy/refill_policy.h`](lib/machine_policy/refill_policy.h) is the draw itself: CLO debounced, the ask held in `Queued` while the window is open, the latch to CHI, a ceiling on pumping time and a fault on two reeds that cannot both be closed. The ask and the pumping time spent on it are kept in flash, so a power cut with the water below the low reed does not lose the one and a restart does not renew the other. A pour beginning mid-draw stops the draw before it opens its own path.
- **`GPPU` written on both MCP23017s.** No loom carries a resistor and the main board pulls none of the reed inputs ([`pcba.tsx`](/hardware/pcb/pcba/pcba.tsx), U2 GPB4-7 / U3 GPB6-7), so every reed reads its expander's internal pull-up or floats.
- **Leak, unexplained-refill, and foam-health protection (`MSG_PROTECTION_REQ` `0x8B` / `MSG_RESP_PROTECTION` `0x8C` / `MSG_LEAK_CLEAR` `0x8D`).** `src_appliance/` samples the sealed capacitive sump leak stick (`HSM-0589`) via `PCNT` (`C_sense`/`C_ref` differential ratio), latches `NOTICE_LEAK`, parks valves and refill, and drives the alarm. Unexpected refill cycles latch `NOTICE_REFILL_LEAK` and lock out refill; an idle foam-health watch tracks cold-core insulation drift. Silencing the buzzer or resetting a dry sump leak / refill lockout works from the enclosure display or any trusted phone over BLE, LAN, or Cloud.

`pio test -e native` holds these policies off-board: it checks the cold loop's band, its freeze
cutout and recovery, its minimum on- and off-times and every path out of a reading it cannot
believe; the refill's debounce, dispense interlock, latch, ceiling and fault; the canonical operation table,
all logical valve transitions, the complete physical expander map and fault parking, pump
deadline boundaries, the pour's duty shape, the echo matcher's resync, and the gas alarm's
exemption from every volume and quiet-hours setting the two can be in — without opening a
serial port. See [`test/README.md`](test/README.md).

## Displays

- **ESP32-S3 machine display** (Waveshare ESP32-S3-Touch-LCD-4.3B) — Big Blue puts a flavor rail, the selected portrait and the task pane on the machine's 800×480 touchscreen. At rest, On tap carries the selected reservoir reading and lists Fill, Prime, Clean, Change image and Ratio as rows, each opening its page with Back above it. The selected flavor's rail cell joins its portrait. Settings opens the whole area beside the rail and joins its gear and temperature button, covering Wi-Fi, Sound, Water & sensors (tank/coil probes, level switches, sump leak stick, refill lockout, and foam health), Trusted phones (list/remove individual phones or forget all), Updates (release notes, ETA, and automatic overnight updates), and two-step Factory reset (preserving hardware calibration, boot epoch, foam/refill/sweep NVS, and factory logo slots 4–7). Optional custom flavor names (`SETTING_FLAVOR_NAME`) use a reusable QWERTY overlay on the glass or edit from the iPhone while keeping the portrait-first zero-typing default. The On tap faucet mark pulses during boot. Queued/running Fill, Clean and Dry expose only Stop until the main board confirms the operation ended. Prime uses the shared tokenized `MSG_PRIME_SESSION_*` protocol, with causal cancellation and stop retries. `src_front/` drives the RGB panel through esp_lcd with double framebuffers and bounce buffers. J9 on GPIO43/44 carries selection, operations, sensor state, image updates and OTA. See [`src_front/README.md`](src_front/README.md).

## The pour

Carbonated water flows at the faucet and the selected channel's pump injects concentrate into
it on a duty cycle that follows the flow. The DIGITEN meter's pulses are counted over 50 ms,
and each count is one reading:

| Flow reading | On | Off | Duty |
|---|---|---|---|
| 1 pulse / 50 ms | 50 ms | 600 ms | ~8% |
| 6 pulses / 50 ms | 200 ms | 300 ms | ~40% |

The channel's ratio scales that. 1:20 is the SodaStream-compatible bottle and is the shape
above; 1:6 is bag-in-box syrup, and at full flow the head stays on.
[`machine_policy::pourCycleTiming`](lib/machine_policy/pour_policy.h) is the whole of it, and
`pio test -e native` checks its boundaries and the phases either side.

## Pin Assignments

The main board's pin map is [`pcba.tsx`](/hardware/pcb/pcba/pcba.tsx), drawn as
[`/hardware/wiring/esp32-pinout.mmd`](/hardware/wiring/esp32-pinout.mmd); the 4.3B's is
[`src_front/README.md`](src_front/README.md). The faucet display's is below, fixed by the
board design.

### ESP32-S3 Faucet Display (Waveshare ESP32-S3-Touch-LCD-1.47)

All pins are fixed by the board design.

| Function | GPIO | Notes |
|----------|------|-------|
| LCD SPI MOSI | 39 | JD9853, 172x320 — ST7789 command set + panel init sequence |
| LCD SPI SCLK | 38 | |
| LCD CS | 21 | |
| LCD DC | 45 | |
| LCD RST | 40 | |
| LCD Backlight | 46 | |
| Touch SDA | 42 | AXS5106L, Wire I2C, addr 0x63 |
| Touch SCL | 41 | |
| Touch INT | 48 | FALLING edge per touch report |
| Touch RST | 47 | |
| J3 UART TX | 43 | 921600 baud, TinyProto Fd to main board IO35 RX |
| J3 UART RX | 44 | 921600 baud, TinyProto Fd from main board IO33 TX |
| BOOT button | 0 | |

## Updates, remote links, and phone trust

**Updates arrive over home Wi-Fi or from the iOS app.** When the faucet display is joined to home Wi-Fi, [`src_faucet/cloud_ota.cpp`](src_faucet/cloud_ota.cpp) pulls the manifest and images directly from `homesodamachine.com` (manually from the panel/app or automatically overnight when `SETTING_AUTO_UPDATE` is enabled, surfacing release notes and estimates via `MSG_DIRECT_OTA_INFO` and [`release-notes.json`](release-notes.json)). Without Wi-Fi, the iOS app carries the same images over BLE from a phone in the kitchen; USB, below, is the bench path.

When home Wi-Fi is configured, [`src_faucet/cloud_link.cpp`](src_faucet/cloud_link.cpp) maintains a WebSocket relay to `homesodamachine.com` for remote status, push alerts (including custom flavor names, leak/refill lockout, and 30-minute offline alerts), and alarm silence/reset. Starting wet cycles (`Fill`, `Clean`, `Prime`), Trust approval, and Factory reset remain gated to direct Bluetooth proximity (`BRIDGE_ERR_PROXIMITY`). [`src_faucet/phone_trust.cpp`](src_faucet/phone_trust.cpp) tracks trusted phones and names (`pnames`) and supports removing an individual phone or forgetting all phones (unpairing NimBLE and rotating the cloud token).

Four links, one pull. The receiver asks for the offset it is ready to write; whoever is upstream
of it asks the next one out; the phone or direct Wi-Fi pull answers. One chunk is in flight anywhere on the path and
no board between the source and the flash stores more than a frame.

```
homesodamachine.com  ──HTTPS──▶  iOS app  ──BLE──▶  faucet display
                                                          │
                                                          J3
                                                          ▼
                               machine display  ◀──J9──  main board
```

**The faucet display carries the radio** ([`src_faucet/ble_link.cpp`](src_faucet/ble_link.cpp)):
NimBLE on the Nordic UART Service, at the end of the gooseneck, above the counter, in open air.
An image for the faucet goes from the phone into its own spare slot with no relay in it. Anything
else goes onto J3 as it lands, and [`src_appliance/ota.cpp`](src_appliance/ota.cpp) is the relay
that carries it the rest of the way. That relay takes its bytes from the console or from J3 —
`MSG_OTA_SRC_BEGIN` / `_NEED` / `_DATA` / `_END` in
[`proto_msg.h`](lib/proto_link/proto_msg.h) — and everything downstream of that question is one
path.

**What a machine advertises comes from its main board.** A display is one board out of a pair
that could be wired to either machine; the main board is the machine. `MSG_IDENTITY_QUERY`
answers with the model and the low three bytes of the main board's own MAC, and the faucet puts
that in its local name and in a `0xFFFF` manufacturer block. Two machines a metre apart are
distinguishable in a scan result, before either is connected to. `identity <name>` on the main
board console sets a name; so does BLE text `IDENTITY <name>` from the phone, which the display
with the radio carries to the main board as `MSG_IDENTITY_SET` and answers with the identity
frame once the main board has it. `ble` reports the radio the main board cannot see.

**Every phone in the house can reach it.** The faucet advertises whenever it has room for
another connection, at the stack's 30–60 ms with no phone on and every 400–500 ms beside one,
so a phone holding the link from a pocket does not hide the machine from the next. The frame
protocol has one phone in it at a time. The session is the link that last spoke with nothing in
flight: frames are sized to its MTU, and only its leaving ends a transfer. A reply goes back down
the link that asked, and anything else goes to every link that can carry it. The controller is
written both payloads again every ten seconds and restarted a second after it is found off air
with room, because nothing can read back what it holds. ESP's connection reattempt is compiled
out (`platformio.ini`): it restarts advertising from a field set NimBLE-Arduino never fills,
which leaves a connectable, empty advertisement that a phone filtering on the service never
sees. While its page is open, the app asks for the machine it knows by peripheral id as well
as listening for it, and lets the link go if the board answers with a different unit; it lets
the link go when it leaves the screen, unless an update or a picture is crossing it. While
another phone's transfer is in flight, a second phone's BEGIN is answered busy.

**What an update is, per board.** Firmware goes into the OTA slot that is not running and the
boot partition moves only after the whole image is in and its CRC32 matches; a transfer that
stalls leaves the board running what it booted. The machine display also carries `art` — a data
partition holding the loading animation, erased and rewritten in place, verified the same way.

**A main board update is on trial until it has run.** The bootloader keeps the image before
it until the new one has reached its loop, kept it turning for `kUpdateTrialMs` and written
its boot into [the record](src_appliance/README.md#the-record). A new image that restarts
before then is undone, and the board comes back on the image it had: a main board build that
cannot stay up costs one update that did not take, and no USB cable. The two displays confirm
an update as they start.

| Target | Image | Slot | Reached over |
|---|---|---|---|
| `self` | `appliance` | 768 KB | J3, or the console |
| `faucet` | `esp32s3_faucet` | 3 MB | BLE, or J3 from the console |
| `enclosure` | `esp32s3_front` | 2.5 MB | J9 |
| `art` | `hsm-marketing make-art enclosure` | generated from the animation PNG | J9 |

**The machine display goes dark while it writes.** Its scan-out DMA refills a bounce buffer
from PSRAM, a flash write suspends the cache PSRAM is reached through, and the refill then
faults — the same constraint that keeps its logo choice on the main board rather than in local
NVS. So it says what is about to happen, stops the panel, takes the image dark and reboots either
way. A failed transfer costs a reboot into the image it was already running, and so does one
that simply stops: the glass is dark until it reboots, the abort that ends a transfer is only
ever sent by a relay session that still exists, and a minute with no bytes is a minute nothing
upstream is coming back from. The faucet drives SPI, has no such conflict, and shows a live
percentage.

### Where the images come from

[`hsm-publish-firmware`](/tools/hsm/publication/README.md) builds requested images, packs one
content-addressed release asset and points main at it in
[`firmware/firmware-images.json`](firmware-images.json) — each image by target, `FW_VERSION`, size,
the crc32 `MSG_OTA_BEGIN` promises, a sha256, and an offline Ed25519 signature (`~/.config/homesodamachine/ota-signing-key.pem`) verified on the faucet against `ota_verify::kOtaSigningPubKey` both at manifest parse time and over the downloaded binary before flashing. `web/scripts/fetch-firmware.mjs` puts the bytes
on the deploy's disk and `/api/firmware` serves the manifest; `render.yaml` names the pointer file in its
build filter; committing the firmware pointer deploys the site.

The version string is the board's own: `hsm-peripheral firmware-pre-build` writes `FW_VERSION` into each tree from
HEAD's date and short SHA, the board reports that string, and the manifest carries the same one.

**What a person reads and what the phone compares are two fields.** A date is as fine as a
string a screen has room for, and two builds made on one day are not ordered by one — so
`hsm-peripheral firmware-pre-build` stamps `FW_BUILD_EPOCH` beside it, HEAD's commit time, and that is the only
field an update is decided by. It travels in `VersionPayload` and in the manifest, leaving the
string free to stay readable. Which of two builds is newer is the question that has to be right:
the phone is the only place a machine can be refused its own past, because the receiver holds the
image to its crc32 and moves its boot partition without asking what it came from. Where either
end predates the field it reads as "did not say", and the dates in the strings answer instead —
which cannot separate two builds made on one day, so neither is offered over the other.

**Main is what a phone offers.** A change to what a board does is published when it lands, so
main holds no behaviour a machine cannot be given:

```bash
tools/run -- hsm-publish-firmware --write
```

## The bench path

`hsm-peripheral ota` pushes through the main board's USB console — the same relay, with the console as
the source instead of J3:

```bash
hsm-peripheral ota enclosure
```

Targets are `self`, `faucet`, `enclosure` and `art`; `pio run -e <env>` first. The console runs
at 500000 for the duration of a session and drops back when it ends.

A publish leaves the images it published in `.pio/build`, so `hsm-peripheral ota` straight after
one puts on a bench board the bytes a phone is offered. A `pio run` after the pointer commit
stamps that commit instead, a build no phone is offered and one a phone reads as newer than
the published one.

`hsm-peripheral ota` opens the main board's console with DTR released, which restarts the
board through its auto-reset lattice, and a main board image taken this way is on trial like
any other: a restart inside `kUpdateTrialMs` of its first boot puts the old image back. The
tool waits that out before it reads the version, and `[update] this image is kept` on the
console is the end of the trial. A refill owed at that boot starts with it and the image is
kept only once the machine is idle again, which with no water to end the refill is later
than the tool waits: on a bench board with a refill owed, `refill forget` comes first.

`hsm-peripheral boards` names each S3 on sight — every one reports its MAC as its USB serial number.

`hsm-peripheral cloud-provision` reads the faucet's persistent Ed25519 public key (`cloud id` over the main board's console), signs its `hsm-device-v1:<devPub>` factory certificate with the offline provisioning CA key (`~/.config/homesodamachine/cloud-provision-key.pem`), and stores it in the faucet's factory-reset-safe `cloud_id` NVS namespace (`cloud cert <128-hex>`). The cloud relay requires that CA-signed device certificate plus a fresh challenge signature before registering or routing a machine slot.

## The bench, from the shell

The boards and the camera on this Mac's USB are run and watched from the shell, with no hand on
the glass.

- **The main board's console** — `status`, `pump <a|b> [ms]`, `ui <page> [a|b] [go]`, `test`,
  `wake`, `selftest` and the rest — is in [`src_appliance/README.md`](src_appliance/README.md).
  Its CH340's DTR and RTS lines drive the board's auto-reset lattice: a port opened with DTR
  released restarts the board, and one opened with both lines held does not.
  [`hsm-peripheral panelcam-console`](/tools/hsm/peripheral/src/serials.rs) holds them, waits
  out any boot text and sends one line. [`hsm-peripheral console-session`](/tools/hsm/peripheral/src/bench.rs)
  holds the console open across a timed list of lines, with neither line held, so a run that
  takes minutes is one boot: `hsm-peripheral console-session "0:status" "2:refill latch" "8:status"`.
- **This laptop's bench state** keeps the notices a machine with no water rightly shows off
  its displays while it is on USB ([`tools/bench.md`](/tools/bench.md)). To see a notice on the
  bench, `hsm-peripheral bench off` first and `hsm-peripheral bench hold no-water welcome` after.
- **The machine display's own console**, on its native USB, runs the pads' handlers without a
  finger — `PRIME:START:<1|2>` / `PRIME:STOP`, `FILL:START:<1|2>`, `CLEAN:START:<1|2>` — and
  starts the dry cycle with `AIR:DRY` ([`src_front/README.md`](src_front/README.md)). [`hsm-peripheral firmware-live-check`](/tools/hsm/peripheral/src/live.rs)
  runs the live checks through that port and never opens the main board's; `--prime a|b` holds
  Prime for one second. [`hsm-peripheral firmware-faucet-check`](/tools/hsm/peripheral/src/live.rs)
  checks the faucet display through its own native USB and drives nothing
  ([`test/README.md`](test/README.md)).
- **The camera** is [`tools/panelcam.sh`](/tools/panelcam.sh): `shot front` photographs the
  machine display onto its own 800×480 grid, and `aim front` refits the corners after the rig
  moves. The frame is taken by `tools/panelcam-shot/PanelCamShot.app`, which holds the camera
  permission; a shell cannot open the camera.

## Building and Flashing

Every environment in [`/platformio.ini`](/platformio.ini) builds with `pio run -e <env>` and
flashes with `-t upload`. `firmware/pre_build.py` passes the SCons environment to
`hsm-peripheral firmware-pre-build`, which stamps `fw_version.h` from the Git revision.
`weld_rotator` and `reed_rig` name no pre-build script and report none.

**With more than one board on USB, name the port.** PlatformIO picks one otherwise, and it picks the S3 — esptool opens that port, drops the display into download mode, and only then fails on the chip id, leaving the panel dark until it is reflashed ([`/hardware/pcb/pcba/bench-log.md`](/hardware/pcb/pcba/bench-log.md)).

[`hsm-peripheral boards`](/tools/hsm/peripheral/src/serials.rs) says which board is on which port and prints the commands with the ports already filled in. It only enumerates — it never opens a port, because opening one drives the main board's Q2/Q3 auto-reset lattice and reboots it.

```bash
hsm-peripheral boards
```

**An externally-powered machine display can explicitly reattach to USB without cycling the machine.** J9 is `[B, A, GND, V12]`, and `J9.V12` runs straight to the V12 island with no relay, so firmware cannot drop display power. Instead, the development command below asks a running display to put its USB Serial/JTAG PHY into deep sleep for 500 ms; timer wake then presents a real USB detach/attach.

```bash
hsm-peripheral display-usb
```

The command is explicit development control and is never sent by a production boot path. It finishes by observing the old USB attachment disappear, opening the re-enumerated display and requiring a `VERSION:ENCLOSURE=...` reply. If it reports `UNREACHABLE`, the installed display image is too old or the display is not answering on J9; that one boot still needs the physical RESET button or a V12 power cycle before the current image can be flashed.

```bash
PLATFORMIO_UPLOAD_PORT=/dev/cu.usbserial-10 pio run -e appliance -t upload
```

### Flash the machine controller

```bash
pio run -e appliance -t upload
```

See [`src_appliance/README.md`](src_appliance/README.md) for its console.

### Flash the main board's bring-up console instead

```bash
pio run -e pcba_bench -t upload
```

For a bare main board on the bench, not an assembled machine. See [`src_pcba_bench/README.md`](src_pcba_bench/README.md) for its command table.

Both go over a plain USB-C cable into J14; the on-board CH340B bridges and Q2/Q3 auto-reset, so no button presses.

### Flash the machine display's art partition

The loading animation lives in the `art` partition. `hsm-marketing make-art enclosure`
reads [`brand/display-animation.png`](../brand/display-animation.png), converts
the sprite to RGB565 and writes the binary partition image. The native firmware
preparer runs that packager for this environment. `esp_partition_mmap` hands LVGL
a pointer into the partition, so it renders straight out of flash at no RAM cost.

A board whose `art` partition is empty runs and shows its pointer file screen without a
logo; `ART` on its console says what is there and `ART:VERIFY` walks the CRC.

```bash
~/.platformio/penv/bin/python -m esptool --chip esp32s3 --port /dev/cu.usbmodem1101 write-flash 0x510000 .pio/build/esp32s3_front/art.bin
```

Over the link instead, with only the main board on USB:

```bash
hsm-peripheral ota art
```

### Flash the ESP32-S3 (4.3B machine display)

```bash
pio run -e esp32s3_front -t upload
```

### Flash the ESP32-S3 (faucet display)

**A display is proved on its own USB before J3 comes into it.** Unplug its SIG-6
plug first, so what the glass shows is the display's alone. The display's VBUS pad
is SIG-6 C1, which lands on J3's V5: with the plug in, the display's USB reaches the
main board's 5 V rail through the ribbon, and powers the main board when its own
supply is off. Name the port `hsm-peripheral boards` gives it.

```bash
PLATFORMIO_UPLOAD_PORT=/dev/cu.usbmodem101 pio run -e esp32s3_faucet -t upload
```

**Then its factory logos, over the same USB.** They are not in the firmware. They
live in the image store's slots 4–7, and a board those slots have never been written
on draws a plain blue glass for every flavor. `hsm-marketing make-logos --store` lays the factory faces
out as the store holds them and prints where they go; the slots a person fills are
not in the file, and writing it leaves their pictures as they are.

```bash
hsm-marketing make-logos --store -o .pio/build/esp32s3_faucet/logos-store.bin
~/.platformio/penv/bin/python -m esptool --chip esp32s3 --port /dev/cu.usbmodem101 write-flash 0x6d4000 .pio/build/esp32s3_faucet/logos-store.bin
```

The display passes alone when its console's boot lines report `4 held`, the glass
shows flavor 1's logo, and a tap changes it to flavor 2, which `GET_DIAG` counts as
`touchInts` and `toggles`. Opening that port restarts the display, so the boot lines
are the first thing it prints.

**J3 is its own check, after.** Display USB out, SIG-6 plug in, the main board on
12 V at J10 and USB at J14. The glass lighting is V5 and GND. Once the main board's
console has printed `[J3 faucet] CONNECTED`, its `link` reads J3 `connected, flavor
synchronized` with frames arriving; `versions` names the display's build, and a tap
on the glass changes the main board's `flavor`. Over the link, `hsm-peripheral ota
logos-faucet` writes the same four logos.

The [pioarduino platform](https://github.com/pioarduino/platform-espressif32) for Arduino core 3.x, and [LVGL v8.4](https://github.com/lvgl/lvgl) for the UI. The JD9853 panel is driven through the GFX library's ST7789 driver plus a panel-specific init sequence; the AXS5106L touch driver lives in `src_faucet/axs5106l.cpp`. Rotation 0 puts the USB connector down on the faucet mount. Test commands over USB serial (115200 baud): `GET_STATE`, `TOGGLE`, `FLAVOR:n`, `GET_DIAG`, `BL:n` (raw backlight duty), `GET_VERSION`.
