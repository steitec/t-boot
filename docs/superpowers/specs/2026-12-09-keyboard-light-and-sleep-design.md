# Keyboard light and sleep for T-Boot, t-64 and t-SSH – design

Date: 2026-12-09. Repos: t-boot (owner of the settings and of `lib/TBootApi`), t-64, t-SSH.

## Intent

The T-Deck's keyboard light should be handled automatically instead of with ALT+B: while the
device is awake it is lit at the brightness chosen in the T-Boot settings, while the device sleeps
it is dark, and it comes back on waking, unless the setting is "Off". The display goes dark in
sleep as well. T-Boot gets a sleep mode for this, since it has none yet.

The settings are made once, in T-Boot. t-64 and t-SSH follow them when they run under T-Boot and
have no menu items of their own for them.

**Update 2026-12-09 (user decision):** the new behaviour exists only with the T-Keyboard
firmware. Each program detects it at start (version query `0x08`, answer `0xC3 <version>`). With
LilyGO's original keyboard firmware everything stays exactly as before: no light control, no new
settings rows, no sleep in T-Boot and t-SSH, t-64 as in 0.3.0. The original firmware is not tested
on the device any more. Where this update contradicts older text below, the update wins.

**Update 2026-12-09 after the first device test (user decision):** in all apps **only a trackball
click wakes** the T-Deck. Keys, trackball rolling and touch are ignored while asleep (rolling while
clicking had woken T-Boot and the click then started the focused slot). The waking click and any
rolling until the trackball is quiet after it are swallowed.

## Goals

- T-Boot settings, section "Display" (or a new "Power" section, builder's choice):
  - **Keyboard light:** Off / Low / Medium / High.
  - **Sleep after:** Off / 1 min / 5 min / 10 min.
- T-Boot, t-64 and t-SSH all behave the same:
  - awake: keyboard light at the chosen level (dark if "Off"),
  - no input for "Sleep after": display and keyboard light off,
  - waking: display back on, keyboard light back at the chosen level.
- With the original keyboard firmware: unchanged behaviour (see the update above).
- The keyboard light is also switched off when an app powers the T-Deck off (deep sleep), since
  the keyboard controller keeps its power then.

## Non-goals

- No change to the keyboard firmware (T-Keyboard 0.1.0 stays as it is).
- No deep sleep / power saving of the S3 beyond what the apps already do; "sleep" here means
  display and keyboard light off, the app keeps running (t-64 additionally pauses the game as
  today).
- No per-app override of the two settings while running under T-Boot.
- No automatic dimming (no intermediate "dim" step before sleep).

## Anti-goals

- An app that breaks or behaves differently than before with the original keyboard firmware.
- The first input after waking doing something in the app (e.g. a trackball click that also
  starts a game, a key that is typed into the SSH session).
- The keyboard light staying on while the display is dark, or after "Power off".

## Constraints and facts found in the code

- **Keyboard commands that both firmwares understand:** `0x01 <duty>` sets the light (0 = off,
  else on at that duty), `0x02 <duty>` sets the duty ALT+B uses (only accepted if > 30). Writes
  must end with STOP (T-Keyboard needs it before a read). The original firmware has a known bug
  where `0x01` also consumes the next byte as an `0x02` value; sending `0x01 <duty>` as a write of
  its own is safe. Since the features only run with T-Keyboard (update above), sleep and wake use
  T-Keyboard's `0x05`/`0x06`; the level is set with `0x02`/`0x01`.
- **ALT+B cannot be switched off on the keyboard controller.** In key mode (T-Boot, t-SSH,
  Meshtastic) both firmwares toggle the light locally on ALT+B: off, or on at the last `0x01`
  duty (if that is 0, at the `0x02` duty). So ALT+B still toggles the light in T-Boot and t-SSH;
  the next wake sets it back to the setting. In event mode (t-64 with T-Keyboard) ALT+B only
  reaches the S3, so t-64 decides.
- **The keyboard controller keeps its state across S3 restarts** (T-Boot starting a slot,
  returning to T-Boot): each app must set the light itself at start.
- **Settings:** T-Boot keeps its settings in the system NVS namespace `tboot` (`Settings.cpp`).
  Slots already read that namespace (`TBootApi::tbootActiveSlot()` reads `tboot/active`, t-SSH
  reads T-Boot's WiFi credentials).
- **`lib/TBootApi`** is a header-only library; t-64 and t-SSH carry copies of it in their own
  `lib/TBootApi`. It currently uses ESP-IDF APIs only (no Arduino `Wire`).
- **I2C ownership:** t-64 does all keyboard I2C in its own poll task (`TDeckKB::pollTask`, the
  light is already switched there via `applySleepRequest()`); T-Boot polls the keyboard from the
  LVGL read callback (`Input.cpp`); t-SSH polls it in `Input::readKey()`. Keyboard writes must
  happen in the same context that polls, or under the same lock.
- **Today:** T-Boot has no sleep; `Input::activityCounter()` counts every input. t-64 0.3.0 has
  "Sleep after" (off/1/5/10, default 5) in its own menu, wakes only on a trackball click, starts
  with the light off and toggles it with ALT+B (S3-side in event mode) using `0x01 127/0`.
  t-SSH has no sleep and never touches the light. t-64 "Power off" goes to deep sleep with the
  peripheral rail still on, so the keyboard light stays as it was.

## Approaches

- **A – shared building block in TBootApi (chosen).** TBootApi gets setting readers with defaults
  and a small keyboard-light helper (level → duty, write via `0x01`/`0x02`). Each app adds only
  its own sleep handling (timer, display off/on, wake input), because that depends on its display
  and input code. One implementation of the light logic; a future app gets it for free.
- B – only the setting readers shared, every app writes its own light code. About 20 lines
  duplicated three times that would drift apart (e.g. what "Medium" means).
- C – settings as a file on the shared LittleFS. Gains nothing over NVS, which the apps already
  read, and needs a file format and a mounted file system.

The user picked A.

## Design

### Settings (T-Boot)

Stored in NVS namespace `tboot`, next to the existing keys:

| Key | Type | Values | Default |
|---|---|---|---|
| `kblight` | u8 | 0 = Off, 1 = Low, 2 = Medium, 3 = High | 2 (Medium) |
| `sleep` | u8 | minutes: 0 = Off, 1, 5, 10 | 5 |

Missing keys (older T-Boot, first start) mean the default. Values outside the table are treated
as the default. Changing a setting takes effect at once in T-Boot (the light changes while the
user scrolls through the levels).

### TBootApi additions (header-only, no Arduino dependency in the readers)

- `tbootKbLightLevel()` → 0..3, the stored level or the default.
- `tbootSleepMinutes()` → 0/1/5/10, the stored value or the default.
- `tbootKbLightDuty(level)` → PWM duty: Off 0, Low 50, Medium 127, High 255 (Medium = the
  original firmware's ALT+B default).
- Keyboard-light helper that writes, given an I2C write function or a `TwoWire&` (builder's
  choice, as long as TBootApi still compiles without Arduino for the readers):
  - "awake": `0x02 <duty>` (only if duty > 30, so ALT+B toggles to the chosen brightness) and then
    `0x01 <duty>`,
  - "asleep" / "power off": `0x01 0`.
  Each command is its own write ending with STOP.
- A version bump / comment in the header listing the new functions; the copies in t-64 and t-SSH
  are updated from T-Boot's file unchanged.

Under T-Boot, the readers return T-Boot's values. Standalone (no T-Boot) see the per-app rules
below.

### Common behaviour of the sleep mode

- Idle time is measured from the last input of any kind the app knows (keys, trackball pulses,
  trackball click, touch) and from the moment of waking.
- "Sleep after = Off" disables sleep; the keyboard light then simply stays at its level.
- Entering sleep: keyboard light off (`0x01 0`), display backlight off (plus the panel's sleep
  command where the app already uses it). The app keeps running.
- While asleep, inputs are not passed to the app. The first input wakes: display on, keyboard
  light to the setting. That input and anything still held from it (the key, the click, the touch
  until released) is swallowed.
- No sleep while the app says it is busy (t-64: a key or fire held, a game being started — as
  today).

### T-Boot

- New settings rows (see above), saved with the other settings.
- At start (after `Settings::load()` and `Input::begin()`): set the keyboard light to the setting.
- Sleep: a check in the main loop or an LVGL timer using `Input::activityCounter()` /
  a last-activity timestamp. Wake on any key, trackball movement, trackball click or touch;
  `Input` drops the waking input (it must not reach LVGL).
- Keyboard writes happen from the same task as the LVGL keypad read (the main loop), so no extra
  lock is needed; if the builder puts them elsewhere they must be serialized with the keyboard
  polling.
- No sleep while an install, download or other busy dialog is shown (decided by the designer: the
  user is usually watching the progress).
- Before starting a slot, nothing special: the slot sets the light itself.

### t-64

- Under T-Boot: the "Sleep after" menu item is hidden; `settings.sleepMin` is replaced by
  `tbootSleepMinutes()`. The keyboard light follows `tbootKbLightLevel()`: set at start, off in
  sleep, back on waking, off before "Power off". ALT+B (event mode) no longer toggles the light
  under T-Boot (the light is automatic).
- Standalone (no T-Boot): unchanged behaviour — own "Sleep after" item, light starts off, ALT+B
  toggles it, the light goes off in sleep and comes back if it was on. Additionally the light is
  switched off before "Power off".
- Waking stays as today (trackball click only), since t-64 uses the keyboard for the C64 and the
  sleep loop already waits for the click. (Builder may add "any key wakes" only if it does not
  reach the C64.)
- All keyboard writes stay in `TDeckKB::pollTask` (extend the existing `sleepRequest`
  mechanism with the level and a power-off request). With the original firmware (`events ==
  false`) the poll loop must also apply these requests; today it does not call
  `applySleepRequest()` in that branch.

### t-SSH

- Under T-Boot: light set at start from `tbootKbLightLevel()`; new sleep mode with
  `tbootSleepMinutes()`, both in the LVGL menus and in the terminal. Wake on any key, trackball
  movement, click or touch; the waking input is swallowed (not sent to the SSH session). An open
  SSH connection stays open while asleep; incoming output is still processed, the screen is
  redrawn on waking.
- Standalone: the same, with the TBootApi defaults (Medium, 5 min). No new menu items.
- Keyboard writes from the context that calls `Input::readKey()`.

### Compatibility

- T-Keyboard is detected with `0x08` at start; without it no keyboard command is sent and no sleep
  happens (t-64 keeps its 0.3.0 sleep and menu item).
- An older T-Boot without the new keys: slots fall back to the defaults (Medium, 5 min).
- A newer slot on an older T-Boot and vice versa keep working; nothing in the existing NVS keys
  changes.

### Testing

- Native unit tests for the pure logic: level → duty, value validation/defaults, the idle decision
  (t-64 already has `IdleTimer.h` tests; T-Boot and t-SSH get the equivalent).
- On the device, each app with T-Keyboard (the original firmware is not tested any more): light at each level, ALT+B, sleep after 1 min, wake by key / trackball /
  touch without the input reaching the app, setting "Off", power off (t-64), switching between
  T-Boot and slots.

### Releases and docs

Each repo gets a changelog entry and a release (T-Boot first, since the slots read its settings;
the slots work with the defaults on an older T-Boot anyway). README/wiki: the new settings and the
note that ALT+B still toggles in key mode. The T-Boot catalog is updated with the new slot
versions.

## Calls made by the designer (not discussed with the user)

- Four levels Off/Low/Medium/High with duties 0/50/127/255; default Medium.
- "Sleep after" values Off/1/5/10 min, default 5 (as in t-64).
- Level via `0x02`/`0x01`, sleep/wake via `0x05`/`0x06` (T-Keyboard only).
- t-64 under T-Boot ignores ALT+B; standalone it keeps it.
- t-64 keeps waking by trackball click only.
- t-SSH standalone also sleeps, with the defaults.
- No sleep in T-Boot while an install/download is running.
- The waking input is swallowed in all apps.

## Left to the builder

- Exact placement and labels of the settings rows in T-Boot.
- How TBootApi's helper gets its I2C access (function pointer vs. `TwoWire&`).
- Display sleep details per app (backlight only or also the panel sleep command).
- Where exactly the sleep check runs in T-Boot and t-SSH.
