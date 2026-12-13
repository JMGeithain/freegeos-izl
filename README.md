# IZL 3 für GeoWorks – neue deutsche und englische Fassung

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
| Programmfenster unnötig groß | Fenster nach Inhalt (Stufe 2) |
| Statusfenster öffnet sich immer | nur Fehlermeldungen, Trace auf Wunsch (Stufe 2) |

Die Ursache des Zahlenproblems und alles Weitere zum Aufbau des Originals
stehen in [docs/ANALYSE.md](docs/ANALYSE.md).

## Stand

**Stufe 1 ist fertig:** der Interpreterkern (`core/`, reines C89) mit allen
Anweisungen, Objekten und eingebauten Funktionen von IZL 2.0, deutschem und
englischem Zahlenformat, sowie ein Kommandozeilen-Host zum Testen. Alle 17
Beispielprogramme aus den Originalpaketen laden fehlerfrei.

**Stufe 2** ist die eigentliche GEOS-Anwendung `IZL.GEO` für GeoWorks 1.x
(siehe [Fahrplan](docs/FAHRPLAN.md)).

## Ausprobieren (Linux oder WSL)

```sh
make            # baut build/izlhost
make test       # 14 Testläufe, deutsch und englisch
build/izlhost -de beispiele/mwst.izl
```

Ein Testskript simuliert Klicks und Eingaben:

```
type enetto 1.234,50
click rechnen
```

```
[anzeige] ergebnis1 = "Steuer: 234,56"
[anzeige] ergebnis2 = "Brutto: 1.469,06"
```

## Ordner

| Ordner | Inhalt |
|---|---|
| `core/` | Interpreterkern: `izl.c` (Laden, Ausführen), `izl_expr.c` (Ausdrücke), `izl_func.c` (Funktionen), `izl_util.c` (Zahlen, Datum) |
| `host/` | `izlhost` für die Kommandozeile |
| `tests/` | Testprogramme, Skripte und erwartete Ausgaben |
| `beispiele/` | eigene Beispielprogramme |
| `tools/` | `uniextract.py` packt UniInstaller-Pakete (`*.000`) aus, `geostr.py` holt Text aus GeoWrite-Dateien |
| `docs/` | Analyse, Sprachreferenz, Fahrplan |

## Rechte

IZL 3 ist eine Neuimplementierung ohne Code des Originals.
Copyright 2026 Johannes Möller, Apache License 2.0 (siehe `LICENSE`).
IZL 2.0, sein Handbuch und die Beispielprogramme gehören ihren Urhebern
(Feras Information Technologies; deutsche Übersetzung Denis Döhler und Falk
Rehwagen; Kurzreferenz Bernd Mützel; IZL-Magazin Dirk Haase) und sind
deshalb nicht in diesem Repository enthalten.
