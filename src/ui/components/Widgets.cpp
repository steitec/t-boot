#include "Widgets.h"
#include "app/PowerSave.h"
#include "StatusBar.h"
#include "ui/Theme.h"

namespace {
struct Callback {
    std::function<void()> fn;
};

void deleteCbTrampoline(lv_event_t* e) {
    auto* c = static_cast<Callback*>(lv_event_get_user_data(e));
    if (c->fn) c->fn();
    delete c;
}

void backCb(lv_event_t* e) {
    auto id = static_cast<ScreenId>(reinterpret_cast<intptr_t>(lv_event_get_user_data(e)));
    UIManager::show(id);
}

// --- dialog bookkeeping ------------------------------------------------------
struct DialogState {
    lv_group_t* group = nullptr;
    Dialogs::IndexCb indexCb;
    Dialogs::TextCb textCb;
    lv_obj_t* textarea = nullptr;
    bool finished = false;
};

struct ButtonRef {
    lv_obj_t* dialog;
    int index;
};

std::vector<lv_obj_t*> openDialogs;

lv_obj_t* createDialog(const String& title, DialogState* st) {
    st->group = UIManager::pushModalGroup();   // objects created now join the modal group
    lv_obj_t* mbox = lv_msgbox_create(nullptr);
    lv_obj_set_width(mbox, 290);
    lv_obj_set_style_max_height(mbox, 210, 0);
    if (!title.isEmpty()) lv_msgbox_add_title(mbox, title.c_str());
    lv_obj_set_user_data(mbox, st);
    openDialogs.push_back(mbox);
    lv_obj_add_event_cb(
        mbox,
        [](lv_event_t* e) {
            auto* s = static_cast<DialogState*>(lv_event_get_user_data(e));
            lv_obj_t* self = static_cast<lv_obj_t*>(lv_event_get_current_target(e));
            for (auto it = openDialogs.begin(); it != openDialogs.end(); ++it)
                if (*it == self) { openDialogs.erase(it); break; }
            if (s->group) UIManager::popModalGroup(s->group);
            delete s;
        },
        LV_EVENT_DELETE, st);
    return mbox;
}

void finish(lv_obj_t* dialog, int index) {
    auto* st = static_cast<DialogState*>(lv_obj_get_user_data(dialog));
    if (!st || st->finished) return;
    st->finished = true;
    Dialogs::IndexCb icb = st->indexCb;
    Dialogs::TextCb tcb = st->textCb;
    String text = st->textarea ? String(lv_textarea_get_text(st->textarea)) : String();
    // Pop the modal group before invoking the callback so that a dialog opened
    // from inside the callback stacks correctly.
    if (st->group) {
        UIManager::popModalGroup(st->group);
        st->group = nullptr;
    }
    for (auto it = openDialogs.begin(); it != openDialogs.end(); ++it)
        if (*it == dialog) { openDialogs.erase(it); break; }
    lv_msgbox_close_async(dialog);   // also removes the modal backdrop
    if (icb) icb(index);
    if (tcb && index == 0) tcb(text);
}

void buttonCb(lv_event_t* e) {
    auto* ref = static_cast<ButtonRef*>(lv_event_get_user_data(e));
    finish(ref->dialog, ref->index);
}

void addButton(lv_obj_t* parent, lv_obj_t* dialog, const char* text, int index, bool footer) {
    lv_obj_t* b = footer ? lv_msgbox_add_footer_button(dialog, text) : lv_list_add_button(parent, nullptr, text);
    auto* ref = new ButtonRef{dialog, index};
    lv_obj_add_event_cb(b, buttonCb, LV_EVENT_CLICKED, ref);
    lv_obj_add_event_cb(
        b, [](lv_event_t* e) { delete static_cast<ButtonRef*>(lv_event_get_user_data(e)); }, LV_EVENT_DELETE, ref);
}
}  // namespace

namespace Ui {
lv_obj_t* makeScreen() {
    lv_obj_t* scr = lv_obj_create(nullptr);
    lv_obj_set_style_pad_top(scr, StatusBar::kHeight + 4, 0);
    lv_obj_set_style_pad_hor(scr, 6, 0);
    lv_obj_set_style_pad_bottom(scr, 4, 0);
    lv_obj_set_style_pad_row(scr, 4, 0);
    lv_obj_set_flex_flow(scr, LV_FLEX_FLOW_COLUMN);
    return scr;
}

lv_obj_t* header(lv_obj_t* scr, const char* title, ScreenId back) { return header(scr, title, back, Theme::c().teal); }

lv_obj_t* header(lv_obj_t* scr, const char* title, ScreenId back, lv_color_t accent) {
    lv_obj_t* row = lv_obj_create(scr);
    lv_obj_remove_style_all(row);
    lv_obj_set_size(row, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(row, 8, 0);

    lv_obj_t* b = lv_button_create(row);
    lv_obj_set_size(b, 36, 28);
    Theme::focusColor(b, accent);
    lv_obj_t* l = lv_label_create(b);
    lv_label_set_text(l, LV_SYMBOL_LEFT);
    lv_obj_set_style_text_color(l, accent, 0);
    lv_obj_center(l);
    lv_obj_add_event_cb(b, backCb, LV_EVENT_CLICKED, reinterpret_cast<void*>(static_cast<intptr_t>(back)));

    lv_obj_t* t = lv_label_create(row);
    lv_label_set_text(t, title);
    lv_obj_set_style_text_font(t, &lv_font_montserrat_20, 0);
    lv_obj_set_style_text_color(t, accent, 0);
    return row;
}

lv_obj_t* button(lv_obj_t* parent, const char* text, lv_event_cb_t cb, void* user) {
    lv_obj_t* b = lv_button_create(parent);
    lv_obj_t* l = lv_label_create(b);
    lv_label_set_text(l, text);
    lv_obj_center(l);
    if (cb) lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, user);
    return b;
}

String formatBytes(uint64_t b) {
    char buf[24];
    if (b >= 1024ull * 1024) snprintf(buf, sizeof(buf), "%.1f MB", b / 1048576.0);
    else if (b >= 1024) snprintf(buf, sizeof(buf), "%.0f KB", b / 1024.0);
    else snprintf(buf, sizeof(buf), "%u B", static_cast<unsigned>(b));
    return buf;
}

void onDelete(lv_obj_t* obj, std::function<void()> cb) {
    lv_obj_add_event_cb(obj, deleteCbTrampoline, LV_EVENT_DELETE, new Callback{std::move(cb)});
}
}  // namespace Ui

namespace Dialogs {
void message(const String& title, const String& text) { choice(title, text, {"OK"}, nullptr); }

void choice(const String& title, const String& text, const std::vector<String>& buttons, IndexCb cb) {
    auto* st = new DialogState;
    st->indexCb = std::move(cb);
    lv_obj_t* d = createDialog(title, st);
    if (!text.isEmpty()) lv_msgbox_add_text(d, text.c_str());
    for (size_t i = 0; i < buttons.size(); ++i) addButton(nullptr, d, buttons[i].c_str(), static_cast<int>(i), true);
}

void list(const String& title, const std::vector<String>& items, IndexCb cb) {
    auto* st = new DialogState;
    st->indexCb = std::move(cb);
    lv_obj_t* d = createDialog(title, st);
    lv_obj_t* content = lv_msgbox_get_content(d);
    lv_obj_t* l = lv_list_create(content);
    lv_obj_set_size(l, LV_PCT(100), 120);
    for (size_t i = 0; i < items.size(); ++i) addButton(l, d, items[i].c_str(), static_cast<int>(i), false);
    addButton(nullptr, d, "Cancel", -1, true);
}

void textInput(const String& title, const String& placeholder, bool password, TextCb cb) {
    auto* st = new DialogState;
    st->textCb = std::move(cb);
    lv_obj_t* d = createDialog(title, st);
    lv_obj_t* ta = lv_textarea_create(lv_msgbox_get_content(d));
    lv_textarea_set_one_line(ta, true);
    lv_textarea_set_password_mode(ta, password);
    lv_textarea_set_placeholder_text(ta, placeholder.c_str());
    lv_obj_set_width(ta, LV_PCT(100));
    st->textarea = ta;
    // ENTER on the physical keyboard confirms.
    lv_obj_add_event_cb(
        ta,
        [](lv_event_t* e) {
            finish(static_cast<lv_obj_t*>(lv_event_get_user_data(e)), 0);
        },
        LV_EVENT_READY, d);
    addButton(nullptr, d, "OK", 0, true);
    addButton(nullptr, d, "Cancel", -1, true);
    lv_group_focus_obj(ta);
}

lv_obj_t* busy(const String& text) {
    auto* st = new DialogState;
    lv_obj_t* d = createDialog("", st);
    lv_obj_t* row = lv_msgbox_get_content(d);
    lv_obj_t* sp = lv_spinner_create(row);
    lv_obj_set_size(sp, 36, 36);
    lv_obj_t* l = lv_label_create(row);
    lv_label_set_text(l, text.c_str());
    // no sleep while something is in progress; released whenever the dialog goes away
    PowerSave::holdAwake(true);
    lv_obj_add_event_cb(d, [](lv_event_t*) { PowerSave::holdAwake(false); }, LV_EVENT_DELETE, nullptr);
    return d;
}

void busyText(lv_obj_t* dialog, const String& text) {
    if (!dialog) return;
    lv_obj_t* l = lv_obj_get_child(lv_msgbox_get_content(dialog), 1);  // spinner, label
    if (!l) return;
    lv_label_set_text(l, text.c_str());
    lv_refr_now(nullptr);  // the caller blocks, so draw now
}

void close(lv_obj_t* dialog) {
    if (dialog) finish(dialog, -1);
}

void closeAll() {
    std::vector<lv_obj_t*> copy = openDialogs;
    for (lv_obj_t* d : copy) {
        auto* st = static_cast<DialogState*>(lv_obj_get_user_data(d));
        if (st) st->finished = true;   // no callbacks
        lv_msgbox_close(d);
    }
}
}  // namespace Dialogs
