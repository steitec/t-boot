# T-Boot – dual boot for the LilyGO T-Deck

[![Release](https://img.shields.io/github/v/release/steitec/t-boot?sort=semver)](https://github.com/steitec/t-boot/releases/latest)
[![Downloads](https://img.shields.io/github/downloads/steitec/t-boot/total)](https://github.com/steitec/t-boot/releases)
[![License](https://img.shields.io/github/license/steitec/t-boot)](LICENSE)
[![Hardware](https://img.shields.io/badge/hardware-LilyGO%20T--Deck%20%2F%20Plus-blue)](https://lilygo.cc/products/t-deck)
[![ESP32-S3](https://img.shields.io/badge/chip-ESP32--S3-orange)](https://www.espressif.com/en/products/socs/esp32-s3)
[![Web flasher](https://img.shields.io/badge/install-web%20flasher-teal)](https://steitec.github.io/t-boot/)
[![Wiki](https://img.shields.io/badge/docs-wiki-informational)](https://github.com/steitec/t-boot/wiki)

T-Boot is a launcher for the **LilyGO T-Deck** and **T-Deck Plus**. It keeps **two firmwares installed at the same
time**, for example Meshtastic and a tool or a game, and switches between them with one click. New firmwares come
from an **online catalog** or the SD card, and unmodified firmwares run as they are.

<p>
<img src="https://raw.githubusercontent.com/wiki/steitec/t-boot/images/dashboard.png" alt="Dashboard with two slots" width="320">
<img src="https://raw.githubusercontent.com/wiki/steitec/t-boot/images/catalog.png" alt="Online catalog" width="320">
</p>
<p>
<img src="https://raw.githubusercontent.com/wiki/steitec/t-boot/images/details.png" alt="Catalog detail page" width="320">
<img src="https://raw.githubusercontent.com/wiki/steitec/t-boot/images/slots.png" alt="Slot overview" width="320">
</p>

**[Web flasher](https://steitec.github.io/t-boot/)** · **[Wiki](https://github.com/steitec/t-boot/wiki)** ·
**[Changelog](CHANGELOG.md)** · [Technical documentation](docs/TECHNICAL.md)

## Why T-Boot

- **Real dual boot:** both firmwares stay in flash. Switching is a restart, not a reflash from the SD card.
- **Always a way back:** T-Boot has its own bootloader, and every power-on starts T-Boot. To change firmware you
  need no PC and no reflash.
- **Firmwares run unmodified:** official release images (plain or merged `.bin`) are installed as they are. No
  special builds are needed.
- **Data stays with its firmware:** settings that firmwares like Meshtastic keep in the `spiffs` partition are
  backed up to the SD card and restored when you switch slots.
- **Online catalog:** install firmwares over WiFi, directly on the T-Deck. Every download is checked against its
  sha256.
- **Updates itself:** new T-Boot versions are installed over WiFi. They are signed, and if one does not start, T-Boot
  goes back to the previous version by itself.
- **Auto-boot:** after power-on the last used firmware starts after a short countdown; a key or touch shows the
  dashboard instead.

## Install in 2 minutes

1. Open the **[web flasher](https://steitec.github.io/t-boot/)** in Chrome, Edge or Firefox (151 or newer) on a computer.
2. Connect the T-Deck by USB and click **Install T-Boot**. If the T-Deck is not found, hold the trackball pressed
   while plugging in USB.
3. Switch the T-Deck off and on, open **Settings** and connect to WiFi.
4. Open **Catalog**, pick a firmware and install it into slot 1 or 2. Start it from the dashboard.

Since 0.3.0 T-Boot updates itself: when WiFi is connected it looks for a new version and offers it on the dashboard.
Coming from 0.2.0 or older, click **Update T-Boot** in the web flasher once and leave "Erase device" unticked; WiFi,
settings and installed firmwares are kept.
Release images for esptool are in the [latest release](https://github.com/steitec/t-boot/releases/latest).

## Catalog

These firmwares can be installed over WiFi from T-Boot's catalog
([steitec/t-boot-catalog](https://github.com/steitec/t-boot-catalog)):

<!-- CATALOG:BEGIN -->
| Firmware | Version | Size | Category | Description |
|---|---|---|---|---|
| [MeshCom](https://github.com/icssw-org/MeshCom-Firmware) | 4.41a.12.24 | 2.4 MB | Ham Radio | Text messages and positions over LoRa for radio amateurs. Needs a call sign and a 433 MHz T-Deck Plus. |
| [CAIRN](https://github.com/cvhviz/CAIRN) | 142 | 4.2 MB | MeshCore | MeshCore companion with touch UI, works with the MeshCore apps. Built for the T-Deck Plus. |
| [MCLite](https://github.com/laserir/MCLite) | 0.4.8 | 2.6 MB | MeshCore | Lightweight MeshCore messenger, set up with one config.json on the SD card. Built for the T-Deck Plus. |
| [MeshCore Companion (BLE)](https://github.com/meshcore-dev/MeshCore) | 1.19.0 | 1.2 MB | MeshCore | MeshCore radio for the MeshCore phone app over Bluetooth. |
| [MeshCore Companion (USB)](https://github.com/meshcore-dev/MeshCore) | 1.19.0 | 643 KB | MeshCore | MeshCore radio for the MeshCore app over USB serial. |
| [MeshCore Repeater](https://github.com/meshcore-dev/MeshCore) | 1.19.0 | 1.1 MB | MeshCore | Turns the T-Deck into a MeshCore repeater. |
| [MeshCoreTerm](https://github.com/dabeani/meshcoreterm) | 0.9.17 | 3.5 MB | MeshCore | Retro terminal-style MeshCore messenger with offline maps and a WebUI. Built for the T-Deck Plus. |
| [Saitama](https://github.com/868meshbot/Saitama) | 1.6.7 | 2.6 MB | MeshCore | Standalone MeshCore messenger with keyboard UI. Built for the T-Deck Plus. |
| [SigurdOS](https://github.com/hermes-gadget/SigurdOS-tdeck) | 1.0.0 | 2.7 MB | MeshCore | Standalone MeshCore messenger with a touch launcher UI (beta). |
| [Wadamesh](https://github.com/ALLFATHER-BV/wadamesh) | beta_116 | 3.7 MB | MeshCore | MeshCore messenger with touch UI, maps from SD card or WiFi, and Lua apps. |
| [Meshtastic (MUI)](https://github.com/meshtastic/firmware) | 2.8.4 | 3.9 MB | Meshtastic | Off-grid LoRa mesh messenger with touch UI. |
| [Meshtastic (text UI)](https://github.com/meshtastic/firmware) | 2.8.4 | 2.3 MB | Meshtastic | Off-grid LoRa mesh messenger, classic text screens. |
| [RNode](https://github.com/markqvist/RNode_Firmware) | 1.86 | 1.3 MB | Reticulum | Reticulum LoRa modem (RNode) with status display. |
| [Pisces Moon OS](https://github.com/FluidFortune/pisces-moon-os) | 1.2.0 | 1.7 MB | System | About 50 apps: radio tools, media, games. Logs WiFi and Bluetooth devices nearby all the time. Built for the T-Deck Plus. |
| [Tactility](https://github.com/TactilityProject/Tactility) | 0.10.1 | 3.8 MB | System | Operating system with touch UI. Games and apps (Breakout, Snake, Doom and more) from its App Hub over WiFi. Built for the T-Deck Plus. |
| [Bruce](https://github.com/pr3y/Bruce) | 1.17 | 4.4 MB | Tools | Multi-tool for WiFi, BLE, IR, RF and more. |
| [GhostESP](https://github.com/GhostESP-Revival/GhostESP) | 2.2.2 | 3.7 MB | Tools | WiFi and Bluetooth analysis, captures for Wireshark, wardriving and apps. Only for networks you own or may test. |
| [Lilyshark](https://github.com/maxmoneycash/lilyshark) | 0.1.0-alpha.7 | 823 KB | Tools | LoRa analyzer for Meshtastic, MeshCore and RNode traffic, with captures on the SD card (alpha). Starts with a US profile: choose yours first. |
| [t-64 (C64 Emulator)](https://github.com/steitec/t-64) | 0.3.0 | 887 KB | Tools | Commodore 64 emulator: keyboard, trackball joystick, .d64 games, .crt cartridges and .t64 tapes from /c64/ on the SD card, sound. |
| [t-NES (NES Emulator)](https://github.com/steitec/t-nes) | 0.2.0 | 1.1 MB | Tools | NES emulator: keyboard as gamepad (needs the T-Keyboard firmware), .nes games from /nes/ on the SD card, battery saves and 4 save states per game, sound. |
| [t-SSH (SSH Terminal)](https://github.com/steitec/t-ssh) | 0.1.1 | 1.4 MB | Tools | SSH client like JuiceSSH: saved connections with favorites, special key bar, xterm-256color, six font sizes. |
| [t-router (WiFi Router)](https://github.com/steitec/t-router) | 0.2.0 | 1.4 MB | Tools | WiFi router with free VPN for public WiFi (no account), kill switch, QR code, fixed IPs and port forwards. All set up on the T-Deck. |
<!-- CATALOG:END -->

Your own `.bin` files can be installed from the SD card (**SD** → file → slot).

## What works

Tested on T-Deck and T-Deck Plus hardware:

- Dashboard with touch and trackball, keyboard input, dark and light theme
- Own bootloader, auto-boot, starting and switching slots
- WiFi, online catalog (updated in the background when it opens), install with sha256 check
- Install from the SD card, plain and merged images
- Meshtastic 2.8.3 (MUI): runs unmodified; its settings survive switching to the other slot and back
- Bruce 1.17 and t-64 from the catalog
- WiFi switch in the settings, time via NTP
- T-Boot updates over WiFi, including the way back from a version that crashes
- Keyboard light and sleep, with the [T-Keyboard firmware](https://github.com/steitec/t-keyboard) on the keyboard
  controller

## Limits and not yet tested

- **Two slots of 5 MB each.** Larger firmwares do not fit.
- **Don't use a firmware's own OTA update** (e.g. Meshtastic's update over app, BLE or WiFi): it writes into the
  other slot and overwrites it. Install updates through the T-Boot catalog or the SD card.
- **Back to T-Boot:** switch off and on. Only firmwares built with T-Boot's API (e.g. t-64) have a "back" entry.
- **An SD card is needed to switch slots** when a firmware keeps data in `spiffs` (e.g. Meshtastic). Without a card,
  T-Boot refuses a switch that would lose data.
- Meshtastic's factory reset also erases T-Boot's WiFi credentials and settings.
- Unmodified firmwares share the system NVS; only the `spiffs` data is kept per slot.
- HTTPS certificates are not verified; downloads are protected by the sha256 from the catalog, T-Boot's own updates by
  a signature.
- Not yet tested on hardware: MeshCore, Saitama, CAIRN, RNode, Meshtastic text UI, battery level.

## License

MIT, see [LICENSE](LICENSE). The bootloader contains Apache-2.0 code from ESP-IDF; details in
[docs/TECHNICAL.md](docs/TECHNICAL.md#license).
