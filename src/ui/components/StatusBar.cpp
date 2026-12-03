#include "StatusBar.h"
#include <lvgl.h>
#include "app/Settings.h"
#include "config.h"
#include "hardware/Power.h"
#include "net/WiFiManager.h"

namespace {
lv_obj_t* bar = nullptr;
lv_obj_t* lblTime = nullptr;
lv_obj_t* lblRight = nullptr;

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

    lv_obj_t* title = lv_label_create(bar);
    lv_label_set_text(title, TBOOT_NAME);
    lv_obj_align(title, LV_ALIGN_CENTER, 0, 0);

    lblRight = lv_label_create(bar);
    lv_obj_align(lblRight, LV_ALIGN_RIGHT_MID, 0, 0);

    refreshStyle();
    update();
    lv_timer_create(timerCb, 2000, nullptr);
}

void refreshStyle() {
    if (!bar) return;
    lv_obj_set_style_bg_color(bar, Settings::darkTheme ? lv_color_hex(0x101418) : lv_color_hex(0xDDE3E8), 0);
    lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, 0);
    lv_obj_set_style_text_color(bar, Settings::darkTheme ? lv_color_hex(0xE0E0E0) : lv_color_hex(0x202020), 0);
}

void update() {
    if (!bar) return;
    String t = WiFiManager::timeString();
    lv_label_set_text(lblTime, t.isEmpty() ? "--:--" : t.c_str());
    lv_label_set_text_fmt(lblRight, "%s  %s %d%%", WiFiManager::connected() ? LV_SYMBOL_WIFI : LV_SYMBOL_CLOSE,
                          Power::batterySymbol(), Power::batteryPercent());
}
}  // namespace StatusBar
