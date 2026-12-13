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
if [ "$fail" = 0 ]; then echo "Alle $n Tests bestanden."; else echo "$fail von $n Tests fehlgeschlagen."; exit 1; fi
