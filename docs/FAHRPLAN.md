# Fahrplan

## Erledigt (Stufe 1)

- [x] Originalpakete ausgepackt und untersucht ([ANALYSE.md](ANALYSE.md))
- [x] Ursache des Zahlenproblems gefunden (Parse-Library + Lokalisierung,
      Kernel-Patch `IZLU201`)
- [x] Neuer Interpreterkern in C89 (`core/`), unabhängig von GEOS:
      Zerleger, Ausdrücke mit dem Vorrang der Parse-Library, alle
      dokumentierten Funktionen, Objekte, Dateien, Grafik, Zeitgeber
- [x] Deutsche und englische Zahlen (Anzeige, Eingabe, `FORMAT`, `EVAL`)
- [x] Kommandozeilen-Host und Tests (`make test`, 14 Läufe deutsch/englisch)
- [x] Alle 17 Beispielprogramme aus den Paketen laden fehlerfrei

## Stufe 2: GEOS-Anwendung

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

- [ ] eigenes, dokumentiertes Token-Format (`.IZT` neu) für die
      Weitergabe ohne Quelltext
- [ ] FreeGEOS-Fassung (gleicher Kern, GOC-Oberfläche)
- [ ] deutsche Hilfe und Beispiele, Handbuch neu gesetzt
