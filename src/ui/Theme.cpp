#include "Theme.h"
#include <src/themes/lv_theme_private.h>
#include "app/Settings.h"

namespace {
lv_color_t hex(uint32_t v) { return lv_color_hex(v); }

const Theme::Palette kDark = {
    hex(0x12161D), hex(0x0C0F14), hex(0x1B212B), hex(0x262E3A), hex(0x2E3746),
    hex(0xE4E8EE), hex(0x8D97A8), hex(0x10141A),
    hex(0x5DB0A8), hex(0x6B9BD1), hex(0x9D8BD0), hex(0xD6A55C), hex(0x7CB58C), hex(0xD4807F),
};
const Theme::Palette kLight = {
    hex(0xEEF1F5), hex(0xDDE3EA), hex(0xFFFFFF), hex(0xE3E8EF), hex(0xD3DAE3),
    hex(0x1C222C), hex(0x5D6778), hex(0xFFFFFF),
    hex(0x2E8C84), hex(0x3F74B5), hex(0x7262B5), hex(0xB07A2A), hex(0x4F8E61), hex(0xB65555),
};

lv_theme_t custom;
bool stylesReady = false;
lv_style_t sScreen, sCard, sBtn, sBtnPressed, sFocus, sList, sListBtn, sListBtnFocus, sListText, sDialog,
    sDialogPart, sBackdrop, sInput, sInputFocus, sDropList, sDropSel, sTrack, sIndicator, sArc, sArcInd;

const Theme::Palette& pal() { return Settings::darkTheme ? kDark : kLight; }

void initStyles() {
    lv_style_t* all[] = {&sScreen, &sCard, &sBtn, &sBtnPressed, &sFocus, &sList, &sListBtn, &sListBtnFocus,
                         &sListText, &sDialog, &sDialogPart, &sBackdrop, &sInput, &sInputFocus, &sDropList,
                         &sDropSel, &sTrack, &sIndicator, &sArc, &sArcInd};
    for (lv_style_t* s : all) {
        if (stylesReady) lv_style_reset(s);
        lv_style_init(s);
    }
    stylesReady = true;
    const Theme::Palette& p = pal();

    lv_style_set_bg_color(&sScreen, p.bg);
    lv_style_set_bg_opa(&sScreen, LV_OPA_COVER);
    lv_style_set_text_color(&sScreen, p.text);

    lv_style_set_bg_color(&sCard, p.surface);
    lv_style_set_bg_opa(&sCard, LV_OPA_COVER);
    lv_style_set_border_width(&sCard, 0);
    lv_style_set_radius(&sCard, 10);
    lv_style_set_shadow_width(&sCard, 0);
    lv_style_set_text_color(&sCard, p.text);

    lv_style_set_bg_color(&sBtn, p.raised);
    lv_style_set_bg_opa(&sBtn, LV_OPA_COVER);
    lv_style_set_bg_grad_dir(&sBtn, LV_GRAD_DIR_NONE);
    lv_style_set_text_color(&sBtn, p.text);
    lv_style_set_radius(&sBtn, 8);
    lv_style_set_border_width(&sBtn, 0);
    lv_style_set_shadow_width(&sBtn, 0);
    lv_style_set_bg_color(&sBtnPressed, p.line);

    lv_style_set_outline_width(&sFocus, 2);
    lv_style_set_outline_pad(&sFocus, 2);
    lv_style_set_outline_color(&sFocus, p.teal);
    lv_style_set_outline_opa(&sFocus, LV_OPA_COVER);

    lv_style_set_bg_color(&sList, p.surface);
    lv_style_set_bg_opa(&sList, LV_OPA_COVER);
    lv_style_set_border_width(&sList, 0);
    lv_style_set_radius(&sList, 10);
    lv_style_set_pad_all(&sList, 4);
    lv_style_set_pad_row(&sList, 0);

    lv_style_set_bg_opa(&sListBtn, LV_OPA_TRANSP);
    lv_style_set_text_color(&sListBtn, p.text);
    lv_style_set_border_color(&sListBtn, p.line);
    lv_style_set_border_width(&sListBtn, 1);
    lv_style_set_border_side(&sListBtn, LV_BORDER_SIDE_BOTTOM);
    lv_style_set_radius(&sListBtn, 0);
    lv_style_set_shadow_width(&sListBtn, 0);
    lv_style_set_bg_color(&sListBtnFocus, p.raised);
    lv_style_set_bg_opa(&sListBtnFocus, LV_OPA_COVER);
    lv_style_set_radius(&sListBtnFocus, 6);
    lv_style_set_outline_width(&sListBtnFocus, 0);

    lv_style_set_bg_opa(&sListText, LV_OPA_TRANSP);
    lv_style_set_text_color(&sListText, p.muted);

    lv_style_set_bg_color(&sDialog, p.surface);
    lv_style_set_bg_opa(&sDialog, LV_OPA_COVER);
    lv_style_set_border_color(&sDialog, p.line);
    lv_style_set_border_width(&sDialog, 1);
    lv_style_set_radius(&sDialog, 12);
    lv_style_set_shadow_width(&sDialog, 0);
    lv_style_set_text_color(&sDialog, p.text);
    lv_style_set_bg_opa(&sDialogPart, LV_OPA_TRANSP);
    lv_style_set_text_color(&sDialogPart, p.text);

    lv_style_set_bg_color(&sBackdrop, lv_color_black());
    lv_style_set_bg_opa(&sBackdrop, LV_OPA_50);

    lv_style_set_bg_color(&sInput, p.raised);
    lv_style_set_bg_opa(&sInput, LV_OPA_COVER);
    lv_style_set_border_color(&sInput, p.line);
    lv_style_set_border_width(&sInput, 1);
    lv_style_set_radius(&sInput, 8);
    lv_style_set_text_color(&sInput, p.text);
    lv_style_set_shadow_width(&sInput, 0);
    lv_style_set_border_color(&sInputFocus, p.teal);

    lv_style_set_bg_color(&sDropList, p.surface);
    lv_style_set_bg_opa(&sDropList, LV_OPA_COVER);
    lv_style_set_border_color(&sDropList, p.line);
    lv_style_set_border_width(&sDropList, 1);
    lv_style_set_radius(&sDropList, 8);
    lv_style_set_shadow_width(&sDropList, 0);
    lv_style_set_text_color(&sDropList, p.text);
    lv_style_set_bg_color(&sDropSel, p.teal);
    lv_style_set_bg_opa(&sDropSel, LV_OPA_COVER);
    lv_style_set_text_color(&sDropSel, p.onAccent);

    lv_style_set_bg_color(&sTrack, p.raised);
    lv_style_set_bg_opa(&sTrack, LV_OPA_COVER);
    lv_style_set_border_width(&sTrack, 0);
    lv_style_set_shadow_width(&sTrack, 0);
    lv_style_set_bg_color(&sIndicator, p.teal);
    lv_style_set_bg_opa(&sIndicator, LV_OPA_COVER);
    lv_style_set_bg_grad_dir(&sIndicator, LV_GRAD_DIR_NONE);

    lv_style_set_arc_color(&sArc, p.raised);
    lv_style_set_arc_color(&sArcInd, p.teal);
}

void applyCb(lv_theme_t*, lv_obj_t* obj) {
    if (lv_obj_get_parent(obj) == nullptr) {
        lv_obj_add_style(obj, &sScreen, 0);
        return;
    }
    if (lv_obj_check_type(obj, &lv_button_class) || lv_obj_check_type(obj, &lv_msgbox_footer_button_class) ||
        lv_obj_check_type(obj, &lv_msgbox_header_button_class)) {
        lv_obj_add_style(obj, &sBtn, 0);
        lv_obj_add_style(obj, &sBtnPressed, LV_STATE_PRESSED);
        lv_obj_add_style(obj, &sFocus, LV_STATE_FOCUS_KEY);
    } else if (lv_obj_check_type(obj, &lv_list_button_class)) {
        lv_obj_add_style(obj, &sListBtn, 0);
        lv_obj_add_style(obj, &sListBtnFocus, LV_STATE_FOCUS_KEY);
        lv_obj_add_style(obj, &sListBtnFocus, LV_STATE_PRESSED);
    } else if (lv_obj_check_type(obj, &lv_list_text_class)) {
        lv_obj_add_style(obj, &sListText, 0);
    } else if (lv_obj_check_type(obj, &lv_list_class)) {
        lv_obj_add_style(obj, &sList, 0);
    } else if (lv_obj_check_type(obj, &lv_msgbox_class)) {
        lv_obj_add_style(obj, &sDialog, 0);
    } else if (lv_obj_check_type(obj, &lv_msgbox_header_class) || lv_obj_check_type(obj, &lv_msgbox_content_class) ||
               lv_obj_check_type(obj, &lv_msgbox_footer_class)) {
        lv_obj_add_style(obj, &sDialogPart, 0);
    } else if (lv_obj_check_type(obj, &lv_msgbox_backdrop_class)) {
        lv_obj_add_style(obj, &sBackdrop, 0);
    } else if (lv_obj_check_type(obj, &lv_textarea_class) || lv_obj_check_type(obj, &lv_dropdown_class)) {
        lv_obj_add_style(obj, &sInput, 0);
        lv_obj_add_style(obj, &sInputFocus, LV_STATE_FOCUSED);
        lv_obj_add_style(obj, &sFocus, LV_STATE_FOCUS_KEY);
    } else if (lv_obj_check_type(obj, &lv_dropdownlist_class)) {
        lv_obj_add_style(obj, &sDropList, 0);
        lv_obj_add_style(obj, &sDropSel, LV_PART_SELECTED | LV_STATE_CHECKED);
        lv_obj_add_style(obj, &sDropSel, LV_PART_SELECTED | LV_STATE_PRESSED);
    } else if (lv_obj_check_type(obj, &lv_switch_class)) {
        lv_obj_add_style(obj, &sTrack, 0);
        lv_obj_add_style(obj, &sIndicator, LV_PART_INDICATOR | LV_STATE_CHECKED);
        lv_obj_add_style(obj, &sFocus, LV_STATE_FOCUS_KEY);
    } else if (lv_obj_check_type(obj, &lv_bar_class)) {
        lv_obj_add_style(obj, &sTrack, 0);
        lv_obj_add_style(obj, &sIndicator, LV_PART_INDICATOR);
    } else if (lv_obj_check_type(obj, &lv_spinner_class) || lv_obj_check_type(obj, &lv_arc_class)) {
        lv_obj_add_style(obj, &sArc, 0);
        lv_obj_add_style(obj, &sArcInd, LV_PART_INDICATOR);
    } else if (lv_obj_check_type(obj, &lv_obj_class)) {
        lv_obj_add_style(obj, &sCard, 0);
    }
}
}  // namespace

namespace Theme {
const Palette& c() { return pal(); }

void apply() {
    lv_display_t* d = lv_display_get_default();
    const Palette& p = pal();
    lv_theme_t* base = lv_theme_default_init(d, p.teal, p.amber, Settings::darkTheme, &lv_font_montserrat_14);
    initStyles();
    custom = *base;
    lv_theme_set_parent(&custom, base);
    lv_theme_set_apply_cb(&custom, applyCb);
    lv_display_set_theme(d, &custom);
    lv_obj_report_style_change(nullptr);  // styles were rebuilt in place
}

lv_color_t slotColor(int slot) { return slot == 0 ? pal().blue : slot == 1 ? pal().violet : pal().sage; }

lv_color_t categoryColor(const String& category) {
    const Palette& p = pal();
    if (category == "Meshtastic") return p.sage;
    if (category == "MeshCore") return p.blue;
    if (category == "Reticulum") return p.violet;
    if (category == "Tools") return p.amber;
    return p.teal;
}

lv_color_t ok() { return pal().sage; }
lv_color_t warn() { return pal().amber; }
lv_color_t error() { return pal().rose; }

void focusColor(lv_obj_t* obj, lv_color_t color) { lv_obj_set_style_outline_color(obj, color, LV_STATE_FOCUS_KEY); }

void primaryButton(lv_obj_t* btn, lv_color_t color) {
    lv_obj_set_style_bg_color(btn, color, 0);
    lv_obj_set_style_text_color(btn, pal().onAccent, 0);
    lv_obj_set_style_bg_color(btn, lv_color_mix(color, pal().onAccent, LV_OPA_80), LV_STATE_PRESSED);
    focusColor(btn, color);
}
}  // namespace Theme
