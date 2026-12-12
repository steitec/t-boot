#include <Arduino.h>
#include "Screens.h"
#include "app/PowerSave.h"
#include "app/SelfState.h"
#include "app/Settings.h"
#include "config.h"
#include "installer/SelfUpdater.h"
#include "net/UpdateCheck.h"
#include "net/WiFiManager.h"
#include "ui/Theme.h"
#include "ui/components/Widgets.h"

namespace {
constexpr size_t kMaxNotes = 240;  // what fits into the dialog

bool dismissed = false;  // "Later": no hint until the next start

struct State {
    lv_obj_t* bar;
    lv_obj_t* bytes;
    lv_obj_t* msg;
    lv_obj_t* back;
    lv_timer_t* timer;
    bool holding = true;  // no sleep
};

void needUsb(const String& why) {
    Dialogs::choice("Update over USB", why + "\nConnect the T-Deck to a PC, open\n" WEB_FLASHER_URL "\nand choose \"Update\". Your data is kept.",
                    {"OK"}, [](int) { dismissed = true; });
}

String notes() {
    String n = UpdateCheck::info().notes.c_str();
    if (n.length() <= kMaxNotes) return n;
    const int end = n.lastIndexOf('\n', kMaxNotes);
    return n.substring(0, end > 0 ? end : kMaxNotes) + "\n...";
}

void install() {
    if (!WiFiManager::connected()) {
        Dialogs::message("No WiFi", Settings::wifiOn ? "WiFi is not connected. Try again in a moment or check Settings."
                                                     : "WiFi is off. Turn it on in Settings.");
        return;
    }
    if (!SelfUpdater::start(UpdateCheck::info())) {
        Dialogs::message("Update", "The update cannot be installed now. Restart T-Boot and try again.");
        return;
    }
    UIManager::show(ScreenId::Update);
}

void tick(lv_timer_t* t) {
    auto* st = static_cast<State*>(lv_timer_get_user_data(t));
    const uint32_t done = SelfUpdater::bytesDone();
    const uint32_t total = SelfUpdater::bytesTotal();
    const int percent = total ? static_cast<int>(static_cast<uint64_t>(done) * 100 / total) : 0;
    lv_bar_set_value(st->bar, percent, LV_ANIM_OFF);
    lv_label_set_text_fmt(st->bytes, "%d %%   %s / %s", percent, Ui::formatBytes(done).c_str(), Ui::formatBytes(total).c_str());
    lv_label_set_text(st->msg, SelfUpdater::message().c_str());

    const auto state = SelfUpdater::state();
    if (state == SelfUpdater::State::Ready) {
        lv_label_set_text(st->msg, "Restarting...");
        lv_refr_now(nullptr);
        SelfUpdater::restart();  // returns only if it failed, the next tick shows why
    } else if (state == SelfUpdater::State::Error && st->holding) {
        st->holding = false;
        PowerSave::holdAwake(false);
        lv_label_set_text_fmt(st->msg, "%s\nStill on %s.", SelfUpdater::message().c_str(), TBOOT_VERSION);
        lv_obj_set_style_text_color(st->msg, Theme::error(), 0);
        lv_obj_remove_flag(st->back, LV_OBJ_FLAG_HIDDEN);
        lv_group_focus_obj(st->back);
        lv_timer_pause(t);
    }
}
}  // namespace

namespace UpdateScreen {
String hint() {
    if (dismissed) return "";
    if (!SelfState::layoutOk()) return "Update over USB needed";
    if (!Settings::updateCheck || !UpdateCheck::available()) return "";
    return String("Update ") + UpdateCheck::info().version.c_str() + " available";
}

void open() {
    if (!SelfState::layoutOk()) {
        needUsb("This version needs a new memory layout.");
        return;
    }
    if (!UpdateCheck::available()) return;
    const String version = UpdateCheck::info().version.c_str();
    if (UpdateCheck::needsUsb()) {
        needUsb("T-Boot " + version + " needs a new memory layout.");
        return;
    }
    Dialogs::choice("Update T-Boot?", String(TBOOT_VERSION) + " -> " + version + "\n" + notes(), {"Update", "Later"}, [](int i) {
        if (i == 0) install();
        else dismissed = true;
    });
}

void checkNow() {
    if (!SelfState::layoutOk()) {
        open();
        return;
    }
    if (!UpdateCheck::start(true)) {
        Dialogs::message("Check for updates", "WiFi is not connected.");
        return;
    }
    lv_timer_create(
        [](lv_timer_t* t) {
            if (UpdateCheck::busy()) return;
            Dialogs::close(static_cast<lv_obj_t*>(lv_timer_get_user_data(t)));
            lv_timer_delete(t);
            if (UpdateCheck::state() == UpdateCheck::State::Failed)
                Dialogs::message("Check failed", UpdateCheck::error());
            else if (UpdateCheck::available())
                open();
            else
                Dialogs::message("No update", "T-Boot " TBOOT_VERSION " is up to date.");
        },
        200, Dialogs::busy("Checking for updates..."));
}

void showOutcome() {
    if (!UpdateCheck::installed().isEmpty())
        Dialogs::message("T-Boot updated", "Updated to " + UpdateCheck::installed() + ".");
    else if (!UpdateCheck::failed().isEmpty())
        Dialogs::message("Update failed", "Update to " + UpdateCheck::failed() + " failed, still on " TBOOT_VERSION ".");
    UpdateCheck::clearOutcome();
}

lv_obj_t* create() {
    lv_obj_t* scr = Ui::makeScreen();
    lv_obj_set_flex_align(scr, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    const Theme::Palette& p = Theme::c();
    lv_obj_t* title = lv_label_create(scr);
    lv_label_set_text(title, LV_SYMBOL_DOWNLOAD " Updating T-Boot");
    lv_obj_set_style_text_font(title, &lv_font_montserrat_20, 0);
    lv_obj_set_style_text_color(title, p.teal, 0);

    auto* st = new State{};
    st->bar = lv_bar_create(scr);
    lv_obj_set_size(st->bar, 260, 10);
    lv_obj_set_style_bg_color(st->bar, p.teal, LV_PART_INDICATOR);
    lv_bar_set_range(st->bar, 0, 100);
    st->bytes = lv_label_create(scr);
    st->msg = lv_label_create(scr);
    lv_label_set_long_mode(st->msg, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(st->msg, 280);
    lv_obj_set_style_text_align(st->msg, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_t* safe = lv_label_create(scr);
    lv_label_set_text(safe, "Your firmwares are not changed.");
    lv_obj_set_style_text_font(safe, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(safe, p.muted, 0);
    st->back = Ui::button(scr, LV_SYMBOL_HOME " Dashboard", [](lv_event_t*) {
        SelfUpdater::reset();
        UIManager::show(ScreenId::Dashboard);
    });
    lv_obj_add_flag(st->back, LV_OBJ_FLAG_HIDDEN);

    PowerSave::holdAwake(true);
    st->timer = lv_timer_create(tick, 200, st);
    tick(st->timer);
    Ui::onDelete(scr, [st]() {
        if (st->holding) PowerSave::holdAwake(false);
        lv_timer_delete(st->timer);
        delete st;
    });
    return scr;
}
}  // namespace UpdateScreen
