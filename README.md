# StarPhone Calendar

Der Kalender von [StarPhone Pro Max](https://www.nexusmods.com/starfield/mods/18959) (Starfield), erweitert um Termine
mit Uhrzeit, Ort, Beschreibung, Farbe und Erinnerung. Die Monatsansicht sieht aus wie im Original. Tage mit Terminen
tragen farbige Punkte.

Eigenes SFSE-Plugin (`StarPhoneCalendar.dll`) über die App-Schnittstelle des Handys
([`include/StarPhoneAPI.h`](include/StarPhoneAPI.h)). Schreibmodus und Zeichenfläche stammen aus StarPhone Notes.

## Installation

ZIP mit MO2 / Vortex installieren oder in den Starfield-Ordner entpacken. Danach liegt
`Data\SFSE\Plugins\StarPhoneCalendar.dll` an seinem Platz. Voraussetzungen: SFSE und StarPhone Pro Max.

## Bedienung

| Ansicht | Tasten |
|---|---|
| Monat | Pfeile wählen den Tag, am Rand geht es in den nächsten / vorigen Monat. Enter öffnet den Tag |
| Tag | ↑↓ Termin, ←→ Hinzufügen / Bearbeiten / Löschen, Enter führt aus |
| Termin | ↑↓ Zeile, ←→ ändert. Enter schreibt (Titel, Ort, Beschreibung) oder wechselt Tag / Monat und Stunde / Minute. Beim Ort übernimmt → den aktuellen Standort |
| Schreiben | Tastatur wie gewohnt, mit Controller eine Bildschirmtastatur. Esc / B beendet, Strg+Enter speichert |

Einstellungen: im StarPhone unter *Einstellungen > App-Einstellungen*.

**Erinnerungen** kommen als Nachricht ins StarPhone, bei weggestecktem Gerät zusätzlich als Zeile im HUD. Was beim
Warten oder Schlafen übersprungen wurde, kommt direkt danach.

**Speicherung:** pro Charakter im App-Speicher des Handys, höchstens 950 Termine.

## Platz des Original-Kalenders

Die Schnittstelle kann eingebaute Apps nicht ausblenden. Das Plugin sucht deshalb beim Start die App-Liste im Speicher
von `PhoneTest.dll` und tauscht den Eintrag `calendar` gegen den eigenen (`src/core/tile.*`). Es ändert nur etwas, wenn
genau eine Liste gefunden wird und jeder Eintrag darin stimmt. Sonst bleiben beide Kalender sichtbar, und
`StarPhoneCalendar.log` sagt es. Dateien des StarPhone werden nie verändert.

## Lizenzhinweis

Die Monatsansicht bildet `apps/calendar.cpp` von StarPhone Pro Max nach (GPL-3.0). Bei einer Veröffentlichung gehört
dieses Plugin deshalb ebenfalls unter GPL-3.0.

## Bauen und Testen

```
xmake config -y --mode=releasedbg --toolchain=msvc
xmake build StarPhoneCalendar
xmake build CalendarTest
xmake run CalendarTest %TEMP%\calendar-scratch
```
