# Home Soda Machine Companion — Firmware

Standalone PlatformIO firmware project for **Home Soda Machine Companion** (`companion/firmware/`). Isolated from the root repository `platformio.ini` and root `.pio/build/` so host tests and Companion targets build independently without invalidating flagship appliance build caches.

All real-time dosing, fluidic care, safety interlocks, and wire framing live in pure Arduino-free C++11 under `lib/companion_policy/` and compile on macOS under `-std=c++11 -Wall -Wextra -Wpedantic -Werror`.

---

## 1. Architecture & Directory Layout

```text
companion/firmware/
├── platformio.ini                    # [env:native], [env:companion_esp32s3], [env:companion_display_147]
├── lib/companion_policy/             # Pure C++11 Arduino-free policy libraries (100% host-tested)
│   ├── companion_config.h            # Single source of truth for all locked ARCHITECTURE.md constants
│   ├── dosing_controller.h/.cpp      # Plain Water bypass + Modes A, B-Basic, B-Magic, C, D + brake/relax
│   ├── bottle_lifecycle.h/.cpp       # Door Hall air-clear/re-prime, 48 h clear, freshness/Arrhenius, 6 s Rinse
│   ├── safety_interlocks.h/.cpp      # Shutter/5V_CM4, 0.000 V pogo dead-rail, 10 Hz WDT, V12, ATtiny202, SET_IF
│   └── wire_protocol.h/.cpp          # TinyProto-compatible HDLC + CRC-16/CCITT-FALSE binary frame codec
├── src/
│   ├── pins.h                        # Exact ARCHITECTURE.md §4.4 GPIO map + compile-time forbidden-pin asserts
│   ├── main.cpp                      # ESP32-S3-WROOM-1-N16R8 mainboard controller + BLE GATT + local-RAM mic
│   ├── display_147_ui.cpp            # Waveshare 1.47" Big Blue one-thing-at-a-time LVGL 8.4 renderer
│   └── lv_conf.h                     # LVGL 8.4 panel configuration
└── test/
    ├── test_dosing_modes/            # Modes A/B-Basic/B-Magic/C/D, Plain Water, 6 traps, foam, TTL, pull-away
    ├── test_bottle_lifecycle/        # Door 1.5 s/0.9 s, 48 h clear, BLE 6.0 s Rinse, Arrhenius 23 C vs 28 C
    ├── test_safety_interlocks/       # Shutter, 0.000 V pogo fault recovery, 10 Hz WDT, V12, ATtiny202, SET_IF
    ├── test_wire_protocol/           # All 8 message types, HDLC escaping, CRC corruption rejection & resync
    └── test_kitchen_month/           # 30-day kitchen soak (180+ pours, swaps, faults, zero unintended pours)
```

### Real-Time Safety Boundary (Tier 0 ESP32-S3)

- **Plain Water Bypass (`ActiveChannel::PlainWater`):** Enforced before every dosing path; guarantees `0.00 mL` regardless of tap stream, AI pre-auth, scale ramp, or physical hold.
- **Mode A (Live Co-Dispense):** Asymmetric `Start = AND` (`!PlainWater && bottle_ok && !shutter_closed && magic && vision_online && stream_active && !tof_pullaway && auth_fresh(<=1500 ms) && prob>=0.92 && trap==None`), `Stop = OR` (`!stream_active || tof_pullaway || cloud_veto || auth_ttl_expired || shutter_closed || !bottle_ok || PlainWater || soft_cap(65 mL) || hw_fault`). Diet Cola foam heads (`50 mm`) and clear-glass 940 nm ToF dropout never trigger early cutoffs.
- **Mode B-Basic & B-Magic (Scale Tray):** Free forever offline gravimetric dosing on `NAU7802` (`80 SPS`) subtracting own concentrate mass and holding `F_imp = 7.5 g` momentum reserve during active pouring, with instant `<15 ms` cutoff on `-15.0 g` cup lift-off. Mode B-Magic layers VLM non-drinkware/already-flavored vetoes and household cup multipliers, falling back cleanly to B-Basic if Wi-Fi drops or the privacy shutter closes.
- **Mode C (Pre-Filled Magic):** Hard interlock refuses auto-fire whenever `tray_attached == false` unless an explicit 1-tap screen confirm is received (eliminating over-sink Mode C ambushes). Honors `ASK_USER_CONFIRM` (`sigma > 22%`) with `0.00 mL` blind fire and latches single-dose per cup seating.
- **Mode D (Free Forever Offline Button):** Physical front switch (`GPIO21`) short-tap (`<250 ms`) cycles `Flavor A -> Plain Water -> Flavor B`; press-and-hold (`>=250 ms`) dispenses calibrated `2.30 mL/s` (`20 kHz` laminar PWM) even with the Physical Privacy Shutter closed (`5V_CM4 = 0.0 V`) and zero Wi-Fi.
- **Anti-Drip Cutoff & Hardware Safety:** Every controlled pour stop sequences `15 ms` DRV8870 active brake `(1,1)` followed by `35 ms` reverse elastic pressure-relaxation `(0,1)`. Hardware faults (`!HW_SAFETY_FB` or `V12` brownout/overvoltage) command immediate `Coast`. BLE-gated `6.0 s` Cup Rinse inserts a `3.0 s` settle pause before its `2.0 s` reverse air-clear so the independent non-OTA `ATtiny202` `6.50 s` cumulative ON-time supervisor cleanly resets per channel.
- **Privacy & Audio:** `MSM261S4030H0R` (`I2S0`) runs a 64-sample local-stack Goertzel splash-band check only while pumps are idle and scrubs the stack buffer immediately — zero audio leaves the MCU. Closing the physical shutter cuts `5V_CM4 = 0.0 V` in hardware.

---

## 2. Build & Test Commands

Run all commands from inside `companion/firmware/` (never touch the repository root `platformio.ini`):

```sh
cd companion/firmware

# Run all 5 native C++11 host unit & 30-day soak suites (-std=c++11 -Wall -Wextra -Wpedantic -Werror)
pio test -e native

# Run a single suite with verbose compiler flags
pio test -e native -f test_kitchen_month -vvv

# Build ESP32-S3-WROOM-1-N16R8 mainboard firmware
pio run -e companion_esp32s3

# Build Waveshare ESP32-S3-Touch-LCD-1.47 front-brow display firmware
pio run -e companion_display_147
```

---

## 3. ESP32-S3 Mainboard Pin Map (`src/pins.h` / `ARCHITECTURE.md §4.4`)

`GPIO33–37` (internal 8 MB OPI PSRAM) and `GPIO45–46` (strapping pins) are **strictly unused** and guarded by `static_assert` in `src/pins.h`. At boot, `companion_pins::initBootSafePins()` calls `gpio_reset_pin(GPIO_NUM_43)` and `gpio_reset_pin(GPIO_NUM_44)` before peripheral setup to detach ROM UART0 from `SHUTTER_STAT` and `BOTTLE_B_OK`.

| GPIO | Net Name | Function / Electrical Spec |
|---|---|---|
| `GPIO0` | `BOOT_BTN` | Download-mode strapping switch (`TS-1187A`) |
| `GPIO1` | `V12_DIV_ADC` | `100 kOhm / 10 kOhm` divider on `V12_ISLAND` (`1.09 V @ 12 V`; brownout `<10.2 V`, OV `>14.2 V`) |
| `GPIO2` | `POGO_FAULT_N` | `TPS2553DDBVR` `/FAULT` (`10 kOhm` PU, active-LOW wet pogo short IRQ) |
| `GPIO3` | `BOTTLE_A_OK` | Bay A `DRV5032FADBZR` Hall door sensor (`10 kOhm` PU) |
| `GPIO4, 5` | `PUMP_A_IN1, IN2` | `20 kHz` LEDC PWM fwd + `35 ms` / `1.5 s` rev -> `ATtiny202` + `SN74LVC2G08` -> `DRV8870 #1` |
| `GPIO6, 7` | `PUMP_B_IN1, IN2` | `20 kHz` LEDC PWM fwd + `35 ms` / `1.5 s` rev -> `ATtiny202` + `SN74LVC2G08` -> `DRV8870 #2` |
| `GPIO8, 9` | `I2C0_SDA, SCL` | `I2C0 400 kHz`: `VL53L5CX` (`0x29`), `VEML7700` (`0x10`), `LM75A` bay temp (`0x48`) |
| `GPIO10` | `TOF_INT_N` | `VL53L5CX` falling-edge data-ready interrupt |
| `GPIO11` | `WDT_HEARTBEAT` | `10 Hz` toggle (`50 ms` half-period) -> `TPS3823` (1.6 s) only (`10 kOhm` PD R6; `J13` `WDT_EN` jumper gates `/RESET -> ESP_EN`) |
| `GPIO12` | `HW_SAFETY_FB` | Reads `HW_SAFETY_OK` (`74LVC1G08GW`) for persistent fault ring-buffer logging |
| `GPIO13` | `BUZZER_PWM` | `4 kHz` LEDC -> `S8050` -> `MLT-5020` passive magnetic buzzer |
| `GPIO14` | `FILL_LED_PWM` | `20 kHz` LEDC -> `AO3400A` -> 6x 4000K CRI-90 canopy fill LEDs (`100 kOhm` PD) |
| `GPIO15, 16, 17` | `MIC_SCK, WS, SD` | `I2S0 16 kHz / 24-bit` -> `MSM261S4030H0R` (local RAM onset detector only; zero upload) |
| `GPIO18` | `CM4_PWR_EN` | `100 kOhm` PD -> `74LVC1G08GW` AND `SHUTTER_OPEN` (active-HIGH) -> `TPS54302 #2 EN` (`5V_CM4`) |
| `GPIO19, 20` | `USB_DN, DP` | Native ESP32-S3 USB-CDC / JTAG |
| `GPIO21` | `MANUAL_BTN_N` | Front tactile button (`Flavor A · Plain Water · Flavor B` tap / offline hold) |
| `GPIO33–37` | **STRICTLY NC** | Internal 8 MB OPI PSRAM (compile-time forbidden) |
| `GPIO38, 39` | `CM4_UART_TX, RX` | `UART1 921,600` baud full-duplex `wire_protocol` <-> `CM4102000` `GPIO15/14` |
| `GPIO40, 41` | `DISP_UART_TX, RX` | `UART2 921,600` baud full-duplex `wire_protocol` <-> Waveshare `1.47"` |
| `GPIO42` | `POGO_PWR_EN` | `100 kOhm` PD -> `74LVC1G08GW` AND `TRAY_HALL_DET` -> `TPS2553 EN` (`0.000 V` dead-rail) |
| `GPIO43` | `SHUTTER_STAT` | `SHUTTER_OPEN` via `D11` (`1N4148W`) + `R30` (`1 kOhm`) + `R62` (`100 kOhm` PD) (`gpio_reset_pin(43)` at boot) |
| `GPIO44` | `BOTTLE_B_OK` | Bay B `DRV5032FADBZR` Hall door sensor via `1 kOhm` R (`gpio_reset_pin(44)` at boot) |
| `GPIO45, 46` | **STRICTLY NC** | Strapping pins (compile-time forbidden) |
| `GPIO47, 48` | `POGO_SDA, SCL` | `I2C1 100 kHz` -> `2x BSS138` (gate = `3V3_POGO`) -> pogo -> `NAU7802` (`0x2A`) |

---

## 4. Wire Protocol (`lib/companion_policy/wire_protocol.h`)

`UART1` (`ESP32-S3 <-> CM4102000`, `921.6k`), `UART2` (`ESP32-S3 <-> Waveshare 1.47"`, `921.6k`), and BLE Nordic UART Service (`6E400001-B5A3-F393-E0A9-E50E24DCCA9E`: RX `6E400002`, TX `6E400003` — matching `ios/SodaMachine` `BLEManager.swift` and `CompanionWireCodec.swift`) all share one zero-allocation binary frame format compatible with TinyProto HDLC/Fd:

```text
0x7E | ver(1) | type(1) | seq(1) | len_le(2) | payload(0..128) | crc16_ccitt_le(2) | 0x7E
```

- **Byte stuffing:** `0x7E` and `0x7D` inside header/payload/CRC are escaped as `0x7D, byte ^ 0x20`.
- **Integrity:** `CRC-16/CCITT-FALSE` (poly `0x1021`, init `0xFFFF`) covers `ver..payload`. Corrupted or truncated frames increment `crcErrors()` / `malformedFrames()` and automatically resynchronize on the next `0x7E` flag.

| Opcode | Name | Direction | Payload |
|---|---|---|---|
| `0x10` | `PourAuthLease` | `CM4 -> ESP32-S3` | 23 B: `lease_id`, `issued_at_ms`, `ttl_ms` (clamped `<= 1500 ms`), `verdict`, `trap`, flags (`stream`, `hand_holding_vessel`, `bare_hand_only`, `already_flavored`, `foam`, `mode_c`), scaled prob/uncertainty/water/multiplier/`Q_tap` |
| `0x11` | `Telemetry` | `ESP32-S3 -> CM4 & BLE` | 23 B: `uptime_ms`, channel/mode/state/stop reason, status flags, `dose_ml`, `scale_mass_g`, `bay_temp_c`, `v12_mv`, bottle A/B `%` & freshness |
| `0x12` | `PrivacyStatus` | `ESP32-S3 <-> CM4` | 10 B: `shutter_closed`, `cm4_powered`, `cam_streaming`, `cloud_paused`, `zdr_zero_bytes_ok`, `ram_ring_count`, `wake_counter` |
| `0x13` | `SettingSetIf` | `Phone/CM4 -> ESP32-S3` | `10 + N` B: `setting_key`, `expected_revision (u64)`, `value_len`, `value[0..24]` |
| `0x14` | `SettingAck` | `ESP32-S3 -> Phone/CM4` | `11 + N` B: `setting_key`, `result (Ok/Conflict/OutOfRange/StorageError)`, `current_revision (u64)`, `value` |
| `0x15` | `DisplayState` | `ESP32-S3 -> 1.47" UI` | 33 B: `screen` (`FlavorA`, `PlainWater`, `FlavorB`, `Pouring`, `BottleSwap`, `PrivacyClosed`, `TrustAsk`, `RinseProgress`, `Fault`), bottle `%`, live/target mL, freshness, 24-char label |
| `0x16` | `DisplayInput` | `1.47" UI -> ESP32-S3` | 2 B: `event` (`TapCycle`, `SelectChannel`, `ConfirmModeC`, `ApproveTrust`, `DeclineTrust`, `ManualHoldStart/Stop`, `PresetShot`), `param` |
| `0x17` | `CareCommand` | `BLE/App -> ESP32-S3` | 3 B: `op` (`RinseStart`, `RinseStop`, `SwapConfirm`, `ScaleTare`), `channel`, `ble_proximity_verified` |
