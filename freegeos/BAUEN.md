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
(`local.mk`) und baut beide Fassungen. Ergebnis in `freegeos/fertig/`:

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
