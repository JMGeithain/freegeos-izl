# Fahrplan

## Erledigt (Stufe 1)

- [x] Originalpakete ausgepackt und untersucht ([ANALYSE.md](ANALYSE.md))
- [x] Ursache des Zahlenproblems gefunden (Parse-Library + Lokalisierung,
      Kernel-Patch `IZLU201`)
- [x] Neuer Interpreterkern in C89 (`core/`), unabhängig von GEOS:
      Zerleger, Ausdrücke mit dem Vorrang der Parse-Library, alle
      dokumentierten Funktionen, Objekte, Dateien, Grafik, Zeitgeber
- [x] Deutsche und englische Zahlen (Anzeige, Eingabe, `FORMAT`, `EVAL`)
- [x] Kommandozeilen-Host und Tests (`make test`, inzwischen 22 Läufe deutsch/englisch)
- [x] Alle 17 Beispielprogramme aus den Paketen laden fehlerfrei

## Erledigt (Stufe 2a): FreeGEOS-Anwendung 3.0

- [x] Oberfläche in GOC (`freegeos/izlapp.goh`), deutsche und englische
      Fassung aus einer Quelle, eigenes Symbol, Info-Fenster mit Logo
- [x] IZL-Objekte als echte GEOS-Objekte (Vorlagen + MSG_GEN_COPY_TREE),
      Grafik über GenView, Zeitgeber, Dateien, Systemklänge
- [x] Fenster nach Inhalt, kein Statusfenster, Meldungen/Trace auf Wunsch
- [x] in FreeGEOS geprüft: MWST, Poker-Automat, Zeigerinstrument

## Erledigt (Version 3.1)

- [x] `bytesread`/`error_code` beschreibbar wie in IZL 2.0 (Demo-Programm
      setzt `bytesread = 50;` vor die Leseschleife), `append` mit
      Bytefeld und Anzahl; Regressionstest `tests/intern.izl`

## Erledigt (Version 3.2)

- [x] UTF-8-Programmdateien (Windows-/Linux-Editor, BOM erlaubt) werden
      beim Laden erkannt und mit richtigen Umlauten angezeigt;
      DOS-Textdateien aus dem GEOS-Editor unverändert weiter
- [x] Mitgelieferte `.izl`-Dateien als DOS-Textdateien (CP850, CR+LF,
      8.3-Dateinamen: `ausdruck.izl`, `zahlen_n.izl`)

## Erledigt (Version 3.3)

- [x] Strichstärke `pen_width` wirkt in der Oberfläche: Breite je
      Zeichenbefehl gespeichert und beim Neuzeichnen gesetzt (Linie,
      Rechteck-/Ellipse-Umriss, 1..255 Pixel); Fund von Bernd (Mütze)
      an der IZL-Demo, Regressionstest `tests/stift.izl`,
      Host-Tests jetzt 18 Läufe deutsch/englisch

## Erledigt (Version 3.4)

- [x] „Fehler beim Öffnen von …“ mit richtigem Ö (war ô, falscher
      Escape-Code); alle deutschen Meldungen geprüft
- [x] Zeilenweises Lesen liefert den Umbruch mit (ein CR), Text
      File Reader zeigt Zeilen einzeln; Anzeige vereinheitlicht
      CR+LF/LF/CR zu einem Absatz; Regressionstest `tests/lesen.izl`
- [x] `move`/`position` wirken über `ATTR_GEN_POSITION`;
      Regressionstest `tests/move.izl`, Host-Tests jetzt 22 Läufe
- [x] Alle drei Punkte Funde/Wünsche von Bernd (Mütze) im Forum

## Erledigt (Version 3.5)

- [x] `.IZT`-Token-Dateien des Originals laden und ausführen
      (Johannes, 22.12.2026: IZL 3 soll das alte IZL voll ersetzen).
      Format an `POKRSLOT.IZT` + Quelle und `SOUND.IZT` nachgebaut
      ([IZT-FORMAT.md](IZT-FORMAT.md)), Rückübersetzung in Quelltext
      über den normalen Kern; beide Vorlagen laufen im Host, Poker
      mit Deal/Halten/Zeitgeber/Auswertung
- [x] Schreibseite: *Datei > Als .IZT speichern* und Host
      `-izt-out`; Rundlauf mit eigenem Beispiel (`tests/token.izl`)
      in `make test`, jetzt 26 Läufe. Ob das Original von 1995 die
      geschriebene Datei annimmt, ist ungeprüft

## Erledigt (Version 3.6)

- [x] Bytefelder in `.IZT` lesen und schreiben (Bernds Fund:
      in IZL-2-IZT erlaubt, in 3.5 nicht; Typ 5 als Annahme in
      [IZT-FORMAT.md](IZT-FORMAT.md), Lader tolerant für Roh- und
      Float-Kodierung; Rundlauf `tests/bytefeld.izl` inkl.
      Demo-Schleife `get rawbuf, 50` / `append lines, rawbuf,
      bytesread`)
- [x] TXT-Dateien im Standard-DOS-Textformat von damals (CP850,
      CR+LF) lesen und schreiben; `put` schreibt CR+LF statt nur
      CR, zeilenweiser Rundlauf bytegleich (`tests/dostext.izl`);
      UTF-8 nur als Lese-Toleranz, kein Windows-ANSI als
      Schreibformat
- [x] `.IZT`-Lader robuster (Listenposition geprüft, `invoker` als
      Objekt, fehlende Feldinhalte, leere Funktionen, Meldungen
      mit Namen/Typnummer, zu große Datei klare Meldung statt
      Abschneiden); Rundlauf-Matrix `tests/matrix.izl`, Host-Tests
      jetzt 40 Läufe. Bernds abbrechende `.IZT`-Dateien als
      Vorlage noch erbeten

## Erledigt (Version 3.7)

- [x] Bernds echte `.IZT`-Dateien ORRERY und MOVE laufen
      (append mit Symbol in Satzfeld A ohne Ausdruck; Handles
      hinter der Kopf-Tabellenanzahl per Heap-Scan; Fenster
      gross genug fuer positionierte Objekte); Format-
      Erkenntnisse in [IZT-FORMAT.md](IZT-FORMAT.md)
- [x] Umlaute beim Bytefeld-append ins Textobjekt (CP850 nach
      GEOS-Zeichensatz), Startfenster schmal („Kein Programm
      geladen“), Textobjekte 1024 Zeichen, neues einzeiliges
      Textobjekt `single_line;` mit ENTER-Ausloesung
      (`tests/eingabe.izl`, Host-Tests jetzt 44 Laeufe)

## Erledigt (Version 3.7.3)

- [x] Bernds CSV-Fund: Datei einmal oeffnen und zeilenweise
      anhaengen (Dirk Haases Programm) schrieb nach einigen
      Versuchen nichts mehr. Ursache: rekursive Verkettung
      hielt je Stufe 2 x 1025 Byte auf dem 16-KB-GEOS-Stapel
      (seit 1024-Zeichen-Textfeldern in 3.7). Alle grossen
      Textpuffer jetzt auf dem Heap; put schreibt per
      FileCommit gleich auf die Platte und setzt error_code
      (`tests/csvlog.izl`, 50 Klicks = 50 Zeilen)

## Offen für FreeGEOS

- [ ] Dateiauswahl (`filesel`) im Emulator prüfen
- [ ] Hilfe-Datei, Doppelklick auf `.IZL` im GeoManager (Token-Eintrag)
- [ ] serielle Schnittstellen, WAV
- [ ] Code in mehrere Ressourcen aufteilen (Glue warnt vor großen Segmenten)

## Stufe 2b: GeoWorks 1.x

- [ ] Kern mit Open Watcom C/16 übersetzen (Weg wie GeoTabelle:
      C89-Kern + Esp/Glue-Brücke). Für 16 Bit die Tabellen verkleinern
      (`IZL_MAX_NODES` usw.) bzw. in LMem-Blöcke legen; `IzlInterp` ist auf
      dem Host über 64 KB groß.
- [ ] Brücke `IzlBackend` → GEOS-UI:
      `frame` → GenInteraction (Hinweise horizontal/vertikal, zentriert, wrap),
      `button` → GenTrigger, `menu_item` → GenTrigger im Menü „Programm“,
      `label` → GenGlyph, `text` → GenText, `value` → GenValue,
      `graphic` → GenView mit Zeichenfläche, `filesel` → GenFileSelector,
      `file` → FileOpen/FileRead/FileWrite, serielle Schnittstelle über
      Stream-Treiber, `timer` → TimerStart
- [ ] Hauptfenster „Größe nach Inhalt“ (Fensterhinweis wie bei Schnecke/Net),
      kein Statusfenster beim Start; Fehler als Dialog, Trace auf Wunsch
- [ ] Menü: Programm öffnen (.IZL), Neu starten, Stopp, Trace, Info über IZL
      (Info-Fenster wie BeispielApp), Hilfe; ESC schließt Dialoge
- [ ] Deutsche Fassung `IZL.GEO` und englische Fassung, eigenes Token,
      Icon; GEOS.INI-Eintrag für Doppelklick auf `.IZL`
- [ ] Prüfen unter GeoWorks 1.28 und 2.01 (deutsch)

## Stufe 3: Ausbau

- [ ] deutsche Hilfe und Beispiele, Handbuch neu gesetzt
