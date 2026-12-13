#!/usr/bin/env python3
# Text aus GEOS-Dateien (GEOS-Zeichensatz ~ Mac Roman) - Johannes Moeller 2026, Apache 2.0
import sys,re
d=open(sys.argv[1],'rb').read()
mn=int(sys.argv[2]) if len(sys.argv)>2 else 6
# GEOS charset ~ Mac Roman for high chars; keep 0x0d,0x09
pat=re.compile(rb'[\x09\x0d\x20-\x7e\x80-\xd8]{%d,}'%mn)
for m in pat.finditer(d):
    s=m.group().decode('mac_roman').replace('\r','\n')
    if sum(c.isalpha() for c in s)>len(s)*0.5:
        print(s)
