# Analyse von IZL 2.0

Stand: 14.12.2026 · Untersucht wurden die sechs Archive, die Bernd Mützel
zusammengestellt hat. Es gibt keinen Quelltext; alles hier stammt aus den
Dateiformaten, den Zeichenketten in den Programmdateien, der Dokumentation
und dem Vergleich mit der Parse-Library aus dem FreeGEOS-Quelltext.

## 1. Was in den Archiven steckt

| Archiv | Inhalt (GEOS-Name) | Bedeutung |
|---|---|---|
| `IZL2D_E.ZIP` | `IZL_2_0_.002` „IZL 2.0 Entwickler D 29.3.04“ | Installationspaket: **IZL.GEO** (Entwicklerfassung, deutsch), `IZL 2.0 Dokumentation` (GeoWrite-Kurzreferenz von Bernd Mützel), `POKRSLOT.IZL` (Beispiel), `TEXTED.GEO` (Texteditor), GEOS.INI-Einträge |
| `IZL2D_B.ZIP` | `IZL_2_0_.000` „IZL 2.0 Interpreter D 29.3.04“ | Installationspaket: **IZLSHARE.GEO** (Benutzerfassung, nur `.IZT`), `POKRSLOT.IZT` |
| `IZLDOC_E.ZIP` | `IZL_MANU.000` „IZL manual“ | Originalhandbuch (englisch, GeoWrite), Feras 1995 |
| `IZLDOK_D.ZIP` | `IZL2_DEU.000` „IZL2 Deutsches Original Handbuch“ | deutsche Übersetzung (Denis Döhler, Falk Rehwagen) |
| `IZLMAGAZ.ZIP` | `IZL-MAGA.000` „IZL-Magazine 1&2“ | Installationspaket: zwei GeoWrite-Hefte von Dirk Haase (1996) und 20 Beispielprogramme |
| `IZLU201.ZIP` | `SYSTEM\GEOS.GEO`, `SYSTEM\ORIGINAL\GEOS.GEO`, `WAV.GEO`, `STREAMC.GEO` | **gepatchter deutscher GEOS-Kernel** (siehe Abschnitt 5) und zwei Bibliotheken, die IZL braucht |

Die `.000`/`.002`-Dateien sind GEOS-VM-Dateien (Signatur `C7 45 C1 53`, Token
`InsD`/`IstF`), also Pakete des **UniInstallers** von Rainer Bettsteller. Die
eingepackten Dateien liegen dort als HugeArrays mit 512-Byte-Elementen. Das
Werkzeug [`tools/uniextract.py`](../tools/uniextract.py) packt sie aus,
[`tools/geostr.py`](../tools/geostr.py) holt den Text aus
GeoWrite-Dokumenten (GEOS-Zeichensatz → Unicode).

## 2. Wie IZL programmiert ist

Die Importtabelle der Programmdatei verrät den Aufbau:

```
geos     Kernel        (Protokoll 654.0)
ui       Oberfläche    (743.1)
text     Textobjekte
ansic    C-Laufzeit von GEOS
parse    Parse-Library  ← rechnet ALLE Ausdrücke aus
math     Gleitkomma
streamc  serielle Schnittstelle (open "com1:9600")
wav      WAV-Wiedergabe (Zoomer)
borlandc Laufzeit des Borland-C-Compilers
```

* **Sprache:** C, übersetzt mit **Borland C** gegen das damalige
  GEOS-SDK (Zoomer-Zeit, 1995). Kein Assembler-Programm.
* **Zielsystem:** GEOS 2.0 (GeoWorks Ensemble 2.0/2.01, Casio Zoomer,
  Tandy Z-PDA, später OmniGo). Der Kernel aus `IZLU201` meldet Version
  2.0.40.6 mit Protokoll 654.16, genau das, was IZL verlangt (654.0). Die
  Ensemble-1.2-Laufzeit aus dem PC/GEOS-1.x-SDK hat Kernel 622.3/UI 693.0 –
  das Original-IZL dürfte dort also gar nicht starten.
* **Zwei Fäden:** Das Handbuch nennt IZL „dual-threaded“: Die Oberfläche
  bleibt bedienbar (Trace, Stopp), während ein IZL-Programm läuft.
* **Aufbau des Interpreters** (aus Fehlermeldungen und Schlüsselwörtern
  erschlossen):
  1. Ein Zerleger liest den Quelltext anweisungsweise bis „;“. Schlüsselwörter:
     `variables function end text value button label display position end_if
     else end_while hidden show hide get put call invokes file open close
     seek_start seek_end seek_here menu_item frame horizontal vertical top
     bottom hug_left hug_right center_h center_v wrap box char_size pixel_size
     eval copy rename delete setdir append filesel graphic draw fill set move
     play timer`.
  2. Objekte werden sofort als echte GEOS-UI-Objekte erzeugt
     (`Error creating object:%s`, `Too many objects`). Ein `frame` wird zu
     einer Gruppe mit Anordnungshinweisen (horizontal, wrap …), ein
     `menu_item` kommt in das Menü des Hauptfensters.
  3. Funktionen werden als Anweisungslisten mit fertig zerlegten Ausdrücken
     gespeichert (`Error on stmt alloc`, `Error on expr alloc`,
     `Too many nested IF/WHILEs`). `call` ist begrenzt
     (`CALL invocations too deep!`).
  4. **Jeder Ausdruck geht an die GEOS-Parse-Library** – dieselbe, die GeoCalc
     für Zellformeln benutzt. Daher kommen alle eingebauten Funktionen
     (SUM, CTERM, DDB, PROPER …) und die Fehlertexte `bad number`,
     `circular ref`, `column too large` (Tabellenbegriffe!). Variablen
     reicht IZL der Library als „Namen“ herein.
  5. **Token-Dateien (`.IZT`)** sind ein Abzug der internen Speicherblöcke
     (LMem-Heap mit Chunk-Tabelle; in `POKRSLOT.IZT` steht noch der
     Entwicklungspfad `D:\zoomer\IZL2DEV`). Die Ausdrücke liegen darin
     als Text, in dem Variablennamen durch ein Byte `0x80 + Symbolnummer`
     ersetzt sind (am 22.12.2026 an echten Dateien bewiesen, siehe
     [IZT-FORMAT.md](IZT-FORMAT.md); die frühere Vermutung
     „Parse-Library-Token“ war falsch). Die Benutzerfassung
     `IZLSHARE.GEO` lädt nur solche Dateien, damit Programme ohne
     Quelltext weitergegeben werden können.
* **INI-Einträge:** `[IZL] IZL_DIR` (Startordner der Dateiauswahl) und
  `[localization] listSeparator` – IZL liest also schon das
  Listentrennzeichen, ändert aber nichts am eigentlichen Problem.

## 3. Ursache des Zahlenproblems (Bernds Punkt 3)

Die Parse-Library richtet sich beim Zerlegen und Ausgeben nach den
GEOS-Voreinstellungen (`decimalSep`, `listSep` in
`Library/Parse/parseVariables.asm`, beim Start aus der Lokalisierung
übernommen). Unter deutschem GEOS gilt dort:

* Dezimaltrennzeichen `,` → `55.223` im IZL-Quelltext ist keine Zahl mehr
  (`bad number`), Zahlen werden als `3,5` ausgegeben und beim Zurücklesen
  falsch verstanden;
* Listentrennzeichen `;` → `left(str, 3)` ist plötzlich falsch, weil die
  Library `left(str; 3)` erwartet. Das `;` ist in IZL aber das Ende einer
  Anweisung – ein unlösbarer Widerspruch.

Ganzzahlige Programme ohne Funktionsaufrufe mit mehreren Argumenten laufen
deshalb, alles andere nicht. Genau das hat Bernd beobachtet.

## 4. Fenster und Statusfenster (Bernds Punkte 1 und 2)

* Beim Start öffnet IZL immer zwei Fenster: das Hauptfenster und
  „IZL-Status“ mit Meldungen (`Loading…`, `Running…`, Trace-Ausgaben). Das
  Statusfenster ist ein eigenes Hauptobjekt, daher erscheint es immer.
* Das Hauptfenster ist auf dem Zoomer bildschirmfüllend gedacht; auf dem PC
  hat es keinen Hinweis „Größe nach Inhalt“, darum wird es unnötig groß.

## 5. Der Kernel-Patch `IZLU201`

`SYSTEM\GEOS.GEO` unterscheidet sich vom Original in genau drei Stellen
(plus Kopfbytes):

| Stelle | Original (deutsch) | Patch |
|---|---|---|
| Währung | `DM` | `EUR` |
| Tausender-Trennzeichen | `.` | `,` |
| Dezimal-Trennzeichen | `,` | `.` |
| Listen-Trennzeichen | `;` | `,` |

Das ist also kein IZL-Update, sondern ein deutscher Kernel, dessen
Voreinstellungen auf „amerikanische“ Zahlen umgestellt sind – die
Umgehung, die auch im IZL-Magazin beschrieben wird, nur fest eingebaut.
Für alle anderen GEOS-Programme bedeutet das ebenfalls amerikanische Zahlen.

## 6. Sprache IZL in Kürze

Ereignisgesteuert: Variablen, Objekte und Funktionen; eine Funktion läuft,
wenn ein Knopf oder Menüpunkt ausgelöst wird (Name gleich oder `invokes`).
`startup` läuft nach dem Laden. Alle Namen sind global, Variablen müssen vor
Gebrauch definiert werden, jede Anweisung endet mit `;`, Kommentare mit `#`.
Vollständige Beschreibung: [SPRACHREFERENZ.md](SPRACHREFERENZ.md).

Nachgeprüfte Einzelheiten der Parse-Library, die IZL übernommen hat:

* Vorrang: Vorzeichen und Prozent 170, `^` 140, `* /` 110, `%` (Rest) 80,
  `+ - &` 50, Vergleiche 20. Also `-2^2 = 4` und `7 % 3 + 1 = 2`.
* `MID`, `FIND`, `REPLACE`, `CHOOSE` zählen ab **0**; `FIND` ist
  groß/klein-genau und liefert einen Fehler, wenn nichts gefunden wird.
* `RANDOMN(n)` liefert eine ganze Zahl 0 … n-1; `INT` rundet ab, `TRUNC`
  schneidet ab.
* Datumskennzahl: 1 = 1.1.1900, ohne den Lotus-Fehler mit dem 29.2.1900;
  `WEEKDAY` liefert 1 für Sonntag.
* Zeichenketten: `\"` für das Anführungszeichen, außerdem `\n \t \f \b`.

## 7. Folgerungen für die neue Fassung

1. **Eigener Ausdrucksauswerter statt Parse-Library.** Im Quelltext gelten
   immer `.` und `,` – unabhängig von den GEOS-Voreinstellungen. Damit laufen
   alle alten Programme unter deutschem GEOS, ohne Kernel-Patch.
2. **Anzeige im Landesformat.** Die deutsche Fassung zeigt Zahlen als
   `3,5` an und nimmt Eingaben wie `3,5` oder `1.234,5` an; die englische
   bleibt bei `3.5`. Wer exakt das alte Verhalten braucht, schreibt
   `numbers neutral;` an den Anfang des Programms.
3. **Fenster nach Inhalt, kein Statusfenster.** Meldungen nur bei Fehlern
   (Dialog) oder auf Wunsch über das Menü.
4. **Kern ohne GEOS.** Der Interpreter ist reines C89 und spricht die
   Oberfläche über eine Schnittstelle an. So wird er unter Linux getestet
   und dann mit Open Watcom (Weg wie bei GeoTabelle) in eine
   GeoWorks-1.x-Anwendung eingebaut.
5. **`.IZT`-Dateien:** Johannes hat am 22.12.2026 entschieden, das alte
   Format doch nachzubauen, damit IZL 3 das alte IZL voll und ganz
   ersetzen kann, und echte Vorlagen bereitgestellt (`POKRSLOT.IZT`
   mit Quelle, `SOUND.IZT`). Seit 3.5 werden `.IZT` ausgeführt
   (Rückübersetzung in Quelltext) und per *Datei > Als .IZT speichern*
   geschrieben; Aufbau und Belege stehen in
   [IZT-FORMAT.md](IZT-FORMAT.md).

## 8. Beispielprogramme als Prüfstein

Alle 17 Beispielprogramme aus den Paketen (Poker-Automat, Dirk Haases
Magazin-Beispiele) laden mit dem neuen Kern fehlerfrei. Dabei kamen drei
Eigenheiten von IZL 2.0 heraus, die übernommen wurden:

* doppelte Objektnamen sind erlaubt (`label filler5` zweimal);
* `display` bei einem `frame` setzt eine Überschrift über dem Rahmen;
* `play "error"` spielt wie `play error;` den Systemklang.

Die Beispiele selbst liegen nicht im Repository (Rechte bei Feras bzw. den
Magazin-Autoren); sie lassen sich mit `tools/uniextract.py` aus den
Originalpaketen holen.
