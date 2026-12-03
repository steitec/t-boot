// T-Boot slot test app: shows where it runs and why it (re)started.
//   Trackball click     -> back to T-Boot (tbootReturnToLauncher)
//   Serial 'r'          -> esp_restart()   (must stay in this slot)
//   Serial 'p'          -> abort()/panic   (must stay in this slot)
//   Serial 'l'          -> back to T-Boot
#include <Arduino.h>
#include <TFT_eSPI.h>
#include <TBootApi.h>
#include <esp_ota_ops.h>

TFT_eSPI tft;
RTC_NOINIT_ATTR uint32_t bootCount;
RTC_NOINIT_ATTR uint32_t bootMagic;

const char* resetName(esp_reset_reason_t r) {
    switch (r) {
        case ESP_RST_POWERON: return "power on";
        case ESP_RST_SW: return "software restart";
        case ESP_RST_PANIC: return "panic";
        case ESP_RST_INT_WDT: return "int watchdog";
        case ESP_RST_TASK_WDT: return "task watchdog";
        case ESP_RST_DEEPSLEEP: return "deep sleep";
        case ESP_RST_BROWNOUT: return "brownout";
        default: return "other";
    }
}

void setup() {
    pinMode(10, OUTPUT);
    digitalWrite(10, HIGH);
    pinMode(0, INPUT_PULLUP);
    Serial.begin(115200);
    if (bootMagic != 0x7B007B00) { bootMagic = 0x7B007B00; bootCount = 0; }
    bootCount++;

    const esp_partition_t* run = esp_ota_get_running_partition();
    tft.begin();
    tft.setRotation(1);
    tft.fillScreen(TFT_NAVY);
    tft.setTextColor(TFT_WHITE, TFT_NAVY);
    tft.drawString("Slot test app", 10, 10, 4);
    tft.drawString(String("Running from: ") + run->label, 10, 50, 2);
    tft.drawString(String("Last reset: ") + resetName(esp_reset_reason()), 10, 70, 2);
    tft.drawString(String("Boots since power on: ") + bootCount, 10, 90, 2);
    tft.drawString(String("T-Boot slot / data dir: ") + tbootActiveSlot() + " " + tbootDataDir(), 10, 110, 2);
    tft.drawString("Trackball click: back to T-Boot", 10, 160, 2);
    pinMode(42, OUTPUT);
    digitalWrite(42, HIGH);
}

void loop() {
    static uint32_t last = 0;
    if (millis() - last > 1000) {
        last = millis();
        Serial.printf("[slot-test] running from %s, reset=%s, boots=%u\n", esp_ota_get_running_partition()->label,
                      resetName(esp_reset_reason()), (unsigned)bootCount);
    }
    if (digitalRead(0) == LOW) {
        tft.fillScreen(TFT_BLACK);
        tft.drawString("Returning to T-Boot...", 10, 100, 4);
        delay(300);
        tbootReturnToLauncher();
    }
    if (Serial.available()) {
        char c = Serial.read();
        if (c == 'r') { Serial.println("[slot-test] esp_restart"); delay(100); esp_restart(); }
        if (c == 'p') { Serial.println("[slot-test] abort"); delay(100); abort(); }
        if (c == 'l') { tbootReturnToLauncher(); }
    }
    delay(20);
}
