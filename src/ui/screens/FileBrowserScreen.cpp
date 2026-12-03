#include <Arduino.h>
#include <SD.h>
#include <algorithm>
#include "Screens.h"
#include "config.h"
#include "hardware/Display.h"
#include "ui/components/Widgets.h"

namespace {
String cwd = "/";
bool sdReady = false;

struct Entry {
    String name;
    bool dir;
    uint32_t size;
};
std::vector<Entry> entries;

bool mountSd() {
    SpiBus::Guard g;
    if (sdReady && SD.cardType() != CARD_NONE) return true;
    SD.end();
    sdReady = SD.begin(PIN_SD_CS, Display::spi(), 10000000);
    return sdReady;
}

String join(const String& dir, const String& name) { return dir.endsWith("/") ? dir + name : dir + "/" + name; }

void readDir() {
    entries.clear();
    SpiBus::Guard g;
    File d = SD.open(cwd);
    if (!d || !d.isDirectory()) {
        cwd = "/";
        d = SD.open(cwd);
        if (!d) return;
    }
    for (File f = d.openNextFile(); f; f = d.openNextFile()) {
        String n = f.name();
        int slash = n.lastIndexOf('/');
        if (slash >= 0) n = n.substring(slash + 1);
        if (n.startsWith(".")) continue;
        entries.push_back({n, f.isDirectory(), static_cast<uint32_t>(f.size())});
    }
    std::sort(entries.begin(), entries.end(), [](const Entry& a, const Entry& b) {
        if (a.dir != b.dir) return a.dir;
        return a.name.compareTo(b.name) < 0;
    });
}

void entryCb(lv_event_t* e) {
    int i = static_cast<int>(reinterpret_cast<intptr_t>(lv_event_get_user_data(e)));
    if (i < 0) {  // ".."
        int slash = cwd.lastIndexOf('/');
        cwd = slash > 0 ? cwd.substring(0, slash) : "/";
        UIManager::show(ScreenId::FileBrowser);
        return;
    }
    const Entry& en = entries[i];
    if (en.dir) {
        cwd = join(cwd, en.name);
        UIManager::show(ScreenId::FileBrowser);
        return;
    }
    FirmwareInstaller::Job job;
    job.source = FirmwareInstaller::Source::SdCard;
    job.location = join(cwd, en.name);
    String base = en.name;
    base.replace(".bin", "");
    job.name = base;
    InstallScreen::chooseSlotAndStart(job);
}

void retryCb(lv_event_t*) {
    sdReady = false;
    UIManager::show(ScreenId::FileBrowser);
}
}  // namespace

namespace FileBrowserScreen {
lv_obj_t* create() {
    lv_obj_t* scr = Ui::makeScreen();
    lv_obj_t* hdr = Ui::header(scr, "SD Card");

    if (!mountSd()) {
        lv_obj_t* l = lv_label_create(scr);
        lv_label_set_text(l, LV_SYMBOL_WARNING " No SD card found.");
        lv_obj_t* b = Ui::button(scr, LV_SYMBOL_REFRESH " Retry", retryCb);
        lv_group_focus_obj(b);
        return scr;
    }
    readDir();

    lv_obj_t* path = lv_label_create(hdr);
    lv_label_set_long_mode(path, LV_LABEL_LONG_DOT);
    lv_obj_set_flex_grow(path, 1);
    lv_obj_set_style_text_font(path, &lv_font_montserrat_12, 0);
    lv_label_set_text(path, cwd.c_str());

    lv_obj_t* list = lv_list_create(scr);
    lv_obj_set_width(list, LV_PCT(100));
    lv_obj_set_flex_grow(list, 1);

    lv_obj_t* first = nullptr;
    if (cwd != "/") {
        first = lv_list_add_button(list, LV_SYMBOL_UP, "..");
        lv_obj_add_event_cb(first, entryCb, LV_EVENT_CLICKED, reinterpret_cast<void*>(static_cast<intptr_t>(-1)));
    }
    int bins = 0;
    for (size_t i = 0; i < entries.size(); ++i) {
        const Entry& en = entries[i];
        bool isBin = !en.dir && en.name.endsWith(".bin");
        if (!en.dir && !isBin) continue;  // only folders and firmware images
        String text = en.name;
        if (isBin) text += "  (" + Ui::formatBytes(en.size) + ")";
        lv_obj_t* b = lv_list_add_button(list, en.dir ? LV_SYMBOL_DIRECTORY : LV_SYMBOL_FILE, text.c_str());
        lv_obj_add_event_cb(b, entryCb, LV_EVENT_CLICKED, reinterpret_cast<void*>(static_cast<intptr_t>(i)));
        if (!first) first = b;
        bins += isBin;
    }
    if (entries.empty()) lv_list_add_text(list, "Empty folder");
    else if (!bins) lv_list_add_text(list, "No .bin firmware files here");
    if (first) lv_group_focus_obj(first);
    return scr;
}
}  // namespace FileBrowserScreen
