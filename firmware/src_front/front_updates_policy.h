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

namespace updates_layout {
constexpr int kViewportW = 646;
constexpr int kViewportH = 418;
constexpr int kMinTouchH = 44;
constexpr int kCardY = 10;
constexpr int kCardH = 196;
constexpr int kKickerY = 14;
constexpr int kHeadlineY = 40;
constexpr int kDetailY = 80;
constexpr int kBarY = 142;
constexpr int kBarH = 12;
constexpr int kProgressY = 162;
constexpr int kEstimateY = 158;
constexpr int kTextH20 = 22;
constexpr int kActionY = 220;
constexpr int kActionW = 290;
constexpr int kActionH = 54;
constexpr int kAutoRuleY = 286;
constexpr int kAutoRowY = 296;
constexpr int kAutoRowH = 44;
constexpr int kSegmentW = 76;
constexpr int kAutoNoteY = 348;
constexpr int kAutoNoteH = 22;
constexpr int kFooterY = 382;
constexpr int kFooterH = 22;

static_assert(kBarY + kBarH < kProgressY, "progress label must clear progress bar");
static_assert(kProgressY + kTextH20 <= kCardH, "progress label must fit inside updates card");
static_assert(kEstimateY + kTextH20 <= kCardH, "estimate label must fit inside updates card");
static_assert(kActionH >= kMinTouchH, "updates action button must meet 44 px minimum touch target");
static_assert(kActionW <= kViewportW, "updates action button must fit viewport width");
static_assert(kActionY >= kCardY + kCardH, "action button must clear updates card");
static_assert(kAutoRuleY >= kActionY + kActionH, "auto-update rule must clear action button");
static_assert(kAutoRowY > kAutoRuleY, "auto-update row must clear hairline rule");
static_assert(kAutoRowH >= kMinTouchH, "auto-update toggle must meet 44 px minimum touch target");
static_assert(2 * kSegmentW < kViewportW, "auto-update segments must fit viewport width");
static_assert(kAutoNoteY >= kAutoRowY + kAutoRowH, "auto-update note must clear toggle row");
static_assert(kFooterY >= kAutoNoteY + kAutoNoteH, "updates footer must clear auto-update note");
static_assert(kFooterY + kFooterH <= kViewportH,
              "updates view must fit inside 646 x 418 viewport without clipping");
}  // namespace updates_layout

namespace phones_layout {
constexpr int kViewportW = 646;
constexpr int kViewportH = 418;
constexpr int kMinTouchH = 44;
constexpr int kHeaderY = 10;
constexpr int kHeaderH = 30;
constexpr int kListY = 50;
constexpr int kRowH = 64;
constexpr int kRowGap = 8;
constexpr int kRowsPerPage = TRUST_LIST_PAGE_MAX;
constexpr int kRemoveBtnW = 124;
constexpr int kRemoveBtnH = 46;
constexpr int kPagerY = 272;
constexpr int kPagerH = 48;
constexpr int kForgetY = 340;
constexpr int kForgetW = 340;
constexpr int kForgetH = 56;

constexpr int rowY(int index) { return kListY + index * (kRowH + kRowGap); }
constexpr int listBottom() { return kListY + kRowsPerPage * kRowH + (kRowsPerPage - 1) * kRowGap; }

static_assert(kListY >= kHeaderY + kHeaderH, "phone rows must clear header");
static_assert(kRemoveBtnH >= kMinTouchH && kRemoveBtnH <= kRowH,
              "remove button must meet 44 px target and fit row");
static_assert(kPagerH >= kMinTouchH && kPagerY >= listBottom(),
              "pager must meet 44 px target and clear phone rows");
static_assert(kForgetH >= kMinTouchH && kForgetW <= kViewportW && kForgetY >= kPagerY + kPagerH,
              "forget-all button must meet 44 px target and clear pager");
static_assert(kForgetY + kForgetH <= kViewportH,
              "trusted phones view must fit inside 646 x 418 viewport without clipping");
}  // namespace phones_layout

namespace machine_layout {
constexpr int kViewportW = 646;
constexpr int kViewportH = 418;
constexpr int kMinTouchH = 44;
constexpr int kMoveRowY = 12;
constexpr int kMoveRowH = 56;
constexpr int kMoveNoteY = 72;
constexpr int kMoveNoteH = 26;
constexpr int kRuleY = 114;
constexpr int kResetRowY = 126;
constexpr int kResetRowH = 56;
constexpr int kResetNoteY = 186;
constexpr int kResetNoteH = 52;

static_assert(kMoveRowH >= kMinTouchH, "move row must meet 44 px target");
static_assert(kMoveNoteY >= kMoveRowY + kMoveRowH, "move note must clear move row");
static_assert(kRuleY >= kMoveNoteY + kMoveNoteH, "divider rule must clear move note");
static_assert(kResetRowY > kRuleY && kResetRowH >= kMinTouchH,
              "reset row must clear divider and meet 44 px target");
static_assert(kResetNoteY >= kResetRowY + kResetRowH, "reset note must clear reset row");
static_assert(kResetNoteY + kResetNoteH <= kViewportH,
              "move & reset view must fit inside 646 x 418 viewport without clipping");
}  // namespace machine_layout

// Stamped-setting tracker for SETTING_AUTO_UPDATE (0 = Off, 1 = On).
class AutoUpdateSetting {
 public:
  enum class State : uint8_t {
    Waiting, Ready, Updating, ChangedElsewhere, Unconfirmed, Unsupported, StorageError
  };

  bool enabled() const { return value_ != 0; }
  uint8_t value() const { return value_; }

  void observeControllerUptime(uint32_t previous, uint32_t current, uint32_t elapsedMs) {
    if (current < previous || (previous && current <= elapsedMs / 1000)) {
      *this = AutoUpdateSetting{};
    }
  }

  State state(uint32_t now) const {
    if (state_ == State::Updating)
      return now - changeAt_ < kAnswerMs ? State::Updating : State::Unconfirmed;
    if (state_ == State::Unsupported || state_ == State::Waiting) return state_;
    if (now - heardAt_ >= kFreshMs) return State::Waiting;
    if ((state_ == State::ChangedElsewhere || state_ == State::Unconfirmed) &&
        now - changeAt_ >= kNoticeMs) return State::Ready;
    return state_;
  }

  bool canChange(uint32_t now) const {
    const State current = state(now);
    return now - heardAt_ < kFreshMs &&
           (current == State::Ready || current == State::ChangedElsewhere ||
            current == State::Unconfirmed);
  }

  bool queryDue(uint32_t now, bool activeView) {
    const uint32_t interval = state_ == State::Unsupported ? 5000u :
                              state(now) == State::Updating ? 400u :
                              activeView ? 1500u : 5000u;
    if (queried_ && now - queriedAt_ < interval) return false;
    queried_ = true;
    queriedAt_ = now;
    return true;
  }

  bool select(uint8_t val, uint32_t now, uint8_t (&frame)[SETTING_SET_HEADER_SIZE + 1]) {
    if (val > 1 || val == value_ || !canChange(now)) return false;
    frame[0] = SETTING_AUTO_UPDATE;
    frame[1] = SETTING_GLOBAL;
    memcpy(frame + 2, &revision_, sizeof(revision_));
    frame[10] = 1;
    frame[SETTING_SET_HEADER_SIZE] = val;
    requested_ = val;
    state_ = State::Updating;
    changeAt_ = queriedAt_ = now;
    queried_ = true;
    return true;
  }

  void receive(const uint8_t *frame, size_t length, uint32_t now) {
    if (length < SETTING_STATE_HEADER_SIZE || frame[0] != SETTING_AUTO_UPDATE ||
        frame[1] != SETTING_GLOBAL) return;
    const uint8_t result = frame[2];
    if (length == SETTING_STATE_HEADER_SIZE && frame[11] == 0 && result == SETTING_INVALID) {
      state_ = State::Unsupported;
      value_ = 0;
      return;
    }
    if (length != SETTING_STATE_HEADER_SIZE + 1 || frame[11] != 1) return;
    const uint8_t val = frame[SETTING_STATE_HEADER_SIZE];
    uint64_t revision;
    memcpy(&revision, frame + 3, sizeof(revision));
    if (val > 1 || result > SETTING_STORAGE_FAILURE ||
        (!revision && result != SETTING_STORAGE_FAILURE)) return;

    if (result == SETTING_STORAGE_FAILURE) {
      state_ = State::StorageError;
    } else if (state_ == State::Updating && val != requested_) {
      if (result == SETTING_CONFLICT || revision != revision_) {
        state_ = State::ChangedElsewhere;
        changeAt_ = now;
      } else if (result == SETTING_INVALID || now - changeAt_ >= kAnswerMs) {
        state_ = State::Unconfirmed;
        changeAt_ = now;
      }
    } else if ((state_ != State::ChangedElsewhere && state_ != State::Unconfirmed) ||
               val != value_ || now - changeAt_ >= kNoticeMs) {
      state_ = State::Ready;
    }
    revision_ = revision;
    heardAt_ = now;
    value_ = val;
  }

 private:
  static constexpr uint32_t kAnswerMs = 2400;
  static constexpr uint32_t kFreshMs = 6000;
  static constexpr uint32_t kNoticeMs = 4000;
  State state_ = State::Waiting;
  uint8_t value_ = 0, requested_ = 0;
  uint64_t revision_ = 0;
  uint32_t heardAt_ = 0, queriedAt_ = 0, changeAt_ = 0;
  bool queried_ = false;
};

enum class UpdatesTone : uint8_t { Neutral, Accent, Warn };

struct UpdatesView {
  char rowSummary[32];
  char headline[40];
  char detail[96];
  char estimateNote[56];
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
    case DIRECT_OTA_ERR_NONE:         return "";
    case DIRECT_OTA_ERR_NO_WIFI:      return "Connect to Wi-Fi in Settings first.";
    case DIRECT_OTA_ERR_HTTP:         return "Could not reach homesodamachine.com";
    case DIRECT_OTA_ERR_VERIFY:       return "Download verification failed.";
    case DIRECT_OTA_ERR_BUSY:         return "Machine is busy. Try again when idle.";
    case DIRECT_OTA_ERR_FLASH:        return "Could not write update to board.";
    case DIRECT_OTA_ERR_UNTRUSTED:    return "Update request was not authorized.";
    case DIRECT_OTA_ERR_NO_MEM:       return "Not enough memory to update.";
    case DIRECT_OTA_ERR_MACHINE_BUSY: return "Finish pouring or active cycle first.";
    default:                          return "Update failed.";
  }
}

inline void formatUpdatesProgress(uint8_t pct, uint8_t stepDone, uint8_t stepTotal,
                                  bool includePercent, char *out, size_t outSize) {
  if (!out || outSize == 0) return;
  if (stepTotal > 0) {
    const unsigned cur = stepDone < stepTotal ? unsigned(stepDone) + 1u : unsigned(stepTotal);
    if (includePercent) {
      snprintf(out, outSize, "%u%%  \xE2\x80\xA2  Step %u of %u",
               unsigned(pct), cur, unsigned(stepTotal));
    } else {
      snprintf(out, outSize, "Step %u of %u", cur, unsigned(stepTotal));
    }
  } else if (includePercent) {
    snprintf(out, outSize, "%u%%", unsigned(pct));
  } else {
    out[0] = '\0';
  }
}

inline void formatUpdatesEstimate(uint16_t estSeconds, char *out, size_t outSize) {
  if (!out || outSize == 0) return;
  if (estSeconds > 0) {
    unsigned mins = (unsigned(estSeconds) + 30u) / 60u;
    if (mins == 0) mins = 1;
    snprintf(out, outSize, "About ~%u min  \xE2\x80\xA2  pouring pauses briefly", mins);
  } else {
    snprintf(out, outSize, "Pouring pauses briefly during install");
  }
}

inline void formatUpdatesView(const DirectOtaStatePayload &st, bool known,
                              const char *currentVersion, UpdatesView &out,
                              const DirectOtaInfoPayload *info = nullptr) {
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
        if (info && info->summary[0] != '\0') {
          snprintf(out.detail, sizeof(out.detail), "%.71s", info->summary);
        } else if (avail[0] != '\0') {
          snprintf(out.detail, sizeof(out.detail), "Version %.19s is ready to install.", avail);
        } else {
          snprintf(out.detail, sizeof(out.detail), "A newer version is ready to install.");
        }
        formatUpdatesEstimate(info ? info->estSeconds : 0,
                              out.estimateNote, sizeof(out.estimateNote));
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
