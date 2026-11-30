#pragma once

#include <stddef.h>
#include <stdint.h>

#include "lan_protocol.h"
#include "proto_msg.h"

// Pure host-testable faucet security & direct-OTA policy helpers.
// Used by src_faucet (ble_link, cloud_ota) and tested on the native host.
namespace direct_ota_policy {

constexpr uint8_t kBusyStatusMask =
    STATUS_F_PRIMING | STATUS_F_FILLING | STATUS_F_CLEANING |
    STATUS_F_AIRING | STATUS_F_POURING | STATUS_F_REFILL | STATUS_F_GAS_TRIP;

constexpr uint32_t kAutoUpdateFailCooldownMs = 2UL * 3600UL * 1000UL;  // 2 hours

inline bool isMachineBusy(const CloudTelemetryPayload &t) {
  if ((t.statusFlags & kBusyStatusMask) != 0) return true;
  if (t.notice == NOTICE_SWEEP || t.notice == NOTICE_MOVE ||
      t.notice == NOTICE_LEAK || t.notice == NOTICE_REFILL_LEAK) {
    return true;
  }
  return false;
}

inline bool hasSafetyFault(const CloudTelemetryPayload &t) {
  if ((t.statusFlags & STATUS_F_GAS_TRIP) != 0) return true;
  if (t.notice == NOTICE_LEAK || t.notice == NOTICE_REFILL_LEAK ||
      t.notice == NOTICE_NO_WATER) {
    return true;
  }
  if ((t.rtcFlags & CLOUD_TEL_F_LEAK_FAULT) != 0) return true;
  if (t.coldState == 0 || t.coldState == 4) return true;
  if (t.refillState == 3 || t.refillState == 4) return true;
  return false;
}

inline bool isOvernightWindow(uint8_t localHour, uint8_t rtcFlags) {
  if (localHour >= 2 && localHour < 5) return true;
  if ((rtcFlags & CLOUD_TEL_F_QUIET_NOW) != 0 &&
      (localHour >= 22 || localHour < 6)) {
    return true;
  }
  return false;
}

inline bool shouldTriggerAutoUpdate(bool autoUpdateEnabled,
                                    bool updateAvail,
                                    bool otaIdle,
                                    bool haveTelemetry,
                                    const CloudTelemetryPayload &t,
                                    bool localTimeValid,
                                    uint8_t localHour,
                                    bool cooldownActive) {
  if (!autoUpdateEnabled || !updateAvail || !otaIdle || !haveTelemetry ||
      !localTimeValid || cooldownActive) {
    return false;
  }
  if (isMachineBusy(t) || hasSafetyFault(t)) return false;
  if ((t.rtcFlags & CLOUD_TEL_F_IDLE_ASLEEP) == 0) return false;
  return isOvernightWindow(localHour, t.rtcFlags);
}

// Physical/wet cycle starts and factory reset require Bluetooth proximity;
// stops and cancels remain allowed remotely over LAN/Cloud.
inline bool requiresBleProximity(uint8_t innerMsgType) {
  return innerMsgType == MSG_FILL_START ||
         innerMsgType == MSG_CLEAN_START ||
         innerMsgType == MSG_PRIME_OPEN ||
         innerMsgType == MSG_FACTORY_RESET;
}

// Copies clean UTF-8 bytes up to `maxLen`, stripping ASCII control characters
// (< 0x20 and 0x7F) and trimming any trailing truncated UTF-8 sequence.
inline size_t sanitizeUtf8Name(const uint8_t *in, size_t inLen,
                               char *out, size_t maxLen) {
  if (!out || maxLen == 0) return 0;
  size_t n = 0;
  if (in) {
    for (size_t i = 0; i < inLen && n < maxLen; ++i) {
      const uint8_t c = in[i];
      if (c < 0x20u || c == 0x7Fu) continue;
      out[n++] = static_cast<char>(c);
    }
  }
  while (n > 0) {
    const uint8_t last = static_cast<uint8_t>(out[n - 1]);
    if ((last & 0x80u) == 0) break;  // ASCII
    size_t start = n - 1;
    while (start > 0 && (static_cast<uint8_t>(out[start]) & 0xC0u) == 0x80u) {
      --start;
    }
    const uint8_t lead = static_cast<uint8_t>(out[start]);
    size_t expected = 1;
    if ((lead & 0xE0u) == 0xC0u) expected = 2;
    else if ((lead & 0xF0u) == 0xE0u) expected = 3;
    else if ((lead & 0xF8u) == 0xF0u) expected = 4;
    else {
      n = start;
      continue;
    }
    if (n - start < expected) {
      n = start;
      break;
    }
    break;
  }
  return n;
}

}  // namespace direct_ota_policy
