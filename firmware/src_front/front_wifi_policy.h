#pragma once
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "proto_msg.h"
#include "wifi_policy.h"

// Keyboard layer, shift, summary formatting and pacing rules for the enclosure Wi-Fi flow.
namespace front_ui {

constexpr size_t kWifiSsidMaxLen = WIFI_SSID_MAX;
constexpr size_t kWifiPasswordMaxLen = WIFI_PASS_MAX;

enum class KeyboardLayer : uint8_t { Letters, Numbers, Symbols };
enum class ShiftState : uint8_t { Off, Once, Lock };
enum class WifiStep : uint8_t { Idle, NetworkName, Password, Connecting, CustomText };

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

constexpr bool textEntryCanSubmit(size_t length, size_t maxLen, bool allowEmpty) {
  return (allowEmpty || length > 0) && length <= maxLen;
}

// Printable characters reachable from each keyboard layer, excluding space.
constexpr const char *kWifiLayerChars[4] = {
    "qwertyuiopasdfghjklzxcvbnm",
    "QWERTYUIOPASDFGHJKLZXCVBNM",
    "1234567890-/:;()$&@\".,?!'_#",
    "[]{}#%^*+=_\\|~<>`$&@.,?!'-/",
};

// Floating key-indicator lifecycle so rapid taps and repeated same-key presses
// always show a crisp visual pulse above the pressed keycap.
enum class KeyPopVisual : uint8_t { Hidden, Held, PulseA, PulseB, Linger };

constexpr uint32_t kKeyPopPulseMs = 55;
constexpr uint32_t kKeyPopLingerMs = 135;

struct KeyPopState {
  bool visible = false;
  bool held = false;
  bool pulseAlt = false;
  uint16_t keyId = 0xFFFF;
  uint32_t pulseUntilMs = 0;
  uint32_t hideAtMs = 0;

  void reset() {
    visible = false;
    held = false;
    keyId = 0xFFFF;
    pulseUntilMs = 0;
    hideAtMs = 0;
  }

  void press(uint16_t id) {
    visible = true;
    held = true;
    keyId = id;
  }

  void commit(uint16_t id, uint32_t nowMs) {
    visible = true;
    held = false;
    keyId = id;
    pulseAlt = !pulseAlt;
    pulseUntilMs = nowMs + kKeyPopPulseMs;
    hideAtMs = nowMs + kKeyPopLingerMs;
  }

  void cancelIfHeld() {
    if (held) reset();
  }

  KeyPopVisual visual(uint32_t nowMs) const {
    if (!visible) return KeyPopVisual::Hidden;
    if (held) return KeyPopVisual::Held;
    if (int32_t(nowMs - hideAtMs) >= 0) return KeyPopVisual::Hidden;
    if (int32_t(nowMs - pulseUntilMs) < 0) {
      return pulseAlt ? KeyPopVisual::PulseA : KeyPopVisual::PulseB;
    }
    return KeyPopVisual::Linger;
  }

  bool tick(uint32_t nowMs) {
    if (visible && !held && int32_t(nowMs - hideAtMs) >= 0) {
      reset();
      return true;
    }
    return false;
  }
};

// Paces queued keyboard ticks over half-duplex J9 so each 27 ms SND_TICK gets
// enough silence before the next click to stay clearly countable on rapid taps,
// while leaving quiet windows between ticks for background J9 status/flavor polls.
constexpr uint8_t kKeyTickQueueMax = 12;
constexpr uint32_t kKeyTickMinGapMs = 75;

struct KeyTickPacer {
  uint8_t pending = 0;
  bool hasSent = false;
  uint32_t lastSentMs = 0;

  void reset() {
    pending = 0;
    hasSent = false;
    lastSentMs = 0;
  }

  void enqueue() {
    if (pending < kKeyTickQueueMax) ++pending;
  }

  bool ready(uint32_t nowMs) const {
    if (pending == 0) return false;
    if (!hasSent) return true;
    return uint32_t(nowMs - lastSentMs) >= kKeyTickMinGapMs;
  }

  bool take(uint32_t nowMs) {
    if (!ready(nowMs)) return false;
    --pending;
    hasSent = true;
    lastSentMs = nowMs;
    return true;
  }
};

inline void formatIpv4(uint32_t ipNetOrder, char *out, size_t outSize) {
  if (!out || outSize == 0) return;
  if (ipNetOrder == 0) {
    out[0] = '\0';
    return;
  }
  const unsigned a = static_cast<unsigned>(ipNetOrder & 0xFFu);
  const unsigned b = static_cast<unsigned>((ipNetOrder >> 8) & 0xFFu);
  const unsigned c = static_cast<unsigned>((ipNetOrder >> 16) & 0xFFu);
  const unsigned d = static_cast<unsigned>((ipNetOrder >> 24) & 0xFFu);
  snprintf(out, outSize, "%u.%u.%u.%u", a, b, c, d);
}

// One-line summary shown on the Settings overview "Wi-Fi" row.
inline void wifiSummaryText(const WifiStatusPayload &st, bool known, char *out, size_t outSize) {
  if (!out || outSize == 0) return;
  if (!known) {
    snprintf(out, outSize, "Not connected");
    return;
  }
  if ((st.flags & WIFI_ST_F_RADIO_UP) == 0) {
    snprintf(out, outSize, "Unavailable");
    return;
  }
  if (st.state == WIFI_STATE_CONNECTED && st.ssid[0] != '\0') {
    wifi_policy::copyBounded(out, outSize, st.ssid);
    return;
  }
  if (st.state == WIFI_STATE_CONNECTING) {
    snprintf(out, outSize, (st.flags & WIFI_ST_F_RECONNECT) ? "Reconnecting..." : "Connecting...");
    return;
  }
  if (st.state == WIFI_STATE_SUSPENDED) {
    snprintf(out, outSize, "Paused");
    return;
  }
  snprintf(out, outSize, "Not connected");
}

// Secondary line inside the connected ice card ("Connected • 192.168.1.42 • Strong",
// or "Connected • Cloud online • Strong" when the cloud relay is up).
inline void wifiConnectedDetail(const WifiStatusPayload &st, char *out, size_t outSize,
                                bool cloudOnline = false) {
  if (!out || outSize == 0) return;
  const char *sig = wifi_policy::signalWord(st.rssi);
  if (cloudOnline) {
    if (sig[0] != '\0') {
      snprintf(out, outSize, "Connected  \xE2\x80\xA2  Cloud online  \xE2\x80\xA2  %s", sig);
    } else {
      snprintf(out, outSize, "Connected  \xE2\x80\xA2  Cloud online");
    }
    return;
  }
  char ipStr[20] = {};
  formatIpv4(st.ip, ipStr, sizeof(ipStr));
  if (ipStr[0] != '\0' && sig[0] != '\0') {
    snprintf(out, outSize, "Connected  \xE2\x80\xA2  %s  \xE2\x80\xA2  %s", ipStr, sig);
  } else if (ipStr[0] != '\0') {
    snprintf(out, outSize, "Connected  \xE2\x80\xA2  %s", ipStr);
  } else if (sig[0] != '\0') {
    snprintf(out, outSize, "Connected  \xE2\x80\xA2  %s", sig);
  } else {
    snprintf(out, outSize, "Connected");
  }
}

}  // namespace front_ui
