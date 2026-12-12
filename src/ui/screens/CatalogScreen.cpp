#include <Arduino.h>
#include "Screens.h"
#include "app/BootManager.h"
#include "app/Settings.h"
#include "config.h"
#include "net/CatalogClient.h"
#include "net/WiFiManager.h"
#include "ui/Theme.h"
#include "ui/components/Widgets.h"

namespace {
struct State {
    lv_obj_t* search;
    lv_obj_t* filter;
    lv_obj_t* list;
    lv_obj_t* status;
    lv_timer_t* timer;
    uint32_t generation = UINT32_MAX;
    CatalogClient::State lastState = CatalogClient::State::Idle;
    std::vector<String> categories;
    uint32_t connectStartMs = 0;  // WiFi was just switched on here, refresh once connected; 0 = not waiting
};
constexpr uint32_t kConnectTimeoutMs = 20000;
State* cur = nullptr;

void openEntry(lv_event_t* e) {
    UIManager::show(ScreenId::CatalogDetail, static_cast<int>(reinterpret_cast<intptr_t>(lv_event_get_user_data(e))));
}

void rebuildFilter(State* st) {
    st->categories = CatalogClient::categories();
    String opts = "All";
    for (auto& c : st->categories) opts += "\n" + c;
    lv_dropdown_set_options(st->filter, opts.c_str());
}

void rebuildList(State* st) {
    lv_obj_clean(st->list);
    uint32_t sel = lv_dropdown_get_selected(st->filter);
    String cat = sel > 0 && sel <= st->categories.size() ? st->categories[sel - 1] : String();
    auto idx = CatalogClient::filter(lv_textarea_get_text(st->search), cat);
    const auto& all = CatalogClient::entries();
    for (int i : idx) {
        const auto& e = all[i];
        lv_obj_t* b = lv_button_create(st->list);
        lv_obj_set_width(b, LV_PCT(100));
        lv_obj_set_height(b, LV_SIZE_CONTENT);
        lv_obj_set_flex_flow(b, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_style_pad_all(b, 5, 0);
        lv_obj_set_style_pad_row(b, 1, 0);
        lv_obj_t* t = lv_label_create(b);
        lv_label_set_long_mode(t, LV_LABEL_LONG_DOT);
        lv_obj_set_size(t, LV_PCT(100), lv_font_get_line_height(&lv_font_montserrat_14));
        String line = e.name + "  " + e.version;
        if (e.size) line += "  (" + Ui::formatBytes(e.size) + ")";
        lv_label_set_text(t, line.c_str());
        lv_obj_t* sub = lv_obj_create(b);
        lv_obj_remove_style_all(sub);
        lv_obj_set_size(sub, LV_PCT(100), LV_SIZE_CONTENT);
        lv_obj_set_flex_flow(sub, LV_FLEX_FLOW_ROW);
        lv_obj_set_style_pad_column(sub, 6, 0);
        lv_obj_remove_flag(sub, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_t* cat = lv_label_create(sub);
        lv_obj_set_style_text_font(cat, &lv_font_montserrat_12, 0);
        lv_obj_set_style_text_color(cat, Theme::categoryColor(e.category), 0);
        lv_label_set_text(cat, e.category.c_str());
        lv_obj_t* d = lv_label_create(sub);
        lv_label_set_long_mode(d, LV_LABEL_LONG_DOT);
        lv_obj_set_flex_grow(d, 1);
        lv_obj_set_height(d, lv_font_get_line_height(&lv_font_montserrat_12));
        lv_obj_set_style_text_font(d, &lv_font_montserrat_12, 0);
        lv_obj_set_style_text_color(d, Theme::c().muted, 0);
        lv_label_set_text(d, e.description.c_str());
        lv_obj_add_event_cb(b, openEntry, LV_EVENT_CLICKED, reinterpret_cast<void*>(static_cast<intptr_t>(i)));
    }
    if (idx.empty()) {
        lv_obj_t* l = lv_label_create(st->list);
        lv_label_set_text(l, CatalogClient::entries().empty() ? "Catalog is empty." : "No matches.");
    }
}

void updateStatus(State* st) {
    if (st->connectStartMs) {
        lv_label_set_text(st->status, LV_SYMBOL_WIFI " Connecting to WiFi...");
        return;
    }
    switch (CatalogClient::state()) {
        case CatalogClient::State::Loading: lv_label_set_text(st->status, LV_SYMBOL_REFRESH " Loading catalog..."); break;
        case CatalogClient::State::Error:
            lv_label_set_text_fmt(st->status, LV_SYMBOL_WARNING " %s", CatalogClient::lastError().c_str());
            break;
        case CatalogClient::State::Ready:
            lv_label_set_text_fmt(st->status, "%u firmwares%s", static_cast<unsigned>(CatalogClient::entries().size()),
                                  Settings::wifiOn ? "" : " - WiFi is off");
            break;
        default:
            lv_label_set_text(st->status, !Settings::wifiOn ? "WiFi is off - press refresh" : WiFiManager::connected() ? "Press refresh" : "Offline - connect WiFi in Settings");
    }
}

void tick(lv_timer_t* t) {
    auto* st = static_cast<State*>(lv_timer_get_user_data(t));
    if (st->connectStartMs && (WiFiManager::connected() || millis() - st->connectStartMs >= kConnectTimeoutMs)) {
        st->connectStartMs = 0;
        CatalogClient::refreshAsync();  // reports "No WiFi connection" after a timeout
    }
    updateStatus(st);
    if (st->generation != CatalogClient::generation()) {
        st->generation = CatalogClient::generation();
        rebuildFilter(st);
        rebuildList(st);
    }
}

void onFilterChanged(lv_event_t* e) { rebuildList(static_cast<State*>(lv_event_get_user_data(e))); }

// WiFi is switched off in the settings: offer to switch it on. The catalog refreshes once connected.
void offerWifi() {
    Dialogs::choice("WiFi is off", "Turn WiFi on?", {"Turn on", "Cancel"}, [](int i) {
        if (i != 0) return;
        Settings::wifiOn = true;
        Settings::save();
        if (cur) cur->connectStartMs = millis() | 1;
    });
}
void onRefresh(lv_event_t*) {
    if (!Settings::wifiOn) offerWifi();
    else if (!cur || !cur->connectStartMs) CatalogClient::refreshAsync();
}

// --- detail ------------------------------------------------------------------------
void installCb(lv_event_t* e) {
    int packed = static_cast<int>(reinterpret_cast<intptr_t>(lv_event_get_user_data(e)));
    int index = packed >> 4, slot = packed & 0xF;
    const auto& all = CatalogClient::entries();
    if (index < 0 || index >= static_cast<int>(all.size())) return;
    const auto& c = all[index];
    FirmwareInstaller::Job job;
    job.source = FirmwareInstaller::Source::Http;
    job.location = c.url;
    job.slot = slot;
    job.name = c.name;
    job.version = c.version;
    job.catalogId = c.id;
    job.sha256 = c.sha256;
    if (!Settings::wifiOn) {
        offerWifi();
        return;
    }
    if (!WiFiManager::connected()) {
        Dialogs::message("Offline", "Connect to WiFi first (Settings).");
        return;
    }
    InstallScreen::startJob(job);
}
}  // namespace

namespace CatalogScreen {
lv_obj_t* create() {
    lv_obj_t* scr = Ui::makeScreen();
    lv_obj_t* hdr = Ui::header(scr, "Catalog", ScreenId::Dashboard, Theme::c().teal);
    auto* st = new State{};
    cur = st;

    lv_obj_t* refresh = Ui::button(hdr, LV_SYMBOL_REFRESH, onRefresh);
    lv_obj_set_size(refresh, 40, 28);
    st->status = lv_label_create(hdr);
    lv_obj_set_flex_grow(st->status, 1);
    lv_label_set_long_mode(st->status, LV_LABEL_LONG_SCROLL_CIRCULAR);
    lv_obj_set_style_text_font(st->status, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(st->status, Theme::c().muted, 0);

    lv_obj_t* row = lv_obj_create(scr);
    lv_obj_remove_style_all(row);
    lv_obj_set_size(row, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(row, 4, 0);
    st->search = lv_textarea_create(row);
    lv_textarea_set_one_line(st->search, true);
    lv_textarea_set_placeholder_text(st->search, LV_SYMBOL_EYE_OPEN " Search");
    lv_obj_set_flex_grow(st->search, 1);
    lv_obj_add_event_cb(st->search, onFilterChanged, LV_EVENT_VALUE_CHANGED, st);
    st->filter = lv_dropdown_create(row);
    lv_obj_set_width(st->filter, 120);
    lv_obj_add_event_cb(st->filter, onFilterChanged, LV_EVENT_VALUE_CHANGED, st);

    st->list = lv_obj_create(scr);
    lv_obj_set_width(st->list, LV_PCT(100));
    lv_obj_set_flex_grow(st->list, 1);
    lv_obj_set_flex_flow(st->list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(st->list, 3, 0);
    lv_obj_set_style_pad_row(st->list, 3, 0);

    // the cached list shows at once; with WiFi it is updated in the background,
    // so new catalog entries appear without pressing refresh
    if (WiFiManager::connected() && !CatalogClient::fresh()) CatalogClient::refreshAsync();
    st->timer = lv_timer_create(tick, 300, st);
    tick(st->timer);
    Ui::onDelete(scr, [st]() {
        lv_timer_delete(st->timer);
        if (cur == st) cur = nullptr;
        delete st;
    });
    return scr;
}

lv_obj_t* createDetail(int index) {
    lv_obj_t* scr = Ui::makeScreen();
    Ui::header(scr, "Details", ScreenId::Catalog, Theme::c().teal);
    const auto& all = CatalogClient::entries();
    if (index < 0 || index >= static_cast<int>(all.size())) return scr;
    const auto& c = all[index];

    lv_obj_t* body = lv_obj_create(scr);
    lv_obj_set_width(body, LV_PCT(100));
    lv_obj_set_flex_grow(body, 1);
    lv_obj_set_flex_flow(body, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(body, 6, 0);
    lv_obj_set_style_pad_row(body, 4, 0);

    lv_obj_t* name = lv_label_create(body);
    lv_label_set_text(name, c.name.c_str());
    lv_obj_set_style_text_font(name, &lv_font_montserrat_20, 0);
    lv_obj_set_style_text_color(name, Theme::categoryColor(c.category), 0);

    auto wrapLabel = [&](const String& text, const lv_font_t* font) {
        lv_obj_t* l = lv_label_create(body);
        lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
        lv_obj_set_width(l, LV_PCT(100));
        lv_obj_set_style_text_font(l, font, 0);
        lv_label_set_text(l, text.c_str());
        return l;
    };
    String meta = "Version " + c.version + "  -  " + c.category;
    if (c.size) meta += "  -  " + Ui::formatBytes(c.size);
    lv_obj_set_style_text_color(wrapLabel(meta, &lv_font_montserrat_12), Theme::c().muted, 0);
    wrapLabel(c.description, &lv_font_montserrat_14);
    if (!c.changelog.isEmpty()) {
        lv_obj_set_style_text_color(wrapLabel("Changelog", &lv_font_montserrat_14), Theme::c().teal, 0);
        lv_obj_set_style_text_color(wrapLabel(c.changelog, &lv_font_montserrat_12), Theme::c().muted, 0);
    }
    if (c.sha256.isEmpty()) {
        lv_obj_t* w = wrapLabel(LV_SYMBOL_WARNING " No SHA256 in catalog - integrity not verified", &lv_font_montserrat_12);
        lv_obj_set_style_text_color(w, Theme::warn(), 0);
    }

    lv_obj_t* row = lv_obj_create(scr);
    lv_obj_remove_style_all(row);
    lv_obj_set_size(row, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_t* first = nullptr;
    for (int s = 0; s < SLOT_COUNT; ++s) {
        SlotInfo si = BootManager::info(s);
        String text = String(LV_SYMBOL_DOWNLOAD " Slot ") + (s + 1);
        if (si.valid && si.catalogId == c.id) text = String(LV_SYMBOL_REFRESH " Slot ") + (s + 1);
        lv_obj_t* b = Ui::button(row, text.c_str(), installCb, reinterpret_cast<void*>(static_cast<intptr_t>((index << 4) | s)));
        lv_obj_set_height(b, 32);
        Theme::primaryButton(b, Theme::slotColor(s));
        if (!first || (si.valid && si.catalogId == c.id)) first = b;
    }
    if (first) lv_group_focus_obj(first);
    return scr;
}
}  // namespace CatalogScreen
