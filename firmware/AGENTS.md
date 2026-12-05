# Firmware

The [firmware map](README.md) documents the main board, 4.3" enclosure display,
1.47" faucet display, J9/J3 links, bench console, and publishing.

## Hardware & display verification

- Check connected bench hardware via `/dev/cu.usbserial-*` or `hsm-peripheral boards`.
- Flash changed boards over the [bench path](README.md#the-bench-path) (`hsm-peripheral ota self`,
  `faucet`, `enclosure`) and exercise the changed behavior live over
  [`hsm-peripheral console-session`](README.md#the-bench-from-the-shell).
- Keep the bench main board at `50%` volume (`volume 50`). Necessary verification sound at
  `50%` is expected and acceptable at any hour when Derek requests firmware changes; do not
  make noise when a test does not need it. `SND_ALARM` bypasses `volume` (`SND_F_UNSILENCEABLE`),
  so trigger it only when verifying leak or alarm paths and send `leak silence` immediately after.
- For changes visible on the 4.3" enclosure display (`src_front/` or notices), photograph
  affected screens with [`tools/panelcam.sh shot front`](../tools/panelcam.sh), inspect
  `.panelcam/front.panel.png`, share the captured screen image(s) with Derek (inline
  thumbnails or clickable gallery/links), clear any test simulations, and return the panel
  to `ui choose`.

## Publishing

- A published build is offered to every machine on Wi-Fi. Complete requested firmware changes
  all the way through bench verification and publishing without asking Derek about
  `release-notes.json`, `hsm-publish-firmware`, or bench-only vs. Wi-Fi rollout. Publish what
  has run on the bench boards.
- Commit firmware source first so `pre_build.py` stamps a clean commit SHA (no `+` suffix).
- Keep [`release-notes.json`](release-notes.json) current for user-visible firmware changes.
- Run `hsm-publish-firmware --write`, commit [`firmware-images.json`](firmware-images.json)
  and push to `main`, then flash the published `.pio/build` images onto the bench boards
  without rebuilding after the pointer commit. Confirm `versions` matches the published SHA
  on every board and `cloud` reports `update=none`.
