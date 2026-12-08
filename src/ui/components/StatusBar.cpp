#include "StatusBar.h"
#include <lvgl.h>
#include "app/Settings.h"
#include "config.h"
#include "hardware/Power.h"
#include "net/WiFiManager.h"
#include "ui/Theme.h"

namespace {
lv_obj_t* bar = nullptr;
lv_obj_t* lblTime = nullptr;
lv_obj_t* lblRight = nullptr;
lv_obj_t* lblTitle = nullptr;

void timerCb(lv_timer_t*) { StatusBar::update(); }
}  // namespace

namespace StatusBar {
void create() {
    bar = lv_obj_create(lv_layer_top());
    lv_obj_set_size(bar, LV_PCT(100), kHeight);
    lv_obj_align(bar, LV_ALIGN_TOP_MID, 0, 0);
    lv_obj_set_style_radius(bar, 0, 0);
    lv_obj_set_style_border_width(bar, 0, 0);
    lv_obj_set_style_pad_hor(bar, 6, 0);
    lv_obj_set_style_pad_ver(bar, 0, 0);
    lv_obj_remove_flag(bar, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(bar, LV_OBJ_FLAG_CLICKABLE);

    lblTime = lv_label_create(bar);
    lv_obj_align(lblTime, LV_ALIGN_LEFT_MID, 0, 0);

    lblTitle = lv_label_create(bar);
    lv_label_set_text(lblTitle, TBOOT_NAME);
    lv_obj_align(lblTitle, LV_ALIGN_CENTER, 0, 0);

    lblRight = lv_label_create(bar);
    lv_obj_align(lblRight, LV_ALIGN_RIGHT_MID, 0, 0);

    refreshStyle();
    update();
    lv_timer_create(timerCb, 2000, nullptr);
}

void refreshStyle() {
    if (!bar) return;
    const Theme::Palette& p = Theme::c();
    lv_obj_set_style_bg_color(bar, p.bar, 0);
    lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, 0);
    lv_obj_set_style_text_color(bar, p.muted, 0);
    lv_obj_set_style_border_color(bar, p.line, 0);
    lv_obj_set_style_border_width(bar, 1, 0);
    lv_obj_set_style_border_side(bar, LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_style_text_color(lblTitle, p.teal, 0);
}

void update() {
    if (!bar) return;
    String t = WiFiManager::timeString();
    lv_label_set_text(lblTime, t.isEmpty() ? "--:--" : t.c_str());
    Power::sample();
    const char* wifi = WiFiManager::connected() ? LV_SYMBOL_WIFI : LV_SYMBOL_CLOSE;
    // While charging the voltage is pushed up by the charger, so a percentage would be wrong
    if (Power::charging())
        lv_label_set_text_fmt(lblRight, "%s  %s", wifi, Power::batterySymbol());
    else
        lv_label_set_text_fmt(lblRight, "%s  %s %d%%", wifi, Power::batterySymbol(), Power::batteryPercent());
}
}  // namespace StatusBar
