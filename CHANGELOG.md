# Changelog

T-Boot uses [semantic versioning](https://semver.org/). Releases are git tags `vMAJOR.MINOR.PATCH`; the build takes
the version from `git describe` (see `scripts/tboot_version.py`), so builds between releases show e.g.
`0.1.0-3-gabc1234`.

## 0.3.1 – 2026-12-24

- Fixed: after an interrupted or rejected installation (connection lost, wrong sha256, reset) the slot still showed the
  incomplete firmware, e.g. as "workspace", and offered to start it. Now the slot is empty, and the error message says so. Leftovers from
  earlier versions: delete the slot or install again.

## 0.3.0 – 2026-12-12

- **T-Boot updates itself over WiFi.** Once per start it looks for a new version and offers it on the dashboard; the
  slots, their data and the settings are not changed. Updates are signed. T-Boot now has two places in flash: the new
  version is written next to the running one, and if it does not start three times in a row, T-Boot returns to the old
  one. Settings > About: switch **Check for updates** (default on) and **Check now**. No data about the device is sent.
- **More room for settings:** the system NVS grows from 24 KB to 48 KB. It was almost full, then settings could no longer
  be saved (`0x1105` in the log).
- `storage` (data of the slots) shrinks from 3.4 MB to 1.9 MB to make room for the second place.
- **Updating from 0.2.0 or older** needs the web flasher (**Update T-Boot**) or esptool with four files once. WiFi,
  settings, slots and data are kept; the first start moves them. If more than 1.9 MB are stored, files that do not fit
  stay on the SD card.
- New release files `-bootloader.bin`, `-partitions.bin` and `-bootstate.bin`.
- Fixed: the web flasher page for 0.1.0 - 0.2.0 erased the whole flash, although it promised to keep the installed firmwares
  (fixed on the page on 2026-12-12). After **Update** the T-Deck did not start any more, after **Install** the installed
  firmwares were gone. If your T-Deck does not start after "Update": run **Install** in the
  [web flasher](https://steitec.github.io/t-boot/), then install the firmwares again. Erased data cannot be recovered.
  Updates with esptool were not affected.

## 0.2.0 – 2026-12-12

- Settings > WiFi: switch **WiFi on** (default on). Off keeps the radio off to save battery; the stored network is
  kept. The catalog then says that WiFi is off and offers to turn it on. Without WiFi since power-on there is no
  clock. Installed firmwares control WiFi themselves and are not affected.
- WiFi goes off while T-Boot is asleep and reconnects after waking; a running catalog download finishes first.
- Fixed: the WiFi scan could hang on "Scanning WiFi..." when T-Boot was still connecting to the stored network.
- With the [T-Keyboard firmware](https://github.com/steitec/t-keyboard) on the keyboard controller (detected at start): Settings > Display
  **Keyboard light** (Off / Low / Medium / High, default Medium) and Settings > Power **Sleep after** (Off / 1 / 5 /
  10 min, default 5). The keyboard is lit at the chosen level; after the sleep time without input the display and
  the keyboard light go off. Only a trackball click wakes the T-Deck, and it does nothing else;
  keys, rolling and touch are ignored while asleep. No sleep while a firmware is installed or a busy dialog is
  shown. Firmwares can read these settings through TBootApi; t-64 and t-SSH will follow them from their next release.
  ALT+B still switches the light until the next wake.
- With the original keyboard firmware there is no keyboard light setting and no sleep.
- The keyboard is switched back to character mode at start, since a slot (t-64) may have left it in event mode.
- TBootApi 0.2.0: `tbootKbLightLevel()`, `tbootSleepMinutes()`, `TBootKeyboard.h` (levels, duties, idle check),
  `TBootKbLight.h` (T-Keyboard detection and commands).
- Settings > About shows the battery voltage and the raw ADC pin voltage, for calibrating `BAT_DIVIDER` with a
  multimeter (on battery: with USB attached the ADC sees the USB supply).
- Serial console: `bat` prints the battery readings (pin and battery voltage, smoothed voltage, percent, charging,
  USB).

## 0.1.5 – 2026-12-08

- Battery display: the percentage follows a LiPo discharge curve instead of a straight line, so it no longer drops
  fast at first, stalls in the middle and collapses at the end. Readings are smoothed over ~12 s and the value only
  rises by 3 points or more, so WiFi bursts and load changes no longer make it jump. Icon and percentage now come
  from the same reading.
- While charging (USB host attached, or battery above full voltage) the status bar shows the charge symbol instead
  of a percentage that the charger would inflate.

## 0.1.4 – 2026-12-06

- Serial console: `next [n]`, `prev [n]`, `enter` and `esc` press keys as the trackball does, so the UI can be
  driven over USB (scripted screenshots, tests). They also cancel the auto-boot countdown.

## 0.1.3 – 2026-12-06

- SD card browser: shows all files, not only firmware images. A file or a long press on any entry opens a menu
  to install (`.bin`), move or delete it. Folders are deleted with everything in them after a confirmation, with
  a running count. Move works by picking an entry and pasting it in the target folder.
- The `/tboot` folder with the slot backups is protected: nothing in it can be moved, deleted or installed from
  the browser.
- Boot screen: a held key is confirmed with "Key detected - staying in launcher".
- Long press on a slot tile no longer selects the first menu entry when the trackball is released.

## 0.1.2 – 2026-12-05

- Catalog: the cached list is updated in the background when the catalog opens with WiFi, so new firmwares and
  versions show up without pressing refresh.

## 0.1.1 – 2026-12-04

- Unmount the SD card before starting a firmware, so it finds the card idle.

## 0.1.0 – 2026-12-04

First public version.

- Launcher with LVGL UI for the LilyGO T-Deck and T-Deck Plus: dashboard, catalog, SD card browser, slot manager,
  settings, auto-boot.
- Two firmware slots of 5 MB; installs plain and merged images from the online catalog (sha256 checked) or SD card.
- Own second-stage bootloader: power-on always starts T-Boot, soft restarts stay in the running firmware.
- Online catalog in [steitec/t-boot-catalog](https://github.com/steitec/t-boot-catalog) with Meshtastic, MeshCore,
  Saitama, CAIRN, RNode and Bruce; `scripts/catalog_add.py` maintains it.
- Per-slot backups of the `spiffs` partition on the SD card, so unmodified firmwares like Meshtastic keep their data.
- Slots installed outside the catalog are recognised by sha256 and shown with the catalog's name and version.
- Own colour theme (dark and light) with flat, muted accents.
- Serial console with screenshots (`scripts/screenshot.py`).
- Version shown on the boot screen and under Settings → About.
