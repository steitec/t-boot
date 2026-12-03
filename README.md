# T-Boot – Mini-OS für das LilyGO T-Deck

Launcher mit LVGL-Oberfläche, 3 Firmware-Slots, Online-Katalog, SD-Installation
und Datenbereichen pro Slot. Umgesetzt nach `spec.odt`.

## Bauen & Flashen

```bash
pio run                 # bauen
pio run -t upload       # Bootloader + Partitionstabelle + leeres otadata + Launcher flashen
pio device monitor
```

Benötigt PlatformIO (espressif32 6.9.0, Arduino-Core 2.0.17). Bibliotheken:
LVGL 9.2, TFT_eSPI, ArduinoJson 7.

`scripts/tboot_flash.py` passt den Upload an die Partitionstabelle an:
- Launcher wird nach `0x20000` (factory) geflasht.
- Statt `boot_app0.bin` (läge bei `0xE000` mitten in `nvs` und würde `ota_0` als Boot-Slot setzen)
  wird ein leeres otadata nach `0xF000` geschrieben, damit der Bootloader den Launcher startet.

## Partitionen (16 MB)

| Partition | Offset | Größe | Inhalt |
|---|---|---|---|
| nvs | 0x9000 | 24 KB | System-NVS (WLAN, Settings, Slot-Metadaten) |
| otadata | 0xF000 | 8 KB | Boot-Zeiger |
| factory | 0x20000 | 1.5 MB | T-Boot (aktuell ~85 % belegt) |
| ota_0/1/2 | 0x1A0000 / 0x520000 / 0x8A0000 | je 3.5 MB | Firmware-Slots 1–3 |
| storage | 0xC20000 | ~3.9 MB | LittleFS: `/system`, `/slot0..2`, `/shared` |

Subtyp von `storage` ist `spiffs` (so erwartet es der LittleFS-Treiber von Arduino); Label ist `storage`.

## Projektstruktur

```
src/app/        App (Ablauf), BootManager (Slots + Boot-Zeiger), Settings
src/ui/         UIManager, components/ (Statusleiste, Dialoge), screens/
src/net/        WiFiManager, CatalogClient (JSON-Katalog + Cache)
src/storage/    LittleFSManager, SlotStorage (Isolation)
src/installer/  FirmwareInstaller (SD/HTTP(S) -> esp_ota_* in Slot)
src/hardware/   Display (ST7789 + LVGL), Input (Touch GT911, Tastatur, Trackball), Power
lib/TBootApi/   Header für Firmwares, die mit T-Boot zusammenarbeiten
include/        config.h (Pins, URLs, Tunables), lv_conf.h
```

## Bedienung

- **Dashboard:** 3 Slot-Kacheln. Tippen/Trackball-Klick startet, langes Drücken öffnet das Menü
  (Start, Update, Delete, Info). Unten: Catalog, SD, Slots, Settings.
- **Catalog:** Suche + Kategorie-Filter, Detailseite mit Changelog und „Slot 1/2/3“.
- **SD:** `.bin`-Dateien auswählen → Slot wählen → installieren.
- **Slots:** Belegung (Flash + Datenordner), Start/Ersetzen/Löschen/Daten löschen.
- **Settings:** WLAN (Scan + Passwort über die Tastatur), Auto-Boot + Timeout, Dark/Light, Storage formatieren.
- Trackball hoch/links = vorheriges, runter/rechts = nächstes Element, Klick = Enter.

Der Installer nimmt reine App-Images und „merged“-Images (Bootloader + Partitionstabelle + App ab `0x10000`)
an; bei letzteren wird nur die App geschrieben. Enthält der Katalog einen `sha256`, wird die Datei damit geprüft
und bei Abweichung verworfen. TLS-Zertifikate werden **nicht** geprüft, die Integrität hängt also am `sha256`.

Katalogformat: `docs/catalog.example.json`. Die URL steht in `include/config.h` (`CATALOG_URL`) und ist ein Platzhalter.

## Boot-Ablauf – wichtige Abweichung vom Dokument

Das Dokument geht davon aus, dass der Bootloader immer zuerst die factory-Partition lädt.
**Das stimmt beim Standard-Bootloader nicht:** Sobald otadata auf einen Slot zeigt, startet der Bootloader
diesen Slot direkt. T-Boot läuft also nur, wenn

1. otadata leer ist (Erstinstallation, oder nach „Zurück zum Launcher“), oder
2. eine Firmware per `tbootReturnToLauncher()` (TBootApi) zurückspringt, oder
3. man otadata manuell löscht: `esptool.py --chip esp32s3 erase_region 0xF000 0x2000`.

Umgesetzt ist: Start eines Slots = Boot-Zeiger setzen + Neustart. Wenn T-Boot läuft, gilt der Ablauf aus dem
Dokument (Taste während des Splash halten → im Launcher bleiben, sonst Auto-Boot mit Countdown, falls aktiviert).

Damit „Taste beim Einschalten → Launcher“ für **jede** Firmware klappt, braucht es einen eigenen Bootloader
(ESP-IDF-Bootloader-Hook, der z. B. den Trackball-Klick nach dem Reset abfragt und dann factory bootet).
Das ist der nächste sinnvolle Schritt und mit dem Arduino-Build allein nicht möglich.

## Datenisolation

- LittleFS-Ordner `/slotN` pro Slot, `/shared` für gemeinsame Daten.
- NVS-Namespace `nvs_slotN` pro Slot (wird bei „Daten löschen“ mitgelöscht).
- Vor dem Start schreibt T-Boot den aktiven Slot nach NVS (`tboot/active`) und `/system/active_slot`.

Das wirkt nur bei Firmwares, die mitspielen (`lib/TBootApi/src/TBootApi.h`: `tbootDataDir()`,
`tbootNvsNamespace()`). Unveränderte Firmwares nutzen weiter den Standard-NVS und ihr eigenes Dateisystem-Label
(oft `spiffs`, das es hier nicht gibt). Transparente Isolation ohne Firmware-Anpassung ist – wie im Dokument
beschrieben – der schwierigste Teil und noch nicht umgesetzt.

## Stand

Am 2026-12-03 auf einem T-Deck geprüft: Start bis zum Dashboard, Display-Farben, Touch-Ausrichtung und
Trackball-Navigation funktionieren; der Speicher wird beim ersten Start formatiert.

Noch nicht auf Hardware geprüft:

- Installieren von SD-Karte und aus dem Katalog, Starten eines Slots, Rückkehr per `tbootReturnToLauncher()`
- WLAN-Verbindung, Uhrzeit per NTP, Akkuanzeige
- SD-Karte und Display gleichzeitig am gemeinsamen SPI-Bus

Hinweis zu TFT_eSPI: Auf dem ESP32-S3 mit Arduino-Core 2.0.x ist `-D USE_FSPI_PORT` nötig, sonst stürzt
das Gerät beim Display-Start ab (schwarzes Display, Neustartschleife).

Die UI ist auf Englisch, weil die eingebauten LVGL-Schriften keine Umlaute enthalten
(für Deutsch: Schrift mit `lv_font_conv` inkl. äöüß erzeugen).
