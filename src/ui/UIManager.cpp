#include "UIManager.h"
#include <vector>
#include "app/Settings.h"
#include "components/StatusBar.h"
#include "components/Widgets.h"
#include "config.h"
#include "hardware/Display.h"
#include "hardware/Input.h"
#include "screens/Screens.h"
#include "Theme.h"

namespace {
lv_obj_t* splashSub = nullptr;  // hint line of the splash, valid until the first show()
lv_group_t* screenGroup = nullptr;
std::vector<lv_group_t*> modalStack;

void activateGroup(lv_group_t* g) {
    lv_group_set_default(g);
    Input::setGroup(g);
}
}  // namespace

namespace UIManager {
void begin() {
    screenGroup = lv_group_create();
    Input::attachLvgl(screenGroup);
    activateGroup(screenGroup);
    applyTheme();
    StatusBar::create();
}

void applyTheme() {
    Theme::apply();
    StatusBar::refreshStyle();
}

void splashStatus(const String& text) {
    if (!splashSub) return;
    lv_label_set_text(splashSub, text.c_str());
    lv_obj_align(splashSub, LV_ALIGN_CENTER, 0, 22);
    lv_refr_now(nullptr);  // draw now: the caller blocks for a while
}

void showSplash() {
    lv_obj_t* scr = lv_obj_create(nullptr);
    lv_obj_t* title = lv_label_create(scr);
    lv_label_set_text(title, TBOOT_NAME);
    lv_obj_set_style_text_font(title, &lv_font_montserrat_28, 0);
    lv_obj_set_style_text_color(title, Theme::c().teal, 0);
    lv_obj_align(title, LV_ALIGN_CENTER, 0, -14);
    lv_obj_t* ver = lv_label_create(scr);
    lv_label_set_text(ver, "v" TBOOT_VERSION);
    lv_obj_set_style_text_font(ver, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(ver, Theme::c().muted, 0);
    lv_obj_align(ver, LV_ALIGN_BOTTOM_MID, 0, -8);
    splashSub = lv_label_create(scr);
    lv_obj_t* sub = splashSub;
    lv_label_set_text(sub, "Hold a key to stay in the launcher");
    lv_obj_set_style_text_color(sub, Theme::c().muted, 0);
    lv_obj_align(sub, LV_ALIGN_CENTER, 0, 22);
    lv_screen_load(scr);
    lv_timer_handler();
}

void show(ScreenId id, int param) {
    // Close any modal still open on the old screen.
    Dialogs::closeAll();
    splashSub = nullptr;
    while (!modalStack.empty()) popModalGroup(modalStack.back());

    lv_group_remove_all_objs(screenGroup);
    activateGroup(screenGroup);

    lv_obj_t* scr = nullptr;
    switch (id) {
        case ScreenId::Dashboard: scr = DashboardScreen::create(); break;
        case ScreenId::Catalog: scr = CatalogScreen::create(); break;
        case ScreenId::CatalogDetail: scr = CatalogScreen::createDetail(param); break;
        case ScreenId::SlotManager: scr = SlotManagerScreen::create(); break;
        case ScreenId::Settings: scr = SettingsScreen::create(); break;
        case ScreenId::FileBrowser: scr = FileBrowserScreen::create(); break;
        case ScreenId::Install: scr = InstallScreen::create(); break;
        case ScreenId::AutoBoot: scr = AutoBootScreen::create(param); break;
        case ScreenId::Update: scr = UpdateScreen::create(); break;
    }
    if (scr) lv_screen_load_anim(scr, LV_SCR_LOAD_ANIM_FADE_IN, 120, 0, true);
}

lv_group_t* group() { return screenGroup; }

lv_group_t* pushModalGroup() {
    lv_group_t* g = lv_group_create();
    modalStack.push_back(g);
    activateGroup(g);
    return g;
}

void popModalGroup(lv_group_t* g) {
    for (auto it = modalStack.begin(); it != modalStack.end(); ++it) {
        if (*it == g) {
            modalStack.erase(it);
            lv_group_delete(g);
            break;
        }
    }
    activateGroup(modalStack.empty() ? screenGroup : modalStack.back());
}
}  // namespace UIManager
