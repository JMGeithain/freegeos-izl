/*
 * izlhost - IZL 3 auf der Kommandozeile (Linux/WSL), zum Testen des Kerns
 *
 *   izlhost [-de|-en] [-trace] [-now "JJJJ-MM-TT hh:mm:ss"] prog.izl [skript]
 *   izlhost prog.izt [skript]        alte Token-Datei ausfuehren
 *   izlhost -decompile prog.izt      Rueckuebersetzung zeigen
 *   izlhost -izt-out datei.izt prog.izl [skript]
 *                                    geladenes Programm als .IZT schreiben
 *
 * Skriptbefehle (eine Zeile je Befehl, # = Kommentar):
 *   click NAME | click NAME[i]   Objekt ausloesen (button, menu_item ...)
 *   type NAME TEXT               Benutzereingabe in text/value/filesel
 *   tick N                       N Ticks (1/60 s) vergehen lassen
 *   tree                         Oberflaeche als Baum ausgeben
 *   var NAME                     Variable ausgeben
 *
 * Copyright 2026 Johannes Moeller, Apache License 2.0
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <errno.h>
#include <unistd.h>
#include <strings.h>
#include "../core/izl.h"

/* Lesehilfe: Der Host ist die Test-Oberflaeche des Kerns auf
 * dem Entwicklungsrechner. Er stellt dieselben Backend-
 * Funktionen bereit wie izlapp.goh unter GEOS, gibt aber alles
 * als Text aus ([anzeige], [move], Baum) und nimmt statt
 * Mausklicks Skriptbefehle entgegen. So laufen Kern, .IZT-Leser
 * und -Schreiber in den Tests ohne Emulator. main steht unten:
 * Optionen lesen, Programm laden (.IZL oder .IZT), starten,
 * dann optional .IZT schreiben und Skript abarbeiten. */
#define MAXO 800

typedef struct {
    char input[MAXO][256];
    int  hasinput[MAXO];
    long timer[MAXO];
    double now;
    int  quiet_create;
} Host;

static Host H;
static IzlInterp *IP;

/* MAXO begrenzt die Host-Tabellen (Eingaben und Timer je
 * Objekt); Host buendelt diesen Zustand, IP ist der laufende
 * Interpreter. now ist die fest eingestellte Zeit aus -now,
 * damit Tests mit Datum/Uhrzeit wiederholbar sind. */
static const char *colors[] = { "black", "blue", "green", "cyan", "red", "violet", "brown",
    "light_gray", "dark_gray", "light_blue", "light_green", "light_cyan", "light_red",
    "light_violet", "yellow", "white" };

/* GEOS-Zeichensatz (obere Haelfte wie Mac Roman) */
static const unsigned short hi[128] = {
        0xC4,0xC5,0xC7,0xC9,0xD1,0xD6,0xDC,0xE1,0xE0,0xE2,0xE4,0xE3,0xE5,0xE7,0xE9,0xE8,
        0xEA,0xEB,0xED,0xEC,0xEE,0xEF,0xF1,0xF3,0xF2,0xF4,0xF6,0xF5,0xFA,0xF9,0xFB,0xFC,
        0x2020,0xB0,0xA2,0xA3,0xA7,0x2022,0xB6,0xDF,0xAE,0xA9,0x2122,0xB4,0xA8,0x2260,0xC6,0xD8,
        0x221E,0xB1,0x2264,0x2265,0xA5,0xB5,0x2202,0x2211,0x220F,0x3C0,0x222B,0xAA,0xBA,0x3A9,0xE6,0xF8,
        0xBF,0xA1,0xAC,0x221A,0x192,0x2248,0x2206,0xAB,0xBB,0x2026,0xA0,0xC0,0xC3,0xD5,0x152,0x153,
        0x2013,0x2014,0x201C,0x201D,0x2018,0x2019,0xF7,0x25CA,0xFF,0x178,0x2044,0x20AC,0x2039,0x203A,0xFB01,0xFB02,
        0x2021,0xB7,0x201A,0x201E,0x2030,0xC2,0xCA,0xC1,0xCB,0xC8,0xCD,0xCE,0xCF,0xCC,0xD3,0xD4,
        0xF8FF,0xD2,0xDA,0xDB,0xD9,0x131,0x2C6,0x2DC,0xAF,0x2D8,0x2D9,0x2DA,0xB8,0x2DD,0x2DB,0x2C7 };
static unsigned short hi_tab(int i) { return hi[i]; }

/* GEOS-Zeichensatz -> UTF-8 fuer die Ausgabe */
static void out_geos(const char *s)
{

    for (; *s; s++) {
        unsigned c = (unsigned char)*s;
        if (c == '\r') { putchar('|'); continue; }
        if (c < 128) { putchar((int)c); continue; }
        c = hi[c - 128];
        if (c < 0x800) { putchar(0xC0 | (c >> 6)); putchar(0x80 | (c & 63)); }
        else { putchar(0xE0 | (c >> 12)); putchar(0x80 | ((c >> 6) & 63)); putchar(0x80 | (c & 63)); }
    }
}

/* Farbnamen fuer die Ausgabe von Zeichenbefehlen, in der
 * Reihenfolge der GEOS-Palette (0 = schwarz bis 15 = weiss). */
static void h_message(void *u, int level, const char *t)
{
    (void)u;
    printf(level == 1 ? "[fehler] " : (level == 2 ? "[trace] " : "[status] "));
    out_geos(t);
    putchar('\n');
}

/* h_message gibt Kernmeldungen mit Stufen-Vorsatz aus; der Text
 * wird aus dem GEOS-Zeichensatz nach UTF-8 umgesetzt (out_geos),
 * damit Umlaute im Terminal stimmen. */
static void h_create(void *u, IzlInterp *ip, int obj) { (void)u; (void)ip; (void)obj; }

/* h_create tut nichts: Objekte entstehen im Kern, der Host
 * braucht kein Gegenstueck; sichtbar werden sie ueber tree. */
static void h_update(void *u, IzlInterp *ip, int obj)
{
    char b[1024];
    (void)u;
    H.hasinput[obj] = 0;
    izl_obj_text(ip, obj, b, sizeof b);
    printf("[anzeige] %s = \"", izl_obj_name(ip, obj));
    out_geos(b);
    printf("\"\n");
}

/* h_update meldet jede Anzeige-Aenderung als [anzeige]-Zeile
 * und loescht eine vorgemerkte Skript-Eingabe fuer das Objekt:
 * Was das Programm selbst schreibt, ist der neue Inhalt. */
static void h_visible(void *u, IzlInterp *ip, int obj, int on)
{
    (void)u;
    printf("[%s] %s\n", on ? "show" : "hide", izl_obj_name(ip, obj));
}

static void h_move(void *u, IzlInterp *ip, int obj)
{
    IzlObject *o = izl_obj(ip, obj);
    (void)u;
    printf("[move] %s %d,%d\n", izl_obj_name(ip, obj), o->x, o->y);
}

/* h_visible und h_move protokollieren show/hide und move,
 * damit Tests die Wirkung im Ausgabeprotokoll sehen. */
static int h_read(void *u, IzlInterp *ip, int obj, char *buf, int max)
{
    (void)u;
    if (H.hasinput[obj]) { strncpy(buf, H.input[obj], max - 1); buf[max - 1] = 0; return 1; }
    izl_obj_text(ip, obj, buf, max);
    return 1;
}

/* h_read liefert get: erst eine per Skript (type) vorgemerkte
 * Eingabe, sonst den aktuellen Objektinhalt. */
static void h_draw(void *u, IzlInterp *ip, int obj, int shape, int filled, int x, int y, int w, int h)
{
    static const char *sh[] = { "line", "rectangle", "ellipse" };
    IzlObject *o = izl_obj(ip, obj);
    (void)u;
    /* Der Host zeichnet nichts, er schreibt jeden Befehl als Text.
       Die Strichstaerke gehoert in diese Zeile, damit die Tests
       pruefen koennen, ob pen_width beim draw-Befehl wirklich
       angekommen ist (tests/stift.izl erwartet width 1, 4 und 12).
       Bei gefuellten Formen spielt die Staerke keine Rolle und
       fehlt darum bewusst in der fill-Zeile. */
    if (filled)
        printf("[fill] %s %s at %d,%d size %d,%d color %s\n",
               izl_obj_name(ip, obj), sh[shape], x, y, w, h,
               colors[o->fillcolor & 15]);
    else
        printf("[draw] %s %s at %d,%d size %d,%d color %s width %d\n",
               izl_obj_name(ip, obj), sh[shape], x, y, w, h,
               colors[o->pencolor & 15], o->penw);
}

/* h_draw protokolliert Zeichenbefehle als Text (Form, gefuellt
 * oder Strich, Farbe, Masse); gemalt wird auf dem Host nichts. */
static void h_timer(void *u, IzlInterp *ip, int obj, long ticks)
{
    (void)u;
    H.timer[obj] = ticks < 1 ? 1 : ticks;
    printf("[timer] %s %ld\n", izl_obj_name(ip, obj), ticks);
}

/* h_timer merkt die Restzeit je Objekt; abgelaufen wird sie
 * erst durch den tick-Skriptbefehl, nicht durch echte Zeit -
 * Tests bleiben so deterministisch. */
static void h_play(void *u, const char *what, int sys)
{
    (void)u;
    printf("[play] %s%s\n", sys ? "system " : "", what);
}

/* Dateien */
/* h_play protokolliert Klaenge nur. */
static void *h_fopen(void *u, const char *name, int *err)
{
    FILE *f;
    (void)u;
    if (!strncmp(name, "com", 3) || !strncmp(name, "COM", 3)) { *err = 2; return 0; }
    f = fopen(name, "r+b");
    if (!f) f = fopen(name, "w+b");
    *err = f ? 0 : 2;
    return f;
}
static void h_fclose(void *u, void *fh) { (void)u; fclose((FILE *)fh); }
static long h_fread(void *u, void *fh, void *buf, long n) { (void)u; fseek((FILE *)fh, 0, SEEK_CUR); return (long)fread(buf, 1, (size_t)n, (FILE *)fh); }
static long h_fwrite(void *u, void *fh, const void *buf, long n) { (void)u; fseek((FILE *)fh, 0, SEEK_CUR); return (long)fwrite(buf, 1, (size_t)n, (FILE *)fh); }
static int h_fseek(void *u, void *fh, long off, int wh)
{
    (void)u;
    return fseek((FILE *)fh, off, wh == 0 ? SEEK_SET : (wh == 1 ? SEEK_CUR : SEEK_END)) ? 25 : 0;
}
static int h_fcopy(void *u, const char *a, const char *b)
{
    FILE *f, *g;
    char buf[4096];
    size_t n;
    (void)u;
    f = fopen(a, "rb");
    if (!f) return 2;
    g = fopen(b, "wb");
    if (!g) { fclose(f); return 3; }
    while ((n = fread(buf, 1, sizeof buf, f)) > 0) fwrite(buf, 1, n, g);
    fclose(f); fclose(g);
    return 0;
}
static int h_frename(void *u, const char *a, const char *b) { (void)u; return rename(a, b) ? 2 : 0; }
static int h_fdelete(void *u, const char *a) { (void)u; return remove(a) ? 2 : 0; }
static int h_setdir(void *u, const char *dir, char *out, int max)
{
    (void)u;
    if (dir && *dir && chdir(dir)) return 3;
    if (!getcwd(out, (size_t)max)) out[0] = 0;
    return 0;
}
static double h_now(void *u)
{
    (void)u;
    if (H.now > 0) return H.now;
    {
        time_t t = time(0);
        struct tm *lt = localtime(&t);
        /* Sekunden seit 1.1.1900 Ortszeit */
        double days = 0;
        int y;
        for (y = 1900; y < lt->tm_year + 1900; y++)
            days += ((y % 4 == 0 && y % 100 != 0) || y % 400 == 0) ? 366 : 365;
        days += lt->tm_yday;
        return days * 86400.0 + lt->tm_hour * 3600.0 + lt->tm_min * 60.0 + lt->tm_sec;
    }
}

/* Datei-Backend des Hosts: dieselben Funktionen wie unter GEOS,
 * hier mit stdio. Fehlernummern folgen derselben Konvention
 * (0 = gut, 2 = nicht da, 3 = Ordnerwechsel fehlgeschlagen),
 * damit error_code in Tests und unter GEOS gleich ausfaellt.
 * h_now gibt die -now-Zeit oder die echte Uhr als Sekunden
 * seit 1900, wie BeNow in izlapp.goh. */
static double parse_now(const char *s)
{
    int y, mo, d, h = 0, mi = 0, se = 0, yy;
    double days = 0;
    static const int md[] = { 31,28,31,30,31,30,31,31,30,31,30,31 };
    if (sscanf(s, "%d-%d-%d %d:%d:%d", &y, &mo, &d, &h, &mi, &se) < 3) return 0;
    for (yy = 1900; yy < y; yy++) days += ((yy % 4 == 0 && yy % 100 != 0) || yy % 400 == 0) ? 366 : 365;
    for (yy = 1; yy < mo; yy++) days += md[yy - 1] + (yy == 2 && ((y % 4 == 0 && y % 100 != 0) || y % 400 == 0));
    days += d - 1;
    return days * 86400.0 + h * 3600.0 + mi * 60.0 + se;
}

/* Baum der Oberflaeche */
static void tree(IzlInterp *ip, int parent, int depth, int menu)
{
    int i, n = izl_obj_count(ip);
    static const char *tn[] = { "?", "frame", "button", "label", "text", "value", "menu_item",
                                "graphic", "file", "filesel" };
    for (i = 0; i < n; i++) {
        IzlObject *o = izl_obj(ip, i);
        char b[1024];
        int k;
        if (o->parent != parent) continue;
        if (parent < 0 && ((o->type == IZL_O_MENUITEM) != menu)) continue;
        if (o->type == IZL_O_FILE) continue;
        for (k = 0; k < depth; k++) printf("  ");
        printf("%s %s", tn[o->type], izl_obj_name(ip, i));
        if (o->type != IZL_O_FRAME && o->type != IZL_O_GRAPHIC) {
            izl_obj_text(ip, i, b, sizeof b);
            printf(" \""); out_geos(b); printf("\"");
        }
        if (o->flags & 0x7FF) {
            printf(" [");
            if (o->flags & IZL_F_HORIZ) printf(" horizontal");
            if (o->flags & IZL_F_VERT) printf(" vertical");
            if (o->flags & IZL_F_BOX) printf(" box");
            if (o->flags & IZL_F_CENTER_H) printf(" center_h");
            if (o->flags & IZL_F_CENTER_V) printf(" center_v");
            if (o->flags & IZL_F_TOP) printf(" top");
            if (o->flags & IZL_F_BOTTOM) printf(" bottom");
            if (o->flags & IZL_F_LEFT) printf(" hug_left");
            if (o->flags & IZL_F_RIGHT) printf(" hug_right");
            if (o->flags & IZL_F_POS) printf(" pos %d,%d", o->x, o->y);
            if (o->flags & IZL_F_HIDDEN) printf(" hidden");
            printf(" ]");
        }
        if (o->wrap) printf(" wrap %d", o->wrap);
        if (o->cw || o->ch) printf(" chars %dx%d", o->cw, o->ch);
        if (o->pw || o->ph) printf(" pixels %dx%d", o->pw, o->ph);
        if (!o->visible) printf(" (unsichtbar)");
        printf("\n");
        tree(ip, i, depth + 1, 0);
    }
}

/* parse_now rechnet "JJJJ-MM-TT hh:mm:ss" in dieselbe
 * Sekundenzaehlung um: Jahre seit 1900 mit Schaltjahrregel,
 * Monate mit Tageszahlen, dann die Tageszeit. */
static int find_ref(IzlInterp *ip, char *ref)
{
    char *b = strchr(ref, '[');
    int idx = -1;
    if (b) { *b = 0; idx = atoi(b + 1); }
    return izl_find_obj(ip, ref, idx);
}

/* UTF-8-Quelltexte (unter Linux/Windows bearbeitet) in den GEOS-Zeichensatz */
static unsigned short hi_tab(int i);
static void utf8_to_geos(char *s)
{
    unsigned char *r = (unsigned char *)s, *w = (unsigned char *)s;
    int i, valid = 1, any = 0;
    /* BOM am Anfang (Windows-Editor) ueberspringen: sie ist ein
       sicheres UTF-8-Zeichen und darf nicht als "?" im Programm
       landen. Der Rest wird wie bisher geprueft. */
    if (r[0] == 0xEF && r[1] == 0xBB && r[2] == 0xBF) {
        memmove(s, s + 3, strlen(s + 3) + 1);
        r = (unsigned char *)s; w = (unsigned char *)s;
    }
    for (; *r; ) {
        if (*r < 0x80) { r++; continue; }
        any = 1;
        if ((*r & 0xE0) == 0xC0 && (r[1] & 0xC0) == 0x80) r += 2;
        else if ((*r & 0xF0) == 0xE0 && (r[1] & 0xC0) == 0x80 && (r[2] & 0xC0) == 0x80) r += 3;
        else { valid = 0; break; }
    }
    if (!any) return;
    if (!valid) {
        /* kein UTF-8: DOS-Textdatei (Codepage 850), wie sie der
           FreeGEOS-Text-Editor und IZL 2.0 schreiben */
        static const unsigned short cp850[128] = {
            0xC7,0xFC,0xE9,0xE2,0xE4,0xE0,0xE5,0xE7,0xEA,0xEB,0xE8,0xEF,0xEE,0xEC,0xC4,0xC5,
            0xC9,0xE6,0xC6,0xF4,0xF6,0xF2,0xFB,0xF9,0xFF,0xD6,0xDC,0xF8,0xA3,0xD8,0xD7,0x192,
            0xE1,0xED,0xF3,0xFA,0xF1,0xD1,0xAA,0xBA,0xBF,0xAE,0xAC,0xBD,0xBC,0xA1,0xAB,0xBB,
            0x2591,0x2592,0x2593,0x2502,0x2524,0xC1,0xC2,0xC0,0xA9,0x2563,0x2551,0x2557,0x255D,0xA2,0xA5,0x2510,
            0x2514,0x2534,0x252C,0x251C,0x2500,0x253C,0xE3,0xC3,0x255A,0x2554,0x2569,0x2566,0x2560,0x2550,0x256C,0xA4,
            0xF0,0xD0,0xCA,0xCB,0xC8,0x131,0xCD,0xCE,0xCF,0x2518,0x250C,0x2588,0x2584,0xA6,0xCC,0x2580,
            0xD3,0xDF,0xD4,0xD2,0xF5,0xD5,0xB5,0xFE,0xDE,0xDA,0xDB,0xD9,0xFD,0xDD,0xAF,0xB4,
            0xAD,0xB1,0x2017,0xBE,0xB6,0xA7,0xF7,0xB8,0xB0,0xA8,0xB7,0xB9,0xB3,0xB2,0x25A0,0xA0 };
        for (r = (unsigned char *)s; *r; r++) {
            unsigned c;
            if (*r < 0x80) continue;
            c = cp850[*r - 0x80];
            for (i = 0; i < 128; i++) if (hi_tab(i) == c) break;
            *r = (unsigned char)(i < 128 ? 128 + i : '?');
        }
        return;
    }
    r = (unsigned char *)s;
    while (*r) {
        unsigned c;
        if (*r < 0x80) { *w++ = *r++; continue; }
        if ((*r & 0xE0) == 0xC0) { c = ((r[0] & 31u) << 6) | (r[1] & 63u); r += 2; }
        else { c = ((r[0] & 15u) << 12) | ((r[1] & 63u) << 6) | (r[2] & 63u); r += 3; }
        for (i = 0; i < 128; i++) if (hi_tab(i) == c) break;
        *w++ = (unsigned char)(i < 128 ? 128 + i : '?');
    }
    *w = 0;
}

/* find_ref loest einen Skript-Verweis wie NAME oder NAME[3] in
 * eine Objektnummer auf; -1 heisst: gibt es nicht. */
static char *read_file(const char *name)
{
    FILE *f = fopen(name, "rb");
    long n;
    char *buf;
    if (!f) return 0;
    fseek(f, 0, SEEK_END);
    n = ftell(f);
    fseek(f, 0, SEEK_SET);
    buf = (char *)malloc((size_t)n + 1);
    if (!buf) { fclose(f); return 0; }
    n = (long)fread(buf, 1, (size_t)n, f);
    buf[n] = 0;
    fclose(f);
    utf8_to_geos(buf);
    return buf;
}

/* read_file liest eine Programmdatei ganz ein und setzt den
 * Zeichensatz um (UTF-8 oder CP850 nach GEOS, utf8_to_geos).
 * .IZT-Dateien laufen nicht hierueber, sondern ueber den
 * Rueckuebersetzer in main. */
int main(int argc, char **argv)
{
    IzlBackend be;
    const IzlLocale *loc = &izl_locale_en;
    const char *prog = 0, *script = 0, *iztout = 0;
    int i, trace = 0, decompile = 0;
    char *src;

    for (i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-de")) loc = &izl_locale_de;
        else if (!strcmp(argv[i], "-en")) loc = &izl_locale_en;
        else if (!strcmp(argv[i], "-trace")) trace = 1;
        else if (!strcmp(argv[i], "-decompile")) decompile = 1;
        else if (!strcmp(argv[i], "-izt-out") && i + 1 < argc) iztout = argv[++i];
        else if (!strcmp(argv[i], "-now") && i + 1 < argc) H.now = parse_now(argv[++i]);
        else if (!prog) prog = argv[i];
        else script = argv[i];
    }
    if (!prog) {
        fprintf(stderr, "Aufruf: izlhost [-de|-en] [-trace] [-now \"JJJJ-MM-TT hh:mm:ss\"] prog.izl [skript]\n");
        return 2;
    }
    /* Alte Token-Datei (.IZT)? Erkannt wird am Inhalt (Kopfform und
       Listen muessen in die Datei passen, izl_izt_is), nicht nur an
       der Endung. Sie wird in Quelltext zurueckuebersetzt und laeuft
       dann wie ein .IZL-Programm. Eine kaputte .IZT gibt eine klare
       Meldung statt eines Absturzes. */
    {
        FILE *f = fopen(prog, "rb");
        long n = 0;
        unsigned char *raw = 0;
        const char *dot = strrchr(prog, '.');
        int istoken = dot && !strcasecmp(dot, ".izt");
        if (f) {
            fseek(f, 0, SEEK_END); n = ftell(f); fseek(f, 0, SEEK_SET);
            raw = (unsigned char *)malloc((size_t)n + 1);
            if (raw) n = (long)fread(raw, 1, (size_t)n, f);
            fclose(f);
        }
        if (raw && (istoken || izl_izt_is(raw, n))) {
            char err[300];
            src = izl_izt_decompile(raw, n, loc == &izl_locale_de,
                                    err, sizeof err);
            free(raw);
            if (!src) {
                fprintf(stderr, "%s: %s\n", prog, err);
                return 1;
            }
            if (decompile) { fputs(src, stdout); izl_izt_free(src); return 0; }
            goto loaded_src;
        }
        free(raw);
        if (decompile) {
            fprintf(stderr, "%s ist keine gueltige .IZT-Token-Datei.\n", prog);
            return 1;
        }
    }
    src = read_file(prog);
    if (!src) { fprintf(stderr, "Kann %s nicht lesen\n", prog); return 2; }
loaded_src:

    memset(&be, 0, sizeof be);
    be.message = h_message; be.create = h_create; be.update = h_update; be.visible = h_visible;
    be.moveobj = h_move; be.readobj = h_read; be.draw = h_draw; be.timer = h_timer; be.play = h_play;
    be.fopen_ = h_fopen; be.fclose_ = h_fclose; be.fread_ = h_fread; be.fwrite_ = h_fwrite;
    be.fseek_ = h_fseek; be.fcopy = h_fcopy; be.frename = h_frename; be.fdelete = h_fdelete;
    be.setdir = h_setdir; be.now = h_now;

    IP = izl_new(&be, loc);
    izl_set_trace(IP, trace);
    if (izl_load(IP, src, prog)) { printf("LADEN FEHLGESCHLAGEN\n"); izl_free(IP); free(src); return 1; }
    printf("[status] geladen: %d Objekte\n", izl_obj_count(IP));
    izl_start(IP);
    if (iztout) {
        unsigned char *out = 0;
        long outlen = 0;
        char err[300];
        FILE *f;
        if (!izl_izt_write(IP, &out, &outlen, err, sizeof err)) {
            fprintf(stderr, "%s\n", err);
            return 1;
        }
        f = fopen(iztout, "wb");
        if (!f) { fprintf(stderr, "Kann %s nicht schreiben\n", iztout); return 2; }
        fwrite(out, 1, (size_t)outlen, f);
        fclose(f);
        printf("[status] .IZT geschrieben: %s (%ld Byte)\n", iztout, outlen);
        izl_izt_free(out);
    }

    if (script) {
        FILE *f = fopen(script, "r");
        char line[1024];
        if (!f) { fprintf(stderr, "Kann %s nicht lesen\n", script); return 2; }
        while (fgets(line, sizeof line, f)) {
            char cmd[32], arg[256];
            char *rest;
            line[strcspn(line, "\r\n")] = 0;
            if (!line[0] || line[0] == '#') continue;
            printf("> %s\n", line);
            arg[0] = 0;
            if (sscanf(line, "%31s %255s", cmd, arg) < 1) continue;
            if (!strcmp(cmd, "click")) {
                int o = find_ref(IP, arg);
                if (o < 0) printf("?? Objekt %s\n", arg); else izl_invoke(IP, o);
            } else if (!strcmp(cmd, "type")) {
                int o;
                rest = strstr(line, arg) + strlen(arg);
                if (*rest == ' ') rest++;
                o = find_ref(IP, arg);
                if (o < 0) printf("?? Objekt %s\n", arg);
                else { strncpy(H.input[o], rest, 255); H.hasinput[o] = 1; }
            } else if (!strcmp(cmd, "tick")) {
                long t = atol(arg), k;
                int o;
                for (k = 0; k < t; k++)
                    for (o = 0; o < izl_obj_count(IP); o++)
                        if (H.timer[o] > 0 && --H.timer[o] == 0) { printf("[timer abgelaufen] %s\n", izl_obj_name(IP, o)); izl_timer_fired(IP, o); }
            } else if (!strcmp(cmd, "tree")) {
                printf("Fenster:\n"); tree(IP, -1, 1, 0);
                printf("Men\xC3\xBC:\n"); tree(IP, -1, 1, 1);
            } else if (!strcmp(cmd, "var")) {
                char b[2048];
                izl_var_dump(IP, arg, b, sizeof b);
                printf("%s = ", arg); out_geos(b); printf("\n");
            } else printf("?? Befehl %s\n", cmd);
        }
        fclose(f);
    }
    izl_free(IP);
    free(src);
    return 0;
}
