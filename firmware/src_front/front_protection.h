#pragma once

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "proto_msg.h"

// Pure host-testable formatting and state policy for leak protection,
// unexplained-refill lockout, and cold-core foam health on the enclosure display.
namespace front_ui {

enum class ProtectionTone : uint8_t {
  Neutral = 0,
  Good,
  Warn,
  Alert,
};

struct LeakAlertView {
  bool        visible;
  bool        isDeepFlood;
  bool        isRefillLock;
  bool        liveDry;
  bool        showSilence;
  bool        silenceEnabled;
  bool        resetEnabled;
  const char *kicker;
  const char *title;
  const char *body;
  const char *silenceLabel;
  const char *resetLabel;
  char        liveLine[80];
};

inline bool isLeakNotice(uint8_t noticeKind) {
  return noticeKind == NOTICE_LEAK || noticeKind == NOTICE_REFILL_LEAK;
}

inline void formatLeakAlert(uint8_t noticeKind, bool protFresh,
                            const ProtectionPayload &p, LeakAlertView &out) {
  out = LeakAlertView{};
  if (!isLeakNotice(noticeKind)) return;

  out.visible = true;
  if (noticeKind == NOTICE_REFILL_LEAK) {
    out.isRefillLock   = true;
    out.kicker         = "CARBONATOR LEAK LOCKOUT";
    out.title          = "Unexplained refills";
    out.body           = "Two refills ran with under 50 mL dispensed. "
                         "The refill pump is locked out to prevent an internal leak. "
                         "Inspect the carbonator lines before resetting.";
    out.showSilence    = false;
    out.silenceEnabled = false;
    out.silenceLabel   = "";
    out.resetEnabled   = true;
    out.resetLabel     = "Reset lockout";
    if (protFresh) {
      snprintf(out.liveLine, sizeof(out.liveLine),
               "Unexplained refills: %u / 2  |  Dispensed: %u mL",
               static_cast<unsigned>(p.unexplainedCount),
               static_cast<unsigned>(p.dispensedMl));
    } else {
      snprintf(out.liveLine, sizeof(out.liveLine),
               "Refill valve V-K and pump are locked out.");
    }
    return;
  }

  const bool deep = protFresh && p.leakState == LEAK_ST_DEEP_FLOOD;
  const bool liveDry = protFresh && ((p.flags & PROT_F_LEAK_LIVE_DRY) != 0);
  const bool silenced = protFresh && ((p.flags & PROT_F_LEAK_SILENCED) != 0);

  out.isDeepFlood    = deep;
  out.liveDry        = liveDry;
  out.kicker         = deep ? "DEEP SUMP FLOOD ALERT" : "WATER LEAK ALERT";
  out.title          = deep ? "Deep sump flood" : "Sump leak detected";
  out.body           = deep
      ? "Deep water was detected in the front sump. All valves and the refill pump "
        "are shut off. Close the water supply and dry the sump completely."
      : "Water was detected in the front sump. All valves and the refill pump are "
        "shut off. Inspect inside and dry the sump completely.";
  out.showSilence    = true;
  out.silenceEnabled = !silenced;
  out.silenceLabel   = silenced ? "Alarm silenced" : "Silence alarm";
  out.resetEnabled   = liveDry;
  out.resetLabel     = "Reset";

  if (!protFresh) {
    snprintf(out.liveLine, sizeof(out.liveLine),
             "Sump sensor: reading...");
  } else if (liveDry) {
    snprintf(out.liveLine, sizeof(out.liveLine),
             "Sump sensor: DRY (ratio %u.%02u) - safe to Reset",
             static_cast<unsigned>(p.leakRatioX1000 / 1000),
             static_cast<unsigned>((p.leakRatioX1000 % 1000) / 10));
  } else if (deep || (p.leakRefHz > 0 && p.leakRefHz < 120000)) {
    snprintf(out.liveLine, sizeof(out.liveLine),
             "Sump sensor: FLOODED (%lu kHz) - dry sump before Reset",
             static_cast<unsigned long>(p.leakRefHz / 1000));
  } else if (p.leakRefHz == 0) {
    snprintf(out.liveLine, sizeof(out.liveLine),
             "Sump sensor: fault (0 kHz) - check connection");
  } else {
    snprintf(out.liveLine, sizeof(out.liveLine),
             "Sump sensor: WET (ratio %u.%02u) - dry sump before Reset",
             static_cast<unsigned>(p.leakRatioX1000 / 1000),
             static_cast<unsigned>((p.leakRatioX1000 % 1000) / 10));
  }
}

inline void formatSumpStickValue(bool fresh, const ProtectionPayload &p,
                                 char *buf, size_t n, ProtectionTone &tone) {
  tone = ProtectionTone::Neutral;
  if (!fresh) {
    snprintf(buf, n, "--");
    return;
  }
  switch (p.leakState) {
    case LEAK_ST_DRY:
      tone = ProtectionTone::Good;
      snprintf(buf, n, "Dry (%u.%02u)",
               static_cast<unsigned>(p.leakRatioX1000 / 1000),
               static_cast<unsigned>((p.leakRatioX1000 % 1000) / 10));
      break;
    case LEAK_ST_LEAK:
      tone = ProtectionTone::Alert;
      snprintf(buf, n, "LEAK (%u.%02u)",
               static_cast<unsigned>(p.leakRatioX1000 / 1000),
               static_cast<unsigned>((p.leakRatioX1000 % 1000) / 10));
      break;
    case LEAK_ST_DEEP_FLOOD:
      tone = ProtectionTone::Alert;
      snprintf(buf, n, "FLOOD (%lu kHz)", static_cast<unsigned long>(p.leakRefHz / 1000));
      break;
    case LEAK_ST_SENSOR_FAULT:
      tone = ProtectionTone::Warn;
      snprintf(buf, n, p.leakRefHz == 0 ? "Not connected" : "Sensor fault");
      break;
    default:
      snprintf(buf, n, "Checking");
      break;
  }
}

inline void formatUnexplainedValue(bool fresh, const ProtectionPayload &p,
                                   char *buf, size_t n, ProtectionTone &tone) {
  tone = ProtectionTone::Neutral;
  if (!fresh) {
    snprintf(buf, n, "--");
    return;
  }
  if (p.flags & PROT_F_REFILL_LOCKED) {
    tone = ProtectionTone::Alert;
    snprintf(buf, n, "Locked (%u/2)", static_cast<unsigned>(p.unexplainedCount));
  } else if (p.unexplainedCount > 0) {
    tone = ProtectionTone::Warn;
    snprintf(buf, n, "%u / 2", static_cast<unsigned>(p.unexplainedCount));
  } else {
    tone = ProtectionTone::Good;
    snprintf(buf, n, "0 / 2");
  }
}

inline void formatFoamStatusValue(bool fresh, const ProtectionPayload &p,
                                  char *buf, size_t n, ProtectionTone &tone) {
  tone = ProtectionTone::Neutral;
  if (!fresh) {
    snprintf(buf, n, "--");
    return;
  }
  switch (p.foamStatus) {
    case FOAM_ST_HEALTHY:
      tone = ProtectionTone::Good;
      snprintf(buf, n, "Healthy (%u.%02ux)",
               static_cast<unsigned>(p.foamRatioX100 / 100),
               static_cast<unsigned>(p.foamRatioX100 % 100));
      break;
    case FOAM_ST_DEGRADED:
      tone = ProtectionTone::Warn;
      snprintf(buf, n, "DEGRADED (%u.%02ux)",
               static_cast<unsigned>(p.foamRatioX100 / 100),
               static_cast<unsigned>(p.foamRatioX100 % 100));
      break;
    default:
      tone = ProtectionTone::Neutral;
      snprintf(buf, n, "Calibrating %u/5", static_cast<unsigned>(p.foamSamples));
      break;
  }
}

inline void formatFoamRateValue(bool fresh, const ProtectionPayload &p,
                                char *buf, size_t n) {
  if (!fresh || p.foamSamples == 0) {
    snprintf(buf, n, "--");
    return;
  }
  if (p.foamBaselineX100 > 0 && p.foamStatus != FOAM_ST_CALIBRATING) {
    snprintf(buf, n, "%u.%02u / %u.%02u °C/h",
             static_cast<unsigned>(p.foamCurrentX100 / 100),
             static_cast<unsigned>(p.foamCurrentX100 % 100),
             static_cast<unsigned>(p.foamBaselineX100 / 100),
             static_cast<unsigned>(p.foamBaselineX100 % 100));
  } else {
    snprintf(buf, n, "%u.%02u °C/h",
             static_cast<unsigned>(p.foamCurrentX100 / 100),
             static_cast<unsigned>(p.foamCurrentX100 % 100));
  }
}

inline void formatFoamCyclesValue(bool fresh, const ProtectionPayload &p,
                                  char *buf, size_t n) {
  if (!fresh) {
    snprintf(buf, n, "--");
    return;
  }
  if (p.foamSamples == 0) {
    snprintf(buf, n, (p.flags & PROT_F_FOAM_TRACKING) ? "Tracking idle" : "0 (waiting)");
    return;
  }
  if (p.foamLastOffMin > 0) {
    snprintf(buf, n, "%u (%u min off)",
             static_cast<unsigned>(p.foamSamples),
             static_cast<unsigned>(p.foamLastOffMin));
  } else {
    snprintf(buf, n, "%u", static_cast<unsigned>(p.foamSamples));
  }
}

inline void formatSensorsSummary(bool fresh, const ProtectionPayload &p,
                                 char *buf, size_t n, ProtectionTone &tone) {
  tone = ProtectionTone::Neutral;
  if (!fresh) {
    if (n) buf[0] = '\0';
    return;
  }
  if ((p.flags & PROT_F_LEAK_LATCHED) || p.leakState == LEAK_ST_LEAK ||
      p.leakState == LEAK_ST_DEEP_FLOOD) {
    tone = ProtectionTone::Alert;
    snprintf(buf, n, "Sump leak");
  } else if (p.flags & PROT_F_REFILL_LOCKED) {
    tone = ProtectionTone::Alert;
    snprintf(buf, n, "Refill locked");
  } else if (p.foamStatus == FOAM_ST_DEGRADED) {
    tone = ProtectionTone::Warn;
    snprintf(buf, n, "Foam degraded");
  } else if (p.unexplainedCount > 0) {
    tone = ProtectionTone::Warn;
    snprintf(buf, n, "1 unexplained refill");
  } else if (p.leakState == LEAK_ST_SENSOR_FAULT) {
    tone = ProtectionTone::Neutral;
    snprintf(buf, n, p.leakRefHz == 0 ? "No leak stick" : "Leak stick fault");
  } else if (p.leakState == LEAK_ST_DRY) {
    tone = ProtectionTone::Good;
    snprintf(buf, n, "All normal");
  } else {
    if (n) buf[0] = '\0';
  }
}

}  // namespace front_ui
