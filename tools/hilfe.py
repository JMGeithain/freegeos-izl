#!/usr/bin/env python3
"""Baut aus einer Textdatei eine PC/GEOS-Hilfedatei (ungepackt).

Aufruf: python3 tools/hilfe.py hilfe/izl-de.txt "IZL Hilfe" freegeos/fertig/IZLHILFE.000

Regeln fuer den Text (UTF-8, ein Absatz je Zeile):
  # Kontext | Ueberschrift     neues Thema; Kontext hoechstens 20 Zeichen
  * Text                       Aufzaehlung
  1. Text                      Schritt
  > Text -> Kontext            Eintrag im Inhaltsverzeichnis
  **fett**                     fetter Text
  [Text](Kontext)              Verweis
Das erste Thema muss TOC heissen. Verweise auf fehlende Themen meldet das
Programm. Die Formate entsprechen denen der Hilfen von PC/GEOS.

Die Formatierung entspricht unserer GeoWrite-Ausgabe: Titel 16 pt fett und
kursiv, Text 12 pt, Inhaltsverzeichnis blau (#0000AA) mit Pfeil, gleiche
Raender und Abstaende.

Mit Help2Text wird aus der Hilfedatei ein GeoWrite-Dokument, falls man lieber
dort weiterschreibt.

Aufbau: VM-Datei mit den fuenf Element-Arrays, einem Map-Item und je Thema
einem DB-Item, siehe Include/helpFile.def, Include/Internal/dbaseInt.def und
Library/Kernel/VMem/vmemConstant.def."""
import base64, re, struct, sys

W = lambda *a: struct.pack('<%dH' % len(a), *a)
X = bytes.fromhex

REF = b'\xca\x0e\0'                         # Referenzzaehler, wie GeoWrite ihn setzt
SPRUNG = '\t'


def zeichen(groesse, schnitt=0, blau=0):
    """VisTextCharAttr: Nimbus Sans; Schnitt 0x20 fett, 0x10 kursiv, 1 unterstrichen.
    Farbe wie in unserer Ausgabe: RGB (Flagge 0x80), blau 0 = schwarz, 0xAA = #0000AA"""
    b = bytearray(X('ffff0012000c0000000000000700646400001900000f00000059000000000000000000'))
    b[5], b[7] = groesse, schnitt
    b[8:12] = X('008000%02x' % blau)
    return REF + bytes(b)


def absatz(rahmen, links, rechts, erste, davor, danach):
    """VisTextParaAttr: Raender und Abstaende in 1/8 Punkt; rahmen = Linie unten"""
    b = bytearray(X('ffff000000000000000000000000000000010000000000000f00000000081008195900000000'
                    '200130f2000000002224000002ffff10000000000000000000000000000000'))
    struct.pack_into('<3H', b, 10, links, rechts, erste)
    struct.pack_into('<2H', b, 20, davor, danach)
    if rahmen:
        b[3] = 0x10
        b[29:31] = X('1008')
    return REF + bytes(b)


def absatz_text():
    """VisTextParaAttr wie der Text in unserer Ausgabe: Raender und erster Absatz
    9 pt, 7 pt Abstand unten; die uebrigen Felder stehen so in der Vorlage"""
    b = X('ffff000000000000100048004800480000010000000038000f00000000081008'
          '1959000000001b0130f2000000000000000002ffff10000000000000000000000000000000')
    return REF + b


C = [zeichen(5), zeichen(10), zeichen(16, 0x30), zeichen(12), zeichen(12, 0x20),
     zeichen(12, 0, 0xAA), zeichen(12, 0, 0xAA)]
KLEIN, KLEIN10, TITEL, NORMAL, FETT, TOC, VERWEIS = range(7)
P = [absatz(0, 0, 0, 0, 0, 0), absatz(1, 72, 72, 72, 0, 16), absatz_text(),
     absatz(0, 360, 216, 216, 0, 24),        # Listen: Folgezeilen eingerueckt
     absatz(0, 432, 216, 216, 16, 8),
     absatz(0, 360, 216, 216, 0, 56)]        # letzte Zeile einer Liste: 7 pt Abstand
LEER, KOPF, TEXT, LISTE, INHALT, LISTENENDE = range(6)


def lies(datei):
    """Textdatei -> [(kontext, titel, [(absatzart, zeile)])]"""
    themen = []
    for z in open(datei, encoding='utf8').read().split('\n'):
        z = z.strip()
        if not z:
            continue
        if z.startswith('# '):
            k, t = [q.strip() for q in z[2:].split('|')]
            assert len(k) <= 20, 'Kontext zu lang: ' + k
            assert k not in [q[0] for q in themen], 'Kontext doppelt: ' + k
            themen.append((k, t, []))
        elif z.startswith('* '):
            themen[-1][2].append((LISTE, '\u2022' + SPRUNG + z[2:]))
        elif re.match(r'\d+\. ', z):
            n, t = z.split(' ', 1)
            themen[-1][2].append((LISTE, n + SPRUNG + t))
        elif z.startswith('> '):
            t, k = z[2:].rsplit(' -> ', 1)
            themen[-1][2].append((INHALT, ' ' + chr(0x1a) + SPRUNG + '[%s](%s)' % (t, k)))
        else:
            themen[-1][2].append((TEXT, z))
    assert themen[0][0] == 'TOC', 'Das erste Thema muss TOC heissen'
    return themen


def seite(k, titel, zeilen, typ):
    """ein Thema -> Text und Laeufe (Zeichen, Absatz, Kontext/Verweis)"""
    text, L = '', ([], [], [], [])

    def dazu(s, c, p, t):
        nonlocal text
        for lauf, wert in zip(L, (c, p, t)):
            if not lauf or lauf[-1][1] != wert:
                lauf.append((len(text), wert))
        basis = len(text)
        for i, ch in enumerate(s):
            if ch == '\x1a':
                L[3].append((basis + i, 2))
        text += s
    kontext, ohne = typ(None, k), typ(None, None)
    dazu('\r', KLEIN, LEER, kontext)
    dazu(titel + '\r', TITEL, KOPF, kontext)
    dazu('\r', KLEIN10, LEER, ohne)
    for i, (p, z) in enumerate(zeilen):
        if p == LISTE and (i + 1 == len(zeilen) or zeilen[i + 1][0] != LISTE):
            p = LISTENENDE
        for m in re.finditer(r'\*\*(.+?)\*\*|\[([^]]+)\]\(([^)]+)\)|((?:(?!\*\*|\[[^]]+\]\().)+)', z):
            if m.group(1):
                dazu(m.group(1), FETT, p, ohne)
            elif m.group(2):
                dazu(m.group(2), TOC if p == INHALT else VERWEIS, p, typ(m.group(3), None))
            else:
                dazu(m.group(4), TOC if p == INHALT else NORMAL, p, ohne)
        if i + 1 < len(zeilen):
            dazu('\r', NORMAL, p, ohne)
    return text.encode('mac_roman') + b'\0', L


def feld(elemente, groesse, art, frei=b''):
    """Element-Array als Chunk; groesse 0 = Elemente verschieden lang"""
    kopf = W(len(elemente), groesse, 0, 12, 0xffff) + art
    if not groesse:
        pos = 12 + 2 * len(elemente)
        for e in elemente:
            kopf += W(pos)
            pos += len(e)
    return kopf + b''.join(elemente)


def lmem(handle, chunks, extra=b''):
    """LMem-Block mit den Chunks; Handle-Tabelle direkt hinter dem Kopf"""
    kopf, n = 16 + len(extra), len(chunks) + len(chunks) % 2
    tab, daten, pos = b'', b'', kopf + 2 * n + 2
    for c in chunks:
        roh = W(len(c) + 2) + c             # vor jedem Chunk steht seine Laenge + 2
        roh += b'\0' * (-len(roh) % 4)
        tab += W(pos)
        daten += roh
        pos += len(roh)
    tab += W(0) * (n - len(chunks))
    laenge = kopf + 2 * n + len(daten)
    return W(handle, kopf, 0x100, 0) + W(laenge, n, 0, 0) + extra + tab + daten


def laeufe(l, block):
    """Lauf-Array: ab Zeichen pos gilt Element tok; Endlauf bei 0xffffff"""
    b = W(len(l) + 1, 5, 0, 12, block, 16)
    for pos, tok in l:
        b += struct.pack('<HBH', pos & 0xffff, pos >> 16, tok)
    return b + X('ffffffffff')


def baue(themen, langname):
    # Namen und Typen (Kombinationen aus Verweis und Kontext)
    namen = [k for k, _, _ in themen]
    typen = [(None, None)]

    def typ(verweis, kontext):
        for k in (verweis, kontext):
            assert k is None or k in namen, 'Verweis auf fehlendes Thema: ' + str(k)
        if (verweis, kontext) not in typen:
            typen.append((verweis, kontext))
        return typen.index((verweis, kontext))

    # VM-Handles: Eintraege zu 12 Byte ab 0x20; 0x20 ist der Kopf selbst
    MAPB, ALT, GRUPPE, HN, HC, HP, HT, HG = [0x20 + 12 * i for i in range(1, 9)]
    pfeile = sum(1 for _, _, z in themen for p, _ in z if p == INHALT)
    items = []
    for k, t, z in themen:
        text, (c, p, y, g) = seite(k, t, z, typ)
        items.append(W(0xd500, len(text)) + text +
                     b''.join(W(len(q)) + q for q in (laeufe(c, HC), laeufe(p, HP), laeufe(y, HT), laeufe(g, HG))))
    # Map-Item (HelpFileMapBlock), dahinter die Themen, verteilt auf Item-Bloecke
    items.insert(0, W(2, 0, 0) + b'\0' + W(0, HN, HC, HP, HT, HG) + b'\0' * 32)
    packen = [[]]
    for i in items:
        if packen[-1] and sum(map(len, packen[-1])) + len(i) > 7000:
            packen.append([])
        packen[-1].append(i)

    # Gruppenblock: Kopf 16 Byte, je Item 4 Byte, je Item-Block 6 Byte
    info0 = 16 + 4 * len(items)
    ibl = [0x20 + 12 * (9 + i) for i in range(len(packen))]
    if pfeile:
        GDATA = 0x20 + 12 * (9 + len(packen))
        GDIR = GDATA + 12
        assert GDIR <= 0x20 + 12 * 63, 'zu viele Bloecke fuer Hilfe'
    gr, bl, orte = b'', b'', []
    for i, q in enumerate(packen):
        naechster = info0 + 6 * (i + 1) if i + 1 < len(packen) else 0
        bl += W(naechster, ibl[i], len(q))
        for j in range(len(q)):
            orte.append(16 + 4 * len(orte))
            gr += W(info0 + 6 * i, 20 + 2 * j)
    laenge = info0 + len(bl)
    gruppe = W(GRUPPE, 0, 0x4000, info0, 0, 0, laenge, len(items)) + gr + bl

    # Namen: Kontext in dieser Datei, mit dem DB-Item seiner Seite und 8 Byte Reserve
    N = [REF + b'\0\0' + W(0xffff, orte[i + 1], GRUPPE) + b'\0' * 8 + k.encode('mac_roman') for i, k in enumerate(namen)]
    nr = lambda k: 0xffff if k is None else namen.index(k)
    T = [REF + W(nr(v), 0xffff, nr(k)) + b'\0' for v, k in typen]
    bloecke = [(MAPB, 0xff00, W(MAPB, 0, GRUPPE, orte[0], ALT, GRUPPE, 0, 0)),
               (ALT, 0xff01, W(ALT, 0, 0x8000, 0, 0, 0, 16, 0)),
               (GRUPPE, 0xff01, gruppe),
               (HN, 0, lmem(HN, [feld(N, 0, W(16))])),
               (HC, 0, lmem(HC, [feld(C, 38, b'\0\0')])),
               (HP, 0, lmem(HP, [feld(P, 0, b'\1\0')])),
               (HT, 0, lmem(HT, [feld(T, 10, b'\3\0')]))]
    if pfeile:
        elem = bytearray(base64.b64decode(''.join(GFX_ELEM_B64.split())))
        struct.pack_into('<H', elem, 12 + 2 * 50, pfeile)
        struct.pack_into('<H', elem, 12 + 2 * 50 + 5, GDIR)
        gdata = base64.b64decode(''.join(GFX_GSTR_DATA_B64.split()))
        gdir = bytearray(base64.b64decode(''.join(GFX_GSTR_DIR_B64.split())))
        for off in (0, 16, 56):
            gdir[off:off + 2] = struct.pack('<H', GDATA)
        bloecke.append((HG, 0, lmem(HG, [bytes(elem)])))
        bloecke.append((GDATA, 0xff04, gdata))
        bloecke.append((GDIR, 0xff03, bytes(gdir)))
    else:
        bloecke.append((HG, 0, lmem(HG, [feld([], GRAFIK, b'\2\0')])))
    for i, q in enumerate(packen):
        bloecke.append((ibl[i], 0xff02, lmem(ibl[i], q, W(ibl[i], info0 + 6 * i))))

    # VM-Datei: Kopf, Bloecke, am Ende die Blocktabelle
    eintraege, daten, pos = {}, b'', 24
    for h, uid, b in bloecke:
        b += b'\0' * (-len(b) % 16)
        art = 1 if uid in (0, 0xff02) else 0        # LMem-Block
        eintraege[h] = struct.pack('<HBBHHI', 0, 0xff, art, uid, len(b), pos)
        daten += b
        pos += len(b)
    anzahl = 64
    ende = 0x20 + 12 * anzahl
    groesse = ende + -ende % 16
    frei = [0x20 + 12 * i for i in range(anzahl) if i and 0x20 + 12 * i not in eintraege]
    for h, n in zip(frei, frei[1:] + [0]):
        eintraege[h] = W(n, 0, 0, 0, 0, 0)
    eintraege[0x20] = struct.pack('<HBBHHI', 0, 0xff, 0, 0x8000, groesse, pos)
    benutzt = len(bloecke) + 1
    kopf = W(0xfb, 0, 0, frei[0], ende, 0, len(frei), benutzt, 0, 0, 0, 70) + \
        struct.pack('<I', len(daten) + groesse) + W(0, MAPB) + \
        b''.join(eintraege[0x20 + 12 * i] for i in range(anzahl))
    kopf += b'\0' * (groesse - len(kopf))
    vm = struct.pack('<HHIHH', 0xadeb, groesse, pos, 2, 0) + b'\0' * 12
    name = langname.encode('mac_roman')
    assert len(name) <= 32
    datei = X('c745c153') + name + b'\0' * (36 - len(name)) + DATEIKOPF
    return datei + b'\0' * (256 - len(datei)) + vm + daten + kopf


# GeosFileHeader hinter dem Namen: VM-Datei, Protokoll, Kennung hlpf, Programm hlpv
DATEIKOPF = X('02000000000000000000000001000000686c70660000686c' + '707600000000000000000000')

GRAFIK = 50                              # Laenge eines VisTextGraphic

GFX_ELEM_B64 = """
KAAyAAAADAAUAAIAHgD/AABABBIADAAAAAAAAAAAAAABAAAAAAAAAAAAAAABAAAAAAAAAAAAAAAA
AAAAAAADAP8AAKgCVwAVAAAAAAAAAAAAAAEAAAAAAAAAAAAAAAEAAAAAAAAAAAAAAAAAAAAAAAkA
AAAA+AASAAwAAAAAAAAAAAAAAQAAAAAAAAAAAAAAAQAAAAAAAAAAAAAAAAAJAAYAGgD/AAAYBSMA
IgAAAAAAAAAAAAABAAAAAAAAAAAAAAABAAAAAAAAAAAAAAAAAAAAAAABAP8AALwDUwAUAAAAAAAA
AAAAAAEAAAAAAAAAAAAAAAEAAAAAAAAAAAAAAAAAAAAAAAQA/wAABAQ1ABwAAAAAAAAAAAAAAQAA
AAAAAAAAAAAAAQAAAAAAAAAAAAAAAAAAAAAABQD/AAC0AjQAGwAAAAAAAAAAAAABAAAAAAAAAAAA
AAABAAAAAAAAAAAAAAAAAAAAAAAGAP8AAEQDNwAbAAAAAAAAAAAAAAEAAAAAAAAAAAAAAAEAAAAA
AAAAAAAAAAAAAAAAAAcA/wAAjAM0ABsAAAAAAAAAAAAAAQAAAAAAAAAAAAAAAQAAAAAAAAAAAAAA
AAAAAAAACAD/AACAAzcAGwAAAAAAAAAAAAABAAAAAAAAAAAAAAABAAAAAAAAAAAAAAAAAAAAAAAZ
AP8AACwDWAAWAAAAAAAAAAAAAAEAAAAAAAAAAAAAAAEAAAAAAAAAAAAAAAAALAALAAoA/wAAaANU
ABYAAAAAAAAAAAAAAQAAAAAAAAAAAAAAAQAAAAAAAAAAAAAAAAAqAAsACQD/AABgAjYAHgAAAAAA
AAAAAAABAAAAAAAAAAAAAAABAAAAAAAAAAAAAAAAABsADwAMAP8AAAwCOAAcAAAAAAAAAAAAAAEA
AAAAAAAAAAAAAAEAAAAAAAAAAAAAAAAAHAAOAA0A/wAAeAJLABQAAAAAAAAAAAAAAQAAAAAAAAAA
AAAAAQAAAAAAAAAAAAAAAAAAAAAADgD/AACcAiIAIAAAAAAAAAAAAAABAAAAAAAAAAAAAAABAAAA
AAAAAAAAAAAAAAAAAAATAP8AABAETAAWAAAAAAAAAAAAAAEAAAAAAAAAAAAAAAEAAAAAAAAAAAAA
AAAAJgALACAA/wAAcAQkACIAAAAAAAAAAAAAAQAAAAAAAAAAAAAAAQAAAAAAAAAAAAAAAAASABEA
DwD/AAD0BDgAHAAAAAAAAAAAAAABAAAAAAAAAAAAAAABAAAAAAAAAAAAAAAAABwADgASAP8AAMQB
XAATAAAAAAAAAAAAAAEAAAAAAAAAAAAAAAEAAAAAAAAAAAAAAAAAAAAAACYA/wAAhAJUABYAAAAA
AAAAAAAAAQAAAAAAAAAAAAAAAQAAAAAAAAAAAAAAAAAqAAsAEAD/AAAcBCYAJAAAAAAAAAAAAAAB
AAAAAAAAAAAAAAABAAAAAAAAAAAAAAAAABMAEgAVAP8AAKABNAAcAAAAAAAAAAAAAAEAAAAAAAAA
AAAAAAEAAAAAAAAAAAAAAAAAGgAOABYA/wAAYAU0ABwAAAAAAAAAAAAAAQAAAAAAAAAAAAAAAQAA
AAAAAAAAAAAAAAAaAA4AEQD/AAB0AzYAGgAAAAAAAAAAAAABAAAAAAAAAAAAAAABAAAAAAAAAAAA
AAAAABsADQAYAP8AAJAFJAAkAAAAAAAAAAAAAAEAAAAAAAAAAAAAAAEAAAAAAAAAAAAAAAAAEgAS
AP///wAAeAU2ABoAAAAAAAAAAAAAAQAAAAAAAAAAAAAAAQAAAAAAAAAAAAAAAAAbAA0AFwD/AABs
BSQAIwAAAAAAAAAAAAABAAAAAAAAAAAAAAABAAAAAAAAAAAAAAAAAAAAAAAbAP8AAPACVwASAAAA
AAAAAAAAAAEAAAAAAAAAAAAAAAEAAAAAAAAAAAAAAAAAAAAAABwA/wAAPAJXABIAAAAAAAAAAAAA
AQAAAAAAAAAAAAAAAQAAAAAAAAAAAAAAAAAAAAAAHQD/AAA8BSIAIwAAAAAAAAAAAAABAAAAAAAA
AAAAAAABAAAAAAAAAAAAAAAAAAAAAAAAAP8AALwGPQAUAAAAAAAAAAAAAAEAAAAAAAAAAAAAAAEA
AAAAAAAAAAAAAAAAAAAAACQA/wAA/AUiACEAAAAAAAAAAAAAAQAAAAAAAAAAAAAAAQAAAAAAAAAA
AAAAAAAAAAAAJQD/AAAABWEAEQAAAAAAAAAAAAABAAAAAAAAAAAAAAABAAAAAAAAAAAAAAAAAAAA
AAAhAP8AAOwGYwASAAAAAAAAAAAAAAEAAAAAAAAAAAAAAAEAAAAAAAAAAAAAAAAAAAAAACIA/wAA
sAZ4AA8AAAAAAAAAAAAAAQAAAAAAAAAAAAAAAQAAAAAAAAAAAAAAAAAAAAAAIwD/AAAIA1sAFAAA
AAAAAAAAAAABAAAAAAAAAAAAAAABAAAAAAAAAAAAAAAAAAAAAAAfAP8AAHwEaAASAAAAAAAAAAAA
AAEAAAAAAAAAAAAAAAEAAAAAAAAAAAAAAAAAAAAAACcA/wAAqAVYABYAAAAAAAAAAAAAAQAAAAAA
AAAAAAAAAQAAAAAAAAAAAAAAAAAsAAsACwD/AADABSgAFAAAAAAAAAAAAAABAAAAAAAAAAAAAAAB
AAAAAAAAAAAAAAAAABQACgA=
"""

GFX_GSTR_DATA_B64 = """
AAAYAAABAABABQIAAAAAAAAAAAD4AP//HgAAACIFwQAAAAAACACKAZMBnAGlAaYBrwGwAbkBwAHC
AcUB0wHYAdkB3gHfAegB6QEGAg8CEAIZAhoCIwIsAjUCNgI/AkACSQJQAlICVQJjAmgCaQJuAm8C
eAJ5ApYCnwKgAqkCqgKzArwCxQLGAs8C0ALZAvYC/QL/AgIDEAMVAxYDGwMcAyUDJgNDA0wDTQNW
A1cDdAN9A34DhwOIA5EDmgOjA6QDrQOuA7cD1APbA90D4APhA+oD6wP0A/UD9gP3A/gD+QP6A/sD
/AP9A/4D/wMABAEEAgQDBAQEBQQGBAcECAQJBAoEDwQUBBUEHgQfBCQEJQQuBC8ENAQ1BD4EPwRE
BEUETgRPBFQEVQReBF8EZARlBG4EbwR0BHUEfgR/BIQEhQSOBI8ElASVBJ4EnwSkBKUErgSvBLQE
tQS+BL8E0ATdBOoE6wTsBO0E7gTvBPAE8QTyBPME9AT1BPYE+AT5BPoECAUNBQ4FDwUQBREFEgUT
BRQFFQUWBRcFGAUZBRoFGwUcBR0FHgUfBQP3//r/CQAGABRR////pf7//xIAsAAAk+gAAGAUAAAA
AAAAAAAZEgBQrgBtF1oBeIAAAAAZAWIBewAAb4AAAAAZAQAAAAAAAQBwALABABlj+P/7/xkSAAD4
/wAA+/8YEwAAAQAAAAAAAAAAAAAAAQAAAAAAAAAAAAAAAABkAAAIAAAABQAZEgAACAAAAAUAGAP4
//v/CAAFABQr////n////xIAAAAAAIoAAGAUAAAAAAAAAAAZEgAA1QAAdmAAeIAAAAAZAWIBewAA
b4AAAAAZAQAAAAAAAQBwALABABlj+f/8/xkSAAD5/wAA/P8YEwAAAQAAAAAAAAAAAAAAAQAAAAAA
AAAAAAAAAABkAAAHAAAABAAZEgAABwAAAAQAGAP5//z/BwAEABTW/v///f3//xIAAAAAAAAAAGAU
AAAAAAAAAAAZEgAAKgEAAAMCE8xMAQAAAAAAAAAAAMxMAQAAAAAAAAAAAAAAAAB4gAAAABkBYgF7
AABvgAAAABkBAAAAAAABAHAAsAEAGWP7//3/GRIFAPv/AwD9/xgTAAABAAAAAAAAAAAAAAABAAAA
AAAAAAAAAAAAAGQAAAAAAAAAABkSAAAAAAAAAAAYEwAAAQAAAAAAAAAAAAAAAQAAAAAAAAAAAAAA
AABkAAAFAAAAAwAZEgAABQAAAAMAGAP7//3/BQADABQr////qf///xIAAAAAAIAAAGAUAAAAAAAA
AAAZEgAA1QAAgFYAEwAAAAAAEAAAAOD//wAAAAAAAAAAAAAAAAAAAAB4gAAAqhkBYgF7AAAZEgAA
AAAAgAwAYBIAANH/AADK/2BhYGFgYWBhYGFgYWBhYGFgYWBhYGGgAQABAGMAAAAAGRIAAAAAAAAA
ABhjAAAAABkSAAAAAAAAAAAYYwAAAAAZEgAAAAAAAAAAGGMAAAAAGRIAAAAAAAAAABhjAAAAABkS
AAAAAAAAAAAYYwAAAAAZEgAAAAAAAAAAGGMAAAAAGRIAAAAAAAAAABhjAAAAABkSAAAAAAAAAAAY
YwAAAAAZEgAAAAAAAAAAGGMAAAAAGRIAAAAAAAAAABhjAAAAABkSAAAAAAAAAAAYMgQATwAEAE8A
LwAEAC8ABAAzLwAEAFoATwBaAE8AM1oATwAEAE8ABABPABoaGhoaGhoaGhoaoUkAYRpvgAAAAFkB
AAAAAAABAHAAsAEAGmEaGhoaGmEaGhoaYRoaGhphAAAA
"""

GFX_GSTR_DIR_B64 = """
vAAcAAABAAA8AAIAAAAAALwAHAAAAPgAAACaASIAAAAaAAIACAAAAAgA/////wAAAADAAAAAQAW8
AEoFRAAAAA==
"""

if __name__ == '__main__':
    themen = lies(sys.argv[1])
    open(sys.argv[3], 'wb').write(baue(themen, sys.argv[2]))
    print('%d Themen -> %s' % (len(themen), sys.argv[3]))
