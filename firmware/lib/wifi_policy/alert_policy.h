#pragma once

#include <stddef.h>
#include <stdint.h>

#include "proto_msg.h"

// ════════════════════════════════════════════════════════════
//  Machine Alert Policy (pure host-testable)
// ════════════════════════════════════════════════════════════
//
// Evaluates compact CloudTelemetryPayload snapshots from the main board into
// edge-triggered alert states for homesodamachine.com push notifications.
//
// Standard notifications (always included when Notifications are on):
//   - gas_alarm     : CO2 / gas detector tripped
//   - water_leak    : sump leak stick tripped or unexplained-refill lockout latched
//   - no_water      : carbonator refill timeout / no-water notice
//   - refill_fault  : carbonator refill fault without no_water notice
//   - cold_fault    : cold loop fault or freeze cutoff
//   - warm_tank     : tank >= 9.0 C sustained for 10 min after startup cooling
//
// Optional notification (explicit opt-in "Low flavor" toggle):
//   - low_flavor_a  : Flavor 1 reservoir <= 1 segment sustained 15 s
//   - low_flavor_b  : Flavor 2 reservoir <= 1 segment sustained 15 s

namespace alert_policy {

enum AlertId : uint8_t {
  ALERT_GAS = 0,
  ALERT_NO_WATER = 1,
  ALERT_REFILL_FAULT = 2,
  ALERT_COLD_FAULT = 3,
  ALERT_WARM_TANK = 4,
  ALERT_LOW_FLAVOR_A = 5,
  ALERT_LOW_FLAVOR_B = 6,
  ALERT_WATER_LEAK = 7,
  ALERT_COUNT = 8,
};

inline const char *alertCode(AlertId id) {
  switch (id) {
    case ALERT_GAS:          return "gas_alarm";
    case ALERT_NO_WATER:     return "no_water";
    case ALERT_REFILL_FAULT: return "refill_fault";
    case ALERT_COLD_FAULT:   return "cold_fault";
    case ALERT_WARM_TANK:    return "warm_tank";
    case ALERT_LOW_FLAVOR_A: return "low_flavor_a";
    case ALERT_LOW_FLAVOR_B: return "low_flavor_b";
    case ALERT_WATER_LEAK:   return "water_leak";
    default:                 return "";
  }
}

inline bool isOptionalLowFlavor(AlertId id) {
  return id == ALERT_LOW_FLAVOR_A || id == ALERT_LOW_FLAVOR_B;
}

constexpr int16_t  kWarmTankTriggerCx10 = 90;      // 9.0 C (48.2 F)
constexpr int16_t  kWarmTankClearCx10   = 55;      // 5.5 C (41.9 F) hysteresis
constexpr uint32_t kWarmTankHoldMs      = 600000;  // 10 minutes sustained
constexpr uint32_t kLowFlavorHoldMs     = 15000;   // 15 seconds sustained
constexpr uint8_t  kLowFlavorTrigger    = 1;       // <= 1 segment (~13 servings or empty)
constexpr uint8_t  kLowFlavorClear      = 2;       // >= 2 segments clears alert

struct AlertEvalResult {
  uint8_t activeMask = 0;
  uint8_t newlyActiveMask = 0;
  uint8_t newlyClearedMask = 0;
};

class AlertTracker {
 public:
  void reset() {
    activeMask_ = 0;
    warmSinceMs_ = 0;
    warmPending_ = false;
    for (int i = 0; i < 2; ++i) {
      lowSinceMs_[i] = 0;
      lowPending_[i] = false;
    }
  }

  uint8_t activeMask() const { return activeMask_; }

  AlertEvalResult evaluate(const CloudTelemetryPayload &t, uint32_t nowMs) {
    const uint8_t prev = activeMask_;
    uint8_t next = 0;

    // 1. Gas alarm (immediate)
    if ((t.statusFlags & STATUS_F_GAS_TRIP) != 0) {
      next |= alertBit(ALERT_GAS);
    }

    // 1b. Sump leak or unexplained-refill lockout (immediate)
    if (t.notice == NOTICE_LEAK || t.notice == NOTICE_REFILL_LEAK ||
        (t.rtcFlags & CLOUD_TEL_F_LEAK_FAULT) != 0) {
      next |= alertBit(ALERT_WATER_LEAK);
    }

    // 2. No-water / refill timeout (collapsed into one clear alert)
    const bool noWater = (t.notice == NOTICE_NO_WATER) || (t.refillState == 3);
    if (noWater) {
      next |= alertBit(ALERT_NO_WATER);
    } else if (t.refillState == 4) {
      // Dedicated refill fault when not already covered by no-water notice.
      next |= alertBit(ALERT_REFILL_FAULT);
    }

    // 3. Cold-loop fault (0=Fault) or freeze cutoff (4=Freeze)
    if (t.coldState == 0 || t.coldState == 4) {
      next |= alertBit(ALERT_COLD_FAULT);
    }

    // 4. Warm tank sustained 10 min after startup cooling (hysteresis clear < 5.5 C)
    const bool coldValidForWarm =
        (t.startupCoolingS == 0) &&
        (t.coldState != 1) &&            // 1 = Off
        (t.tankCx10 != TEMP_UNREAD);
    const bool prevWarm = (prev & alertBit(ALERT_WARM_TANK)) != 0;
    if (!coldValidForWarm) {
      warmPending_ = false;
    } else if (prevWarm) {
      if (t.tankCx10 > kWarmTankClearCx10) {
        next |= alertBit(ALERT_WARM_TANK);
      }
      warmPending_ = false;
    } else if (t.tankCx10 >= kWarmTankTriggerCx10) {
      if (!warmPending_) {
        warmPending_ = true;
        warmSinceMs_ = nowMs;
      } else if (static_cast<uint32_t>(nowMs - warmSinceMs_) >= kWarmTankHoldMs) {
        next |= alertBit(ALERT_WARM_TANK);
      }
    } else {
      warmPending_ = false;
    }

    // 5. Low flavor A / B (sustained 15 s, clears when level >= 2)
    const bool levelsValid = (t.levelFlags & LEVEL_F_VALID) != 0;
    for (int ch = 0; ch < 2; ++ch) {
      const AlertId aid = (ch == 0) ? ALERT_LOW_FLAVOR_A : ALERT_LOW_FLAVOR_B;
      const bool prevLow = (prev & alertBit(aid)) != 0;
      const uint8_t lv = t.level[ch];
      if (!levelsValid || lv == LEVEL_UNKNOWN) {
        // Hold previous state on transient unread; don't start new pending timer.
        if (prevLow) next |= alertBit(aid);
        lowPending_[ch] = false;
        continue;
      }
      if (prevLow) {
        if (lv < kLowFlavorClear) {
          next |= alertBit(aid);
        }
        lowPending_[ch] = false;
      } else if (lv <= kLowFlavorTrigger) {
        if (!lowPending_[ch]) {
          lowPending_[ch] = true;
          lowSinceMs_[ch] = nowMs;
        } else if (static_cast<uint32_t>(nowMs - lowSinceMs_[ch]) >= kLowFlavorHoldMs) {
          next |= alertBit(aid);
        }
      } else {
        lowPending_[ch] = false;
      }
    }

    activeMask_ = next;
    AlertEvalResult r{};
    r.activeMask = next;
    r.newlyActiveMask = static_cast<uint8_t>(next & ~prev);
    r.newlyClearedMask = static_cast<uint8_t>(prev & ~next);
    return r;
  }

 private:
  static inline uint8_t alertBit(AlertId id) {
    return static_cast<uint8_t>(1u << static_cast<uint8_t>(id));
  }

  uint8_t  activeMask_ = 0;
  uint32_t warmSinceMs_ = 0;
  bool     warmPending_ = false;
  uint32_t lowSinceMs_[2] = {0, 0};
  bool     lowPending_[2] = {false, false};
};

// Converts UTC Unix seconds + local timezone offset in minutes into civil
// YYYY-MM-DD HH:MM:SS (Howard Hinnant's civil-from-days algorithm, pure integer).
inline bool utcEpochToCivilLocal(int64_t utcEpochSec, int16_t tzOffsetMin, RtcSetPayload &out) {
  if (utcEpochSec < 1700000000LL) return false;  // sanity floor: late 2023
  if (tzOffsetMin < -720 || tzOffsetMin > 840) return false;
  const int64_t localSec = utcEpochSec + static_cast<int64_t>(tzOffsetMin) * 60LL;
  int64_t days = localSec / 86400LL;
  int64_t rem = localSec % 86400LL;
  if (rem < 0) {
    rem += 86400LL;
    --days;
  }
  const uint8_t hour = static_cast<uint8_t>(rem / 3600LL);
  rem %= 3600LL;
  const uint8_t minute = static_cast<uint8_t>(rem / 60LL);
  const uint8_t second = static_cast<uint8_t>(rem % 60LL);

  // Days since 1970-01-01 -> civil Y/M/D
  const int64_t z = days + 719468LL;
  const int64_t era = (z >= 0 ? z : z - 146096LL) / 146097LL;
  const uint32_t doe = static_cast<uint32_t>(z - era * 146097LL);
  const uint32_t yoe = (doe - doe / 1460u + doe / 36524u - doe / 146096u) / 365u;
  int64_t y = static_cast<int64_t>(yoe) + era * 400LL;
  const uint32_t doy = doe - (365u * yoe + yoe / 4u - yoe / 100u);
  const uint32_t mp = (5u * doy + 2u) / 153u;
  const uint8_t d = static_cast<uint8_t>(doy - (153u * mp + 2u) / 5u + 1u);
  const uint8_t m = static_cast<uint8_t>(mp < 10u ? mp + 3u : mp - 9u);
  if (m <= 2u) ++y;
  if (y < 2024 || y > 2099) return false;

  out.year = static_cast<uint16_t>(y);
  out.month = m;
  out.day = d;
  out.hour = hour;
  out.minute = minute;
  out.second = second;
  out.reserved = 0;
  return true;
}

}  // namespace alert_policy
