# Meshtastic in T-Boot – Design

Stand: 2026-12-04

## Ziel und Warum

Die offizielle Meshtastic-Firmware für das T-Deck soll **unverändert** in einem T-Boot-Slot laufen, mit der
grafischen Oberfläche MUI (`firmware-t-deck-tft-<version>.bin`). Unverändert, damit neue Meshtastic-Versionen
ohne Nacharbeit (kein eigener Build, kein Patch-Script) eingespielt werden können. Die Meshtastic-Konfiguration
(Kanäle, Schlüssel, Knotenliste) muss Neustarts und Wechsel zwischen Firmwares überstehen und soll auf der
SD-Karte gesichert werden.

## Ausgangslage (geprüft an Release 2.8.3)

| Image | Größe |
|---|---|
| `firmware-t-deck-tft-2.8.3…bin` (MUI) | 4 044 064 B (~3,86 MiB) |
| `firmware-t-deck-tft-2.8.3…factory.bin` (merged) | 4 109 600 B |
| `firmware-t-deck-2.8.3…bin` (Text-UI) | 2 433 872 B |

- Heutige Slots: 3 × 3,5 MiB (`0x380000`) → MUI passt nicht.
- Meshtastic mountet LittleFS mit `LittleFS.begin(true)` → Partitionslabel `spiffs` (Arduino-Standard), formatiert bei
  Fehlschlag. Das Label steht fest im Code; auf SD umlenken geht ohne Änderung am Image nicht.
- Meshtastics eigene Tabelle: `app0` 6,25 MiB, `app1` 6,25 MiB (OTA-Loader `mt-esp32s3-ota.bin`), `spiffs` 3,375 MiB,
  `coredump`. Die Firmware liest zur Laufzeit aber die Tabelle im Flash, also die von T-Boot.
- Releases gibt es nur als Sammel-ZIP für alle ESP32-S3-Boards (~240 MB) → Installation über SD.

## Nicht-Ziele / Anti-Ziele

- Kein eigener Meshtastic-Build, kein Patchen des Images, kein Update-Script.
- Keine Meshtastic-Installation aus dem Online-Katalog (ZIP zu groß fürs Gerät).
- Meshtastics eigenes OTA-Update (BLE/WLAN) wird nicht unterstützt.
- Anti-Ziel: Meshtastic verliert bei normalem Gebrauch (Neustart, Wechsel zu T-Boot und zurück) seine Konfiguration.
- Anti-Ziel: Eine andere Firmware, die ebenfalls `spiffs` nutzt, überschreibt still die Meshtastic-Daten.

## Wege (betrachtet)

1. **Standard-UI, 3 Slots bleiben**, nur `spiffs`-Partition neu. Kleinste Änderung, aber ohne MUI.
2. **MUI, 2 Slots à 5 MiB** + `spiffs` 1 MiB + `storage` ~3,4 MiB. **Gewählt.**
3. Gemischt (1 × 5 MiB + 2 × 3,5 MiB): `storage` schrumpft auf ~1,4 MiB.
4. Image anpassen (Label/SD per Build oder Binär-Patch): verworfen, da 2 ohne Änderung auskommt.

## Design

### 1. Neue Partitionstabelle (`partitions.csv`)

| Name | Typ | Subtyp | Offset | Größe |
|---|---|---|---|---|
| nvs | data | nvs | 0x9000 | 0x6000 |
| otadata | data | ota | 0xF000 | 0x2000 |
| phy_init | data | phy | 0x11000 | 0x1000 |
| factory | app | factory | 0x20000 | 0x180000 |
| ota_0 | app | ota_0 | 0x1A0000 | 0x500000 |
| ota_1 | app | ota_1 | 0x6A0000 | 0x500000 |
| spiffs | data | spiffs | 0xBA0000 | 0x100000 |
| storage | data | spiffs | 0xCA0000 | 0x360000 |

- `SLOT_COUNT` → 2. UI-Schleifen hängen schon an `SLOT_COUNT`; Layouts (Dashboard-Kacheln u. a.) für 2 Slots prüfen.
- Bootloader, otadata-Offset und `scripts/tboot_flash.py` bleiben gleich (Offsets dort nicht von Slots abhängig).
- Migration: Nach dem Flashen mit neuer Tabelle sind die Slots leer bzw. ungültig, `storage` wird beim ersten
  Start formatiert (vorhandenes Verhalten). Veraltete NVS-Metadaten von Slot-Index 2 (`tboot_slots`) werden beim Start
  einmalig gelöscht. Im README vermerken.

### 2. `spiffs`-Partition: Besitzer und Sicherung auf SD

Die Partition `spiffs` gehört immer genau einem Slot („Besitzer“, -1 = keiner/leer).
T-Boot behandelt den Inhalt als Rohdaten (1 MiB), ohne ihn zu mounten.

*Entscheidung des Umsetzers (Designentwurf):* Besitzer und zuletzt gestarteter Slot liegen **nicht nur in NVS**, sondern
in `/system/spiffs_owner` und `/system/last_launched` auf T-Boots eigener `storage`-Partition. Grund: Meshtastics
Werksreset ruft auf dem ESP32 `nvs_flash_erase()` auf und löscht damit die komplette NVS, auch `tboot/*`. `storage`
fasst Meshtastic nicht an. `tboot/active` in NVS wird für TBootApi weiter geschrieben. Folge eines Meshtastic-Werksresets
für T-Boot: WLAN-Zugang und T-Boot-Einstellungen fallen auf Standard zurück, Slot-Namen auf die Werte aus dem Image
(im README vermerken).

- **Sichern:** Beim Start von T-Boot (nach hartem Reset) gilt der vorher aktive Slot (NVS `tboot/active`, gelesen
  *bevor* `markActive(-1)` ihn überschreibt). Ist dieser Slot Besitzer und eine SD-Karte vorhanden, kopiert T-Boot die
  Partition nach `/tboot/spiffs/slotN.bin` auf SD (erst in `.tmp` schreiben, dann umbenennen). Dauer: wenige Sekunden,
  Hinweis auf dem Splash/Countdown. Das gilt auch, wenn eine Firmware per TBootApi weich zurückspringt.
- **Wiederherstellen:** Vor dem Start eines Slots M, wenn Besitzer ≠ M:
  - aktuellen Inhalt sichern, falls der bisherige Besitzer noch keine aktuelle Sicherung hat (s. o.),
  - existiert `/tboot/spiffs/slotM.bin` → in die Partition schreiben, sonst Partition löschen (Firmware formatiert selbst),
  - Besitzer = M setzen.
- **Ohne SD-Karte** (*Entscheidung Designentwurf*): Ein Besitzerwechsel ist nur mit SD-Karte möglich. Fehlt sie,
  meldet T-Boot „SD-Karte einlegen, um zwischen Slot X und Slot M zu wechseln“ und startet nicht. Grund: Ein Start ohne
  Wiederherstellen würde frische Daten erzeugen, die beim nächsten Sichern die echte Sicherung von M überschreiben.
  Ohne Wechsel (gleicher Slot oder Besitzer = -1) startet es ohne SD und ohne Rückfrage. Auto-Boot verhält sich gleich
  (Meldung statt Start).
- **Daten löschen / Slot löschen mit Daten:** löscht zusätzlich die SD-Sicherung des Slots und, falls Besitzer, die
  Partition (Besitzer = -1).
- **Ersetzen eines Slots (neue Firmware drüber):** Daten bleiben (wie heute bei `/slotN`). Update von Meshtastic
  behält damit die Konfiguration.

Das gilt für jede Firmware, nicht nur Meshtastic. Firmwares, die `spiffs` nicht nutzen, verursachen nur eine Sicherung
einer unveränderten Partition; optimierbar (Prüfsumme vergleichen), aber nicht nötig.

### 3. Installation

Wie heute über SD: `firmware-t-deck-tft-<version>.bin` oder `.factory.bin` (merged) in Slot 1 oder 2. Größenprüfung
gegen die Slotgröße existiert bereits. README beschreibt, welche Datei aus dem Release-ZIP zu nehmen ist.

### 4. Bekannte Einschränkungen (README)

- Meshtastic-OTA (Update per App/BLE/WLAN) nicht benutzen: es setzt otadata auf `ota_1` und schreibt dorthin →
  trifft den anderen Slot. Updates nur über T-Boot.
- Das Meshtastic-LittleFS-Image (`littlefs-t-deck-tft-…bin`, Web-Oberfläche u. a.) wird nicht eingespielt; Meshtastic
  formatiert die leere Partition selbst. Ob MUI ohne diese Dateien voll funktioniert, wird auf Hardware geprüft.
- Zurück zu T-Boot: Aus- und wieder einschalten.

## Reihenfolge der Umsetzung

*Entscheidung Designentwurf:* Zuerst nur Partitionstabelle + `SLOT_COUNT` umsetzen und Meshtastic MUI auf dem Gerät
prüfen (läuft MUI ohne Meshtastics LittleFS-Image, reicht 1 MiB, bleibt die Konfiguration über Neustarts). Erst danach
die Sicherung auf SD bauen. Reicht 1 MiB nicht, wird `spiffs` auf Kosten von `storage` vergrößert, bevor irgendetwas
anderes darauf aufbaut, sodass es bei einer Migration bleibt. Braucht MUI zwingend das LittleFS-Image, kommt das
zurück auf den Tisch.

## Prüfung auf Hardware

1. Neue Tabelle flashen, T-Boot startet, 2 Slots sichtbar, `storage` formatiert.
2. MUI-Image von SD in Slot 1 installieren, starten, Meshtastic einrichten (Region, Kanal).
3. Aus/ein → T-Boot sichert nach SD → Slot 1 wieder starten → Konfiguration noch da.
4. `examples/slot-test` in Slot 2, starten, zurück, Slot 1 starten → Meshtastic-Konfiguration noch da.
5. Ohne SD-Karte Besitzerwechsel → Meldung, kein Start; gleicher Slot startet ohne SD.
6. Meshtastic-Werksreset → T-Boot erkennt Besitzer weiterhin, nächster Wechsel sichert korrekt.

## Dem Umsetzer überlassen

- Wo genau die Sicherung im Startablauf läuft (vor oder während Auto-Boot-Countdown) und wie der Fortschritt angezeigt wird.
- Modulname/-ort für die spiffs-Verwaltung (Vorschlag: `src/storage/SpiffsVault`).
- SD-Initialisierung gemeinsam nutzen (heute in `FileBrowserScreen`), damit Display-SPI und SD sich nicht stören.
