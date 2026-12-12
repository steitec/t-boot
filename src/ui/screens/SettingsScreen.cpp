#include <Arduino.h>
#include <esp_ota_ops.h>
#include "Screens.h"
#include "app/PowerSave.h"
#include "app/Settings.h"
#include "config.h"
#include "hardware/Power.h"
#include "net/WiFiManager.h"
#include "storage/LittleFSManager.h"
#include "storage/SlotStorage.h"
#include "storage/SpiffsVault.h"
#include "ui/components/StatusBar.h"
#include "ui/Theme.h"
#include "ui/components/Widgets.h"

namespace {
const uint8_t kTimeouts[] = {3, 5, 10, 20};
const uint8_t kSleepMinutes[] = {0, 1, 5, 10};

struct State {
    lv_obj_t* wifiLabel;
    lv_obj_t* scanBtn;
    lv_timer_t* timer;
};

void updateWifi(State* st) {
    lv_obj_set_state(st->scanBtn, LV_STATE_DISABLED, !Settings::wifiOn);
    if (!Settings::wifiOn)
        lv_label_set_text(st->wifiLabel, LV_SYMBOL_CLOSE " Off");
    else if (WiFiManager::connected())
        lv_label_set_text_fmt(st->wifiLabel, LV_SYMBOL_WIFI " %s  (%s)", WiFiManager::ssid().c_str(), WiFiManager::ip().c_str());
    else
        lv_label_set_text(st->wifiLabel, LV_SYMBOL_CLOSE " Not connected");
}
void tick(lv_timer_t* t) { updateWifi(static_cast<State*>(lv_timer_get_user_data(t))); }

void askPassword(const WifiNetwork& n) {
    if (!n.secure) {
        WiFiManager::connect(n.ssid, "");
        return;
    }
    String ssid = n.ssid;
    Dialogs::textInput("Password for " + ssid, "Password", true, [ssid](const String& pw) { WiFiManager::connect(ssid, pw); });
}

void wifiCb(lv_event_t* e) {
    Settings::wifiOn = lv_obj_has_state(static_cast<lv_obj_t*>(lv_event_get_target(e)), LV_STATE_CHECKED);
    Settings::save();  // WiFiManager::loop() switches the radio
    updateWifi(static_cast<State*>(lv_event_get_user_data(e)));
}

void scanCb(lv_event_t*) {
    WiFiManager::startScan();
    lv_obj_t* busy = Dialogs::busy("Scanning WiFi...");
    lv_timer_create(
        [](lv_timer_t* t) {
            if (!WiFiManager::scanDone()) return;
            Dialogs::close(static_cast<lv_obj_t*>(lv_timer_get_user_data(t)));
            lv_timer_delete(t);
            auto nets = WiFiManager::scanResults();
            if (nets.empty()) {
                Dialogs::message("WiFi", "No networks found.");
                return;
            }
            std::vector<String> items;
            for (auto& n : nets) items.push_back(String(n.secure ? LV_SYMBOL_EYE_CLOSE " " : "") + n.ssid + "  (" + n.rssi + " dBm)");
            Dialogs::list("Select network", items, [nets](int i) {
                if (i >= 0) askPassword(nets[i]);
            });
        },
        300, busy);
}

void forgetCb(lv_event_t*) {
    Dialogs::choice("Forget WiFi?", "Stored credentials will be removed.", {"Forget", "Cancel"}, [](int i) {
        if (i == 0) WiFiManager::forget();
    });
}

void autobootCb(lv_event_t* e) {
    Settings::autoBoot = lv_obj_has_state(static_cast<lv_obj_t*>(lv_event_get_target(e)), LV_STATE_CHECKED);
    Settings::save();
}
void timeoutCb(lv_event_t* e) {
    Settings::autoBootSec = kTimeouts[lv_dropdown_get_selected(static_cast<lv_obj_t*>(lv_event_get_target(e)))];
    Settings::save();
}
void themeCb(lv_event_t* e) {
    Settings::darkTheme = lv_dropdown_get_selected(static_cast<lv_obj_t*>(lv_event_get_target(e))) == 0;
    Settings::save();
    UIManager::applyTheme();
    UIManager::show(ScreenId::Settings);
}
void kbLightCb(lv_event_t* e) {
    Settings::kbLight = static_cast<uint8_t>(lv_dropdown_get_selected(static_cast<lv_obj_t*>(lv_event_get_target(e))));
    Settings::save();
    PowerSave::applySettings();
}
void sleepCb(lv_event_t* e) {
    Settings::sleepMin = kSleepMinutes[lv_dropdown_get_selected(static_cast<lv_obj_t*>(lv_event_get_target(e)))];
    Settings::save();
    PowerSave::applySettings();
}
void formatCb(lv_event_t*) {
    Dialogs::choice("Format storage?", "Deletes ALL data of all slots, shared files, the catalog cache, the spiffs partition and its backups on the SD card.",
                    {"Format", "Cancel"}, [](int i) {
                        if (i != 0) return;
                        bool ok = LittleFSManager::format();
                        SlotStorage::ensureLayout();
                        SpiffsVault::reset();
                        Dialogs::message("Storage", ok ? "Storage formatted." : "Format failed.");
                    });
}
void updateCheckCb(lv_event_t* e) {
    Settings::updateCheck = lv_obj_has_state(static_cast<lv_obj_t*>(lv_event_get_target(e)), LV_STATE_CHECKED);
    Settings::save();
}
void checkNowCb(lv_event_t*) { UpdateScreen::checkNow(); }
void rebootCb(lv_event_t*) { esp_restart(); }

lv_obj_t* section(lv_obj_t* parent, const char* title, lv_color_t color) {
    lv_obj_t* l = lv_label_create(parent);
    lv_label_set_text(l, title);
    lv_obj_set_style_text_font(l, &lv_font_montserrat_16, 0);
    lv_obj_set_style_text_color(l, color, 0);
    lv_obj_set_style_pad_top(l, 4, 0);
    return l;
}

lv_obj_t* row(lv_obj_t* parent, const char* label) {
    lv_obj_t* r = lv_obj_create(parent);
    lv_obj_remove_style_all(r);
    lv_obj_set_size(r, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(r, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(r, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(r, 6, 0);
    if (label) {
        lv_obj_t* l = lv_label_create(r);
        lv_label_set_text(l, label);
    }
    return r;
}
}  // namespace

namespace SettingsScreen {
lv_obj_t* create() {
    lv_obj_t* scr = Ui::makeScreen();
    const Theme::Palette& p = Theme::c();
    Ui::header(scr, "Settings", ScreenId::Dashboard, p.muted);
    auto* st = new State{};

    section(scr, LV_SYMBOL_WIFI " WiFi", p.blue);
    lv_obj_t* r = row(scr, "WiFi on");
    lv_obj_t* wifiSw = lv_switch_create(r);
    if (Settings::wifiOn) lv_obj_add_state(wifiSw, LV_STATE_CHECKED);
    lv_obj_add_event_cb(wifiSw, wifiCb, LV_EVENT_VALUE_CHANGED, st);
    st->wifiLabel = lv_label_create(scr);
    r = row(scr, nullptr);
    st->scanBtn = Ui::button(r, LV_SYMBOL_REFRESH " Scan & connect", scanCb);
    Ui::button(r, LV_SYMBOL_TRASH " Forget", forgetCb);

    section(scr, LV_SYMBOL_POWER " Boot", p.sage);
    r = row(scr, "Auto-boot last slot");
    lv_obj_t* sw = lv_switch_create(r);
    if (Settings::autoBoot) lv_obj_add_state(sw, LV_STATE_CHECKED);
    lv_obj_add_event_cb(sw, autobootCb, LV_EVENT_VALUE_CHANGED, nullptr);

    r = row(scr, "Auto-boot timeout");
    lv_obj_t* dd = lv_dropdown_create(r);
    lv_dropdown_set_options(dd, "3 s\n5 s\n10 s\n20 s");
    lv_obj_set_width(dd, 90);
    for (uint32_t i = 0; i < sizeof(kTimeouts); ++i)
        if (kTimeouts[i] == Settings::autoBootSec) lv_dropdown_set_selected(dd, i);
    lv_obj_add_event_cb(dd, timeoutCb, LV_EVENT_VALUE_CHANGED, nullptr);

    section(scr, LV_SYMBOL_IMAGE " Display", p.violet);
    r = row(scr, "Theme");
    dd = lv_dropdown_create(r);
    lv_dropdown_set_options(dd, "Dark\nLight");
    lv_obj_set_width(dd, 90);
    lv_dropdown_set_selected(dd, Settings::darkTheme ? 0 : 1);
    lv_obj_add_event_cb(dd, themeCb, LV_EVENT_VALUE_CHANGED, nullptr);

    // Keyboard light and sleep need the T-Keyboard firmware; with the original firmware they are hidden.
    if (PowerSave::tkeyboard()) {
        r = row(scr, "Keyboard light");
        dd = lv_dropdown_create(r);
        lv_dropdown_set_options(dd, "Off\nLow\nMedium\nHigh");
        lv_obj_set_width(dd, 90);
        lv_dropdown_set_selected(dd, Settings::kbLight);
        lv_obj_add_event_cb(dd, kbLightCb, LV_EVENT_VALUE_CHANGED, nullptr);

        section(scr, LV_SYMBOL_BATTERY_FULL " Power", p.blue);
        r = row(scr, "Sleep after");
        dd = lv_dropdown_create(r);
        lv_dropdown_set_options(dd, "Off\n1 min\n5 min\n10 min");
        lv_obj_set_width(dd, 90);
        for (uint32_t i = 0; i < sizeof(kSleepMinutes); ++i)
            if (kSleepMinutes[i] == Settings::sleepMin) lv_dropdown_set_selected(dd, i);
        lv_obj_add_event_cb(dd, sleepCb, LV_EVENT_VALUE_CHANGED, nullptr);
    }

    section(scr, LV_SYMBOL_DRIVE " Storage", p.amber);
    lv_obj_t* fs = lv_label_create(scr);
    lv_label_set_text_fmt(fs, "LittleFS: %s used of %s", Ui::formatBytes(LittleFSManager::usedBytes()).c_str(),
                          Ui::formatBytes(LittleFSManager::totalBytes()).c_str());
    r = row(scr, nullptr);
    Ui::button(r, LV_SYMBOL_WARNING " Format storage", formatCb);

    section(scr, LV_SYMBOL_HOME " About", p.teal);
    lv_obj_t* about = lv_label_create(scr);
    lv_obj_set_style_text_font(about, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(about, p.muted, 0);
    const esp_partition_t* running = esp_ota_get_running_partition();
    const uint32_t pinMv = Power::pinMv();  // battery voltage for calibration, see BAT_DIVIDER
    lv_label_set_text_fmt(about, "%s %s\nRunning from: %s\nHeap free: %u KB   PSRAM free: %u KB\nBattery: %u mV (ADC pin %u mV)",
                          TBOOT_NAME, TBOOT_VERSION, running ? running->label : "?",
                          static_cast<unsigned>(ESP.getFreeHeap() / 1024),
                          static_cast<unsigned>(ESP.getFreePsram() / 1024),
                          static_cast<unsigned>(pinMv * BAT_DIVIDER), static_cast<unsigned>(pinMv));
    r = row(scr, "Check for updates");
    sw = lv_switch_create(r);
    if (Settings::updateCheck) lv_obj_add_state(sw, LV_STATE_CHECKED);
    lv_obj_add_event_cb(sw, updateCheckCb, LV_EVENT_VALUE_CHANGED, nullptr);
    r = row(scr, nullptr);
    Ui::button(r, LV_SYMBOL_DOWNLOAD " Check now", checkNowCb);
    Ui::button(r, LV_SYMBOL_REFRESH " Reboot", rebootCb);

    updateWifi(st);
    st->timer = lv_timer_create(tick, 1000, st);
    Ui::onDelete(scr, [st]() {
        lv_timer_delete(st->timer);
        delete st;
    });
    lv_group_focus_obj(Settings::wifiOn ? st->scanBtn : wifiSw);
    return scr;
}
}  // namespace SettingsScreen
