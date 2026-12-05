# iOS App

The [app experience spec](SodaMachine/EXPERIENCE.md) defines navigation, editing,
machine control, and review journeys for `ios/SodaMachine/`.

## Checks, builds & device installs

- Run `hsm-peripheral ios-checks` after changes under `ios/SodaMachine/`.
- Run `xcodegen generate` in `ios/SodaMachine/` when adding, removing, or renaming Swift files.
- Build and install directly onto Derek's physical iPhone (`00008130-0004191E1803401C`,
  verify with `xcrun devicectl list devices`) rather than running simulators or stopping at `swiftc`:

```bash
xcodebuild -project ios/SodaMachine/SodaMachine.xcodeproj -scheme SodaMachine \
  -destination "id=00008130-0004191E1803401C" -allowProvisioningUpdates build
APP_PATH=$(xcodebuild -project ios/SodaMachine/SodaMachine.xcodeproj -scheme SodaMachine \
  -destination "id=00008130-0004191E1803401C" -showBuildSettings 2>/dev/null \
  | awk -F' = ' '/TARGET_BUILD_DIR =/{dir=$2} /FULL_PRODUCT_NAME =/{name=$2} END{print dir "/" name}')
xcrun devicectl device install app --device 00008130-0004191E1803401C "$APP_PATH"
```

- When verifying UI changes visually (simulator or device screenshots), share the key
  captured screens with Derek in the reply (inline thumbnails when supported, and at minimum
  a clickable gallery artifact or `file://` image links) rather than only naming screens in prose.
- When an iOS change depends on matching firmware behavior, also follow
  [`firmware/AGENTS.md`](../firmware/AGENTS.md).
