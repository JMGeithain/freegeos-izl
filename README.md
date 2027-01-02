# IZL 3 für FreeGEOS – neue deutsche und englische Fassung

> **Version 3.7.3** (2. Januar 2027): IZL hat jetzt eine eigene Hilfe, deutsch
> und englisch. Das Fragezeichen in der Titelleiste und F1 öffnen sie, in den
> Fenstern *Programm öffnen*, *Neues Programm* und *Meldungen* gleich auf der
> passenden Seite. Sonst unverändert.

> **Version 3.7.2** (28. Dezember 2026): Info-Fenster um die Zeile „Programmiert mit Hilfe von KI (Muse, ChatGPT und Claude)“ ergänzt; sonst unverändert.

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

## IZL für FreeGEOS (Version 3.7.3)

![Mehrwertsteuer-Rechner, deutsch](bilder/01-mwst-deutsch.png)
![dasselbe in der englischen Fassung](bilder/02-mwst-englisch.png)
![Zeigerinstrument (IZL-Magazin)](bilder/03-zeigerinstrument.png)
![Poker-Automat aus IZL 2.0](bilder/04-poker.png)

### Installation

1. [`freegeos/fertig/izl.geo`](freegeos/fertig/izl.geo) (deutsch) und/oder
   [`freegeos/fertig/izlen.geo`](freegeos/fertig/izlen.geo) (englisch) in den
   Ordner `WORLD` der FreeGEOS-Installation kopieren.
2. IZL-Programme (`*.IZL`, Textdateien) z. B. nach `DOCUMENT\IZL-APPS` legen.
3. Die Hilfe [`IZLHILFE.000`](freegeos/fertig/IZLHILFE.000) (deutsch) und/oder
   [`IZLHELP.000`](freegeos/fertig/IZLHELP.000) (englisch) nach `USERDATA\HELP`
   kopieren.
4. **IZL** im GeoManager starten, *Datei > Programm öffnen…* (Strg+O).

![Hilfe](bilder/hilfe.png)

Die Hilfetexte stehen in `hilfe/izl-de.txt` und `hilfe/izl-en.txt`. Daraus baut
`tools/hilfe.py` die Hilfedateien:

```
python3 tools/hilfe.py hilfe/izl-de.txt "IZL Hilfe" freegeos/fertig/IZLHILFE.000
python3 tools/hilfe.py hilfe/izl-en.txt "IZL Help" freegeos/fertig/IZLHELP.000
```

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

Menü *Datei*: Neues Programm… (Strg+N), Programm öffnen…, Als .IZT speichern, Neu starten (Strg+R), Programm beenden,
Anweisungen verfolgen (Trace), Meldungen…, Info über IZL. Die Menüpunkte
eines IZL-Programms stehen im Menü *Programm*.

Geprüft in FreeGEOS (CI-Stand Dez. 2026, deutsch, DOSBox): Mehrwertsteuer-Rechner,
Poker-Automat (mit Zeitgebern), Zeigerinstrument (Grafik) aus dem
IZL-Magazin, deutsche und englische Fassung.

**Neu in 3.7.1:** Startfenster oben links mit Abstand, Dateiauswahl startet in DOCUMENT\IZL (falls vorhanden, sonst DOCUMENT), Fenstergröße bleibt nach show/hide stabil (DEMO.IZL), Info-Zeile zur KI-Hilfe. **Neu in 3.7:** Bernds ausgiebiger Test und seine beiden echten
`.IZT`-Dateien (vielen Dank!) – ORRERY.IZT und MOVE.IZT laufen
jetzt: Das Original speichert bei `append text, bytefeld;` nur die
Symbolnummer statt eines Ausdrucks (ORRERY) und schreibt in den
Dateikopf manchmal weniger Handles, als die Datei benutzt (MOVE);
beides versteht der Lader jetzt, siehe `docs/IZT-FORMAT.md`.
Dazu Bernds weitere Punkte: Umlaute aus einem Bytefeld stehen
richtig im Textfeld („Grüße“ statt falscher Zeichen, DOS-CP850
wird wie beim zeilenweisen `get` in den GEOS-Zeichensatz
umgesetzt), das Startfenster ist schmal („Kein Programm geladen“)
und schrumpft beim Programmstart nicht mehr sichtbar, ein
Textfeld hält jetzt **1024 Zeichen** statt 255, und es gibt ein
**einzeiliges Textfeld mit ENTER**: `single_line;` in der
Objektdefinition, ENTER löst die `invokes`-Funktion aus statt
eines Umbruchs (Beispiel `EINGABE.IZL`; in der `.IZT` steht es
als `char_size` mit Höhe 1 plus `invokes`, ein eigenes Token
hatte das Original dafür nicht).

**Neu in 3.6.1:** Nur Umbau im Quelltext, Verhalten unverändert
(Muster wie Notensatz 2.0.1, danke an Rainer, Jirka und Wilfried
für die Kritik): Die Implementierung der Oberfläche steht jetzt in
der eigenen Übersetzungseinheit `freegeos/izlapp.goc`, die
`izlapp.goh` enthält nur noch die Klassen-Deklarationen
(Schnittstelle), und kryptische Variablennamen sind sprechend
umbenannt. Token, Ressourcen und der Kern in `core/` sind
unverändert.

**Neu in 3.6:** Wieder drei Punkte von Bernd (Mütze), vielen Dank!
Erstens sind **Bytefelder in `.IZT`-Dateien** jetzt erlaubt, lesend
und schreibend – in IZL 2 ging das, in 3.5 fehlte es, dadurch
liefen einige Programme nicht. Zweitens benutzen TXT-Dateien das
**Standard-DOS-Textformat von damals** (CP850, Zeilenenden CR+LF),
beim Lesen wie beim Schreiben, wie IZL 2 und PC/GEOS es taten:
`put` schreibt jeden Umbruch als CR+LF (bis 3.5 nur CR), und eine
zeilenweise gelesene und zurückgeschriebene DOS-TXT ist bytegleich.
Nur als Lese-Toleranz wird eine gültige UTF-8-Datei erkannt;
geschrieben wird immer DOS-Format, kein Windows-ANSI und kein
reines CR oder LF. Drittens ist der `.IZT`-Lader robuster
(Listenposition wird geprüft statt angenommen, `invoker` als
Objekt, fehlende Feldinhalte, leere Funktionen) und meldet mit
Namen oder Typnummer, was an einer Datei nicht geht, statt
pauschal abzubrechen. Zwei bis drei von Bernds abbrechenden
`.IZT`-Dateien würden helfen, die restlichen Fälle an echten
Dateien zu beweisen.

**Neu in 3.5:** Alte `.IZT`-Token-Dateien von IZL 2.0 werden
geöffnet und ausgeführt – die Dateiauswahl zeigt sie an, erkannt
werden sie am Inhalt, eine kaputte Datei gibt eine klare Meldung
statt abzustürzen. Nachgebaut ist das Format an zwei echten
Dateien (`POKRSLOT.IZT` mit Quelle und `SOUND.IZT`); beide laufen,
der Poker-Automat auch als Token-Datei mit Deal, Halten, Zeitgeber
und Auswertung. Umgekehrt schreibt *Datei > Als .IZT speichern* ein
geladenes Programm als Token-Datei neben die Programmdatei, wie es
die Entwicklerfassung von IZL 2.0 konnte; der Rundlauf durch den
eigenen Lader ist geprüft, ob das Original von 1995 die Datei
annimmt, ist es nicht. Grenzen des alten Formats (Namen bis
10 Zeichen, höchstens 122 Variablen) meldet IZL
beim Speichern. Aufbau und Belege: [docs/IZT-FORMAT.md](docs/IZT-FORMAT.md).

**Neu in 3.4:** Drei Punkte von Bernd (Mütze) aus dem Forum, vielen
Dank! Erstens steht in der Fehlermeldung jetzt „Fehler beim Öffnen
von …“ mit richtigem Ö statt ô. Zweitens liefert zeilenweises Lesen
(`get f, zeile;` ohne Anzahl) die Zeile **mit** ihrem Umbruch, sodass
ein Text File Reader die Zeilen einzeln zeigt statt aneinandergeklebt
(CR+LF, nur LF und nur CR werden alle zu einem Absatz; Block-Lesen in
ein Bytefeld bleibt unverändert; Umlaute aus DOS-Textdateien
(CP850) werden dabei richtig umgesetzt). Drittens wirken `move obj, x, y;`
und `position x, y;` jetzt wirklich: Das Objekt wird an diese Stelle
in seinem Elternobjekt gesetzt (das Elternobjekt muss groß genug
sein, z. B. `pixel_size` am `frame`; Menüpunkte haben keinen
Fensterplatz). Alte `.IZT`-Token-Dateien laufen seit 3.5 (siehe oben).

**Neu in 3.3:** Die Strichstärke `set g, pen_width, n;` wirkt jetzt
wirklich: Linie, Rechteck- und Ellipsen-Umriss werden so dick
gezeichnet, wie es beim `draw`-Befehl eingestellt war (1 bis 255
Pixel), auch nach dem Neuzeichnen des Fensters. Bis 3.2 blieb alles
1 Pixel dünn, weil die Oberfläche die Breite nicht übernahm – gefunden
von Bernd (Mütze) an der IZL-Demo, vielen Dank!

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

**Noch nicht unterstützt:** serielle Schnittstellen
(`open f, "com1:…"`), WAV-Dateien (Systemklänge gehen). Alte
Die
Dateiauswahl (`filesel`) ist eingebaut, aber noch nicht im Emulator
geprüft. Ein Textobjekt zeigt höchstens 255 Zeichen; längere
Textdateien werden beim Anhängen dort abgeschnitten.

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
| `core/` | Interpreterkern: `izl_run.c` (Laden, Ausführen), `izl_expr.c` (Ausdrücke), `izl_func.c` (Funktionen), `izl_util.c` (Zahlen, Datum), `izl_izt.c` (.IZT-Token-Dateien) |
| `freegeos/` | FreeGEOS-Anwendung (`izlapp.goc` Implementierung, `izlapp.goh` Schnittstelle, `IZL/`, `IZLEN/`), `build.sh`, fertige `.geo` in `fertig/` |
| `hilfe/` | Quelltexte der Hilfe, deutsch und englisch |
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
