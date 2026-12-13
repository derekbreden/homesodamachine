# Printer tools

`hsm-printer` runs the optional printer status, AI monitoring, light, camera
recording, Bambu Connect send, print-only archive and timelapse-retention
commands in Rust.

`status` decodes each printer's `xcam.cfg` and `cfg` AI monitoring flags into
`ai_monitoring` alongside job, temperature, nozzle and external-spool telemetry.
`ai [all|PRINTER]` reads those flags; `ai [all|PRINTER] high` enables every
supported AI monitor at its standing target (`high`, and `low` for
`clump_detector` on Mark2 until its left nozzle replacement is confirmed) over
LAN MQTT (`xcam_control_set`) and verifies the reported bitmask from a fresh
`pushall` report. `print` and `send` warn in
preflight output when any supported AI monitor differs from its standing target
and record `ai_monitoring` in the launch receipt.

`camera` reads or explicitly sets automatic print-process recording and verifies
the reported setting. `recordings` makes compact, elapsed-time chamber-camera
playback in iCloud Drive from completed native recordings, evicts uploaded local
copies with `brctl evict` (`--evict-timeout`, `--no-evict`), and sweeps pending
uploads on every run while giving manually re-downloaded clips a 24-hour local
grace window. It keeps local receipts so cloud-offloaded footage stays offloaded
and does not remove native footage from the printer.
[Print-process recordings](../../bambu-recordings.md) describes the archive and
installed schedule.

`print ARCHIVE PRINTER` holds Bambu Connect in the foreground through the native
Swift input process. `send ARCHIVE PRINTER` uses the existing background
accessibility helper and borrows the foreground for the visible external-spool
picker. Both preserve the reviewed source archive, verify the selected printer,
external spool type and colour, mapping and print options, and require a new
printer job under the archive's name. An uncertain send is not repeated.

`archive SOURCE DESTINATION` removes editable model payloads from a new container
while preserving the sliced G-code bytes and every other retained member.
`purge-archive` packages the checked-in H2C maintenance program and metadata,
verifies its preparation, extrusion and shutdown commands, and writes a local
archive and preflight record. It sends no printer commands.
`gc` retains the existing command's options and defaults. Applying a retention
plan requires a local archive, a stable remote file, a durable byte-verified copy
and a final metadata check before deletion. When `--apply` archives into iCloud
Drive (including symlinks such as `~/Bambu-timelapses`), it also evicts uploaded
clips and `.sha256` sidecars via `brctl evict` (`--evict-timeout`, `--no-evict`)
and sweeps pending uploads while respecting the 24-hour grace period for
manually re-downloaded clips. Curl supplies the implicit FTPS transport with its
TLS session cache enabled. Access codes pass through a private stdin
configuration, never process arguments.
Directory flushes open metadata only so cloud-offloaded archives stay offloaded.

Printer names and credentials come from the existing Bambu Studio configuration
and private timelapse runner. They are not stored in the checkout. `status`,
`ai` without a mode and `camera` without a mode are read-only; `ai high`,
`light`, `camera on|off`, `recordings`, `print`, `send`, and `gc --apply`
perform their named explicit actions. These commands are outside the normal
build.

`picker-check` renders synthetic popovers and calls native Vision OCR without
opening Bambu Connect or contacting a printer. Rust fixture tests exercise
credential discovery, archive preservation, sparse reports, acceptance/retry
decisions, nozzle mapping and durable retention.
