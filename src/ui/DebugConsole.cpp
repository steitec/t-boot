#include "DebugConsole.h"
#include <Arduino.h>
#include <lvgl.h>
#include "UIManager.h"
#include "app/Settings.h"
#include "installer/SelfUpdater.h"
#include "net/UpdateCheck.h"
#include "net/CatalogClient.h"
#include "components/Widgets.h"
#include "config.h"
#include "hardware/Input.h"
#include "hardware/Power.h"

namespace {
String line;

void sendLayer(const char* name, lv_obj_t* obj, lv_color_format_t cf) {
    lv_draw_buf_t* buf = lv_snapshot_take(obj, cf);
    if (!buf) {
        Serial.printf("\nSNAP %s ERR\n", name);
        return;
    }
    const uint32_t len = buf->header.stride * buf->header.h;
    Serial.printf("\nSNAP %s %u %u %u %u\n", name, static_cast<unsigned>(buf->header.w),
                  static_cast<unsigned>(buf->header.h), static_cast<unsigned>(buf->header.stride),
                  static_cast<unsigned>(len));
    Serial.write(buf->data, len);
    Serial.flush();
    lv_draw_buf_destroy(buf);
}

void run(const String& cmd) {
    if (cmd == "shot") {
        sendLayer("screen", lv_screen_active(), LV_COLOR_FORMAT_RGB565);
        sendLayer("top", lv_layer_top(), LV_COLOR_FORMAT_ARGB8888);
        Serial.print("\nSNAPEND\n");
    } else if (cmd.startsWith("show ")) {
        String args = cmd.substring(5);
        int sp = args.indexOf(' ');
        UIManager::show(static_cast<ScreenId>(args.toInt()), sp > 0 ? args.substring(sp + 1).toInt() : 0);
    } else if (cmd == "dialog") {
        Dialogs::choice("Delete slot 1?", "Firmware only, or firmware and its private data?",
                        {"App", "App+Data", "Cancel"}, nullptr);
    } else if (cmd == "splash") {
        UIManager::showSplash();
    } else if (cmd == "refresh") {
        CatalogClient::refreshAsync();
    } else if (cmd == "theme") {
        Settings::darkTheme = !Settings::darkTheme;
        UIManager::applyTheme();
        UIManager::show(ScreenId::Dashboard);
    } else if (cmd == "bat") {
        // Battery diagnostics. With USB attached the ADC sees the USB supply, not the battery.
        const uint32_t pin = Power::pinMv();
        Serial.printf("\nBAT pin=%u mV divider=%.3f battery=%u mV filtered=%d mV percent=%d charging=%d usb=%d\n",
                      static_cast<unsigned>(pin), static_cast<double>(BAT_DIVIDER),
                      static_cast<unsigned>(pin * BAT_DIVIDER), Power::filteredMv(), Power::batteryPercent(),
                      Power::charging() ? 1 : 0, HWCDC::isPlugged() ? 1 : 0);
    } else if (cmd == "update") {
        Serial.printf("\nUPDATE check %s\n", UpdateCheck::start(true) ? "started" : "not possible");
    } else if (cmd == "update install") {
        const bool ok = UpdateCheck::available() && SelfUpdater::start(UpdateCheck::info());
        Serial.printf("\nUPDATE install %s\n", ok ? "started" : "not possible");
    } else if (cmd == "update restart") {
        SelfUpdater::restart();
    } else if (cmd == "enter") {
        Input::injectKey(LV_KEY_ENTER);
    } else if (cmd == "esc") {
        Input::injectKey(LV_KEY_ESC);
    } else if (cmd.startsWith("next") || cmd.startsWith("prev")) {
        int n = cmd.length() > 5 ? cmd.substring(5).toInt() : 1;
        for (int i = 0; i < n; ++i) Input::injectKey(cmd[0] == 'n' ? LV_KEY_NEXT : LV_KEY_PREV);
    }
}
}  // namespace

namespace DebugConsole {
void poll() {
    while (Serial.available()) {
        char c = static_cast<char>(Serial.read());
        if (c == '\n' || c == '\r') {
            String cmd = line;
            line = "";
            if (!cmd.isEmpty()) {
                run(cmd);
                return;  // let LVGL switch screens before the next command
            }
        } else if (line.length() < 32) {
            line += c;
        }
    }
}
}  // namespace DebugConsole
