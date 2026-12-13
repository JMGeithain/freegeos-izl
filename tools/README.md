# Werkzeuge

`uniextract.py` packt Installationspakete des UniInstallers (GEOS-VM-Dateien
`*.000`, `*.002`) aus. Die eingepackten Dateien liegen dort als HugeArrays;
das Werkzeug schreibt sie als `file01.bin`, `file02.bin` … und nennt den
GEOS-Namen, falls die Datei einen GEOS-Kopf hat.

    python3 tools/uniextract.py IZL_2_0_.002 ausgepackt/

`geostr.py` holt lesbaren Text aus GEOS-Dateien (GeoWrite-Dokumente,
Programme) und wandelt den GEOS-Zeichensatz in Unicode.

    python3 tools/geostr.py IZL_MANU.000 8 > handbuch.txt
