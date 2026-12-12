#include <Arduino.h>
#include "Screens.h"
#include "app/BootManager.h"
#include "app/Settings.h"
#include "hardware/Input.h"
#include "ui/Theme.h"
#include "ui/components/Widgets.h"

namespace {
struct State {
    int slot;
    uint32_t start;
    uint32_t activity;
    lv_obj_t* countdown;
    lv_obj_t* bar;
    lv_timer_t* timer;
};

void cancel(lv_event_t*) { UIManager::show(ScreenId::Dashboard); }

void tick(lv_timer_t* t) {
    auto* st = static_cast<State*>(lv_timer_get_user_data(t));
    if (Input::activityCounter() != st->activity) {
        UIManager::show(ScreenId::Dashboard);
        return;
    }
    const uint32_t total = Settings::autoBootSec * 1000u;
    const uint32_t el = millis() - st->start;
    if (el >= total) {
        lv_timer_pause(t);
        DashboardScreen::launchSlot(st->slot);
        return;
    }
    lv_label_set_text_fmt(st->countdown, "in %u s", static_cast<unsigned>((total - el + 999) / 1000));
    lv_bar_set_value(st->bar, static_cast<int32_t>(el * 100 / total), LV_ANIM_OFF);
}
}  // namespace

namespace AutoBootScreen {
lv_obj_t* create(int slot) {
    SlotInfo s = BootManager::info(slot);
    lv_obj_t* scr = Ui::makeScreen();
    lv_obj_set_flex_align(scr, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    lv_obj_t* l = lv_label_create(scr);
    lv_label_set_text_fmt(l, "Starting %s", s.name.c_str());
    lv_obj_set_style_text_font(l, &lv_font_montserrat_20, 0);
    lv_obj_set_style_text_color(l, Theme::slotColor(slot), 0);

    auto* st = new State{slot, millis(), Input::activityCounter(), nullptr, nullptr, nullptr};
    st->countdown = lv_label_create(scr);
    lv_label_set_text(st->countdown, "");
    st->bar = lv_bar_create(scr);
    lv_obj_set_size(st->bar, 220, 8);
    lv_obj_set_style_bg_color(st->bar, Theme::slotColor(slot), LV_PART_INDICATOR);
    lv_bar_set_range(st->bar, 0, 100);

    lv_obj_t* b = Ui::button(scr, LV_SYMBOL_HOME " Stay in T-Boot", cancel);
    lv_group_focus_obj(b);
    const String update = UpdateScreen::hint();
    if (!update.isEmpty()) {
        lv_obj_t* u = lv_label_create(scr);
        lv_label_set_text_fmt(u, LV_SYMBOL_DOWNLOAD " %s", update.c_str());
        lv_obj_set_style_text_font(u, &lv_font_montserrat_12, 0);
        lv_obj_set_style_text_color(u, Theme::c().teal, 0);
    }

    st->timer = lv_timer_create(tick, 100, st);
    Ui::onDelete(scr, [st]() {
        lv_timer_delete(st->timer);
        delete st;
    });
    return scr;
}
}  // namespace AutoBootScreen
