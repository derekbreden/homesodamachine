#include "front_wifi.h"
#include <stdio.h>
#include <string.h>

namespace front_ui {
namespace {

constexpr uint32_t kColBlue = 0x1749d1;
constexpr uint32_t kColCard = 0x10319c;
constexpr uint32_t kColCardOn = 0x315fdb;
constexpr uint32_t kColAccent = 0xff9152;
constexpr uint32_t kColText = 0xffffff;
constexpr uint32_t kColDim = 0xdce6ff;
constexpr uint32_t kColInk = 0x153383;
constexpr uint32_t kColOff = 0x6287e0;

constexpr lv_coord_t kScreenW = 800;
constexpr lv_coord_t kScreenH = 480;
constexpr lv_coord_t kHeaderH = 58;
constexpr lv_coord_t kFieldX = 20;
constexpr lv_coord_t kFieldY = 92;
constexpr lv_coord_t kFieldH = 62;
constexpr lv_coord_t kToolBtnW = 62;
constexpr lv_coord_t kToolGap = 8;
constexpr lv_coord_t kKbY = 186;
constexpr lv_coord_t kKbH = kScreenH - kKbY;
constexpr lv_coord_t kHomeRowInset = 37;
constexpr lv_coord_t kPopW = 78;
constexpr lv_coord_t kPopH = 56;

constexpr const char *kDemoNetworks[] = {
    "Home-5G",
    "Kitchen_WiFi",
    "Guest",
    "Office-2.4G",
};

constexpr uint16_t kLetterShiftId = 19;
constexpr uint16_t kLetterBackId = 27;
constexpr uint16_t kLetterModeId = 28;
constexpr uint16_t kLetterSpaceId = 29;
constexpr uint16_t kLetterLeftId = 30;
constexpr uint16_t kLetterRightId = 31;
constexpr uint16_t kLetterActionId = 32;

constexpr uint16_t kSymAltId = 20;
constexpr uint16_t kSymBackId = 28;
constexpr uint16_t kSymModeId = 29;
constexpr uint16_t kSymSpaceId = 30;
constexpr uint16_t kSymLeftId = 31;
constexpr uint16_t kSymRightId = 32;
constexpr uint16_t kSymActionId = 33;

constexpr lv_btnmatrix_ctrl_t kCharKey =
    2 | LV_BTNMATRIX_CTRL_CLICK_TRIG | LV_BTNMATRIX_CTRL_NO_REPEAT;
constexpr lv_btnmatrix_ctrl_t kEdgeCharKey =
    3 | LV_BTNMATRIX_CTRL_CLICK_TRIG | LV_BTNMATRIX_CTRL_NO_REPEAT;
constexpr lv_btnmatrix_ctrl_t kModKey =
    3 | LV_BTNMATRIX_CTRL_CLICK_TRIG | LV_BTNMATRIX_CTRL_NO_REPEAT;
constexpr lv_btnmatrix_ctrl_t kBackKey =
    3 | LV_BTNMATRIX_CTRL_CLICK_TRIG;
constexpr lv_btnmatrix_ctrl_t kSpaceKey =
    9 | LV_BTNMATRIX_CTRL_CLICK_TRIG | LV_BTNMATRIX_CTRL_NO_REPEAT;
constexpr lv_btnmatrix_ctrl_t kNavKey =
    2 | LV_BTNMATRIX_CTRL_CLICK_TRIG;
constexpr lv_btnmatrix_ctrl_t kActionKey =
    4 | LV_BTNMATRIX_CTRL_CLICK_TRIG | LV_BTNMATRIX_CTRL_NO_REPEAT;

// Index 35 in letter maps and 36 in symbol maps holds the Next/Join label.
constexpr uint8_t kLetterActionSlot = 35;
constexpr uint8_t kSymActionSlot = 36;

const char *kMapLower[] = {
    "q", "w", "e", "r", "t", "y", "u", "i", "o", "p", "\n",
    "a", "s", "d", "f", "g", "h", "j", "k", "l", "\n",
    " ", "z", "x", "c", "v", "b", "n", "m", LV_SYMBOL_BACKSPACE, "\n",
    "123", "space", LV_SYMBOL_LEFT, LV_SYMBOL_RIGHT, "Join", "",
};

const char *kMapUpper[] = {
    "Q", "W", "E", "R", "T", "Y", "U", "I", "O", "P", "\n",
    "A", "S", "D", "F", "G", "H", "J", "K", "L", "\n",
    " ", "Z", "X", "C", "V", "B", "N", "M", LV_SYMBOL_BACKSPACE, "\n",
    "123", "space", LV_SYMBOL_LEFT, LV_SYMBOL_RIGHT, "Join", "",
};

const char *kMapNumbers[] = {
    "1", "2", "3", "4", "5", "6", "7", "8", "9", "0", "\n",
    "-", "/", ":", ";", "(", ")", "$", "&", "@", "\"", "\n",
    "#+=", ".", ",", "?", "!", "'", "_", "#", LV_SYMBOL_BACKSPACE, "\n",
    "ABC", "space", LV_SYMBOL_LEFT, LV_SYMBOL_RIGHT, "Join", "",
};

const char *kMapSymbols[] = {
    "[", "]", "{", "}", "#", "%", "^", "*", "+", "=", "\n",
    "_", "\\", "|", "~", "<", ">", "`", "$", "&", "@", "\n",
    "123", ".", ",", "?", "!", "'", "-", "/", LV_SYMBOL_BACKSPACE, "\n",
    "ABC", "space", LV_SYMBOL_LEFT, LV_SYMBOL_RIGHT, "Join", "",
};

const lv_btnmatrix_ctrl_t kCtrlLetters[] = {
    kCharKey, kCharKey, kCharKey, kCharKey, kCharKey,
    kCharKey, kCharKey, kCharKey, kCharKey, kCharKey,
    kEdgeCharKey, kCharKey, kCharKey, kCharKey, kCharKey,
    kCharKey, kCharKey, kCharKey, kEdgeCharKey,
    kModKey, kCharKey, kCharKey, kCharKey, kCharKey, kCharKey, kCharKey, kCharKey, kBackKey,
    kModKey, kSpaceKey, kNavKey, kNavKey, kActionKey,
};

const lv_btnmatrix_ctrl_t kCtrlSymbols[] = {
    kCharKey, kCharKey, kCharKey, kCharKey, kCharKey,
    kCharKey, kCharKey, kCharKey, kCharKey, kCharKey,
    kCharKey, kCharKey, kCharKey, kCharKey, kCharKey,
    kCharKey, kCharKey, kCharKey, kCharKey, kCharKey,
    kModKey, kCharKey, kCharKey, kCharKey, kCharKey, kCharKey, kCharKey, kCharKey, kBackKey,
    kModKey, kSpaceKey, kNavKey, kNavKey, kActionKey,
};

lv_obj_t *mkFlat(lv_obj_t *parent, lv_coord_t x, lv_coord_t y,
                 lv_coord_t w, lv_coord_t h, uint32_t hex) {
  lv_obj_t *o = lv_obj_create(parent);
  lv_obj_set_pos(o, x, y);
  lv_obj_set_size(o, w, h);
  lv_obj_set_style_bg_color(o, lv_color_hex(hex), 0);
  lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
  lv_obj_set_style_border_width(o, 0, 0);
  lv_obj_set_style_radius(o, 0, 0);
  lv_obj_set_style_pad_all(o, 0, 0);
  lv_obj_clear_flag(o, LV_OBJ_FLAG_SCROLLABLE);
  return o;
}

lv_obj_t *mkText(lv_obj_t *parent, const char *s, const lv_font_t *font, uint32_t hex) {
  lv_obj_t *l = lv_label_create(parent);
  lv_label_set_text(l, s);
  lv_obj_set_style_text_font(l, font, 0);
  lv_obj_set_style_text_color(l, lv_color_hex(hex), 0);
  return l;
}

lv_obj_t *mkStroke(lv_obj_t *parent, const lv_point_t *pts, uint16_t count, uint32_t hex) {
  lv_obj_t *l = lv_line_create(parent);
  lv_line_set_points(l, pts, count);
  lv_obj_set_style_line_width(l, 2, 0);
  lv_obj_set_style_line_color(l, lv_color_hex(hex), 0);
  lv_obj_set_style_line_rounded(l, true, 0);
  lv_obj_clear_flag(l, LV_OBJ_FLAG_CLICKABLE);
  return l;
}

lv_obj_t *mkFlatBtn(lv_obj_t *parent, lv_coord_t w, lv_coord_t h, uint32_t bg,
                    lv_event_cb_t soundCb, void *soundCtx) {
  lv_obj_t *b = lv_btn_create(parent);
  if (soundCb) lv_obj_add_event_cb(b, soundCb, LV_EVENT_PRESSED, soundCtx);
  lv_obj_set_size(b, w, h);
  lv_obj_set_style_radius(b, 0, 0);
  lv_obj_set_style_pad_all(b, 0, 0);
  lv_obj_set_style_border_width(b, 0, 0);
  lv_obj_set_style_shadow_width(b, 0, 0);
  lv_obj_set_style_bg_color(b, lv_color_hex(bg), 0);
  lv_obj_set_style_bg_color(
      b, lv_color_hex(bg == kColAccent ? kColDim : bg == kColDim ? kColText : kColCardOn),
      LV_STATE_PRESSED);
  lv_obj_set_style_color_filter_opa(b, LV_OPA_TRANSP, LV_STATE_PRESSED);
  lv_obj_add_flag(b, LV_OBJ_FLAG_PRESS_LOCK);
  return b;
}

void showIf(lv_obj_t *o, bool visible) {
  if (!o) return;
  const bool hidden = lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN);
  if (visible == !hidden) return;
  if (visible) lv_obj_clear_flag(o, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
}

void updateLabel(lv_obj_t *label, const char *text) {
  if (label && strcmp(lv_label_get_text(label), text) != 0) lv_label_set_text(label, text);
}

bool isLetterLayer(KeyboardLayer layer) {
  return layer == KeyboardLayer::Letters;
}

bool isModifierKey(KeyboardLayer layer, uint16_t id) {
  if (isLetterLayer(layer)) {
    return id == kLetterShiftId || id == kLetterBackId || id == kLetterModeId ||
           id == kLetterLeftId || id == kLetterRightId;
  }
  return id == kSymAltId || id == kSymBackId || id == kSymModeId ||
         id == kSymLeftId || id == kSymRightId;
}

bool isActionKey(KeyboardLayer layer, uint16_t id) {
  return id == (isLetterLayer(layer) ? kLetterActionId : kSymActionId);
}

bool isSpaceKey(KeyboardLayer layer, uint16_t id) {
  return id == (isLetterLayer(layer) ? kLetterSpaceId : kSymSpaceId);
}

bool isCharacterKey(KeyboardLayer layer, uint16_t id) {
  return !isModifierKey(layer, id) && !isActionKey(layer, id) && !isSpaceKey(layer, id);
}

void drawShiftGlyph(lv_draw_ctx_t *ctx, const lv_area_t *area, ShiftState state, bool pressed) {
  const lv_coord_t cx = (area->x1 + area->x2 + 1) / 2;
  const lv_coord_t cy = (area->y1 + area->y2 + 1) / 2 + (state == ShiftState::Lock ? -3 : 0);
  const bool solid = state != ShiftState::Off || pressed;
  const lv_color_t color = lv_color_hex(solid ? kColInk : kColDim);

  if (state != ShiftState::Off) {
    lv_draw_rect_dsc_t fill;
    lv_draw_rect_dsc_init(&fill);
    fill.bg_color = color;
    const lv_point_t head[3] = {
        {lv_coord_t(cx), lv_coord_t(cy - 11)},
        {lv_coord_t(cx + 12), lv_coord_t(cy + 1)},
        {lv_coord_t(cx - 12), lv_coord_t(cy + 1)},
    };
    lv_draw_triangle(ctx, &fill, head);
    lv_area_t stem = {lv_coord_t(cx - 5), lv_coord_t(cy),
                      lv_coord_t(cx + 5), lv_coord_t(cy + 10)};
    lv_draw_rect(ctx, &fill, &stem);
  } else {
    lv_draw_line_dsc_t stroke;
    lv_draw_line_dsc_init(&stroke);
    stroke.color = color;
    stroke.width = 2;
    stroke.round_start = stroke.round_end = true;
    const lv_point_t outline[8] = {
        {lv_coord_t(cx), lv_coord_t(cy - 10)},
        {lv_coord_t(cx + 11), lv_coord_t(cy + 1)},
        {lv_coord_t(cx + 5), lv_coord_t(cy + 1)},
        {lv_coord_t(cx + 5), lv_coord_t(cy + 9)},
        {lv_coord_t(cx - 5), lv_coord_t(cy + 9)},
        {lv_coord_t(cx - 5), lv_coord_t(cy + 1)},
        {lv_coord_t(cx - 11), lv_coord_t(cy + 1)},
        {lv_coord_t(cx), lv_coord_t(cy - 10)},
    };
    for (int i = 0; i < 7; ++i) lv_draw_line(ctx, &stroke, &outline[i], &outline[i + 1]);
  }

  if (state == ShiftState::Lock) {
    lv_draw_rect_dsc_t bar;
    lv_draw_rect_dsc_init(&bar);
    bar.bg_color = color;
    lv_area_t under = {lv_coord_t(cx - 10), lv_coord_t(cy + 13),
                       lv_coord_t(cx + 10), lv_coord_t(cy + 15)};
    lv_draw_rect(ctx, &bar, &under);
  }
}

}  // namespace

void WifiUi::btnSoundCb(lv_event_t *e) {
  auto *self = static_cast<WifiUi *>(lv_event_get_user_data(e));
  if (self && self->hooks_.onPressSound) self->hooks_.onPressSound();
}

void WifiUi::lockDrawCb(lv_event_t *e) {
  lv_obj_t *row = lv_event_get_target(e);
  lv_draw_ctx_t *ctx = lv_event_get_draw_ctx(e);
  lv_area_t area;
  lv_obj_get_coords(row, &area);
  const lv_coord_t cx = area.x2 - 80;
  const lv_coord_t cy = (area.y1 + area.y2 + 1) / 2;

  lv_draw_rect_dsc_t body;
  lv_draw_rect_dsc_init(&body);
  body.bg_color = lv_color_hex(kColDim);
  body.radius = 2;
  lv_area_t box = {lv_coord_t(cx - 6), lv_coord_t(cy - 1),
                   lv_coord_t(cx + 6), lv_coord_t(cy + 8)};
  lv_draw_rect(ctx, &body, &box);

  lv_draw_line_dsc_t shackle;
  lv_draw_line_dsc_init(&shackle);
  shackle.color = lv_color_hex(kColDim);
  shackle.width = 2;
  shackle.round_start = shackle.round_end = true;
  const lv_point_t arc[4] = {
      {lv_coord_t(cx - 4), lv_coord_t(cy - 1)},
      {lv_coord_t(cx - 4), lv_coord_t(cy - 7)},
      {lv_coord_t(cx + 4), lv_coord_t(cy - 7)},
      {lv_coord_t(cx + 4), lv_coord_t(cy - 1)},
  };
  for (int i = 0; i < 3; ++i) lv_draw_line(ctx, &shackle, &arc[i], &arc[i + 1]);
}

void WifiUi::buildList(lv_obj_t *parent, lv_coord_t contentW, const Hooks &hooks) {
  hooks_ = hooks;

  chooseHeader_ = mkFlat(parent, 0, 10, contentW, 76, kColBlue);
  lv_obj_clear_flag(chooseHeader_, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_pos(mkText(chooseHeader_, "Choose a network", &lv_font_montserrat_28, kColText), 0, 6);
  lv_obj_set_pos(mkText(chooseHeader_, "Typing preview " LV_SYMBOL_BULLET " Wi-Fi radio stays off",
                        &lv_font_montserrat_20, kColDim), 0, 44);

  connectedCard_ = mkFlat(parent, 0, 10, contentW, 76, kColDim);
  lv_obj_clear_flag(connectedCard_, LV_OBJ_FLAG_CLICKABLE);
  connectedTitle_ = mkText(connectedCard_, "", &lv_font_montserrat_28, kColInk);
  lv_obj_set_pos(connectedTitle_, 20, 10);
  lv_obj_set_width(connectedTitle_, contentW - 190);
  lv_label_set_long_mode(connectedTitle_, LV_LABEL_LONG_DOT);
  connectedDetail_ = mkText(connectedCard_, "", &lv_font_montserrat_20, kColInk);
  lv_obj_set_pos(connectedDetail_, 20, 44);
  lv_obj_set_width(connectedDetail_, contentW - 190);
  lv_label_set_long_mode(connectedDetail_, LV_LABEL_LONG_DOT);

  lv_obj_t *disconnect = mkFlatBtn(connectedCard_, 146, 48, kColCard, btnSoundCb, this);
  lv_obj_align(disconnect, LV_ALIGN_RIGHT_MID, -14, 0);
  lv_obj_add_event_cb(disconnect, disconnectCb, LV_EVENT_PRESSED, this);
  lv_obj_center(mkText(disconnect, "Disconnect", &lv_font_montserrat_20, kColText));
  showIf(connectedCard_, false);

  static const lv_point_t kChevron[] = {{0, 0}, {7, 7}, {0, 14}};
  static const lv_point_t kCheck[] = {{0, 6}, {5, 11}, {15, 0}};

  const lv_coord_t rowH = 56;
  lv_coord_t y = 98;
  for (uint8_t i = 0; i < kNetworkCount; ++i) {
    lv_obj_t *row = mkFlatBtn(parent, contentW, rowH, kColBlue, btnSoundCb, this);
    lv_obj_set_pos(row, 0, y);
    lv_obj_set_user_data(row, reinterpret_cast<void *>(uintptr_t(i)));
    lv_obj_add_event_cb(row, networkRowCb, LV_EVENT_PRESSED, this);
    lv_obj_add_event_cb(row, lockDrawCb, LV_EVENT_DRAW_MAIN_END, nullptr);

    if (i > 0) {
      lv_obj_t *rule = mkFlat(row, 0, 0, contentW, 1, kColOff);
      lv_obj_clear_flag(rule, LV_OBJ_FLAG_CLICKABLE);
    }

    networkCheck_[i] = mkStroke(row, kCheck, 3, kColAccent);
    lv_obj_align(networkCheck_[i], LV_ALIGN_LEFT_MID, 2, 0);
    showIf(networkCheck_[i], false);

    networkLabel_[i] = mkText(row, kDemoNetworks[i], &lv_font_montserrat_28, kColDim);
    lv_obj_align(networkLabel_[i], LV_ALIGN_LEFT_MID, 0, 0);

    lv_obj_t *wifi = mkText(row, LV_SYMBOL_WIFI, &lv_font_montserrat_20, kColDim);
    lv_obj_align(wifi, LV_ALIGN_RIGHT_MID, -36, 0);

    lv_obj_t *chev = mkStroke(row, kChevron, 3, kColDim);
    lv_obj_align(chev, LV_ALIGN_RIGHT_MID, -12, 0);
    y += rowH;
  }

  y += 16;
  lv_obj_t *other = mkFlatBtn(parent, contentW, 58, kColBlue, btnSoundCb, this);
  lv_obj_set_pos(other, 0, y);
  lv_obj_add_event_cb(other, otherNetworkCb, LV_EVENT_PRESSED, this);
  lv_obj_align(mkText(other, "Other network...", &lv_font_montserrat_28, kColText),
               LV_ALIGN_LEFT_MID, 0, 0);
  lv_obj_align(mkStroke(other, kChevron, 3, kColDim), LV_ALIGN_RIGHT_MID, -12, 0);

  refreshList();
}

void WifiUi::buildKeyboard(lv_obj_t *screen) {
  keyScreen_ = mkFlat(screen, 0, 0, kScreenW, kScreenH, kColBlue);
  lv_obj_add_flag(keyScreen_, LV_OBJ_FLAG_HIDDEN);

  lv_obj_t *back = mkFlatBtn(keyScreen_, 190, kHeaderH - 1, kColBlue, btnSoundCb, this);
  lv_obj_set_pos(back, 0, 0);
  lv_obj_add_event_cb(back, keyBackCb, LV_EVENT_PRESSED, this);
  static const lv_point_t kBackChevron[] = {{28, 22}, {21, 29}, {28, 36}};
  mkStroke(back, kBackChevron, 3, kColDim);
  keyBackLabel_ = mkText(back, "Wi-Fi", &lv_font_montserrat_28, kColDim);
  lv_obj_align(keyBackLabel_, LV_ALIGN_LEFT_MID, 46, 0);

  keyTitle_ = mkText(keyScreen_, "", &lv_font_montserrat_28, kColText);
  lv_obj_align(keyTitle_, LV_ALIGN_TOP_MID, 0, 14);
  lv_obj_set_width(keyTitle_, 400);
  lv_label_set_long_mode(keyTitle_, LV_LABEL_LONG_DOT);
  lv_obj_set_style_text_align(keyTitle_, LV_TEXT_ALIGN_CENTER, 0);

  keyStepNote_ = mkText(keyScreen_, "", &lv_font_montserrat_20, kColDim);
  lv_obj_align(keyStepNote_, LV_ALIGN_TOP_RIGHT, -20, 18);

  lv_obj_t *rule = mkFlat(keyScreen_, 16, kHeaderH - 1, kScreenW - 32, 1, kColOff);
  lv_obj_clear_flag(rule, LV_OBJ_FLAG_CLICKABLE);

  promptLabel_ = mkText(keyScreen_, "Password", &lv_font_montserrat_20, kColDim);
  lv_obj_set_pos(promptLabel_, kFieldX, 64);

  statusLabel_ = mkText(keyScreen_, "", &lv_font_montserrat_20, kColDim);
  lv_obj_align(statusLabel_, LV_ALIGN_TOP_RIGHT, -kFieldX, 64);

  field_ = lv_textarea_create(keyScreen_);
  lv_obj_set_pos(field_, kFieldX, kFieldY);
  lv_obj_set_size(field_, 620, kFieldH);
  lv_textarea_set_one_line(field_, true);
  lv_textarea_set_cursor_click_pos(field_, true);
  lv_textarea_set_password_show_time(field_, 1200);
  lv_obj_set_style_bg_color(field_, lv_color_hex(kColCard), 0);
  lv_obj_set_style_bg_opa(field_, LV_OPA_COVER, 0);
  lv_obj_set_style_border_width(field_, 2, 0);
  lv_obj_set_style_border_color(field_, lv_color_hex(kColDim), 0);
  lv_obj_set_style_radius(field_, 4, 0);
  lv_obj_set_style_shadow_width(field_, 0, 0);
  lv_obj_set_style_outline_width(field_, 0, 0);
  lv_obj_set_style_pad_left(field_, 16, 0);
  lv_obj_set_style_pad_right(field_, 16, 0);
  lv_obj_set_style_pad_top(field_, 15, 0);
  lv_obj_set_style_pad_bottom(field_, 13, 0);
  lv_obj_set_style_text_font(field_, &lv_font_montserrat_28, 0);
  lv_obj_set_style_text_color(field_, lv_color_hex(kColText), 0);
  lv_obj_set_style_text_color(field_, lv_color_hex(kColOff), LV_PART_TEXTAREA_PLACEHOLDER);
  const lv_style_selector_t cursorSel = lv_style_selector_t(LV_PART_CURSOR) | LV_STATE_FOCUSED;
  lv_obj_set_style_border_side(field_, LV_BORDER_SIDE_LEFT, cursorSel);
  lv_obj_set_style_border_width(field_, 3, cursorSel);
  lv_obj_set_style_border_color(field_, lv_color_hex(kColAccent), cursorSel);
  lv_obj_set_style_bg_opa(field_, LV_OPA_TRANSP, cursorSel);
  lv_obj_add_event_cb(field_, fieldChangedCb, LV_EVENT_VALUE_CHANGED, this);

  clearBtn_ = mkFlatBtn(keyScreen_, kToolBtnW, kFieldH, kColCard, btnSoundCb, this);
  lv_obj_set_style_radius(clearBtn_, 4, 0);
  lv_obj_set_style_border_width(clearBtn_, 1, 0);
  lv_obj_set_style_border_color(clearBtn_, lv_color_hex(kColOff), 0);
  lv_obj_add_event_cb(clearBtn_, clearFieldCb, LV_EVENT_PRESSED, this);
  lv_obj_center(mkText(clearBtn_, LV_SYMBOL_CLOSE, &lv_font_montserrat_24, kColDim));

  eyeBtn_ = mkFlatBtn(keyScreen_, kToolBtnW, kFieldH, kColCard, btnSoundCb, this);
  lv_obj_set_pos(eyeBtn_, kScreenW - kFieldX - kToolBtnW, kFieldY);
  lv_obj_set_style_radius(eyeBtn_, 4, 0);
  lv_obj_set_style_border_width(eyeBtn_, 1, 0);
  lv_obj_set_style_border_color(eyeBtn_, lv_color_hex(kColDim), 0);
  lv_obj_add_event_cb(eyeBtn_, togglePasswordCb, LV_EVENT_PRESSED, this);
  eyeLabel_ = mkText(eyeBtn_, LV_SYMBOL_EYE_OPEN, &lv_font_montserrat_24, kColText);
  lv_obj_center(eyeLabel_);

  keyboard_ = lv_btnmatrix_create(keyScreen_);
  // Strip default-theme LV_STATE_PRESSED styles so lv_obj_add_state/clear_state
  // does not invalidate the entire 800x294 matrix on every press/release;
  // lv_btnmatrix invalidates only the single pressed keycap and kbDrawPartBeginCb
  // paints its pressed state directly.
  lv_obj_remove_style_all(keyboard_);
  lv_obj_set_pos(keyboard_, 0, kKbY);
  lv_obj_set_size(keyboard_, kScreenW, kKbH);
  lv_obj_clear_flag(keyboard_, LV_OBJ_FLAG_CLICK_FOCUSABLE | LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_color(keyboard_, lv_color_hex(kColCard), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(keyboard_, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_border_width(keyboard_, 0, LV_PART_MAIN);
  lv_obj_set_style_radius(keyboard_, 0, LV_PART_MAIN);
  lv_obj_set_style_shadow_width(keyboard_, 0, LV_PART_MAIN);
  lv_obj_set_style_pad_left(keyboard_, 8, LV_PART_MAIN);
  lv_obj_set_style_pad_right(keyboard_, 8, LV_PART_MAIN);
  lv_obj_set_style_pad_top(keyboard_, 13, LV_PART_MAIN);
  lv_obj_set_style_pad_bottom(keyboard_, 8, LV_PART_MAIN);
  lv_obj_set_style_pad_column(keyboard_, 6, LV_PART_MAIN);
  lv_obj_set_style_pad_row(keyboard_, 7, LV_PART_MAIN);
  const lv_style_selector_t kbDisabled = lv_style_selector_t(LV_PART_MAIN) | LV_STATE_DISABLED;
  lv_obj_set_style_opa(keyboard_, LV_OPA_60, kbDisabled);

  lv_obj_set_style_bg_color(keyboard_, lv_color_hex(kColCardOn), LV_PART_ITEMS);
  lv_obj_set_style_bg_opa(keyboard_, LV_OPA_COVER, LV_PART_ITEMS);
  lv_obj_set_style_border_width(keyboard_, 0, LV_PART_ITEMS);
  lv_obj_set_style_radius(keyboard_, 5, LV_PART_ITEMS);
  lv_obj_set_style_shadow_width(keyboard_, 0, LV_PART_ITEMS);
  lv_obj_set_style_text_font(keyboard_, &lv_font_montserrat_28, LV_PART_ITEMS);
  lv_obj_set_style_text_color(keyboard_, lv_color_hex(kColText), LV_PART_ITEMS);

  lv_obj_add_event_cb(keyboard_, kbPressedCb, LV_EVENT_PRESSED, this);
  lv_obj_add_event_cb(keyboard_, kbPressingCb, LV_EVENT_PRESSING, this);
  lv_obj_add_event_cb(keyboard_, kbReleasedCb, LV_EVENT_RELEASED, this);
  lv_obj_add_event_cb(keyboard_, kbReleasedCb, LV_EVENT_PRESS_LOST, this);
  lv_obj_add_event_cb(keyboard_, kbValueChangedCb, LV_EVENT_VALUE_CHANGED, this);
  lv_obj_add_event_cb(keyboard_, kbDrawPartBeginCb, LV_EVENT_DRAW_PART_BEGIN, this);
  lv_obj_add_event_cb(keyboard_, kbDrawPartEndCb, LV_EVENT_DRAW_PART_END, this);

  // Floating keycap indicator drawn above keyboard_ so rapid taps and repeated
  // same-key presses always visibly pulse above the hit key.
  keyPop_ = mkFlat(keyScreen_, 0, 0, kPopW, kPopH, kColDim);
  lv_obj_set_style_radius(keyPop_, 6, 0);
  lv_obj_set_style_border_width(keyPop_, 2, 0);
  lv_obj_set_style_border_color(keyPop_, lv_color_hex(kColCard), 0);
  lv_obj_clear_flag(keyPop_, LV_OBJ_FLAG_CLICKABLE);
  keyPopLabel_ = mkText(keyPop_, "", &lv_font_montserrat_36, kColInk);
  lv_obj_center(keyPopLabel_);
  lv_obj_add_flag(keyPop_, LV_OBJ_FLAG_HIDDEN);

  applyKeyboardMap();
}

void WifiUi::openPreviewKeyboard() {
  openNetworkPassword(kDemoNetworks[0]);
}

void WifiUi::closeKeyboard() {
  if (lv_indev_t *indev = lv_indev_get_act()) lv_indev_wait_release(indev);
  step_ = WifiStep::Idle;
  connectUntilMs_ = 0;
  kbRepeated_ = false;
  kbPressSounded_ = false;
  pop_.reset();
  renderPop(lv_tick_get());
  if (field_) lv_obj_clear_state(field_, LV_STATE_FOCUSED);
  showIf(keyScreen_, false);
}

void WifiUi::service(uint32_t nowMs) {
  if (step_ != WifiStep::Idle) {
    pop_.tick(nowMs);
    renderPop(nowMs);
  }
  if (step_ != WifiStep::Connecting) return;
  if (int32_t(nowMs - connectUntilMs_) < 0) return;

  connected_ = true;
  snprintf(connectedSsid_, sizeof(connectedSsid_), "%s", draftSsid_);
  connectedPwdLen_ = uint8_t(strlen(lv_textarea_get_text(field_)));
  closeKeyboard();
  refreshList();
  if (hooks_.onStatusChanged) hooks_.onStatusChanged();
}

void WifiUi::openNetworkPassword(const char *ssid) {
  customNetwork_ = false;
  snprintf(draftSsid_, sizeof(draftSsid_), "%s", ssid);
  passwordHidden_ = false;
  kbState_.reset();
  enterStep(WifiStep::Password);
}

void WifiUi::openOtherNetwork() {
  customNetwork_ = true;
  draftSsid_[0] = '\0';
  passwordHidden_ = false;
  kbState_.reset();
  enterStep(WifiStep::NetworkName);
}

void WifiUi::enterStep(WifiStep step) {
  if (lv_indev_t *indev = lv_indev_get_act()) lv_indev_wait_release(indev);
  step_ = step;
  connectUntilMs_ = 0;
  kbRepeated_ = false;
  kbPressSounded_ = false;
  kbState_.reset();
  pop_.reset();
  renderPop(lv_tick_get());

  if (step == WifiStep::NetworkName) {
    lv_textarea_set_max_length(field_, kWifiSsidMaxLen);
    lv_textarea_set_password_mode(field_, false);
    lv_textarea_set_placeholder_text(field_, "Enter network name");
    lv_textarea_set_text(field_, draftSsid_);
  } else if (step == WifiStep::Password) {
    lv_textarea_set_max_length(field_, kWifiPasswordMaxLen);
    lv_textarea_set_password_mode(field_, passwordHidden_);
    lv_textarea_set_placeholder_text(
        field_, customNetwork_ ? "Optional for open networks" : "Enter password");
    lv_textarea_set_text(field_, "");
  }

  lv_textarea_set_cursor_pos(field_, LV_TEXTAREA_CURSOR_LAST);
  lv_obj_add_state(field_, LV_STATE_FOCUSED);
  lv_obj_clear_state(keyboard_, LV_STATE_DISABLED);

  showIf(keyScreen_, true);
  updateFieldGeometry();
  refreshInputHeader();
  applyKeyboardMap();
}

void WifiUi::updateFieldGeometry() {
  const bool isPwd = step_ == WifiStep::Password;
  const bool hasText = field_ && lv_textarea_get_text(field_)[0] != '\0';
  const bool editing = step_ == WifiStep::NetworkName || step_ == WifiStep::Password;

  showIf(eyeBtn_, isPwd && editing);
  showIf(clearBtn_, editing);

  // Keep the field width fixed across empty and non-empty text so the first keystroke
  // never triggers a textarea relayout.
  lv_coord_t rightEdge = kScreenW - kFieldX;
  if (isPwd && editing) {
    const lv_coord_t eyeX = rightEdge - kToolBtnW;
    if (lv_obj_get_x(eyeBtn_) != eyeX || lv_obj_get_y(eyeBtn_) != kFieldY) {
      lv_obj_set_pos(eyeBtn_, eyeX, kFieldY);
    }
    rightEdge -= kToolBtnW + kToolGap;
  }
  if (editing) {
    const lv_coord_t clearX = rightEdge - kToolBtnW;
    if (lv_obj_get_x(clearBtn_) != clearX || lv_obj_get_y(clearBtn_) != kFieldY) {
      lv_obj_set_pos(clearBtn_, clearX, kFieldY);
    }
    const bool wasClickable = lv_obj_has_flag(clearBtn_, LV_OBJ_FLAG_CLICKABLE);
    if (wasClickable != hasText) {
      lv_obj_set_style_opa(clearBtn_, hasText ? LV_OPA_COVER : LV_OPA_30, 0);
      if (hasText) lv_obj_add_flag(clearBtn_, LV_OBJ_FLAG_CLICKABLE);
      else lv_obj_clear_flag(clearBtn_, LV_OBJ_FLAG_CLICKABLE);
    }
    rightEdge -= kToolBtnW + kToolGap;
  }
  const lv_coord_t wantW = rightEdge - kFieldX;
  if (lv_obj_get_width(field_) != wantW) lv_obj_set_width(field_, wantW);

  if (eyeLabel_) {
    const char *wantIcon = passwordHidden_ ? LV_SYMBOL_EYE_CLOSE : LV_SYMBOL_EYE_OPEN;
    if (strcmp(lv_label_get_text(eyeLabel_), wantIcon) != 0) {
      lv_label_set_text(eyeLabel_, wantIcon);
      lv_obj_set_style_text_color(eyeLabel_, lv_color_hex(passwordHidden_ ? kColDim : kColText), 0);
    }
  }
}

void WifiUi::refreshInputHeader() {
  const bool isSsid = step_ == WifiStep::NetworkName;
  const bool isConnecting = step_ == WifiStep::Connecting;
  updateLabel(keyBackLabel_, (!isSsid && customNetwork_) ? "Network" : "Wi-Fi");
  updateLabel(keyTitle_, isSsid ? "Other network" : draftSsid_);
  updateLabel(keyStepNote_, customNetwork_ ? (isSsid ? "Step 1 of 2" : "Step 2 of 2") : "");
  updateLabel(promptLabel_, isSsid ? "Network name"
                                   : (customNetwork_ ? "Password (optional)" : "Password"));

  if (isConnecting) {
    char msg[64];
    snprintf(msg, sizeof(msg), "Connecting to %s...", draftSsid_);
    updateLabel(statusLabel_, msg);
    lv_obj_set_style_text_color(statusLabel_, lv_color_hex(kColAccent), 0);
    return;
  }

  const size_t len = field_ ? strlen(lv_textarea_get_text(field_)) : 0;
  char count[32] = {};
  if (len > 0) snprintf(count, sizeof(count), "%u %s", unsigned(len), len == 1 ? "char" : "chars");
  updateLabel(statusLabel_, count);
  const lv_color_t wantColor = lv_color_hex(kColDim);
  if (lv_obj_get_style_text_color(statusLabel_, 0).full != wantColor.full) {
    lv_obj_set_style_text_color(statusLabel_, wantColor, 0);
  }
}

void WifiUi::refreshSubmitState() {
  if (!keyboard_) return;
  const size_t len = field_ ? strlen(lv_textarea_get_text(field_)) : 0;
  const bool ok = wifiCanSubmit(step_, customNetwork_, len);
  const uint16_t actionId = isLetterLayer(kbState_.layer) ? kLetterActionId : kSymActionId;
  const bool wasDisabled = lv_btnmatrix_has_btn_ctrl(keyboard_, actionId, LV_BTNMATRIX_CTRL_DISABLED);
  if (ok && wasDisabled) lv_btnmatrix_clear_btn_ctrl(keyboard_, actionId, LV_BTNMATRIX_CTRL_DISABLED);
  else if (!ok && !wasDisabled) lv_btnmatrix_set_btn_ctrl(keyboard_, actionId, LV_BTNMATRIX_CTRL_DISABLED);
}

void WifiUi::applyKeyboardMap() {
  if (!keyboard_) return;
  const char *action = step_ == WifiStep::NetworkName ? "Next" : "Join";
  kMapLower[kLetterActionSlot] = action;
  kMapUpper[kLetterActionSlot] = action;
  kMapNumbers[kSymActionSlot] = action;
  kMapSymbols[kSymActionSlot] = action;

  const char **maps[4] = {kMapLower, kMapUpper, kMapNumbers, kMapSymbols};
  const uint8_t idx = kbState_.mapIndex();
  lv_btnmatrix_set_map(keyboard_, maps[idx]);
  lv_btnmatrix_set_ctrl_map(keyboard_, idx < 2 ? kCtrlLetters : kCtrlSymbols);
  refreshSubmitState();
}

void WifiUi::refreshList() {
  showIf(chooseHeader_, !connected_);
  showIf(connectedCard_, connected_);
  if (connected_) {
    char title[48];
    snprintf(title, sizeof(title), LV_SYMBOL_WIFI "  %s", connectedSsid_);
    updateLabel(connectedTitle_, title);
    char detail[64];
    if (connectedPwdLen_ == 0)
      snprintf(detail, sizeof(detail), "Connected (preview) " LV_SYMBOL_BULLET " Open network");
    else
      snprintf(detail, sizeof(detail), "Connected (preview) " LV_SYMBOL_BULLET " %u-char password",
               unsigned(connectedPwdLen_));
    updateLabel(connectedDetail_, detail);
  }
  for (uint8_t i = 0; i < kNetworkCount; ++i) {
    const bool active = connected_ && strcmp(connectedSsid_, kDemoNetworks[i]) == 0;
    showIf(networkCheck_[i], active);
    lv_obj_align(networkLabel_[i], LV_ALIGN_LEFT_MID, active ? 28 : 0, 0);
    lv_obj_set_style_text_color(networkLabel_[i], lv_color_hex(active ? kColText : kColDim), 0);
  }
}

void WifiUi::startConnect() {
  step_ = WifiStep::Connecting;
  connectUntilMs_ = lv_tick_get() + kConnectPreviewMs;
  pop_.reset();
  renderPop(lv_tick_get());
  lv_obj_clear_state(field_, LV_STATE_FOCUSED);
  lv_obj_add_state(keyboard_, LV_STATE_DISABLED);
  updateFieldGeometry();
  refreshInputHeader();
  refreshSubmitState();
}

void WifiUi::positionPopForKey(uint16_t id, const char *txt) {
  if (!keyboard_ || !keyPop_ || !txt) return;
  const auto *bm = reinterpret_cast<const lv_btnmatrix_t *>(keyboard_);
  if (id >= bm->btn_cnt || !bm->button_areas) return;

  lv_area_t a = bm->button_areas[id];
  if (isLetterLayer(kbState_.layer)) {
    if (id == 10) a.x1 += kHomeRowInset;
    else if (id == 18) a.x2 -= kHomeRowInset;
  }
  const lv_coord_t cx = (a.x1 + a.x2 + 1) / 2;
  lv_coord_t x = cx - kPopW / 2;
  if (x < 4) x = 4;
  if (x + kPopW > kScreenW - 4) x = kScreenW - 4 - kPopW;
  popX_ = x;
  popBaseY_ = kKbY + a.y1 - kPopH - 4;
  snprintf(popText_, sizeof(popText_), "%s", txt);
  updateLabel(keyPopLabel_, popText_);
}

void WifiUi::renderPop(uint32_t nowMs) {
  if (!keyPop_) return;
  const KeyPopVisual v = pop_.visual(nowMs);
  if (v == KeyPopVisual::Hidden) {
    if (popShown_ != KeyPopVisual::Hidden) {
      lv_obj_add_flag(keyPop_, LV_OBJ_FLAG_HIDDEN);
      popShown_ = KeyPopVisual::Hidden;
    }
    return;
  }

  lv_coord_t y = popBaseY_;
  uint32_t bg = kColDim;
  uint32_t border = kColCard;
  lv_coord_t bw = 2;
  if (v == KeyPopVisual::PulseA) {
    bg = kColAccent;
    border = kColCard;
    bw = 2;
    y -= 4;
  } else if (v == KeyPopVisual::PulseB) {
    bg = kColText;
    border = kColAccent;
    bw = 3;
    y -= 6;
  }

  const bool wasHidden = popShown_ == KeyPopVisual::Hidden;
  const bool styleChanged = v != popShown_;
  if (lv_obj_get_x(keyPop_) != popX_ || lv_obj_get_y(keyPop_) != y) {
    lv_obj_set_pos(keyPop_, popX_, y);
  }
  if (styleChanged) {
    lv_obj_set_style_bg_color(keyPop_, lv_color_hex(bg), 0);
    lv_obj_set_style_border_color(keyPop_, lv_color_hex(border), 0);
    lv_obj_set_style_border_width(keyPop_, bw, 0);
    popShown_ = v;
  }
  if (wasHidden) lv_obj_clear_flag(keyPop_, LV_OBJ_FLAG_HIDDEN);
}

void WifiUi::handleKeyAction(uint16_t id, bool repeating) {
  if (step_ != WifiStep::NetworkName && step_ != WifiStep::Password) return;
  const bool letters = isLetterLayer(kbState_.layer);
  const uint16_t backId = letters ? kLetterBackId : kSymBackId;
  const uint16_t leftId = letters ? kLetterLeftId : kSymLeftId;
  const uint16_t rightId = letters ? kLetterRightId : kSymRightId;
  const uint16_t modeId = letters ? kLetterModeId : kSymModeId;
  const uint16_t spaceId = letters ? kLetterSpaceId : kSymSpaceId;
  const uint16_t actionId = letters ? kLetterActionId : kSymActionId;

  if (id == backId) {
    lv_textarea_del_char(field_);
    if (repeating && hooks_.onPressSound) hooks_.onPressSound();
    return;
  }
  if (id == leftId) {
    lv_textarea_cursor_left(field_);
    if (repeating && hooks_.onPressSound) hooks_.onPressSound();
    return;
  }
  if (id == rightId) {
    lv_textarea_cursor_right(field_);
    if (repeating && hooks_.onPressSound) hooks_.onPressSound();
    return;
  }
  if (letters && id == kLetterShiftId) {
    kbState_.pressShift();
    applyKeyboardMap();
    return;
  }
  if (!letters && id == kSymAltId) {
    kbState_.pressSymbolsToggle();
    applyKeyboardMap();
    return;
  }
  if (id == modeId) {
    kbState_.pressNumbersToggle();
    applyKeyboardMap();
    return;
  }
  if (id == spaceId) {
    lv_textarea_add_char(field_, ' ');
    return;
  }
  if (id == actionId) {
    const char *text = lv_textarea_get_text(field_);
    if (!wifiCanSubmit(step_, customNetwork_, strlen(text))) return;
    if (step_ == WifiStep::NetworkName) {
      snprintf(draftSsid_, sizeof(draftSsid_), "%s", text);
      enterStep(WifiStep::Password);
    } else {
      startConnect();
    }
    return;
  }

  const char *txt = lv_btnmatrix_get_btn_text(keyboard_, id);
  if (!txt || txt[0] == '\0') return;
  const uint32_t nowMs = lv_tick_get();
  positionPopForKey(id, txt);
  pop_.commit(id, nowMs);
  renderPop(nowMs);
  lv_textarea_add_text(field_, txt);
  const uint8_t before = kbState_.mapIndex();
  kbState_.typedCharacter();
  if (kbState_.mapIndex() != before) applyKeyboardMap();
}

void WifiUi::networkRowCb(lv_event_t *e) {
  auto *self = static_cast<WifiUi *>(lv_event_get_user_data(e));
  const uintptr_t idx = reinterpret_cast<uintptr_t>(lv_obj_get_user_data(lv_event_get_target(e)));
  if (self && idx < kNetworkCount) self->openNetworkPassword(kDemoNetworks[idx]);
}

void WifiUi::otherNetworkCb(lv_event_t *e) {
  auto *self = static_cast<WifiUi *>(lv_event_get_user_data(e));
  if (self) self->openOtherNetwork();
}

void WifiUi::disconnectCb(lv_event_t *e) {
  auto *self = static_cast<WifiUi *>(lv_event_get_user_data(e));
  if (!self) return;
  self->connected_ = false;
  self->connectedSsid_[0] = '\0';
  self->connectedPwdLen_ = 0;
  self->refreshList();
  if (self->hooks_.onStatusChanged) self->hooks_.onStatusChanged();
}

void WifiUi::keyBackCb(lv_event_t *e) {
  auto *self = static_cast<WifiUi *>(lv_event_get_user_data(e));
  if (!self) return;
  if (self->step_ == WifiStep::Password && self->customNetwork_) {
    self->enterStep(WifiStep::NetworkName);
  } else {
    self->closeKeyboard();
  }
}

void WifiUi::clearFieldCb(lv_event_t *e) {
  auto *self = static_cast<WifiUi *>(lv_event_get_user_data(e));
  if (!self || !self->field_) return;
  lv_textarea_set_text(self->field_, "");
  self->updateFieldGeometry();
  self->refreshInputHeader();
  self->refreshSubmitState();
}

void WifiUi::togglePasswordCb(lv_event_t *e) {
  auto *self = static_cast<WifiUi *>(lv_event_get_user_data(e));
  if (!self || self->step_ != WifiStep::Password) return;
  self->passwordHidden_ = !self->passwordHidden_;
  lv_textarea_set_password_mode(self->field_, self->passwordHidden_);
  self->updateFieldGeometry();
}

void WifiUi::fieldChangedCb(lv_event_t *e) {
  auto *self = static_cast<WifiUi *>(lv_event_get_user_data(e));
  if (!self) return;
  self->updateFieldGeometry();
  self->refreshInputHeader();
  self->refreshSubmitState();
}

void WifiUi::kbPressedCb(lv_event_t *e) {
  auto *self = static_cast<WifiUi *>(lv_event_get_user_data(e));
  if (!self || !self->keyboard_) return;
  self->kbRepeated_ = false;
  self->kbPressSounded_ = false;
  const uint16_t id = lv_btnmatrix_get_selected_btn(self->keyboard_);
  if (id == LV_BTNMATRIX_BTN_NONE) return;
  if (self->hooks_.onPressSound) {
    self->hooks_.onPressSound();
    self->kbPressSounded_ = true;
  }
  if (isCharacterKey(self->kbState_.layer, id)) {
    const char *txt = lv_btnmatrix_get_btn_text(self->keyboard_, id);
    if (txt && txt[0] != '\0') {
      self->positionPopForKey(id, txt);
      self->pop_.press(id);
      self->renderPop(lv_tick_get());
    }
  } else {
    self->pop_.reset();
    self->renderPop(lv_tick_get());
  }
}

void WifiUi::kbPressingCb(lv_event_t *e) {
  auto *self = static_cast<WifiUi *>(lv_event_get_user_data(e));
  if (!self || !self->keyboard_) return;
  const uint16_t id = lv_btnmatrix_get_selected_btn(self->keyboard_);
  if (id != LV_BTNMATRIX_BTN_NONE && !self->kbPressSounded_ && self->hooks_.onPressSound) {
    self->hooks_.onPressSound();
    self->kbPressSounded_ = true;
  }
  if (id != LV_BTNMATRIX_BTN_NONE && isCharacterKey(self->kbState_.layer, id)) {
    if (!self->pop_.held || self->pop_.keyId != id) {
      const char *txt = lv_btnmatrix_get_btn_text(self->keyboard_, id);
      if (txt && txt[0] != '\0') {
        self->positionPopForKey(id, txt);
        self->pop_.press(id);
        self->renderPop(lv_tick_get());
      }
    }
  } else if (self->pop_.held) {
    self->pop_.cancelIfHeld();
    self->renderPop(lv_tick_get());
  }
}

void WifiUi::kbReleasedCb(lv_event_t *e) {
  auto *self = static_cast<WifiUi *>(lv_event_get_user_data(e));
  if (!self) return;
  self->kbPressSounded_ = false;
  if (self->pop_.held) {
    self->pop_.cancelIfHeld();
    self->renderPop(lv_tick_get());
  }
}

void WifiUi::kbValueChangedCb(lv_event_t *e) {
  auto *self = static_cast<WifiUi *>(lv_event_get_user_data(e));
  if (!self || !self->keyboard_) return;
  const uint16_t id = lv_btnmatrix_get_selected_btn(self->keyboard_);
  if (id == LV_BTNMATRIX_BTN_NONE) return;
  const bool repeating = lv_obj_has_state(self->keyboard_, LV_STATE_PRESSED);
  if (repeating) {
    self->kbRepeated_ = true;
    self->handleKeyAction(id, true);
    return;
  }
  if (self->kbRepeated_) {
    self->kbRepeated_ = false;
    return;
  }
  if (!self->kbPressSounded_ && self->hooks_.onPressSound) {
    self->hooks_.onPressSound();
    self->kbPressSounded_ = true;
  }
  self->handleKeyAction(id, false);
}

void WifiUi::kbDrawPartBeginCb(lv_event_t *e) {
  auto *self = static_cast<WifiUi *>(lv_event_get_user_data(e));
  lv_obj_draw_part_dsc_t *dsc = lv_event_get_draw_part_dsc(e);
  if (!self || !dsc || dsc->part != LV_PART_ITEMS) return;

  const uint16_t id = uint16_t(dsc->id);
  const KeyboardLayer layer = self->kbState_.layer;
  const bool pressed = lv_obj_has_state(self->keyboard_, LV_STATE_PRESSED) &&
                       lv_btnmatrix_get_selected_btn(self->keyboard_) == id;
  const bool disabled = lv_btnmatrix_has_btn_ctrl(self->keyboard_, id, LV_BTNMATRIX_CTRL_DISABLED) ||
                        lv_obj_has_state(self->keyboard_, LV_STATE_DISABLED);

  // Visually inset 'a' and 'l' for half-key QWERTY stagger while keeping full edge hit targets.
  if (isLetterLayer(layer)) {
    if (id == 10) dsc->draw_area->x1 += kHomeRowInset;
    else if (id == 18) dsc->draw_area->x2 -= kHomeRowInset;
  }

  if (isActionKey(layer, id)) {
    dsc->label_dsc->font = &lv_font_montserrat_24;
    if (disabled) {
      dsc->rect_dsc->bg_color = lv_color_hex(kColBlue);
      dsc->label_dsc->color = lv_color_hex(kColOff);
    } else if (pressed) {
      dsc->rect_dsc->bg_color = lv_color_hex(kColDim);
      dsc->label_dsc->color = lv_color_hex(kColInk);
    } else {
      dsc->rect_dsc->bg_color = lv_color_hex(kColAccent);
      dsc->label_dsc->color = lv_color_hex(kColInk);
    }
    return;
  }

  if (isLetterLayer(layer) && id == kLetterShiftId) {
    if (pressed) {
      dsc->rect_dsc->bg_color = lv_color_hex(kColDim);
    } else if (self->kbState_.shift == ShiftState::Lock) {
      dsc->rect_dsc->bg_color = lv_color_hex(kColAccent);
    } else if (self->kbState_.shift == ShiftState::Once) {
      dsc->rect_dsc->bg_color = lv_color_hex(kColDim);
    } else {
      dsc->rect_dsc->bg_color = lv_color_hex(kColBlue);
    }
    return;
  }

  if (isModifierKey(layer, id)) {
    const bool wordKey = (isLetterLayer(layer) && id == kLetterModeId) ||
                         (!isLetterLayer(layer) && (id == kSymAltId || id == kSymModeId));
    dsc->label_dsc->font = wordKey ? &lv_font_montserrat_24 : &lv_font_montserrat_28;
    dsc->rect_dsc->bg_color = lv_color_hex(pressed ? kColDim : kColBlue);
    dsc->label_dsc->color = lv_color_hex(pressed ? kColInk : kColDim);
    return;
  }

  if (isSpaceKey(layer, id)) {
    dsc->label_dsc->font = &lv_font_montserrat_24;
    dsc->rect_dsc->bg_color = lv_color_hex(pressed ? kColDim : kColCardOn);
    dsc->label_dsc->color = lv_color_hex(pressed ? kColInk : kColDim);
    return;
  }

  if (pressed) {
    dsc->rect_dsc->bg_color = lv_color_hex(kColDim);
    dsc->label_dsc->color = lv_color_hex(kColInk);
  }
}

void WifiUi::kbDrawPartEndCb(lv_event_t *e) {
  auto *self = static_cast<WifiUi *>(lv_event_get_user_data(e));
  lv_obj_draw_part_dsc_t *dsc = lv_event_get_draw_part_dsc(e);
  if (!self || !dsc || dsc->part != LV_PART_ITEMS) return;
  if (!isLetterLayer(self->kbState_.layer) || dsc->id != kLetterShiftId) return;

  const bool pressed = lv_obj_has_state(self->keyboard_, LV_STATE_PRESSED) &&
                       lv_btnmatrix_get_selected_btn(self->keyboard_) == kLetterShiftId;
  drawShiftGlyph(dsc->draw_ctx, dsc->draw_area, self->kbState_.shift, pressed);
}

}  // namespace front_ui
