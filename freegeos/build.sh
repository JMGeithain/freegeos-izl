#!/bin/sh
# IZL 3 fuer FreeGEOS bauen (Linux/WSL), beide Sprachfassungen.
# Voraussetzung: FreeGEOS-SDK eingerichtet (ROOT_DIR, LOCAL_ROOT, WATCOM,
# PATH mit $ROOT_DIR/bin), siehe freegeos/BAUEN.md.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
repo=$(dirname "$here")
: "${LOCAL_ROOT:?LOCAL_ROOT ist nicht gesetzt}"
mkdir -p "$here/fertig"
for app in IZL IZLEN; do
    lower=$(echo $app | tr 'A-Z' 'a-z')
    dst="$LOCAL_ROOT/Appl/$app"
    rm -rf "$dst"; mkdir -p "$dst"
    cp "$here/$app/"* "$dst/"
    # Musterumbau 3.6.1: izlapp.goc ist die eigene Uebersetzungseinheit
    # mit der ganzen Implementierung, izlapp.goh nur die Schnittstelle
    # (Klassen-Deklarationen). Beide Sprachfassungen teilen sie sich.
    cp "$here/izlapp.goc" "$here/izlapp.goh" "$here/izlicon.goh" "$here/izllogo.goh" "$dst/"
    cp "$repo/core/"*.c "$repo/core/"*.h "$dst/"
    # Grenzen fuer 16 Bit (jede Tabelle unter 64 KB).
    # Englisch (IZLEN): IZL_EN per GOCFLAGS fuer den GOC-Teil von
    # izlapp.goc; dort wird der Schalter in den C-Teil uebernommen,
    # damit sichtbare Texte und Meldungen dieselbe Sprache haben.
    # Deutsch (IZL) ist der Standardfall ohne IZL_EN.
    {
        echo 'XCCOMFLAGS += -DIZL_MAX_STR=1025 -DIZL_MAX_SYMS=300 -DIZL_MAX_OBJS=300 -DIZL_MAX_NODES=1400 -DIZL_MAX_STMTS=1500 -DIZL_ARGMAX=64 -DIZL_MAX_CALLDEPTH=24 $(IZLDEBUG)'
        if [ "$app" = IZLEN ]; then echo 'GOCFLAGS += -DIZL_EN'; fi
        echo '#include <$(SYSMAKEFILE)>'
    } > "$dst/local.mk"
    (cd "$dst" && mkmf >/dev/null && pmake depend >/dev/null 2>&1; pmake && pmake "$lower.geo")
    cp "$dst/${lower}ec.geo" "$here/fertig/${lower}ec.geo"
    cp "$dst/$lower.geo" "$here/fertig/$lower.geo"
done
ls -l "$here/fertig"
