# IZL 3 für FreeGEOS – neue deutsche und englische Fassung

[English](README.en.md) · [Analyse des Originals](docs/ANALYSE.md) ·
[Sprachreferenz](docs/SPRACHREFERENZ.md) · [Fahrplan](docs/FAHRPLAN.md)

IZL ist eine kleine, leicht erlernbare Skriptsprache, die direkt unter GEOS
läuft: Knöpfe, Menüpunkte, Eingabefelder und einfache Grafik mit wenigen
Zeilen. Das Original **IZL 2.0** stammt von Feras Information Technologies
(1995) und war Freeware; einen Quelltext gibt es nicht.

Dieses Projekt baut IZL neu – Programm für Programm verträglich mit
IZL 2.0, aber ohne dessen Schwächen:

| Problem in IZL 2.0 | IZL 3 |
|---|---|
| Kommazahlen und Funktionen mit mehreren Argumenten gehen nur unter „amerikanisch“ eingestelltem GEOS (oder mit dem Kernel-Patch `IZLU201`) | eigener Ausdrucksauswerter: Quelltext immer mit `.` und `,`, egal wie GEOS eingestellt ist |
| Zahlen erscheinen nie im deutschen Format | deutsche Fassung zeigt `3,5` und `1.234,50`, versteht Eingaben wie `1.234,5` |
| Programmfenster unnötig groß | Fenster nach Inhalt |
| Statusfenster öffnet sich immer | nur Fehlermeldungen, Trace auf Wunsch |

Die Ursache des Zahlenproblems und alles Weitere zum Aufbau des Originals
stehen in [docs/ANALYSE.md](docs/ANALYSE.md).

## IZL für FreeGEOS (Version 3.2)

![Mehrwertsteuer-Rechner, deutsch](bilder/01-mwst-deutsch.png)
![dasselbe in der englischen Fassung](bilder/02-mwst-englisch.png)
![Zeigerinstrument (IZL-Magazin)](bilder/03-zeigerinstrument.png)
![Poker-Automat aus IZL 2.0](bilder/04-poker.png)

### Installation

1. [`freegeos/fertig/izl.geo`](freegeos/fertig/izl.geo) (deutsch) und/oder
   [`freegeos/fertig/izlen.geo`](freegeos/fertig/izlen.geo) (englisch) in den
   Ordner `WORLD` der FreeGEOS-Installation kopieren.
2. IZL-Programme (`*.IZL`, Textdateien) z. B. nach `DOCUMENT\IZL-APPS` legen.
3. **IZL** im GeoManager starten, *Datei > Programm öffnen…* (Strg+O).

### Ein neues Programm schreiben

*Datei > Neues Programm…* (Strg+N) fragt nach einem Namen (bis 8 Zeichen),
legt `NAME.IZL` mit einem kleinen lauffähigen Beispiel in
`DOCUMENT\IZL-APPS` an, lädt es und öffnet es im **Text-Editor** von
FreeGEOS. Dort ändern, speichern und in IZL *Datei > Neu starten* (Strg+R)
wählen – IZL liest die Datei dann neu ein.

IZL-Programme sind Textdateien. Der Text-Editor von FreeGEOS (und schon
IZL 2.0) schreibt sie als DOS-Textdateien in der Codepage des Systems;
IZL setzt Umlaute beim Laden vom DOS- in den GEOS-Zeichensatz um.
Seit 3.2 erkennt IZL beim Laden außerdem gültiges UTF-8, wie es der
Windows- oder Linux-Editor schreibt (auch mit BOM am Anfang), und setzt
es ebenfalls richtig um – Umlaute stimmen auf beiden Wegen. Die
Dateinamen müssen unter DOS ins 8.3-Schema passen (höchstens acht
Zeichen plus `.IZL`), zum Beispiel `WEIHNACH.IZL`.

Optionale Einträge in der `GEOS.INI`:

```
[IZL]
IZL_DIR = C:\ENSEMBLE\DOCUMENT\IZL     ; Startordner der Dateiauswahl
autostart = C:\ENSEMBLE\DOCUMENT\IZL\MWST.IZL   ; Programm beim Start laden
```

### Was die neue Fassung anders macht (Bernds drei Punkte)

1. Das Fenster ist **nur so groß wie das Programm**.
2. **Kein Statusfenster** mehr. Fehler erscheinen als Meldung; alles andere
   steht auf Wunsch unter *Datei > Meldungen…*, dort auch *Trace*.
3. **Zahlen funktionieren unter deutschem GEOS.** Im Quelltext immer
   `3.5` und `left(s, 3)`; angezeigt wird in der deutschen Fassung `3,5` und
   `1.469,06`, eingegeben werden darf `1.234,50` oder `1234.5`.

Menü *Datei*: Neues Programm… (Strg+N), Programm öffnen…, Neu starten (Strg+R), Programm beenden,
Anweisungen verfolgen (Trace), Meldungen…, Info über IZL. Die Menüpunkte
eines IZL-Programms stehen im Menü *Programm*.

Geprüft in FreeGEOS (CI-Stand Dez. 2026, deutsch, DOSBox): Mehrwertsteuer-Rechner,
Poker-Automat (mit Zeitgebern), Zeigerinstrument (Grafik) aus dem
IZL-Magazin, deutsche und englische Fassung.

**Neu in 3.2:** UTF-8-Programmdateien (Windows-/Linux-Editor, auch mit
BOM) werden beim Laden erkannt und mit richtigen Umlauten angezeigt;
DOS-Textdateien aus dem GEOS-Text-Editor funktionieren unverändert
weiter. Die mitgelieferten Test- und Beispielprogramme liegen jetzt als
DOS-Textdateien (CP850, Zeilenenden CR+LF, 8.3-Dateinamen) vor und
erscheinen im GEOS-Editor zeilenweise statt als ein Block.

**Neu in 3.1:** `bytesread` und `error_code` dürfen wie in IZL 2.0
beschrieben werden (z. B. `bytesread = 50;` vor einer Leseschleife);
`append text, puffer, bytesread;` hängt von einem Bytefeld nur die
angegebene Anzahl Bytes an. `invoker`, `invokersub` und `curdir`
bleiben nur lesbar.

**Noch nicht unterstützt:** `move`/`position` (die GEOS-Oberfläche ordnet
Objekte selbst an), serielle Schnittstellen (`open f, "com1:…"`),
WAV-Dateien (Systemklänge gehen), alte `.IZT`-Dateien. Die Dateiauswahl
(`filesel`) ist eingebaut, aber noch nicht im Emulator geprüft.

**Voraussetzung:** FreeGEOS ab Juli 2025 (mit der Bibliothek `watcomc.geo`).
IZL rechnet Wurzel, Sinus, Logarithmus, Runden usw. direkt mit der
GEOS-Math-Bibliothek und braucht deshalb keine neuere `watcomc.geo`. Bis
Version 3.0 vom 14.12.2026 (vormittags) stürzte IZL auf FreeGEOS-Ständen vor
Mai 2026 beim Laden ab (KR-01/03/06/07).

Bauen: [freegeos/BAUEN.md](freegeos/BAUEN.md).

## Der Interpreterkern

Der Kern (`core/`, reines C89) enthält alle Anweisungen, Objekte und
eingebauten Funktionen von IZL 2.0. Er lässt sich ohne GEOS unter Linux/WSL
testen; alle 17 Beispielprogramme aus den Originalpaketen laden fehlerfrei.

## Ordner

| Ordner | Inhalt |
|---|---|
| `core/` | Interpreterkern: `izl_run.c` (Laden, Ausführen), `izl_expr.c` (Ausdrücke), `izl_func.c` (Funktionen), `izl_util.c` (Zahlen, Datum) |
| `freegeos/` | FreeGEOS-Anwendung (`izlapp.goh`, `IZL/`, `IZLEN/`), `build.sh`, fertige `.geo` in `fertig/` |
| `host/` | `izlhost` für die Kommandozeile |
| `tests/` | Testprogramme, Skripte und erwartete Ausgaben |
| `beispiele/` | eigene Beispielprogramme |
| `tools/` | `uniextract.py` packt UniInstaller-Pakete (`*.000`) aus, `geostr.py` holt Text aus GeoWrite-Dateien, `make_icon.py` zeichnet das Programmsymbol |
| `bilder/` | Aufnahmen aus FreeGEOS |
| `docs/` | Analyse, Sprachreferenz, Fahrplan |

## Rechte

IZL 3 ist eine Neuimplementierung ohne Code des Originals.
Copyright 2026 Johannes Möller, Apache License 2.0 (siehe `LICENSE`).
IZL 2.0, sein Handbuch und die Beispielprogramme gehören ihren Urhebern
(Feras Information Technologies; deutsche Übersetzung Denis Döhler und Falk
Rehwagen; Kurzreferenz Bernd Mützel; IZL-Magazin Dirk Haase) und sind
deshalb nicht in diesem Repository enthalten.
