/*
 * IZL 3 - alte Token-Dateien (.IZT) lesen und schreiben
 *
 * IZL 2.0 konnte ein Programm als .IZT ablegen: ein Abzug seiner
 * internen Speicherbloecke, damit die Benutzerfassung (IZLSHARE.GEO)
 * Programme ohne Quelltext ausfuehren konnte. Das Format ist im
 * Dezember 2026 an zwei echten Dateien nachgebaut worden
 * (POKRSLOT.IZT mit zugehoeriger Quelle POKRSLOT.IZL und der kleinen
 * SOUND.IZT); die vollstaendige Beschreibung mit Belegen steht in
 * docs/IZT-FORMAT.md. Kurzform:
 *
 *   Kopf (16 Byte): 0x12, Heapgroesse, Segmentrest, 0x10, 0, 0,
 *                   Freiblock, Anzahl Chunk-Handles
 *   Chunk-Tabelle:  je Handle ein Wort = Dateiposition des Chunks.
 *                   Handle-Wert = (Tabellenindex + 6) * 2.
 *                   Chunk: 2 Byte Vorspann, Wort Groesse (ab dem
 *                   Groessenwort), dann die Daten.
 *   Heap:           Zeichenketten, Feldinhalte, Objektzeiger,
 *                   Anweisungen (20 Byte) und Ausdruecke als Text,
 *                   in dem jeder Variablenname durch ein Byte
 *                   0x80 + Symbolnummer ersetzt ist.
 *   Danach:         Funktionsliste (Name[11], erster/letzter Satz),
 *                   Symbolliste (Name[11], Typ, GEOS-Float, Chunk),
 *                   Objektliste (40 Byte je Objekt) und die Liste
 *                   der Objektmodifikationen (display, Geometrie).
 *
 * Lesen: Die Datei wird in IZL-Quelltext zurueckuebersetzt und laeuft
 * dann ueber den ganz normalen Kern (izl_load). Das ist der Weg, der
 * sich beweisen laesst: Alles, was der Kern mit Quelltext kann, kann
 * er damit auch mit .IZT, und ein Fehler im Nachbau faellt als
 * Ladefehler auf statt als still falsches Verhalten.
 *
 * Schreiben: Aus den Tabellen des geladenen Programms wird dieselbe
 * Struktur wieder erzeugt ("Als .IZT speichern"), seit 3.6 auch
 * mit Bytefeldern (Bernd meldete, dass sie in IZL-2-IZT erlaubt
 * sind und in 3.5 fehlten). Bewiesen ist der
 * Rundlauf durch unseren eigenen Lader und der strukturelle Vergleich
 * mit den Vorlagen; ob das Original von 1995 die Datei annimmt, ist
 * nicht geprueft und wird in der Doku ehrlich so benannt.
 *
 * Copyright 2026 Johannes Moeller, Apache License 2.0
 */
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "izl_int.h"

/* ===================================================================== */
/*  Kleine Hilfen: Zahlen aus der Datei, wachsender Textpuffer           */
/* ===================================================================== */

/* Lesehilfe: Die erste Haelfte liest eine .IZT (Kopf und Listen
 * pruefen, dann Variablen, Objekte und Funktionen als Quelltext
 * ausgeben), die zweite schreibt eine (Chunks sammeln, Saetze
 * und Listen erzeugen). Gemeinsam sind die kleinen Hilfen hier:
 * Wort lesen/schreiben (little-endian wie in der Datei),
 * GEOS-Float umrechnen und der wachsende Textpuffer Buf, in den
 * beide Richtungen schreiben. Fehler gehen immer als Text in
 * err zurueck, nie als Absturz. */
static unsigned rd16(const unsigned char *d, long o)
{
    return (unsigned)d[o] | ((unsigned)d[o + 1] << 8);
}
static int rd16s(const unsigned char *d, long o)
{
    unsigned v = rd16(d, o);
    return v >= 0x8000u ? (int)v - 65536 : (int)v;
}
static void wr16(unsigned char *d, long o, unsigned v)
{
    d[o] = (unsigned char)(v & 255);
    d[o + 1] = (unsigned char)((v >> 8) & 255);
}

/* GEOS-FloatNum (10 Byte): 64 Bit Mantisse (0,5 <= m < 1, normiert
 * mit gesetztem oberstem Bit), dann Vorzeichen + Exponent mit
 * Bias 0x3FFF. Wert = m * 2^(Exponent+1). Beispiele aus den
 * Vorlagen: 4, 5, 13, 100, -1 - siehe docs/IZT-FORMAT.md. */
static double geos_float(const unsigned char *b)
{
    double m = 0.0, scale = 1.0;
    int i, e;
    unsigned expw = rd16(b, 8);
    for (i = 7; i >= 0; i--) { scale /= 256.0; m += b[i] * scale; }
    if (m == 0.0) return 0.0;
    e = (int)(expw & 0x7FFF) - 0x3FFF + 1;
    while (e > 0) { m *= 2.0; e--; }
    while (e < 0) { m /= 2.0; e++; }
    return (expw & 0x8000) ? -m : m;
}
static void geos_float_put(unsigned char *b, double v)
{
    int e = 0, i;
    memset(b, 0, 10);
    if (v == 0.0) return;
    if (v < 0) { b[9] |= 0x80; v = -v; }
    while (v >= 1.0) { v /= 2.0; e++; }
    while (v < 0.5) { v *= 2.0; e--; }
    /* jetzt 0,5 <= v < 1, Wert = v * 2^e, Exponentwort = e-1+Bias */
    for (i = 7; i >= 0; i--) {
        int byte;
        v *= 256.0;
        byte = (int)v;
        if (byte > 255) byte = 255;
        b[i] = (unsigned char)byte;
        v -= byte;
    }
    wr16(b, 8, (unsigned)((e - 1 + 0x3FFF) & 0x7FFF) | (b[9] & 0x80 ? 0x8000u : 0u));
}

/* Wachsender Puffer fuer den zurueckuebersetzten Quelltext und fuer
 * die zu schreibende Datei. Unter GEOS bleibt er unter 64 KB, weil
 * LoadProgram Dateien ohnehin auf 60000 Byte begrenzt. */
/* rd16/wr16 sind die einzigen Stellen, die die Bytefolge der
 * Datei kennen; rd16s liest vorzeichenbehaftet (Objekt-Eltern
 * und invokes koennen -1/-2 sein). Alle Positionen sind long,
 * damit auch eine grosse Datei auf 16-Bit-int nicht ueberlaeuft. */
typedef struct { char *buf; long len, cap; int fail; } Buf;

static void buf_put(Buf *b, const char *s, long n)
{
    if (b->fail) return;
    if (b->len + n + 1 > b->cap) {
        long cap = b->cap ? b->cap : 1024;
        char *nb;
        while (cap < b->len + n + 1) cap *= 2;
        nb = (char *)izl_alloc((unsigned)cap);
        if (!nb) { b->fail = 1; return; }
        if (b->buf) { memcpy(nb, b->buf, (unsigned)b->len); izl_mfree(b->buf); }
        b->buf = nb; b->cap = cap;
    }
    memcpy(b->buf + b->len, s, (unsigned)n);
    b->len += n;
    b->buf[b->len] = 0;
}
static void buf_str(Buf *b, const char *s) { buf_put(b, s, (long)strlen(s)); }
static void buf_ch(Buf *b, int c) { char t = (char)c; buf_put(b, &t, 1); }
static void buf_num(Buf *b, double v)
{
    char t[64];
    izl_num_to_str(v, t, -1, 0);   /* sprachneutral mit Punkt */
    buf_str(b, t);
}
/* Zeichenkette als IZL-Literal "..." mit Escapes ausgeben */
static void buf_quoted(Buf *b, const char *s)
{
    buf_ch(b, '"');
    for (; *s; s++) {
        unsigned c = (unsigned char)*s;
        if (c == '"' || c == '\\') { buf_ch(b, '\\'); buf_ch(b, (int)c); }
        else if (c == '\r' || c == '\n') buf_str(b, "\\n");
        else if (c == '\t') buf_str(b, "\\t");
        else buf_ch(b, (int)c);
    }
    buf_ch(b, '"');
}

/* ===================================================================== */
/*  Gelesene .IZT: Tabellen                                             */
/* ===================================================================== */

/* Buf waechst durch Verdoppeln; fail merkt sich einen
 * Speicherfehler, danach tun alle buf_*-Aufrufe nichts mehr und
 * der Aufrufer prueft einmal am Ende statt nach jedem Zeichen.
 * buf_num schreibt sprachneutral mit Punkt, weil der erzeugte
 * Quelltext vom Kern gelesen wird, nicht vom Benutzer. */
#define IZT_MAX_FUNCS 256
#define IZT_MAX_SYMS  512
#define IZT_MAX_OBJS  512

typedef struct { char name[44]; unsigned first, last; } IztFunc;
typedef struct { char name[44]; int type; double num; unsigned chunk; } IztSym;
typedef struct {
    char name[44]; int count; int type; int parent; int invokes; int hidden;
} IztObj;

typedef struct {
    const unsigned char *d;
    long len;
    long heap;          /* Heapgroesse aus dem Kopf */
    int nhandles;
    long tail;          /* Anfang der Listen hinter dem Heap */
    int nfuncs, nsyms, nobjs;
    IztFunc *funcs;
    IztSym *syms;
    IztObj *objs;
    long mods;          /* Anfang der Modifikationsliste */
    int german;
    char *err; int errmax;
} Izt;

/* Obergrenzen fuer die Listen: Sie fangen eine falsche
 * Startposition oder eine kaputte Datei ab, bevor Speicher
 * angefordert wird. 256 Funktionen, 512 Symbole und Objekte
 * liegen weit ueber den Vorlagen; woher die Zahlen stammen,
 * ist nicht vermerkt, sie sind Schutz, keine Formatgrenze. */
static int izt_fail(Izt *z, const char *de, const char *en)
{
    if (z->err && z->errmax > 0)
        izl_strlcpy(z->err, z->german ? de : en, z->errmax);
    return 0;
}

/* Fehler mit dem konkreten Verursacher (Name oder Typnummer), damit
 * Bernd bei einer abbrechenden Datei sieht, WAS nicht geht, statt
 * einer pauschalen Meldung. */
static int izt_fail_what(Izt *z, const char *de, const char *en,
                         const char *what, int num)
{
    if (z->err && z->errmax > 0) {
        char buf[200];
        const char *fmt = z->german ? de : en;
        int i = 0;
        /* kleines %s/%d-Format ohne printf (GEOS-Watcom) */
        while (*fmt && i < (int)sizeof buf - 1) {
            if (fmt[0] == '%' && fmt[1] == 's' && what) {
                const char *w = what;
                while (*w && i < (int)sizeof buf - 1) buf[i++] = *w++;
                fmt += 2;
            } else if (fmt[0] == '%' && fmt[1] == 'd') {
                char nb[16];
                izl_num_to_str((double)num, nb, 0, 0);
                {
                    const char *w = nb;
                    while (*w && i < (int)sizeof buf - 1) buf[i++] = *w++;
                }
                fmt += 2;
            } else buf[i++] = *fmt++;
        }
        buf[i] = 0;
        izl_strlcpy(z->err, buf, z->errmax);
    }
    return 0;
}

/* Chunk zu einem Handle-Wert: Datenzeiger und Datengroesse.
 * Handle 0 = kein Chunk. Geprueft wird, dass Tabelle, Chunk und
 * Groesse innerhalb des Heaps liegen - eine kaputte oder
 * abgeschnittene Datei gibt eine Meldung statt eines Absturzes. */
static const unsigned char *izt_chunk(Izt *z, unsigned handle, long *size)
{
    int idx;
    long off, sz;
    if (size) *size = 0;
    if (!handle) return 0;
    if (handle & 1) return 0;
    idx = (int)(handle / 2) - 6;
    if (idx < 0 || idx >= z->nhandles) return 0;
    off = (long)rd16(z->d, 16 + 2L * idx);
    if (off < 16 || off + 4 > z->heap + 4) return 0;
    sz = (long)rd16(z->d, off + 2);
    if (sz < 2 || off + 2 + sz > z->heap + 4) return 0;
    if (size) *size = sz - 2;
    return z->d + off + 4;
}

/* Name aus dem festen 11-Byte-Feld lesen. Das Original erlaubte
 * nur 10 Zeichen; steht trotzdem ein Umlaut oder ein anderes
 * Zeichen darin, das der Kern als Name nicht kennt, wird es
 * eindeutig umgeschrieben (_xNN), statt die ganze Datei
 * abzulehnen - alle Verweise benutzen denselben umgeschriebenen
 * Namen und bleiben so gueltig. */
static void read_name(const unsigned char *d, long o, char *out)
{
    static const char hexd[] = "0123456789abcdef";
    int i, w = 0;
    for (i = 0; i < 11 && d[o + i]; i++) {
        unsigned c = d[o + i];
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || c == '_' || c == '$') {
            if (w < 40) out[w++] = (char)c;
        } else if (w < 37) {
            out[w++] = '_'; out[w++] = 'x';
            out[w++] = hexd[(c >> 4) & 15]; out[w++] = hexd[c & 15];
        }
    }
    out[w] = 0;
}

/* Listen ab Position p einlesen und pruefen. 1 = plausibel.
 * Geprueft wird streng genug, dass eine falsche Startposition
 * auffliegt: Zaehler muessen in die Datei passen, Namen duerfen
 * nicht leer sein, und die ersten fuenf Symbole sind im Original
 * immer die internen Variablen. Einzelne ungewoehnliche Werte
 * (Objektanzahl 0, leerer Objektname) sind dagegen kein Abbruch
 * mehr, sondern werden sinnvoll ersetzt - Bernd hat eine ganze
 * Anzahl alter .IZT, die in 3.5 nicht starteten. */
static int izt_parse_lists(Izt *z, long p)
{
    static const char *builtins[] = {
        "invoker", "invokersub", "bytesread", "error_code", "curdir"
    };
    int i;
    if (p < 16 || p + 2 > z->len) return 0;
    z->nfuncs = (int)rd16(z->d, p); p += 2;
    if (z->nfuncs > IZT_MAX_FUNCS || p + 15L * z->nfuncs + 2 > z->len) return 0;
    z->funcs = (IztFunc *)izl_alloc(sizeof(IztFunc) * (unsigned)(z->nfuncs ? z->nfuncs : 1));
    if (!z->funcs) return 0;
    for (i = 0; i < z->nfuncs; i++, p += 15) {
        read_name(z->d, p, z->funcs[i].name);
        z->funcs[i].first = rd16(z->d, p + 11);
        z->funcs[i].last = rd16(z->d, p + 13);
        if (!z->funcs[i].name[0]) return 0;
    }
    z->nsyms = (int)rd16(z->d, p); p += 2;
    if (z->nsyms < 5 || z->nsyms > IZT_MAX_SYMS ||
        p + 25L * z->nsyms + 2 > z->len) return 0;
    z->syms = (IztSym *)izl_alloc(sizeof(IztSym) * (unsigned)z->nsyms);
    if (!z->syms) return 0;
    for (i = 0; i < z->nsyms; i++, p += 25) {
        read_name(z->d, p, z->syms[i].name);
        z->syms[i].type = (int)rd16(z->d, p + 11);
        z->syms[i].num = geos_float(z->d + p + 13);
        z->syms[i].chunk = rd16(z->d, p + 23);
        if (!z->syms[i].name[0]) return 0;
        if (i < 5 && izl_stricmp(z->syms[i].name, builtins[i])) return 0;
    }
    z->nobjs = (int)rd16(z->d, p); p += 2;
    if (z->nobjs > IZT_MAX_OBJS || p + 40L * z->nobjs > z->len) return 0;
    z->objs = (IztObj *)izl_alloc(sizeof(IztObj) * (unsigned)(z->nobjs ? z->nobjs : 1));
    if (!z->objs) return 0;
    for (i = 0; i < z->nobjs; i++, p += 40) {
        read_name(z->d, p + 10, z->objs[i].name);
        z->objs[i].count = (int)rd16(z->d, p + 2);
        z->objs[i].type = (int)rd16(z->d, p + 4);
        z->objs[i].parent = rd16s(z->d, p + 6);
        z->objs[i].invokes = rd16s(z->d, p + 32);
        z->objs[i].hidden = rd16s(z->d, p + 34) != 0;
        if (z->objs[i].count < 1) z->objs[i].count = 1;
        if (z->objs[i].count > 1000) return 0;
        if (!z->objs[i].name[0]) {
            /* namenloses Objekt: Platzhalternamen erfinden, alle
               Verweise laufen ueber die Nummer und bleiben gueltig */
            char nb[16];
            izl_strlcpy(z->objs[i].name, "objekt", sizeof z->objs[i].name);
            izl_num_to_str((double)i, nb, 0, 0);
            izl_strlcpy(z->objs[i].name + 6, nb, 8);
        }
    }
    z->mods = p;
    z->tail = p;
    return 1;
}

/* Kopf und Listen pruefen und einlesen. 1 = in Ordnung. */
static int izt_parse(Izt *z)
{
    /* Die Listen stehen direkt hinter dem Heap, in beiden Vorlagen
       mit 4 Byte Rest des letzten Blocks dazwischen. Falls das
       Original bei anderen Programmen anders fuellt, werden die
       Nachbarpositionen ebenfalls geprueft (izt_parse_lists
       entscheidet an den internen Variablen, ob es passt). */
    static const int deltas[] = { 4, 0, 2, 6, 8, -2, -4 };
    int i;
    if (z->len < 64) return izt_fail(z, "Diese .IZT-Datei ist zu kurz oder besch\212digt.",
                                        "This .IZT file is too short or damaged.");
    if (rd16(z->d, 0) != 0x12 || rd16(z->d, 6) != 0x10)
        return izt_fail(z, "Das ist keine g\237ltige .IZT-Token-Datei.",
                           "This is not a valid .IZT token file.");
    z->heap = (long)rd16(z->d, 2);
    z->nhandles = (int)rd16(z->d, 14);
    if (z->heap < 64 || z->heap > z->len || z->nhandles < 8 ||
        z->nhandles > 4000 || 16 + 2L * z->nhandles > z->heap)
        return izt_fail(z, "Diese .IZT-Datei ist besch\212digt (Heap-Angaben passen nicht).",
                           "This .IZT file is damaged (bad heap header).");
    for (i = 0; i < 7; i++) {
        izl_mfree(z->funcs); izl_mfree(z->syms); izl_mfree(z->objs);
        z->funcs = 0; z->syms = 0; z->objs = 0;
        if (izt_parse_lists(z, z->heap + deltas[i])) return 1;
    }
    izl_mfree(z->funcs); izl_mfree(z->syms); izl_mfree(z->objs);
    z->funcs = 0; z->syms = 0; z->objs = 0;
    return izt_fail(z, "Diese .IZT-Datei ist abgeschnitten oder besch\212digt (Listen hinter dem Heap passen nicht).",
                       "This .IZT file is truncated or damaged (bad lists after the heap).");
}

static void izt_free_tables(Izt *z)
{
    izl_mfree(z->funcs); izl_mfree(z->syms); izl_mfree(z->objs);
    z->funcs = 0; z->syms = 0; z->objs = 0;
}

/* Schnelle Erkennung am Inhalt: Kopfform plus Listen, die in die
 * Datei passen. Kein blosses Nullbyte-Raten wie in 3.4. */
int izl_izt_is(const unsigned char *d, long len)
{
    Izt z;
    int ok;
    memset(&z, 0, sizeof z);
    z.d = d; z.len = len;
    ok = izt_parse(&z);
    izt_free_tables(&z);
    return ok;
}

/* ===================================================================== */
/*  Zurueckuebersetzen in Quelltext                                     */
/* ===================================================================== */

/* Ausdruck aus einem Chunk: Text, in dem Variablennamen als Byte
 * 0x80+Symbolnummer stehen (ausserhalb von Zeichenketten). Das
 * Anfuehrungszeichen in einer Zeichenkette steht als 0xFD darin
 * (in POKRSLOT bewiesen). Alles andere ist schon Quelltext. */
/* Die Tabellen der gelesenen Datei: Funktionen mit erstem und
 * letztem Satz, Symbole mit Typ, Zahlenwert und Chunk, Objekte
 * mit Anzahl, Typ, Eltern, invokes und hidden. Namen stehen
 * schon umgeschrieben darin (read_name), damit der erzeugte
 * Quelltext gueltige Namen hat. Izt buendelt Datei, Tabellen
 * und Fehlerziel; german waehlt die Meldungssprache. */
static int izt_expr(Izt *z, Buf *b, unsigned handle)
{
    long size, i;
    const unsigned char *c = izt_chunk(z, handle, &size);
    int instring = 0;
    if (!c) return izt_fail(z, "Besch\212digte .IZT-Datei: Ausdruck fehlt.",
                               "Damaged .IZT file: missing expression.");
    for (i = 0; i < size && c[i]; i++) {
        unsigned ch = c[i];
        if (instring) {
            if (ch == '"') { instring = 0; buf_ch(b, '"'); }
            else if (ch == 0xFD) buf_str(b, "\\\"");
            else if (ch == '\\') buf_str(b, "\\\\");
            else if (ch == '\r' || ch == '\n') buf_str(b, "\\n");
            else buf_ch(b, (int)ch);
        } else if (ch == '"') {
            instring = 1; buf_ch(b, '"');
        } else if (ch >= 0x80) {
            int s = (int)ch - 0x80;
            if (s >= z->nsyms)
                return izt_fail_what(z,
                    "Besch\212digte .IZT-Datei: Variable Nummer %d im Ausdruck gibt es nicht.",
                    "Damaged .IZT file: variable number %d in expression does not exist.",
                    0, s);
            buf_str(b, z->syms[s].name);
        } else buf_ch(b, (int)ch);
    }
    if (instring)
        return izt_fail(z, "Besch\212digte .IZT-Datei: Zeichenkette nicht geschlossen.",
                           "Damaged .IZT file: unterminated string.");
    return 1;
}

/* Objektverweis "name" oder "name[indexausdruck]" */
/* izt_expr uebersetzt einen Ausdrucks-Chunk Zeichen fuer
 * Zeichen zurueck: Namensbytes werden wieder Namen, in
 * Zeichenketten werden Anfuehrungszeichen, Rueckstrich und
 * Umbruch zu Escapes. Ein Namensbyte ausserhalb der
 * Symbolliste ist ein Dateifehler mit Meldung. */
static int izt_objref(Izt *z, Buf *b, int obj, unsigned idxhandle)
{
    /* Negativ heisst im Original vermutlich "invoker" (das gerade
       ausloesende Objekt); an keiner Vorlage bewiesen, aber der
       Kern versteht den Verweis, und ein Abbruch hilft niemandem. */
    if (obj < 0) {
        buf_str(b, "invoker");
        if (idxhandle) {
            buf_ch(b, '[');
            if (!izt_expr(z, b, idxhandle)) return 0;
            buf_ch(b, ']');
        }
        return 1;
    }
    if (obj >= z->nobjs)
        return izt_fail_what(z,
            "Besch\212digte .IZT-Datei: Objekt Nummer %d gibt es nicht.",
            "Damaged .IZT file: object number %d does not exist.",
            0, obj);
    buf_str(b, z->objs[obj].name);
    if (idxhandle) {
        buf_ch(b, '[');
        if (!izt_expr(z, b, idxhandle)) return 0;
        buf_ch(b, ']');
    }
    return 1;
}

/* Anweisungstypen des Originals (aus dem Vergleich Quelle/Token
 * bewiesen, siehe docs/IZT-FORMAT.md). Die Reihenfolge ist die
 * Schluesselwortliste des Originals mit "if" an Stelle 1. */
enum {
    T_ASSIGN = 0, T_IF, T_WHILE, T_END, T_TEXT, T_VALUE, T_BUTTON,
    T_VARIABLES, T_FUNCTION, T_LABEL, T_DISPLAY, T_POSITION, T_ENDIF,
    T_ELSE, T_ENDWHILE, T_HIDDEN, T_SHOW, T_HIDE, T_GET, T_PUT,
    T_CALL, T_INVOKES, T_VARDEF, T_FILE, T_OPEN, T_CLOSE, T_SEEKSTART,
    T_SEEKEND, T_SEEKHERE, T_MENUITEM, T_FRAME, T_HORIZONTAL,
    T_VERTICAL, T_TOP, T_BOTTOM, T_HUGLEFT, T_HUGRIGHT, T_CENTERH,
    T_CENTERV, T_WRAP, T_BOX, T_CHARSIZE, T_PIXELSIZE, T_EVAL, T_COPY,
    T_RENAME, T_DELETE, T_SETDIR, T_APPEND, T_FILESEL, T_GRAPHIC,
    T_DRAW, T_FILL, T_SET, T_MOVE, T_PLAY, T_TIMER
};

static const char *obj_type_name(int t)
{
    switch (t) {
    case T_FRAME: return "frame";
    case T_BUTTON: return "button";
    case T_LABEL: return "label";
    case T_TEXT: return "text";
    case T_VALUE: return "value";
    case T_MENUITEM: return "menu_item";
    case T_GRAPHIC: return "graphic";
    case T_FILE: return "file";
    case T_FILESEL: return "filesel";
    }
    return 0;
}

/* Eine Anweisung (20-Byte-Satz) als Quelltextzeile.
 * Satzaufbau: Typ, A (Symbol/Attribut), B (Objekt/Funktion oder
 * -99), Ausdruck, Indexausdruck, Objektindexausdruck, naechster
 * Satz, Sprungziel, naechster Satz. */
/* izt_objref schreibt einen Objektverweis; der Indexausdruck
 * steht in einem eigenen Chunk und wird in eckige Klammern
 * gesetzt. Negative Objektnummer heisst vermutlich invoker
 * (siehe Kommentar dort) und wird so ausgegeben. */
static int izt_stmt(Izt *z, Buf *b, const unsigned char *s)
{
    int type = (int)rd16(s, 2);
    int a = rd16s(s, 4);
    int bb = rd16s(s, 6);
    unsigned e1 = rd16(s, 8), e2 = rd16(s, 10), e3 = rd16(s, 12);
    buf_str(b, "  ");
    switch (type) {
    case T_ASSIGN:
        if (a < 0 || a >= z->nsyms) goto badobj;
        buf_str(b, z->syms[a].name);
        if (e2) { buf_ch(b, '['); if (!izt_expr(z, b, e2)) return 0; buf_ch(b, ']'); }
        buf_str(b, " = ");
        if (!izt_expr(z, b, e1)) return 0;
        break;
    case T_IF:    buf_str(b, "if ");    if (!izt_expr(z, b, e1)) return 0; break;
    case T_WHILE: buf_str(b, "while "); if (!izt_expr(z, b, e1)) return 0; break;
    case T_ELSE: buf_str(b, "else"); break;
    case T_ENDIF: buf_str(b, "end_if"); break;
    case T_ENDWHILE: buf_str(b, "end_while"); break;
    case T_END: buf_str(b, "end"); break;
    case T_GET:
        buf_str(b, "get ");
        if (!izt_objref(z, b, bb, e3)) return 0;
        buf_str(b, ", ");
        if (a < 0 || a >= z->nsyms) goto badobj;
        buf_str(b, z->syms[a].name);
        if (e2) { buf_ch(b, '['); if (!izt_expr(z, b, e2)) return 0; buf_ch(b, ']'); }
        if (e1) { buf_str(b, ", "); if (!izt_expr(z, b, e1)) return 0; }
        break;
    case T_PUT: case T_APPEND:
        buf_str(b, type == T_PUT ? "put " : "append ");
        if (!izt_objref(z, b, bb, e3)) return 0;
        buf_str(b, ", ");
        if (!izt_expr(z, b, e1)) return 0;
        if (e2) { buf_str(b, ", "); if (!izt_expr(z, b, e2)) return 0; }
        break;
    case T_CALL:
        if (bb < 0 || bb >= z->nfuncs) goto badobj;
        buf_str(b, "call "); buf_str(b, z->funcs[bb].name);
        break;
    case T_TIMER:
        buf_str(b, "timer ");
        if (!izt_objref(z, b, bb, e3)) return 0;
        buf_str(b, ", ");
        if (!izt_expr(z, b, e1)) return 0;
        break;
    case T_PLAY:
        buf_str(b, "play ");
        if (!izt_expr(z, b, e1)) return 0;
        break;
    case T_SHOW: case T_HIDE: case T_CLOSE:
        buf_str(b, type == T_SHOW ? "show " : (type == T_HIDE ? "hide " : "close "));
        if (!izt_objref(z, b, bb, e3)) return 0;
        break;
    case T_OPEN: case T_SEEKSTART: case T_SEEKEND: case T_SEEKHERE:
        buf_str(b, type == T_OPEN ? "open " :
                   type == T_SEEKSTART ? "seek_start " :
                   type == T_SEEKEND ? "seek_end " : "seek_here ");
        if (!izt_objref(z, b, bb, e3)) return 0;
        buf_str(b, ", ");
        if (!izt_expr(z, b, e1)) return 0;
        break;
    case T_MOVE:
        buf_str(b, "move ");
        if (!izt_objref(z, b, bb, e3)) return 0;
        buf_str(b, ", ");
        if (!izt_expr(z, b, e1)) return 0;
        buf_str(b, ", ");
        if (!izt_expr(z, b, e2)) return 0;
        break;
    case T_SET: {
        /* Attributnummern sind nicht an einer Vorlage bewiesen;
           Reihenfolge der Namen im Original: pen, pen_width,
           pen_color, fill_color. */
        static const char *attrs[] = { "pen", "pen_width", "pen_color", "fill_color" };
        if (a < 0 || a > 3)
            return izt_fail_what(z,
                "Diese .IZT-Datei benutzt ein set-Attribut (Nummer %d), das IZL 3 noch nicht kennt.",
                "This .IZT file uses a set attribute (number %d) IZL 3 does not know yet.",
                0, a);
        buf_str(b, "set ");
        if (!izt_objref(z, b, bb, e3)) return 0;
        buf_str(b, ", "); buf_str(b, attrs[a]); buf_str(b, ", ");
        if (!izt_expr(z, b, e1)) return 0;
        if (e2) { buf_str(b, ", "); if (!izt_expr(z, b, e2)) return 0; }
        break;
    }
    case T_DRAW: case T_FILL: {
        /* Formnummern wie die Namen im Original: ellipse, line,
           rectangle - ebenfalls nicht an einer Vorlage bewiesen. */
        static const char *shapes[] = { "ellipse", "line", "rectangle" };
        if (a < 0 || a > 2)
            return izt_fail_what(z,
                "Diese .IZT-Datei benutzt eine Zeichenform (Nummer %d), die IZL 3 noch nicht kennt.",
                "This .IZT file uses a drawing shape (number %d) IZL 3 does not know yet.",
                0, a);
        buf_str(b, type == T_DRAW ? "draw " : "fill ");
        if (!izt_objref(z, b, bb, e3)) return 0;
        buf_str(b, ", "); buf_str(b, shapes[a]); buf_str(b, ", ");
        if (!izt_expr(z, b, e1)) return 0;
        buf_str(b, ", ");
        if (!izt_expr(z, b, e2)) return 0;
        break;
    }
    case T_COPY: case T_RENAME:
        buf_str(b, type == T_COPY ? "copy " : "rename ");
        if (!izt_expr(z, b, e1)) return 0;
        buf_str(b, ", ");
        if (!izt_expr(z, b, e2)) return 0;
        break;
    case T_DELETE: case T_SETDIR: case T_EVAL:
        buf_str(b, type == T_DELETE ? "delete " :
                   type == T_SETDIR ? "setdir " : "eval ");
        if (!izt_expr(z, b, e1)) return 0;
        break;
    default:
        goto badtype;
    }
    buf_str(b, ";\n");
    return 1;
badobj:
    return izt_fail(z, "Besch\212digte .IZT-Datei: Verweis ausserhalb der Tabellen.",
                       "Damaged .IZT file: reference outside the tables.");
badtype:
    return izt_fail_what(z,
        "Diese .IZT-Datei enth\212lt eine Anweisung (Typ %d), die IZL 3 noch nicht kennt.",
        "This .IZT file contains a statement (type %d) IZL 3 does not know yet.",
        0, type);
}

/* Variablenabschnitt aus der Symbolliste. Die ersten fuenf Symbole
 * sind die internen Variablen des Originals; sie werden nicht
 * definiert (der Kern kennt sie schon). Gespeichert ist der Wert
 * beim Erzeugen der Datei - der wird Anfangswert, wie im Original.
 * Typen: 1 Zahl, 2 Text, 3 Zahlenfeld, 4 Textfeld und - seit 3.6 -
 * 5 Bytefeld. Bytefelder sind in IZL-2-IZT erlaubt (Bernds Fund),
 * aber an keiner unserer beiden Vorlagen bewiesen: Typ 5 ist die
 * naechste freie Nummer nach den bewiesenen Typen 1-4 und wird
 * in docs/IZT-FORMAT.md als Annahme gekennzeichnet. Damit auch
 * eine andere Kodierung des Originals laeuft, erkennt der Lader
 * zusaetzlich ein Zahlenfeld (Typ 3), dessen Inhalt nur so viele
 * Byte hat wie Zellen (roh statt GEOS-Floats) als Bytefeld, und
 * ein Bytefeld (Typ 5), dessen Inhalt als GEOS-Floats vorliegt.
 * Fehlende Feldinhalte werden mit Nullen ersetzt statt abzubrechen. */
/* izt_stmt macht aus einem 20-Byte-Satz eine Quelltextzeile.
 * Jeder Anweisungstyp hat seine Feldbelegung (Ziel, Objekt,
 * Ausdrucks-Chunks); unbekannte Typen und Verweise ausserhalb
 * der Listen geben eine Meldung mit dem Verursacher statt
 * eines halben Programms. */
static int izt_variables(Izt *z, Buf *b)
{
    static const char *builtins[] = {
        "invoker", "invokersub", "bytesread", "error_code", "curdir"
    };
    int i, any = 0;
    for (i = 0; i < z->nsyms; i++) {
        IztSym *s = &z->syms[i];
        long size;
        const unsigned char *c;
        int k, cnt;
        if (i < 5 && !izl_stricmp(s->name, builtins[i])) continue;
        if (!any) { buf_str(b, "variables;\n"); any = 1; }
        buf_str(b, "  "); buf_str(b, s->name);
        switch (s->type) {
        case 1:
            buf_str(b, " = "); buf_num(b, s->num); buf_str(b, ";\n");
            break;
        case 2:
            c = izt_chunk(z, s->chunk, &size);
            buf_str(b, " = ");
            buf_quoted(b, c ? (const char *)c : "");
            buf_str(b, ";\n");
            break;
        case 3: case 4: case 5: {
            int isbyte = (s->type == 5);
            cnt = (int)(s->num + 0.5);
            if (cnt < 1 || cnt > 16000)
                return izt_fail_what(z,
                    "Besch\212digte .IZT-Datei: ung\237ltige Feldgr\232\247e bei %s.",
                    "Damaged .IZT file: invalid array size for %s.",
                    s->name, 0);
            c = izt_chunk(z, s->chunk, &size);
            /* Bytefeld in Zahlenfeld-Kodierung erkennen (siehe oben) */
            if (s->type == 3 && c && size >= cnt && size < cnt * 10L)
                isbyte = 1;
            buf_ch(b, '['); buf_num(b, cnt); buf_str(b, "] = ");
            if (isbyte) {
                buf_ch(b, '$');
                for (k = 0; k < cnt; k++) {
                    int byte = 0;
                    if (c && size >= cnt * 10L)
                        byte = (int)geos_float(c + k * 10) & 255;
                    else if (c && k < size)
                        byte = c[k];
                    if (k) buf_str(b, ",");
                    buf_num(b, byte);
                }
                buf_str(b, ";\n");
                break;
            }
            for (k = 0; k < cnt; k++) {
                if (k) buf_str(b, ", ");
                if (s->type == 3) {
                    buf_num(b, (c && (k + 1) * 10L <= size)
                               ? geos_float(c + k * 10) : 0);
                } else {
                    long cs;
                    const unsigned char *sc = 0;
                    if (c && (k + 1) * 2L <= size)
                        sc = izt_chunk(z, rd16(c, k * 2L), &cs);
                    buf_quoted(b, sc ? (const char *)sc : "");
                }
            }
            buf_str(b, ";\n");
            break;
        }
        default:
            return izt_fail_what(z,
                "Diese .IZT-Datei enth\212lt bei %s einen Variablentyp, den IZL 3 noch nicht kennt.",
                "This .IZT file contains a variable type IZL 3 does not know yet (%s).",
                s->name, 0);
        }
    }
    if (any) buf_str(b, "end;\n\n");
    return 1;
}

/* Objekte samt Modifikationen. Die Modliste steht am Dateiende in
 * Definitionsreihenfolge; jeder Eintrag nennt sein Objekt. display
 * mit Text traegt Laenge+Text, display auf einem value-Objekt mit
 * direkt einen GEOS-Float statt Laenge+Text. Geometrie mit Zahlen
 * (position, char_size, pixel_size) traegt zwei Floats, wrap einen.
 * Nullbytes am Ende sind Fuellbytes des Originals. */
/* izt_variables gibt den variables-Abschnitt aus: Skalare mit
 * Anfangswert, Felder mit allen Zellen aus ihrem Chunk.
 * Bytefelder werden an der Chunk-Groesse erkannt (ein Byte je
 * Zelle statt zehn), siehe Kommentar im Code. */
static int izt_objects(Izt *z, Buf *b)
{
    long p = z->mods;
    int i;
    /* Mods je Objekt sammeln: erst alle lesen und als Textzeilen
       merken, dann Objekte in Reihenfolge ausgeben. */
    int unknown_type = -1;
    const char *unknown_name = 0;
    Buf *mods = (Buf *)izl_alloc(sizeof(Buf) * (unsigned)(z->nobjs ? z->nobjs : 1));
    if (!mods) return izt_fail(z, "Nicht genug Speicher.", "Out of memory.");
    while (p + 4 <= z->len) {
        int type = (int)rd16(z->d, p);
        int obj = (int)rd16(z->d, p + 2);
        Buf *mb;
        p += 4;
        if (type == 0 && obj == 0) break;   /* Fuellbytes */
        if (obj < 0 || obj >= z->nobjs) goto bad;
        mb = &mods[obj];
        switch (type) {
        case T_DISPLAY: {
            long ln;
            buf_str(mb, "  display ");
            if (z->objs[obj].type == T_VALUE) {
                /* Zahlenanzeige: kein Laengenwort, direkt ein
                   GEOS-Float (an betval display 5 bewiesen). */
                if (p + 10 > z->len) goto bad;
                buf_num(mb, geos_float(z->d + p));
                p += 10;
            } else {
                char *tmp;
                if (p + 2 > z->len) goto bad;
                ln = (long)rd16(z->d, p); p += 2;
                if (p + ln > z->len) goto bad;
                tmp = (char *)izl_alloc((unsigned)ln + 1);
                if (!tmp) goto bad;
                memcpy(tmp, z->d + p, (unsigned)ln);
                tmp[ln] = 0;
                buf_quoted(mb, tmp);
                izl_mfree(tmp);
                p += ln;
            }
            buf_str(mb, ";\n");
            break;
        }
        case T_POSITION: case T_CHARSIZE: case T_PIXELSIZE:
            if (p + 20 > z->len) goto bad;
            buf_str(mb, type == T_POSITION ? "  position " :
                        type == T_CHARSIZE ? "  char_size " : "  pixel_size ");
            buf_num(mb, geos_float(z->d + p));
            buf_str(mb, ", ");
            buf_num(mb, geos_float(z->d + p + 10));
            buf_str(mb, ";\n");
            p += 20;
            break;
        case T_WRAP:
            if (p + 10 > z->len) goto bad;
            buf_str(mb, "  wrap ");
            buf_num(mb, geos_float(z->d + p));
            buf_str(mb, ";\n");
            p += 10;
            break;
        case T_HORIZONTAL: buf_str(mb, "  horizontal;\n"); break;
        case T_VERTICAL:   buf_str(mb, "  vertical;\n"); break;
        case T_TOP:        buf_str(mb, "  top;\n"); break;
        case T_BOTTOM:     buf_str(mb, "  bottom;\n"); break;
        case T_HUGLEFT:    buf_str(mb, "  hug_left;\n"); break;
        case T_HUGRIGHT:   buf_str(mb, "  hug_right;\n"); break;
        case T_CENTERH:    buf_str(mb, "  center_h;\n"); break;
        case T_CENTERV:    buf_str(mb, "  center_v;\n"); break;
        case T_BOX:        buf_str(mb, "  box;\n"); break;
        case T_HIDDEN:     buf_str(mb, "  hidden;\n"); break;
        case T_INVOKES: {
            /* invokes als Mod-Eintrag ist an keiner Vorlage bewiesen;
               angenommen wird ein Wort mit der Funktionsnummer wie
               im Objektensatz. Steht dort eine gueltige Funktion,
               wird sie benutzt, sonst bleibt der Eintrag folgenlos
               statt die Datei abzulehnen. */
            int fn;
            if (p + 2 > z->len) goto bad;
            fn = rd16s(z->d, p); p += 2;
            if (fn >= 0 && fn < z->nfuncs &&
                izl_stricmp(z->funcs[fn].name, z->objs[obj].name)) {
                buf_str(mb, "  invokes ");
                buf_str(mb, z->funcs[fn].name);
                buf_str(mb, ";\n");
            }
            break;
        }
        default:
            unknown_type = type;
            unknown_name = z->objs[obj].name;
            goto unknown;
        }
        if (mb->fail) goto bad;
    }
    for (i = 0; i < z->nobjs; i++) {
        IztObj *o = &z->objs[i];
        const char *tn = obj_type_name(o->type);
        if (!tn) {
            unknown_type = o->type;
            unknown_name = o->name;
            goto unknown;
        }
        buf_str(b, tn); buf_ch(b, ' '); buf_str(b, o->name);
        if (o->count > 1) { buf_ch(b, '['); buf_num(b, o->count); buf_ch(b, ']'); }
        if (o->parent >= 0 && o->parent < z->nobjs) {
            buf_str(b, ", "); buf_str(b, z->objs[o->parent].name);
        } /* ungueltiges Elternobjekt: ohne Eltern weiter statt Abbruch */
        buf_str(b, ";\n");
        if (mods[i].buf) buf_put(b, mods[i].buf, mods[i].len);
        if (o->hidden) buf_str(b, "  hidden;\n");
        if (o->invokes >= 0 && o->invokes < z->nfuncs) {
            /* Nur ausgeben, wenn die Funktion anders heisst als das
               Objekt - sonst verbindet der Kern sie von selbst. */
            if (izl_stricmp(z->funcs[o->invokes].name, o->name)) {
                buf_str(b, "  invokes ");
                buf_str(b, z->funcs[o->invokes].name);
                buf_str(b, ";\n");
            }
        }
        buf_str(b, "end;\n\n");
    }
    for (i = 0; i < z->nobjs; i++) izl_mfree(mods[i].buf);
    izl_mfree(mods);
    return 1;
unknown:
    for (i = 0; i < z->nobjs; i++) izl_mfree(mods[i].buf);
    izl_mfree(mods);
    if (unknown_name)
        return izt_fail_what(z,
            "Diese .IZT-Datei enth\212lt bei Objekt %s eine Angabe, die IZL 3 noch nicht kennt.",
            "This .IZT file contains a setting for object %s that IZL 3 does not know yet.",
            unknown_name, 0);
    return izt_fail_what(z,
        "Diese .IZT-Datei enth\212lt eine Objektangabe (Typ %d), die IZL 3 noch nicht kennt.",
        "This .IZT file contains an object setting (type %d) IZL 3 does not know yet.",
        0, unknown_type);
bad:
    for (i = 0; i < z->nobjs; i++) izl_mfree(mods[i].buf);
    izl_mfree(mods);
    return izt_fail(z, "Besch\212digte .IZT-Datei: Objektangaben passen nicht.",
                       "Damaged .IZT file: bad object settings.");
}

/* Funktionen: Die Saetze stehen in Quelltextreihenfolge im Heap,
 * Ausdrucks-Chunks dazwischen. Erster und letzter Satz stehen in
 * der Funktionsliste. */
/* izt_objects gibt die Objektdefinitionen aus. Die
 * Modifikationen (display, Geometrie, Ausrichtung) stehen als
 * eigene Liste am Dateiende und werden erst je Objekt
 * gesammelt, dann unter die passende Definition geschrieben. */
static int izt_functions(Izt *z, Buf *b)
{
    int i;
    for (i = 0; i < z->nfuncs; i++) {
        unsigned h;
        int guard = 0, any = 0, lasttype = -1;
        buf_str(b, "function "); buf_str(b, z->funcs[i].name); buf_str(b, ";\n");
        /* Der Satzkette folgen (Feld "naechster Satz" bei Offset 18
           im Satz): Ausdrucks-Chunks k\232nnen zufaellig dieselbe
           Groesse haben wie ein Satz, darum nicht einfach alle
           Handles zwischen erstem und letztem Satz lesen. */
        for (h = z->funcs[i].first; h; ) {
            long size;
            const unsigned char *c = izt_chunk(z, h, &size);
            if (!c || size < 18)
                return izt_fail_what(z,
                    "Besch\212digte .IZT-Datei: Anweisung in Funktion %s fehlt.",
                    "Damaged .IZT file: missing statement in function %s.",
                    z->funcs[i].name, 0);
            lasttype = (int)rd16(c, 0);
            any = 1;
            if (!izt_stmt(z, b, c - 2)) return 0;
            if (h == z->funcs[i].last) break;
            h = rd16(c, 16);   /* naechster Satz (Satz-Offset 18) */
            if (++guard > 20000)
                return izt_fail_what(z,
                    "Besch\212digte .IZT-Datei: Funktionsende von %s fehlt.",
                    "Damaged .IZT file: missing end of function %s.",
                    z->funcs[i].name, 0);
        }
        /* Leere Funktion oder fehlendes end: ergaenzen, der Kern
           braucht den Abschluss; das Original liess ihn offenbar
           manchmal weg. */
        if (!any || lasttype != T_END) buf_str(b, "  end;\n");
        buf_ch(b, '\n');
    }
    return 1;
}

/* .IZT in Quelltext zurueckuebersetzen. Ergebnis mit izl_izt_free
 * freigeben; bei Fehler 0 und Meldung in err. */
/* izt_functions folgt der Satzkette jeder Funktion und gibt
 * die Saetze in Quelltextreihenfolge aus; ein fehlendes end
 * wird ergaenzt, damit der Kern die Funktion annimmt. Die
 * Schutzzaehlung gegen Endlos-Ketten steht im Code. */
char *izl_izt_decompile(const unsigned char *d, long len, int german,
                        char *err, int errmax)
{
    Izt z;
    Buf b;
    memset(&z, 0, sizeof z);
    memset(&b, 0, sizeof b);
    z.d = d; z.len = len; z.german = german; z.err = err; z.errmax = errmax;
    if (err && errmax > 0) err[0] = 0;
    if (!izt_parse(&z)) { izt_free_tables(&z); return 0; }
    buf_str(&b, "# Aus einer .IZT-Token-Datei zurueck\237bersetzt (IZL 3.6)\n\n");
    if (!izt_variables(&z, &b) || !izt_objects(&z, &b) ||
        !izt_functions(&z, &b) || b.fail) {
        if (b.fail && err && errmax > 0 && !err[0])
            izl_strlcpy(err, german ? "Nicht genug Speicher fuer diese .IZT-Datei."
                                    : "Out of memory for this .IZT file.", errmax);
        izl_mfree(b.buf);
        izt_free_tables(&z);
        return 0;
    }
    izt_free_tables(&z);
    return b.buf;
}

void izl_izt_free(void *p) { izl_mfree(p); }

/* ===================================================================== */
/*  Schreiben: aus den Kerntabellen eine .IZT erzeugen                  */
/* ===================================================================== */

/* Chunk-Sammler fuer den Heap der neuen Datei. Jeder Chunk bekommt
 * ein Handle (Index+6)*2 wie im Original; die ersten beiden Chunks
 * sind wie dort invoker-Text und curdir-Pfad, dann Objektzeiger,
 * Feldinhalte, Anweisungen und Ausdruecke. */
typedef struct {
    Buf heap;           /* Chunkdaten hinter der Tabelle */
    unsigned *offs;     /* Dateiposition je Chunk */
    int n, cap;
    int fail;
} Chunks;

/* izl_izt_decompile ist der Eingang des Lesens: pruefen, dann
 * Variablen, Objekte, Funktionen in dieser Reihenfolge in
 * einen Puffer schreiben. Bei Fehler wird der Puffer verworfen
 * und nur die Meldung zurueckgegeben. */
static unsigned chunk_add(Chunks *cs, const unsigned char *data, long size)
{
    long total = 2 + size;              /* Groessenwort + Daten */
    long padded = (total + 1) & ~1L;
    unsigned handle;
    if (cs->fail) return 0;
    if (cs->n + 2 >= cs->cap) {
        int cap = cs->cap ? cs->cap * 2 : 64;
        unsigned *no = (unsigned *)izl_alloc(sizeof(unsigned) * (unsigned)cap);
        if (!no) { cs->fail = 1; return 0; }
        if (cs->offs) { memcpy(no, cs->offs, sizeof(unsigned) * (unsigned)cs->n); izl_mfree(cs->offs); }
        cs->offs = no; cs->cap = cap;
    }
    /* Vorspann (2 Byte, im Original Rest des vorigen Chunks) und
       Groessenwort; die endg\237ltige Position steht erst fest, wenn
       die Tabellengroesse bekannt ist - darum hier relativ. */
    cs->offs[cs->n] = (unsigned)cs->heap.len;
    buf_put(&cs->heap, "\0\0", 2);
    {
        unsigned char sz[2];
        wr16(sz, 0, (unsigned)total);
        buf_put(&cs->heap, (const char *)sz, 2);
    }
    buf_put(&cs->heap, (const char *)data, size);
    while ((cs->heap.len & 1) || padded > total + 0) {
        if (cs->heap.len >= cs->offs[cs->n] + 2 + padded) break;
        buf_ch(&cs->heap, 0);
    }
    handle = (unsigned)(cs->n + 6) * 2;
    cs->n++;
    if (cs->heap.fail) cs->fail = 1;
    return handle;
}
/* chunk_add haengt einen Chunk an den Heap: zwei Byte Vorspann,
 * Groessenwort, Daten, auf gerade Laenge aufgefuellt. Die
 * Positionen in offs sind erst relativ zum Heap-Anfang, weil
 * die Tabellengroesse (und damit der Heap-Anfang in der Datei)
 * erst am Ende feststeht; das Handle folgt aus dem Index. */
static unsigned chunk_text(Chunks *cs, const char *s)
{
    return chunk_add(cs, (const unsigned char *)s, (long)strlen(s) + 1);
}

/* Ausdrucksknoten als Token-Text: wie im Original steht der
 * Variablenname als Byte 0x80+Symbolnummer darin. Klammern um
 * jeden Teilausdruck, damit die Reihenfolge sicher stimmt. */
typedef struct {
    IzlInterp *ip;
    int *symmap;        /* Kernsymbol -> IZT-Symbolnummer oder -1 */
    Buf out;
    int fail;
} ExprW;

/* chunk_text ist chunk_add fuer eine Zeichenkette samt
 * abschliessender Null. */
static void expr_write(ExprW *w, int node)
{
    Node *n;
    if (w->fail || node < 0) return;
    n = &w->ip->nodes[node];
    switch (n->kind) {
    case N_NUM: buf_num(&w->out, n->num); break;
    case N_STR: {
        /* Zeichenkette wie im Original: Anfuehrungszeichen darin
           als Byte 0xFD, Umbruch als CR, Rueckstrich roh. Der
           Lader macht daraus wieder die Escapes des Quelltexts;
           mit buf_quoted kaeme ein Umbruch als "\n"-Text zurueck
           statt als Umbruch (Rundlauf-Test bytefeld). */
        const char *t = n->str ? n->str : "";
        buf_ch(&w->out, '"');
        for (; *t; t++) {
            if (*t == '"') buf_ch(&w->out, 0xFD);
            else if (*t == '\n') buf_ch(&w->out, '\r');
            else buf_ch(&w->out, (unsigned char)*t);
        }
        buf_ch(&w->out, '"');
        break;
    }
    case N_VAR: {
        int s = (n->sym >= 0) ? w->symmap[n->sym] : -1;
        if (s < 0 || s > 127) { w->fail = 1; return; }
        buf_ch(&w->out, 0x80 + s);
        break;
    }
    case N_BVAR: {
        /* interne Variablen sind Symbole 0..4 der IZT-Liste */
        static const int bv[] = { 0, 0, 1, 2, 3, 4 };
        if (n->sym < 1 || n->sym > 5) { w->fail = 1; return; }
        buf_ch(&w->out, 0x80 + bv[n->sym]);
        break;
    }
    case N_IDX: {
        /* Knoten: sym = Feld, a = Indexausdruck */
        int s = (n->sym >= 0) ? w->symmap[n->sym] : -1;
        if (s < 0 || s > 127) { w->fail = 1; return; }
        buf_ch(&w->out, 0x80 + s);
        buf_ch(&w->out, '[');
        expr_write(w, n->a);
        buf_ch(&w->out, ']');
        break;
    }
    case N_CALL: {
        int arg;
        const char *fn = izl_func_name(n->sym);
        if (!fn) { w->fail = 1; return; }
        buf_str(&w->out, fn);
        buf_ch(&w->out, '(');
        for (arg = n->a; arg >= 0; arg = w->ip->nodes[arg].next) {
            if (arg != n->a) buf_str(&w->out, ", ");
            expr_write(w, arg);
        }
        buf_ch(&w->out, ')');
        break;
    }
    case N_NEG:
        buf_str(&w->out, "(-");
        expr_write(w, n->a);
        buf_ch(&w->out, ')');
        break;
    case N_PCT:
        buf_ch(&w->out, '(');
        expr_write(w, n->a);
        buf_str(&w->out, "%)");
        break;
    case N_BIN: {
        static const char *ops[] = { "", "+", "-", "*", "/", "%", "^", "&",
                                     "=", "<>", "<", ">", "<=", ">=" };
        buf_ch(&w->out, '(');
        expr_write(w, n->a);
        buf_ch(&w->out, ' ');
        buf_str(&w->out, (n->op >= 1 && n->op <= 13) ? ops[n->op] : "+");
        buf_ch(&w->out, ' ');
        expr_write(w, n->b);
        buf_ch(&w->out, ')');
        break;
    }
    default:
        w->fail = 1;
        break;
    }
    if (w->out.fail) w->fail = 1;
}

/* Geladenes Programm als .IZT schreiben. Ergebnis mit izl_izt_free
 * freigeben. Bytefelder werden seit 3.6 als Typ 5 mit rohem
 * Inhalt geschrieben (Bernds Fund: in IZL-2-IZT erlaubt; Typ 5
 * ist die naechste freie Nummer nach den bewiesenen Typen 1-4,
 * siehe docs/IZT-FORMAT.md). Grenzen ehrlich: Namen ueber 10
 * Zeichen und mehr als 122 Variablen (Namensbyte im Ausdruck)
 * kann das alte Format nicht; dann gibt es eine Meldung mit dem
 * konkreten Grund statt einer kaputten Datei. */
/* expr_write ist das Gegenstueck zu izt_expr: Aus dem
 * Ausdrucksbaum des Kerns wird Token-Text, Variablen als
 * Namensbyte, Teilausdruecke geklammert. fail meldet, was das
 * alte Format nicht kann (z. B. zu viele Variablen); der
 * Aufrufer macht daraus eine Meldung statt einer kaputten
 * Datei. symmap bildet Kernsymbole auf IZT-Nummern ab. */
int izl_izt_write(IzlInterp *ip, unsigned char **out, long *outlen,
                  char *err, int errmax)
{
    int german = ip->loc.german;
    int i, k;
    int *symmap = 0, *objdef = 0, *funcmap = 0;
    int nsyms = 5, nobjs = 0, nfuncs = 0;
    Chunks cs;
    Buf tail;
    unsigned *symchunk = 0, *funcfirst = 0, *funclast = 0, *stmth = 0;
    int fail = 0;
    const char *limit_de = 0, *limit_en = 0;

    memset(&cs, 0, sizeof cs);
    memset(&tail, 0, sizeof tail);
    *out = 0; *outlen = 0;
    if (err && errmax > 0) err[0] = 0;

    symmap = (int *)izl_alloc(sizeof(int) * (unsigned)(ip->nsyms ? ip->nsyms : 1));
    funcmap = (int *)izl_alloc(sizeof(int) * (unsigned)(ip->nsyms ? ip->nsyms : 1));
    objdef = (int *)izl_alloc(sizeof(int) * (unsigned)(ip->nobjs ? ip->nobjs : 1));
    if (!symmap || !funcmap || !objdef) goto mem;
    for (i = 0; i < ip->nsyms; i++) { symmap[i] = -1; funcmap[i] = -1; }
    for (i = 0; i < ip->nsyms; i++) {
        Sym *s = &ip->syms[i];
        if (strlen(s->name) > 10 &&
            (s->kind == S_VAR || s->kind == S_ARR ||
             (s->kind == S_FUNC && s->fstart >= 0) || s->kind == S_OBJ)) {
            limit_de = "Dieses Programm kann nicht als .IZT gespeichert werden: ein Name ist l\212nger als 10 Zeichen (Grenze des alten Formats).";
            limit_en = "This program cannot be saved as .IZT: a name is longer than 10 characters (limit of the old format).";
            goto limit;
        }
        if (s->kind == S_VAR || s->kind == S_ARR) {
            symmap[i] = nsyms++;
        } else if (s->kind == S_FUNC && s->fstart >= 0) {
            funcmap[i] = nfuncs++;
        } else if (s->kind == S_OBJ) {
            nobjs++;
        }
    }
    if (nsyms > 128) {
        limit_de = "Dieses Programm kann nicht als .IZT gespeichert werden: mehr als 122 Variablen (Grenze des alten Formats).";
        limit_en = "This program cannot be saved as .IZT: more than 122 variables (limit of the old format).";
        goto limit;
    }
    /* Objektinstanzen auf Definitionen abbilden (Reihenfolge des
       ersten Auftretens, wie in der Objektliste des Originals) */
    {
        int def = 0;
        for (i = 0; i < ip->nsyms; i++) {
            Sym *s = &ip->syms[i];
            int n;
            if (s->kind != S_OBJ) continue;
            n = s->count ? s->count : 1;
            for (k = 0; k < n; k++) objdef[s->first + k] = def;
            def++;
        }
    }

    /* Heap aufbauen: Chunk 0/1 sind im Original Freiblock und
       Handle-Tabelle; unsere Chunks beginnen bei Index 2. */
    cs.n = 2;
    chunk_text(&cs, "????");                    /* invoker-Anfangswert */
    {
        char path[260];
        izl_strlcpy(path, ip->curdir, sizeof path);
        for (i = 0; path[i]; i++) if (path[i] == '\\') path[i] = (char)0xFC;
        chunk_text(&cs, path[0] ? path : "C:");
    }
    /* Objektzeiger-Chunks (im Original Zeiger auf die UI-Objekte;
       Segment ist dort schon Restwert, hier 0) */
    for (i = 0; i < ip->nsyms; i++) {
        Sym *s = &ip->syms[i];
        int n;
        unsigned char *ptr;
        if (s->kind != S_OBJ) continue;
        n = s->count ? s->count : 1;
        ptr = (unsigned char *)izl_alloc((unsigned)(4 * n));
        if (!ptr) goto mem;
        chunk_add(&cs, ptr, 4L * n);
        izl_mfree(ptr);
    }
    /* Feldinhalte und Textwerte der Variablen */
    symchunk = (unsigned *)izl_alloc(sizeof(unsigned) * (unsigned)(ip->nsyms ? ip->nsyms : 1));
    if (!symchunk) goto mem;
    for (i = 0; i < ip->nsyms; i++) {
        Sym *s = &ip->syms[i];
        if (s->kind == S_VAR && s->vtype == IZL_T_STR)
            symchunk[i] = chunk_text(&cs, s->val.str ? s->val.str : "");
        else if (s->kind == S_ARR && s->vtype == IZL_T_STR) {
            unsigned *handles = (unsigned *)izl_alloc(sizeof(unsigned) * (unsigned)s->count);
            unsigned char *raw = (unsigned char *)izl_alloc((unsigned)(2 * s->count));
            if (!handles || !raw) { izl_mfree(handles); izl_mfree(raw); goto mem; }
            for (k = 0; k < s->count; k++)
                handles[k] = chunk_text(&cs, s->arr[k].str ? s->arr[k].str : "");
            for (k = 0; k < s->count; k++) wr16(raw, k * 2L, handles[k]);
            symchunk[i] = chunk_add(&cs, raw, 2L * s->count);
            izl_mfree(handles); izl_mfree(raw);
        } else if (s->kind == S_ARR && s->isbyte) {
            /* Bytefeld: Inhalt roh, ein Byte je Zelle (Typ 5) */
            symchunk[i] = chunk_add(&cs, s->bytes, s->count);
        } else if (s->kind == S_ARR) {
            unsigned char *raw = (unsigned char *)izl_alloc((unsigned)(10 * s->count));
            if (!raw) goto mem;
            for (k = 0; k < s->count; k++)
                geos_float_put(raw + k * 10, s->arr[k].num);
            symchunk[i] = chunk_add(&cs, raw, 10L * s->count);
            izl_mfree(raw);
        }
    }

    /* Funktionen: Anweisungs- und Ausdrucks-Chunks in Reihenfolge.
       Sprungziele des Kerns werden nicht gebraucht: Der Lader liest
       die Saetze in Reihenfolge, if/else/while stehen schon so im
       Satzstrom. Die Verweis-Felder werden wie im Original gefuellt,
       soweit sie aus dem Satzstrom folgen. */
    funcfirst = (unsigned *)izl_alloc(sizeof(unsigned) * (unsigned)(nfuncs ? nfuncs : 1));
    funclast = (unsigned *)izl_alloc(sizeof(unsigned) * (unsigned)(nfuncs ? nfuncs : 1));
    stmth = (unsigned *)izl_alloc(sizeof(unsigned) * (unsigned)(ip->nstmts ? ip->nstmts : 1));
    if (!funcfirst || !funclast || !stmth) goto mem;
    for (i = 0; i < ip->nsyms; i++) {
        Sym *s = &ip->syms[i];
        int si;
        if (s->kind != S_FUNC || s->fstart < 0) continue;
        for (si = s->fstart; si < ip->nstmts; si++) {
            Stmt *st = &ip->stmts[si];
            unsigned char rec[20];
            unsigned e1 = 0, e2 = 0, e3 = 0;
            int type = -1, a = 0, bb = -99;
            /* Ausdruecke zuerst als eigene Chunks? Im Original steht
               der Satz vor seinem Ausdruck; die Handles sind aber
               schon beim Satz bekannt, weil der Ausdruck gleich
               danach kommt. Darum: Satz-Platzhalter merken, dann
               Ausdruecke, dann Satz ausfuellen. Einfacher und fuer
               unseren Lader gleichwertig: Ausdruecke zuerst. */
            ExprW w;
            memset(&w, 0, sizeof w);
            w.ip = ip; w.symmap = symmap;
            /* Feldzuordnung Kern -> IZT-Satz (e1/e2/e3 im Satz):
               Zuweisung: Ausdruck e1, Zielindex e2.
               get: Anzahl e1, Zielindex e2, Objektindex e3 - im
               Kern steht die Anzahl in st->e2 und der Zielindex in
               st->idx, darum hier vertauscht; bis 3.5 landete die
               Anzahl im Indexfeld und "get f, rawbuf, 50" kam als
               "get f, rawbuf[50]" zurueck (Rundlauf-Test bytefeld).
               Sonst: Ausdruecke e1/e2, Objektindex e3. */
            if (st->kind == ST_GET) {
                if (st->e2 >= 0) { expr_write(&w, st->e2); if (!w.fail) e1 = chunk_text(&cs, w.out.buf ? w.out.buf : ""); izl_mfree(w.out.buf); memset(&w.out, 0, sizeof w.out); }
                if (st->idx >= 0) { expr_write(&w, st->idx); if (!w.fail) e2 = chunk_text(&cs, w.out.buf ? w.out.buf : ""); izl_mfree(w.out.buf); memset(&w.out, 0, sizeof w.out); }
                if (st->jump >= 0) { expr_write(&w, st->jump); if (!w.fail) e3 = chunk_text(&cs, w.out.buf ? w.out.buf : ""); izl_mfree(w.out.buf); memset(&w.out, 0, sizeof w.out); }
            } else {
                if (st->e1 >= 0) { expr_write(&w, st->e1); if (!w.fail) e1 = chunk_text(&cs, w.out.buf ? w.out.buf : ""); izl_mfree(w.out.buf); memset(&w.out, 0, sizeof w.out); }
                if (st->idx >= 0 && st->kind == ST_ASSIGN) { expr_write(&w, st->idx); if (!w.fail) e2 = chunk_text(&cs, w.out.buf ? w.out.buf : ""); izl_mfree(w.out.buf); memset(&w.out, 0, sizeof w.out); }
                if (st->idx >= 0 && st->kind != ST_ASSIGN) { expr_write(&w, st->idx); if (!w.fail) e3 = chunk_text(&cs, w.out.buf ? w.out.buf : ""); izl_mfree(w.out.buf); memset(&w.out, 0, sizeof w.out); }
                if (st->e2 >= 0) { expr_write(&w, st->e2); if (!w.fail) e2 = chunk_text(&cs, w.out.buf ? w.out.buf : ""); izl_mfree(w.out.buf); memset(&w.out, 0, sizeof w.out); }
            }
            if (w.fail) {
                limit_de = "Dieses Programm kann nicht als .IZT gespeichert werden: ein Ausdruck passt nicht ins alte Format.";
                limit_en = "This program cannot be saved as .IZT: an expression does not fit the old format.";
                goto limit;
            }

            switch (st->kind) {
            case ST_ASSIGN:
                if (st->sym < 0 && st->sub == 0) {
                    type = T_EVAL;   /* eval-Anweisung ohne Ziel */
                } else if (st->sym < 0) {
                    /* interne Variable als Ziel: als Zuweisung an ihr
                       Symbol schreiben (bytesread=2, error_code=3) */
                    type = T_ASSIGN;
                    a = (st->sub == BV_BYTESREAD) ? 2 : 3;
                } else { type = T_ASSIGN; a = symmap[st->sym]; }
                break;
            case ST_IF: type = T_IF; break;
            case ST_ELSE: type = T_ELSE; break;
            case ST_ENDIF: type = T_ENDIF; break;
            case ST_WHILE: type = T_WHILE; break;
            case ST_ENDWHILE: type = T_ENDWHILE; break;
            case ST_RETURN: type = T_END; break;
            case ST_CALL: type = T_CALL; bb = funcmap[st->sym]; break;
            case ST_GET:
                type = T_GET;
                a = (st->sym >= 0) ? symmap[st->sym] :
                    (st->sub == BV_BYTESREAD ? 2 : 3);
                bb = (st->e3 >= 0 && ip->syms[st->e3].kind == S_OBJ)
                     ? objdef[ip->syms[st->e3].first] : -1;
                if (st->e3 == REF_INVOKER) {
                    limit_de = "Dieses Programm kann nicht als .IZT gespeichert werden: get von invoker ist im alten Format nicht bewiesen.";
                    limit_en = "This program cannot be saved as .IZT: get from invoker is not proven in the old format.";
                    goto limit;
                }
                break;
            case ST_PUT: type = T_PUT; goto objstmt;
            case ST_APPEND: type = T_APPEND; goto objstmt;
            case ST_HIDE: type = T_HIDE; goto objstmt;
            case ST_SHOW: type = T_SHOW; goto objstmt;
            case ST_CLOSE: type = T_CLOSE; goto objstmt;
            case ST_TIMER: type = T_TIMER; goto objstmt;
            case ST_MOVE: type = T_MOVE; goto objstmt;
            case ST_OPEN: type = T_OPEN; goto objstmt;
            case ST_SEEK:
                type = st->sub == 0 ? T_SEEKSTART : (st->sub == 1 ? T_SEEKHERE : T_SEEKEND);
                goto objstmt;
            case ST_SET: {
                /* Kern: 0 pen, 1 pen_color, 2 fill_color, 3 pen_width;
                   IZT-Reihenfolge wie im Lader angenommen. */
                static const int map[] = { 0, 2, 3, 1 };
                type = T_SET; a = map[st->sub & 3];
                goto objstmt;
            }
            case ST_DRAW: case ST_FILL: {
                static const int map[] = { 1, 2, 0 }; /* line, rect, ellipse */
                type = (st->kind == ST_DRAW) ? T_DRAW : T_FILL;
                a = map[st->sub % 3];
                goto objstmt;
            }
            objstmt:
                if (st->sym == REF_INVOKER || st->sym < 0) {
                    limit_de = "Dieses Programm kann nicht als .IZT gespeichert werden: invoker als Objekt ist im alten Format nicht bewiesen.";
                    limit_en = "This program cannot be saved as .IZT: invoker as an object is not proven in the old format.";
                    goto limit;
                }
                bb = objdef[ip->syms[st->sym].first];
                break;
            case ST_PLAY:
                type = T_PLAY;
                if (st->sub) {
                    static const char *sounds[] = {
                        "error", "warning", "notify", "no_input", "key_click", "alarm"
                    };
                    char tmp[24];
                    tmp[0] = '"';
                    izl_strlcpy(tmp + 1, sounds[(st->sub - 1) % 6], 20);
                    strcat(tmp, "\"");
                    e1 = chunk_text(&cs, tmp);
                }
                break;
            case ST_COPY: type = T_COPY; break;
            case ST_RENAME: type = T_RENAME; break;
            case ST_DELETE: type = T_DELETE; break;
            case ST_SETDIR: type = T_SETDIR; break;
            default: goto limit;
            }
            if (type < 0 || bb < -99) goto limit;
            memset(rec, 0, sizeof rec);
            wr16(rec, 2, (unsigned)type);
            wr16(rec, 4, (unsigned)a);
            wr16(rec, 6, (unsigned)bb);
            wr16(rec, 8, e1);
            wr16(rec, 10, e2);
            wr16(rec, 12, e3);
            /* naechster Satz und Sprungziel werden unten gefuellt,
               wenn alle Satz-Handles bekannt sind. */
            {
                unsigned h = chunk_add(&cs, rec + 2, 18);
                stmth[si] = h;
                if (!funcfirst[funcmap[i]]) funcfirst[funcmap[i]] = h;
                funclast[funcmap[i]] = h;
            }
            if (st->kind == ST_RETURN) break;
        }
    }
    if (cs.fail) goto mem;
    /* Satzkette und Sprungziele nachtragen: Feld bei Satz-Offset
       14 ist der folgende Satz (bei else das Funktionsende hinter
       dem else-Zweig, bei end_while der while-Satz), Offset 16 das
       Sprungziel (else/end_if bzw. hinter end_while), Offset 18
       der naechste Satz in Quelltextreihenfolge. Die Ziele folgen
       aus den Sprungzielen des Kerns. */
    for (i = 0; i < ip->nsyms; i++) {
        int si;
        if (ip->syms[i].kind != S_FUNC || ip->syms[i].fstart < 0) continue;
        for (si = ip->syms[i].fstart; si < ip->nstmts; si++) {
            Stmt *st = &ip->stmts[si];
            long off = (long)cs.offs[stmth[si] / 2 - 6] + 4;
            unsigned next = (si + 1 < ip->nstmts) ? stmth[si + 1] : 0;
            unsigned jump = 0, follow = next;
            if ((st->kind == ST_IF || st->kind == ST_WHILE ||
                 st->kind == ST_ELSE) && st->jump >= 0 &&
                st->jump < ip->nstmts)
                jump = stmth[st->jump];
            if (st->kind == ST_ELSE) follow = jump;
            if (st->kind == ST_ENDWHILE && st->jump >= 0)
                follow = stmth[st->jump];
            wr16((unsigned char *)cs.heap.buf, off + 12, follow);
            wr16((unsigned char *)cs.heap.buf, off + 14, jump);
            wr16((unsigned char *)cs.heap.buf, off + 16, next);
            if (st->kind == ST_RETURN) break;
        }
    }

    /* Listen hinter dem Heap */
    {
        unsigned char w[2];
        static const char *builtins[] = {
            "invoker", "invokersub", "bytesread", "error_code", "curdir"
        };
        static const int btypes[] = { 2, 1, 1, 1, 2 };
        wr16(w, 0, (unsigned)nfuncs); buf_put(&tail, (const char *)w, 2);
        for (i = 0; i < ip->nsyms; i++) {
            unsigned char rec[15];
            if (ip->syms[i].kind != S_FUNC || ip->syms[i].fstart < 0) continue;
            memset(rec, 0, sizeof rec);
            memcpy(rec, ip->syms[i].name, strlen(ip->syms[i].name));
            wr16(rec, 11, funcfirst[funcmap[i]]);
            wr16(rec, 13, funclast[funcmap[i]]);
            buf_put(&tail, (const char *)rec, 15);
        }
        wr16(w, 0, (unsigned)nsyms); buf_put(&tail, (const char *)w, 2);
        for (i = 0; i < 5; i++) {
            unsigned char rec[25];
            memset(rec, 0, sizeof rec);
            memcpy(rec, builtins[i], strlen(builtins[i]));
            wr16(rec, 11, (unsigned)btypes[i]);
            wr16(rec, 23, i == 0 ? 0x10 : (i == 4 ? 0x12 : 0));
            buf_put(&tail, (const char *)rec, 25);
        }
        for (i = 0; i < ip->nsyms; i++) {
            Sym *s = &ip->syms[i];
            unsigned char rec[25];
            if (s->kind != S_VAR && s->kind != S_ARR) continue;
            memset(rec, 0, sizeof rec);
            memcpy(rec, s->name, strlen(s->name));
            wr16(rec, 11, (unsigned)(s->kind == S_ARR
                    ? (s->isbyte ? 5 : (s->vtype == IZL_T_STR ? 4 : 3))
                    : (s->vtype == IZL_T_STR ? 2 : 1)));
            geos_float_put(rec + 13, s->kind == S_ARR ? s->count : s->val.num);
            wr16(rec, 23, symchunk[i]);
            buf_put(&tail, (const char *)rec, 25);
        }
        wr16(w, 0, (unsigned)nobjs); buf_put(&tail, (const char *)w, 2);
        {
            int def = 0;
            for (i = 0; i < ip->nsyms; i++) {
                Sym *s = &ip->syms[i];
                IzlObject *o;
                unsigned char rec[40];
                int type;
                if (s->kind != S_OBJ) continue;
                o = &ip->objs[s->first];
                memset(rec, 0, sizeof rec);
                wr16(rec, 0, (unsigned)(0x14 + 2 * def));
                wr16(rec, 2, (unsigned)(s->count ? s->count : 1));
                type = o->type == IZL_O_FRAME ? T_FRAME :
                       o->type == IZL_O_BUTTON ? T_BUTTON :
                       o->type == IZL_O_LABEL ? T_LABEL :
                       o->type == IZL_O_TEXT ? T_TEXT :
                       o->type == IZL_O_VALUE ? T_VALUE :
                       o->type == IZL_O_MENUITEM ? T_MENUITEM :
                       o->type == IZL_O_GRAPHIC ? T_GRAPHIC :
                       o->type == IZL_O_FILE ? T_FILE : T_FILESEL;
                wr16(rec, 4, (unsigned)type);
                wr16(rec, 6, (unsigned)(o->parent >= 0 ? objdef[o->parent] :
                                        (o->type == IZL_O_MENUITEM ? -2 : -1)));
                memcpy(rec + 10, s->name, strlen(s->name));
                wr16(rec, 32, (unsigned)(o->invokes >= 0 ? funcmap[o->invokes] : -1));
                wr16(rec, 34, (unsigned)((o->flags & IZL_F_HIDDEN) ? -1 : 0));
                buf_put(&tail, (const char *)rec, 40);
                def++;
            }
        }
        /* Modifikationen je Objekt aus dem aktuellen Zustand */
        {
            int def = 0;
            for (i = 0; i < ip->nsyms; i++) {
                Sym *s = &ip->syms[i];
                IzlObject *o;
                unsigned char rec[24];
                if (s->kind != S_OBJ) continue;
                o = &ip->objs[s->first];
                if (o->flags & IZL_F_HORIZ) { wr16(rec,0,T_HORIZONTAL); wr16(rec,2,(unsigned)def); buf_put(&tail,(const char*)rec,4); }
                if (o->flags & IZL_F_VERT) { wr16(rec,0,T_VERTICAL); wr16(rec,2,(unsigned)def); buf_put(&tail,(const char*)rec,4); }
                if (o->flags & IZL_F_BOX) { wr16(rec,0,T_BOX); wr16(rec,2,(unsigned)def); buf_put(&tail,(const char*)rec,4); }
                if (o->flags & IZL_F_CENTER_H) { wr16(rec,0,T_CENTERH); wr16(rec,2,(unsigned)def); buf_put(&tail,(const char*)rec,4); }
                if (o->flags & IZL_F_CENTER_V) { wr16(rec,0,T_CENTERV); wr16(rec,2,(unsigned)def); buf_put(&tail,(const char*)rec,4); }
                if (o->flags & IZL_F_TOP) { wr16(rec,0,T_TOP); wr16(rec,2,(unsigned)def); buf_put(&tail,(const char*)rec,4); }
                if (o->flags & IZL_F_BOTTOM) { wr16(rec,0,T_BOTTOM); wr16(rec,2,(unsigned)def); buf_put(&tail,(const char*)rec,4); }
                if (o->flags & IZL_F_LEFT) { wr16(rec,0,T_HUGLEFT); wr16(rec,2,(unsigned)def); buf_put(&tail,(const char*)rec,4); }
                if (o->flags & IZL_F_RIGHT) { wr16(rec,0,T_HUGRIGHT); wr16(rec,2,(unsigned)def); buf_put(&tail,(const char*)rec,4); }
                if (o->wrap) {
                    wr16(rec,0,T_WRAP); wr16(rec,2,(unsigned)def);
                    geos_float_put(rec + 4, o->wrap);
                    buf_put(&tail,(const char*)rec,14);
                }
                if (o->cw || o->ch) {
                    wr16(rec,0,T_CHARSIZE); wr16(rec,2,(unsigned)def);
                    geos_float_put(rec + 4, o->cw);
                    geos_float_put(rec + 14, o->ch);
                    buf_put(&tail,(const char*)rec,24);
                }
                if (o->pw || o->ph) {
                    wr16(rec,0,T_PIXELSIZE); wr16(rec,2,(unsigned)def);
                    geos_float_put(rec + 4, o->pw);
                    geos_float_put(rec + 14, o->ph);
                    buf_put(&tail,(const char*)rec,24);
                }
                if (o->flags & IZL_F_POS) {
                    wr16(rec,0,T_POSITION); wr16(rec,2,(unsigned)def);
                    geos_float_put(rec + 4, o->x);
                    geos_float_put(rec + 14, o->y);
                    buf_put(&tail,(const char*)rec,24);
                }
                if (o->type != IZL_O_FILE && o->type != IZL_O_GRAPHIC) {
                    wr16(rec,0,T_DISPLAY); wr16(rec,2,(unsigned)def);
                    if (o->type == IZL_O_VALUE) {
                        geos_float_put(rec + 4, o->content.num);
                        buf_put(&tail,(const char*)rec,14);
                    } else {
                        const char *t = o->content.str ? o->content.str : "";
                        wr16(rec,4,(unsigned)strlen(t));
                        buf_put(&tail,(const char*)rec,6);
                        buf_put(&tail,t,(long)strlen(t));
                    }
                }
                def++;
            }
        }
    }
    if (tail.fail) goto mem;

    /* Datei zusammensetzen: Kopf, Chunk-Tabelle, Heap, Listen.
       Die Tabelle steht bei 16, die Chunks dahinter; ihre
       Dateipositionen werden jetzt festgeschrieben. */
    {
        int nhandles = cs.n + 8;
        long heappos = 16 + 2L * nhandles;
        long heapsize = heappos + cs.heap.len;
        Buf file;
        unsigned char hdr[16];
        memset(&file, 0, sizeof file);
        memset(hdr, 0, sizeof hdr);
        wr16(hdr, 0, 0x12);
        wr16(hdr, 2, (unsigned)heapsize);
        wr16(hdr, 6, 0x10);
        wr16(hdr, 14, (unsigned)nhandles);
        buf_put(&file, (const char *)hdr, 16);
        for (i = 0; i < nhandles; i++) {
            unsigned char w[2];
            unsigned off = 0;
            if (i >= 2 && i < cs.n) off = (unsigned)(heappos + cs.offs[i]);
            wr16(w, 0, off);
            buf_put(&file, (const char *)w, 2);
        }
        buf_put(&file, cs.heap.buf, cs.heap.len);
        buf_put(&file, "\0\0\0\0", 4);
        buf_put(&file, tail.buf, tail.len);
        if (file.fail) { izl_mfree(file.buf); goto mem; }
        *out = (unsigned char *)file.buf;
        *outlen = file.len;
    }
    goto done;
limit:
    fail = 1;
    if (err && errmax > 0)
        izl_strlcpy(err, german
            ? (limit_de ? limit_de
               : "Dieses Programm kann nicht als .IZT gespeichert werden (das alte Format kann das nicht).")
            : (limit_en ? limit_en
               : "This program cannot be saved as .IZT (the old format cannot hold that)."),
            errmax);
    goto done;
mem:
    fail = 1;
    if (err && errmax > 0)
        izl_strlcpy(err, german ? "Nicht genug Speicher zum Speichern als .IZT."
                                : "Out of memory saving as .IZT.", errmax);
done:
    izl_mfree(symmap); izl_mfree(funcmap); izl_mfree(objdef);
    izl_mfree(symchunk); izl_mfree(funcfirst); izl_mfree(funclast);
    izl_mfree(stmth);
    izl_mfree(cs.offs); izl_mfree(cs.heap.buf); izl_mfree(tail.buf);
    return fail ? 0 : 1;
}
