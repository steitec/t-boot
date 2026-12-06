#include <Arduino.h>
#include <SD.h>
#include <SdPathRules.h>
#include <algorithm>
#include <functional>
#include "Screens.h"
#include "config.h"
#include "hardware/Display.h"
#include "storage/SdCard.h"
#include "ui/Theme.h"
#include "ui/components/Widgets.h"

namespace {
constexpr size_t kMaxEntries = 200;  // more list buttons would exhaust the LVGL heap

String cwd = "/";
String clip;  // path picked with "Move", empty = nothing picked

struct Entry {
    String name;
    bool dir;
    uint32_t size;
};
std::vector<Entry> entries;
size_t hiddenCount = 0;  // entries beyond kMaxEntries

String join(const String& dir, const String& name) { return dir.endsWith("/") ? dir + name : dir + "/" + name; }
std::string str(const String& s) { return std::string(s.c_str()); }
bool isBin(const Entry& en) { return !en.dir && en.name.endsWith(".bin"); }

void readDir() {
    entries.clear();
    hiddenCount = 0;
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
        if (entries.size() >= kMaxEntries) {
            ++hiddenCount;
            continue;
        }
        entries.push_back({n, f.isDirectory(), static_cast<uint32_t>(f.size())});
    }
    std::sort(entries.begin(), entries.end(), [](const Entry& a, const Entry& b) {
        if (a.dir != b.dir) return a.dir;
        return a.name.compareTo(b.name) < 0;
    });
}

void reload() { UIManager::show(ScreenId::FileBrowser); }

// Runs `fn` once from the LVGL timer loop, i.e. after the current dialog
// callback has returned and the dialog is gone.
void later(std::function<void()> fn) {
    auto* f = new std::function<void()>(std::move(fn));
    lv_timer_t* t = lv_timer_create(
        [](lv_timer_t* t) {
            auto* f = static_cast<std::function<void()>*>(lv_timer_get_user_data(t));
            lv_timer_delete(t);
            (*f)();
            delete f;
        },
        10, f);
    lv_timer_set_repeat_count(t, 1);
}

void install(const Entry& en, const String& path) {
    FirmwareInstaller::Job job;
    job.source = FirmwareInstaller::Source::SdCard;
    job.location = path;
    String base = en.name;
    base.replace(".bin", "");
    job.name = base;
    InstallScreen::chooseSlotAndStart(job);
}

void runDelete(const String& path) {
    lv_obj_t* busy = Dialogs::busy("Deleting...");
    lv_refr_now(nullptr);
    String error;
    const bool ok = SdCard::removeTree(path, [busy](uint32_t n) {
        Dialogs::busyText(busy, String("Deleting... ") + n);
        delay(1);
        return true;
    }, error);
    Dialogs::close(busy);
    reload();
    if (!ok) Dialogs::message("Delete failed", error);
}

void askDelete(const String& path, bool dir) {
    const String text = "Delete " + path + (dir ? " and everything in it?" : "?");
    Dialogs::choice("Delete", text, {"Cancel", "Delete"}, [path](int i) {
        if (i == 1) later([path] { runDelete(path); });
    });
}

void openMenu(const Entry& en) {
    const String path = join(cwd, en.name);
    // Nothing below /tboot may be touched, not even "installed": the slot
    // backups there are data images, not firmware.
    if (sdpath::isProtected(str(path))) {
        Dialogs::message("Protected", "T-Boot backups cannot be changed.");
        return;
    }
    std::vector<String> items;
    std::vector<int> actions;  // 0 install, 1 move, 2 delete
    if (isBin(en)) { items.push_back(LV_SYMBOL_DOWNLOAD " Install"); actions.push_back(0); }
    items.push_back(LV_SYMBOL_SHUFFLE " Move"); actions.push_back(1);
    items.push_back(LV_SYMBOL_TRASH " Delete"); actions.push_back(2);
    const Entry copy = en;
    Dialogs::list(en.name, items, [copy, path, actions](int i) {
        if (i < 0) return;
        switch (actions[i]) {
        case 0: later([copy, path] { install(copy, path); }); break;
        case 1: clip = path; later(reload); break;
        case 2: later([path, copy] { askDelete(path, copy.dir); }); break;
        }
    });
}

int indexOf(lv_event_t* e) { return static_cast<int>(reinterpret_cast<intptr_t>(lv_event_get_user_data(e))); }

void entryClicked(lv_event_t* e) {
    const int i = indexOf(e);
    if (i < 0) {  // ".."
        int slash = cwd.lastIndexOf('/');
        cwd = slash > 0 ? cwd.substring(0, slash) : "/";
        reload();
        return;
    }
    const Entry& en = entries[i];
    if (en.dir) {
        cwd = join(cwd, en.name);
        reload();
        return;
    }
    openMenu(en);
}

void entryLongPressed(lv_event_t* e) {
    // The release of the held key would otherwise click the menu's first item.
    lv_indev_wait_release(lv_indev_active());
    const int i = indexOf(e);
    if (i >= 0) openMenu(entries[i]);
}

void pasteCb(lv_event_t*) {
    String error;
    const bool ok = SdCard::move(clip, cwd, error);
    clip = "";
    reload();
    if (!ok) Dialogs::message("Move failed", error);
}

void cancelMoveCb(lv_event_t*) {
    clip = "";
    reload();
}

void retryCb(lv_event_t*) {
    SdCard::invalidate();
    reload();
}
}  // namespace

namespace FileBrowserScreen {
lv_obj_t* create() {
    lv_obj_t* scr = Ui::makeScreen();
    lv_obj_t* hdr = Ui::header(scr, "SD Card", ScreenId::Dashboard, Theme::c().amber);

    if (!SdCard::mount()) {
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
    lv_obj_set_style_text_color(path, Theme::c().muted, 0);
    lv_label_set_text(path, cwd.c_str());

    lv_obj_t* first = nullptr;
    if (!clip.isEmpty()) {
        const String name = String(sdpath::baseName(str(clip)).c_str());
        const sdpath::Verdict v = sdpath::checkMove(str(clip), str(cwd));
        lv_obj_t* row = lv_obj_create(scr);
        lv_obj_remove_style_all(row);
        lv_obj_set_size(row, LV_PCT(100), LV_SIZE_CONTENT);
        lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW_WRAP);
        lv_obj_set_style_pad_row(row, 4, 0);
        lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_column(row, 6, 0);
        if (v == sdpath::Verdict::Ok) {
            first = Ui::button(row, (LV_SYMBOL_PASTE " Paste " + name + " here").c_str(), pasteCb);
        } else {
            lv_obj_t* l = lv_label_create(row);
            lv_obj_set_style_text_color(l, Theme::c().muted, 0);
            lv_label_set_text(l, (name + ": " + sdpath::message(v)).c_str());
        }
        lv_obj_t* cancel = Ui::button(row, LV_SYMBOL_CLOSE " Cancel move", cancelMoveCb);
        if (!first) first = cancel;
    }

    lv_obj_t* list = lv_list_create(scr);
    lv_obj_set_width(list, LV_PCT(100));
    lv_obj_set_flex_grow(list, 1);

    lv_obj_t* firstEntry = nullptr;
    if (cwd != "/") {
        firstEntry = lv_list_add_button(list, LV_SYMBOL_UP, "..");
        lv_obj_add_event_cb(firstEntry, entryClicked, LV_EVENT_SHORT_CLICKED, reinterpret_cast<void*>(static_cast<intptr_t>(-1)));
    }
    for (size_t i = 0; i < entries.size(); ++i) {
        const Entry& en = entries[i];
        String text = en.name;
        if (!en.dir) text += "  (" + Ui::formatBytes(en.size) + ")";
        const char* icon = en.dir ? LV_SYMBOL_DIRECTORY : isBin(en) ? LV_SYMBOL_DOWNLOAD : LV_SYMBOL_FILE;
        lv_obj_t* b = lv_list_add_button(list, icon, text.c_str());
        void* user = reinterpret_cast<void*>(static_cast<intptr_t>(i));
        lv_obj_add_event_cb(b, entryClicked, LV_EVENT_SHORT_CLICKED, user);
        lv_obj_add_event_cb(b, entryLongPressed, LV_EVENT_LONG_PRESSED, user);
        if (!firstEntry) firstEntry = b;
    }
    if (entries.empty()) lv_list_add_text(list, "Empty folder");
    if (hiddenCount) lv_list_add_text(list, (String("... and ") + hiddenCount + " more").c_str());
    if (!first) first = firstEntry;
    if (first) lv_group_focus_obj(first);
    return scr;
}
}  // namespace FileBrowserScreen
