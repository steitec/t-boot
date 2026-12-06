# SD-Browser: Dateien verschieben und löschen – Design

Stand: 2026-12-06

## Ziel und Warum

Im SD-Browser von T-Boot sollen Dateien und Ordner verschoben und gelöscht werden können, ohne die Karte am PC
aufzuräumen (es gibt keinen Kartenleser). Anlass: der Kartenordner `/maps/dark-matter-brown` soll weg. Die
Sicherungen der Slots dürfen dabei nicht versehentlich zerstört werden.

## Ziele, Nicht-Ziele

- Ziele: alle Dateien anzeigen; Verschieben und Löschen von Dateien und Ordnern (rekursiv); Nachfrage vor dem
  Löschen; `/tboot` (Slot-Sicherungen `/tboot/spiffs/slotN.bin`) ist schreibgeschützt.
- Nicht-Ziele: Umbenennen, Kopieren, neue Ordner anlegen, Mehrfachauswahl.
- Anti-Ziel: ein Löschen großer Ordner, bei dem das Gerät einfriert oder per Watchdog neu startet.

## Ansätze

- **A – Aktionsmenü + Ausschneiden/Einfügen** (gewählt): Menü pro Eintrag, „Move“ merkt das Element, im Zielordner
  erscheint „Paste here“. Mit Trackball und Klick bedienbar, vertrautes Muster.
- B – eigener Ordner-Auswahldialog für „Move“: ein zweiter Browser im Browser, mehr Code, nicht einfacher.
- Reine Tastenkürzel: unsichtbar, daher nicht als einzige Bedienung.

## Bedienung

- Liste zeigt alle Ordner und Dateien (versteckte `.`-Einträge weiterhin nicht), Dateien mit Größe; `.bin` behält
  das Firmware-Symbol.
- Klick auf Ordner: öffnen (wie bisher). Klick auf Datei: Aktionsmenü. Long-Press auf Ordner oder Datei:
  Aktionsmenü (wie die Kacheln im Dashboard).
- Aktionsmenü (`Dialogs::list`): „Install“ (nur `.bin`), „Move“, „Delete“.
- Delete: Nachfrage per `Dialogs::choice` („Delete <Pfad>?“ bzw. „Delete <Pfad> and everything in it?“,
  Buttons Cancel/Delete, Fokus auf Cancel). Danach Busy-Dialog mit laufender Zahl gelöschter Einträge.
- Move: Element wird gemerkt; über der Liste erscheint eine Zeile „Paste <Name> here“ und „Cancel move“, solange
  ein Element gemerkt ist. Einfügen per `SD.rename()` (gleiche Karte, daher schnell, auch für Ordner). Abgelehnt mit
  Meldung, wenn das Ziel schon existiert oder ein Ordner in sich selbst/seinen Unterordner verschoben würde.

## Schreibschutz

Geschützt ist `/tboot` samt Inhalt: dort keine Menüpunkte Move/Delete, kein „Paste here“ in `/tboot` oder
darunter, und `/tboot` selbst kann weder gelöscht noch verschoben werden. Die Prüfung liegt in der
Lösch-/Verschiebe-Funktion selbst (nicht nur im Menü), damit kein Weg daran vorbeiführt. Grenze: gilt nur in
T-Boot; Firmwares und PCs können weiter zugreifen.

## Große Ordner

- Rekursives Löschen iterativ (kein tiefer Rekursionsstack), mit `SpiBus::Guard` je Schritt, `lv_timer_handler()`
  und Fortschritt alle ~50 Einträge, damit Anzeige und Watchdog bedient werden.
- Listen werden auf 200 Einträge begrenzt, darunter „… and N more“.

## Dem Umsetzer überlassen

Platz der Hilfsfunktionen (Vorschlag: `SdCard`), genaue Texte, Fehlermeldungen bei SD-Fehlern.
