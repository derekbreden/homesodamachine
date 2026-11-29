#pragma once
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "proto_msg.h"

// Formatting rules for the enclosure Settings -> Updates view and vertical
// geometry constants for the 5-row Settings overview viewport.
namespace front_ui {

namespace settings_overview_layout {
constexpr int kViewportH = 418;    // SCREEN_H (480) - HEADER_H (62)
constexpr int kCoolingY = 6;
constexpr int kCoolingH = 96;
constexpr int kUnitY = 108;
constexpr int kUnitH = 42;
constexpr int kMenuY = 156;
constexpr int kRowH = 46;
constexpr int kRowCount = 5;
constexpr int kForgotNoteY = 390;
constexpr int kForgotNoteH = 22;   // TEXT_H_20
constexpr int kMinRowH = 44;

constexpr int rowY(int index) { return kMenuY + index * kRowH; }
constexpr int menuBottom() { return kMenuY + kRowCount * kRowH; }
constexpr int contentBottom() { return kForgotNoteY + kForgotNoteH; }

static_assert(kRowH >= kMinRowH,
              "settings overview rows must meet 44 px minimum touch target");
static_assert(kUnitY >= kCoolingY + kCoolingH,
              "temperature unit row must clear cooling card");
static_assert(kMenuY >= kUnitY + kUnitH,
              "settings menu rows must clear temperature unit row");
static_assert(kForgotNoteY >= menuBottom(),
              "forgotNote must clear all settings menu rows");
static_assert(contentBottom() <= kViewportH,
              "settings overview must fit inside 418 px viewport without clipping");
}  // namespace settings_overview_layout

enum class UpdatesTone : uint8_t { Neutral, Accent, Warn };

struct UpdatesView {
  char rowSummary[32];
  char headline[40];
  char detail[96];
  char progressNote[48];
  char buttonLabel[24];
  uint8_t buttonAction;
  uint8_t percent;
  bool showProgress;
  bool showButton;
  bool buttonDisabled;
  bool buttonAccent;
  UpdatesTone tone;
};

inline bool updatesPhaseBusy(uint8_t phase) {
  return phase == DIRECT_OTA_PHASE_CHECKING ||
         phase == DIRECT_OTA_PHASE_DOWNLOADING ||
         phase == DIRECT_OTA_PHASE_VERIFYING ||
         phase == DIRECT_OTA_PHASE_INSTALLING ||
         phase == DIRECT_OTA_PHASE_REBOOTING;
}

inline const char *updatesErrorText(uint8_t err) {
  switch (err) {
    case DIRECT_OTA_ERR_NONE:      return "";
    case DIRECT_OTA_ERR_NO_WIFI:   return "Connect to Wi-Fi in Settings first.";
    case DIRECT_OTA_ERR_HTTP:      return "Could not reach homesodamachine.com";
    case DIRECT_OTA_ERR_VERIFY:    return "Download verification failed.";
    case DIRECT_OTA_ERR_BUSY:      return "Machine is busy. Try again when idle.";
    case DIRECT_OTA_ERR_FLASH:     return "Could not write update to board.";
    case DIRECT_OTA_ERR_UNTRUSTED: return "Update request was not authorized.";
    case DIRECT_OTA_ERR_NO_MEM:    return "Not enough memory to update.";
    default:                       return "Update failed.";
  }
}

inline void formatUpdatesProgress(uint8_t pct, uint8_t stepDone, uint8_t stepTotal,
                                  bool includePercent, char *out, size_t outSize) {
  if (!out || outSize == 0) return;
  if (stepTotal > 0) {
    const unsigned cur = stepDone < stepTotal ? unsigned(stepDone) + 1u : unsigned(stepTotal);
    if (includePercent) {
      snprintf(out, outSize, "%u%%  \xE2\x80\xA2  Board %u of %u",
               unsigned(pct), cur, unsigned(stepTotal));
    } else {
      snprintf(out, outSize, "Board %u of %u", cur, unsigned(stepTotal));
    }
  } else if (includePercent) {
    snprintf(out, outSize, "%u%%", unsigned(pct));
  } else {
    out[0] = '\0';
  }
}

inline void formatUpdatesView(const DirectOtaStatePayload &st, bool known,
                              const char *currentVersion, UpdatesView &out) {
  memset(&out, 0, sizeof(out));
  out.buttonAction = DIRECT_OTA_ACT_CHECK;
  out.tone = UpdatesTone::Neutral;

  if (!known) {
    snprintf(out.rowSummary, sizeof(out.rowSummary), "Wi-Fi off");
    snprintf(out.headline, sizeof(out.headline), "Connect to Wi-Fi");
    snprintf(out.detail, sizeof(out.detail),
             "Connect to Wi-Fi in Settings to update directly.");
    out.showButton = false;
    out.buttonDisabled = true;
    return;
  }

  const bool wifiUp = (st.flags & DIRECT_OTA_F_WIFI_UP) != 0;
  const bool updateAvail = (st.flags & DIRECT_OTA_F_UPDATE_AVAIL) != 0;
  const uint8_t pct = st.percent <= 100 ? st.percent : 100;

  char avail[sizeof(st.availVersion)];
  memcpy(avail, st.availVersion, sizeof(avail));
  avail[sizeof(avail) - 1] = '\0';

  switch (st.phase) {
    case DIRECT_OTA_PHASE_CHECKING:
      snprintf(out.rowSummary, sizeof(out.rowSummary), "Checking...");
      snprintf(out.headline, sizeof(out.headline), "Checking for updates...");
      snprintf(out.detail, sizeof(out.detail), "Contacting homesodamachine.com");
      out.showProgress = false;
      out.showButton = true;
      snprintf(out.buttonLabel, sizeof(out.buttonLabel), "Check for updates");
      out.buttonAction = DIRECT_OTA_ACT_CHECK;
      out.buttonDisabled = true;
      out.buttonAccent = false;
      out.tone = UpdatesTone::Accent;
      return;

    case DIRECT_OTA_PHASE_DOWNLOADING:
      snprintf(out.rowSummary, sizeof(out.rowSummary), "Downloading %u%%", unsigned(pct));
      snprintf(out.headline, sizeof(out.headline), "Downloading update...");
      if (avail[0] != '\0') {
        snprintf(out.detail, sizeof(out.detail), "Version %.19s", avail);
      } else {
        snprintf(out.detail, sizeof(out.detail), "Downloading firmware...");
      }
      out.showProgress = true;
      out.percent = pct;
      formatUpdatesProgress(pct, st.stepDone, st.stepTotal, true,
                            out.progressNote, sizeof(out.progressNote));
      out.showButton = true;
      snprintf(out.buttonLabel, sizeof(out.buttonLabel), "Update now");
      out.buttonAction = DIRECT_OTA_ACT_INSTALL;
      out.buttonDisabled = true;
      out.buttonAccent = true;
      out.tone = UpdatesTone::Accent;
      return;

    case DIRECT_OTA_PHASE_VERIFYING:
      snprintf(out.rowSummary, sizeof(out.rowSummary), "Verifying...");
      snprintf(out.headline, sizeof(out.headline), "Verifying...");
      if (avail[0] != '\0') {
        snprintf(out.detail, sizeof(out.detail), "Version %.19s", avail);
      } else {
        snprintf(out.detail, sizeof(out.detail), "Checking firmware integrity...");
      }
      out.showProgress = true;
      out.percent = pct;
      formatUpdatesProgress(pct, st.stepDone, st.stepTotal, true,
                            out.progressNote, sizeof(out.progressNote));
      out.showButton = true;
      snprintf(out.buttonLabel, sizeof(out.buttonLabel), "Update now");
      out.buttonAction = DIRECT_OTA_ACT_INSTALL;
      out.buttonDisabled = true;
      out.buttonAccent = true;
      out.tone = UpdatesTone::Accent;
      return;

    case DIRECT_OTA_PHASE_INSTALLING:
      snprintf(out.rowSummary, sizeof(out.rowSummary), "Installing %u%%", unsigned(pct));
      snprintf(out.headline, sizeof(out.headline), "Installing update...");
      snprintf(out.detail, sizeof(out.detail), "Do not unplug the machine.");
      out.showProgress = true;
      out.percent = pct;
      formatUpdatesProgress(pct, st.stepDone, st.stepTotal, true,
                            out.progressNote, sizeof(out.progressNote));
      out.showButton = true;
      snprintf(out.buttonLabel, sizeof(out.buttonLabel), "Update now");
      out.buttonAction = DIRECT_OTA_ACT_INSTALL;
      out.buttonDisabled = true;
      out.buttonAccent = true;
      out.tone = UpdatesTone::Accent;
      return;

    case DIRECT_OTA_PHASE_REBOOTING:
      snprintf(out.rowSummary, sizeof(out.rowSummary), "Restarting...");
      snprintf(out.headline, sizeof(out.headline), "Restarting...");
      snprintf(out.detail, sizeof(out.detail), "Finishing update...");
      out.showProgress = true;
      out.percent = 100;
      formatUpdatesProgress(100, st.stepDone, st.stepTotal, false,
                            out.progressNote, sizeof(out.progressNote));
      out.showButton = true;
      snprintf(out.buttonLabel, sizeof(out.buttonLabel), "Update now");
      out.buttonAction = DIRECT_OTA_ACT_INSTALL;
      out.buttonDisabled = true;
      out.buttonAccent = true;
      out.tone = UpdatesTone::Accent;
      return;

    case DIRECT_OTA_PHASE_FAILED: {
      snprintf(out.rowSummary, sizeof(out.rowSummary), wifiUp ? "Update failed" : "Wi-Fi off");
      snprintf(out.headline, sizeof(out.headline), "Update failed");
      const char *err = updatesErrorText(st.err);
      snprintf(out.detail, sizeof(out.detail), "%s", err[0] ? err : "Update failed.");
      out.showProgress = false;
      out.showButton = wifiUp;
      if (wifiUp) snprintf(out.buttonLabel, sizeof(out.buttonLabel), "Check for updates");
      out.buttonAction = DIRECT_OTA_ACT_CHECK;
      out.buttonDisabled = !wifiUp;
      out.buttonAccent = false;
      out.tone = UpdatesTone::Warn;
      return;
    }

    case DIRECT_OTA_PHASE_DONE:
      snprintf(out.rowSummary, sizeof(out.rowSummary), "Up to date");
      snprintf(out.headline, sizeof(out.headline), "Up to date");
      if (currentVersion && currentVersion[0] != '\0') {
        snprintf(out.detail, sizeof(out.detail), "Running %.32s", currentVersion);
      } else {
        snprintf(out.detail, sizeof(out.detail), "This machine is up to date.");
      }
      out.showProgress = false;
      out.showButton = wifiUp;
      if (wifiUp) snprintf(out.buttonLabel, sizeof(out.buttonLabel), "Check for updates");
      out.buttonAction = DIRECT_OTA_ACT_CHECK;
      out.buttonDisabled = !wifiUp;
      out.buttonAccent = false;
      out.tone = UpdatesTone::Neutral;
      return;

    case DIRECT_OTA_PHASE_IDLE:
    default:
      if (!wifiUp) {
        snprintf(out.rowSummary, sizeof(out.rowSummary), "Wi-Fi off");
        snprintf(out.headline, sizeof(out.headline), "Connect to Wi-Fi");
        snprintf(out.detail, sizeof(out.detail),
                 "Connect to Wi-Fi in Settings to update directly.");
        out.showProgress = false;
        out.showButton = false;
        out.buttonDisabled = true;
        out.tone = UpdatesTone::Neutral;
        return;
      }
      if (updateAvail) {
        snprintf(out.rowSummary, sizeof(out.rowSummary), "Update available");
        snprintf(out.headline, sizeof(out.headline), "Update available");
        if (avail[0] != '\0') {
          snprintf(out.detail, sizeof(out.detail), "Version %.19s is ready to install.", avail);
        } else {
          snprintf(out.detail, sizeof(out.detail), "A newer version is ready to install.");
        }
        out.showProgress = false;
        out.showButton = true;
        snprintf(out.buttonLabel, sizeof(out.buttonLabel), "Update now");
        out.buttonAction = DIRECT_OTA_ACT_INSTALL;
        out.buttonDisabled = false;
        out.buttonAccent = true;
        out.tone = UpdatesTone::Accent;
        return;
      }
      snprintf(out.rowSummary, sizeof(out.rowSummary), "Up to date");
      snprintf(out.headline, sizeof(out.headline), "Up to date");
      if (currentVersion && currentVersion[0] != '\0') {
        snprintf(out.detail, sizeof(out.detail), "Running %.32s", currentVersion);
      } else {
        snprintf(out.detail, sizeof(out.detail), "This machine is up to date.");
      }
      out.showProgress = false;
      out.showButton = true;
      snprintf(out.buttonLabel, sizeof(out.buttonLabel), "Check for updates");
      out.buttonAction = DIRECT_OTA_ACT_CHECK;
      out.buttonDisabled = false;
      out.buttonAccent = false;
      out.tone = UpdatesTone::Neutral;
      return;
  }
}

}  // namespace front_ui
