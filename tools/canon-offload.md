# Canon EOS R50 V wireless offload

`hsm-marketing offload` pulls original photos and movies from the Canon EOS R50 V
over home Wi-Fi using Canon's built-in Camera Control API (CCAPI), archives them
into iCloud Drive by capture date, evicts local copies once uploaded, and
optionally removes verified files from the SD card.

## Camera setup

Configure CCAPI once on the camera with USB disconnected:

1. Open **Network function → Advanced connection → Camera Control API**.
2. Set **HTTPS** to **Disable** (default HTTP port `8080`) and configure **User authentic.** if desired.
3. Choose **Connect → Add with wizard**, join the home Wi-Fi network (prefer 5 GHz), and select **Auto setting** for IP address.
4. After the initial connection succeeds, tap **Disconnect**, set **Auto connect** to **Enable**, and reconnect. The camera will then rejoin home Wi-Fi automatically whenever powered on.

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
2. Downloads to a local staging file under `~/.config/canon-offload/staging/` (outside iCloud Drive, so FileProvider never marks in-flight files hidden), checks exact byte size, verifies video containers with `ffprobe`, computes SHA-256, and confirms remote metadata did not change during transfer.
3. Atomically moves the file and its `.sha256` sidecar into place, flushes directory metadata with `O_EVTONLY | O_DIRECTORY` so offloaded siblings stay offloaded, and writes a local receipt under `~/.config/canon-offload/receipts/`.
4. Waits for iCloud upload to complete and runs `brctl evict` until the file is dataless (`0` local disk blocks), bounding local SSD usage to one clip at a time.
5. With `--delete`, verifies the file is unprotected (unless `--include-protected` is passed), confirms iCloud eviction (or `--allow-local-delete` for a non-iCloud `--archive-dir`), re-checks remote metadata, and issues HTTP `DELETE` to CCAPI.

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
configured `mac` through `arp -a`, verifies `guid` against
`/ccapi/ver100/deviceinformation`, and updates `config.json`.

```sh
# Inventory only:
hsm-marketing offload --list

# Archive and evict local copies (keeps files on SD card):
hsm-marketing offload

# Archive, evict, and remove verified unprotected files from the SD card:
hsm-marketing offload --delete

# Archive a single clip (e.g. smoke test):
hsm-marketing offload --limit 1
```

When editing clips on the Mac, copy only the needed clips out of `~/Canon-R50V`
into `~/Developer/soda-edit/<YYYY-MM-DD-slug>/` per the
[video workflow](../marketing/video/workflow.md) and run `brctl evict` on the
archive copy afterward if it was materialized locally.

## Installed schedule

The private runner `~/.config/canon-offload/run.sh` (mode `700`) invokes the
installed `hsm-marketing offload --ignore-offline --delete --limit 4` so an
offline camera is quietly skipped between shoots and each unprotected file is
removed from the SD card only after checksum/`ffprobe` verification and
confirmed iCloud eviction. Its macOS LaunchAgent is
`~/Library/LaunchAgents/com.homesodamachine.canon-offload.plist` (log at
`~/.config/canon-offload/offload.log`).

```sh
sh ~/.config/canon-offload/run.sh
launchctl bootstrap gui/$(id -u) ~/Library/LaunchAgents/com.homesodamachine.canon-offload.plist
launchctl bootout gui/$(id -u)/com.homesodamachine.canon-offload
```

Validate without contacting the camera:

```sh
tools/run -- cargo test --manifest-path tools/hsm/Cargo.toml --release --locked -j 2 -p hsm-marketing offload
```
