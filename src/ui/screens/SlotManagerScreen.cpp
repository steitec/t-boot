#include <Arduino.h>
#include "Screens.h"
#include "app/BootManager.h"
#include "config.h"
#include "storage/LittleFSManager.h"
#include "storage/SlotStorage.h"
#include "ui/components/Widgets.h"

namespace {
int slotOf(lv_event_t* e) { return static_cast<int>(reinterpret_cast<intptr_t>(lv_event_get_user_data(e))); }
void* ptr(int i) { return reinterpret_cast<void*>(static_cast<intptr_t>(i)); }

void startCb(lv_event_t* e) { DashboardScreen::launchSlot(slotOf(e)); }
void installCb(lv_event_t* e) {
    int slot = slotOf(e);
    Dialogs::choice(String("Install into slot ") + (slot + 1), "Choose the source", {"Catalog", "SD card", "Cancel"},
                    [](int i) {
                        if (i == 0) UIManager::show(ScreenId::Catalog);
                        if (i == 1) UIManager::show(ScreenId::FileBrowser);
                    });
}
void deleteCb(lv_event_t* e) {
    int slot = slotOf(e);
    Dialogs::choice(String("Delete slot ") + (slot + 1) + "?", "Firmware only, or firmware and its private data?",
                    {"App", "App+Data", "Cancel"}, [slot](int i) {
                        if (i == 0 || i == 1) {
                            BootManager::erase(slot, i == 1);
                            UIManager::show(ScreenId::SlotManager);
                        }
                    });
}
void wipeCb(lv_event_t* e) {
    int slot = slotOf(e);
    Dialogs::choice(String("Clear data of slot ") + (slot + 1) + "?",
                    "Deletes " + SlotStorage::slotDir(slot) + " and NVS namespace " + SlotStorage::nvsNamespace(slot) + ".",
                    {"Clear", "Cancel"}, [slot](int i) {
                        if (i == 0) {
                            SlotStorage::wipeSlotData(slot);
                            UIManager::show(ScreenId::SlotManager);
                        }
                    });
}

lv_obj_t* smallButton(lv_obj_t* parent, const char* text, lv_event_cb_t cb, int slot) {
    lv_obj_t* b = Ui::button(parent, text, cb, ptr(slot));
    lv_obj_set_height(b, 28);
    lv_obj_set_style_pad_hor(b, 8, 0);
    return b;
}
}  // namespace

namespace SlotManagerScreen {
lv_obj_t* create() {
    lv_obj_t* scr = Ui::makeScreen();
    lv_obj_t* hdr = Ui::header(scr, "Slots");
    lv_obj_t* fsInfo = lv_label_create(hdr);
    lv_obj_set_style_text_font(fsInfo, &lv_font_montserrat_12, 0);
    lv_label_set_text_fmt(fsInfo, "Storage %s / %s", Ui::formatBytes(LittleFSManager::usedBytes()).c_str(),
                          Ui::formatBytes(LittleFSManager::totalBytes()).c_str());

    lv_obj_t* first = nullptr;
    for (int i = 0; i < SLOT_COUNT; ++i) {
        SlotInfo s = BootManager::info(i);
        lv_obj_t* card = lv_obj_create(scr);
        lv_obj_set_size(card, LV_PCT(100), LV_SIZE_CONTENT);
        lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_style_pad_all(card, 6, 0);
        lv_obj_set_style_pad_row(card, 3, 0);

        lv_obj_t* title = lv_label_create(card);
        if (s.valid) lv_label_set_text_fmt(title, "Slot %d: %s %s", i + 1, s.name.c_str(), s.version.c_str());
        else lv_label_set_text_fmt(title, "Slot %d: (empty)", i + 1);

        lv_obj_t* bar = lv_bar_create(card);
        lv_obj_set_size(bar, LV_PCT(100), 8);
        lv_bar_set_range(bar, 0, 100);
        lv_bar_set_value(bar, s.slotSize ? static_cast<int32_t>(static_cast<uint64_t>(s.imageSize) * 100 / s.slotSize) : 0,
                         LV_ANIM_OFF);

        lv_obj_t* info = lv_label_create(card);
        lv_obj_set_style_text_font(info, &lv_font_montserrat_12, 0);
        lv_label_set_text_fmt(info, "Flash %s / %s   -   Data %s", Ui::formatBytes(s.imageSize).c_str(),
                              Ui::formatBytes(s.slotSize).c_str(),
                              Ui::formatBytes(SlotStorage::slotDataBytes(i)).c_str());

        lv_obj_t* row = lv_obj_create(card);
        lv_obj_remove_style_all(row);
        lv_obj_set_size(row, LV_PCT(100), LV_SIZE_CONTENT);
        lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
        lv_obj_set_style_pad_column(row, 4, 0);
        lv_obj_t* b;
        if (s.valid) {
            b = smallButton(row, LV_SYMBOL_PLAY " Start", startCb, i);
            smallButton(row, LV_SYMBOL_DOWNLOAD " Replace", installCb, i);
            smallButton(row, LV_SYMBOL_TRASH, deleteCb, i);
        } else {
            b = smallButton(row, LV_SYMBOL_DOWNLOAD " Install", installCb, i);
        }
        smallButton(row, LV_SYMBOL_CLOSE " Data", wipeCb, i);
        if (!first) first = b;
    }
    if (first) lv_group_focus_obj(first);
    return scr;
}
}  // namespace SlotManagerScreen
