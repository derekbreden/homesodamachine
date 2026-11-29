# Machine Display (Waveshare ESP32-S3-Touch-LCD-4.3B)

The soda machine's display: Big Blue on an 800×480 RGB panel under LVGL.
Both flavors stay in the left rail. A large portrait sits beside it on drink pages, and Settings uses that space for machine readings and controls.

## Board

[Waveshare ESP32-S3-Touch-LCD-4.3B](https://www.waveshare.com/wiki/ESP32-S3-Touch-LCD-4.3B)
— 4.3" 800×480 IPS RGB parallel panel (ST7262-class), GT911 capacitive touch,
CH422G I/O expander, ESP32-S3-WROOM-1-N16R8 (16 MB flash / 8 MB octal PSRAM).
Native USB (`0x303A:0x1001`); 7–36 V screw-terminal input off the 12 V bus.

## Rendering (tear-free)

This panel has no display controller — the ESP32-S3 streams every pixel out of
a PSRAM framebuffer by DMA, continuously. Naively writing that framebuffer
while it is being scanned (e.g. an animation) makes the scan-out DMA contend
with the CPU on the one PSRAM bus; the scanline FIFO starves and the image
shears (horizontal bands shift sideways). So the panel is driven through
`esp_lcd` directly (not Arduino_GFX, which only does a single framebuffer) with
two defenses:

- **Two framebuffers** (`flags.double_fb`, which is what the driver reads —
  `num_fbs = 2` is set beside it and validated against it): LVGL renders the
  buffer that the bounce path is not reading. `on_frame_buf_complete` releases LVGL only after the
  driver has copied one complete source frame and selected the next one. LVGL
  runs in `direct_mode` with its two draw buffers pointed straight at the two
  panel framebuffers: flush is zero-copy, and repaint cost follows the invalidated
  area instead of filling all 800×480 pixels for every small change.
- **Bounce buffer** (`bounce_buffer_size_px = width × 10`): the scan-out DMA
  reads from two small internal-SRAM buffers, ping-ponged and refilled from
  PSRAM in the background, so PSRAM write bursts can't starve the live scanline
  — this is what removes the shearing. 800 × 10 px at 16 bpp is 16,000 B each,
  and 48 of them span one frame.

The two 800×480 RGB565 framebuffers (~1.5 MB) live in PSRAM, so OPI PSRAM is
mandatory — the `esp32-s3-devkitc1-n16r8` board def in `platformio.ini` enables
it (`memory_type = qio_opi`, `-DBOARD_HAS_PSRAM`). `firmware/partitions_s3_front.csv`
is the 16 MB layout: two app slots and the `art` partition the animation is
mapped out of. The panel is initialized on a watchdog'd background task: if
`esp_lcd` ever blocks, `setup()` times out and `loop()` keeps serial alive, so
the board stays flashable without a manual BOOT-button recovery.

### Frame alignment at wake

[`esp_lcd_panel_rgb_local.c`](esp_lcd_panel_rgb_local.c) is a copy of the ESP-IDF v5.5.4 RGB
driver, compiled into this environment in place of the archive member; it differs from
upstream in six places, listed at the top of the file. Its scan ISR runs from IRAM, so
ordinary flash and PSRAM traffic cannot delay it, and it performs GDMA recovery only after an
actual bounce-buffer EOF shortfall or an explicit `PANEL:REALIGN`, never as routine work at
each VSYNC. The panel comes down before any flash write either way
([`main.cpp`](main.cpp)'s `otaStopPanel`), because the bounce fill reads PSRAM.
The application callback wakes a high-priority task; that task writes the
panel-control expander only when the shared I2C bus is free early enough in that
blank, otherwise it retries on the next one. Bounce-buffer completion—not
VSYNC—is the boundary that releases an LVGL framebuffer for reuse.

**LCD_RST is the panel's own**, on CH422G `EXIO3`. A wake pauses the lock
animation, turns the backlight off, and holds LCD_RST low for at least 20 ms. It
releases reset in a vertical blank, allows the panel's 120 ms recovery and four
more syncs and complete frames, then raises EXIO2 (both panel DISP and the LED
driver) in a later blank. An active lock remains still for another 200 ms before
its logo continues. This keeps panel-control edges out of the visible scan without
changing the 16 MHz pixel clock or normal rendering path.

`PANEL:KICK` runs that same non-blocking sequence without waiting for idle.
`GET_PANEL` reports completed frames and submissions, wake start/completion/stage,
VSYNC-phased action/retry counts, the bounce-buffer EOF shortfalls the driver caught,
frame wait timeouts, draw failures, and CH422G write failures. The live checker's
`--wake-cycles N` option repeats the actual dark-to-lit path and requires those
error counters to remain unchanged.

## Operation lock and animation

The On tap faucet animation uses the lossless
[`brand/display-animation.png`](../../brand/display-animation.png) sprite master.
Export its browser review with:

```
tools/run -- hsm-marketing animation-frames
```

The orange circle gently falls; the next bead grows beneath the outlet as the
falling one diminishes. The faucet stays still through the loop.
[Motion options](../../web/public/brand/motion.html) compares the exact display
frames with Pulse and Float. `hsm-marketing make-art enclosure` converts the
master PNG directly into the mapped `art` partition image during firmware
preparation. The [brand instructions](../../brand/README.md#regeneration) describe
explicit SVG regeneration and review. Boot and the explicit `LOCK:SHOW` diagnostic
use this full-screen animation. Normal pages and operational progress remain static
except where their displayed state changes.

Fill, Clean and Dry raise a full-screen touch shield as soon as Start is queued.
The rail and selected portrait remain visible beneath it; Back is gone and the task pane
offers only Stop. A pending operation reports that it is waiting for the main board. Progress and
time left begin with the authoritative answer. Unanswered starts keep the shield up
while querying; Stop is retried until an answer proves the operation ended.
Completed operations keep their result in the task pane for six seconds, with Back and
flavor selection available immediately.

A refill that stands latched at its pumping ceiling is named in the status this panel polls
(`StatusPayload::notice`). The machine cannot tell a supply that is shut off from a line that
has come off, and this panel is where someone can look, so it puts up **No water**: what to
check, **Not now** and **Try again** (`MSG_REFILL_RETRY`). The ask is put up once each time
the panel wakes and each time the latch is new; it waits while an operation lock, a live hold,
a running prime or another of this glass's own asks is up, and comes down by itself when the
main board stops naming the notice.

Boot opens with **Powering on · Getting everything ready.** for at least two
complete animation cycles. It then opens onto the main board's flavor selection
as soon as that state is known, with a six-second ceiling when J9 is absent.

On a warm restart, the Settings button shows an hourglass and a minutes-and-seconds
countdown below the tank temperature. The sand moves with the main board's reported time.
The display stays awake and the menu remains usable through the wait. A snowflake
appears when the compressor relay closes and clears when the cold loop comes to rest.

A machine that owes a sweep (`NOTICE_SWEEP`) opens from boot onto **Welcome**: the still
mark where the boot's animation stood and, in a card like the boot's but taller and out to
the mark, the step at the faucet, **Skip** and **OK**. **Skip** asks **Skip this step?** first, and its **Skip** sends
`MSG_SWEEP_SKIP`. From the count's target until the notice ends (`NOTICE_SWEEP_DONE`) the
welcome says **Done**, with **OK** alone. It is put up once each time the panel wakes and
again when the notice changes; it waits for an operation lock, a hold and an ask, and comes
down by itself when the main board stops naming the sweep.

**Move the machine** in Settings asks **Move the machine?** first, and its **Move** sends
`MSG_MOVE_BEGIN`. While the main board names the move (`NOTICE_MOVE`) the glass shows **Moving
the machine**: close the water shutoff and the cylinder valve, hold the faucet's lever over a
jug until water and hissing stop, unplug it and free its tubes. Under the steps is what the
reeds can say of the tank, at its low mark (`LEVEL_F_CARB_LOW`) or below it
(`LEVEL_F_CARB_BELOW`), and **Cancel** sends `MSG_MOVE_CANCEL`. The steps hold the glass while
the notice stands and come back after a restart, and the next power-up opens onto **Welcome**.
If the main board cannot begin the move, a message appears below the Settings rows.

## Build / flash

```
pio run -e esp32s3_front              # compile only
pio run -e esp32s3_front -t upload    # build + flash
```

The board enumerates over its own native USB, independent of the base ESP32's
UART bridge — flashing it does not disturb the rest of the system. If J9's V12 kept the
display powered while its USB cable was reconnected, ask the main board to make the USB
PHY detach and timer-wake:

```
hsm-peripheral display-usb
```

This is only an explicit development request over J9; no boot path sends it. The 500 ms
deep sleep powers down the ESP32-S3 USB Serial/JTAG PHY without pretending the unswitched
V12 rail can be controlled. The host tool waits for a fresh `0x303A:0x1001` attachment and
then requires `GET_VERSION` to answer. An old image that lacks the J9 request needs one
physical RESET or V12 cycle before it can be upgraded.

## Pin map (fixed by the board)

Verified against Waveshare's 4.3B schematic and board support. Several RGB
lines are ESP32-S3 strapping/special pins (GPIO0/3/45/46) committed to the
panel — do not repurpose them.

| Function | GPIO |
|---|---|
| RGB DE / VSYNC / HSYNC / PCLK | 5 / 3 / 46 / 7 |
| R0–R4 | 1, 2, 42, 41, 40 |
| G0–G5 | 39, 0, 45, 48, 47, 21 |
| B0–B4 | 14, 38, 18, 17, 10 |
| Shared I²C (SDA / SCL) | 8 / 9 |
| Touch INT (GT911) | 4 |

Panel timings: HSYNC fp/pw/bp = 8/4/8, VSYNC fp/pw/bp = 8/4/8, both syncs
idle high, `pclk_active_neg=1`, 16 MHz. The shared CH422G/GT911 bus runs at
400 kHz so a display-control write fits inside the eight-line vertical back
porch.

### CH422G I/O expander

The backlight and both resets hang off the expander, so the panel stays dark
until they are driven. The CH422G is *not* a normal single-register expander:
each "register" is its own 7-bit I²C address and takes one bare data byte (no
register pointer). Write `0x01` to `0x24` to make EXIO0–7 push-pull outputs,
then write the output byte to `0x38` where `EXIO_n = bit n`.

| EXIO | Line |
|---|---|
| EXIO1 | TP_RST (GT911 touch reset) |
| EXIO2 | DISP — LCD backlight enable |
| EXIO3 | LCD_RST (RGB panel reset) |
| EXIO4 | SD_CS (microSD; held high = deselected) |

The expander's open-drain outputs are a byte at an address of their own, and a clear bit pulls its
line low. OC0 lights the optocoupler behind the board's DOUT0, whose transistor then sinks the
status light's LED to ground; the LED runs from the strip's VIN terminal to DOUT0. The firmware
clears OC0 during bring-up, so the light comes on with the board and stays on while it runs,
with the glass lit or dark. The expander's reset state leaves every output off, so the light is
dark until this board runs.

## Idle backlight-off + touch

**The main board keeps the quiet stretch, across both glasses.** A finger on either
is activity for both, so they sleep and wake together; this panel runs no timer of its
own and sleeps when it is told to. A press that already sent a command is presence the
main board can see, and a press that stayed silent — a wake tap, a tap on nothing — sends
`MSG_TOUCH` so it counts too. Waking is immediate; a live hold, an operation lock and one of
this glass's own asks still hold the dark off here, which is this panel's own business, and a
phone's request does not. A pair left lit is a link that stopped talking, and is meant to read
as exactly that.

The first touch on a dark screen turns it back on, on whatever the dark left up (see the
ladder above). The difference from the faucet display is the backlight itself:

- **Nothing on this board writes NVS while the panel runs.** The 800×480 framebuffer
  lives in PSRAM (`flags.fb_in_psram`), and a flash write suspends the cache PSRAM is
  reached through, so the DMA refilling its bounce buffer faults on the next line —
  `Cache disabled but cached memory region accessed`, and the panic takes the USB PHY
  down with it (`hsm-peripheral display-usb` brings it back). The main board saves each
  flavor's ratio and logo, the selected flavor, and the machine's temperature unit.
- The faucet fades its backlight with PWM. This board's backlight is a *digital*
  line on the CH422G (EXIO2) — on/off only, no PWM. EXIO2 drives both the LED
  converter and the panel's DISP input; panel VCC remains at 3.3 V while the
  glass is dark. So the idle state is a clean backlight/DISP off, not a rendered
  dim.
- Touch is the GT911 on the shared I²C bus. Its address (`0x5D`/`0x14`) depends
  on reset timing, so it's probed at init; reset is released via CH422G EXIO1,
  INT is GPIO4. It's registered as an LVGL pointer indev, so it's ready for the
  real UX, not just wake. The first touch while idle is consumed (wake only).
- Bit 7 of `0x814E` is raised when the GT911 has a new frame and cleared by reading it.
  A 200 Hz background task reads all active touch points and queues edges into LVGL via
  `continue_reading`, so rapid taps and two-finger keyboard rollover are not lost during a
  panel flush. A lift after a hold (`>= 300 ms`) is bridged for 150 ms across dropped
  reports; shorter taps lift at once. `GET_DIAG` counts these as `stale=` and `bridged=`.
- A changed flavor arriving from the faucet returns flavor tasks to **On tap** and
  leaves machine settings open. It wakes the panel when needed. Repeated publication
  of the flavor already shown does not reset the idle timer. Active operation locks
  retain their target until the main board confirms the operation ended.

## Test screen

The bench camera ([`tools/panelcam.sh`](/tools/panelcam.sh)) reads this panel and maps its
photograph back onto the panel's own 800×480 grid, which needs a known picture. `test [s]` on
the main board's console (`MSG_TEST_SCREEN`) puts one over whatever is up, lock included, for
`s` seconds (default 120; `test off` ends it), and keeps both glasses lit for as long as it
shows. On black, the panel's own:

- a 2 px white frame on the outermost pixels;
- four 32 px white fiducials at pixels x 16..47 and 752..783, y 16..47 and 432..463 — centres
  (32, 32), (768, 32), (32, 448) and (768, 448) in continuous coordinates, where pixel i spans
  [i, i+1);
- a 1 px cross through (400, 240) — column 400 for y 230..249, row 240 for x 390..409 — left
  out of a fit as its check, with nothing else between y 216 and 267;
- an eight-step gray wedge, 64×48 each, x 144..655, y 56..103, asked for at 0, 36, 73, 109,
  146, 182, 219 and 255 and shown as RGB565 rounds them;
- red, green, blue, cyan, magenta and yellow, 64×48 each, x 208..591, y 112..159;
- every colour the interface draws, 64×48 each, x 80..719, y 168..215: `COL_BLUE` 1749d1,
  `COL_CARD` 10319c, `COL_CARD_ON` 315fdb, `COL_ACCENT` ff9152, `COL_TEXT` ffffff, `COL_DIM`
  dce6ff, `COL_OFF` 6287e0, `COL_GOOD` ff9152, `COL_WARN` ffb183, and a 50% gray 808080 — the
  flat patches a camera-to-panel colour fit is made from;
- 1 px vertical stripes, 1 px horizontal stripes and a 2 px checkerboard, 64×64 each, at
  x 240, 368 and 496, y 268..331;
- `PANELCAM TEST` and this board's firmware version under them.

`TEST:<s>` on this board's own USB console shows it without the main board.

[`hsm-peripheral panelcam-rectify`](/tools/hsm/peripheral/src/panel.rs) reads the fiducials' centres, the
stripe blocks at x 240..303 and 368..431, y 268..331, the palette row at x 80 + 64k, y 168..215 in
the order drawn here, and the wedge's black and white ends at y 56..103; move any of them and it
has to follow.

## USB-serial commands (bring-up / diagnostics)

Newline-terminated, 115200 baud over the native USB CDC:

- `GET_VERSION` → `VERSION:ENCLOSURE=<fw>`
- `GET_STATE` → main-board-owned flavor, synchronization / durability / pending
  state, operation lock, idle and page
- `GET_DIAG` → a packet-bounded `DIAG:` health line followed by `DIAG_UI:` and
  `DIAG_SYS:` detail: page / sub-view / idle / lock, link and queue health,
  render high-water, flavor replication, touch, memory,
  backlight, animation frame and uptime
- `GET_PANEL` → completed frame/submission counts, wake stage and completion,
  VSYNC-phased panel-control actions, caught EOF shortfalls, draw/frame timeouts, and
  CH422G write errors
- `BL:0` / `BL:1` → backlight off / on (drives CH422G EXIO2)
- `LIGHT:0` / `LIGHT:1` → status light off / on (drives CH422G OC0, the board's DOUT0)
- `IDLE:0`..`IDLE:3` → wake, or take a rung of the idle ladder without waiting it out
- `PAGE:0`..`PAGE:3` → On tap, Prime, Fill, Clean;
  `PAGE:4` → Settings, `PAGE:5` → Water & sensors, `PAGE:6` → Wi-Fi, `PAGE:7` → Wi-Fi keyboard preview
- `FLAVOR:0` / `FLAVOR:1` → select through the same main-board-owned path as a card tap
- `EDIT:<1|2>[,<image 0..3>]` → open a flavor's own page, and take one of its logos:
  the same ratio and image-assignment handlers the screen uses
- `LOCK:SHOW` / `LOCK:HIDE` → exercise the reusable operation lock
- `TEST:<s>` → the camera's test screen for `s` seconds; `TEST:0` ends it
- `PANEL:KICK` → the wake sequence — dark, reset at VSYNC, four clean
  frames, light, quiet, then any active lock animation
- `PANEL:REALIGN` → request one RGB DMA recovery at the next VSYNC
- `PRIME:START:<1|2>` / `PRIME:STOP` → the pad's own handlers, without a finger on
  the glass: same frames, same ticks, same readouts
- `FILL:START:<1|2>` / `FILL:STOP` → the confirm page's START and the lock's STOP,
  without a finger on the glass: same frame, same answer, same lock
- `CLEAN:START:<1|2>` / `CLEAN:STOP` → the same for the clean cycle
- `AIR:DRY` / `AIR:STOP` → the bench's and the factory's dry cycle, and the lock's STOP
- `STATUS` → ask the base for one `StatusPayload`
- `PUMP` → one `MSG_PUMP_RUN { B, 1000 }`
- `LINK` → RX/TX GPIO and the frame counters
- `RS485:<text>` → send text to the base as `MSG_TEXT`
- `RS485:SWAP` → exchange the RX/TX GPIO and report which way round it now runs
- `RS485:LOOP` → transmit and report whatever returns on this board's own receiver
- `RS485:RAW` → print the UART's bytes for 4 s, below HDLC
- `RS485:REINIT` → release both pads and bring the link up again

## RS485 link to the base ESP32 (J9 / SIG-7)

The onboard SP3485 is on **GPIO43/44** at 460800 8N1, wired to the main board's **J9**
(`B · A · GND · V12`) — the same 4-wire loom carries the pair and the 7–36 V input.
Direction switching is automatic at both ends, so there is no DE line; the board's own
120 Ω termination is a DIP switch, off as shipped, and the base carries R6 across the
pair.

GPIO43 is U0TXD and the bootloader leaves UART0 holding the pad. UART1 maps it as its RX
all the same and then reads the pad's own driver rather than the transceiver — `RS485:RAW`
logs zero bytes across a window the base is transmitting in. `j9Begin()` calls
`gpio_reset_pin()` on both pads first, and the same window then logs the whole frame:
`7E 16 01 8F DF 7E` — flag, `MSG_RESP_PUMP_DONE`, channel 1, CRC16, flag.

The ROM's fixed UART0 direction is opposite the board wiring: TX43 drives the
transceiver's receiver output and RX44 samples its driver input. The ROM can neither hear
nor answer through J9. A J9 development command therefore requires the display application;
an unavailable application requires the physical RESET button or a V12 cycle.

This board's transceiver keeps its receiver off while driving: with a pin that provably
receives, `RS485:LOOP` still reads `no echo`. The base's U7 has `/RE` tied to GND and does
hear itself, and cancels that a layer below its own HDLC.

The transport is `HdlcLink` — TinyProto's framing layer, CRC16, no connection and no
keepalives. `ProtoLink`/`Fd` is what the RP2040 and S3 UARTs run; on a shared pair its
two ends collide on their own schedules and fall out of CONNECTED every 2 s.

Flavor state follows J9's controller-answer-only rule. The display sends
`MSG_FLAVOR_QUERY` every 250 ms while lit and every 500 ms while dark, with only
one request outstanding. A local card press repaints first and queues a tokenized,
absolute `MSG_FLAVOR_SELECT`; retries reuse the token and are silent. The main board
answers every query or selection with its authoritative value and persistence flags.
This polling turn also carries faucet-originated changes from J3 to this display.

The main board answers and never volunteers, so everything it has to say — a pump
that finished, a prime that timed out, both glasses waking — waits for a turn this
board's poll gives it. A pair that stops carrying therefore silences the machine
rather than only this screen, and it stops carrying no less readily while this glass
is dark. So the transport watchdog is armed by a transmission rather than by the
backlight: the first frame sent into a silence dates it, anything arriving clears it,
and three seconds unanswered rebuilds `Serial1` and both pads. It shares the prime
path's 2 s backoff, since both reinit the same pair.

Idle is the one piece of main board state that moves with nobody touching anything,
so it is asked for again every 5 s rather than once per link session — an announcement
that lost its turn is otherwise gone, and a glass would hold the wrong answer until
something else changed. A press here is presence the main board keeps for both glasses;
`MSG_TOUCH` is repeated until an idle state comes back agreeing the machine is awake,
and until it does, the dark is held off so a sleep published before the touch was heard
cannot undo the wake.

## The interface

The design exploration Big Blue grew from is in Git at [`cf0a482b56`](https://github.com/derekbreden/homesodamachine/blob/cf0a482b56/future/enclosure-display-studies/README.md).
The sixteen-direction colour and type study is in Git at [`1f82ea00a5`](https://github.com/derekbreden/homesodamachine/blob/1f82ea00a5/firmware/src_front/studies/interface-variations/README.md).
The palette is cobalt `#1749D1`, navy `#10319C`, ice `#DCE6FF`, and orange `#FF9152`.
One **Settings** button fills the rail from the bottom of flavor 2 to the edge of the
glass. The gear sits above the tank temperature. Cooling activity appears underneath.
When the machine is idle, the gear and temperature sit together in the center. Touching
anywhere in the button opens the Settings overview. On a flavor page the button sits on
navy with a fine rule above it. On Settings and Water & sensors its cobalt background
continues across the page and the rule disappears.

**The flavor on tap** has a checkmark. Beside the full-height portrait, the flavor's
ice-colored cell joins the portrait and holds the large number with the check underneath.
When a machine page takes the portrait's place, both flavor cells are navy. The on-tap
thumbnail returns in full color, with a light check beside its number. The other flavor
keeps its muted thumbnail and white number. Tapping it puts that flavor on tap. While
the machine's selection is unknown, both thumbnails appear in color with their numbers.

**At rest** the pane runs the glass's full height, with the
reservoir's caption and gauge at its top, then Fill, Prime and Clean, and apart from them
Change image and Ratio, each a full-width row with a chevron that opens its task's page. A
hairline parts two rows of one group, and none stands above the first row, between the groups
or under the last.

**A task's page** (Fill, Prime, Clean, Ratio or Change image) and the **phone request page**
have **Back** in the band over the pane: a chevron pointing left and the word, over a hairline
on the band's last row. A pending **Phone request** has its own target at the upper right.
Back returns to rest. It is gone while
an operation is pending or running and while a finger holds Prime, when Stop or the held pad is
the pane's one control.

**Settings** opens to the right of the flavor rail. **Temperature unit** offers **°F** and
**°C** directly below the cooling card. Its Back band returns to On tap.
**Wi-Fi** scans nearby 2.4 GHz networks on the faucet display's radio, joins secured or open
networks through the full-screen keyboard (or **Other network...**), shows live connection status,
IP address and signal strength, and lets the user forget a saved network. **Water & sensors**
opens the detail view, where **‹ Settings** returns to the overview. All three views keep the live
rail button highlighted.

| Page | Contents |
|---|---|
| On tap | the selected reservoir's reading, then Fill, Prime, Clean, Change image and Ratio |
| Ratio | concentrate : water, with a bounded minus/plus stepper |
| Change image | available customer uploads, then four factory defaults; four per page, Previous/Next and actual position |
| Fill | instructions, Start filling, authoritative progress and Stop |
| Prime | shared main-board session and Hold to prime |
| Clean | three rinse cycles, authoritative progress and Stop |
| Settings | tank wall temperature, cooling state, temperature unit, Wi-Fi, Water & sensors, Move the machine, and Forget trusted phones |
| Wi-Fi | live 2.4 GHz network list with signal bars and locks, connected IP/signal card, Other network entry, Forget confirmation, and full-screen QWERTY/number/symbol keyboard |
| Water & sensors | labeled level-switch diagram, tank wall and cooling coil readings, probe count, and water refill status |

Ratios appear only on the Ratio page. Image assignments and ratios are saved by the
main board and shared with the faucet. Missing uploaded images are unavailable choices;
an empty customer page explains where to add images. Choosing an image keeps the picker
open. Every page entry clears an armed image press so a remote flavor change cannot
apply a pending choice to another channel.

The portrait uses the native 172×320 image from the store. At boot and after an image
update, the display caches rail and picker renditions in PSRAM. The inactive rail picture
uses a separate copy with Rec. 709 luma blended over the rail's navy. Factory and uploaded
pictures take the same path.

Either flavor and the space around the flavor buttons return to On tap. On a flavor page the portrait
and Back also return there.
Selecting a different flavor queues a causal prime cancellation before the new selection.
A held prime takes Back away, keeps the flavors, rail and portrait as its exits, and blocks
Settings. Fill, Clean and Dry intercept every touch except Stop from the queued Start through
the authoritative terminal answer. Their result cards restore navigation immediately.

Changing flavor at the faucet keeps the current Settings view open.

Text is Montserrat, 20 px and up. Pages are built once; navigation changes visibility.
Routine unchanged main-board replies do not repaint the portrait, selection or gauge.

### Main-board console preview

These commands cross J9 through the same UI handlers as touch:

```text
ui choose           # On tap
ui choose a         # flavor A ratio
ui choose a go      # flavor A image picker; no actuator
ui fill a           # Fill instructions; no actuator
ui prime a          # shared prime-ready session; pump waits for a hold
ui clean a          # Clean instructions; no actuator
ui settings         # Settings overview
ui settings a       # Settings -> Wi-Fi network list
ui settings b       # Settings -> Wi-Fi password keyboard preview
ui settings b go    # Wi-Fi password keyboard typing-burst preview
ui notice           # the notice standing: No water, Welcome, or Moving the machine
ui notice no        # Welcome's Skip, which asks first; then go is Skip and no is Cancel;
                    # on Moving the machine, its Cancel
```

`go` starts an operation on Fill or Clean. On Choose, it opens the image
picker. The existing diagnostic rail IDs remain stable.

### Sleep and touch

The main board owns the shared quiet interval and first darkening. After two minutes
dark, flavor tasks return to On tap. After ten minutes dark, every page returns to On tap.
`IDLE:0`..`IDLE:3` exercise these stages. A wake touch is consumed; it wakes without
triggering an action.

Navigation responds to a press. Start/Stop and an ask's two answers require a release on
their target; sliding off cancels the click. Prime stops on release or slide-off. An image press commits on
a still hold of 150 ms or on lift and is canceled by movement or page dismissal.

### Prime

**Prime opens one shared prime-ready session for the selected flavor.** The main board owns
its selected channel and complete `OFF` / `READY` / `RUNNING` state. The faucet wakes into
the same mode, and either display can own one held run at a time.

```
MSG_PRIME_SESSION_SET        { ACTIVATE|CANCEL, channel, sessionToken }
MSG_PRIME_SESSION_QUERY      { sessionToken }
MSG_PRIME_SESSION_HOLD_START { channel, sessionToken, holdToken }
MSG_PRIME_SESSION_HOLD_TICK  { channel, sessionToken, holdToken }
MSG_PRIME_SESSION_HOLD_STOP  { channel, sessionToken, holdToken }
MSG_RESP_PRIME_SESSION       { phase, channel, owner, outcome, elapsed,
                               revision, sessionToken, holdToken }
```

The activation token names one visit to the hold screen; every physical press gets its own
hold token. A duplicate frame is a no-op, a delayed START after its STOP cannot revive the
pump, and source identity comes from J9 or J3 rather than from a payload. The base answers
each machine display turn with at most one complete state. `RUNNING`, `STOPPED`, `TIMEOUT`,
`LIMIT`, `REFUSED`, `CANCELED`, and `SESSION LOST` therefore mean the same thing on both
pieces of glass.

While held, a heartbeat goes out every 500 ms and the main board stops an unanswered hold
after 2 s. The machine display renews the ready session on its 250 ms active / 500 ms dark poll;
the main board closes it after 5 s without that exact token. The hold pad reports its
owner, acknowledgement, outcome and connection state.

An unanswered START resets the J9 transport once and retries the same token. A lost STOP or
CANCEL is retried until exact main board state, or a strictly newer state in that same
session, proves it terminal. `GET_DIAG` reports those recovery counts and the main board's
one-reply-per-turn audit.

### Fill

**Fill → Start filling** sends `MSG_FILL_START { channel }`, and the main board
opens that channel's funnel path — its three valves — and draws with its pump what
was poured into the funnel on the enclosure's top face down into the chilled
reservoir. The main board owns the run and answers START, `MSG_FILL_QUERY` and
`MSG_FILL_STOP` with a complete `FillStatePayload`; it queues every change it makes on
its own — the draw finishing, the reservoir's full reed closing, a fault — for this
display's next turn.

The Stop-only task shows Drawing in concentrate, a progress bar and seconds left.
The main board is queried every 500 ms. Filled, Full, Stopped and fault outcomes remain
readable for six seconds while navigation is restored. Refusals appear on the Fill page.

### Clean

**Clean → Start cleaning** sends `MSG_CLEAN_START { channel }`, and the main
board draws the funnel through that channel and out through the faucet, then puts tap water
through it three rounds over: pumped into the reservoir until its full reed closes, then
pumped out through the faucet on the dispense path until its empty reed closes plus an 8 s tail. The
confirm page says to set a pitcher under the faucet first and asks for nothing in the funnel.
Water there matters only when the flavor changes, so the install guide's Change a flavor is
what asks for it.
The main board owns the cycle and answers START, `MSG_CLEAN_QUERY` and `MSG_CLEAN_STOP`
with a complete `CleanStatePayload`; it queues every step it moves to and every ending for
this display's next turn.

The Stop-only task shows Flushing, progress across the complete cycle, "funnel to faucet" or
the round and flow direction, and the main board's estimated time left. Queries repeat every
500 ms. Clean, Stopped and fault outcomes remain readable for six seconds while navigation
is restored. Refusals appear on the Clean page.

### Dry

**`AIR:DRY`** on this board's USB sends `MSG_AIR_START { DRY }`, the cycle the main board's
console starts with `dry`. It dries the flavor lines at the bench or the factory, with a
container under the faucet; nothing on the glass starts it. The main board runs air in then
through to the faucet on channel A, then on channel B — the four purge states that sweep every
segment of the flavor manifold but the two reservoir draws
([`/hardware/topology/fluid-topology.md`](/hardware/topology/fluid-topology.md)) — and
answers START, `MSG_AIR_QUERY` and `MSG_AIR_STOP` with a complete `AirStatePayload`. A
refusal is printed on this board's USB.

The full-width machine task shows Drying, progress across four steps, flow direction,
Stop and the main board's time estimate. Dry and fault results restore navigation and
remain visible for six seconds. A console air purge uses the same operation surface.

### Rendering

Boot and `LOCK:SHOW` use the 10 fps animation timer. Fill, Prime, Clean, Ratio, images,
On tap, Settings and the welcome repaint only when their displayed state changes. `GET_DIAG` exposes
loop and rendering counters for live measurement.

### Level and ratio

The selected reservoir's four segments come from the main board's reed-derived level:
none at empty, all four at full. They are cells in one outline under the caption, lit white
for the known amount and sunk for the rest; the caption reads Reservoir, or Reservoir empty at
the empty reed. An unavailable or unanswered reading dims the outline, leaves it empty and
says No level reading. During a reported pour the portrait's caption reads Pouring. While
the selection is not known it reads Connecting, at a smaller size that fits the portrait
panel, on the same baseline.

A step on the Ratio page sends that flavor's ratio as `MSG_RATIO_SET_ONE`; the main board
keeps the other flavor at what it holds and answers with both. The status poll carries
changes made elsewhere, and while a step's answer is owed an older value cannot overwrite the
local step.

While the Ratio page is up the faucet shows the same flavor's ratio, with More flavor and
Lighter buttons of its own; it goes back to its picture when this page goes. This glass
states its visit to the page to the main board (`MSG_RATIO_SESSION_SET`, a token for the
visit) when the page comes up and on the poll's pace while it stands, and closes it when the
page goes. Each statement is answered with the visit and both ratios, so a step at the
faucet shows here within a statement.

### Settings and cooling

The overview pairs the **Tank wall** reading in whole degrees with the controller's cooling
state. **Temperature unit** changes the enclosure and phone together. The main board saves
the selection with the flavor settings. The enclosure reads the unit over J9 while awake
and sends a change against the revision it last received. The selected button and readings
follow the machine's answer. A dropped answer is recovered by the next read, and the row
shows when a change is unconfirmed or storage is unavailable. An older main board keeps
the Fahrenheit readout with the unit controls dimmed.

A timed startup wait shows the time
until the compressor starts. A later protective restart wait says **Cooling soon**. The
display distinguishes a running compressor, an idle loop, freeze protection, a missing
probe, and a controller that has stopped answering. The compact readout on every flavor
page uses the same sample. An untimed restart hold shows the hourglass alone. A warning
triangle points to the explanation in Settings when a fault or protection stops cooling.
A missing tank reading shows two dashes and the selected unit in the rail. Each available
probe keeps its own reading.

**Water & sensors** shows the tank wall and cooling coil to one decimal place in the
selected unit, the number of probes
detected and the water refill state. The side view locates the four level switches for each
flavor and the two on the carbonator. A filled dot marks a closed switch. The diagram clears
and its caption reports a missing reading when the controller marks the levels invalid or
the status frame expires. A console-injected reading marks the Settings header
**Simulated readings** on both views.

### Trusted phones

Any phone reads the machine; changing it takes a phone the faucet trusts, and a tap on either
glass trusts one. The faucet runs each request and the main board carries it here as
`MSG_TRUST_SHOW { askId, reason, channel, kind }`. A request wakes a dark glass and puts
**Phone request** at the upper right, above the reservoir gauge on Home and at the end
of the header on other pages. The button clears when its request page opens. The lock
and local confirmations take precedence, and a live hold or running prime disables it.

A tap opens the request's own page beside the portrait: the title and body
[`trust_text.h`](../lib/proto_link/trust_text.h) gives it, with **Don't Trust** beside
**Trust**. Either sends `MSG_TRUST_ANSWER { askId, trusted }` and closes the request.
`MSG_TRUST_CLOSE { askId }` closes it when it was answered at the faucet, timed out or the phone
left, and a request still standing here closes on its own in [`main.cpp`](main.cpp)'s
`askService()`. The page then reads **No request waiting**. A new request replaces the one up,
and a repeat of it changes nothing.

The rail, the resting rows and Back stay available while a request stands, and a request never moves
the glass to another page. It does not hold the dark off here. This glass's own asks do:
**Forget all trusted phones?**, **No water**, **Skip this step?** and **Move the machine?**.

**Forget trusted phones** in Settings asks **Forget all trusted phones?** before sending
`MSG_TRUST_FORGET`. The response from the faucet gives the number of phones forgotten.
That result appears below the action rows for `FORGOT_MS`.

## Integration seams (not implemented)

- **Dispense and carbonation state** beyond the locked-operation messages.

## Power and USB reattachment

J9 is `[B, A, GND, V12]` — this panel takes 12 V from the main board over the same
connector that carries the RS485 pair. With its own USB also plugged in it has two supplies,
and reconnecting the cable while J9 keeps the board powered can leave the USB device absent.
`J9.V12` runs straight to the board's V12 island with no switched load in its path.

[`hsm-peripheral display-usb`](/tools/hsm/peripheral/src/serials.rs) sends the explicit `display usb` development
request through the main board. The display acknowledges it, enters 500 ms of timer-wake deep
sleep, and therefore powers down the S3 USB PHY long enough for the host to observe a real
detach and fresh attachment. It does not switch V12 and nothing sends this request during a
production boot. [`hsm-peripheral boards`](/tools/hsm/peripheral/src/serials.rs) offers that command when it sees the
main board but not the S3.

The request requires the display application to be running and answering on J9. A missing,
old, or wedged display application still needs the panel RESET button or a physical V12 power
cycle for that boot.

## Sound

This panel has no sounder. The machine's one voice is U8 on the main board, so a finger
landing on this glass becomes a sound only by crossing J9 as `MSG_SOUND_PLAY`.

It is sent on `LV_EVENT_PRESSED`, not on the click, so the round trip hides inside the
finger's own dwell and the tick lands where the finger did rather than where it lifted.
Nothing is sent back — an ack would double the traffic in order to acknowledge a tick.
Every button on this panel is made by `mkBtn()`, so the hook lives there and nowhere else:
one place, and any button added later gets it without anyone having to remember.

The tick means **your touch registered**, not "that worked". Outcomes — refused, finished,
faulted — are the main board's own sounds. A touch that begins on a dark screen is withheld
from every widget by the wake latch, so waking the panel does not tick.

None of it reaches the gas alarm. See [`../src_appliance/README.md`](../src_appliance/README.md).
