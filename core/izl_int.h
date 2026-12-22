/*
 * IZL 3 - interne Strukturen des Kerns
 * Copyright 2026 Johannes Moeller, Apache License 2.0
 */
#ifndef IZL_INT_H
#define IZL_INT_H

#include "izl.h"

/* ---- Symbole ---- */
enum { S_NONE = 0, S_VAR, S_ARR, S_OBJ, S_FUNC };

typedef struct {
    char      name[IZL_MAX_NAME + 1];
    int       kind;
    int       vtype;        /* IZL_T_NUM / IZL_T_STR (deklarierter Typ) */
    IzlValue  val;          /* S_VAR */
    int       count;        /* S_ARR: Zellen, S_OBJ: Feldgroesse (0 = einzeln) */
    int       isbyte;       /* S_ARR: Bytefeld ($...) */
    IzlValue *arr;          /* S_ARR (nicht Bytefeld) */
    unsigned char *bytes;   /* S_ARR Bytefeld */
    int       first;        /* S_OBJ: erste Objektinstanz */
    int       objtype;      /* S_OBJ */
    int       fstart;       /* S_FUNC: erste Anweisung, -1 = noch nicht definiert */
} Sym;

/* ---- Ausdruecke ---- */
enum {
    N_NUM = 1, N_STR, N_VAR, N_IDX, N_CALL, N_NEG, N_PCT, N_BIN, N_BVAR
};
/* eingebaute Variablen */
enum { BV_INVOKER = 1, BV_INVOKERSUB, BV_BYTESREAD, BV_ERRORCODE, BV_CURDIR };
/* Binaeroperatoren */
enum {
    OP_ADD = 1, OP_SUB, OP_MUL, OP_DIV, OP_MOD, OP_POW, OP_CAT,
    OP_EQ, OP_NE, OP_LT, OP_GT, OP_LE, OP_GE
};

typedef struct {
    unsigned char kind;
    unsigned char op;
    short a, b;       /* Kinder / erstes Argument */
    short next;       /* naechstes Argument in Liste */
    short sym;        /* Symbol, Funktionsnummer oder BV_... */
    double num;
    char  *str;
} Node;

/* ---- Anweisungen ---- */
enum {
    ST_NOP = 0, ST_ASSIGN, ST_IF, ST_ELSE, ST_ENDIF, ST_WHILE, ST_ENDWHILE,
    ST_CALL, ST_GET, ST_PUT, ST_APPEND, ST_HIDE, ST_SHOW, ST_SET, ST_DRAW,
    ST_FILL, ST_MOVE, ST_TIMER, ST_PLAY, ST_OPEN, ST_CLOSE, ST_SEEK,
    ST_COPY, ST_RENAME, ST_DELETE, ST_SETDIR, ST_RETURN
};

/* Objektverweis in Anweisungen: sym (oder REF_INVOKER) und Indexausdruck */
#define REF_INVOKER (-2)

typedef struct {
    unsigned char kind;
    unsigned char sub;   /* Attribut, Form, seek-Richtung ... */
    short line;
    short sym;           /* Ziel-/Objektsymbol */
    short idx;           /* Indexausdruck oder -1 */
    short e1, e2, e3;    /* Ausdruecke oder -1 */
    short jump;
} Stmt;

#ifndef IZL_ARGMAX
#define IZL_ARGMAX 256
#endif
#ifndef IZL_MAX_STEPS
#define IZL_MAX_STEPS 500000L   /* je Ereignis, schuetzt vor Endlosschleifen */
#endif

/* Mathematik: unter FreeGEOS ist log() der Zehnerlogarithmus (FloatLog),
   der natuerliche heisst dort ln(). */
#ifdef __GEOS__
/* Unter FreeGEOS NICHT floor(), sqrt(), ln() ... aus watcomc.geo benutzen:
   Diese Eintraege kamen erst im Mai 2026 hinzu, ohne dass sich die
   Versionsnummer der Bibliothek aenderte. Auf aelteren Systemen springt
   der Aufruf ins Leere (KR-01/03/06/07). Stattdessen rufen wir die
   Gleitkomma-Routinen der Math-Bibliothek direkt ueber deren Stapel auf;
   die gibt es seit GEOS 2.0. */
#include <math.h>
double izl_gm_floor(double x);
double izl_gm_fabs(double x);
double izl_gm_sqrt(double x);
double izl_gm_ln(double x);
double izl_gm_log10(double x);
double izl_gm_exp(double x);
double izl_gm_sin(double x);
double izl_gm_cos(double x);
double izl_gm_tan(double x);
double izl_gm_atan(double x);
double izl_gm_asin(double x);
double izl_gm_acos(double x);
double izl_gm_fmod(double x, double y);
#define floor(x)   izl_gm_floor(x)
#define fabs(x)    izl_gm_fabs(x)
#define sqrt(x)    izl_gm_sqrt(x)
#define exp(x)     izl_gm_exp(x)
#define sin(x)     izl_gm_sin(x)
#define cos(x)     izl_gm_cos(x)
#define tan(x)     izl_gm_tan(x)
#define atan(x)    izl_gm_atan(x)
#define asin(x)    izl_gm_asin(x)
#define acos(x)    izl_gm_acos(x)
#define fmod(x, y) izl_gm_fmod(x, y)
#define IZL_LN(x)    izl_gm_ln(x)
#define IZL_LOG10(x) izl_gm_log10(x)
#else
#define IZL_LN(x)    log(x)
#define IZL_LOG10(x) log10(x)
#endif
double  izl_pow(double x, double y);
double  izl_atan2(double y, double x);

struct IzlInterp {
    IzlBackend be;
    IzlLocale  loc;
    /* Tabellen einzeln angelegt: unter 16 Bit muss jede unter 64 KB bleiben */
    Sym    *syms;
    int     nsyms;
    IzlObject *objs;
    int     nobjs;
    Node   *nodes;
    int     nnodes;
    Stmt   *stmts;
    int     nstmts;
    long    steps;          /* Anweisungen bis zum Abbruch (Endlosschleife) */

    /* Laden */
    const char *src;
    const char *p;
    int     line;
    int     section;        /* 0 oben, 1 variables, 2 Objekt, 3 Funktion */
    int     curobj;         /* Symbol des Objekts in Definition */
    int     curfunc;
    int     cstack[64];     /* offene if/else/while */
    int     csp;
    char    progname[80];

    /* Laufzeit */
    int     invoker;        /* Objektinstanz oder -1 */
    double  bytesread;
    double  errorcode;
    char    curdir[256];
    int     depth;
    /* Zwei Arbeits-Puffer auf dem Heap statt auf dem Stapel: exec()
     * laeuft bei jedem call eine Ebene tiefer, und grosse lokale
     * Puffer in exec() wuerden sich pro Ebene auf dem kleinen
     * GEOS-Thread-Stapel (16 KB) aufsummieren. Bei der erlaubten
     * Tiefe von 24 sprengte das den Stapel (KR-05 bei endloser
     * Rekursion, statt der Fehlermeldung "call zu tief"). Die
     * Puffer werden nur innerhalb einer Anweisung benutzt und nie
     * ueber einen call hinweg gehalten, darum darf sich jede Ebene
     * dieselben zwei Puffer teilen. Groesse: max(IZL_MAX_STR, 260). */
    char   *scratch1;
    char   *scratch2;
    int     trace;
    int     stopped;
    int     haserr;
    char    lasterr[300];
    unsigned long rnd;
    int     evalerr;        /* Fehler in laufender Auswertung */
    /* Zahlen als Text: "numbers local;" (Vorgabe) nimmt das Zahlenformat
       der Sprachversion, "numbers neutral;" immer "." wie IZL 2.0 unter
       amerikanisch eingestelltem GEOS */
    IzlLocale numloc;
    int     evalde;         /* EVAL-Text im deutschen Format (";" und ",") */
};

#ifdef IZL_DEBUG
void IzlDbg(const char *t);
#define IZLDBG(t) IzlDbg(t)
#else
#define IZLDBG(t)
#endif

/* izl_util.c */
void   *izl_alloc(unsigned n);
void    izl_mfree(void *p);
char   *izl_strdup(const char *s);
int     izl_stricmp(const char *a, const char *b);
void    izl_strlcpy(char *d, const char *s, int max);
void    izl_vnum(IzlValue *v, double d);
void    izl_vstr(IzlValue *v, const char *s);
void    izl_verr(IzlValue *v, int e);
void    izl_vcopy(IzlValue *d, const IzlValue *s);
int     izl_tonum(IzlInterp *ip, const IzlValue *v, double *d);
void    izl_tostr(IzlInterp *ip, const IzlValue *v, char *buf, int max);
void    izl_err(IzlInterp *ip, const char *fmt, const char *a, long n);
void    izl_msg(IzlInterp *ip, int level, const char *text);
double  izl_floor(double d);
double  izl_pow10(int n);

/* izl_func.c */
int     izl_func_lookup(const char *name);
const char *izl_func_name(int fn);
int     izl_func_expands(int fn);
int     izl_func_call(IzlInterp *ip, int fn, IzlValue *args, int n, IzlValue *out);

/* izl_expr.c */
int     izl_parse_expr(IzlInterp *ip);   /* liest ab ip->p, liefert Knoten */
int     izl_eval(IzlInterp *ip, int node, IzlValue *out);
void    izl_skip_ws(IzlInterp *ip);
int     izl_read_name(IzlInterp *ip, char *buf);
int     izl_sym_find(IzlInterp *ip, const char *name);
int     izl_sym_find_kind(IzlInterp *ip, const char *name, int kind);
int     izl_bvar_lookup(const char *name);

/* Datum */
double  izl_date_serial(long y, int m, int d);
void    izl_serial_date(double s, long *y, int *m, int *d);

#endif
