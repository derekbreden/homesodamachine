# Firmware

The [firmware map](README.md) documents the main board, 4.3" enclosure display,
1.47" faucet display, J9/J3 links, bench console, and publishing.

## Hardware & display verification

- Check connected bench hardware via `/dev/cu.usbserial-*` or `hsm-peripheral boards`.
- Flash changed boards over the [bench path](README.md#the-bench-path) (`hsm-peripheral ota self`,
  `faucet`, `enclosure`) and exercise each changed flow live over
  [`hsm-peripheral console-session`](README.md#the-bench-from-the-shell) — checking board
  versions or one screen does not verify other flows; list any changed flow not exercised on
  hardware.
- For changes visible on the 4.3" enclosure display (`src_front/` or notices), photograph
  affected screens with [`tools/panelcam.sh shot front`](../tools/panelcam.sh), inspect
  `.panelcam/front.panel.png`, clear any test simulations, and return the panel to `ui choose`.

## Publishing

- A published build is offered to every machine on Wi-Fi. Publish what has run on the bench boards.
- Commit firmware source first so `pre_build.py` stamps a clean commit SHA (no `+` suffix).
- Keep [`release-notes.json`](release-notes.json) current for user-visible firmware changes.
- Run `hsm-publish-firmware --write`, commit [`firmware-images.json`](firmware-images.json)
  and push to `main`, then flash the published `.pio/build` images onto the bench boards
  without rebuilding after the pointer commit. Confirm `versions` matches the published SHA
  on every board and `cloud` reports `update=none`.
- When shipping auth, device-claim, push-notification, or OTA code, explicitly list any
  prototype shortcuts left open for customer release (revocation, claim ownership, artifact
  signing) rather than leaving them silent.
