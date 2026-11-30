#pragma once
#include <lvgl.h>
#include <stddef.h>
#include <stdint.h>
#include "front_wifi_policy.h"

// Settings Wi-Fi picker, live radio state cards, and full-screen touchscreen keyboard
// for the enclosure display. Radio operations cross J9 -> main board -> J3 -> faucet.
namespace front_ui {

class WifiUi {
 public:
  struct Hooks {
    void (*onPressSound)() = nullptr;
    void (*onStatusChanged)() = nullptr;
    void (*onScanRequest)() = nullptr;
    void (*onConnectRequest)(uint32_t token, const char *ssid, const char *pass) = nullptr;
    void (*onCancelAttempt)() = nullptr;
    void (*onForgetRequest)(const char *ssid) = nullptr;
    void (*onRetrySaved)() = nullptr;
  };

  struct TextEntryConfig {
    const char *backLabel = "Back";
    const char *title = "";
    const char *prompt = "";
    const char *placeholder = "";
    const char *actionLabel = "Save";
    const char *initialText = "";
    size_t maxLen = FLAVOR_NAME_MAX;
    bool allowEmpty = true;
    void (*onSubmit)(const char *text, void *ctx) = nullptr;
    void (*onCancel)(void *ctx) = nullptr;
    void *ctx = nullptr;
  };

  void buildList(lv_obj_t *parent, lv_coord_t contentW, const Hooks &hooks);
  void buildKeyboard(lv_obj_t *screen);

  void openPreviewKeyboard();
  void openTextEntry(const TextEntryConfig &cfg);
  void closeKeyboard();
  void service(uint32_t nowMs);

  void applyStatus(const WifiStatusPayload &st, uint32_t nowMs);
  void applyScanItem(const WifiScanItemPayload &item);
  void applyCloudStatus(const CloudStatusPayload &st);
  void noteScanRequested(uint32_t nowMs);

  bool keyboardOpen() const { return step_ != WifiStep::Idle; }
  bool wifiKeyboardOpen() const {
    return step_ == WifiStep::NetworkName || step_ == WifiStep::Password ||
           step_ == WifiStep::Connecting;
  }
  bool connected() const { return statusKnown_ && status_.state == WIFI_STATE_CONNECTED; }
  bool cloudOnline() const { return cloudOnline_; }
  bool connecting() const {
    return step_ == WifiStep::Connecting ||
           (statusKnown_ && status_.state == WIFI_STATE_CONNECTING);
  }
  bool scanning() const { return statusKnown_ && (status_.flags & WIFI_ST_F_SCANNING) != 0; }
  bool radioUp() const { return statusKnown_ && (status_.flags & WIFI_ST_F_RADIO_UP) != 0; }
  bool hasScanResults() const { return scanCount_ > 0; }
  uint8_t scanGen() const { return scanGen_; }
  uint8_t scanCount() const { return scanCount_; }
  uint32_t lastScanAtMs() const { return lastScanAtMs_; }
  const char *summaryText() const { return summaryBuf_; }

 private:
  static constexpr uint8_t kRowsPerPage = 4;
  static constexpr uint32_t kConnectTimeoutMs = 20000;

  void openNetworkPassword(const char *ssid);
  void openOtherNetwork();
  void enterStep(WifiStep step);
  void applyKeyboardMap();
  void refreshList();
  void refreshInputHeader();
  void refreshSubmitState();
  void updateFieldGeometry();
  void startConnect(const char *ssid, const char *pass, bool fromKeyboard);
  void handleKeyAction(uint16_t id, bool repeating);
  void positionPopForKey(uint16_t id, const char *txt);
  void renderPop(uint32_t nowMs);
  void updateSummary();

  static void networkRowCb(lv_event_t *e);
  static void otherNetworkCb(lv_event_t *e);
  static void rescanCb(lv_event_t *e);
  static void forgetCb(lv_event_t *e);
  static void cancelCb(lv_event_t *e);
  static void retryCb(lv_event_t *e);
  static void pagePrevCb(lv_event_t *e);
  static void pageNextCb(lv_event_t *e);
  static void keyBackCb(lv_event_t *e);
  static void clearFieldCb(lv_event_t *e);
  static void togglePasswordCb(lv_event_t *e);
  static void fieldChangedCb(lv_event_t *e);
  static void kbPressedCb(lv_event_t *e);
  static void kbPressingCb(lv_event_t *e);
  static void kbReleasedCb(lv_event_t *e);
  static void kbValueChangedCb(lv_event_t *e);
  static void kbDrawPartBeginCb(lv_event_t *e);
  static void kbDrawPartEndCb(lv_event_t *e);
  static void rowIconsDrawCb(lv_event_t *e);
  static void btnSoundCb(lv_event_t *e);

  Hooks hooks_{};
  lv_coord_t contentW_ = 646;
  KeyboardState kbState_{};
  KeyPopState pop_{};
  KeyPopVisual popShown_ = KeyPopVisual::Hidden;
  lv_coord_t popX_ = 0;
  lv_coord_t popBaseY_ = 0;
  char popText_[4] = {};
  WifiStep step_ = WifiStep::Idle;
  bool customNetwork_ = false;
  bool passwordHidden_ = false;
  bool kbRepeated_ = false;
  bool kbPressSounded_ = false;
  bool statusKnown_ = false;
  bool cloudOnline_ = false;
  uint32_t nextToken_ = 1;
  uint32_t pendingToken_ = 0;
  uint32_t connectDeadlineMs_ = 0;
  uint32_t lastScanAtMs_ = 0;

  WifiStatusPayload status_{};
  wifi_policy::ScanNetwork scanItems_[WIFI_SCAN_MAX]{};
  uint8_t scanGen_ = 0;
  uint8_t scanCount_ = 0;
  uint8_t listPage_ = 0;

  char draftSsid_[kWifiSsidMaxLen + 1] = {};
  char keyError_[48] = {};
  char listNote_[64] = {};
  char summaryBuf_[40] = "Not connected";

  // Reusable single-field text entry state (WifiStep::CustomText).
  char customBackLabel_[24] = {};
  char customTitle_[36] = {};
  char customPrompt_[36] = {};
  char customPlaceholder_[48] = {};
  char customActionLabel_[16] = {};
  char customInitial_[kWifiPasswordMaxLen + 1] = {};
  size_t customMaxLen_ = FLAVOR_NAME_MAX;
  bool customAllowEmpty_ = true;
  void (*customOnSubmit_)(const char *text, void *ctx) = nullptr;
  void (*customOnCancel_)(void *ctx) = nullptr;
  void *customCtx_ = nullptr;

  // Wi-Fi list widgets (inside Settings).
  lv_obj_t *chooseHeader_ = nullptr;
  lv_obj_t *chooseSubtitle_ = nullptr;
  lv_obj_t *rescanBtn_ = nullptr;
  lv_obj_t *rescanLabel_ = nullptr;

  lv_obj_t *connectedCard_ = nullptr;
  lv_obj_t *connectedTitle_ = nullptr;
  lv_obj_t *connectedDetail_ = nullptr;
  lv_obj_t *forgetBtn_ = nullptr;

  lv_obj_t *activityCard_ = nullptr;
  lv_obj_t *activityBar_ = nullptr;
  lv_obj_t *activityTitle_ = nullptr;
  lv_obj_t *activityDetail_ = nullptr;
  lv_obj_t *cancelBtn_ = nullptr;
  lv_obj_t *retryBtn_ = nullptr;
  lv_obj_t *activityForgetBtn_ = nullptr;

  lv_obj_t *emptyNote_ = nullptr;
  lv_obj_t *networkRow_[kRowsPerPage] = {};
  lv_obj_t *networkLabel_[kRowsPerPage] = {};
  lv_obj_t *networkCheck_[kRowsPerPage] = {};
  lv_obj_t *networkChev_[kRowsPerPage] = {};
  lv_obj_t *otherBtn_ = nullptr;
  lv_obj_t *pagerPrev_ = nullptr;
  lv_obj_t *pagerLabel_ = nullptr;
  lv_obj_t *pagerNext_ = nullptr;
  lv_obj_t *footerNote_ = nullptr;

  // Full-screen typing overlay widgets.
  lv_obj_t *keyScreen_ = nullptr;
  lv_obj_t *keyBackLabel_ = nullptr;
  lv_obj_t *keyTitle_ = nullptr;
  lv_obj_t *keyStepNote_ = nullptr;
  lv_obj_t *promptLabel_ = nullptr;
  lv_obj_t *statusLabel_ = nullptr;
  lv_obj_t *field_ = nullptr;
  lv_obj_t *clearBtn_ = nullptr;
  lv_obj_t *eyeBtn_ = nullptr;
  lv_obj_t *eyeLabel_ = nullptr;
  lv_obj_t *keyboard_ = nullptr;
  lv_obj_t *keyPop_ = nullptr;
  lv_obj_t *keyPopLabel_ = nullptr;
};

}  // namespace front_ui
