# Canon EOS R50 V wireless offload

`hsm-marketing offload` pulls original photos and movies from the Canon EOS R50 V
over home Wi-Fi using Canon's built-in Camera Control API (CCAPI), archives them
into iCloud Drive by capture date, evicts local copies once uploaded, and
optionally removes verified files from the SD card.

## Camera setup

Configure CCAPI once on the camera with USB disconnected:

1. Open **Network function → Advanced connection → Camera Control API**.
2. Set **HTTPS** to **Disable** (default HTTP port `8080`) and configure **User authentic.** if desired.
3. Choose **Connect → Add with wizard**, join the home Wi-Fi network on **5 GHz**, and select **Auto setting** for IP address.
4. After the initial connection succeeds, tap **Disconnect**, set **Auto connect** to **Enable**, and reconnect. The camera will then rejoin home Wi-Fi automatically whenever powered on.
5. In your Wi-Fi router / mesh app (for the camera's MAC address), pin the camera's connection preference to the **nearest 5 GHz node** (disabling mesh roaming/band steering for that client) and assign a **static DHCP address reservation**. On dual-band mesh networks, roaming onto 2.4 GHz or a distant mesh node raises 1400-byte MTU packet loss above 5% and drops CCAPI throughput from ~2–3 MB/s down to ~50–80 KB/s. Disable Bluetooth on the camera when not needed to avoid co-located 2.4 GHz radio contention.

While a Wi-Fi connection is active, the camera disables auto power off and wired
USB communication. Leave the camera on USB-C/AC power (or a wall PD charger)
during multi-GB offloads.

## Archive layout and verification

The default destination is
`~/Library/Mobile Documents/com~apple~CloudDocs/Canon-R50V`, with a convenience
symlink at `~/Canon-R50V`. Files land under `YYYY-MM-DD/<original-filename>`
alongside a `<filename>.sha256` sidecar.

For each eligible file, `hsm-marketing offload`:

1. Skips empty files and files newer than `--min-age-minutes` against the camera clock.
2. Adopts any locally resident archive file that already matches the camera's size, container check, and `.sha256` sidecar digest into a verified receipt without re-downloading.
3. Downloads into a persistent staging file under `~/.config/canon-offload/staging/<folder>__<filename>.part` (outside iCloud Drive, so FileProvider never marks in-flight files hidden) using adaptive `1–8 MiB` HTTP `206` byte-range chunks with `TCP_NODELAY`, partial-chunk salvage, and exponential backoff on `HTTP 503` or wireless drops, resuming cleanly across interrupted runs. Once complete, it checks exact byte size, verifies video containers with `ffprobe`, computes SHA-256, and confirms remote metadata did not change during transfer.
4. Atomically moves the file and its `.sha256` sidecar into place, flushes directory metadata with `O_EVTONLY | O_DIRECTORY` so offloaded siblings stay offloaded, and writes a local receipt under `~/.config/canon-offload/receipts/`.
5. Waits for iCloud upload to complete and runs `brctl evict` until the file carries macOS's `SF_DATALESS` flag (`ls -lO` shows `dataless`), bounding local SSD usage to one clip at a time.
6. With `--delete`, verifies the file is unprotected (unless `--include-protected` is passed), confirms iCloud eviction (or `--allow-local-delete` for a non-iCloud `--archive-dir`), re-checks remote metadata, and issues HTTP `DELETE` to CCAPI.

Timeout, age, and retry defaults live in
[`offload.rs`](hsm/marketing/src/offload.rs). Local receipts let repeat runs
skip already-archived files without recalling offloaded iCloud copies. A
directory lock prevents overlapping runs because CCAPI returns HTTP `503` on
concurrent downloads.

## Private configuration and commands

Camera address, MAC, GUID, and optional credentials live outside Git in
`~/.config/canon-offload/config.json` (mode `600`):

```json
{
  "host": "192.168.0.x",
  "port": 8080,
  "scheme": "http",
  "mac": "aa:bb:cc:dd:ee:ff",
  "guid": "<device-guid>"
}
```

If DHCP moves the camera to a new address, `hsm-marketing offload` resolves the
configured `mac` through `arp -a` and falls back to a parallel `/24` TCP port
scan, verifies `guid` (and `mac`) against `/ccapi/ver100/deviceinformation`, and
updates `config.json` (mode `600`).

```sh
# Inventory only (newest clips first):
hsm-marketing offload --list --newest-first

# Link health, ICMP 56B/1400B RTT+loss, camera power state, and 1 MiB CCAPI throughput check:
hsm-marketing offload --diagnose

# Pull a specific clip immediately (resumable):
hsm-marketing offload --file C043

# Archive newest clips first, evict local copies, and delete verified unprotected files from SD:
hsm-marketing offload --newest-first --delete

# Archive a single clip (e.g. smoke test):
hsm-marketing offload --newest-first --limit 1
```

When editing clips on the Mac, copy only the needed clips out of `~/Canon-R50V`
into `~/Developer/soda-edit/<YYYY-MM-DD-slug>/` per the
[video workflow](../marketing/video/workflow.md) and run `brctl evict` on the
archive copy afterward if it was materialized locally.

## Installed schedule

To keep macOS iCloud Drive privacy (TCC) approval permanent across runs and
rebuilds, `~/.config/canon-offload/install-app.sh` wraps the installed
`hsm-marketing` binary into `~/Applications/CanonOffload.app`
(`CFBundleIdentifier = com.homesodamachine.canon-offload`,
`LSBackgroundOnly = true`) and signs it with the local `Apple Development`
certificate. Re-run `~/.config/canon-offload/install-app.sh` after any
`hsm-run --install-tools` update of `hsm-marketing`.

The macOS LaunchAgent
`~/Library/LaunchAgents/com.homesodamachine.canon-offload.plist` invokes
`~/Applications/CanonOffload.app/Contents/MacOS/hsm-marketing offload --ignore-offline --newest-first --delete --limit 4`
directly with `AssociatedBundleIdentifiers` set to
`com.homesodamachine.canon-offload` (log at
`~/.config/canon-offload/offload.log`), and `~/.config/canon-offload/run.sh`
(mode `700`) runs the same signed binary for manual runs: an offline camera is
quietly skipped between shoots, newly filmed clips land in iCloud first,
interrupted transfers resume without losing bytes, and each unprotected file is
removed from the SD card only after checksum/`ffprobe` verification and
confirmed `SF_DATALESS` iCloud eviction.

```sh
~/.config/canon-offload/install-app.sh
sh ~/.config/canon-offload/run.sh
launchctl bootstrap gui/$(id -u) ~/Library/LaunchAgents/com.homesodamachine.canon-offload.plist
launchctl bootout gui/$(id -u)/com.homesodamachine.canon-offload
```

Validate without contacting the camera:

```sh
tools/run -- cargo test --manifest-path tools/hsm/Cargo.toml --release --locked -j 2 -p hsm-marketing offload
```
