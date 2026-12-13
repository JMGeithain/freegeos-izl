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

#define IZL_ARGMAX 256

struct IzlInterp {
    IzlBackend be;
    IzlLocale  loc;
    Sym     syms[IZL_MAX_SYMS];
    int     nsyms;
    IzlObject objs[IZL_MAX_OBJS];
    int     nobjs;
    Node    nodes[IZL_MAX_NODES];
    int     nnodes;
    Stmt    stmts[IZL_MAX_STMTS];
    int     nstmts;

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
