#include <Arduino.h>
#include <Arduino_GFX_Library.h>
#include <Wire.h>
#include <driver/gpio.h>
#include <lvgl.h>
#include <stdio.h>
#include <string.h>

#include "companion_config.h"
#include "pins.h"
#include "wire_protocol.h"

// One-thing-at-a-time Big Blue LVGL 8.4 state renderer for Waveshare
// ESP32-S3-Touch-LCD-1.47 (172x320 IPS, JD9853 SPI + AXS5106L I2C touch).
//
// Displays one clear full-glass state at a time driven by ESP32-S3 mainboard
// DisplayState frames over UART2 (921,600 baud):
//   - Flavor A       : Big Blue flavor card, bottle % bar, freshness pill
//   - Plain Water    : Unmistakable Plain Water Bypass card (0.0 mL flavor)
//   - Flavor B       : Big Blue flavor card, bottle % bar, freshness pill
//   - Pouring        : Live Big Blue pour arc + mL counter
//   - Bottle Swap    : Tilt-out cradle / air-clear / re-prime status
//   - Privacy Closed : Brand Orange (#FF9152) header, 5V_CM4 = 0 V notice
//   - Trust Ask      : Mode C 1-tap confirm / BLE Trust Approve & Decline

using namespace companion_policy;

namespace {

// Brand Big Blue palette (ARCHITECTURE.md §0).
constexpr uint32_t kColCobalt = 0x1749D1;
constexpr uint32_t kColNavy   = 0x10319C;
constexpr uint32_t kColIce    = 0xDCE6FF;
constexpr uint32_t kColOrange = 0xFF9152;
constexpr uint32_t kColWhite  = 0xFFFFFF;
constexpr uint32_t kColGood   = 0x37C98B;
constexpr uint32_t kColWarn   = 0xF0A83C;

constexpr uint16_t kBufLines  = 40;

Arduino_DataBus *g_bus = nullptr;
Arduino_GFX     *g_gfx = nullptr;

lv_disp_draw_buf_t g_draw_buf;
lv_color_t         g_buf_pixels[companion_pins::kScreenWidth * kBufLines];

HardwareSerial     g_link_uart(1);
wire::FrameDecoder g_link_rx;
uint8_t            g_tx_seq = 0;

// LVGL UI widgets for the single-surface state renderer.
lv_obj_t *g_root        = nullptr;
lv_obj_t *g_badge_pill  = nullptr;
lv_obj_t *g_badge_lbl   = nullptr;
lv_obj_t *g_title_lbl   = nullptr;
lv_obj_t *g_sub_lbl     = nullptr;
lv_obj_t *g_pour_arc    = nullptr;
lv_obj_t *g_pour_ml_lbl = nullptr;
lv_obj_t *g_bottle_bar  = nullptr;
lv_obj_t *g_bottle_lbl  = nullptr;
lv_obj_t *g_btn_approve = nullptr;
lv_obj_t *g_btn_decline = nullptr;

wire::DisplayStateFrame g_current_state;
bool                    g_state_dirty = true;

void sendDisplayEvent(wire::DisplayEvent ev, uint8_t param = 0) {
    wire::DisplayInputFrame frame;
    frame.event = ev;
    frame.param = param;
    uint8_t payload[8];
    uint8_t encoded[wire::kMaxEncodedFrame];
    const uint16_t plen = wire::packDisplayInput(frame, payload, sizeof(payload));
    const size_t   n    = wire::encodeFrame(wire::MsgType::DisplayInput, g_tx_seq++, payload, plen,
                                            encoded, sizeof(encoded));
    if (n > 0) {
        g_link_uart.write(encoded, n);
    }
}

void dispFlushCb(lv_disp_drv_t *drv, const lv_area_t *area, lv_color_t *color_p) {
    const uint32_t w = static_cast<uint32_t>(area->x2 - area->x1 + 1);
    const uint32_t h = static_cast<uint32_t>(area->y2 - area->y1 + 1);
    g_gfx->draw16bitRGBBitmap(area->x1, area->y1, reinterpret_cast<uint16_t *>(&color_p->full),
                              static_cast<int16_t>(w), static_cast<int16_t>(h));
    lv_disp_flush_ready(drv);
}

void onApproveClick(lv_event_t *e) {
    (void)e;
    sendDisplayEvent(wire::DisplayEvent::ConfirmModeC, 0);
}

void onDeclineClick(lv_event_t *e) {
    (void)e;
    sendDisplayEvent(wire::DisplayEvent::DeclineTrust, 0);
}

void onRootClick(lv_event_t *e) {
    (void)e;
    if (g_current_state.screen == wire::DisplayScreen::FlavorA ||
        g_current_state.screen == wire::DisplayScreen::PlainWater ||
        g_current_state.screen == wire::DisplayScreen::FlavorB ||
        g_current_state.screen == wire::DisplayScreen::PrivacyClosed) {
        sendDisplayEvent(wire::DisplayEvent::TapCycle, 0);
    }
}

void buildUi() {
    g_root = lv_scr_act();
    lv_obj_set_style_bg_color(g_root, lv_color_hex(kColCobalt), 0);
    lv_obj_set_style_bg_opa(g_root, LV_OPA_COVER, 0);
    lv_obj_clear_flag(g_root, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(g_root, onRootClick, LV_EVENT_CLICKED, nullptr);

    // Top status pill (e.g., FLAVOR A / BYPASS / PRIVACY / POURING).
    g_badge_pill = lv_obj_create(g_root);
    lv_obj_set_size(g_badge_pill, 148, 30);
    lv_obj_align(g_badge_pill, LV_ALIGN_TOP_MID, 0, 14);
    lv_obj_set_style_radius(g_badge_pill, 15, 0);
    lv_obj_set_style_bg_color(g_badge_pill, lv_color_hex(kColNavy), 0);
    lv_obj_set_style_border_width(g_badge_pill, 0, 0);
    lv_obj_clear_flag(g_badge_pill, LV_OBJ_FLAG_SCROLLABLE);

    g_badge_lbl = lv_label_create(g_badge_pill);
    lv_obj_set_style_text_color(g_badge_lbl, lv_color_hex(kColIce), 0);
    lv_obj_set_style_text_font(g_badge_lbl, &lv_font_montserrat_14, 0);
    lv_obj_center(g_badge_lbl);

    // Center hero title.
    g_title_lbl = lv_label_create(g_root);
    lv_obj_set_width(g_title_lbl, 152);
    lv_label_set_long_mode(g_title_lbl, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_align(g_title_lbl, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_color(g_title_lbl, lv_color_hex(kColWhite), 0);
    lv_obj_set_style_text_font(g_title_lbl, &lv_font_montserrat_28, 0);
    lv_obj_align(g_title_lbl, LV_ALIGN_CENTER, 0, -24);

    // Secondary subtitle / status guidance.
    g_sub_lbl = lv_label_create(g_root);
    lv_obj_set_width(g_sub_lbl, 150);
    lv_label_set_long_mode(g_sub_lbl, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_align(g_sub_lbl, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_color(g_sub_lbl, lv_color_hex(kColIce), 0);
    lv_obj_set_style_text_font(g_sub_lbl, &lv_font_montserrat_16, 0);
    lv_obj_align(g_sub_lbl, LV_ALIGN_CENTER, 0, 32);

    // Live pour arc & mL counter (visible only during Pouring / RinseProgress).
    g_pour_arc = lv_arc_create(g_root);
    lv_obj_set_size(g_pour_arc, 136, 136);
    lv_obj_align(g_pour_arc, LV_ALIGN_CENTER, 0, 12);
    lv_arc_set_rotation(g_pour_arc, 270);
    lv_arc_set_bg_angles(g_pour_arc, 0, 360);
    lv_obj_remove_style(g_pour_arc, nullptr, LV_PART_KNOB);
    lv_obj_clear_flag(g_pour_arc, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_arc_color(g_pour_arc, lv_color_hex(kColNavy), LV_PART_MAIN);
    lv_obj_set_style_arc_color(g_pour_arc, lv_color_hex(kColOrange), LV_PART_INDICATOR);
    lv_obj_set_style_arc_width(g_pour_arc, 12, LV_PART_MAIN);
    lv_obj_set_style_arc_width(g_pour_arc, 12, LV_PART_INDICATOR);

    g_pour_ml_lbl = lv_label_create(g_pour_arc);
    lv_obj_set_style_text_color(g_pour_ml_lbl, lv_color_hex(kColWhite), 0);
    lv_obj_set_style_text_font(g_pour_ml_lbl, &lv_font_montserrat_28, 0);
    lv_obj_center(g_pour_ml_lbl);

    // Bottom bottle remaining % bar.
    g_bottle_bar = lv_bar_create(g_root);
    lv_obj_set_size(g_bottle_bar, 136, 12);
    lv_obj_align(g_bottle_bar, LV_ALIGN_BOTTOM_MID, 0, -34);
    lv_bar_set_range(g_bottle_bar, 0, 100);
    lv_obj_set_style_bg_color(g_bottle_bar, lv_color_hex(kColNavy), LV_PART_MAIN);
    lv_obj_set_style_bg_color(g_bottle_bar, lv_color_hex(kColGood), LV_PART_INDICATOR);

    g_bottle_lbl = lv_label_create(g_root);
    lv_obj_set_style_text_color(g_bottle_lbl, lv_color_hex(kColIce), 0);
    lv_obj_set_style_text_font(g_bottle_lbl, &lv_font_montserrat_14, 0);
    lv_obj_align(g_bottle_lbl, LV_ALIGN_BOTTOM_MID, 0, -12);

    // Trust Ask / Mode C 1-tap confirm action buttons.
    g_btn_approve = lv_btn_create(g_root);
    lv_obj_set_size(g_btn_approve, 144, 46);
    lv_obj_align(g_btn_approve, LV_ALIGN_BOTTOM_MID, 0, -68);
    lv_obj_set_style_bg_color(g_btn_approve, lv_color_hex(kColOrange), 0);
    lv_obj_add_event_cb(g_btn_approve, onApproveClick, LV_EVENT_CLICKED, nullptr);
    lv_obj_t *app_lbl = lv_label_create(g_btn_approve);
    lv_label_set_text(app_lbl, "CONFIRM");
    lv_obj_set_style_text_font(app_lbl, &lv_font_montserrat_16, 0);
    lv_obj_center(app_lbl);

    g_btn_decline = lv_btn_create(g_root);
    lv_obj_set_size(g_btn_decline, 144, 40);
    lv_obj_align(g_btn_decline, LV_ALIGN_BOTTOM_MID, 0, -16);
    lv_obj_set_style_bg_color(g_btn_decline, lv_color_hex(kColNavy), 0);
    lv_obj_add_event_cb(g_btn_decline, onDeclineClick, LV_EVENT_CLICKED, nullptr);
    lv_obj_t *dec_lbl = lv_label_create(g_btn_decline);
    lv_label_set_text(dec_lbl, "CANCEL");
    lv_obj_set_style_text_font(dec_lbl, &lv_font_montserrat_14, 0);
    lv_obj_center(dec_lbl);
}

void setVisible(lv_obj_t *obj, bool show) {
    if (show) {
        lv_obj_clear_flag(obj, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
    }
}

void renderState(const wire::DisplayStateFrame &s) {
    const char *title = (s.label[0] != '\0') ? s.label : "Companion";

    setVisible(g_pour_arc, false);
    setVisible(g_bottle_bar, false);
    setVisible(g_bottle_lbl, false);
    setVisible(g_btn_approve, false);
    setVisible(g_btn_decline, false);
    setVisible(g_title_lbl, true);
    setVisible(g_sub_lbl, true);

    lv_obj_set_style_bg_color(g_root, lv_color_hex(kColCobalt), 0);
    lv_obj_set_style_bg_color(g_badge_pill, lv_color_hex(kColNavy), 0);
    lv_obj_set_style_text_color(g_badge_lbl, lv_color_hex(kColIce), 0);

    char buf[40];

    switch (s.screen) {
        case wire::DisplayScreen::FlavorA:
        case wire::DisplayScreen::FlavorB:
            lv_label_set_text(g_badge_lbl,
                              (s.screen == wire::DisplayScreen::FlavorA) ? "FLAVOR A" : "FLAVOR B");
            lv_label_set_text(g_title_lbl, title);
            if (s.freshness_alert == FreshnessAlert::SwapRecommended) {
                lv_label_set_text(g_sub_lbl, "Swap bottle soon");
                lv_obj_set_style_bg_color(g_bottle_bar, lv_color_hex(kColOrange), LV_PART_INDICATOR);
            } else if (s.freshness_alert == FreshnessAlert::AmberNudge ||
                       s.freshness_alert == FreshnessAlert::RinseReminder) {
                lv_label_set_text(g_sub_lbl,
                                  (s.freshness_alert == FreshnessAlert::RinseReminder)
                                      ? "6s Cup Rinse due"
                                      : "Check freshness");
                lv_obj_set_style_bg_color(g_bottle_bar, lv_color_hex(kColWarn), LV_PART_INDICATOR);
            } else {
                lv_label_set_text(g_sub_lbl, "Ready");
                lv_obj_set_style_bg_color(g_bottle_bar, lv_color_hex(kColGood), LV_PART_INDICATOR);
            }
            lv_bar_set_value(g_bottle_bar, s.bottle_pct, LV_ANIM_OFF);
            snprintf(buf, sizeof(buf), "%u%% left", static_cast<unsigned>(s.bottle_pct));
            lv_label_set_text(g_bottle_lbl, buf);
            setVisible(g_bottle_bar, true);
            setVisible(g_bottle_lbl, true);
            break;

        case wire::DisplayScreen::PlainWater:
            lv_obj_set_style_bg_color(g_root, lv_color_hex(kColNavy), 0);
            lv_label_set_text(g_badge_lbl, "BYPASS");
            lv_label_set_text(g_title_lbl, "Plain Water");
            lv_label_set_text(g_sub_lbl, "0.0 mL flavor\nTap to select soda");
            break;

        case wire::DisplayScreen::Pouring:
        case wire::DisplayScreen::RinseProgress: {
            lv_label_set_text(g_badge_lbl,
                              (s.screen == wire::DisplayScreen::RinseProgress) ? "CUP RINSE"
                                                                               : "POURING");
            setVisible(g_title_lbl, false);
            setVisible(g_sub_lbl, false);
            setVisible(g_pour_arc, true);
            const uint16_t denom = (s.target_ml_x10 > 0) ? s.target_ml_x10 : 200;
            uint32_t pct         = (static_cast<uint32_t>(s.pour_ml_x10) * 100u) / denom;
            if (pct > 100u) pct = 100u;
            lv_arc_set_value(g_pour_arc, static_cast<int16_t>(pct));
            snprintf(buf, sizeof(buf), "%u.%u mL",
                     static_cast<unsigned>(s.pour_ml_x10 / 10u),
                     static_cast<unsigned>(s.pour_ml_x10 % 10u));
            lv_label_set_text(g_pour_ml_lbl, buf);
            break;
        }

        case wire::DisplayScreen::BottleSwap:
            lv_label_set_text(g_badge_lbl, "BOTTLE SWAP");
            lv_label_set_text(g_title_lbl, "Door Open");
            lv_label_set_text(g_sub_lbl, "Air-clearing line\nClose door to prime");
            break;

        case wire::DisplayScreen::PrivacyClosed:
            lv_obj_set_style_bg_color(g_badge_pill, lv_color_hex(kColOrange), 0);
            lv_obj_set_style_text_color(g_badge_lbl, lv_color_hex(kColNavy), 0);
            lv_label_set_text(g_badge_lbl, "PRIVACY CLOSED");
            lv_label_set_text(g_title_lbl, "Cameras Off");
            lv_label_set_text(g_sub_lbl, "5V_CM4 = 0 V\nButton & scale active");
            break;

        case wire::DisplayScreen::TrustAsk:
            lv_obj_set_style_bg_color(g_badge_pill, lv_color_hex(kColOrange), 0);
            lv_obj_set_style_text_color(g_badge_lbl, lv_color_hex(kColNavy), 0);
            lv_label_set_text(g_badge_lbl, "CONFIRM");
            lv_label_set_text(g_title_lbl, title);
            lv_label_set_text(g_sub_lbl, "Tap to approve");
            setVisible(g_btn_approve, true);
            setVisible(g_btn_decline, true);
            break;

        case wire::DisplayScreen::Fault:
            lv_obj_set_style_bg_color(g_root, lv_color_hex(kColOrange), 0);
            lv_label_set_text(g_badge_lbl, "SAFETY STOP");
            lv_label_set_text(g_title_lbl, title);
            lv_label_set_text(g_sub_lbl, "Check power & bay");
            break;
    }
}

}  // namespace

void setup() {
    gpio_reset_pin(static_cast<gpio_num_t>(companion_pins::kDispLinkTx));
    gpio_reset_pin(static_cast<gpio_num_t>(companion_pins::kDispLinkRx));

    pinMode(companion_pins::kLcdBl, OUTPUT);
    digitalWrite(companion_pins::kLcdBl, HIGH);

    g_bus = new Arduino_ESP32SPI(companion_pins::kLcdDc, companion_pins::kLcdCs,
                                 companion_pins::kLcdSck, companion_pins::kLcdMosi,
                                 GFX_NOT_DEFINED, FSPI, true);
    g_gfx = new Arduino_ST7789(g_bus, companion_pins::kLcdRst, 0, false,
                               companion_pins::kScreenWidth, companion_pins::kScreenHeight,
                               34, 0, 34, 0);
    g_gfx->begin();
    g_gfx->fillScreen(0x125A);

    lv_init();
    lv_disp_draw_buf_init(&g_draw_buf, g_buf_pixels, nullptr,
                          companion_pins::kScreenWidth * kBufLines);

    static lv_disp_drv_t disp_drv;
    lv_disp_drv_init(&disp_drv);
    disp_drv.hor_res  = companion_pins::kScreenWidth;
    disp_drv.ver_res  = companion_pins::kScreenHeight;
    disp_drv.flush_cb = dispFlushCb;
    disp_drv.draw_buf = &g_draw_buf;
    lv_disp_drv_register(&disp_drv);

    buildUi();
    strncpy(g_current_state.label, "Diet Mtn Dew", sizeof(g_current_state.label) - 1);
    renderState(g_current_state);

    g_link_uart.begin(kDisplayUartBaud, SERIAL_8N1, companion_pins::kDispLinkRx,
                      companion_pins::kDispLinkTx);
}

void loop() {
    wire::DecodedFrame frame;
    while (g_link_uart.available() > 0) {
        const uint8_t b = static_cast<uint8_t>(g_link_uart.read());
        if (g_link_rx.feed(b, frame) && frame.type == wire::MsgType::DisplayState) {
            wire::DisplayStateFrame next;
            if (wire::unpackDisplayState(frame.payload, frame.payload_len, next)) {
                g_current_state = next;
                g_state_dirty   = true;
            }
        }
    }

    if (g_state_dirty) {
        g_state_dirty = false;
        renderState(g_current_state);
    }

    lv_timer_handler();
    delay(5);
}
