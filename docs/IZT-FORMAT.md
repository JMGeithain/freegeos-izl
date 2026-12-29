# Das .IZT-Tokenformat von IZL 2.0

Stand: 27.12.2026 · Nachgebaut an echten Dateien, die Johannes
bereitgestellt hat: `POKRSLOT.IZT` (7.680 Byte) mit zugehöriger Quelle
`POKRSLOT.IZL` aus den Installationspaketen `IZL2D_B.ZIP` /
`IZL2D_E.ZIP`, `SOUND.IZT` (1.220 Byte) ohne Quelle und seit 3.7
Bernds `ORRERY.IZT` (20.227 Byte, Planetenmodell) und `MOVE.IZT`
(1.371 Byte, gezielter move-Test). Die Originale liegen nicht in
diesem Repository; hier steht nur der Aufbau, keine Programmtexte.

IZL 3.7 liest `.IZT` über `core/izl_izt.c`: Die Datei wird in
Quelltext zurückübersetzt und läuft dann über den normalen Kern.
*Datei > Als .IZT speichern* schreibt dieselbe Struktur aus einem
geladenen Programm, seit 3.6 auch mit Bytefeldern (Bernd meldete,
dass sie in IZL-2-IZT erlaubt sind und in 3.5 fehlten). Bewiesen
ist der Rundlauf durch den eigenen Lader und der strukturelle
Vergleich mit den Vorlagen; ob das Original von 1995 eine von
IZL 3.7 geschriebene Datei annimmt, ist nicht geprüft.

## Aufbau

Alle Zahlen sind Little-Endian-Wörter, Namen stehen in festen
11-Byte-Feldern (höchstens 10 Zeichen plus Nullbyte).

### Kopf und Heap

| Offset | Inhalt |
|---|---|
| 0 | `0x0012` (fest) |
| 2 | Heapgröße in Byte |
| 4 | Segmentrest aus dem Speicherabzug (wird ignoriert) |
| 6 | `0x0010` (fest, Offset der Chunk-Tabelle) |
| 8, 10 | 0 |
| 12 | Freiblock-Offset (Restwert) |
| 14 | Anzahl der Chunk-Handles |
| 16 | Chunk-Tabelle: je Handle ein Wort mit der Dateiposition des Chunks |

Der Handle-Wert eines Chunks ist `(Tabellenindex + 6) * 2`; Handle 0
heißt „kein Chunk“. Die ersten beiden Tabelleneinträge sind Freiblock
und Tabelle selbst. Ein Chunk besteht aus 2 Byte Vorspann (Rest des
vorigen Chunks), einem Größenwort (Größe ab dem Größenwort) und den
Daten; die Schrittweite zum nächsten Chunk ist die auf 4 gerundete
Chunkgröße (an MOVE/ORRERY nachgemessen).

**Handles hinter der Tabelle (MOVE.IZT, 3.7):** Das Original schreibt
in den Kopf manchmal weniger Handles, als die Datei benutzt (MOVE:
40 im Kopf, aber Handles 92/94 für die letzten Sätze). Die Chunks
liegen trotzdem der Reihe nach im Heap; der Lader läuft den Heap
dann ab dem ersten Chunk durch und zählt mit (an der Tabelle
ausgerichtet, solange sie Einträge hat), streng größen-geprüft,
damit kaputte Dateien weiter eine Meldung geben.

Heap-Chunks in der Reihenfolge der Vorlagen:

1. `????` – Anfangswert von `invoker`,
2. aktueller Pfad (`curdir`), Trenner als Byte `0xFC`,
3. je Objekt ein Zeiger-Chunk (4 Byte je Instanz, im Abzug mit
   Segmentrest),
4. Feldinhalte und Textwerte der Variablen,
5. Anweisungs- und Ausdrucks-Chunks der Funktionen.

### Listen hinter dem Heap

Direkt hinter dem Heap (4 Byte Rest des letzten Blocks dazwischen)
stehen vier Listen, jede mit einem Zählerwort davor – außer der
letzten:

* **Funktionen** (15 Byte): Name[11], Handle des ersten Satzes,
  Handle des letzten Satzes.
* **Symbole** (25 Byte): Name[11], Typ (1 Zahl, 2 Text,
  3 Zahlenfeld, 4 Textfeld, 5 Bytefeld – Typ 5 ist Annahme, siehe
  Grenzen), Wert als GEOS-Float (10 Byte, bei Feldern die
  Zellenzahl), Handle des Inhalts-Chunks. Bytefeld-Inhalt steht
  roh im Chunk, ein Byte je Zelle. Die ersten
  fünf Symbole sind `invoker`, `invokersub`, `bytesread`,
  `error_code`, `curdir`. Gespeichert ist der Wert beim Erzeugen
  der Datei; er wird beim Laden Anfangswert.
* **Objekte** (40 Byte): Handle des Zeiger-Chunks, Anzahl (1 oder
  Feldgröße), Typ (siehe Anweisungstypen), Elternobjekt-Nummer
  (−1 = keines, −2 = Menü), 0, Name[11], 11 Nullbytes,
  `invokes`-Funktionsnummer (−1 = keine), `hidden`-Flagge (−1),
  4 Nullbytes.
* **Objektmodifikationen** ohne Zähler, in Definitionsreihenfolge,
  Nullbytes am Ende sind Füllbytes: Typwort, Objektnummer, dann je
  nach Typ: `display` mit Text = Längenwort + Text; `display` auf
  einem `value`-Objekt = direkt ein GEOS-Float; `position`,
  `char_size`, `pixel_size` = zwei GEOS-Floats; `wrap` = ein
  GEOS-Float; Geometrie-Wörter (`horizontal`, `box`, `center_h`,
  `hug_left`, …) ohne weitere Daten.

### GEOS-Float (10 Byte)

64 Bit Mantisse (normiert, 0,5 ≤ m < 1), dann ein Wort mit
Vorzeichenbit und Exponent (Bias `0x3FFF`).
Wert = m · 2^(Exponent+1). Bewiesen an 4, 5, 13, 100, −1 und den
Feldgrößen der Vorlagen.

### Anweisungen (20 Byte)

| Offset | Inhalt |
|---|---|
| 0 | Größe 20 |
| 2 | Typ (siehe unten) |
| 4 | A: Symbolnummer (Zuweisung, `get`, `put`/`append` ohne Ausdruck), Attribut/Form bei `set`/`draw`/`fill` |
| 6 | B: Objekt- oder Funktionsnummer, sonst −99 |
| 8 | Handle des Ausdrucks |
| 10 | Handle des Indexausdrucks (Zuweisung) bzw. zweiten Ausdrucks |
| 12 | Handle des Objektindex-Ausdrucks |
| 14 | folgender Satz (`else`: hinter dem Zweig, `end_while`: der `while`-Satz) |
| 16 | Sprungziel (`if`/`while`: `else`/`end_if` bzw. hinter `end_while`) |
| 18 | nächster Satz in Quelltextreihenfolge |

**`put`/`append` mit einzelner Variable (ORRERY.IZT, 3.7):** Steht
als Wert nur eine Variable oder ein Bytefeld (`append text,
bytefeld;`), speichert das Original keinen Ausdrucks-Chunk,
sondern die Symbolnummer in Feld A und 0 im Ausdrucksfeld. Bis
3.6.1 meldete der Lader dafür „Ausdruck fehlt“.

Die Sätze einer Funktion bilden über Offset 18 eine Kette vom ersten
bis zum letzten Satz der Funktionsliste. Ausdrucks-Chunks können
zufällig 20 Byte groß sein – darum der Kette folgen, nicht alle
Handles dazwischen lesen.

### Ausdrücke

Ausdrücke stehen als Text im Heap, fast wie im Quelltext. Jeder
Variablenname ist durch ein Byte `0x80 + Symbolnummer` ersetzt
(außerhalb von Zeichenketten). Ein Anführungszeichen in einer
Zeichenkette steht als Byte `0xFD`. Beispiel aus der Vorlage in
Worten: Aus `"Score: " & string(scoreval, 0)` wird derselbe Text mit
einem Namensbyte statt `scoreval`. Funktionsnamen, Zahlen und
Operatoren stehen unverändert da – entgegen der früheren Vermutung
keine Parse-Library-Token, sondern lesbarer Text mit Namensbytes.

### Anweisungstypen

Die Reihenfolge ist die Schlüsselwortliste des Originals mit `if`
an Stelle 1. Bewiesen (in den Vorlagen vorgekommen, seit 3.7 auch
ORRERY/MOVE): 0 `assign`, 1 `if`, 2 `while`, 3 `end`, 4 `text`,
5 `value`, 6 `button`, 9 `label`, 10 `display`, 11 `position`,
12 `end_if`, 13 `else`, 14 `end_while`, 16 `show`, 17 `hide`,
18 `get`, 19 `put`, 20 `call`, 29 `menu_item`, 30 `frame`,
31 `horizontal`, 32 `vertical`, 35 `hug_left`, 37 `center_h`,
40 `box`, 41 `char_size`, 48 `append`, 50 `graphic`, 51 `draw`,
52 `fill`, 53 `set`, 54 `move`, 55 `play`, 56 `timer`. Auch die
Attributnummern bei `set` sind jetzt an ORRERY bewiesen
(0 `pen` mit x/y, 1 `pen_width`, 2 `pen_color`, 3 `fill_color`)
und die Formnummern bei `draw`/`fill` (0 `ellipse`, 1 `line`,
2 `rectangle`). Die übrigen Nummern folgen derselben Liste
(7 `variables`, 8 `function`, 15 `hidden`, 21 `invokes`,
22 `var$def`, 23 `file`, 24 `open`, 25 `close`, 26–28 `seek_*`,
33 `top`, 34 `bottom`, 36 `hug_right`, 38 `center_v`, 39 `wrap`,
42 `pixel_size`, 43 `eval`, 44 `copy`, 45 `rename`, 46 `delete`,
47 `setdir`, 49 `filesel`), sind aber an keiner Vorlage bewiesen.
Ein einzeiliges ENTER-Textfeld hatte das Original nicht (in
ORRERY/MOVE kein solches Objekt); IZL 3.7 `single_line` steht in
der `.IZT` als `char_size` mit Höhe 1 plus `invokes`.

## Grenzen des Nachbaus

* Namen über 10 Zeichen und mehr als 122 Variablen (Namensbyte im
  Ausdruck) kann das alte Format nicht; IZL 3.7 meldet das beim
  Speichern mit dem konkreten Grund statt eine kaputte Datei zu
  schreiben. Der Lader ist tolerant: Umlaute in Namen werden
  eindeutig umgeschrieben, leere Objektnamen und fehlende
  Feldinhalte werden ersetzt, die Listenposition hinter dem Heap
  wird geprüft statt angenommen.
* Bytefelder (`$`-Felder) sind in IZL-2-IZT erlaubt (Bernd), aber
  an keiner unserer Vorlagen bewiesen. IZL 3.7 schreibt sie als
  Typ 5 (nächste freie Nummer nach den bewiesenen Typen 1–4) mit
  rohem Inhalt und liest zusätzlich ein Zahlenfeld (Typ 3), dessen
  Inhalt nur so viele Byte wie Zellen hat, als Bytefeld sowie ein
  Bytefeld mit Float-Inhalt. Ein unbekannter Variablentyp gibt
  eine Meldung mit dem Variablennamen.
* `invoker` als Objektverweis in Anweisungen ist nicht bewiesen;
  der Lader nimmt eine negative Objektnummer als `invoker` an,
  der Schreiber meldet den Fall ehrlich.
* Beim Schreiben speichert IZL 3.7 den aktuellen Zustand (Werte und
  Anzeigen), wie das Original beim Erzeugen. Ausdrucks-Chunks stehen
  vor ihrem Satz statt dahinter; unser Lader liest über die
  Satzkette und die Handles, für das Original ist das ungeprüft.
  Bei `get` steht die Anzahl im ersten Ausdrucksfeld und der
  Zielindex im zweiten (bis 3.5 vertauscht geschrieben, Rundlauf
  `tests/bytefeld.izl` beweist es jetzt).
