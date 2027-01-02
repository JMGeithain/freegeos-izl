/*
 * IZL 3 - eingebaute Funktionen
 *
 * Gleiche Namen und Bedeutung wie die Funktionen der GEOS-Parse-Library,
 * die IZL 2.0 benutzt hat. Wie dort zaehlen MID, FIND, REPLACE und CHOOSE
 * ab 0. Neu: FORMAT(zahl, stellen) liefert eine Zahl als Text im
 * Zahlenformat der Sprachversion (deutsch "1.234,50").
 *
 * Copyright 2026 Johannes Moeller, Apache License 2.0
 */
/*
 * So haengt diese Datei zusammen:
 * Die Tabelle "funcs" beschreibt jede eingebaute Funktion mit
 * Name, erlaubter Argumentzahl und der Angabe, ob ein ganzes
 * Feld als Argumentliste ausgerollt wird. Die Reihenfolge der
 * Tabelle muss genau der Reihenfolge der F_...-Nummern oben
 * entsprechen - die Nummer ist der Index in die Tabelle.
 * Beim Laden sucht izl_func_lookup den Namen und merkt sich nur
 * die Nummer im Knoten; beim Ausfuehren landet alles in der
 * einen grossen Verzweigung von izl_func_call. Darueber stehen
 * kleine Helfer fuer Zeichen, Zufall, Datum und Uhrzeit.
 */
#include <string.h>
#include <math.h>
#include "izl_int.h"

enum {
    F_ABS, F_ACOS, F_ACOSH, F_AND, F_ASIN, F_ASINH, F_ATAN, F_ATAN2, F_ATANH,
    F_AVG, F_CHAR, F_CHOOSE, F_CLEAN, F_CODE, F_COS, F_COSH, F_CTERM, F_DATE,
    F_DATEVALUE, F_DAY, F_DDB, F_DEGREES, F_ERR, F_EVAL, F_EXACT, F_EXP,
    F_FACT, F_FALSE, F_FIND, F_FORMAT, F_FV, F_HOUR, F_INT, F_IRR, F_ISERR,
    F_LEFT, F_LENGTH, F_LN, F_LOG, F_LOWER, F_MAX, F_MID, F_MIN, F_MINUTE,
    F_MOD, F_MONTH, F_NOW, F_NPV, F_OR, F_PI, F_PMT, F_PRODUCT, F_PROPER,
    F_PV, F_RADIANS, F_RANDOM, F_RANDOMN, F_RATE, F_REPEAT, F_REPLACE,
    F_RIGHT, F_ROUND, F_SECOND, F_SIN, F_SINH, F_SLN, F_SQRT, F_STD, F_STDP,
    F_STRING, F_SUM, F_SYD, F_TAN, F_TANH, F_TERM, F_TIME, F_TIMEVALUE,
    F_TODAY, F_TRIM, F_TRUE, F_TRUNC, F_UPPER, F_VALUE, F_WEEKDAY, F_YEAR,
    F_COUNT_
};

/* Beschreibung einer Funktion: min/max = erlaubte Zahl der
 * Argumente, max -1 heisst "beliebig viele" (SUM, MAX ...).
 * expand = 1 heisst: Ein Feld als Argument wird in seine
 * Zellen ausgerollt, SUM(feld) addiert also alle Zellen. */
typedef struct { const char *name; short min, max; short expand; } FuncDef;

/* max = -1: beliebig viele; expand: Felder werden als Liste uebergeben */
static const FuncDef funcs[F_COUNT_] = {
    {"ABS",1,1,0},{"ACOS",1,1,0},{"ACOSH",1,1,0},{"AND",1,-1,1},{"ASIN",1,1,0},
    {"ASINH",1,1,0},{"ATAN",1,1,0},{"ATAN2",2,2,0},{"ATANH",1,1,0},{"AVG",1,-1,1},
    {"CHAR",1,1,0},{"CHOOSE",2,-1,1},{"CLEAN",1,1,0},{"CODE",1,1,0},{"COS",1,1,0},
    {"COSH",1,1,0},{"CTERM",3,3,0},{"DATE",3,3,0},{"DATEVALUE",1,1,0},{"DAY",1,1,0},
    {"DDB",4,4,0},{"DEGREES",1,1,0},{"ERR",0,0,0},{"EVAL",1,1,0},{"EXACT",2,2,0},
    {"EXP",1,1,0},{"FACT",1,1,0},{"FALSE",0,0,0},{"FIND",2,3,0},{"FORMAT",1,2,0},
    {"FV",3,3,0},{"HOUR",1,1,0},{"INT",1,1,0},{"IRR",2,-1,1},{"ISERR",1,1,0},
    {"LEFT",2,2,0},{"LENGTH",1,1,0},{"LN",1,1,0},{"LOG",1,1,0},{"LOWER",1,1,0},
    {"MAX",1,-1,1},{"MID",3,3,0},{"MIN",1,-1,1},{"MINUTE",1,1,0},{"MOD",2,2,0},
    {"MONTH",1,1,0},{"NOW",0,0,0},{"NPV",2,-1,1},{"OR",1,-1,1},{"PI",0,0,0},
    {"PMT",3,3,0},{"PRODUCT",1,-1,1},{"PROPER",1,1,0},{"PV",3,3,0},{"RADIANS",1,1,0},
    {"RANDOM",0,0,0},{"RANDOMN",1,1,0},{"RATE",3,3,0},{"REPEAT",2,2,0},{"REPLACE",4,4,0},
    {"RIGHT",2,2,0},{"ROUND",1,2,0},{"SECOND",1,1,0},{"SIN",1,1,0},{"SINH",1,1,0},
    {"SLN",3,3,0},{"SQRT",1,1,0},{"STD",1,-1,1},{"STDP",1,-1,1},{"STRING",1,2,0},
    {"SUM",1,-1,1},{"SYD",4,4,0},{"TAN",1,1,0},{"TANH",1,1,0},{"TERM",3,3,0},
    {"TIME",3,3,0},{"TIMEVALUE",1,1,0},{"TODAY",0,0,0},{"TRIM",1,1,0},{"TRUE",0,0,0},
    {"TRUNC",1,1,0},{"UPPER",1,1,0},{"VALUE",1,1,0},{"WEEKDAY",1,1,0},{"YEAR",1,1,0}
};

/* Funktionsname in Nummer uebersetzen, ohne Ruecksicht auf
 * Gross-/Kleinschreibung. Lineare Suche genuegt: Sie laeuft
 * nur beim Laden eines Programms, nicht bei jedem Aufruf. */
int izl_func_lookup(const char *name)
{
    int i;
    for (i = 0; i < F_COUNT_; i++)
        if (izl_stricmp(funcs[i].name, name) == 0) return i;
    return -1;
}

const char *izl_func_name(int fn)
{
    return (fn >= 0 && fn < F_COUNT_) ? funcs[fn].name : 0;
}

int izl_func_expands(int fn) { return fn >= 0 && fn < F_COUNT_ && funcs[fn].expand; }

/* GEOS-Zeichensatz (obere Haelfte wie Mac Roman): Umlaute gross/klein */
/* Gross-/Kleinschreibung im GEOS-Zeichensatz: Die obere
 * Haelfte ist wie Mac Roman belegt, Umlaute stehen dort an
 * festen Plaetzen (z. B. kleines ae = 0x8a, grosses = 0x80).
 * Die Paare unten sind diese Zuordnung in beiden Richtungen;
 * alles andere bleibt unveraendert. isalpha_g erkennt
 * zusaetzlich die Buchstaben der oberen Haelfte und das
 * scharfe S (0xa7), damit PROPER Wortanfaenge richtig findet. */
static int up(int c)
{
    if (c >= 'a' && c <= 'z') return c - 32;
    switch (c) {
    case 0x8a: return 0x80; case 0x9a: return 0x85; case 0x9f: return 0x86;
    case 0x8e: return 0x83; case 0x8c: return 0x81; case 0x87: return 0xe7;
    case 0x88: return 0xcb; case 0x96: return 0x84; case 0x8d: return 0x82;
    }
    return c;
}
static int low(int c)
{
    if (c >= 'A' && c <= 'Z') return c + 32;
    switch (c) {
    case 0x80: return 0x8a; case 0x85: return 0x9a; case 0x86: return 0x9f;
    case 0x83: return 0x8e; case 0x81: return 0x8c; case 0xe7: return 0x87;
    case 0xcb: return 0x88; case 0x84: return 0x96; case 0x82: return 0x8d;
    }
    return c;
}
static int isalpha_g(int c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= 0x80 && c <= 0x9f) || c == 0xa7;
}

/* Zufallszahl zwischen 0 und 1 aus einem einfachen
 * Linear-Kongruenz-Generator: Der Zustand ip->rnd wird mit
 * festen Konstanten weitergedreht und die mittleren Bits
 * werden als Bruch gelesen. Die Konstanten sind die
 * klassischen Werte dieses Verfahrens; ihre Herkunft ist im
 * Code nicht weiter dokumentiert. Der Startwert ist fest
 * (siehe izl_new), die Folge ist darum bei jedem Programmstart
 * dieselbe - fuer Tests praktisch, fuer Spiele ausreichend. */
static double rnd(IzlInterp *ip)
{
    ip->rnd = ip->rnd * 1103515245UL + 12345UL;
    return (double)((ip->rnd >> 8) & 0xFFFFFFUL) / 16777216.0;
}

/* Jetzt als Datumskennzahl: Das Backend liefert Sekunden seit
 * dem 1.1.1900, daraus wird Tage mit Uhrzeit als Nachkomma.
 * Die +1, weil der 1.1.1900 selbst die Kennzahl 1 hat.
 * Ohne Backend-Uhr kommt 1 heraus (Mitternacht am 1.1.1900). */
static double serial_now(IzlInterp *ip)
{
    double secs = ip->be.now ? ip->be.now(ip->be.user) : 0.0;
    return 1.0 + secs / 86400.0;
}

/* Uhrzeit aus dem Nachkommateil der Kennzahl holen. Gerundet
 * wird auf die naechste Sekunde; 23:59:59.9 darf dabei nicht
 * zu 24:00:00 werden, darum die Begrenzung auf 86399. */
static int split_time(double serial, int *h, int *m, int *s)
{
    double fr = serial - floor(serial);
    long secs = (long)floor(fr * 86400.0 + 0.5);
    if (secs >= 86400L) secs = 86399L;
    *h = (int)(secs / 3600L);
    *m = (int)((secs / 60L) % 60L);
    *s = (int)(secs % 60L);
    return 1;
}

/* Ganze Zahl aus einem Text lesen (fuer DATEVALUE/TIMEVALUE),
 * Leerzeichen davor sind erlaubt. Rueckgabe ist die Zahl der
 * gelesenen Ziffern, 0 heisst "keine Zahl da". */
static int read_int(const char **p, long *v)
{
    int n = 0;
    *v = 0;
    while (**p == ' ') (*p)++;
    while (**p >= '0' && **p <= '9') { *v = *v * 10 + (**p - '0'); (*p)++; n++; }
    return n;
}

/* Datumstext lesen. Das Trennzeichen entscheidet ueber die
 * Reihenfolge, wie es die Parse-Library tat: Punkte deutsch
 * (14.12.2026), Schraegstriche amerikanisch (12/14/2026),
 * Bindestriche ISO (2026-12-14). Zweistellige Jahre werden
 * mit der Grenze 50 eingeordnet (49 -> 2049, 50 -> 1950).
 * Geprueft werden nur Monat 1..12 und Tag 1..31; ein
 * 31. Februar wird nicht abgefangen, sondern von der
 * Datumsrechnung in den Maerz weitergerechnet. */
static int parse_date(const char *s, double *out)
{
    long a, b, c, y;
    int m, d;
    char sep;
    const char *p = s;
    if (!read_int(&p, &a)) return 0;
    sep = *p;
    if (sep != '.' && sep != '/' && sep != '-') return 0;
    p++;
    if (!read_int(&p, &b)) return 0;
    if (*p != sep) return 0;
    p++;
    if (!read_int(&p, &c)) return 0;
    while (*p == ' ') p++;
    if (*p) return 0;
    if (sep == '.') { d = (int)a; m = (int)b; y = c; }        /* 14.12.2026 */
    else if (sep == '/') { m = (int)a; d = (int)b; y = c; }   /* 12/14/2026 */
    else { y = a; m = (int)b; d = (int)c; }                   /* 2026-12-14 */
    if (y < 100) y += (y < 50) ? 2000 : 1900;
    if (m < 1 || m > 12 || d < 1 || d > 31) return 0;
    *out = izl_date_serial(y, m, d);
    return 1;
}

/* Uhrzeittext lesen: "h:m" oder "h:m:s", dahinter darf am/pm
 * stehen (12 am = 0 Uhr, 12 pm bleibt 12). Ergebnis ist der
 * Tagesbruchteil, der zur Datumskennzahl addiert werden kann. */
static int parse_time(const char *s, double *out)
{
    long h, m, sec = 0;
    const char *p = s;
    if (!read_int(&p, &h) || *p != ':') return 0;
    p++;
    if (!read_int(&p, &m)) return 0;
    if (*p == ':') { p++; if (!read_int(&p, &sec)) return 0; }
    while (*p == ' ') p++;
    if ((p[0] == 'p' || p[0] == 'P') && (p[1] == 'm' || p[1] == 'M')) { if (h < 12) h += 12; p += 2; }
    else if ((p[0] == 'a' || p[0] == 'A') && (p[1] == 'm' || p[1] == 'M')) { if (h == 12) h = 0; p += 2; }
    if (*p) return 0;
    if (h > 23 || m > 59 || sec > 59) return 0;
    *out = (h * 3600.0 + m * 60.0 + sec) / 86400.0;
    return 1;
}

/* Teiltext herausschneiden, fuer LEFT, RIGHT und MID.
 * Anfang und Laenge werden auf den vorhandenen Text
 * begrenzt statt Fehler zu melden: Zu grosse Angaben geben
 * einfach den Rest des Textes, negative eine leere
 * Zeichenkette. Gezaehlt wird ab 0, wie in der Parse-Library. */
static void substr(IzlValue *out, const char *s, long start, long n)
{
    /* Puffer auf dem Heap statt auf dem Stapel (siehe
     * func_call_inner): LEFT/RIGHT/MID stehen in Ausdruecken,
     * die rekursiv ausgewertet werden. */
    char *buf = (char *)izl_alloc(IZL_MAX_STR);
    long len = (long)strlen(s), i;
    if (!buf) { izl_verr(out, IZL_E_GEN); return; }
    if (start < 0) start = 0;
    if (start > len) start = len;
    if (n < 0) n = 0;
    if (start + n > len) n = len - start;
    if (n > IZL_MAX_STR - 1) n = IZL_MAX_STR - 1;
    for (i = 0; i < n; i++) buf[i] = s[start + i];
    buf[n] = 0;
    izl_vstr(out, buf);
    izl_mfree(buf);
}

/* Eine eingebaute Funktion ausfuehren. Ablauf:
 * 1. Argumentzahl gegen die Tabelle pruefen.
 * 2. ISERR darf als einzige Funktion einen Fehlerwert sehen;
 *    bei allen anderen wird ein Fehlerwert unter den
 *    Argumenten unveraendert als Ergebnis weitergereicht.
 * 3. Die grosse Verzweigung rechnet und legt das Ergebnis in
 *    "out" ab. Ein "break" aus einem Fall heraus bedeutet
 *    durchgehend "Wert ausserhalb des Bereichs" und landet
 *    unten beim Fehlerwert IZL_E_NUM.
 * Die Makros NUM/STR/RET ersparen die staendige Wiederholung:
 * NUM holt Argument k als Zahl (Typfehler bricht ab), STR als
 * Text, RET gibt eine Zahl zurueck und faengt NaN und
 * Ueberlauf als Fehlerwert ab. */
/* Die drei Textpuffer s0/s1/buf kommen von der Huelle unten
 * (Heap), nicht vom Stapel: Verschachtelte Aufrufe wie
 * UPPER(LEFT(...)) oder EVAL halten sonst je Ebene 3 x 1025
 * Byte auf dem 16-KB-GEOS-Stapel (siehe OP_CAT in
 * izl_expr.c, Bernds CSV-Fund). */
static int func_call_inner(IzlInterp *ip, int fn, IzlValue *args, int n, IzlValue *out,
                           char *s0, char *s1, char *buf)
{
    double x[8], acc;
    int i, nn;
    const FuncDef *fd;

    if (fn < 0 || fn >= F_COUNT_) { izl_verr(out, IZL_E_NAME); return 0; }
    fd = &funcs[fn];
    if (n < fd->min || (fd->max >= 0 && n > fd->max)) { izl_verr(out, IZL_E_ARGS); return 1; }
    if (fn == F_ISERR) { izl_vnum(out, args[0].type == IZL_T_ERR ? 1.0 : 0.0); return 1; }
    for (i = 0; i < n; i++)
        if (args[i].type == IZL_T_ERR) { izl_verr(out, args[i].err); return 1; }

/* Zahl aus Argument k nach x[k] (nur k < 8) */
#define NUM(k) do { if (!izl_tonum(ip, &args[k], &x[k])) { izl_verr(out, IZL_E_TYPE); return 1; } } while (0)
#define STR(k, b) izl_tostr(ip, &args[k], b, IZL_MAX_STR)
#define RET(v) do { double r_ = (v); if (r_ != r_ || r_ > 1e308 || r_ < -1e308) izl_verr(out, IZL_E_NUM); else izl_vnum(out, r_); return 1; } while (0)

    switch (fn) {
    case F_ABS: NUM(0); RET(fabs(x[0]));
    case F_ACOS: NUM(0); if (x[0] < -1 || x[0] > 1) break; RET(acos(x[0]));
    case F_ACOSH: NUM(0); if (x[0] < 1) break; RET(IZL_LN(x[0] + sqrt(x[0] * x[0] - 1)));
    case F_ASIN: NUM(0); if (x[0] < -1 || x[0] > 1) break; RET(asin(x[0]));
    case F_ASINH: NUM(0); RET(IZL_LN(x[0] + sqrt(x[0] * x[0] + 1)));
    case F_ATAN: NUM(0); RET(atan(x[0]));
    case F_ATAN2: NUM(0); NUM(1); if (x[0] == 0 && x[1] == 0) break; RET(izl_atan2(x[1], x[0]));
    case F_ATANH: NUM(0); if (x[0] <= -1 || x[0] >= 1) break; RET(0.5 * IZL_LN((1 + x[0]) / (1 - x[0])));
    case F_COS: NUM(0); RET(cos(x[0]));
    case F_COSH: NUM(0); RET(cosh(x[0]));
    case F_SIN: NUM(0); RET(sin(x[0]));
    case F_SINH: NUM(0); RET(sinh(x[0]));
    case F_TAN: NUM(0); RET(tan(x[0]));
    case F_TANH: NUM(0); RET(tanh(x[0]));
    case F_DEGREES: NUM(0); RET(x[0] * 180.0 / 3.14159265358979323846);
    case F_RADIANS: NUM(0); RET(x[0] * 3.14159265358979323846 / 180.0);
    case F_PI: RET(3.14159265358979323846);
    case F_EXP: NUM(0); RET(exp(x[0]));
    case F_LN: NUM(0); if (x[0] <= 0) break; RET(IZL_LN(x[0]));
    case F_LOG: NUM(0); if (x[0] <= 0) break; RET(IZL_LOG10(x[0]));
    case F_SQRT: NUM(0); if (x[0] < 0) break; RET(sqrt(x[0]));
    case F_INT: NUM(0); RET(floor(x[0]));
    case F_TRUNC: NUM(0); RET(x[0] < 0 ? -floor(-x[0]) : floor(x[0]));
    case F_MOD: NUM(0); NUM(1); if (x[1] == 0) { izl_verr(out, IZL_E_DIV0); return 1; } RET(fmod(x[0], x[1]));
    /* Fakultaet nur fuer ganze Zahlen 0..170; 170! ist die
     * groesste Fakultaet, die noch in eine double passt. */
    case F_FACT:
        NUM(0);
        if (x[0] < 0 || x[0] > 170 || x[0] != floor(x[0])) break;
        acc = 1; for (i = 2; i <= (int)x[0]; i++) acc *= i;
        RET(acc);
    case F_ROUND: {
        double sc, v;
        NUM(0);
        if (n > 1) NUM(1); else x[1] = 0;
        sc = izl_pow10((int)x[1]);
        v = fabs(x[0]) * sc;
        v = floor(v + 0.5 + 1e-9) / sc;   /* 2.345 -> 2.35 trotz Binaerdarstellung */
        RET(x[0] < 0 ? -v : v);
    }
    case F_TRUE: RET(1.0);
    case F_FALSE: RET(0.0);
    case F_ERR: izl_verr(out, IZL_E_GEN); return 1;
    case F_RANDOM: RET(rnd(ip));
    case F_RANDOMN: NUM(0); if (x[0] < 1) break; RET(floor(rnd(ip) * floor(x[0])));

    /* Listenfunktionen laufen einmal ueber alle Argumente und
     * sammeln dabei alles, was irgendeine von ihnen braucht:
     * Summe, Quadratsumme (fuer STD/STDP), Produkt, groesster
     * und kleinster Wert und das AND/OR-Ergebnis. STD ist die
     * Stichproben-Abweichung (Teiler n-1, braucht mindestens
     * zwei Werte), STDP die der Grundgesamtheit (Teiler n). */
    /* Listen */
    case F_SUM: case F_AVG: case F_PRODUCT: case F_MAX: case F_MIN:
    case F_STD: case F_STDP: case F_AND: case F_OR: {
        double sum = 0, sq = 0, prod = 1, mx = 0, mn = 0, v;
        int t = (fn == F_AND);
        for (i = 0; i < n; i++) {
            if (!izl_tonum(ip, &args[i], &v)) { izl_verr(out, IZL_E_TYPE); return 1; }
            sum += v; sq += v * v; prod *= v;
            if (i == 0 || v > mx) mx = v;
            if (i == 0 || v < mn) mn = v;
            if (fn == F_AND && v == 0) t = 0;
            if (fn == F_OR && v != 0) t = 1;
        }
        switch (fn) {
        case F_SUM: RET(sum);
        case F_AVG: RET(sum / n);
        case F_PRODUCT: RET(prod);
        case F_MAX: RET(mx);
        case F_MIN: RET(mn);
        case F_AND: case F_OR: RET(t ? 1.0 : 0.0);
        case F_STD: if (n < 2) break; RET(sqrt((sq - sum * sum / n) / (n - 1)));
        case F_STDP: RET(sqrt((sq - sum * sum / n) / n));
        }
        break;
    }
    /* CHOOSE waehlt ab 0: CHOOSE(0, a, b) ist a. Das Ergebnis
     * wird kopiert, damit es unabhaengig vom Argument bleibt. */
    case F_CHOOSE:
        NUM(0);
        i = (int)floor(x[0]);
        if (i < 0 || i + 1 >= n) { izl_verr(out, IZL_E_RANGE); return 1; }
        izl_vcopy(out, &args[i + 1]);
        return 1;

    /* Finanzfunktionen mit den Formeln der Parse-Library:
     * FV/PV/PMT/TERM rechnen mit Zinseszins; bei Zinssatz 0
     * wuerde die Formel durch Null teilen, darum steht dort
     * die einfache Summe ohne Zinsen. DDB schreibt degressiv
     * mit doppeltem Satz ab und rechnet Jahr fuer Jahr, weil
     * der Restwert nie unter den Schrottwert fallen darf. */
    /* Finanzen (Formeln wie in Library/Parse) */
    case F_CTERM: NUM(0); NUM(1); NUM(2); if (x[0] <= -1 || x[2] == 0 || x[1] / x[2] <= 0) break;
        RET(IZL_LN(x[1] / x[2]) / IZL_LN(1 + x[0]));
    case F_DDB: {
        double cost, salv, life, per, book, dep = 0;
        NUM(0); NUM(1); NUM(2); NUM(3);
        cost = x[0]; salv = x[1]; life = x[2]; per = x[3];
        if (life <= 0 || per < 1 || per > life) break;
        book = cost;
        for (i = 1; i <= (int)per; i++) {
            dep = book * 2.0 / life;
            if (book - dep < salv) dep = book - salv;
            if (dep < 0) dep = 0;
            book -= dep;
        }
        RET(dep);
    }
    case F_FV: NUM(0); NUM(1); NUM(2); if (x[1] == 0) RET(x[0] * x[2]); RET(x[0] * (izl_pow(1 + x[1], x[2]) - 1) / x[1]);
    case F_PV: NUM(0); NUM(1); NUM(2); if (x[1] == 0) RET(x[0] * x[2]); RET(x[0] * (1 - izl_pow(1 + x[1], -x[2])) / x[1]);
    case F_PMT: NUM(0); NUM(1); NUM(2); if (x[2] == 0) break; if (x[1] == 0) RET(x[0] / x[2]);
        RET(x[0] * x[1] / (1 - izl_pow(1 + x[1], -x[2])));
    case F_RATE: NUM(0); NUM(1); NUM(2); if (x[1] == 0 || x[2] == 0 || x[0] / x[1] < 0) break;
        RET(izl_pow(x[0] / x[1], 1.0 / x[2]) - 1);
    case F_SLN: NUM(0); NUM(1); NUM(2); if (x[2] == 0) break; RET((x[0] - x[1]) / x[2]);
    case F_SYD: NUM(0); NUM(1); NUM(2); NUM(3); if (x[2] <= 0) break;
        RET((x[0] - x[1]) * (x[2] - x[3] + 1) * 2 / (x[2] * (x[2] + 1)));
    case F_TERM: NUM(0); NUM(1); NUM(2); if (x[0] == 0 || x[1] <= -1) break; if (x[1] == 0) RET(x[2] / x[0]);
        RET(IZL_LN(1 + x[2] * x[1] / x[0]) / IZL_LN(1 + x[1]));
    /* NPV: Erstes Argument ist der Zinssatz, die folgenden
     * Zahlungen werden je ein Jahr weiter abgezinst (Faktor f
     * waechst pro Zahlung um (1+Zins)). */
    case F_NPV: {
        double r, v, sum = 0, f = 1;
        if (!izl_tonum(ip, &args[0], &r)) { izl_verr(out, IZL_E_TYPE); return 1; }
        for (i = 1; i < n; i++) {
            if (!izl_tonum(ip, &args[i], &v)) { izl_verr(out, IZL_E_TYPE); return 1; }
            f *= (1 + r);
            sum += v / f;
        }
        RET(sum);
    }
    /* IRR sucht den Zinssatz, bei dem der Kapitalwert null
     * wird, mit dem Newton-Verfahren: Startwert ist das erste
     * Argument, danach wird in hoechstens 100 Schritten
     * verbessert (fv = Kapitalwert, d = seine Ableitung).
     * Bricht die Ableitung weg oder rutscht der Zins auf -1
     * oder darunter, gibt es kein Ergebnis (Fehlerwert). */
    case F_IRR: {
        double r, v, f, d, fv, k;
        int it;
        if (!izl_tonum(ip, &args[0], &r)) { izl_verr(out, IZL_E_TYPE); return 1; }
        for (it = 0; it < 100; it++) {
            fv = 0; d = 0;
            for (i = 1; i < n; i++) {
                if (!izl_tonum(ip, &args[i], &v)) { izl_verr(out, IZL_E_TYPE); return 1; }
                k = i - 1;
                f = izl_pow(1 + r, k);
                fv += v / f;
                d -= k * v / (f * (1 + r));
            }
            if (d == 0) break;
            if (fabs(fv / d) < 1e-12) { RET(r - fv / d); }
            r -= fv / d;
            if (r <= -1) break;
        }
        break;
    }

    /* Zeichenketten: CHAR/CODE wandeln zwischen Zeichen und
     * seinem Byte im GEOS-Zeichensatz, CLEAN wirft Steuerzeichen
     * heraus, EXACT vergleicht genau (mit Gross-/Klein-
     * schreibung, anders als "=" im Ausdruck). FIND sucht ab
     * einer Startposition und meldet die Stelle ab 0; nicht
     * gefunden ist ein Fehlerwert, keine -1. */
    /* Zeichenketten */
    case F_CHAR: NUM(0); if (x[0] < 1 || x[0] > 255) break; buf[0] = (char)(int)x[0]; buf[1] = 0; izl_vstr(out, buf); return 1;
    case F_CODE: STR(0, s0); RET((double)(unsigned char)s0[0]);
    case F_CLEAN: STR(0, s0); nn = 0; for (i = 0; s0[i]; i++) if ((unsigned char)s0[i] >= 32) buf[nn++] = s0[i];
        buf[nn] = 0; izl_vstr(out, buf); return 1;
    case F_EXACT: STR(0, s0); STR(1, s1); RET(strcmp(s0, s1) == 0 ? 1.0 : 0.0);
    case F_FIND: {
        char *hit;
        long st = 0;
        STR(0, s1); STR(1, s0);
        if (n > 2) { NUM(2); st = (long)x[2]; }
        if (st < 0 || st > (long)strlen(s0) || !s1[0]) break;
        hit = strstr(s0 + st, s1);
        if (!hit) break;
        RET((double)(hit - s0));
    }
    case F_LEFT: STR(0, s0); NUM(1); substr(out, s0, 0, (long)x[1]); return 1;
    case F_RIGHT: { long l; STR(0, s0); NUM(1); l = (long)strlen(s0); if (x[1] > l) x[1] = (double)l;
        substr(out, s0, l - (long)x[1], (long)x[1]); return 1; }
    case F_MID: STR(0, s0); NUM(1); NUM(2); substr(out, s0, (long)x[1], (long)x[2]); return 1;
    case F_LENGTH: STR(0, s0); RET((double)strlen(s0));
    case F_LOWER: STR(0, s0); for (i = 0; s0[i]; i++) s0[i] = (char)low((unsigned char)s0[i]); izl_vstr(out, s0); return 1;
    case F_UPPER: STR(0, s0); for (i = 0; s0[i]; i++) s0[i] = (char)up((unsigned char)s0[i]); izl_vstr(out, s0); return 1;
    /* PROPER schreibt jedes Wort mit grossem Anfangsbuchstaben:
     * inword merkt sich, ob wir mitten in einem Wort sind;
     * jedes Nicht-Buchstaben-Zeichen beginnt ein neues Wort. */
    case F_PROPER: {
        int inword = 0;
        STR(0, s0);
        for (i = 0; s0[i]; i++) {
            int c = (unsigned char)s0[i];
            if (isalpha_g(c)) { s0[i] = (char)(inword ? low(c) : up(c)); inword = 1; }
            else inword = 0;
        }
        izl_vstr(out, s0);
        return 1;
    }
    /* REPEAT und REPLACE (naechster Fall) bauen den neuen Text
     * Stueck fuer Stueck in buf und hoeren an der
     * IZL_MAX_STR-Grenze auf, statt zu ueberlaufen. REPLACE
     * ersetzt ab einer Stelle eine Anzahl Zeichen durch einen
     * neuen Text; Stellen ausserhalb werden begrenzt. */
    case F_REPEAT: {
        long l, k, cnt;
        STR(0, s0); NUM(1);
        l = (long)strlen(s0); cnt = (long)x[1]; nn = 0;
        if (cnt < 0) break;
        for (k = 0; k < cnt; k++) for (i = 0; i < l && nn < IZL_MAX_STR - 1; i++) buf[nn++] = s0[i];
        buf[nn] = 0; izl_vstr(out, buf); return 1;
    }
    case F_REPLACE: {
        long st, cnt, l;
        STR(0, s0); NUM(1); NUM(2); STR(3, s1);
        l = (long)strlen(s0); st = (long)x[1]; cnt = (long)x[2];
        if (st < 0 || cnt < 0) break;
        if (st > l) st = l;
        if (st + cnt > l) cnt = l - st;
        nn = 0;
        for (i = 0; i < st && nn < IZL_MAX_STR - 1; i++) buf[nn++] = s0[i];
        for (i = 0; s1[i] && nn < IZL_MAX_STR - 1; i++) buf[nn++] = s1[i];
        for (i = (int)(st + cnt); i < l && nn < IZL_MAX_STR - 1; i++) buf[nn++] = s0[i];
        buf[nn] = 0; izl_vstr(out, buf); return 1;
    }
    /* TRIM: Leerzeichen am Anfang und Ende weg, mehrfache
     * innen zu einem zusammenziehen. "sp" merkt sich ein
     * ausstehendes Leerzeichen, das nur geschrieben wird,
     * wenn noch ein Zeichen folgt. */
    case F_TRIM: {
        int sp = 0;
        STR(0, s0); nn = 0;
        for (i = 0; s0[i]; i++) {
            if (s0[i] == ' ') { sp = nn > 0; continue; }
            if (sp) { buf[nn++] = ' '; sp = 0; }
            buf[nn++] = s0[i];
        }
        buf[nn] = 0; izl_vstr(out, buf); return 1;
    }
    case F_STRING: /* Dezimalzeichen nach "numbers", ohne Tausender */
        NUM(0);
        if (n > 1) NUM(1); else x[1] = -1;
        izl_num_to_str(x[0], buf, (int)x[1], &ip->numloc);
        izl_vstr(out, buf);
        return 1;
    case F_FORMAT: /* neu: im Zahlenformat der Sprachversion */
        NUM(0);
        if (n > 1) NUM(1); else x[1] = -1;
        izl_num_to_str(x[0], buf, (int)x[1], &ip->loc);
        izl_vstr(out, buf);
        return 1;
    /* VALUE macht aus einem Text eine Zahl: erst
     * sprachneutral, dann im Format der Sprachversion, damit
     * auch "1.234,5" in der deutschen Fassung geht. */
    case F_VALUE: {
        double v;
        if (args[0].type == IZL_T_NUM) RET(args[0].num);
        STR(0, s0);
        if (izl_str_to_num(s0, &v, 0) || izl_str_to_num(s0, &v, &ip->loc)) RET(v);
        izl_verr(out, IZL_E_TYPE);
        return 1;
    }
    /* EVAL wertet einen Text als Ausdruck aus. Bei deutschen
     * Zahlen ("numbers local;") darf darin das Komma der
     * Dezimaltrenner sein; dafuer wird ip->evalde nur fuer
     * diesen einen Aufruf gesetzt und danach wieder
     * zurueckgenommen, auch bei verschachteltem EVAL. */
    case F_EVAL: {
        int save = ip->evalde;
        STR(0, s0);
        ip->evalde = (ip->numloc.decimal == ',');
        izl_eval_string(ip, s0, out);
        ip->evalde = save;
        return 1;
    }

    /* Datum und Zeit auf der Kennzahl (1 = 1.1.1900):
     * DATE legt zweistellige Jahre immer ins 20. Jahrhundert
     * (anders als DATEVALUE mit seiner 50er-Grenze) - so tat
     * es die Parse-Library. NOW hat die Uhrzeit im
     * Nachkommateil, TODAY ist derselbe Tag um Mitternacht.
     * WEEKDAY zaehlt 1 = Sonntag bis 7 = Samstag; die Formel
     * nutzt, dass der 1.1.1900 ein Montag war (Kennzahl 1
     * ergibt 2). */
    /* Datum und Zeit */
    case F_DATE: NUM(0); NUM(1); NUM(2);
        if (x[0] < 100) x[0] += 1900;
        RET(izl_date_serial((long)x[0], (int)x[1], (int)x[2]));
    case F_DATEVALUE: { double v; STR(0, s0); if (!parse_date(s0, &v)) break; RET(v); }
    case F_TIMEVALUE: { double v; STR(0, s0); if (!parse_time(s0, &v)) break; RET(v); }
    case F_TIME: NUM(0); NUM(1); NUM(2); RET((x[0] * 3600 + x[1] * 60 + x[2]) / 86400.0);
    case F_NOW: RET(serial_now(ip));
    case F_TODAY: RET(floor(serial_now(ip)));
    case F_DAY: case F_MONTH: case F_YEAR: {
        long y; int m, d;
        NUM(0);
        if (x[0] < 1) break;
        izl_serial_date(x[0], &y, &m, &d);
        RET(fn == F_DAY ? d : (fn == F_MONTH ? m : (double)y));
    }
    case F_WEEKDAY: NUM(0); if (x[0] < 1) break; RET((double)(((long)floor(x[0])) % 7L) + 1.0);
    case F_HOUR: case F_MINUTE: case F_SECOND: {
        int h, m, s;
        NUM(0);
        split_time(x[0], &h, &m, &s);
        RET(fn == F_HOUR ? h : (fn == F_MINUTE ? m : s));
    }
    }
    izl_verr(out, IZL_E_NUM);
    return 1;
#undef NUM
#undef STR
#undef RET
}

/* Huelle um func_call_inner: Holt die drei Textpuffer als einen
 * Heap-Block und gibt ihn bei jedem Rueckweg wieder frei, damit
 * die vielen return-Stellen innen nichts davon wissen muessen. */
int izl_func_call(IzlInterp *ip, int fn, IzlValue *args, int n, IzlValue *out)
{
    char *buffers = (char *)izl_alloc(3 * IZL_MAX_STR);
    int result;
    if (!buffers) { izl_verr(out, IZL_E_GEN); return 0; }
    result = func_call_inner(ip, fn, args, n, out,
                             buffers, buffers + IZL_MAX_STR,
                             buffers + 2 * IZL_MAX_STR);
    izl_mfree(buffers);
    return result;
}
