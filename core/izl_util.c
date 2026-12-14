/*
 * IZL 3 - Hilfsfunktionen: Speicher, Werte, Zahlenformat, Datum
 * Copyright 2026 Johannes Moeller, Apache License 2.0
 */
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "izl_int.h"

const IzlLocale izl_locale_en = { '.', ',', 0 };
const IzlLocale izl_locale_de = { ',', '.', 1 };

void *izl_alloc(unsigned n)
{
    void *p = malloc(n ? n : 1);
    if (p) memset(p, 0, n ? n : 1);
    return p;
}

void izl_mfree(void *p) { if (p) free(p); }

char *izl_strdup(const char *s)
{
    unsigned n = (unsigned)strlen(s);
    char *d;
    if (n >= IZL_MAX_STR) n = IZL_MAX_STR - 1;
    d = (char *)izl_alloc(n + 1);
    if (d) { memcpy(d, s, n); d[n] = 0; }
    return d;
}

static int lowc(int c)
{
    if (c >= 'A' && c <= 'Z') return c + 32;
    return c;
}

int izl_stricmp(const char *a, const char *b)
{
    while (*a && lowc((unsigned char)*a) == lowc((unsigned char)*b)) { a++; b++; }
    return lowc((unsigned char)*a) - lowc((unsigned char)*b);
}

void izl_strlcpy(char *d, const char *s, int max)
{
    int i = 0;
    if (max <= 0) return;
    while (s[i] && i < max - 1) { d[i] = s[i]; i++; }
    d[i] = 0;
}

void izl_value_free(IzlValue *v)
{
    if (v->type == IZL_T_STR && v->str) izl_mfree(v->str);
    v->str = 0;
    v->type = IZL_T_NUM;
    v->num = 0;
    v->err = 0;
}

void izl_vnum(IzlValue *v, double d) { izl_value_free(v); v->type = IZL_T_NUM; v->num = d; }
void izl_vstr(IzlValue *v, const char *s) { izl_value_free(v); v->type = IZL_T_STR; v->str = izl_strdup(s); }
void izl_verr(IzlValue *v, int e) { izl_value_free(v); v->type = IZL_T_ERR; v->err = e; }

void izl_vcopy(IzlValue *d, const IzlValue *s)
{
    if (d == s) return;
    if (s->type == IZL_T_STR) izl_vstr(d, s->str ? s->str : "");
    else if (s->type == IZL_T_ERR) izl_verr(d, s->err);
    else izl_vnum(d, s->num);
}

double izl_floor(double d) { return floor(d); }

/* Potenz: ganzzahlige Exponenten selbst (auch fuer negative Basis) */
double izl_pow(double x, double y)
{
    if (y == floor(y) && y >= -1024.0 && y <= 1024.0) {
        double r = 1.0, b = x;
        long n = (long)(y < 0 ? -y : y);
        while (n > 0) { if (n & 1) r *= b; b *= b; n >>= 1; }
        return y < 0 ? 1.0 / r : r;
    }
    if (x == 0.0) return 0.0;
    return exp(y * IZL_LN(x));
}

double izl_atan2(double y, double x)
{
    const double pi = 3.14159265358979323846;
    if (x > 0) return atan(y / x);
    if (x < 0) return y >= 0 ? atan(y / x) + pi : atan(y / x) - pi;
    if (y > 0) return pi / 2;
    if (y < 0) return -pi / 2;
    return 0.0;
}

double izl_pow10(int n)
{
    double r = 1.0;
    while (n > 0) { r *= 10.0; n--; }
    while (n < 0) { r /= 10.0; n++; }
    return r;
}

/* ---- Zahl -> Text --------------------------------------------------
 * dec >= 0: feste Nachkommastellen, dec < 0: allgemein (bis 14 Stellen).
 * loc == NULL: sprachneutral ('.' und keine Tausender) - so rechnet die
 * Sprache intern, egal wie GEOS eingestellt ist.
 */
static int put_int(char *b, double ipart, char thou)
{
    char tmp[64];
    int n = 0, i, k = 0;
    if (ipart < 1.0) { b[0] = '0'; return 1; }
    while (ipart >= 1.0 && n < 60) {
        double q = floor(ipart / 10.0);
        int dig = (int)(ipart - q * 10.0 + 0.5);
        if (dig > 9) dig = 9;
        if (dig < 0) dig = 0;
        if (thou && n > 0 && (n - k) % 3 == 0) { tmp[n++] = thou; k++; }
        tmp[n++] = (char)('0' + dig);
        ipart = q;
    }
    for (i = 0; i < n; i++) b[i] = tmp[n - 1 - i];
    return n;
}

void izl_num_to_str(double d, char *buf, int dec, const IzlLocale *loc)
{
    char out[128];
    int n = 0, i, general = 0;
    double a, ip, scale, frac;
    char dp = loc ? loc->decimal : '.';
    char th = (loc && dec >= 0) ? loc->thousands : 0;

    if (d != d) { izl_strlcpy(buf, "ERR", 8); return; }
    if (d < 0) { out[n++] = '-'; a = -d; } else a = d;

    if (dec < 0) {
        general = 1;
        if (a != 0.0 && (a >= 1e15 || a < 1e-9)) {
            /* wissenschaftlich */
            int e = 0; double m = a;
            while (m >= 10.0) { m /= 10.0; e++; }
            while (m < 1.0) { m *= 10.0; e--; }
            izl_num_to_str(d < 0 ? -m : m, buf, -1, loc);
            n = (int)strlen(buf);
            buf[n++] = 'E';
            buf[n++] = e < 0 ? '-' : '+';
            if (e < 0) e = -e;
            if (e >= 100) buf[n++] = (char)('0' + e / 100);
            buf[n++] = (char)('0' + (e / 10) % 10);
            buf[n++] = (char)('0' + e % 10);
            buf[n] = 0;
            return;
        }
        ip = floor(a);
        {
            int digs = 0; double t = ip;
            while (t >= 1.0) { t /= 10.0; digs++; }
            dec = 14 - digs;
            if (dec < 0) dec = 0;
            if (dec > 12) dec = 12;
        }
    }
    if (dec > 15) dec = 15;
    ip = floor(a);
    scale = izl_pow10(dec);
    frac = floor((a - ip) * scale + 0.5);
    if (frac >= scale) { ip += 1.0; frac -= scale; }
    n += put_int(out + n, ip, th);
    if (dec > 0) {
        char fd[20];
        int j;
        for (j = dec - 1; j >= 0; j--) {
            double q = floor(frac / 10.0);
            fd[j] = (char)('0' + (int)(frac - q * 10.0 + 0.5));
            frac = q;
        }
        if (general) {
            while (dec > 0 && fd[dec - 1] == '0') dec--;
        }
        if (dec > 0) {
            out[n++] = dp;
            for (j = 0; j < dec; j++) out[n++] = fd[j];
        }
    }
    out[n] = 0;
    if (out[0] == '-' && out[1] == '0' && out[2] == 0) { out[0] = '0'; out[1] = 0; }
    for (i = 0; i <= n; i++) buf[i] = out[i];
}

/* ---- Text -> Zahl --------------------------------------------------
 * loc == NULL: streng sprachneutral (wie im Quelltext).
 * loc gesetzt: nachsichtig fuer Benutzereingaben. Deutsch: "1.234,5"
 * und auch "1234.5"; Englisch: "1,234.5".
 */
int izl_str_to_num(const char *s, double *out, const IzlLocale *loc)
{
    char tmp[128];
    int n = 0, i, neg = 0, seen = 0, dots = 0, commas = 0;
    double v = 0.0, f;
    char dec = '.';

    while (*s == ' ' || *s == '\t') s++;
    for (i = 0; s[i] && n < 120; i++) tmp[n++] = s[i];
    while (n > 0 && (tmp[n - 1] == ' ' || tmp[n - 1] == '\t' || tmp[n - 1] == '\r' || tmp[n - 1] == '\n')) n--;
    tmp[n] = 0;
    if (loc) {
        for (i = 0; i < n; i++) { if (tmp[i] == '.') dots++; if (tmp[i] == ',') commas++; }
        if (loc->decimal == ',') {
            if (commas == 1) dec = ',';       /* 1.234,5 */
            else if (commas == 0 && dots <= 1) dec = '.';  /* 3.5 */
            else dec = ',';
        } else dec = '.';
    }
    i = 0;
    if (tmp[i] == '+' || tmp[i] == '-') { neg = tmp[i] == '-'; i++; }
    for (; tmp[i]; i++) {
        char c = tmp[i];
        if (c >= '0' && c <= '9') { v = v * 10.0 + (c - '0'); seen = 1; }
        else if (loc && c != dec && (c == '.' || c == ',' || c == ' ')) continue;
        else break;
    }
    if (tmp[i] == dec) {
        i++; f = 0.1;
        for (; tmp[i] >= '0' && tmp[i] <= '9'; i++) { v += (tmp[i] - '0') * f; f /= 10.0; seen = 1; }
    }
    if (seen && (tmp[i] == 'e' || tmp[i] == 'E')) {
        int es = 0, e = 0, j = i + 1;
        if (tmp[j] == '+' || tmp[j] == '-') { es = tmp[j] == '-'; j++; }
        if (tmp[j] >= '0' && tmp[j] <= '9') {
            while (tmp[j] >= '0' && tmp[j] <= '9') { e = e * 10 + (tmp[j] - '0'); j++; }
            v *= izl_pow10(es ? -e : e);
            i = j;
        }
    }
    if (!seen || tmp[i] != 0) return 0;
    *out = neg ? -v : v;
    return 1;
}

/* Wert in Zahl (fuer Rechenoperationen) */
int izl_tonum(IzlInterp *ip, const IzlValue *v, double *d)
{
    if (v->type == IZL_T_NUM) { *d = v->num; return 1; }
    if (v->type == IZL_T_STR) {
        if (!v->str || !v->str[0]) { *d = 0; return 1; }
        if (izl_str_to_num(v->str, d, 0)) return 1;
        /* deutsche Zahlen wie "3,5" im Modus "numbers local" */
        if (ip && ip->numloc.decimal == ',') return izl_str_to_num(v->str, d, &ip->numloc);
        return 0;
    }
    return 0;
}

/* Wert in Text, sprachneutral */
void izl_tostr(IzlInterp *ip, const IzlValue *v, char *buf, int max)
{
    char tmp[128];
    if (v->type == IZL_T_STR) { izl_strlcpy(buf, v->str ? v->str : "", max); return; }
    if (v->type == IZL_T_ERR) { izl_strlcpy(buf, "ERR", max); return; }
    izl_num_to_str(v->num, tmp, -1, ip ? &ip->numloc : 0);
    izl_strlcpy(buf, tmp, max);
}

void izl_msg(IzlInterp *ip, int level, const char *text)
{
    if (ip->be.message) ip->be.message(ip->be.user, level, text);
}

/* einfache Formatierung: %s (a) und %d (n) */
void izl_err(IzlInterp *ip, const char *fmt, const char *a, long n)
{
    char buf[300], num[24];
    int o = 0;
    const char *f = fmt;
    if (ip->line > 0) {
        izl_num_to_str((double)ip->line, num, 0, 0);
        izl_strlcpy(buf, ip->loc.german ? "Zeile " : "Line ", 20);
        o = (int)strlen(buf);
        izl_strlcpy(buf + o, num, 20); o = (int)strlen(buf);
        buf[o++] = ':'; buf[o++] = ' ';
    }
    while (*f && o < 280) {
        if (f[0] == '%' && f[1] == 's') {
            const char *s = a ? a : "";
            while (*s && o < 280) buf[o++] = *s++;
            f += 2;
        } else if (f[0] == '%' && f[1] == 'd') {
            const char *s;
            izl_num_to_str((double)n, num, 0, 0);
            s = num;
            while (*s && o < 280) buf[o++] = *s++;
            f += 2;
        } else buf[o++] = *f++;
    }
    buf[o] = 0;
    ip->haserr = 1;
    izl_strlcpy(ip->lasterr, buf, sizeof ip->lasterr);
    izl_msg(ip, 1, buf);
}

/* ---- Datum: GEOS-Kennzahl, 1 = 1.1.1900 ----------------------------- */
static long days_from_civil(long y, int m, int d)
{
    long era, yoe, doy, doe;
    y -= m <= 2;
    era = (y >= 0 ? y : y - 399) / 400;
    yoe = y - era * 400;
    doy = (153L * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097L + doe - 719468L;   /* Tage seit 1.1.1970 */
}

double izl_date_serial(long y, int m, int d)
{
    /* Monat ausserhalb 1..12 auf Jahr umlegen */
    while (m > 12) { m -= 12; y++; }
    while (m < 1) { m += 12; y--; }
    return (double)(days_from_civil(y, m, d) - days_from_civil(1900, 1, 1) + 1);
}

void izl_serial_date(double s, long *y, int *m, int *d)
{
    long z = (long)floor(s) - 1 + days_from_civil(1900, 1, 1) + 719468L;
    long era = (z >= 0 ? z : z - 146096L) / 146097L;
    long doe = z - era * 146097L;
    long yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    long yy = yoe + era * 400;
    long doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    long mp = (5 * doy + 2) / 153;
    int dd = (int)(doy - (153 * mp + 2) / 5 + 1);
    int mm = (int)(mp < 10 ? mp + 3 : mp - 9);
    *y = yy + (mm <= 2);
    *m = mm;
    *d = dd;
}

#ifdef __GEOS__
/* ---------------------------------------------------------------------
   Mathematik ueber den Gleitkomma-Stapel der GEOS-Math-Bibliothek
   (siehe izl_int.h). Jede Funktion legt die Zahl auf den Stapel, ruft
   die Routine auf und holt das Ergebnis wieder herunter.
   --------------------------------------------------------------------- */
#define IZL_GM1(name, op) \
double name(double x) { FloatIEEE64ToGeos80(&x); op(); FloatGeos80ToIEEE64(&x); return x; }

IZL_GM1(izl_gm_floor, FloatInt)
IZL_GM1(izl_gm_sqrt,  FloatSqrt)
IZL_GM1(izl_gm_ln,    FloatLn)
IZL_GM1(izl_gm_log10, FloatLog)
IZL_GM1(izl_gm_exp,   FloatExp)
IZL_GM1(izl_gm_sin,   FloatSin)
IZL_GM1(izl_gm_cos,   FloatCos)
IZL_GM1(izl_gm_tan,   FloatTan)
IZL_GM1(izl_gm_atan,  FloatArcTan)
IZL_GM1(izl_gm_asin,  FloatArcSin)
IZL_GM1(izl_gm_acos,  FloatArcCos)

double izl_gm_fabs(double x)
{
    return x < 0 ? -x : x;
}

double izl_gm_fmod(double x, double y)
{
    FloatIEEE64ToGeos80(&x);
    FloatIEEE64ToGeos80(&y);
    FloatMod();
    FloatGeos80ToIEEE64(&x);
    return x;
}
#endif
