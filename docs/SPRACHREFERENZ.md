# IZL 3 – Sprachreferenz

IZL 3 versteht IZL-2.0-Programme unverändert. Neuerungen sind mit
**neu** markiert. Schlüsselwörter und Namen dürfen groß oder klein
geschrieben werden.

## Grundregeln

* Jede Anweisung endet mit `;`. Leere Anweisungen (`;;`) stören nicht.
* `#` leitet einen Kommentar bis zum Zeilenende ein.
* Namen: Buchstaben, Ziffern, `_`; bis 32 Zeichen (**neu**, früher 10).
* Variablen, Objekte und Funktionen haben getrennte Namensräume:
  `button deal` und `function deal` gehören zusammen.
* Alles ist global. Variablen und Objekte müssen vor ihrer Verwendung
  definiert sein; Funktionen dürfen später kommen.
* Zahlen im Quelltext immer mit Dezimalpunkt (`3.5`), Argumente immer mit
  Komma getrennt (`left(s, 3)`) – in beiden Sprachfassungen.

## Aufbau eines Programms

```
numbers local;            # neu, optional: local (Vorgabe) oder neutral

variables;
  name = ausdruck;
  feld[anzahl];
  feld[anzahl] = wert1, wert2, ...;   # letzter Wert füllt den Rest
  bytes[anzahl] = $13, 10;            # Bytefeld
end;

frame rahmen;  vertical; box; center_h; end;
button ok, rahmen;  display "OK";  end;

function ok;
  ...
end;

function startup;   # läuft nach dem Laden
  ...
end;
```

## Objekte

`typ name {[anzahl]} {, eltern {[index]}}; … end;`

| Typ | Zweck |
|---|---|
| `frame` | Rahmen/Gruppe, ordnet Kinder an; mit `display` eine Überschrift |
| `button` | Knopf, ruft beim Anklicken eine Funktion |
| `menu_item` | Menüpunkt, ruft eine Funktion |
| `label` | feste Beschriftung |
| `text` | Texteingabe |
| `value` | Zahlenfeld mit Pfeilen |
| `graphic` | Zeichenfläche (`pixel_size` angeben) |
| `file` | Datei oder serielle Schnittstelle |
| `filesel` | Dateiauswahl |

Objektanweisungen: `display ausdruck; invokes funktion; hidden; single_line;
position x, y; char_size b, h; pixel_size b, h; box; horizontal; vertical;
top; bottom; hug_left; hug_right; center_h; center_v; wrap anzahl;`

`position x, y;` setzt das Objekt von Anfang an an diese Stelle in
seinem Elternobjekt (wie `move`, siehe unten); das Elternobjekt muss
groß genug sein, z. B. mit `pixel_size` am `frame`.

`single_line;` (seit 3.7, Bernds Wunsch; das alte IZL hatte kein
solches Objekt) macht ein `text`-Objekt einzeilig: ENTER löst die
`invokes`-Funktion aus statt eines Zeilenumbruchs im Feld, z. B.
`text eingabe, haupt; single_line; char_size 30, 1; invokes nimm; end;`
(Beispiel `EINGABE.IZL`). In einer `.IZT` steht es als `char_size`
mit Höhe 1 plus `invokes`; ein `text`-Objekt mit Höhe 1 und
Funktion aus einer alten `.IZT` bekommt es beim Laden ebenfalls.

Ohne `invokes` ruft ein Objekt die Funktion gleichen Namens. Objektfelder
(`button taste[6]`) rufen alle dieselbe Funktion; `invokersub` liefert den
Index, `invoker` den Namen, und `invoker` darf als Objekt benutzt werden
(`put invoker, "X";`).

## Anweisungen in Funktionen

| Anweisung | Wirkung |
|---|---|
| `var = ausdruck;` `feld[i] = ausdruck;` | Zuweisung |
| `if bed; … {else; …} end_if;` | Verzweigung |
| `while bed; … end_while;` | Schleife |
| `call funktion;` | Funktion aufrufen (Tiefe bis 32) |
| `get objekt, var {, anzahl};` | aus Objekt oder Datei lesen |
| `put objekt, ausdruck {, anzahl};` | in Objekt oder Datei schreiben |
| `append text, ausdruck {, anzahl};` | an Text anhängen, mit Anzahl nur so viele Zeichen/Bytes |
| `show obj;` `hide obj;` | ein-/ausblenden (Rahmen mit Kindern) |
| `move obj, x, y;` | Objekt an diese Stelle in seinem Elternobjekt setzen (Elternobjekt groß genug machen, z. B. `pixel_size` am `frame`; übrige Objekte bleiben angeordnet, alter Platz bleibt frei; Menüpunkte haben keinen Fensterplatz) |
| `timer obj, ticks;` | Objekt nach ticks/60 Sekunden auslösen |
| `set g, pen, x, y;` `set g, pen_color, farbe;` `set g, fill_color, farbe;` `set g, pen_width, n;` | Grafikeinstellungen; `pen_width` ist die Strichstärke in Pixeln (1 bis 255, kleinere Werte werden 1) und gilt für Linie, Rechteck- und Ellipsen-Umriss ab dem nächsten `draw` |
| `draw g, line\|rectangle\|ellipse, b, h;` `fill g, rectangle\|ellipse, b, h;` | zeichnen ab Stiftposition (Linie: relativ, Stift wandert mit) |
| `play "datei.wav";` `play error;` | Klang (Systemklänge: error, warning, notify, no_input, key_click, alarm) |
| `open f, "name";` `open f, "com1:9600,N,8,1";` `close f;` | Datei/Schnittstelle |
| `seek_start f, n;` `seek_here f, n;` `seek_end f, n;` | Position |
| `copy a, b;` `rename a, b;` `delete a;` `setdir pfad;` | Dateiverwaltung, Ergebnis in `error_code` |

Farben (Namen in Anführungszeichen, `set g, pen_color, "red";`): `black blue green cyan red violet brown light_gray dark_gray
light_blue light_green light_cyan light_red light_violet yellow white`
(auch `grey`) oder 0–15.

### Dateien

* `get f, textvar;` liest eine Zeile **mit** ihrem Umbruch: Am Ende
  steht ein `CR` (das Absatzzeichen der Textobjekte), egal ob die
  Datei CR+LF, nur LF oder nur CR benutzt; die letzte Zeile ohne
  Umbruch bekommt keines. So zeigt `append text, zeile;` in einer
  Leseschleife jede Zeile einzeln. `bytesread` zählt die gelesenen
  Datei-Bytes einschließlich CR/LF. `get f, textvar, n;` liest genau
  n Zeichen ohne Umbruch-Logik, Bytefelder bekommen die Bytes
  unverändert. **TXT-Dateien benutzen das Standard-DOS-Textformat
  von damals: CP850 und CR+LF, beim Lesen wie beim Schreiben, wie
  IZL 2 und PC/GEOS es taten.** Text wird zwischen DOS-Codepage 850
  (Datei) und GEOS-Zeichensatz (Programm/Textobjekt) umgesetzt, bei
  `get` wie bei `put`; `put` schreibt jeden Umbruch als CR+LF, kein
  Windows-ANSI und kein reines CR oder LF als Schreibformat. Eine
  zeilenweise gelesene und zurückgeschriebene DOS-TXT ist damit
  bytegleich. Nur als Lese-Toleranz wird eine gültige UTF-8-Datei
  erkannt und umgesetzt; geschrieben wird trotzdem DOS-Format.
  Bytefelder und Zahlen bleiben roh. Ein Textobjekt hält unter
  FreeGEOS höchstens 1024 Zeichen (seit 3.7, vorher 255).
  `append text, puffer, bytesread;` setzt die DOS-Bytes (CP850)
  dabei in den GEOS-Zeichensatz um, Umlaute stehen richtig im
  Feld; Bytefelder in Dateien bleiben roh.
* Zahlenvariablen: 4 Bytes im GEOS-Format WWFixed (2 Byte Bruch, 2 Byte
  Ganzzahl); mit Anzahl 1–3 nur der Ganzzahlanteil.
* Bytefelder als Ganzes: `get f, puffer;` `put f, puffer, 3;`
  `append text, puffer, bytesread;` hängt nur die gelesenen Bytes an.
* `bytesread` enthält die Anzahl gelesener Bytes und darf wie in
  IZL 2.0 vorbesetzt werden (`bytesread = 50;` vor einer Leseschleife);
  jedes `get` überschreibt den Wert.

## Ausdrücke

Vorrang (hoch → niedrig): Vorzeichen `-` und Prozent `x%` · `^` ·
`*` `/` · `%` (Rest) · `+` `-` `&` · `=` `<>` `<` `>` `<=` `>=`.
Vergleiche liefern 1 oder 0; Text wird ohne Rücksicht auf Groß/Klein
verglichen. `&` verbindet Texte, Zahlen werden dabei in Text umgewandelt.

Eingebaute Variablen: `invoker`, `invokersub`, `bytesread`, `error_code`,
`curdir`. Beschreibbar sind `bytesread` und `error_code` (auch als
Ziel eines `get`); `invoker`, `invokersub` und `curdir` sind nur lesbar
(`curdir` wird mit `setdir` geändert). Unter `variables;` dürfen die
internen Variablen nicht als eigene Variablen definiert werden; eine
Angabe `bytesread = 50;` dort wird als Anfangswert übernommen.

### Funktionen

* **Mathematik:** ABS, EXP, FACT, INT (abrunden), LN, LOG, MOD, PRODUCT,
  ROUND(x {, stellen}), SQRT, SUM, TRUNC
* **Trigonometrie:** ACOS, ACOSH, ASIN, ASINH, ATAN, ATAN2(x, y), ATANH, COS,
  COSH, DEGREES, PI, RADIANS, SIN, SINH, TAN, TANH
* **Statistik:** AVG, MAX, MIN, RANDOM, RANDOMN(n) (0 … n-1), STD, STDP
* **Logik:** AND, OR, TRUE, FALSE, CHOOSE(i, …) (ab 0), ISERR, ERR
* **Text:** CHAR, CLEAN, CODE, EXACT, FIND(such, text, start) (ab 0),
  LEFT, LENGTH, LOWER, MID(text, start, n) (ab 0), PROPER, REPEAT,
  REPLACE(text, start, n, neu) (ab 0), RIGHT, STRING(x, stellen), TRIM,
  UPPER, VALUE, **FORMAT(x {, stellen})** (neu)
* **Datum/Zeit** (Kennzahl 1 = 1.1.1900, Bruchteil = Uhrzeit): DATE(j, m, t),
  DATEVALUE("24.12.2026" / "12/24/2026" / "2026-12-24"), DAY, MONTH, YEAR,
  WEEKDAY (1 = Sonntag), TIME(h, m, s), TIMEVALUE("13:45"), HOUR, MINUTE,
  SECOND, NOW, TODAY
* **Finanzen:** CTERM, DDB, FV, IRR, NPV, PMT, PV, RATE, SLN, SYD, TERM
* **EVAL(text)** rechnet einen Text als Ausdruck aus.

Statt einzelner Werte darf ein ganzes Feld übergeben werden:
`sum(liste)`, `max(werte)`, `npv(0.05, zahlungen)` (**neu**).

## Zahlen in der deutschen und englischen Fassung

| | deutsch | englisch |
|---|---|---|
| Quelltext | `3.5`, `left(s, 3)` | gleich |
| Anzeige in Objekten, `&`, `STRING` | `3,5` | `3.5` |
| `FORMAT(1234.5, 2)` | `1.234,50` | `1,234.50` |
| Eingaben (`get`, `VALUE`) | `3,5`, `1.234,5` und `3.5` | `3.5`, `1,234.5` |
| `EVAL("…")` | `"1,5 + sum(1; 2)"` wie GeoCalc | `"1.5 + sum(1, 2)"` |

Mit `numbers neutral;` am Programmanfang verhält sich auch die deutsche
Fassung bei `&`, `STRING`, Anzeige und `EVAL` wie IZL 2.0 unter
amerikanisch eingestelltem GEOS. `FORMAT` bleibt immer im Landesformat.

## Unterschiede zu IZL 2.0

* Unabhängig von den GEOS-Voreinstellungen; kein Kernel-Patch nötig.
* Namen bis 32 Zeichen, Felder als Funktionsargumente.
* `.IZT`-Token-Dateien des Originals werden am Inhalt erkannt, in
  der Dateiauswahl angezeigt und seit 3.5 ausgeführt (Rückübersetzung
  in Quelltext, Format in [IZT-FORMAT.md](IZT-FORMAT.md)).
  *Datei > Als .IZT speichern* schreibt ein geladenes Programm als
  Token-Datei, seit 3.6 auch mit Bytefeldern (lesend und
  schreibend, wie in IZL 2). Grenzen des alten Formats: Namen bis
  10 Zeichen, höchstens 122 Variablen.
* `play` auf dem PC: Systemklänge und WAV, soweit GEOS es kann.
