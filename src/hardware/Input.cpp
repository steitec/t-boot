#include "Input.h"
#include <Arduino.h>
#include <Wire.h>
#include "config.h"
#include <TBootKeyboard.h>

namespace {
lv_indev_t* touchIndev = nullptr;
lv_indev_t* keyIndev = nullptr;
uint8_t touchAddr = 0;
volatile uint32_t activity = 0;
volatile uint32_t lastActivity = 0;  // millis() of the last input
// Sleep (PowerSave): only a trackball click wakes the T-Deck; keys, rolling and touch are
// swallowed while asleep. Nothing of it reaches LVGL.
bool asleep = false;
bool wakeInput = false;
bool blockClick = false;  // the click that woke: ignored until released
bool blockTouch = false;  // a touch while asleep: ignored until released
bool tbSettling = false;  // after the waking click: drop any rolling until the trackball is quiet
uint32_t tbLastPulse = 0;

void noteActivity() {
    activity++;
    lastActivity = millis();
}
// The waking click: remember it as the wake signal.
void noteWake() {
    wakeInput = true;
    lastActivity = millis();
}

// --- trackball ------------------------------------------------------------
volatile int16_t tbUp = 0, tbDown = 0, tbLeft = 0, tbRight = 0;
void IRAM_ATTR isrUp() { tbUp++; }
void IRAM_ATTR isrDown() { tbDown++; }
void IRAM_ATTR isrLeft() { tbLeft++; }
void IRAM_ATTR isrRight() { tbRight++; }
constexpr int kTrackballStep = 2;  // pulses per navigation step

// --- key queue ---------------------------------------------------------------
uint32_t keyQueue[16];
uint8_t qHead = 0, qTail = 0;
void pushKey(uint32_t k) {
    if (asleep) return;  // keys do not wake
    uint8_t next = (qHead + 1) % 16;
    if (next == qTail) return;
    keyQueue[qHead] = k;
    qHead = next;
    noteActivity();
}
bool popKey(uint32_t& k) {
    if (qHead == qTail) return false;
    k = keyQueue[qTail];
    qTail = (qTail + 1) % 16;
    return true;
}

char readKeyboard() {
    if (Wire.requestFrom(static_cast<uint8_t>(KB_I2C_ADDR), static_cast<uint8_t>(1)) != 1) return 0;
    return static_cast<char>(Wire.read());
}

uint32_t mapKey(char c) {
    switch (c) {
        case 0x0D:
        case 0x0A: return LV_KEY_ENTER;
        case 0x08: return LV_KEY_BACKSPACE;
        case 0x1B: return LV_KEY_ESC;
        default: return static_cast<uint8_t>(c);
    }
}

void pollSources() {
    static uint32_t lastKb = 0;
    if (millis() - lastKb >= 20) {
        lastKb = millis();
        char c = readKeyboard();
        if (c) pushKey(mapKey(c));
    }
    noInterrupts();
    int16_t u = tbUp, d = tbDown, l = tbLeft, r = tbRight;
    interrupts();
    if (asleep) {  // rolling does not wake; dropped
        if (u || d || l || r) {
            noInterrupts();
            tbUp = tbDown = tbLeft = tbRight = 0;
            interrupts();
        }
        return;
    }
    if (tbSettling) {
        if (u || d || l || r) {
            noInterrupts();
            tbUp = tbDown = tbLeft = tbRight = 0;
            interrupts();
            tbLastPulse = millis();
            return;
        }
        if (!tbootTrackballSettled(millis(), tbLastPulse)) return;
        tbSettling = false;
    }
    if (u >= kTrackballStep) { pushKey(LV_KEY_PREV); noInterrupts(); tbUp = 0; tbDown = 0; interrupts(); }
    else if (d >= kTrackballStep) { pushKey(LV_KEY_NEXT); noInterrupts(); tbDown = 0; tbUp = 0; interrupts(); }
    else if (l >= kTrackballStep) { pushKey(LV_KEY_PREV); noInterrupts(); tbLeft = 0; tbRight = 0; interrupts(); }
    else if (r >= kTrackballStep) { pushKey(LV_KEY_NEXT); noInterrupts(); tbRight = 0; tbLeft = 0; interrupts(); }
}

void keypadRead(lv_indev_t*, lv_indev_data_t* data) {
    static bool queuedPressed = false;
    static uint32_t lastKey = 0;

    const bool click = digitalRead(PIN_TB_PRESS) == LOW;
    if (click && asleep) {
        noteWake();
        blockClick = true;
        tbSettling = true;  // a roll while clicking must not move the focus
        tbLastPulse = millis();
    }
    if (blockClick) {  // the waking click does nothing, not even on release
        if (!click) blockClick = false;
        else {
            data->key = LV_KEY_ENTER;
            data->state = LV_INDEV_STATE_RELEASED;
            queuedPressed = false;
            return;
        }
    }
    // Trackball click is a real button: report it as held ENTER so that
    // long-press (context menus) works.
    if (click) {
        if (!queuedPressed) noteActivity();
        lastActivity = millis();  // a held click is activity: never fall asleep under it
        data->key = LV_KEY_ENTER;
        data->state = LV_INDEV_STATE_PRESSED;
        lastKey = LV_KEY_ENTER;
        queuedPressed = true;
        return;
    }
    if (queuedPressed) {  // release the previously reported key first
        data->key = lastKey;
        data->state = LV_INDEV_STATE_RELEASED;
        queuedPressed = false;
        data->continue_reading = qHead != qTail;
        return;
    }
    pollSources();
    uint32_t k;
    if (popKey(k)) {
        data->key = k;
        data->state = LV_INDEV_STATE_PRESSED;
        lastKey = k;
        queuedPressed = true;
        data->continue_reading = true;
    } else {
        data->key = lastKey;
        data->state = LV_INDEV_STATE_RELEASED;
    }
}

// --- GT911 touch -----------------------------------------------------------
bool gtRead(uint16_t reg, uint8_t* buf, uint8_t len) {
    Wire.beginTransmission(touchAddr);
    Wire.write(reg >> 8);
    Wire.write(reg & 0xFF);
    if (Wire.endTransmission(false) != 0) return false;
    if (Wire.requestFrom(touchAddr, len) != len) return false;
    for (uint8_t i = 0; i < len; ++i) buf[i] = Wire.read();
    return true;
}
void gtWrite(uint16_t reg, uint8_t val) {
    Wire.beginTransmission(touchAddr);
    Wire.write(reg >> 8);
    Wire.write(reg & 0xFF);
    Wire.write(val);
    Wire.endTransmission();
}
bool probe(uint8_t addr) {
    Wire.beginTransmission(addr);
    return Wire.endTransmission() == 0;
}

void touchRead(lv_indev_t*, lv_indev_data_t* data) {
    static int16_t lastX = 0, lastY = 0;
    data->state = LV_INDEV_STATE_RELEASED;
    data->point.x = lastX;
    data->point.y = lastY;
    if (!touchAddr) return;

    uint8_t status = 0;
    if (!gtRead(0x814E, &status, 1)) return;
    if (!(status & 0x80)) return;
    const uint8_t points = status & 0x0F;
    if (points > 0 && (asleep || blockTouch)) {  // touch does not wake; ignored until released
        blockTouch = true;
        gtWrite(0x814E, 0);
        return;
    }
    if (points == 0) blockTouch = false;
    if (points > 0) {
        uint8_t p[4];
        if (gtRead(0x8150, p, 4)) {
            int16_t rx = p[0] | (p[1] << 8);
            int16_t ry = p[2] | (p[3] << 8);
#if TOUCH_SWAP_XY
            int16_t x = ry, y = rx;
            const int16_t w = TOUCH_RAW_H, h = TOUCH_RAW_W;
#else
            int16_t x = rx, y = ry;
            const int16_t w = TOUCH_RAW_W, h = TOUCH_RAW_H;
#endif
#if TOUCH_INVERT_X
            x = w - 1 - x;
#endif
#if TOUCH_INVERT_Y
            y = h - 1 - y;
#endif
            (void)w; (void)h;
            lastX = constrain(x, 0, SCREEN_W - 1);
            lastY = constrain(y, 0, SCREEN_H - 1);
            data->point.x = lastX;
            data->point.y = lastY;
            data->state = LV_INDEV_STATE_PRESSED;
            noteActivity();
        }
    }
    gtWrite(0x814E, 0);
}
}  // namespace

namespace Input {
void begin() {
    Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL, 400000);

    pinMode(PIN_TB_PRESS, INPUT_PULLUP);
    pinMode(PIN_TB_UP, INPUT_PULLUP);
    pinMode(PIN_TB_DOWN, INPUT_PULLUP);
    pinMode(PIN_TB_LEFT, INPUT_PULLUP);
    pinMode(PIN_TB_RIGHT, INPUT_PULLUP);
    attachInterrupt(PIN_TB_UP, isrUp, FALLING);
    attachInterrupt(PIN_TB_DOWN, isrDown, FALLING);
    attachInterrupt(PIN_TB_LEFT, isrLeft, FALLING);
    attachInterrupt(PIN_TB_RIGHT, isrRight, FALLING);

    lastActivity = millis();
    pinMode(PIN_TOUCH_INT, INPUT);
    if (probe(TOUCH_I2C_ADDR)) touchAddr = TOUCH_I2C_ADDR;
    else if (probe(TOUCH_I2C_ADDR_2)) touchAddr = TOUCH_I2C_ADDR_2;
}

void attachLvgl(lv_group_t* group) {
    touchIndev = lv_indev_create();
    lv_indev_set_type(touchIndev, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(touchIndev, touchRead);

    keyIndev = lv_indev_create();
    lv_indev_set_type(keyIndev, LV_INDEV_TYPE_KEYPAD);
    lv_indev_set_read_cb(keyIndev, keypadRead);
    lv_indev_set_group(keyIndev, group);
}

void injectKey(uint32_t key) { pushKey(key); }

void setGroup(lv_group_t* group) {
    if (keyIndev) lv_indev_set_group(keyIndev, group);
}

bool anyKeyHeld(uint32_t windowMs, String* what) {
    const uint32_t start = millis();
    while (millis() - start < windowMs) {
        if (digitalRead(PIN_TB_PRESS) == LOW) {
            if (what) *what = String("trackball button after ") + (millis() - start) + " ms";
            return true;
        }
        char c = readKeyboard();
        if (c != 0) {
            if (what) *what = String("keyboard byte 0x") + String(static_cast<uint8_t>(c), HEX) + " after " + (millis() - start) + " ms";
            return true;
        }
        delay(20);
    }
    return false;
}

uint32_t activityCounter() { return activity; }
uint32_t lastActivityMs() { return lastActivity; }
void setAsleep(bool on) {
    asleep = on;
    if (on) wakeInput = false;
}
bool takeWakeInput() {
    const bool w = wakeInput;
    wakeInput = false;
    return w;
}
}  // namespace Input
