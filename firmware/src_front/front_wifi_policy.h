#pragma once
#include <stddef.h>
#include <stdint.h>

// Keyboard layer, shift and validation rules for the enclosure Wi-Fi entry flow.
namespace front_ui {

constexpr size_t kWifiSsidMaxLen = 32;
constexpr size_t kWifiPasswordMaxLen = 63;

enum class KeyboardLayer : uint8_t { Letters, Numbers, Symbols };
enum class ShiftState : uint8_t { Off, Once, Lock };
enum class WifiStep : uint8_t { Idle, NetworkName, Password, Connecting };

struct KeyboardState {
  KeyboardLayer layer = KeyboardLayer::Letters;
  ShiftState shift = ShiftState::Off;

  void reset() {
    layer = KeyboardLayer::Letters;
    shift = ShiftState::Off;
  }

  void pressShift() {
    if (layer != KeyboardLayer::Letters) return;
    switch (shift) {
      case ShiftState::Off:  shift = ShiftState::Once; break;
      case ShiftState::Once: shift = ShiftState::Lock; break;
      case ShiftState::Lock: shift = ShiftState::Off;  break;
    }
  }

  void pressNumbersToggle() {
    if (layer == KeyboardLayer::Letters) {
      layer = KeyboardLayer::Numbers;
      shift = ShiftState::Off;
    } else {
      layer = KeyboardLayer::Letters;
      shift = ShiftState::Off;
    }
  }

  void pressSymbolsToggle() {
    if (layer == KeyboardLayer::Numbers) layer = KeyboardLayer::Symbols;
    else if (layer == KeyboardLayer::Symbols) layer = KeyboardLayer::Numbers;
  }

  void typedCharacter() {
    if (layer == KeyboardLayer::Letters && shift == ShiftState::Once) {
      shift = ShiftState::Off;
    }
  }

  bool uppercase() const {
    return layer == KeyboardLayer::Letters && shift != ShiftState::Off;
  }

  uint8_t mapIndex() const {
    if (layer == KeyboardLayer::Numbers) return 2;
    if (layer == KeyboardLayer::Symbols) return 3;
    return shift == ShiftState::Off ? 0 : 1;
  }
};

constexpr bool wifiCanSubmit(WifiStep step, bool customNetwork, size_t length) {
  return step == WifiStep::NetworkName ? (length > 0 && length <= kWifiSsidMaxLen)
       : step == WifiStep::Password    ? ((customNetwork || length > 0) && length <= kWifiPasswordMaxLen)
                                       : false;
}

// Printable characters reachable from each keyboard layer, excluding space.
constexpr const char *kWifiLayerChars[4] = {
    "qwertyuiopasdfghjklzxcvbnm",
    "QWERTYUIOPASDFGHJKLZXCVBNM",
    "1234567890-/:;()$&@\".,?!'_#",
    "[]{}#%^*+=_\\|~<>`$&@.,?!'-/",
};

}  // namespace front_ui
