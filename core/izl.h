/*
 * IZL 3 - portabler Interpreterkern fuer die Skriptsprache IZL
 * (urspruenglich IZL 2.0 von Feras Information Technologies, 1995).
 *
 * Neuimplementierung ohne Originalquelltext. Der Kern ist reines C89,
 * kennt kein GEOS und spricht die Oberflaeche nur ueber IzlBackend an.
 * So laesst er sich unter Linux testen und spaeter mit Open Watcom C/16
 * in eine GeoWorks-1.x-Anwendung einbauen.
 *
 * Copyright 2026 Johannes Moeller
 * Licensed under the Apache License, Version 2.0
 */
#ifndef IZL_H
#define IZL_H

/* ---- Grenzen (fuer 16 Bit klein halten, auf dem Host egal) ---------- */
#ifndef IZL_MAX_NAME
#define IZL_MAX_NAME     32    /* Original: 10 Zeichen */
#endif
#ifndef IZL_MAX_STR
#define IZL_MAX_STR      1025  /* laengste Zeichenkette: 1024 Zeichen + Nullbyte (3.7) */
#endif
#ifndef IZL_MAX_SYMS
#define IZL_MAX_SYMS     600
#endif
#ifndef IZL_MAX_OBJS
#define IZL_MAX_OBJS     800   /* Objektinstanzen (Felder ausgerollt) */
#endif
#ifndef IZL_MAX_NODES
#define IZL_MAX_NODES    8000  /* Ausdrucksknoten */
#endif
#ifndef IZL_MAX_STMTS
#define IZL_MAX_STMTS    4000
#endif
#ifndef IZL_MAX_CALLDEPTH
#define IZL_MAX_CALLDEPTH 32
#endif

/* ---- Werte ---------------------------------------------------------- */
enum { IZL_T_NUM = 0, IZL_T_STR = 1, IZL_T_ERR = 2 };

typedef struct {
    int    type;
    double num;
    char  *str;      /* bei IZL_T_STR: eigener Speicher (izl_strdup) */
    int    err;      /* bei IZL_T_ERR: Fehlercode IZL_E_... */
} IzlValue;

/* Auswertungsfehler (Texte wie in der GEOS-Parse-Library) */
enum {
    IZL_E_NONE = 0, IZL_E_GEN, IZL_E_DIV0, IZL_E_TYPE, IZL_E_ARGS,
    IZL_E_RANGE, IZL_E_NAME, IZL_E_NUM
};

/* ---- Objekttypen ---------------------------------------------------- */
enum {
    IZL_O_NONE = 0, IZL_O_FRAME, IZL_O_BUTTON, IZL_O_LABEL, IZL_O_TEXT,
    IZL_O_VALUE, IZL_O_MENUITEM, IZL_O_GRAPHIC, IZL_O_FILE, IZL_O_FILESEL
};

/* Layout-Flags (horizontal, box, ...) */
#define IZL_F_HORIZ    0x0001
#define IZL_F_VERT     0x0002
#define IZL_F_BOX      0x0004
#define IZL_F_CENTER_H 0x0008
#define IZL_F_CENTER_V 0x0010
#define IZL_F_TOP      0x0020
#define IZL_F_BOTTOM   0x0040
#define IZL_F_LEFT     0x0080
#define IZL_F_RIGHT    0x0100
#define IZL_F_HIDDEN   0x0200
#define IZL_F_POS      0x0400
#define IZL_F_SINGLE   0x0800  /* single_line: einzeiliges Textfeld, ENTER loest invokes aus (3.7) */

typedef struct {
    int   sym;          /* Symbol (Name) */
    int   index;        /* Index in Objektfeld, sonst -1 */
    int   type;         /* IZL_O_... */
    int   parent;       /* Objektinstanz oder -1 (Hauptfenster/Menue) */
    unsigned flags;
    int   wrap;
    int   x, y;         /* position */
    int   cw, ch;       /* char_size */
    int   pw, ph;       /* pixel_size */
    int   invokes;      /* Funktionssymbol oder -1 */
    int   visible;      /* aktuell sichtbar (eigener Zustand) */
    IzlValue content;   /* angezeigter Inhalt */
    /* Grafik */
    int   penx, peny, penw;
    int   pencolor, fillcolor;
    /* Datei */
    void *fh;           /* vom Backend */
    void *ui;           /* Handle des Backends */
} IzlObject;

typedef struct IzlInterp IzlInterp;

/* ---- Backend: alles, was GEOS (oder der Host) tun muss -------------- */
typedef struct {
    void *user;
    /* Meldung fuer Status/Fehler. level: 0 Info, 1 Fehler, 2 Trace */
    void (*message)(void *user, int level, const char *text);
    /* Oberflaeche */
    void (*create)(void *user, IzlInterp *ip, int obj);
    void (*update)(void *user, IzlInterp *ip, int obj);  /* Inhalt neu */
    void (*visible)(void *user, IzlInterp *ip, int obj, int on);
    void (*moveobj)(void *user, IzlInterp *ip, int obj);
    int  (*readobj)(void *user, IzlInterp *ip, int obj, char *buf, int max);
    /* Grafik: shape 0 Linie, 1 Rechteck, 2 Ellipse; filled */
    void (*draw)(void *user, IzlInterp *ip, int obj, int shape, int filled,
                 int x, int y, int w, int h);
    /* Zeit und Klang */
    void (*timer)(void *user, IzlInterp *ip, int obj, long ticks);
    void (*play)(void *user, const char *what, int system_sound);
    /* Dateien: Rueckgabe 0 = ok, sonst GEOS-Fehlercode */
    void *(*fopen_)(void *user, const char *name, int *err);
    void (*fclose_)(void *user, void *fh);
    long (*fread_)(void *user, void *fh, void *buf, long n);
    long (*fwrite_)(void *user, void *fh, const void *buf, long n);
    int  (*fseek_)(void *user, void *fh, long off, int whence);
    int  (*fcopy)(void *user, const char *from, const char *to);
    int  (*frename)(void *user, const char *from, const char *to);
    int  (*fdelete)(void *user, const char *name);
    int  (*setdir)(void *user, const char *dir, char *out, int max);
    /* Datum/Zeit: Sekunden seit 1.1.1900 0:00 Ortszeit */
    double (*now)(void *user);
} IzlBackend;

/* ---- Zahlenformat (Kern unabhaengig von GEOS-Einstellungen) --------- */
typedef struct {
    char decimal;    /* '.' oder ',' fuer Anzeige */
    char thousands;  /* 0 = keine */
    int  german;     /* deutsche Meldungen */
} IzlLocale;

extern const IzlLocale izl_locale_en;
extern const IzlLocale izl_locale_de;

/* ---- API ------------------------------------------------------------ */
IzlInterp *izl_new(const IzlBackend *be, const IzlLocale *loc);
void       izl_free(IzlInterp *ip);

/* Quelltext laden (ein Puffer, nullterminiert). 0 = ok */
int  izl_load(IzlInterp *ip, const char *src, const char *name);
/* startup ausfuehren (nach izl_load) */
int  izl_start(IzlInterp *ip);
/* Benutzerereignis: Objektinstanz wurde ausgeloest */
int  izl_invoke(IzlInterp *ip, int obj);
/* Zeitgeber eines Objekts abgelaufen */
int  izl_timer_fired(IzlInterp *ip, int obj);
void izl_set_trace(IzlInterp *ip, int on);
void izl_stop(IzlInterp *ip);

/* Abfragen fuer Backends */
int          izl_obj_count(IzlInterp *ip);
IzlObject   *izl_obj(IzlInterp *ip, int obj);
const char  *izl_obj_name(IzlInterp *ip, int obj);   /* "btn[3]" */
int          izl_find_obj(IzlInterp *ip, const char *name, int index);
/* Anzeigetext eines Objekts (Zahlen im Gebietsschema) */
void         izl_obj_text(IzlInterp *ip, int obj, char *buf, int max);
int          izl_has_error(IzlInterp *ip);
const char  *izl_last_error(IzlInterp *ip);

/* Alte Token-Dateien (.IZT): Erkennung am Inhalt, Rueckuebersetzung
 * in Quelltext (danach izl_load) und Schreiben aus einem geladenen
 * Programm. Ergebnispuffer mit izl_izt_free freigeben. */
int   izl_izt_is(const unsigned char *d, long len);
char *izl_izt_decompile(const unsigned char *d, long len, int german,
                        char *err, int errmax);
int   izl_izt_write(IzlInterp *ip, unsigned char **out, long *outlen,
                    char *err, int errmax);
void  izl_izt_free(void *p);

/* Hilfen, auch fuer Tests */
int  izl_eval_string(IzlInterp *ip, const char *expr, IzlValue *out);
void izl_value_free(IzlValue *v);
void izl_num_to_str(double d, char *buf, int dec, const IzlLocale *loc);
int  izl_str_to_num(const char *s, double *out, const IzlLocale *loc);
const char *izl_var_dump(IzlInterp *ip, const char *name, char *buf, int max);

#endif
