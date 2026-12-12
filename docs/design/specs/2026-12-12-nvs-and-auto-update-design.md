# T-Boot 0.3.0: größerer NVS und Auto-Update – Design

Stand: 2026-12-12 · Status: Entwurf, noch nicht freigegeben

## Ziel und Warum

T-Boot soll sich über WLAN selbst aktualisieren, ohne PC und Web-Flasher. Gleichzeitig wird der NVS vergrößert: Alle
Firmwares teilen sich 24 KB, auf dem Testgerät sind 594 von 630 nutzbaren Einträgen belegt, und beim Start meldet das
Log `0x1105` (kein Platz). Läuft der NVS voll, können Einstellungen nicht mehr gespeichert werden.

Beides ändert Partitionstabelle und Bootloader. Deshalb kommt es zusammen in eine Version, damit dieser Umbau nur
einmal nötig ist.

## Ziele, Nicht-Ziele, Anti-Ziele

- **Ziele:** Update über WLAN nach Bestätigung; Rückfall auf die vorige Version, wenn die neue nicht startet; nur
  signierte Updates; NVS 48 KB; WLAN-Daten, Einstellungen, Slots und Slot-Daten überstehen den Umstieg.
- **Nicht-Ziele:** Bootloader oder Partitionstabelle über WLAN ändern; Updates ohne Nachfrage; automatische Updates der
  Firmwares in den Slots; Aufräumen alter NVS-Einträge (spätere Version); Secure Boot.
- **Anti-Ziele:** ein Gerät, das nach Update oder Stromausfall nur noch per USB zu retten ist; Daten im Storage
  formatieren, bevor eine geprüfte Kopie existiert; ein längerer Start wegen der Update-Suche.

## Ansätze

- **A – zwei T-Boot-Plätze im Wechsel (gewählt):** Das Update geht in den inaktiven Platz. Die laufende Version bleibt
  unangetastet und dient als Reserve. Der Bootloader muss sich den aktiven Platz merken.
- **B – Update-Bereich, den der Bootloader nach `factory` kopiert:** gleicher Platzbedarf, übersteht einen
  Stromausfall, aber keine fehlerhafte Version.
- **C – direkt überschreiben aus dem RAM:** braucht keinen Platz, ein Stromausfall macht T-Boot aber unbrauchbar.

## Flash-Aufteilung (Layout 2)

| Partition | Typ | Offset | Größe | Änderung |
|---|---|---|---|---|
| (alter NVS) | – | 0x9000 | 24 KB | nicht mehr in der Tabelle, bleibt als Reserve liegen |
| otadata | data/ota | 0xF000 | 8 KB | – |
| phy_init | data/phy | 0x11000 | 4 KB | – |
| tbstate | data/0x40 | 0x12000 | 8 KB | neu: Merker von Bootloader und T-Boot |
| nvs | data/nvs | 0x14000 | 48 KB | verschoben, vorher 24 KB |
| factory | app/factory | 0x20000 | 1,5 MB | T-Boot Platz 1 |
| ota_0, ota_1 | app | 0x1A0000, 0x6A0000 | je 5 MB | – |
| spiffs | data/spiffs | 0xBA0000 | 1 MB | – |
| storage | data/spiffs | 0xCA0000 | 1,875 MB | vorher 3,375 MB |
| tboot2 | app/test | 0xE80000 | 1,5 MB | neu: T-Boot Platz 2 |

Der Untertyp `test` ist gewählt, weil die Update-Funktionen fremder Firmwares nur `ota_x` beschreiben und Platz 2 damit
nicht treffen. Die Firmwares finden den NVS über die Partitionstabelle; das ist auf dem Gerät zu bestätigen.

Reserve: T-Boot 0.2.0 belegt 1.393.984 von 1.572.864 Byte je Platz, frei sind rund 175 KB.

## Merker `tbstate`

Beide Sektoren sind fortlaufende Listen aus 32-Byte-Einträgen mit Magic, Typ, Platz und CRC. Es wird nur angehängt.
Ungültige Einträge werden ignoriert, denn in diesem Bereich können auf Altgeräten noch Reste früherer Firmwares stehen.

- **Sektor 0 (0x12000), Startwahl:** `TRIAL`, `ATTEMPT`, `CONFIRM`, `REJECT`. Ohne gültigen Eintrag gilt Platz 1. Das
  Flashen per USB leert diesen Sektor, damit die frisch geflashte Version in Platz 1 auch startet.
- **Sektor 1 (0x13000), Umzug:** `NVS_DONE`, `STORAGE_DONE`. Wird beim Update per USB nie beschrieben.

Ist Sektor 0 fast voll, schreibt T-Boot ihn neu. Fällt genau dann der Strom aus, startet Platz 1, also höchstens die
ältere Version. Die Auswertung der Listen ist reines C, von Bootloader und T-Boot gemeinsam genutzt und auf dem PC
testbar.

## Bootloader

Die heutige Regel bleibt: Ein harter Reset startet T-Boot, ein weicher folgt otadata. Neu davor:

1. **NVS-Umzug**, falls `NVS_DONE` fehlt: neuen Bereich löschen, die 24 KB von 0x9000 kopieren, vergleichen, `NVS_DONE`
   anhängen. Bei Stromausfall beginnt der Schritt von vorn, das Original bleibt unverändert. Ist der alte Bereich kein
   gültiger NVS, bleibt der neue leer. Der Umzug muss hier passieren, weil Arduino den NVS schon vor `setup()` öffnet.
2. **Aktiven Platz bestimmen** aus Sektor 0. Läuft ein Probestart, wird vorher `ATTEMPT` angehängt. Nach 3 Versuchen ohne
   `CONFIRM` wird `REJECT` geschrieben und der andere Platz genommen.
3. **Aktiven Platz prüfen** (SHA-256 des Images). Ist er ungültig, den anderen nehmen.
4. In der geladenen Partitionsliste `factory` auf den aktiven und `test` auf den anderen Platz setzen. Alle vorhandenen
   Wege zurück zu T-Boot führen dadurch ohne weitere Änderung zum aktiven Platz.

Schritt 3 ist nötig, weil ESP-IDF bei ungültigem `factory` zuerst die Slots probiert und erst danach `test`.

Regel 4 gilt auch für bereits installierte Firmwares mit TBootApi: `tbootReturnToLauncher()` löscht otadata und landet
beim aktiven T-Boot. Es prüft aber vorher das Image in Platz 1. Platz 1 darf deshalb nicht dauerhaft ungültig bleiben,
siehe „Abgebrochener Download“.

## Umzug des Storage

LittleFS lässt sich nicht verkleinern. T-Boot zieht die Dateien beim ersten Start von 0.3.0 um, bevor es `storage`
einbindet. Auf dem Testgerät sind 48 KB belegt. Dort liegen die Zuordnung der `spiffs`-Daten zu den Slots und, falls
vorhanden, die gespeicherten Verbindungen und Host-Schlüssel von t-SSH.

1. Das alte Dateisystem (0xCA0000, 3,375 MB) nur lesend öffnen. Dazu dient eine eigene, nur lesende LittleFS-Kopie, weil
   die Arduino-Version keine Header mitliefert.
2. Alle Dateien als Archiv mit SHA-256 in den PSRAM lesen.
3. Im Bereich von Platz 2 einen zusammenhängenden Abschnitt suchen, den das alte Dateisystem nicht belegt. Das Archiv
   dort ablegen und zurücklesen. Findet sich keiner, das Archiv auf die SD-Karte schreiben (`/tboot/storage-backup.bin`).
4. Erst danach `storage` in neuer Größe formatieren, Dateien zurückschreiben, vergleichen, `STORAGE_DONE` anhängen.

Bei Stromausfall vor Schritt 4 ist nichts verändert. Danach findet T-Boot beim nächsten Start das gültige Archiv und
wiederholt Schritt 4. Platz 2 wird erst nach `STORAGE_DONE` für Updates freigegeben.

Sonderfälle:
- **Weder freier Abschnitt noch SD-Karte:** Es wird nichts formatiert. T-Boot bittet um eine SD-Karte; bis dahin starten
  keine Slots, weil die Zuordnung der `spiffs`-Daten fehlt.
- **Mehr Daten, als in den neuen Storage passen:** Das Archiv geht auf die SD-Karte. T-Boot stellt `/system`, dann die
  Slots und `/shared` so weit wie möglich wieder her und nennt, was fehlt.
- **Kein lesbares Dateisystem:** neu formatieren, wie heute.

`LittleFS.begin()` darf in 0.3.0 nicht mehr von selbst formatieren, bevor dieser Ablauf beendet ist.

## Auto-Update

**Suche.** Ist WLAN verbunden, lädt T-Boot im Hintergrund
`https://steitec.github.io/t-boot/update.json`, höchstens einmal je Start. Der Start und Auto-Boot warten nicht darauf.
Weil T-Boot mit Auto-Boot oft nur wenige Sekunden läuft, wird eine gefundene Version im NVS gemerkt und beim nächsten
Start sofort angezeigt. Es werden keine Gerätedaten übertragen.

**Inhalt von `update.json`:** `layout`, `version`, `size`, `sha256`, `url`, `notes`, `signature`.

**Signatur.** ECDSA P-256 über den festen Text aus Kennung, Layout, Version, Größe und SHA-256. Der öffentliche Schlüssel
steckt in T-Boot. Geprüft wird die Signatur vor dem Download und der SHA-256 des Images danach. T-Boot bietet nur
Versionen an, die neuer als die laufende sind. Entwicklungs-Builds (`-dirty`, Commits nach einem Tag) zählen nicht als
älter als ihr Tag. Passt `layout` nicht, verweist T-Boot auf den Web-Flasher.

**Bedienung.**

```
Dashboard:  [ Update 0.3.1 available ]         (nur wenn vorhanden)

  Update T-Boot?                       Updating T-Boot
  0.3.0 -> 0.3.1                       [=======>      ] 52 %
  - Fixed ...                          Your firmwares are not changed.
  [ Update ]  [ Later ]
```

In den Settings kommen unter „About“ der Schalter **Check for updates** (Standard: an) und der Knopf **Check now** dazu.
„Later“ blendet den Hinweis bis zum nächsten Start aus. Während des Updates kein Sleep, WLAN bleibt an.

**Installation.**
1. Inaktiven Platz löschen, Image laden und schreiben, SHA-256 und Image-Format prüfen.
2. `TRIAL` für diesen Platz anhängen, otadata löschen, neu starten.
3. Die neue Version hängt `CONFIRM` an, sobald NVS, Storage und Oberfläche laufen und die Hauptschleife 3 s gearbeitet
   hat, spätestens aber vor dem Start eines Slots. Danach meldet sie einmal „Updated to 0.3.1“.
4. Nach einem Rückfall meldet die alte Version „Update to 0.3.1 failed, still on 0.3.0“ und bietet diese Version nur noch
   über „Check now“ an.

**Abgebrochener Download.** Die laufende Version bleibt aktiv. Der inaktive Platz ist dann ungültig. T-Boot kopiert die
laufende Version hinein, beim Abbruch sofort oder sonst beim nächsten Start. So gibt es wieder eine Reserve, und
`tbootReturnToLauncher()` funktioniert weiter. Solange Platz 1 ungültig ist, führt nur Aus- und Einschalten zurück.

## Schlüssel und Release-Ablauf

- Der private Schlüssel wird auf dem PC des Maintainers erzeugt und mit Passphrase geschützt, außerhalb des Repos. Eine
  Kopie kommt in den Passwortmanager. Er kommt weder auf GitHub noch in eine Action.
- Geht er verloren, braucht es einmal ein Update per USB mit neuem Schlüssel. Wird er gestohlen, ebenso.
- Ein neues Skript erzeugt und signiert `update.json` und prüft die Signatur mit dem öffentlichen Schlüssel aus dem
  Quelltext. `publish_web_flasher.sh` legt die Datei zusammen mit dem Image ab. Erst damit wird ein Update angeboten.

## Flashen per USB

- **Web-Flasher „Update“** schreibt künftig Bootloader, Partitionstabelle, leeren Sektor 0 und T-Boot in Platz 1. Nicht
  beschrieben werden alter NVS, Sektor 1 und der neue NVS. Das gilt für den Umstieg von 0.2.0 und für spätere Updates.
- **„Install“** löscht wie bisher den gesamten Bereich unter T-Boot, also auch beide NVS-Bereiche.
- **`pio run -t upload`** schreibt dasselbe wie „Update“ und zusätzlich leere otadata.
- **esptool:** Wer nur das Update-Image nach 0x20000 schreibt, muss auch Sektor 0 leeren. Die Release Notes nennen den
  vollständigen Befehl.
- Kommt 0.3.0 auf ein Gerät mit alter Partitionstabelle, erkennt es das am fehlenden `tbstate`. Es läuft dann wie 0.2.0,
  zieht nichts um und verweist auf den Web-Flasher.
- Zurück auf 0.2.0 geht nur per „Install“ und verliert WLAN-Daten, Einstellungen und Storage. Das steht in den Release
  Notes.

## Tests

**Auf dem PC:** Auswertung der Merker einschließlich abgeschnittener und fremder Einträge, Versionsvergleich, Signatur
(gültig, verändert, falscher Schlüssel), Archiv und Suche nach dem freien Abschnitt.

**Auf dem T-Deck,** nach einem vollständigen Abbild des Flashs als Rückweg:
1. Umstieg von 0.2.0: WLAN, Einstellungen, Slots, t-64-Daten und eine Testverbindung in t-SSH bleiben erhalten.
2. Reset mitten in NVS-Umzug, Storage-Umzug und Download; danach startet T-Boot ohne Datenverlust.
3. Update 1 → 2 und 2 → 1. Rückfall mit einem absichtlich abstürzenden Testbuild.
4. Rückkehr aus t-64 zu T-Boot, wenn Platz 2 aktiv ist und wenn Platz 1 gerade ungültig war.
5. Web-Flasher „Update“, während Platz 2 aktiv ist: Die geflashte Version startet.
6. Meshtastic startet und behält seine Daten.
7. Verändertes Image, falsche Signatur und ältere Version werden abgelehnt.

Für die Tests lassen sich Update-Adresse und Schlüssel beim Bauen ersetzen. Release-Builds nutzen immer die festen Werte.

## Reihenfolge

1. Merker, Bootloader und neue Aufteilung mit NVS-Umzug
2. Storage-Umzug
3. Update-Suche, Signatur, Installation, Rückfall
4. Oberfläche, Web-Flasher, Skripte, README, Wiki
5. Gerätetests, Release 0.3.0; danach 0.3.1 als erstes echtes Update über WLAN

## Dem Umsetzer überlassen

Genaue Texte, Dateiaufteilung, Archivformat und Anzeige des Fortschritts beim Umzug.
