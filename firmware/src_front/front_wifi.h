#pragma once
#include <lvgl.h>
#include <stddef.h>
#include <stdint.h>
#include "front_wifi_policy.h"

// Settings Wi-Fi picker and full-screen touchscreen keyboard preview for the enclosure display.
namespace front_ui {

class WifiUi {
 public:
  struct Hooks {
    void (*onPressSound)() = nullptr;
    void (*onStatusChanged)() = nullptr;
  };

  void buildList(lv_obj_t *parent, lv_coord_t contentW, const Hooks &hooks);
  void buildKeyboard(lv_obj_t *screen);

  void openPreviewKeyboard();
  void closeKeyboard();
  void service(uint32_t nowMs);

  bool keyboardOpen() const { return step_ != WifiStep::Idle; }
  bool connected() const { return connected_; }
  const char *summaryText() const { return connected_ ? connectedSsid_ : "Not connected"; }

 private:
  static constexpr uint8_t kNetworkCount = 4;
  static constexpr uint32_t kConnectPreviewMs = 900;

  void openNetworkPassword(const char *ssid);
  void openOtherNetwork();
  void enterStep(WifiStep step);
  void applyKeyboardMap();
  void refreshList();
  void refreshInputHeader();
  void refreshSubmitState();
  void updateFieldGeometry();
  void startConnect();
  void handleKeyAction(uint16_t id, bool repeating);
  void positionPopForKey(uint16_t id, const char *txt);
  void renderPop(uint32_t nowMs);

  static void networkRowCb(lv_event_t *e);
  static void otherNetworkCb(lv_event_t *e);
  static void disconnectCb(lv_event_t *e);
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
  static void lockDrawCb(lv_event_t *e);
  static void btnSoundCb(lv_event_t *e);

  Hooks hooks_{};
  KeyboardState kbState_{};
  KeyPopState pop_{};
  KeyPopVisual popShown_ = KeyPopVisual::Hidden;
  lv_coord_t popX_ = 0;
  lv_coord_t popBaseY_ = 0;
  char popText_[4] = {};
  WifiStep step_ = WifiStep::Idle;
  bool customNetwork_ = false;
  bool passwordHidden_ = false;
  bool connected_ = false;
  bool kbRepeated_ = false;
  bool kbPressSounded_ = false;
  uint32_t connectUntilMs_ = 0;

  char draftSsid_[kWifiSsidMaxLen + 1] = {};
  char connectedSsid_[kWifiSsidMaxLen + 1] = {};
  uint8_t connectedPwdLen_ = 0;

  // Wi-Fi list widgets (inside Settings).
  lv_obj_t *chooseHeader_ = nullptr;
  lv_obj_t *connectedCard_ = nullptr;
  lv_obj_t *connectedTitle_ = nullptr;
  lv_obj_t *connectedDetail_ = nullptr;
  lv_obj_t *networkLabel_[kNetworkCount] = {};
  lv_obj_t *networkCheck_[kNetworkCount] = {};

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
