#!/bin/sh
# Alle Tests in deutscher und englischer Fassung ausfuehren.
# UPDATE=1 sh tests/run_tests.sh  schreibt die erwarteten Ausgaben neu.
set -u
cd "$(dirname "$0")/.."
BIN="$(pwd)/build/izlhost"
fail=0; n=0
for prog in tests/*.izl; do
    name=$(basename "$prog" .izl)
    for lang in de en; do
        n=$((n+1))
        work=$(mktemp -d)
        script="$(pwd)/tests/$name.scr"
        [ -f "$script" ] || script=/dev/null
        (cd "$work" && "$BIN" -$lang -now "2026-12-14 00:03:07" "$OLDPWD/$prog" "$script") > "$work/out.txt" 2>&1
        exp="tests/expected/$name.$lang.out"
        if [ "${UPDATE:-0}" = 1 ]; then
            cp "$work/out.txt" "$exp"
        elif ! cmp -s "$work/out.txt" "$exp"; then
            echo "FEHLER: $name ($lang)"; diff -u "$exp" "$work/out.txt" | head -20; fail=$((fail+1))
        fi
        rm -rf "$work"
    done
done
# .IZT-Rundlauf mit eigenen Beispielen (kein Originalmaterial):
# token (Grundlagen), bytefeld (Bytefelder in .IZT, Bernds Fund)
# matrix (moeglichst viele Sprachmittel) und eingabe
# (single_line + 1024 Zeichen, 3.7) als .IZT schreiben,
# die .IZT laden und mit demselben Skript ausfuehren - die Ausgabe
# muss gleich sein. Dazu eine abgeschnittene und eine falsche
# .IZT: klare Meldung, kein Absturz.
for lang in de en; do
  for prog in token bytefeld matrix eingabe; do
    n=$((n+1))
    work=$(mktemp -d)
    (cd "$work" && "$BIN" -$lang -izt-out TOKEN.IZT "$OLDPWD/tests/$prog.izl" > /dev/null 2>&1 &&
     "$BIN" -$lang TOKEN.IZT "$OLDPWD/tests/$prog.scr" > izt.out 2>&1 &&
     "$BIN" -$lang "$OLDPWD/tests/$prog.izl" "$OLDPWD/tests/$prog.scr" > izl.out 2>&1)
    if ! cmp -s "$work/izt.out" "$work/izl.out"; then
        echo "FEHLER: $prog-Rundlauf ($lang)"; diff -u "$work/izl.out" "$work/izt.out" | head -20; fail=$((fail+1))
    fi
    rm -rf "$work"
  done
    n=$((n+1))
    work=$(mktemp -d)
    (cd "$work" && "$BIN" -$lang -izt-out TOKEN.IZT "$OLDPWD/tests/token.izl" > /dev/null 2>&1)
    head -c 400 "$work/TOKEN.IZT" > "$work/KAPUTT.IZT"
    if (cd "$work" && "$BIN" -$lang KAPUTT.IZT > kaputt.out 2>&1); then
        echo "FEHLER: kaputte .IZT angenommen ($lang)"; fail=$((fail+1))
    fi
    printf 'kein token' > "$work/FALSCH.IZT"
    if (cd "$work" && "$BIN" -$lang FALSCH.IZT > falsch.out 2>&1); then
        echo "FEHLER: falsche .IZT angenommen ($lang)"; fail=$((fail+1))
    fi
    rm -rf "$work"
done
# Standard-DOS-Textformat (CP850, CR+LF): dostext.izl schreibt
# quelle.txt per put und kopiert sie zeilenweise nach kopie.txt.
# quelle.txt muss exakt die DOS-Bytes haben (Umlaute CP850, jeder
# Umbruch CR+LF, kein reines CR/LF) und kopie.txt bytegleich sein.
for lang in de en; do
    n=$((n+1))
    work=$(mktemp -d)
    (cd "$work" && "$BIN" -$lang "$OLDPWD/tests/dostext.izl" "$OLDPWD/tests/dostext.scr" > /dev/null 2>&1)
    printf 'Gr\201\341e aus DOS\r\nZweite Zeile \204\224\201 \216\231\232 \341\r\n\r\nLetzte Zeile ohne Umbruch' > "$work/erwartet.txt"
    if ! cmp -s "$work/quelle.txt" "$work/erwartet.txt"; then
        echo "FEHLER: dostext quelle.txt kein DOS-Format ($lang)"; od -c "$work/quelle.txt" | head; fail=$((fail+1))
    fi
    if ! cmp -s "$work/quelle.txt" "$work/kopie.txt"; then
        echo "FEHLER: dostext Kopie nicht bytegleich ($lang)"; od -c "$work/kopie.txt" | head; fail=$((fail+1))
    fi
    rm -rf "$work"
done
# CSV-Logbuch (Bernds Fund, 1.1.2027): Datei einmal oeffnen,
# 50-mal seek_end + lange Verkettung + put. logbuch.csv muss
# genau 50 gleiche Zeilen im DOS-Format haben (CR+LF).
for lang in de en; do
    n=$((n+1))
    work=$(mktemp -d)
    (cd "$work" && "$BIN" -$lang "$OLDPWD/tests/csvlog.izl" "$OLDPWD/tests/csvlog.scr" > /dev/null 2>&1)
    : > "$work/erwartet.csv"
    i=0; while [ $i -lt 50 ]; do
        printf '01.01.2027,23:59,DLF,153,S9,AM,Test\r\n' >> "$work/erwartet.csv"
        i=$((i+1))
    done
    if ! cmp -s "$work/logbuch.csv" "$work/erwartet.csv"; then
        echo "FEHLER: csvlog logbuch.csv nicht 50 Zeilen ($lang)"; wc -l "$work/logbuch.csv"; fail=$((fail+1))
    fi
    rm -rf "$work"
done
if [ "$fail" = 0 ]; then echo "Alle $n Tests bestanden."; else echo "$fail von $n Tests fehlgeschlagen."; exit 1; fi
