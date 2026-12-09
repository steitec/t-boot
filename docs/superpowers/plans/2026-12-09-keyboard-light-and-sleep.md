# Keyboard light and sleep – Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** With the T-Keyboard firmware detected, T-Boot gets the settings "Keyboard light" and "Sleep after" plus a sleep mode; T-Boot, t-64 and t-SSH light the keyboard at the chosen level while awake, switch display and keyboard light off in sleep and back on waking. With the original keyboard firmware everything stays as before.

**Architecture:** `lib/TBootApi` (header-only, owned by T-Boot, copied into t-64 and t-SSH) gets a pure logic header (levels, duties, validation, idle check), NVS readers for the two settings and an Arduino `Wire` helper that detects T-Keyboard (`0x08`) and writes `0x02`/`0x01`/`0x05`/`0x06`. T-Boot and t-SSH each get a small `PowerSave` module plus sleep-aware `Input`; t-64 extends its existing sleep and its keyboard poll task.

**Tech Stack:** C++17, Arduino-ESP32 (PlatformIO), LVGL 9 (T-Boot, t-SSH), ESP-IDF NVS, Unity for native tests.

**Spec:** `~/t-Boot/docs/superpowers/specs/2026-12-09-keyboard-light-and-sleep-design.md`

**Repos:** `~/t-Boot` (Tasks 1–3), `~/t-64` (Tasks 4–5), `~/t-SSH` (Task 6), all three (Task 7). Work on a branch `kb-light-sleep` in each repo. Native tests: `~/.platformio/penv/bin/pio test -e native`; device builds: `pio run -e t-deck` (T-Boot, t-SSH), `pio run -e tdeck` (t-64). Baseline: 45 / 250 / 25 native tests pass.

## Global Constraints

- Keyboard I2C address `0x55`. Each command is its own `beginTransmission … endTransmission(true)` (STOP).
- T-Keyboard detection: write `0x08`, read 2 bytes, T-Keyboard if they are `0xC3` and ≥ 1. **Without T-Keyboard: send no keyboard command, no sleep, no new settings rows; behaviour exactly as before** (t-64 as 0.3.0).
- Level: `0x02 <duty>` (only if duty > 30) then `0x01 <duty>`. Sleep: `0x05`. Wake: `0x06`.
- NVS namespace `tboot`, keys `kblight` (u8: 0 Off, 1 Low, 2 Medium, 3 High, default 2) and `sleep` (u8 minutes: 0 Off, 1, 5, 10, default 5). Any other stored value means the default.
- Duties: Off 0, Low 50, Medium 127, High 255.
- Sleep = display backlight off + keyboard light `0x01 0`; the app keeps running. Waking: display on, light back to the level (stays off at "Off"). The waking input never reaches the app.
- No change to the keyboard firmware. The original keyboard firmware is not tested on the device; its code paths must stay as they are today.
- English in code, comments, commits, docs. No "Claude"/Co-Authored-By anywhere.
- t-64 standalone (not under T-Boot) keeps today's behaviour, plus light off before "Power off".

## Review Focus

1. Waking with a **held** trackball click / touch: the release must not click a widget (T-Boot, t-SSH) — test: on device, wake with click on a focused button; nothing happens.
2. **Original keyboard firmware:** no new command may be sent and nothing may change (T-Boot rows hidden, no sleep; t-64 keeps its Sleep after item) — enforced by the `tkeyboard` flag in every task; t-64 menu test covers the menu.
3. **"Power off" in t-64** must actually reach the keyboard before deep sleep (pollTask is asynchronous) — Task 5 waits for the write with a timeout.
4. **Changing the level in T-Boot settings** while awake takes effect at once; changing it to Off and back — Task 3 device check.
5. **Stored garbage** in `kblight`/`sleep` (e.g. 7, 255) → defaults — Task 1 tests.

---

### Task 1: TBootApi – keyboard light and sleep helpers (T-Boot repo)

**Files:**
- Create: `lib/TBootApi/src/TBootKeyboard.h` (pure, no ESP/Arduino includes)
- Create: `lib/TBootApi/src/TBootKbLight.h` (Arduino, `Wire`)
- Modify: `lib/TBootApi/src/TBootApi.h` (readers; header comment lists the new functions)
- Modify: `lib/TBootApi/library.json` (version `0.2.0`, description mentions keyboard light/sleep)
- Modify: `platformio.ini` `[env:native]` build_flags: add `-I lib/TBootApi/src`
- Test: `test/test_kb_light/test_main.cpp`

**Interfaces – Produces:**
- `TBootKeyboard.h`:
  - `constexpr uint8_t TBOOT_KB_ADDR = 0x55;`
  - `constexpr uint8_t TBOOT_KB_LEVEL_OFF = 0, TBOOT_KB_LEVEL_LOW = 1, TBOOT_KB_LEVEL_MEDIUM = 2, TBOOT_KB_LEVEL_HIGH = 3, TBOOT_KB_LEVEL_DEFAULT = 2;`
  - `constexpr uint8_t TBOOT_SLEEP_DEFAULT_MIN = 5;`
  - `uint8_t tbootSanitizeKbLevel(int raw)` → raw if 0..3, else 2
  - `uint8_t tbootSanitizeSleepMinutes(int raw)` → raw if in {0,1,5,10}, else 5
  - `uint8_t tbootKbLightDuty(uint8_t level)` → 0/50/127/255 (invalid level → 127)
  - `bool tbootSleepDue(uint32_t nowMs, uint32_t lastActivityMs, uint8_t minutes)` → false for 0 minutes; millis wrap-safe; a `lastActivityMs` slightly after `nowMs` counts as age 0 (same rule as t-64's `activityAge`)
  - `uint8_t tbootNextSleepMinutes(uint8_t m, int dir)` → Off→1→5→10→Off (dir ±1), for menus
  - `bool tbootIsTKeyboardReply(uint8_t b0, uint8_t b1)` → `b0 == 0xC3 && b1 >= 1`
- `TBootApi.h`: `uint8_t tbootKbLightLevel()`, `uint8_t tbootSleepMinutes()` — read `tboot/kblight`, `tboot/sleep` with `nvs_get_u8`, sanitized; defaults if namespace/key missing.
- `TBootKbLight.h`: `bool tbootKbDetect(TwoWire& wire)` (write `0x08`, read 2 bytes, `tbootIsTKeyboardReply`); `void tbootKbLightWrite(TwoWire& wire, uint8_t duty)` — `0x02 duty` if duty > 30, then `0x01 duty`; `void tbootKbSleep(TwoWire& wire)` (`0x05`); `void tbootKbWake(TwoWire& wire)` (`0x06`).

- [ ] **Step 1: Write the failing tests** in `test/test_kb_light/test_main.cpp` (`#include <TBootKeyboard.h>`):
  - `level_sanitize`: `tbootSanitizeKbLevel(0..3)` returns the value; `(4)`, `(255)`, `(-1)` return `2`.
  - `sleep_sanitize`: `0,1,5,10` kept; `2`, `7`, `255` → `5`.
  - `duty_per_level`: `0→0, 1→50, 2→127, 3→255`, `9→127`.
  - `sleep_due`: `tbootSleepDue(60000, 0, 1)` true; `(59999, 0, 1)` false; `(1000000, 0, 0)` false; wrap: `(5000, 0xFFFFF000u, 1)` false and `(0xFFFFF000u + 60000u, 0xFFFFF000u, 1)` true; future: `(1000, 1500, 1)` false.
  - `tkeyboard_reply`: `(0xC3,1)` true, `(0xC3,0)` false, `(0x00,0x00)` false, `('a',0xC3)` false.
  - `next_sleep`: dir 1: `0→1`, `1→5`, `5→10`, `10→0`; dir -1: `0→10`, `5→1`; an invalid value is sanitized first, so `(7, 1)` → `10`.
- [ ] **Step 2: Run** `pio test -e native -f test_kb_light` → FAIL (header missing).
- [ ] **Step 3: Implement** `TBootKeyboard.h` (all `static inline`), then the readers in `TBootApi.h` and `TBootKbLight.h`.
- [ ] **Step 4: Run** `pio test -e native` → all pass (45 + new); `pio run -e t-deck` → SUCCESS.
- [ ] **Step 5: Commit** `TBootApi 0.2.0: keyboard light level, sleep minutes, idle check`.

### Task 2: T-Boot – settings for keyboard light and sleep

**Files:**
- Modify: `src/app/Settings.h`, `src/app/Settings.cpp`
- Modify: `src/ui/screens/SettingsScreen.cpp`

**Interfaces:**
- Consumes: Task 1 constants, `tbootSanitizeKbLevel`, `tbootSanitizeSleepMinutes`.
- Produces: the two rows are created only if `PowerSave::tkeyboard()` (Task 3) is true — implement Task 3's `PowerSave.h` declaration first or add the condition in Task 3; `extern uint8_t Settings::kbLight;` `extern uint8_t Settings::sleepMin;` (loaded sanitized from `kblight`/`sleep`, saved with `putUChar`); two callbacks `kbLightCb`/`sleepCb` in SettingsScreen that Task 3 extends.

- [ ] **Step 1:** Add the two fields; `load()` reads them with the defaults and sanitizes; `save()` writes them. `cfgver` stays 2 (missing keys simply give the defaults).
- [ ] **Step 2:** SettingsScreen, section "Display": row "Keyboard light" with dropdown `Off\nLow\nMedium\nHigh`; new section `LV_SYMBOL_BATTERY_FULL " Power"` (after Display) with row "Sleep after", dropdown `Off\n1 min\n5 min\n10 min`. Callbacks store the value and call `Settings::save()`.
- [ ] **Step 3:** `pio run -e t-deck` → SUCCESS; `pio test -e native` → pass.
- [ ] **Step 4: Commit** `Settings: keyboard light level and sleep time`.

### Task 3: T-Boot – sleep mode and automatic keyboard light

**Files:**
- Create: `src/app/PowerSave.h`, `src/app/PowerSave.cpp`
- Modify: `src/hardware/Input.h`, `src/hardware/Input.cpp`
- Modify: `src/app/App.cpp` (call `PowerSave::begin()` after `Settings::load()` and `Input::begin()`; `PowerSave::loop()` in `App::loop()`)
- Modify: `src/ui/screens/InstallScreen.cpp`, `src/ui/components/Widgets.cpp` (`Dialogs::busy`/`close`): hold awake

**Interfaces:**
- Consumes: Task 1 (`tbootKbLightDuty`, `tbootSleepDue`, `tbootKbLightWrite`, `TBOOT_KB_ADDR`), Task 2 (`Settings::kbLight`, `Settings::sleepMin`), `Display::setBacklight(bool)`.
- Produces:
  - `namespace PowerSave { void begin(); void loop(); void applySettings(); void holdAwake(bool hold); bool asleep(); bool tkeyboard(); }` — `begin()` runs `tbootKbDetect(Wire)` once; if false, every other function does nothing (no sleep, no writes) and `tkeyboard()` is false. `holdAwake` is a counter (true increments, false decrements, never below 0); no sleep while > 0. `begin()` writes the light for the current level. `applySettings()` rewrites the light if awake. `begin()` must run before `UIManager::show(...)` of the first screen.
  - `Input`: `uint32_t lastActivityMs();` (updated wherever `activity++` happens today, and at `begin()`), `void setAsleep(bool asleep);`, `bool takeWakeInput();` — while asleep the keypad and touch read callbacks still poll their sources but report "released" and queue nothing; any key byte, trackball pulse (≥ 1), trackball click or touch sets the wake flag; a click/touch that woke is ignored until released. `takeWakeInput()` returns and clears the flag.
- `PowerSave::loop()`: awake and `tbootSleepDue(millis(), max(Input::lastActivityMs(), wokeAt), Settings::sleepMin)` and not held → `tbootKbSleep(Wire)`, `Display::setBacklight(false)`, `Input::setAsleep(true)`. Asleep and `Input::takeWakeInput()` → `Display::setBacklight(true)`, `tbootKbWake(Wire)`, light to level, `Input::setAsleep(false)`, `wokeAt = millis()`. All keyboard writes run in the main loop task (same task as the LVGL read callbacks).

- [ ] **Step 1:** Input changes as above. Add `PowerSave::applySettings()` to `kbLightCb` and `sleepCb` (Task 2).
- [ ] **Step 2:** PowerSave module; wire into App.
- [ ] **Step 3:** `InstallScreen`: `holdAwake(true)` on create, `holdAwake(false)` in its delete handler. `Dialogs::busy` holds, `Dialogs::close`/`closeAll` release the busy dialogs they close (track busy handles so a non-busy dialog does not release).
- [ ] **Step 4:** `pio run -e t-deck` → SUCCESS; `pio test -e native` → pass.
- [ ] **Step 5: Device check** (with the user): level Off/Low/Medium/High changes the light at once; Sleep after 1 min: screen and light go off; wake by key, trackball roll, click on a focused button, touch on a button — screen comes back and nothing is triggered; ALT+B still toggles; with "Off" the light stays off after waking; no sleep during a catalog install.
- [ ] **Step 6: Commit** `Sleep mode with automatic keyboard light`.

### Task 4: t-64 – keyboard light logic and poll task

**Files:**
- Modify: `lib/TBootApi/src/*` (copy T-Boot's three headers; keep the `// Copied from T-Boot …` line at the top of each), `lib/TBootApi/library.json`
- Create: `src/tdeck/logic/KbLight.h` (pure)
- Test: `test/test_logic_kblight/test_main.cpp`
- Modify: `src/keyboard/TDeckKB.h`, `src/keyboard/TDeckKB.cpp`

**Interfaces – Produces:**
- `KbLight.h`: `uint8_t kbLightTarget(bool automatic, uint8_t autoDuty, bool manualOn, bool asleep, bool poweredOff)` → 0 if `poweredOff || asleep`; `autoDuty` if `automatic`; else `manualOn ? 127 : 0`. `bool kbAltBToggles(bool automatic)` → `!automatic`. (Writing the target with `0x01`, so t-64 needs no `0x05`/`0x06`.)
- `TDeckKB`: `void setAutoLight(bool automatic, uint8_t duty);` (call before `init()` returns its task, or atomics), existing `setSleeping(bool)`, new `bool lightOffForPowerOff(uint32_t timeoutMs);` — requests 0 and waits until `pollTask` has written it (atomic ack) or the timeout passes; returns whether it was written.
- `bool TDeckKB::tkeyboard() const` → the existing `events` flag.
- `pollTask`, **event branch only** (T-Keyboard): each round computes `kbLightTarget(...)` and writes it with `tbootKbLightWrite(Wire, duty)` only when it differs from the last written value (initial "last" = an impossible value, so the first round writes). ALT+B toggles `backlightOn` only if `kbAltBToggles(automatic)`. The original-firmware branch stays exactly as today. `lightOffForPowerOff()` returns false at once without T-Keyboard.

- [ ] **Step 1: Write the failing tests** `test_logic_kblight`: `kbLightTarget(true,127,false,false,false)==127`; `(true,255,false,true,false)==0`; `(true,50,true,false,true)==0`; `(false,0,true,false,false)==127`; `(false,0,false,false,false)==0`; `(false,0,true,true,false)==0`; `kbAltBToggles(true)==false`, `kbAltBToggles(false)==true`.
- [ ] **Step 2: Run** `pio test -e native -f test_logic_kblight` → FAIL.
- [ ] **Step 3: Implement** `KbLight.h`, then the `TDeckKB` changes (replace `applySleepRequest()`/`toggleBacklight()` writes by the target logic).
- [ ] **Step 4: Run** `pio test -e native` → 250 + new pass; `pio run -e tdeck` → SUCCESS.
- [ ] **Step 5: Commit** `Keyboard light follows T-Boot's level; works with the original firmware too`.

### Task 5: t-64 – T-Boot settings, menu and power off

**Files:**
- Modify: `src/tdeck/logic/MenuModel.cpp` (+ `test/test_logic_menu/test_main.cpp`)
- Modify: `src/tdeck/TDeckMenu.cpp`, `src/tdeck/TDeckMenu.h` if needed

**Interfaces:**
- Consumes: `tbootKbLightLevel()`, `tbootKbLightDuty()`, `tbootSleepMinutes()`, `tdeckUnderTBoot()`, Task 4's `setAutoLight`, `lightOffForPowerOff`.
- Produces: `std::vector<MenuItem> menuItems(bool underTBoot, bool tbootSleep)` — `SleepAfter` is left out only if `underTBoot && tbootSleep`; callers pass `tdeckUnderTBoot()` and `tdeckUnderTBoot() && kb->tkeyboard()`.

- [ ] **Step 1: Write the failing test** in `test_logic_menu` (update existing calls to the new signature): `menuItems(true, true)` does not contain `SleepAfter` and still ends with `BackToTBoot`; `menuItems(true, false)` and `menuItems(false, false)` contain `SleepAfter`.
- [ ] **Step 2: Run** `pio test -e native -f test_logic_menu` → FAIL.
- [ ] **Step 3: Implement:** `MenuModel` change; in `TDeckMenu` setup, under T-Boot with T-Keyboard: `kb->setAutoLight(true, tbootKbLightDuty(tbootKbLightLevel()))` and the sleep minutes come from `tbootSleepMinutes()` instead of `settings.sleepMin` (the stored `sleepMin` is left untouched); otherwise: `setAutoLight(false, 0)` and today's `settings.sleepMin`. "Power off": call `kb->lightOffForPowerOff(200)` before `board->powerOff()`.
- [ ] **Step 4: Run** `pio test -e native` → pass; `pio run -e tdeck` → SUCCESS.
- [ ] **Step 5: Device check:** under T-Boot each level; sleep after T-Boot's time, wake by click, light back; ALT+B does nothing to the light; Power off → light off; standalone build behaves as 0.3.0 (light off at start, ALT+B toggles) and Power off darkens the light.
- [ ] **Step 6: Commit** `Under T-Boot: sleep time and keyboard light from T-Boot, no own menu item`.

### Task 6: t-SSH – sleep mode and keyboard light

**Files:**
- Modify: `lib/TBootApi/src/*` (copy as in Task 4)
- Create: `src/hw/PowerSave.h`, `src/hw/PowerSave.cpp`
- Modify: `src/hw/Input.h`, `src/hw/Input.cpp`, `src/App.cpp`, `src/main.cpp` or `App::begin()` (call `PowerSave::begin()` after `Input::begin()`)

**Interfaces:**
- Consumes: Task 1 helpers incl. `tbootKbDetect`, `tbootKbSleep`, `tbootKbWake`; `tbootKbLightLevel()`/`tbootSleepMinutes()` (they return the defaults standalone, since the `tboot` namespace is missing); `Display::setBacklight`, `Input::lastActivityMs()` (exists).
- Produces: `namespace PowerSave { void begin(); void loop(); bool asleep(); }` with the same rules as T-Boot's (detection in `begin()`, nothing at all without T-Keyboard; no settings UI, no holdAwake). `Input::setAsleep(bool)`, `Input::takeWakeInput()` as in Task 3; additionally while asleep `readKey()` returns 0 (the byte wakes), `takeTrackball()` returns 0/0 (pulses wake), `clickHeld()` and `readTouch()` return false until released after waking. `PowerSave::loop()` is called at the top of `App::loop()` in both modes; the terminal keeps running (incoming SSH output is processed and drawn with the backlight off), so on waking only the backlight and light return.
- While asleep the wake sources must be polled even if the current mode does not call `readKey()` every loop: `PowerSave::loop()` calls `Input::pollWake()` (reads one key byte, checks pulses/click/touch) when asleep.

- [ ] **Step 1:** Input changes; **Step 2:** PowerSave + App wiring.
- [ ] **Step 3:** `pio test -e native` → 25 pass; `pio run -e t-deck` → SUCCESS.
- [ ] **Step 4: Device check:** light at T-Boot's level at start; sleep in host list and in a terminal session; key that wakes is not sent to the SSH session; session still alive after waking (output that arrived while asleep is on screen).
- [ ] **Step 5: Commit** `Sleep mode and keyboard light from T-Boot's settings`.

### Task 7: Docs and changelogs (all three repos)

**Files:** `CHANGELOG.md` and `README.md` in each repo; wikis `~/t-boot.wiki`, `~/t-64.wiki`, `~/t-ssh.wiki` (Changelog page = copy of `CHANGELOG.md` without the `# Changelog` heading, plus the settings/usage pages).

- [ ] **Step 1:** Changelog entries under a new "unreleased" section: T-Boot (settings Keyboard light / Sleep after, sleep mode, TBootApi 0.2.0), t-64 (under T-Boot follows T-Boot's settings, Sleep after item hidden there, ALT+B only standalone, light off at Power off, works with original firmware), t-SSH (sleep mode, keyboard light). Note in each: the new behaviour needs the T-Keyboard firmware (link the release); with the original firmware nothing changes. In T-Boot and t-SSH ALT+B still toggles the light (key mode).
- [ ] **Step 2:** README/wiki usage pages: describe the two settings and the behaviour; t-64 Usage: the Alt+B row says "standalone only".
- [ ] **Step 3: Commit** per repo `Docs: keyboard light and sleep`; wiki commits. Pushing, version numbers, releases and catalog update are decided with the user after the device checks.
