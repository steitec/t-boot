#include <Arduino.h>
#include "Screens.h"
#include "app/BootManager.h"
#include "config.h"
#include "net/CatalogClient.h"
#include "storage/SlotStorage.h"
#include "ui/components/Widgets.h"

namespace {
intptr_t asPtr(int i) { return static_cast<intptr_t>(i); }
int slotOf(lv_event_t* e) { return static_cast<int>(reinterpret_cast<intptr_t>(lv_event_get_user_data(e))); }

void showInfo(int slot) {
    SlotInfo s = BootManager::info(slot);
    String t;
    t += "Name: " + s.name + "\n";
    t += "Version: " + s.version + "\n";
    t += "Flash: " + Ui::formatBytes(s.imageSize) + " / " + Ui::formatBytes(s.slotSize) + "\n";
    t += "Data (" + SlotStorage::slotDir(slot) + "): " + Ui::formatBytes(SlotStorage::slotDataBytes(slot)) + "\n";
    char addr[16];
    snprintf(addr, sizeof(addr), "0x%06X", static_cast<unsigned>(s.part ? s.part->address : 0));
    t += String("Partition: ota_") + slot + " @ " + addr;
    if (!s.catalogId.isEmpty()) t += "\nCatalog id: " + s.catalogId;
    Dialogs::message(String("Slot ") + (slot + 1), t);
}

void confirmDelete(int slot) {
    Dialogs::choice(String("Delete slot ") + (slot + 1) + "?", "Remove the firmware. Optionally also its private data.",
                    {"App", "App+Data", "Cancel"}, [slot](int i) {
                        if (i == 0 || i == 1) {
                            BootManager::erase(slot, i == 1);
                            UIManager::show(ScreenId::Dashboard);
                        }
                    });
}

void contextMenu(int slot) {
    SlotInfo s = BootManager::info(slot);
    if (!s.valid) {
        UIManager::show(ScreenId::Catalog);
        return;
    }
    Dialogs::choice(s.name, String("Slot ") + (slot + 1) + "  v" + s.version, {"Start", "Update", "Delete", "Info"},
                    [slot, s](int i) {
                        switch (i) {
                            case 0: DashboardScreen::launchSlot(slot); break;
                            case 1: {
                                const auto& all = CatalogClient::entries();
                                for (size_t k = 0; k < all.size(); ++k) {
                                    if (!s.catalogId.isEmpty() && all[k].id == s.catalogId) {
                                        UIManager::show(ScreenId::CatalogDetail, static_cast<int>(k));
                                        return;
                                    }
                                }
                                Dialogs::message("Update", "No catalog entry for this firmware.\nInstall a new version via catalog or SD card.");
                                break;
                            }
                            case 2: confirmDelete(slot); break;
                            case 3: showInfo(slot); break;
                        }
                    });
}

void tileClicked(lv_event_t* e) {
    int slot = slotOf(e);
    if (BootManager::info(slot).valid) DashboardScreen::launchSlot(slot);
    else UIManager::show(ScreenId::Catalog);
}
void tileLongPressed(lv_event_t* e) { contextMenu(slotOf(e)); }

lv_obj_t* makeTile(lv_obj_t* parent, int slot) {
    SlotInfo s = BootManager::info(slot);
    lv_obj_t* tile = lv_button_create(parent);
    lv_obj_set_size(tile, 96, 116);
    lv_obj_set_flex_flow(tile, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(tile, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_all(tile, 4, 0);
    lv_obj_set_style_pad_row(tile, 3, 0);
    if (!s.valid) lv_obj_set_style_bg_opa(tile, LV_OPA_30, 0);

    lv_obj_t* icon = lv_label_create(tile);
    lv_label_set_text(icon, s.valid ? LV_SYMBOL_PLAY : LV_SYMBOL_PLUS);
    lv_obj_set_style_text_font(icon, &lv_font_montserrat_28, 0);

    lv_obj_t* name = lv_label_create(tile);
    lv_label_set_long_mode(name, LV_LABEL_LONG_DOT);
    lv_obj_set_width(name, 88);
    lv_obj_set_style_text_align(name, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(name, s.valid ? s.name.c_str() : "Empty");

    lv_obj_t* ver = lv_label_create(tile);
    lv_label_set_long_mode(ver, LV_LABEL_LONG_DOT);
    lv_obj_set_width(ver, 88);
    lv_obj_set_style_text_align(ver, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_font(ver, &lv_font_montserrat_12, 0);
    String v = String("Slot ") + (slot + 1);
    if (s.valid && !s.version.isEmpty()) v += " - " + s.version;
    lv_label_set_text(ver, v.c_str());

    void* user = reinterpret_cast<void*>(asPtr(slot));
    lv_obj_add_event_cb(tile, tileClicked, LV_EVENT_SHORT_CLICKED, user);
    lv_obj_add_event_cb(tile, tileLongPressed, LV_EVENT_LONG_PRESSED, user);
    return tile;
}

void navCb(lv_event_t* e) {
    UIManager::show(static_cast<ScreenId>(reinterpret_cast<intptr_t>(lv_event_get_user_data(e))));
}
}  // namespace

namespace DashboardScreen {
lv_obj_t* create() {
    lv_obj_t* scr = Ui::makeScreen();
    lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t* tiles = lv_obj_create(scr);
    lv_obj_remove_style_all(tiles);
    lv_obj_set_size(tiles, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(tiles, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(tiles, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_ver(tiles, 6, 0);
    lv_obj_t* first = nullptr;
    for (int i = 0; i < SLOT_COUNT; ++i) {
        lv_obj_t* t = makeTile(tiles, i);
        if (!first) first = t;
    }

    lv_obj_t* hint = lv_label_create(scr);
    lv_obj_set_style_text_font(hint, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_opa(hint, LV_OPA_60, 0);
    lv_label_set_text(hint, "Tap/click: start   -   long press: menu");
    lv_obj_set_style_align(hint, LV_ALIGN_CENTER, 0);

    lv_obj_t* nav = lv_obj_create(scr);
    lv_obj_remove_style_all(nav);
    lv_obj_set_size(nav, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(nav, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(nav, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    struct Item { const char* text; ScreenId id; };
    const Item items[] = {
        {LV_SYMBOL_DOWNLOAD " Catalog", ScreenId::Catalog},
        {LV_SYMBOL_SD_CARD " SD", ScreenId::FileBrowser},
        {LV_SYMBOL_LIST " Slots", ScreenId::SlotManager},
        {LV_SYMBOL_SETTINGS, ScreenId::Settings},
    };
    for (const auto& it : items) {
        lv_obj_t* b = Ui::button(nav, it.text, navCb, reinterpret_cast<void*>(static_cast<intptr_t>(it.id)));
        lv_obj_set_height(b, 34);
        lv_obj_set_style_pad_hor(b, 8, 0);
    }
    if (first) lv_group_focus_obj(first);
    return scr;
}

void launchSlot(int slot) {
    SlotInfo s = BootManager::info(slot);
    Dialogs::busy(String("Starting ") + s.name + "...");
    // Give LVGL a moment to draw the overlay before restarting.
    lv_timer_t* t = lv_timer_create(
        [](lv_timer_t* t) {
            int sl = static_cast<int>(reinterpret_cast<intptr_t>(lv_timer_get_user_data(t)));
            String err;
            if (!BootManager::launch(sl, err)) {
                UIManager::show(ScreenId::Dashboard);
                Dialogs::message("Start failed", err);
            }
        },
        300, reinterpret_cast<void*>(asPtr(slot)));
    lv_timer_set_repeat_count(t, 1);
}
}  // namespace DashboardScreen
