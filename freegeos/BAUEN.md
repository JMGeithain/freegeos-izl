# IZL für FreeGEOS bauen

Gebaut wird mit dem FreeGEOS-SDK aus [bluewaysw/pcgeos](https://github.com/bluewaysw/pcgeos)
und Open Watcom 2.0 (Snapshot 2020-12-01), hier unter Linux (Ubuntu 24.04);
unter WSL genauso.

## Werkzeuge einrichten (einmalig)

```sh
# Open Watcom
mkdir -p /opt/watcom && tar -xzf ow-snapshot.tar.gz -C /opt/watcom
# FreeGEOS-Quelltext und SDK-Bibliotheken
git clone https://github.com/bluewaysw/pcgeos ~/pcgeos
#   pcgeos-sdk.zip (Release CI-latest) entpacken und Appl, CInclude, Include,
#   Installed, Library hineinkopieren (vorhandene Dateien behalten)

export WATCOM=/opt/watcom ROOT_DIR=~/pcgeos LOCAL_ROOT=~/pcgeos/Local
export PATH=$WATCOM/binl64:$WATCOM/binl:$ROOT_DIR/bin:$PATH INCLUDE=$WATCOM/lh

cd $ROOT_DIR/Tools/pmake/pmake && wmake install    # pmake
cd $ROOT_DIR/Installed/Tools && pmake install        # goc, glue, esp, mkmf ...
```

## IZL bauen

```sh
sh freegeos/build.sh
```

Das Skript kopiert Oberfläche (`freegeos/`) und Interpreterkern (`core/`)
nach `$LOCAL_ROOT/Appl/IZL` und `…/IZLEN`, setzt die Grenzen für 16 Bit
(`local.mk`) und baut beide Fassungen.

Seit 3.6.1 (Musterumbau wie Notensatz 2.0.1) ist die Oberfläche eine
eigene Übersetzungseinheit: `freegeos/izlapp.goc` enthält Objekte,
Zustand, Backend und alle `@method`-Einträge beider Klassen,
`freegeos/izlapp.goh` nur noch die Klassen-Deklarationen
(Schnittstelle, mit `@ifndef`-Schutz). `IZL/izl.goc` und
`IZLEN/izlen.goc` sind dünne Startdateien und binden nur die
Schnittstelle ein. Englisch wählt der Schalter `IZL_EN` per
`GOCFLAGS += -DIZL_EN` in der `local.mk` der IZLEN-Fassung (schreibt
`build.sh`); `izlapp.goc` übernimmt ihn in den C-Teil, damit GOC- und
C-Zweige dieselbe Sprache wählen. Deutsch ist der Standardfall ohne
`IZL_EN`. Alle Methoden einer Klasse stehen in dieser einen Einheit –
in mehreren `.goc` würde jede eine eigene `ClassStruct`-Kopie erzeugen
und Methoden der anderen Kopie würden nie gerufen (Notensatz-Lehre);
`@classdecl` steht deshalb nur in `izlapp.goc`. Token (`IZL3`/`IZLE`,
16506), Ressourcen und der Kern in `core/` sind unverändert. Ergebnis in `freegeos/fertig/`:

| Datei | Inhalt |
|---|---|
| `izl.geo` | deutsche Fassung „IZL“ (Token `IZL3`, Hersteller-ID 16506) |
| `izlen.geo` | englische Fassung „IZL English“ (Token `IZLE`) |
| `izlec.geo`, `izlenec.geo` | Fehlerprüf-Fassungen (EC) |

`IZLDEBUG=-DIZL_DEBUG sh freegeos/build.sh` baut eine Testfassung: sie
schreibt `DOCUMENT\IZLDBG.TXT` mit einer Ablaufspur und führt nach dem Laden
ein Testskript aus (`[IZL] script = C:\…\TEST.SCR`, Zeilen
`type NAME TEXT` und `click NAME`).

## Was beim Bauen wichtig war

* `core/izl.c` heißt `izl_run.c`, weil sonst `izl.c` und `izl.goc` beide
  `izl.obj` erzeugen.
* Der Kern ruft die Oberfläche über Funktionszeiger. Unter GEOS sind solche
  Zeiger nur für **festen** Code gültig – darum liegen alle Backend-Funktionen
  in der festen Ressource `IzlBackCode` (`#pragma code_seg`).
* Der Objektblock eines Programms (`ObjDuplicateResource`) muss vom
  **UI-Thread** bedient werden (`MemGetInfo(…, MGIT_EXEC_THREAD)`), sonst
  stürzt GEOS beim ersten Aktualisieren mit KR-09 ab.
* Programme werden nicht in `MSG_GEN_PROCESS_OPEN_APPLICATION` geladen,
  sondern per `@send, forceQueue` danach.
* Unter FreeGEOS ist `log()` der Zehnerlogarithmus; der Kern benutzt deshalb
  `ln()` (siehe `IZL_LN` in `core/izl_int.h`).

### Keine Mathe-Funktionen aus watcomc.geo

`floor()`, `sqrt()`, `sin()`, `ln()` usw. aus `math.h` landen bei Watcom in
`watcomc.geo`. Diese Einträge kamen dort erst im Mai 2026 hinzu, **ohne**
dass sich die Protokollnummer der Bibliothek änderte. Auf älteren
FreeGEOS-Ständen lädt das Programm trotzdem, der Aufruf springt dann ins
Leere (wechselnde Fehler KR-01, KR-03, KR-06, KR-07). Deshalb leitet
`core/izl_int.h` diese Funktionen unter GEOS auf eigene Hüllen in
`core/izl_util.c` um, die den Gleitkomma-Stapel der Math-Bibliothek
benutzen (`FloatIEEE64ToGeos80`, `FloatInt`, `FloatSqrt`, …,
`FloatGeos80ToIEEE64`). Die Grundrechenarten (`__FDA`, `__FDM` …) gibt es
in `watcomc.geo` seit Juli 2025 und sie bleiben in Gebrauch.

Prüfen: `strings *.obj | grep -E "^(FLOOR|SQRT|LN|EXP|SIN|COS)$"` darf im
Bauordner nichts finden.

### GString-Bilder brauchen GSEndString

Jedes `gstring { ... }` in einem `@visMoniker` muss mit `GSEndString()`
enden. Ohne die Endmarke liest GEOS hinter dem Bild weiter und führt
Speicherreste als Zeichenbefehle aus: Linien quer über den Bildschirm,
beim zweiten Öffnen des Info-Fensters hing sich das System auf.
`tools/make_icon.py` schreibt die Endmarke inzwischen selbst.

Die Testfassung kennt im Skript (`[IZL] script`) außerdem die Zeilen
`about`, `close` und `wait TICKS`, um das Info-Fenster zu prüfen.

### Reste aus einer gespeicherten Sitzung entfernen

`RemoveStaleChildren()` laesst alles stehen, was aus der eigenen
`Interface`-Ressource stammt, und entfernt nur Kopien von `ProgResource`
und Vorlagen. Frueher stand dort eine feste Liste bekannter Kinder; ein
neuer Dialog (Neues Programm) fehlte darin und wurde beim Start unbrauchbar
gemacht – samt `MSG_META_BLOCK_FREE` an die Interface-Ressource.

### Zeichensatz der Programmdateien

IZL-Programme sind Textdateien. Der Text-Editor (TEDIT) und IZL 2.0
schreiben DOS-Textdateien (Codepage des Systems); Windows-/Linux-Editoren
schreiben UTF-8. `LoadProgram` erkennt seit 3.2 gültiges UTF-8 (BOM
erlaubt) und setzt es in `ConvertUtf8ToGeos` in den GEOS-Zeichensatz um,
sonst ruft es wie bisher `LocalDosToGeos`. *Datei > Neues Programm*
schreibt die Vorlage mit `LocalGeosToDos`. Der Linux-Host liest ebenfalls
UTF-8 (mit BOM) und sonst Codepage 850. Die mitgelieferten `.izl`-Dateien
in `tests/` und `beispiele/` sind DOS-Textdateien (CP850, CR+LF,
8.3-Dateinamen), damit sie im GEOS-Editor zeilenweise erscheinen.

Weitere Testskript-Zeilen: `new NAME` (Neues Programm anlegen), `newdlg`.
