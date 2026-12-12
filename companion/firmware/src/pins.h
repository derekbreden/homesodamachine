#pragma once

#include <stdint.h>

// Exact ESP32-S3-WROOM-1-N16R8 GPIO pin map from companion/ARCHITECTURE.md §4.4.
//
// RESERVED / STRICTLY UNUSED PINS (compile-time enforced below):
//   - GPIO33..GPIO37 : Internal 8 MB OPI PSRAM bus — NEVER route or configure!
//   - GPIO45, GPIO46 : Strapping pins — NEVER route or configure!
//
// BOOT-TIME UART0 TRAP (GPIO43 / GPIO44):
//   The ESP32-S3 ROM bootloader leaves UART0 TXD bound to GPIO43 (SHUTTER_STAT)
//   and RXD bound to GPIO44 (BOTTLE_B_OK). Call companion_pins::initBootSafePins()
//   as the very first step in setup() so gpio_reset_pin(GPIO_NUM_43) and
//   gpio_reset_pin(GPIO_NUM_44) release UART0 before reading the shutter switch
//   or Hall sensor, preventing spurious boot-log edges on GPIO43.
//
// HARDWIRED NON-GPIO INDICATORS (ARCHITECTURE.md §4.4):
//   - Recessed blue ON LED : hardwired to 5V_SYS via R56 = 0 Ohm on J11.ON_A
//     (matches B08G4Z6KPV built-in inline resistor; no GPIO).
//   - Front amber Activity LED : hardwired to CM4 CAM0_EN OR CAM1_EN via dual
//     1N4148W + S8050 on J11.CAM_A (5V_CM4 via R63 = 470 Ohm) / J11.CAM_K
//     (OFF at idle, ON strictly while IMX708 streams, dead-off when physical
//     privacy shutter cuts 5V_CM4 = 0.0 V).

namespace companion_pins {

// ── companion-mainboard (ESP32-S3-WROOM-1-N16R8, ARCHITECTURE.md §4.4) ────
constexpr int kBootBtn      = 0;   // SW1 TS-1187A strapping pin (download mode only)
constexpr int kV12DivAdc    = 1;   // 100k/10k on V12_ISLAND (1.09 V @ 12 V; <=2.22 V surge)
constexpr int kPogoFaultN   = 2;   // TPS2553DDBVR /FAULT (10k PU, active-LOW wet short IRQ)
constexpr int kBottleAOk    = 3;   // Bay A DRV5032FADBZR Hall switch (10k PU)
constexpr int kPumpAIn1     = 4;   // 20 kHz PWM fwd -> ATtiny202 + SN74LVC2G08 -> DRV8870 #1
constexpr int kPumpAIn2     = 5;   // 35 ms relax / 1.5 s rev -> ATtiny202 + SN74LVC2G08 -> DRV8870 #1
constexpr int kPumpBIn1     = 6;   // 20 kHz PWM fwd -> ATtiny202 + SN74LVC2G08 -> DRV8870 #2
constexpr int kPumpBIn2     = 7;   // 35 ms relax / 1.5 s rev -> ATtiny202 + SN74LVC2G08 -> DRV8870 #2
constexpr int kI2c0Sda      = 8;   // I2C0 400 kHz: VL53L5CX (0x29), VEML7700 (0x10), LM75A (0x48)
constexpr int kI2c0Scl      = 9;   // I2C0 400 kHz SCL (2.2k PU + 220 Ohm + ESD9B3.3ST5G)
constexpr int kTofIntN      = 10;  // VL53L5CX INT (falling-edge ISR, 15 Hz 8x8 / 60 Hz 4x4)
constexpr int kWdtHeartbeat = 11;  // 10 Hz toggle -> TPS3823 WDI only (10k PD R6; J13 WDT_EN gates /RESET -> ESP_EN)
constexpr int kHwSafetyFb   = 12;  // Reads HW_SAFETY_OK (74LVC1G08GW output) for fault logging
constexpr int kBuzzerPwm    = 13;  // 1k -> S8050 -> MLT-5020 + 1N4148W (matches HSM pcba IO13)
constexpr int kFillLedPwm   = 14;  // 20 kHz LEDC PWM -> AO3400A -> 6x 4000K CRI-90 LEDs (100k PD)
constexpr int kMicSck       = 15;  // I2S0 16 kHz / 24-bit SCK -> MSM261S4030H0R
constexpr int kMicWs        = 16;  // I2S0 WS -> MSM261S4030H0R
constexpr int kMicSd        = 17;  // I2S0 SD -> MSM261S4030H0R (local RAM FFT only; zero upload)
constexpr int kCm4PwrEn     = 18;  // 100k PD -> 74LVC1G08GW AND SHUTTER_OPEN (active-HIGH) -> TPS54302 #2 EN
constexpr int kUsbDn        = 19;  // Native ESP32-S3 USB-CDC/JTAG D-
constexpr int kUsbDp        = 20;  // Native ESP32-S3 USB-CDC/JTAG D+
constexpr int kManualBtnN   = 21;  // Front tactile Flavor A/Plain Water/Flavor B + Hold (10k PU)
// GPIO33..GPIO37: STRICTLY NC (internal 8 MB OPI PSRAM)
constexpr int kCm4UartTx    = 38;  // UART1 921,600 baud TinyProto Fd -> CM4 GPIO15
constexpr int kCm4UartRx    = 39;  // UART1 921,600 baud TinyProto Fd <- CM4 GPIO14
constexpr int kDispUartTx   = 40;  // UART2 921,600 baud TinyProto Fd -> Waveshare 1.47" RX
constexpr int kDispUartRx   = 41;  // UART2 921,600 baud TinyProto Fd <- Waveshare 1.47" TX
constexpr int kPogoPwrEn    = 42;  // 100k PD -> 74LVC1G08GW AND TRAY_HALL_DET -> TPS2553 EN
constexpr int kShutterStat  = 43;  // SHUTTER_OPEN via D11 (1N4148W) + R30 (1k) + R62 (100k PD) (gpio_reset_pin(43)!)
constexpr int kBottleBOk    = 44;  // Bay B DRV5032FADBZR Hall switch via 1k R (gpio_reset_pin(44)!)
// GPIO45, GPIO46: STRICTLY NC (strapping pins)
constexpr int kPogoSda      = 47;  // I2C1 100 kHz -> 2x BSS138 (gate=3V3_POGO) -> NAU7802 (0x2A)
constexpr int kPogoScl      = 48;  // I2C1 100 kHz SCL -> 2x BSS138 -> pogo -> NAU7802 (0x2A)

// I2C device addresses (ARCHITECTURE.md §4.4).
constexpr uint8_t kAddrVl53l5cx = 0x29;
constexpr uint8_t kAddrVeml7700 = 0x10;
constexpr uint8_t kAddrLm75a    = 0x48;
constexpr uint8_t kAddrNau7802  = 0x2A;

// Compile-time forbidden-pin guard: fails the build if any mainboard GPIO
// accidentally touches OPI PSRAM (33..37) or strapping pins (45..46).
constexpr bool isMainboardPinAllowed(int gpio) {
    return (gpio >= 0 && gpio <= 48) &&
           !(gpio >= 33 && gpio <= 37) &&
           (gpio != 45) && (gpio != 46);
}

static_assert(isMainboardPinAllowed(kBootBtn),      "kBootBtn violates forbidden pin rule");
static_assert(isMainboardPinAllowed(kV12DivAdc),    "kV12DivAdc violates forbidden pin rule");
static_assert(isMainboardPinAllowed(kPogoFaultN),   "kPogoFaultN violates forbidden pin rule");
static_assert(isMainboardPinAllowed(kBottleAOk),    "kBottleAOk violates forbidden pin rule");
static_assert(isMainboardPinAllowed(kPumpAIn1),     "kPumpAIn1 violates forbidden pin rule");
static_assert(isMainboardPinAllowed(kPumpAIn2),     "kPumpAIn2 violates forbidden pin rule");
static_assert(isMainboardPinAllowed(kPumpBIn1),     "kPumpBIn1 violates forbidden pin rule");
static_assert(isMainboardPinAllowed(kPumpBIn2),     "kPumpBIn2 violates forbidden pin rule");
static_assert(isMainboardPinAllowed(kI2c0Sda),      "kI2c0Sda violates forbidden pin rule");
static_assert(isMainboardPinAllowed(kI2c0Scl),      "kI2c0Scl violates forbidden pin rule");
static_assert(isMainboardPinAllowed(kTofIntN),      "kTofIntN violates forbidden pin rule");
static_assert(isMainboardPinAllowed(kWdtHeartbeat), "kWdtHeartbeat violates forbidden pin rule");
static_assert(isMainboardPinAllowed(kHwSafetyFb),   "kHwSafetyFb violates forbidden pin rule");
static_assert(isMainboardPinAllowed(kBuzzerPwm),    "kBuzzerPwm violates forbidden pin rule");
static_assert(isMainboardPinAllowed(kFillLedPwm),   "kFillLedPwm violates forbidden pin rule");
static_assert(isMainboardPinAllowed(kMicSck),       "kMicSck violates forbidden pin rule");
static_assert(isMainboardPinAllowed(kMicWs),        "kMicWs violates forbidden pin rule");
static_assert(isMainboardPinAllowed(kMicSd),        "kMicSd violates forbidden pin rule");
static_assert(isMainboardPinAllowed(kCm4PwrEn),     "kCm4PwrEn violates forbidden pin rule");
static_assert(isMainboardPinAllowed(kUsbDn),        "kUsbDn violates forbidden pin rule");
static_assert(isMainboardPinAllowed(kUsbDp),        "kUsbDp violates forbidden pin rule");
static_assert(isMainboardPinAllowed(kManualBtnN),   "kManualBtnN violates forbidden pin rule");
static_assert(isMainboardPinAllowed(kCm4UartTx),    "kCm4UartTx violates forbidden pin rule");
static_assert(isMainboardPinAllowed(kCm4UartRx),    "kCm4UartRx violates forbidden pin rule");
static_assert(isMainboardPinAllowed(kDispUartTx),   "kDispUartTx violates forbidden pin rule");
static_assert(isMainboardPinAllowed(kDispUartRx),   "kDispUartRx violates forbidden pin rule");
static_assert(isMainboardPinAllowed(kPogoPwrEn),    "kPogoPwrEn violates forbidden pin rule");
static_assert(isMainboardPinAllowed(kShutterStat),  "kShutterStat violates forbidden pin rule");
static_assert(isMainboardPinAllowed(kBottleBOk),    "kBottleBOk violates forbidden pin rule");
static_assert(isMainboardPinAllowed(kPogoSda),      "kPogoSda violates forbidden pin rule");
static_assert(isMainboardPinAllowed(kPogoScl),      "kPogoScl violates forbidden pin rule");

#if defined(ARDUINO_ARCH_ESP32) && defined(COMPANION_TARGET_MAINBOARD)
#include <driver/gpio.h>

// Releases ROM UART0 bindings from GPIO43 (SHUTTER_STAT) and GPIO44 (BOTTLE_B_OK)
// immediately at boot before any GPIO configuration or peripheral startup.
inline void initBootSafePins() {
    gpio_reset_pin(static_cast<gpio_num_t>(kShutterStat));
    gpio_reset_pin(static_cast<gpio_num_t>(kBottleBOk));
}
#endif

// ── Waveshare ESP32-S3-Touch-LCD-1.47 fixed module pin map ────────────────
#ifdef COMPANION_TARGET_DISPLAY_147
constexpr int kLcdDc        = 45;
constexpr int kLcdCs        = 21;
constexpr int kLcdSck       = 38;
constexpr int kLcdMosi      = 39;
constexpr int kLcdRst       = 40;
constexpr int kLcdBl        = 46;
constexpr int kTouchSda     = 42;
constexpr int kTouchScl     = 41;
constexpr int kTouchRst     = 47;
constexpr int kTouchInt     = 48;
constexpr int kDispLinkTx   = 43;  // UART1 to mainboard GPIO41 (gpio_reset_pin(43) at boot!)
constexpr int kDispLinkRx   = 44;  // UART1 from mainboard GPIO40 (gpio_reset_pin(44) at boot!)
constexpr int kScreenWidth  = 172;
constexpr int kScreenHeight = 320;
#endif

}  // namespace companion_pins
