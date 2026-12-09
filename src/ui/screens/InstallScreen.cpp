#include <Arduino.h>
#include "Screens.h"
#include "app/BootManager.h"
#include "app/PowerSave.h"
#include "config.h"
#include "installer/FirmwareInstaller.h"
#include "ui/Theme.h"
#include "ui/components/Widgets.h"

namespace {
struct State {
    lv_obj_t* bar;
    lv_obj_t* bytes;
    lv_obj_t* msg;
    lv_obj_t* buttons;
    lv_timer_t* timer;
    bool finished = false;  // also: the sleep hold was released
};

void toDashboard(lv_event_t*) {
    FirmwareInstaller::reset();
    UIManager::show(ScreenId::Dashboard);
}
void startNow(lv_event_t*) {
    int slot = FirmwareInstaller::slot();
    FirmwareInstaller::reset();
    DashboardScreen::launchSlot(slot);
}

void tick(lv_timer_t* t) {
    auto* st = static_cast<State*>(lv_timer_get_user_data(t));
    const uint32_t done = FirmwareInstaller::bytesDone();
    const uint32_t total = FirmwareInstaller::bytesTotal();
    if (total) {
        lv_bar_set_value(st->bar, static_cast<int32_t>(static_cast<uint64_t>(done) * 100 / total), LV_ANIM_OFF);
        lv_label_set_text_fmt(st->bytes, "%s / %s", Ui::formatBytes(done).c_str(), Ui::formatBytes(total).c_str());
    } else {
        lv_label_set_text(st->bytes, Ui::formatBytes(done).c_str());
    }
    lv_label_set_text(st->msg, FirmwareInstaller::message().c_str());

    auto state = FirmwareInstaller::state();
    if (st->finished || state == FirmwareInstaller::State::Running) return;
    st->finished = true;
    PowerSave::holdAwake(false);  // installed or failed: the T-Deck may sleep again
    lv_obj_remove_flag(st->buttons, LV_OBJ_FLAG_HIDDEN);
    if (state == FirmwareInstaller::State::Done) {
        BootManager::identifyFromCatalog(false);
        lv_bar_set_value(st->bar, 100, LV_ANIM_OFF);
        lv_obj_set_style_text_color(st->msg, Theme::ok(), 0);
        lv_obj_t* b = Ui::button(st->buttons, LV_SYMBOL_PLAY " Start now", startNow);
        Theme::primaryButton(b, Theme::slotColor(FirmwareInstaller::slot()));
        lv_group_focus_obj(b);
    } else {
        lv_obj_set_style_text_color(st->msg, Theme::error(), 0);
    }
    lv_obj_t* back = Ui::button(st->buttons, LV_SYMBOL_HOME " Dashboard", toDashboard);
    if (state != FirmwareInstaller::State::Done) lv_group_focus_obj(back);
}
}  // namespace

namespace InstallScreen {
lv_obj_t* create() {
    lv_obj_t* scr = Ui::makeScreen();
    lv_obj_set_flex_align(scr, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_t* title = lv_label_create(scr);
    lv_label_set_text_fmt(title, LV_SYMBOL_DOWNLOAD " Installing to slot %d", FirmwareInstaller::slot() + 1);
    lv_obj_set_style_text_font(title, &lv_font_montserrat_20, 0);
    lv_obj_set_style_text_color(title, Theme::slotColor(FirmwareInstaller::slot()), 0);

    auto* st = new State{};
    st->bar = lv_bar_create(scr);
    lv_obj_set_size(st->bar, 260, 10);
    lv_obj_set_style_bg_color(st->bar, Theme::slotColor(FirmwareInstaller::slot()), LV_PART_INDICATOR);
    lv_bar_set_range(st->bar, 0, 100);
    st->bytes = lv_label_create(scr);
    st->msg = lv_label_create(scr);
    lv_label_set_long_mode(st->msg, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(st->msg, 280);
    lv_obj_set_style_text_align(st->msg, LV_TEXT_ALIGN_CENTER, 0);

    st->buttons = lv_obj_create(scr);
    lv_obj_remove_style_all(st->buttons);
    lv_obj_set_size(st->buttons, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(st->buttons, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(st->buttons, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_add_flag(st->buttons, LV_OBJ_FLAG_HIDDEN);

    PowerSave::holdAwake(true);  // no sleep while installing
    st->timer = lv_timer_create(tick, 200, st);
    Ui::onDelete(scr, [st]() {
        if (!st->finished) PowerSave::holdAwake(false);
        lv_timer_delete(st->timer);
        delete st;
    });
    return scr;
}
}  // namespace InstallScreen

namespace InstallScreen {
void startJob(const FirmwareInstaller::Job& job) {
    auto go = [job]() {
        if (!FirmwareInstaller::start(job)) {
            Dialogs::message("Busy", "Another installation is still running.");
            return;
        }
        UIManager::show(ScreenId::Install);
    };
    SlotInfo s = BootManager::info(job.slot);
    if (s.valid) {
        Dialogs::choice("Overwrite?", String("Slot ") + (job.slot + 1) + " contains " + s.name + " " + s.version +
                                          ".\nIts data folder is kept.",
                        {"Overwrite", "Cancel"}, [go](int i) {
                            if (i == 0) go();
                        });
    } else {
        go();
    }
}

void chooseSlotAndStart(const FirmwareInstaller::Job& job) {
    std::vector<String> items;
    for (int i = 0; i < SLOT_COUNT; ++i) {
        SlotInfo s = BootManager::info(i);
        items.push_back(String("Slot ") + (i + 1) + ": " + (s.valid ? s.name + " " + s.version : String("(empty)")));
    }
    Dialogs::list("Install into slot", items, [job](int i) {
        if (i < 0) return;
        FirmwareInstaller::Job j = job;
        j.slot = i;
        startJob(j);
    });
}
}  // namespace InstallScreen
