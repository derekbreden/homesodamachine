# The appliance controller

The firmware the machine runs. It is on the main board's own WROOM (U1) — the one
[`pcba.tsx`](/hardware/pcb/pcba/pcba.tsx) describes — flashed through its CH340B
over USB-C at J14. The procedure it answers to is
[`firmware-and-commissioning.md`](/hardware/assembly/firmware-and-commissioning.md); the
state it boots to is the one
[`acceptance-and-burn-in.md`](/hardware/assembly/acceptance-and-burn-in.md) opens against.

`src_pcba_bench/` runs on this same WROOM and is a different instrument: a bare board,
once per fab batch, with the manifold unplugged.

## What runs today

The glass-facing operations are one flavor pump, the funnel fill and the clean cycle; the dry
cycle, which dries the flavor lines, is a bench and factory command the glass shows. The main
board also establishes and reports the safe I/O foundation the next connected bench uses.

- **The pour.** Carbonated water flowing at the faucet opens the selected channel's dispense
  path — its draw and its flavor tube, `DispenseA/B` — and bursts that channel's pump into the
  stream on a duty cycle that follows the flow. The DIGITEN meter's falling edges are counted
  on an interrupt at IO25 and read every 50 ms; a cycle's on and off times are locked at its
  start from that reading and the channel's ratio, which [`/firmware/README.md`](/firmware/README.md)
  "The pour" puts in numbers. A reading of zero inside a cycle sends it into a second's cooldown
  with the pump off, and a cooldown that ends with nothing flowing closes the path; a meter that
  never stops pulsing ends the pour at 120 s on `fault`. Nothing is injected while
  another operation runs, while the expanders are unverified, or under the gas alarm — the
  water still pours. `flow <n> [s]` stands in for the meter on a bench with no water in it.
- **The air cycles.** The funnel dry and open to air, a pump carrying air along the flavor
  path one topology state at a time. `dry [s]` from the console, or `MSG_AIR_START { DRY }`
  from the enclosure display's `AIR:DRY` bench command, dries the flavor lines: Air Purge In
  then Air Purge Through on channel A and then on channel B — every segment of the flavor
  manifold but the two reservoir draws is swept, what the air displaces leaves at the faucet,
  and neither reservoir is drawn on
  ([`/hardware/topology/fluid-topology.md`](/hardware/topology/fluid-topology.md)). `purge
  <a|b> [s]` runs Air Purge In then Air Purge Out on one channel: air into the rinsed
  reservoir, then the reservoir out the faucet until its empty reed has opened and the tail
  has drawn the line clear ([`acceptance-and-burn-in.md`](/hardware/assembly/acceptance-and-burn-in.md)
  §9). In and Through run 20 s and 30 s; Out runs the clean flush's 248 s or its reed. Every
  answer, step and ending is an `AirStatePayload` on `MSG_RESP_AIR`.
- **The clean cycle.** `MSG_CLEAN_START` from the enclosure, or `clean <a|b> [rounds] [s]`
  from the console, first draws the funnel through the channel and out of the faucet — V-B,
  its select and its flavor tube, `AirPurgeThroughA/B` — with the pump on for 141 s: the
  slowest rated head empties a full 698 mL funnel in 110.2 s, and the dry cycle's 30 s on this
  path draws the line behind it clear. A dry funnel gives it air; water poured in before a
  flavor change rinses the funnel's path, which no other step reaches. Then it puts tap water
  through the channel three rounds over. A round opens the channel's tap-water path — V-A, its
  select and its return, `CleanWaterFillA/B` — with the pump on, pumping regulated tap water
  into the reservoir until the full reed closes or 240 s pass; then its dispense path
  — its draw and its flavor tube, `CleanFlushA/B` — with the pump on, out through the faucet
  until the empty reed closes — the float down at the reservoir's empty mark — and 8 s more
  have drawn the flavor tube clear, or 248 s pass. These limits cover the 1.37 L reservoir
  at the slowest rated 380 mL/min, with line allowance and the flush's 8 s tail.
  Before each water fill, a fresh reed read
  skips a full reservoir directly to the flush. Between steps the pump stops and V-A closes
  immediately; the remaining valves stay open for a quarter second of coast-down, then close
  before the next path opens. An expander fault stops the cleaning motor before the driver's
  emergency valve park and ends the cycle as a fault, including faults found by a console
  health read or the cold loop. It is refused on the same grounds as the fill, and
  every answer, every step and every ending is a complete `CleanStatePayload` on
  `MSG_RESP_CLEAN`, which carries the round, the step, the step's clock and an estimate of the
  minutes left; `MSG_CLEAN_QUERY` reads it back and `MSG_CLEAN_STOP` ends it after the settle.
- **The funnel fill.** `MSG_FILL_START` from the enclosure, or `fill <a|b> [s]` from the
  console, opens the channel's funnel path — three valves, `FunnelFillA/B` in
  [`machine_policy`](/firmware/lib/machine_policy/machine_policy.h) — and draws with that
  channel's pump what was poured into the funnel down into its chilled reservoir. A run
  draws for a planned 80 s — a 440 mL bottle at the slowest rated KPHM600 head, with the
  line behind the funnel drawn clear — and ends the moment the reservoir's full reed
  closes. The pump stops a quarter-second before its valves close, so a head never turns
  against a shut outlet. It is refused while anything else runs, while the expanders are
  unverified, and under the gas alarm; every answer and every ending is a complete
  `FillStatePayload` on `MSG_RESP_FILL`, and `MSG_FILL_QUERY` reads it back.
- **A shared prime-ready session.** Service → Prime → a flavor on the 4.3B enclosure display
  opens a main-board-owned session and wakes the faucet into the same mode. Either display
  can hold its pad to run that selected pump; tokenized `MSG_PRIME_SESSION_*` controls keep
  retries idempotent and the complete absolute state is mirrored to both displays. A hold
  opens that reservoir's draw and outlet valves (V-E and V-G, or V-H and V-J) before the pump
  starts, and every ending stops the pump before they close. The pump stops on lift, a hold
  heartbeat more than 2 s late, loss of its owning faucet connection, expiry of the
  enclosure's 5 s session lease, or the 60 s ceiling. A hold is refused while anything else
  runs, while the expanders are unverified or under the gas alarm, and a hold that meets an
  I/O fault or a gas trip ends refused.
- **A bounded run from the console.** `pump <a|b> [ms]`.
- **The shared flavor selection.** A faucet tap reaches J3, or an enclosure card tap reaches
  J9, as an absolute flavor and request token. The main board acknowledges its authoritative
  selection, makes the UI tick once, persists namespace `selection`, key `flavor`, and
  publishes the revision to the other display. A main board with no stored value adopts the
  faucet's saved boot-logo candidate on its first synchronization; an established main board
  wins.
- **Status.** `MSG_STATUS_REQ` is answered from cached main board state with uptime, heap,
  J9 frame counts, the MQ-6 divider, which operation is live, both reservoirs' reeds and
  gauges, the carbonator's two reeds, and what each channel pours at. The USB `status` command
  additionally verifies both expanders and reads all ten reed inputs on demand.
- **Temperature units.** The enclosure and companion app share one display preference.
  It defaults to °F. A change uses the same revision and deferred NVS save as a picture
  selection. The unit has its own key so older firmware can still read and save the original
  settings. The tank and coil continue to report tenths of a degree Celsius over the wire.
- **Reservoir level.** Both reed columns and the carbonator's reeds are read once a second
  while the machine is idle and every quarter second by any operation that moves a level, and
  each reservoir's gauge is kept from them: the reed the float was last seen at, and which way
  the machine was moving it (`machine_policy::ReservoirLevel`).
- **The ratio.** What each channel pours at is held here with the machine's other settings
  ([`settings.cpp`](settings.cpp)) and read by the dispense. It is set one channel at a time as
  `MSG_RATIO_SET_ONE` — a step on the enclosure's Ratio page or on the faucet's, or a phone —
  or by `ratio <a|b> <n>` on the console. A step from the faucet ticks here, since that glass
  has no sounder.
- **Ratio on both glasses.** While the enclosure has a flavor's Ratio page up, it states
  that visit on its poll (`MSG_RATIO_SESSION_SET`, OPEN with a token for the visit), and the
  faucet shows the same flavor's ratio for as long as the visit stands. The main board holds
  it open for a lease after each statement
  ([`ratio_session_policy.h`](/firmware/lib/proto_link/ratio_session_policy.h)), answers each
  statement with the visit and both ratios (`MSG_RESP_RATIO_SESSION`), and sends the same to
  J3 as it changes and on the heartbeat. The enclosure closes it when the page goes (CLOSE with
  the token), and a visit whose statements stop lapses with its lease and opens again on the
  next one. The faucet only reads it. `ratio` says whether one is open.
- **A phone.** What a phone asks through the faucet's radio arrives on J3 inside
  `MSG_BRIDGE_REQ`, and `faucet_link.cpp` holds the whole list of what it may ask: status,
  the selection, a channel's ratio, the fill and the clean cycle, sound, Prime's session,
  ending that session, opening a flavor's Prime page on the enclosure, and the machine's
  record an entry at a time.
  Each is answered inside `MSG_BRIDGE_RESP` with the frame the same request gets on J9, and
  anything else is refused. Every fill and clean change goes to J3 as well, under request
  id 0, so a phone follows a run whoever started it; the enclosure follows one a phone
  started the way it follows the console's. Which phones may change anything is the
  faucet's to keep; this board carries the faucet's trust ask out to the enclosure
  (`MSG_TRUST_SHOW`, `MSG_TRUST_CLOSE`, `MSG_RESP_TRUST_FORGET`) and the enclosure's answer
  and **Forget trusted phones** back (`MSG_TRUST_ANSWER`, `MSG_TRUST_FORGET`), and keeps
  none of it.
- **Sound.** The whole vocabulary below, the volume and quiet-hours settings behind it,
  and the gas alarm that none of those settings can reach.
- **An update on trial.** An image that arrived as an update confirms itself once the loop
  has turned for `kUpdateTrialMs` and its boot is in the record, at an idle and quiet moment.
  Until then the bootloader still holds the image before it and returns to it on any
  restart, so a build that cannot stay up undoes itself. The record notes the image kept.
- **The record.** Every pour, refill draw, compressor run, fill, clean cycle, air cycle,
  prime and sweep is noted as it ends — what ran, for how long, and how it ended — beside every boot
  with its reset reason, the gas alarm, the valve drivers going unverified and coming back,
  and the cold loop losing its probes or reaching the freeze cutout. `log` reads it back; [The record](#the-record) is how it is kept.

At boot both MCP23017 output latches are cleared before Port A becomes output, their complete
safety configuration is read back, and Port B gets the internal pull-ups the reed looms rely
on. Every operation that opens a valve opens one topology state at a time, at most three
valves, and parks them the instant a write or a reed read fails. The condenser fan turns with
the compressor, and under the self-test; both relays are driven, relay #1 by the cold loop and
relay #2 by the refill.

## The cold loop and the refill

Two probes share the 1-wire bus on IO26 and are told apart by family code: the DS18B20 (0x28)
on the carbonator wall carries the setpoint band, the DS18S20 (0x10) at the coil's suction end
carries the freeze cutout. `onewire.cpp` enumerates the bus by SEARCH ROM, CRC-checks every
ROM and every scratchpad, and never waits out a 750 ms conversion inside a call. The decision
is [`cold_policy.h`](/firmware/lib/machine_policy/cold_policy.h), which reaches no Arduino:
the band, the cutout and its recovery, the compressor's minimum off- and on-times, and the
parking of relay #1 on any reading that is missing, stale or fails its CRC. `millis()` restarts
at 0 on a boot, so a board that restarted holds the full minimum off-time before its first start.

The refill is [`refill_policy.h`](/firmware/lib/machine_policy/refill_policy.h). CLO closing is
debounced, then held in `Queued` for as long as a dispense window is open or another operation
owns the manifold; a draw runs `ST_REFILLING` with V-K open and relay #2 closed until CHI, a
ceiling on pumping time, or a pour — which stops the draw before it opens its own path. Two
reeds can close together in an RC62 activation overlap; the high reed keeps refill off.
Once the water has fallen through the low reed a refill is owed until the high reed pays
it. Below the low reed's window no reed is closed, so nothing a later reading shows could
raise the ask again; it is therefore kept through a pour, through reeds that cannot be read,
and, in flash ([`refill_store.cpp`](refill_store.cpp)), through a power cut, together with
the pumping time spent on it. That count is written ahead of the pump, a step of
`kRefillKeepStepMs` at a time, so a board that restarts — once, or in a loop — takes up the
ceiling it left and cannot buy the pump another. A pump-time timeout sounds `fault` and stays
latched and still owed through every restart. The machine cannot tell a supply that is shut
off from a line that has come off, so only someone told what to look at sets it trying again:
**Try again** on the machine's own display (`MSG_REFILL_RETRY`), or `refill clear` here.
`refill fill` asks for a fill whatever the reeds read, which is how an empty carbonator is
first filled; `refill latch` stands a refill latched as one that spent its ceiling does, to
see what the glasses say; `refill forget` drops a refill that is owed. A reading put in with
`sim` is not the water: what it asks for is not kept, and ends with `sim off`.

A tank emptied with the power off leaves nothing asked: the float fell through the low reed
unseen, and below it no reed is closed. That is how the booklet lets the pressure out before
a tube is pulled, so a start that finds the high reed open asks for water once, on its first
good reading. A tank that stood between its reeds gets a top-up it did not strictly need, and
an empty one gets its water back. Only a carbonator that has been filled is looked after this
way: [`refill_store.cpp`](refill_store.cpp) keeps for good that a refill has ended at the high
reed, which a board on a bench never has. A sweep that is owed asks for the fill itself.

A carbonator that was drained and opened owes a sweep before its first fill
([`sweep_policy.h`](/firmware/lib/machine_policy/sweep_policy.h)): the air it holds would be
squeezed into the headspace by the fill and stay there. `sweep owe` sets it,
[`sweep_store.cpp`](sweep_store.cpp) keeps it through a power cut, and a board that was never
told owes none. While it stands the refill's gate is shut and the meter's pulses open no
pour. They are gas: with the tank dry and the cylinder open, the lever at the faucet lets CO2
through the tank and out, and the meter at the tank's outlet counts the sweep in tank
volumes. Both glasses say why there is no soda yet (`NOTICE_SWEEP`): the faucet's shows the
count as a bar under the hand that is holding the lever, and the machine's own puts up its
welcome, which sends the person to the faucet. The lever let go pauses the count and keeps
it. The count reaching its target sounds `chime` and both glasses say Done; the meter going
quiet after that is the lever let go, and only then is the first fill asked for, so its first
water is not sent out of an open faucet. The sweep reads no reed: what the reeds read of a
float at rest on an empty tank is not known until they are calibrated, so a closed reed is no
evidence of water, and a tank that holds some gives it up at the lever ahead of the gas.
`sweep skip`, or Skip on the welcome (`MSG_SWEEP_SKIP`), gives the sweep up and fills without
it; with gas moving, the fill waits for the lever to be let go, as it does after the target,
and both glasses say Done until then. Whether the meter counts gas and how long a sweep takes
are wet-bench measurements; `flow <n> [s]` stands in for the gas on a bench.

A machine that is to be moved is told so before its plug comes out
([`move_policy.h`](/firmware/lib/machine_policy/move_policy.h)): its tank is emptied at the
faucet with the supplies shut, and the board cannot see that done with the power off.
**Move the machine** on its own display sends `MSG_MOVE_BEGIN`, and `move` here does the
same. While it is moving the refill's gate is shut, the meter's pulses open no pour, and no
fill, clean or air cycle, prime, pump check or self-test begins; a pour or refill under way
is stopped. Both glasses say so (`NOTICE_MOVE`): the machine's own shows the steps and its
one answer, Cancel (`MSG_MOVE_CANCEL`, `move cancel`), and the faucet's says to hold the lever
until nothing comes out. The board can tell little of the drain. The meter turning says
something is leaving, and the float passing the low reed says the water is below it
(`LEVEL_F_CARB_BELOW`). No reed stands lower, so nothing says the tank is empty. The power
going ends the move: [`sweep_store.cpp`](sweep_store.cpp) keeps that the machine was moving,
and the start that finds it kept owes a sweep, so the same welcome and the same hold at the
lever come first, as on a new machine. A move called off runs the refill the float asked for
meanwhile.

`status` prints both loops with their relays; `thermal` walks the bus; `sim` puts a reading at
the top of either so the policy, the relays and the fan can be exercised with no probe on the
bench, and says `SIMULATED` on every `status` while one stands.

## What the glasses are told

`machineNotice()` is the one answer to why the machine is not making soda, and both links
carry it: `MSG_NOTICE` on J3's heartbeat to the faucet, which says so and points at the
machine, and `StatusPayload::notice` to the machine's own display and a phone. A refill that
stands latched is `NOTICE_NO_WATER`. The machine's display says what to check and offers
**Not now** and **Try again**, once each time it wakes and each time the latch is new. A
sweep that is owed is `NOTICE_SWEEP`, and `NOTICE_SWEEP_DONE` from its target until a few
seconds after the lever is let go. On those the machine's display puts up its welcome: the
step at the faucet with **Skip** and **OK**, then Done
([`src_front/README.md`](/firmware/src_front/README.md)). The faucet's notice carries two more bytes for it, the
percent counted and whether gas is moving now, and goes out as they change as well as on
the heartbeat, so the bar moves under the hand. A notice that comes up lights both glasses,
and a sweep with gas moving keeps them lit.
A machine that is moving is `NOTICE_MOVE`, and the faucet's notice then says whether the
meter is turning and whether the float has passed the low reed.

A machine on a bench has no water to find. `notice hold <name>…` from a host on this console
keeps the named notices off both glasses for `kNoticeHoldLeaseMs`, and a host that stays says
it again; `notice release`, a lapsed lease or a restart ends it. Only what the glasses say is
held: a refill that stands latched still stands. [`tools/bench.md`](/tools/bench.md) is the
laptop that says it.

## When something stops answering

**The loop.** A loop that stops turning restarts the board. The loop watchdog is enabled at
the end of `setup()`, and the few waits that hold the loop on purpose feed it. A restart
parks every load, so a hang costs seconds with whatever was energised left on. `hang` on the
console stops the loop so a bench can see the watchdog bite; the record's next `boot` carries
the watchdog's reset reason.

**The valve drivers.** One failed write or read parks every valve inside the driver and
leaves the expanders unverified, and nothing opens on a bus that cannot be believed. Once
the machine is idle they are verified again the way a boot verifies them, every
`kIoRetryMs`, until they answer. A bus that glitched once gives the machine back its flavor,
its refills and its cooling without a power cycle; a bus that is gone keeps everything
parked. The record notes the fault and their return.

**The condenser fan.** The fan is behind those drivers. It is written before relay #1
closes, the relay closes only once that write has verified, and the compressor stands down
for as long as the drivers are unverified, with its minimum off-time running from when they
answer again.

## The record

The machine keeps its own account of what it did, so that a month at a sink is something
that can be read afterwards. [`/firmware/lib/machine_log`](/firmware/lib/machine_log/machine_log.h)
is the entry, the ring it is kept in and the line it reads as, and reaches no Arduino;
`recorder.cpp` puts that ring in the main board's `spiffs` partition, which no filesystem is
mounted on and which no update has to change the partition table to reach.

An entry is made when a thing ends and waits in RAM. It is written only while the machine is
idle and the sounder is quiet, one flash operation a pass of the loop, on the same terms as
the flavor selection: a write stalls the loop and an erase stalls it for longer, and neither
belongs inside a pour. A queue that fills keeps what it holds and counts what it turned away.

Entries are written one after another and a sector is erased only as the head enters it, so
the ring always holds the newest and loses the oldest a sector at a time. Each carries its
own check, so a write that loses power costs that one slot and every reader steps over it.
A boot finds the head by reading the first entry of every sector.

Each entry carries its number, which boot it was made in, the seconds since that boot, and
U6's date and time when U6 can be believed. A condition that can chatter — the gas comparator
on its threshold, a probe that answers every other time — is noted when it first changes and
then no oftener than `kNoteGapMs`, each entry carrying how many changes it stands for, so a
bad sensor cannot turn the ring over in a day. A boot is given `kReadingStaleMs` for its
probes to answer before the cold loop is judged: a machine whose probes never answer is noted
once, and one whose probes do is not.

A phone the machine trusts reads the record through the faucet's radio, an entry at a time:
`MSG_LOG_READ` names an entry by its number, or asks for the newest, and the answer carries
that entry as the ring keeps it beside the number the next one will be given, which is how a
reader walks back through it ([`proto_msg.h`](/firmware/lib/proto_link/proto_msg.h)).

`log` prints the newest entries oldest first, a line a pass so the loop keeps turning under
it; `log all` prints every entry the ring holds and `log status` says where the ring stands,
what is waiting and what was lost. A line is the entry's number, its boot, its uptime, its
clock or `-`, what it was, and that thing's own fields by name —
[`machine_log::format`](/firmware/lib/machine_log/machine_log.cpp) is the whole of it.

## The files

| | |
|---|---|
| `main.cpp` | setup, loop, the serial console |
| `machine.cpp` | every pin that reaches a load, and the three limits |
| `pcba_expanders.cpp` | U2/U3 register safety and the logical V-A–V-K / fan / reed map |
| `link.cpp` | J9 frames in, machine announcements out |
| `faucet_link.cpp` | J3 full-duplex flavor acknowledgements, shared-prime controls/state, the Ratio page's state, and what a phone may ask |
| `flavor.cpp` | main-board-owned flavor state and deferred NVS persistence, and the Ratio page open on both glasses |
| `rtc.cpp` | U6 DS3231 — what hour it is, and whether that answer can be believed |
| `refill_store.cpp` | what the refill keeps through a power cut: that it is owed, and the pumping time spent on it; and, for good, that the carbonator has been filled |
| `sweep_store.cpp` | what the sweep keeps through a power cut: that it is owed, and that the machine was moving |
| `recorder.cpp` | the machine's record: entries waiting for an idle moment, the flash they are kept in, the console's `log` |
| `pins.h` | what this image reaches on the main board, off `pcba.tsx` |
| [`/firmware/lib/sound`](/firmware/lib/sound/sound.h) | U8, IO13, and the machine's sounds — shared with the bench |

`machine.cpp` is the only file that drives an actuator pin. The glass, the console, and the
faucet when it exists all reach it through `machine.h`, and the commissioning and service
commands (§6, §7, §9) are serial commands on this image asking it for a thing.

## Console

115200 baud, over the same USB-C cable you flash with.

```bash
pio device monitor -e appliance
```

| | |
|---|---|
| `pump <a\|b> [ms]` | run one flavor pump, bounded — default 2000, ceiling 60000 |
| `fill <a\|b> [s]` | the funnel fill: the channel's funnel path open and its pump drawing, for `s` s (default 80) or until the reservoir's full reed closes |
| `clean <a\|b> [rounds] [s]` | the clean cycle: the funnel pumped through to the faucet, then tap water pumped into the reservoir and out the faucet, `rounds` times (default 3); `s` caps every step (default 141 funnel, 240 in, 248 out) |
| `ui <page> [a\|b] [go]` | put a customer page on the enclosure — choose, prime, fill, clean, settings — optionally for a flavor, `go` pressing its START |
| `ui notice [go\|no]` | put the notice standing up on the enclosure, and press one of its answers: on no water `go` is Try again and `no` is Not now; on the welcome `go` is OK and `no` is Skip, whose confirmation then takes `go` for Skip and `no` for Cancel; a move answers only to `no`, its Cancel |
| `flavor [a\|b]` | read or set the main-board-owned flavor selection, and the logo pair beside it |
| `ratio [a\|b] [6-24]` | read or set what a channel pours at, persisted in NVS and carried to the enclosure on its next poll, and whether a Ratio page is open on both glasses |
| `art [<a> <b>]` | read or set which logo each channel wears, persisted in NVS and published to both glasses |
| `unit [f\|c]` | read or set the temperature unit shared by the enclosure and the companion app |
| `trust [forget\|yes\|no]` | how many phones the faucet trusts and how many it has bonds for; `forget` forgets every trusted phone; `yes` or `no` answers the ask that is up, as a tap on either display would |
| `dry [s]` | dry the flavor lines, at the bench or the factory: air in then through to the faucet, on each channel in turn; `s` caps every step |
| `purge <a\|b> [s]` | air into that reservoir, then the reservoir out the faucet until its empty reed opens; `s` caps every step |
| `flow <n> [s]` | the meter without water: `n` pulses per 50 ms for `s` s (default 5), and the selected channel pours against that reading |
| `selftest` | [`firmware-and-commissioning.md`](/hardware/assembly/firmware-and-commissioning.md) §7: V-A through V-K for a quarter second each, the condenser fan for a second, then each pump for a second, one load at a time, each parked and read back before the next |
| `refill clear` | grant a latched refill another pumping ceiling and set it trying again |
| `refill latch` | stand a refill latched as one that spent its ceiling does |
| `notice [hold <name>…\|release]` | what the glasses are told, and a bench host's hold on it: keep the named notices (`no-water`, `welcome` for a sweep, `move`) off both glasses for a lease the host renews |
| `refill fill` | fill the carbonator now, whatever its reeds read: to the high reed or the pumping ceiling |
| `refill forget` | drop a refill that is owed, and the flash's note of it |
| `sweep` | whether the carbonator owes a sweep of its air, and how far one has got; and whether the machine is moving |
| `sweep owe` | the tank was drained and opened: hold its first fill until the lever at the faucet has let CO2 carry the air out; drops any refill that is owed |
| `sweep skip` | give the sweep up and fill without it, as the welcome's Skip does; with gas moving, the fill waits for the lever to be let go |
| `sweep forget` | drop a sweep that is owed and ask for nothing; with gas moving, the meter is the pour's again once the lever is let go |
| `move` | the machine is to be moved: no refill, no pour and no cycle from now, and the start after the plug comes out owes a sweep, as Move the machine on its display does |
| `move cancel` | call the move off |
| `stop` | end whatever is running |
| `hang` | stop the loop turning, to see the watchdog restart the board |
| `status` | machine state, uptime, heap, verified MCP configuration/output park, all ten reeds |
| `log [n\|all\|status]` | the machine's record: its newest `n` entries, every entry it holds, or where the ring stands |
| `link` | J9 frames/echo plus J3 connection, synchronization, state heartbeats, duplicates and invalid frames |
| `ping` | put a frame on the pair and read its echo back |
| `display usb` | explicitly detach/wake the enclosure display's USB PHY |
| `wake` | light both glasses, as a finger on either would |
| `idle` | awake or asleep, and how far into the quiet stretch |
| `test [s\|off]` | the camera's test screen on the enclosure display for `s` seconds (default 120); both glasses stay lit meanwhile |
| `sound <name>` | play one of the machine's sounds; `sound list` names them and what each would play at |
| `volume [0-100]` | how loud everything but the alarm is, persisted in NVS |
| `quiet [on\|off] [start] [end] [pct]` | quiet hours, read off the DS3231, persisted |
| `rtc [set <YYYY-MM-DD> <HH:MM:SS>]` | the clock quiet hours reads |
| `ota [<self\|faucet\|enclosure\|art> <size> <crc32>]` | open a transfer with the console as its source; bare, it says whether this board has a spare slot to take one |
| `versions` | what each board on this machine is running, and the enclosure's art crc |
| `identity [<name>]` | the model and unit a scanning phone sees, and what to call this one |
| `ble` | the radio, asked of the display that has it |
| `images` | what pictures each display holds; `images sync` reconciles now, `images erase\|relay\|test <slot>` act on one |
| `wifi [status\|scan\|connect <ssid> [pass]\|forget]` | home Wi-Fi state, 2.4 GHz scan, join (persisted in NVS on success), and forget via the faucet radio; `wifi on\|off\|live\|<KB>[q]` runs the inter-display radio bench |
| `bench j3 [<KB>]` | push at J3 as fast as its window will take frames |

`ping` separates the main board's half of J9 from the far end. U7's `/RE` is tied to GND, so a
frame sent here returns to IO34 through the transceiver whether or not anything is on the
other end of the pair — bytes back mean IO32, U7 and R6 carry; a frame back means the
display answered.

`display usb` does not switch a load or the unswitched J9 V12 rail. A current enclosure display
image acknowledges it and enters 500 ms of timer-wake deep sleep, which powers down the S3
USB PHY long enough for the host to see a detach. If that application does not answer,
the main board reports `UNREACHABLE` and does nothing further. `hsm-peripheral display-usb`
wraps the command and proves the result with a fresh USB attachment and the display's
`GET_VERSION` response.

## Faucet link

J3 is not RS485. `Serial2` maps IO33 TX / IO35 RX to the faucet's GPIO44 RX / GPIO43 TX
over separate 3.3 V logic conductors. `ProtoLink` therefore runs its full-duplex Fd transport
at 921600 baud; ROM boot text from faucet GPIO43 is simply discarded until framed traffic
passes CRC.

The touch display changes its logo before it queues link work. Requests carry the resulting
absolute flavor, never “toggle,” so transport or application retries are idempotent. A token
deduplicates the main-board-side tick as well as the state update. Main board Preferences
writes are serviced only while the machine is idle and the sound sequencer is quiet. The
faucet keeps its own two-second-deferred cache so either boot order draws a logo immediately,
but it never overwrites established main board state during reconnect.

An established main board publishes every flavor or persistence revision immediately and repeats
the complete absolute state every 500 ms while J3 is connected. The repeat closes the gap between
transport acceptance and application of a single frame. A same-state publication is a no-op on the
faucet, so it neither wakes the backlight nor resets the idle timer; a changed state updates and
wakes it. Connection-epoch cleanup happens before the first application frame in that epoch, so a
SYNC accepted during connection establishment cannot be erased afterward.

## Enclosure flavor link

J9 is half duplex, so the main board does not interrupt the enclosure display when flavor
changes on J3. The enclosure asks with `MSG_FLAVOR_QUERY` every 250 ms while lit and every
500 ms while dark, and the main board answers with the current flavor and persistence flags.
That bounded poll is also how a faucet selection wakes and updates a sleeping enclosure.

During a Prime session, its lease-renewing query supplies that polling turn. A matching
query can carry one queued announcement, then the next query carries the authoritative
Prime snapshot. Changed Prime state takes priority, and discovery queries and direct
hold/stop/cancel commands receive immediate replies. This keeps the snapshot interval
within one second at dark-display polling speed while allowing console navigation and
OTA requests through. Console requests allow five seconds for the four-entry announcement
queue and the enclosure's acknowledgement.

An enclosure card press repaints locally and sends tokenized `MSG_FLAVOR_SELECT`. The first
fresh request carries the audible flag; retries reuse the absolute value and token without
repeating the tick. The resulting main board revision is published immediately over J3, so
the faucet changes and wakes without waiting for another enclosure poll.

## Sound

The machine has one voice: U8, an MLT-5020 magnetic transducer, low-side switched by Q1 off
IO13. Neither display carries a sounder, so every sound the machine makes — including the
click under a finger on the enclosure display's glass — is made here. The drive, the vocabulary and the
settings are [`/firmware/lib/sound`](/firmware/lib/sound/sound.h), shared with
`src_pcba_bench` so Derek hears exactly what a customer hears.

`soundService()` runs from `loop()` and never blocks. That matters: LEDC keeps oscillating
in hardware once set, so a sequencer that stops being serviced leaves ~100 mA in the coil
indefinitely, and a player built on `delay()` would stall the prime deadlines and the
thermal loop for the length of every sound it played.

### The loudness budget

`sin(pi*d)` spends about 24 dB between a 2% pulse and a 50% one, and that is the entire
dynamic range this machine has. It is spent deliberately — the tick a user hears hundreds of
times sits at the bottom, and the gas alarm holds the top alone:

| | priority | duty | why |
|---|---|---|---|
| `tick` | ui | 26 | a touch registered — 27 ms of body, tip and release, no pitch in it |
| `ack` | event | 18 | something was committed |
| `chime` | event | 30 | an operation finished |
| `refuse` | event | 40 | off resonance, so quiet and dull by physics as well as by level |
| `welcome` | event | 28 | the boot chime — a major triad arpeggiated, restated a third higher, into resonance |
| `fault` | fault | 34 | needs attention, nothing is leaking |
| `alarm` | ALARM | 50 | gas trip — loops, and cannot be silenced |
| `probe` | event | 50 | the bench's continuity probe — one pitch per net, so a jumper needs no screen; the appliance never plays it |
| `engage` | event | 24 | a held control took — a rising sweep |
| `release` | event | 24 | it let go, deliberately or not — the mirror, falling |
| `note` | ui | — | a scratch note `soundPlayNote()` fills; pitch is the reading |

A request below what is already sounding is dropped, not queued: there is one coil, and a
tick arriving mid-chime is worth less than the chime finishing.

`tick`'s duty looks high against the rest of that column and is not: the ear integrates
energy over 100–200 ms, and none of `tick` lasts 30. Duration is doing most of the
attenuation, which is what lets the most-repeated sound in the machine be something you can
feel under a finger without eating the alarm's headroom.

`tick` means **your touch registered**, not "that worked". If success were the only thing
that sounded, silence would mean both "you missed the glass" and "the machine refused you",
and on a capacitive panel with no travel those are the two a user cannot otherwise tell
apart. Outcomes get their own sounds.

### The sound of a hold

A prime is the one thing here a person does by holding still, and the pump is loud
enough that *is it running* answers itself. Two things the noise does not answer, and
these do:

- **Did the pad take, and has it let go?** The glass has no travel and no detent, a finger
  sliding off ends the hold exactly as lifting does (`PRESS_LOST`), and a pump spins down
  the same either way. `engage` and `release` are a matched pair — same duty, same span,
  mirrored — so a slip is unmistakable without looking at anything.
- **How long have I been holding?** The pitch is the progress bar. Once a second the hold
  speaks a short note, climbing from 2200 Hz toward the resonance as the 60 s ceiling
  nears — so it grows more present as well as higher, without anything having to get
  faster or louder to say so. It stays a tick rather than a tone: a tone held under a
  running pump for a minute is a thing people learn to hate, and it would mask the pump.

The endings that are the machine's decision rather than the finger's — a display that
stopped answering, the ceiling, and a hold that became unsafe — get `fault` instead of
`release`.

### What can be silenced, and what cannot

`volume` scales everything except `alarm`, and so do quiet hours. The exemption is
`SND_F_UNSILENCEABLE`, checked in one place (`soundLevelFor`), and `alarm` is the only sound
that carries it — a gas alarm a volume setting could mute would be a safety defect. `volume
0` is a real mute for every other sound.

Volume is linear in acoustic **amplitude**, not in duty: amplitude goes as `sin(pi*d)`, so a
control that scaled duty directly would barely move across the top half of its travel.

Quiet hours need a clock. Without a believable one — no DS3231, or OSF latched because BT1
is dead or the main board is fresh — `soundInQuietHours()` is false and they never engage. A
machine that guessed at the hour in order to go quiet would go quiet at the wrong one.

### The gas alarm

`machine.cpp` watches the MQ-6's divided comparator output and sounds `alarm` on a trip that
holds 500 ms, stopping it when the trip clears for as long. U15 already holds the compressor
off that same signal in hardware with no firmware in the path — that interlock is the
safety, and this is not it. This is the part a person needs: the trip made audible, so a
leak in an empty kitchen is heard from another room.

## The three limits

They are in `main.cpp`'s header, in
[`firmware-and-commissioning.md`](/hardware/assembly/firmware-and-commissioning.md) §9 where
Derek confirms them per unit, and in [`/firmware/README.md`](/firmware/README.md) with
the part that pays for each. At most 3 solenoid valves energized at once; relay #2 off while
a dispense is open; `GPPU` written on both MCP23017s.

`machine_policy::kRefillDuringDispense` refuses a `CarbonatorRefill` plan whose `SafetyContext`
carries an open dispense window, and `machineDispenseWindowOpen()` is the accessor that asks.
`refillService` passes that context on every pass, so an ask arriving mid-pour waits, and a
pour arriving mid-draw takes the 5 A off the rail before the dispense path opens.

The canonical operation plans and timing policy live in
[`/firmware/lib/machine_policy`](/firmware/lib/machine_policy/machine_policy.h). They have no
Arduino dependency, so `pio test -e native` exhaustively checks every valve-mask transition,
the physical MCP map and failure paths, and the prime deadlines without opening a USB port or
touching a connected board.

## Build / flash

```bash
pio run -e appliance              # compile only
pio run -e appliance -t upload    # build + flash
```

With the 4.3B also on USB, name the port — `PLATFORMIO_UPLOAD_PORT=/dev/cu.usbserial-10`.
PlatformIO otherwise picks the S3 and esptool leaves that panel dark.
