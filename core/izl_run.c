/*
 * IZL 3 - Laden der Programme und Ausfuehren der Funktionen
 *
 * Ein IZL-Programm besteht aus drei Arten von Abschnitten:
 *   variables; ... end;            Variablen
 *   <objekttyp> name {,eltern}; ... end;   Objekte
 *   function name; ... end;        Funktionen (Ereignisbehandlung)
 * Jede Anweisung endet mit ";", Kommentare beginnen mit "#".
 *
 * Copyright 2026 Johannes Moeller, Apache License 2.0
 */
/*
 * So haengt diese Datei zusammen:
 * izl_load liest ein Programm Abschnitt fuer Abschnitt
 * (variables, Objekte, Funktionen) und uebersetzt es dabei in
 * drei Vorraete: Symbole (Namen), Objektinstanzen und
 * Anweisungen (Stmt). Ausdruecke werden von izl_expr.c in
 * Knotenbaeume uebersetzt, auf die Anweisungen nur verweisen.
 * Ausgefuehrt wird spaeter in exec(): eine Schleife ueber die
 * Anweisungen, Spruenge fuer if/while stehen schon fertig in
 * den Anweisungen. Alles Sichtbare (Fenster, Zeichnen, Dateien,
 * Ton) macht das Backend ueber Rueckrufe; der Kern selbst
 * kennt nur Zahlen, Texte und Objekte als Daten.
 * Oeffentliche Schnittstelle ist izl.h, interne Daten stehen
 * in izl_int.h.
 */
#include <string.h>
#include <math.h>
#include "izl_int.h"

#define DE (ip->loc.german)

/* Schluesselwoerter der Objektarten; die Stellung in der Liste
 * ist zugleich die Typnummer (IZL_O_... in izl.h), darum steht
 * vorne ein leerer Eintrag. Darunter die Farbnamen in der
 * Reihenfolge der GEOS-Farbpalette (Index = Farbnummer) und
 * die eingebauten Klaenge fuer play. */
static const char *objkw[] = { "", "frame", "button", "label", "text", "value",
                               "menu_item", "graphic", "file", "filesel", 0 };
static const char *colornames[] = { "black", "blue", "green", "cyan", "red",
    "violet", "brown", "light_gray", "dark_gray", "light_blue", "light_green",
    "light_cyan", "light_red", "light_violet", "yellow", "white", 0 };
static const char *soundnames[] = { "error", "warning", "notify", "no_input",
                                    "key_click", "alarm", 0 };

/* Wort in einer null-terminierten Tabelle suchen, ohne
 * Ruecksicht auf Gross-/Kleinschreibung; -1 = nicht gefunden. */
static int kw_index(const char **tab, const char *w)
{
    int i;
    for (i = 0; tab[i]; i++) if (!izl_stricmp(tab[i], w)) return i;
    return -1;
}

/* Farbe aus Text (Name oder Zahl 0..15); unbekannt -> schwarz */
static int color_of(IzlInterp *ip, IzlValue *v)
{
    char s[64];
    int c;
    double d;
    if (v->type == IZL_T_NUM) { c = (int)v->num; return c >= 0 && c < 16 ? c : 0; }
    izl_tostr(ip, v, s, sizeof s);
    c = kw_index(colornames, s);
    if (c >= 0) return c;
    if (!izl_stricmp(s, "grey") || !izl_stricmp(s, "gray")) return 7;
    if (!izl_stricmp(s, "light_grey")) return 7;
    if (!izl_stricmp(s, "dark_grey")) return 8;
    if (izl_str_to_num(s, &d, 0)) return ((int)d) & 15;
    return 0;
}

/* ===================================================================== */
/*  Symbole                                                              */
/* ===================================================================== */

/* Neues Symbol in den Vorrat legen. Ein Symbol ist ein Name
 * mit Art (Variable, Feld, Objekt, Funktion); was es sonst
 * noch traegt, haengt von der Art ab (siehe Sym in izl_int.h).
 * fstart startet auf -1: Eine Funktion darf schon aufgerufen
 * werden, bevor ihre Definition gelesen ist (Vorwaertsverweis),
 * erst am Ladeende wird geprueft, ob sie wirklich existiert. */
static int new_sym(IzlInterp *ip, const char *name, int kind)
{
    Sym *s;
    if (ip->nsyms >= IZL_MAX_SYMS) {
        izl_err(ip, DE ? "Zu viele Namen" : "Too many variables", 0, 0);
        return -1;
    }
    s = &ip->syms[ip->nsyms];
    memset(s, 0, sizeof *s);
    izl_strlcpy(s->name, name, sizeof s->name);
    s->kind = kind;
    s->fstart = -1;
    return ip->nsyms++;
}

/* Funktionssymbol holen oder anlegen - fuer Definition,
 * invokes und call gleichermassen, damit alle drei denselben
 * Eintrag treffen, egal in welcher Reihenfolge sie kommen. */
static int func_sym(IzlInterp *ip, const char *name)
{
    int s = izl_sym_find_kind(ip, name, S_FUNC);
    if (s < 0) s = new_sym(ip, name, S_FUNC);
    return s;
}

/* ===================================================================== */
/*  Hilfen zum Lesen                                                     */
/* ===================================================================== */

/* Lesehilfen: at_end/peek schauen nur hin, expect verbraucht
 * das Zeichen und meldet sonst einen Ladefehler mit der
 * passenden Meldung (fehlendes ";" ist der haeufigste Fall). */
static int at_end(IzlInterp *ip) { izl_skip_ws(ip); return *ip->p == 0; }

static int expect(IzlInterp *ip, char c)
{
    izl_skip_ws(ip);
    if (*ip->p == c) { ip->p++; return 1; }
    if (c == ';')
        izl_err(ip, DE ? "\";\" fehlt am Ende der Anweisung" : "Statement ended improperly.", 0, 0);
    else if (c == ',')
        izl_err(ip, DE ? "Komma fehlt." : "Missing comma.", 0, 0);
    else {
        char t[2]; t[0] = c; t[1] = 0;
        izl_err(ip, DE ? "\"%s\" erwartet" : "\"%s\" expected", t, 0);
    }
    return 0;
}

static int peek(IzlInterp *ip, char c) { izl_skip_ws(ip); return *ip->p == c; }

/* konstanten Ausdruck beim Laden auswerten */
/* Ausdruck schon beim Laden auswerten, fuer Anfangswerte und
 * Objektangaben wie display oder position. Variablen koennen
 * darin vorkommen, wenn sie vorher definiert wurden; ein
 * Fehlerwert oder eine schon gemeldete Meldung macht die
 * ganze Definition ungueltig. */
static int load_eval(IzlInterp *ip, IzlValue *v)
{
    int n = izl_parse_expr(ip);
    if (n < 0) return 0;
    izl_eval(ip, n, v);
    if (v->type == IZL_T_ERR) {
        izl_err(ip, DE ? "Fehler beim Auswerten des Ausdrucks" : "Error in expression eval", 0, 0);
        return 0;
    }
    return !ip->haserr;
}

/* Wie load_eval, aber das Ergebnis muss eine Zahl sein und
 * wird auf die naechste ganze Zahl gerundet (Groessen und
 * Positionen sind ganzzahlig). */
static int load_int(IzlInterp *ip, int *out)
{
    IzlValue v;
    double d;
    memset(&v, 0, sizeof v);
    if (!load_eval(ip, &v)) { izl_value_free(&v); return 0; }
    if (!izl_tonum(ip, &v, &d)) {
        izl_value_free(&v);
        izl_err(ip, DE ? "Zahl erwartet" : "Type mismatch", 0, 0);
        return 0;
    }
    izl_value_free(&v);
    *out = (int)floor(d + 0.5);
    return 1;
}

/* Anweisung leer anlegen: Alle Verweise stehen auf -1
 * ("nicht vorhanden"), damit jede Anweisungsart nur die
 * Felder fuellen muss, die sie braucht. Welche Felder das
 * sind, steht bei den einzelnen Faellen in func_statement
 * und exec. */
static void stmt_init(Stmt *st)
{
    memset(st, 0, sizeof *st);
    st->sym = st->idx = st->e1 = st->e2 = st->e3 = st->jump = -1;
}

/* Naechste Anweisung aus dem Vorrat holen. Die Quellzeile wird
 * mitgespeichert, damit Fehlermeldungen und Trace spaeter die
 * richtige Zeile nennen, obwohl der Quelltext dann nicht mehr
 * gelesen wird. */
static int new_stmt(IzlInterp *ip, int kind)
{
    Stmt *st;
    if (ip->nstmts >= IZL_MAX_STMTS) {
        izl_err(ip, DE ? "Programm zu gro\247" : "Error on stmt alloc", 0, 0);
        return -1;
    }
    st = &ip->stmts[ip->nstmts];
    stmt_init(st);
    st->kind = (unsigned char)kind;
    st->line = (short)ip->line;
    return ip->nstmts++;
}

/* ===================================================================== */
/*  Interne Variablen                                                    */
/* ===================================================================== */

/* Welche internen Variablen darf ein Programm beschreiben?
 * bytesread und error_code sind Statuswerte, die alte Programme
 * vorbesetzen bzw. zuruecksetzen: Die IZL-2.0-Demo setzt z. B.
 * "bytesread = 50;" vor ihre Leseschleife, und jedes get ueberschreibt
 * den Wert danach mit der wirklich gelesenen Anzahl. invoker und
 * invokersub beschreiben dagegen das gerade ausloesende Objekt und
 * curdir das wirkliche Verzeichnis (geaendert wird es mit setdir);
 * diese drei sind nur lesbar, eine Zuweisung ist ein klarer Fehler
 * statt eines stillen Wegschluckens. */
static int bvar_writable(int bv)
{
    return bv == BV_BYTESREAD || bv == BV_ERRORCODE;
}

static const char *bvar_name(int bv)
{
    switch (bv) {
    case BV_INVOKER: return "invoker";
    case BV_INVOKERSUB: return "invokersub";
    case BV_BYTESREAD: return "bytesread";
    case BV_ERRORCODE: return "error_code";
    case BV_CURDIR: return "curdir";
    }
    return "?";
}

/* Wert in eine beschreibbare interne Variable schreiben. Beide
 * beschreibbaren Variablen sind Zahlen; Text wird wie bei einer
 * Zahlenvariable umgewandelt oder mit klarer Meldung abgelehnt. */
static int store_bvar(IzlInterp *ip, int bv, IzlValue *v)
{
    double d;
    if (!izl_tonum(ip, v, &d)) {
        izl_err(ip, DE ? "Text kann nicht in die Zahlenvariable %s"
                       : "Type mismatch on %s", bvar_name(bv), 0);
        return 0;
    }
    if (bv == BV_BYTESREAD) ip->bytesread = d;
    else if (bv == BV_ERRORCODE) ip->errorcode = d;
    else {
        izl_err(ip, DE ? "%s ist eine interne Variable und nur lesbar"
                       : "%s is a built-in variable and read-only",
                bvar_name(bv), 0);
        return 0;
    }
    return 1;
}

/* ===================================================================== */
/*  variables-Abschnitt                                                  */
/* ===================================================================== */

/* Eine Definition im variables-Abschnitt lesen. Drei Formen:
 * interne Variable (oben behandelt), Feld mit Groesse in
 * eckigen Klammern und einfache Variable mit Anfangswert.
 * Der Anfangswert legt zugleich den Typ fest (vtype): Eine
 * als Text definierte Variable wandelt spaeter Zahlen in Text
 * um und umgekehrt (siehe store). Eine einfache Variable darf
 * erneut definiert werden und bekommt dann den neuen Wert;
 * ein Feld dagegen nicht, weil seine Zellen schon angelegt
 * sind. */
static int var_definition(IzlInterp *ip, const char *name)
{
    int s = izl_sym_find(ip, name), i, cnt;
    int bv = izl_bvar_lookup(name);
    Sym *sy;
    if (bv) {
        /* Interne Variablen nicht als eigene Variable anlegen: Ein
         * Schatten-Symbol wuerde spaeter gelesen, waehrend get den
         * internen Wert setzt. Eine Angabe unter variables wird bei
         * bytesread/error_code als Anfangswert uebernommen, bei den
         * nur lesbaren Variablen ist sie ein klarer Fehler. */
        IzlValue v;
        if (peek(ip, '[')) {
            izl_err(ip, DE ? "%s ist eine interne Variable und kein Feld"
                           : "%s is a built-in variable, not an array", name, 0);
            return 0;
        }
        if (!bvar_writable(bv)) {
            izl_err(ip, DE ? "%s ist eine interne Variable und nur lesbar (nicht unter variables definieren)"
                           : "%s is a built-in variable and read-only (do not define it under variables)", name, 0);
            return 0;
        }
        if (!expect(ip, '=')) return 0;
        memset(&v, 0, sizeof v);
        if (!load_eval(ip, &v)) { izl_value_free(&v); return 0; }
        i = store_bvar(ip, bv, &v);
        izl_value_free(&v);
        return i && expect(ip, ';');
    }
    /* Feld: Groesse lesen (1 bis 16000 Zellen; die Grenze ist
     * gewaehlt, ihre Herkunft ist nicht dokumentiert), dann
     * die Zellen anlegen. Mit "= $..." wird es ein Bytefeld
     * fuer rohe Bytes (Datei-Bloecke), sonst ein Feld aus
     * Werten. Anfangswerte stehen als Liste hinter "="; sind
     * es weniger als Zellen, wird der letzte Wert in die
     * restlichen Zellen wiederholt, sind es mehr, werden die
     * ueberzaehligen gelesen, aber weggeworfen. Ob das Feld
     * Text enthaelt, entscheidet der erste Text-Anfangswert. */
    if (peek(ip, '[')) {
        IzlValue v;
        ip->p++;
        if (!load_int(ip, &cnt)) return 0;
        if (!expect(ip, ']')) return 0;
        if (cnt < 1 || cnt > 16000) {
            izl_err(ip, DE ? "Ung\237ltige Feldgr\232\247e" : "Invalid array size expr", 0, 0);
            return 0;
        }
        if (s >= 0) { izl_err(ip, DE ? "%s ist schon definiert" : "%s already defined", name, 0); return 0; }
        s = new_sym(ip, name, S_ARR);
        if (s < 0) return 0;
        sy = &ip->syms[s];
        sy->count = cnt;
        sy->vtype = IZL_T_NUM;
        memset(&v, 0, sizeof v);
        if (peek(ip, '=')) {
            int k = 0;
            ip->p++;
            if (peek(ip, '$')) { ip->p++; sy->isbyte = 1; }
            if (sy->isbyte) sy->bytes = (unsigned char *)izl_alloc((unsigned)cnt);
            else sy->arr = (IzlValue *)izl_alloc(sizeof(IzlValue) * (unsigned)cnt);
            if (!sy->bytes && !sy->arr) { izl_err(ip, "Out of memory", 0, 0); return 0; }
            for (;;) {
                if (!load_eval(ip, &v)) { izl_value_free(&v); return 0; }
                if (k < cnt) {
                    if (sy->isbyte) { double d = 0; izl_tonum(ip, &v, &d); sy->bytes[k] = (unsigned char)((long)d & 255); }
                    else { izl_vcopy(&sy->arr[k], &v); if (v.type == IZL_T_STR) sy->vtype = IZL_T_STR; }
                }
                k++;
                if (!peek(ip, ',')) break;
                ip->p++;
            }
            /* letzten Wert in die restlichen Zellen */
            for (i = k; i < cnt; i++) {
                if (sy->isbyte) sy->bytes[i] = sy->bytes[k - 1];
                else izl_vcopy(&sy->arr[i], &v);
            }
            izl_value_free(&v);
        } else {
            sy->arr = (IzlValue *)izl_alloc(sizeof(IzlValue) * (unsigned)cnt);
            if (!sy->arr) { izl_err(ip, "Out of memory", 0, 0); return 0; }
        }
        return expect(ip, ';');
    }
    if (!expect(ip, '=')) return 0;
    if (s < 0) { s = new_sym(ip, name, S_VAR); if (s < 0) return 0; }
    else if (ip->syms[s].kind != S_VAR) {
        izl_err(ip, DE ? "%s ist ein Feld" : "Object %s must be referenced as array.", name, 0);
        return 0;
    }
    sy = &ip->syms[s];
    if (!load_eval(ip, &sy->val)) return 0;
    sy->vtype = sy->val.type;
    return expect(ip, ';');
}

/* ===================================================================== */
/*  Objekte                                                              */
/* ===================================================================== */

/* Objektverweis "name", "name[ausdruck]" oder "invoker" lesen */
/* Objektverweis in einer Anweisung lesen und in Symbol plus
 * optionalen Indexausdruck uebersetzen. "invoker" ist das
 * Objekt, dessen Funktion gerade laeuft, und bekommt die
 * Sondernummer REF_INVOKER. Der Index wird nur uebersetzt,
 * nicht ausgewertet - das geschieht bei jedem Ausfuehren neu
 * in resolve_obj, weil er Variablen enthalten kann. Ein
 * Objektfeld ohne Index und ein Einzelobjekt mit Index sind
 * schon hier Ladefehler. */
static int read_objref(IzlInterp *ip, short *sym, short *idx)
{
    char name[IZL_MAX_NAME + 1];
    int s;
    if (!izl_read_name(ip, name)) {
        izl_err(ip, DE ? "Objektname erwartet" : "Bad object identifier.", 0, 0);
        return 0;
    }
    *idx = -1;
    if (!izl_stricmp(name, "invoker")) { *sym = REF_INVOKER; return 1; }
    s = izl_sym_find_kind(ip, name, S_OBJ);
    if (s < 0) {
        izl_err(ip, DE ? "Objekt %s nicht gefunden." : "Referenced object %s not found.", name, 0);
        return 0;
    }
    *sym = (short)s;
    if (peek(ip, '[')) {
        int e;
        ip->p++;
        e = izl_parse_expr(ip);
        if (e < 0 || !expect(ip, ']')) return 0;
        if (!ip->syms[s].count) {
            izl_err(ip, DE ? "Objekt %s ist kein Feld." : "Object %s cannot be referenced as array.", name, 0);
            return 0;
        }
        *idx = (short)e;
    } else if (ip->syms[s].count) {
        izl_err(ip, DE ? "Objekt %s braucht einen Index." : "Object %s must be referenced as array.", name, 0);
        return 0;
    }
    return 1;
}

/* Kopf einer Objektdefinition lesen: Name, moegliche
 * Feldgroesse und moegliches Elternobjekt hinter dem Komma.
 * Danach werden die Instanzen angelegt (eine, oder so viele
 * wie die Feldgroesse sagt) und mit Vorgaben gefuellt:
 * sichtbar, Stiftbreite 1, Inhalt leer bzw. 0 bei value.
 * Die folgenden Zeilen bis "end;" beschreiben dieses Objekt;
 * dafuer merken sich ip->curobj und ip->section den Zustand.
 * Erst bei "end;" erfaehrt das Backend von dem Objekt
 * (obj_modifier), damit es gleich mit allen Angaben entsteht. */
static int obj_definition(IzlInterp *ip, int type)
{
    char name[IZL_MAX_NAME + 1];
    int s, cnt = 0, parent = -1, i;
    if (!izl_read_name(ip, name)) {
        izl_err(ip, DE ? "Objektname erwartet" : "Bad object identifier.", 0, 0);
        return 0;
    }
    /* IZL 2.0 erlaubte doppelte Namen (z.B. mehrere "filler"-Labels);
       Verweise treffen dann das zuerst definierte Objekt. */
    if (peek(ip, '[')) {
        ip->p++;
        if (!load_int(ip, &cnt) || !expect(ip, ']')) return 0;
        if (cnt < 1) { izl_err(ip, DE ? "Fehler im Feldausdruck" : "Error in object array expr", 0, 0); return 0; }
    }
    if (peek(ip, ',')) {
        char pn[IZL_MAX_NAME + 1];
        int ps, pi = 0;
        ip->p++;
        if (!izl_read_name(ip, pn)) { izl_err(ip, DE ? "Elternobjekt erwartet" : "Bad object identifier.", 0, 0); return 0; }
        ps = izl_sym_find_kind(ip, pn, S_OBJ);
        if (ps < 0) {
            izl_err(ip, DE ? "Elternobjekt %s nicht gefunden." : "Parent object identifier %s not found.", pn, 0);
            return 0;
        }
        if (peek(ip, '[')) {
            ip->p++;
            if (!load_int(ip, &pi) || !expect(ip, ']')) return 0;
            if (pi < 0 || pi >= (ip->syms[ps].count ? ip->syms[ps].count : 1)) {
                izl_err(ip, DE ? "Index des Elternobjekts au\247erhalb" : "Parent object array index out of range", 0, 0);
                return 0;
            }
        }
        parent = ip->syms[ps].first + pi;
    }
    if (!expect(ip, ';')) return 0;
    s = new_sym(ip, name, S_OBJ);
    if (s < 0) return 0;
    ip->syms[s].count = cnt;
    ip->syms[s].objtype = type;
    ip->syms[s].first = ip->nobjs;
    for (i = 0; i < (cnt ? cnt : 1); i++) {
        IzlObject *o;
        if (ip->nobjs >= IZL_MAX_OBJS) { izl_err(ip, DE ? "Zu viele Objekte" : "Too many objects", 0, 0); return 0; }
        o = &ip->objs[ip->nobjs++];
        memset(o, 0, sizeof *o);
        o->sym = s;
        o->index = cnt ? i : -1;
        o->type = type;
        o->parent = parent;
        o->invokes = -1;
        o->visible = 1;
        o->pencolor = 0;
        o->fillcolor = 0;
        o->penw = 1;
        if (type == IZL_O_VALUE) izl_vnum(&o->content, 0);
        else izl_vstr(&o->content, "");
    }
    ip->curobj = s;
    ip->section = 2;
    return 1;
}

/* Eine Angabe innerhalb einer Objektdefinition. Alles gilt
 * fuer alle Instanzen des Objekts zugleich (Schleife ueber n).
 * display setzt den Anfangstext (bei frame der Titel, bei
 * value eine Zahl), invokes die Funktion fuer Klicks,
 * position/char_size/pixel_size Lage und Groesse in Zeichen
 * bzw. Pixeln, wrap die Umbruchbreite. Die reinen
 * Schalterwoerter (hidden, box, horizontal ...) setzen nur
 * ein Flag; hidden versteckt das Objekt zusaetzlich gleich.
 * Bei "end;" wird das Objekt ans Backend gemeldet. */
static int obj_modifier(IzlInterp *ip, const char *w)
{
    Sym *sy = &ip->syms[ip->curobj];
    int first = sy->first, n = sy->count ? sy->count : 1, i;
    IzlObject *o = &ip->objs[first];
    int a = 0, b = 0;
    unsigned fl = 0;

    if (!izl_stricmp(w, "end")) {
        if (!expect(ip, ';')) return 0;
        for (i = 0; i < n; i++)
            if (ip->be.create) ip->be.create(ip->be.user, ip, first + i);
        ip->section = 0;
        ip->curobj = -1;
        return 1;
    }
    if (!izl_stricmp(w, "display")) {
        IzlValue v;
        memset(&v, 0, sizeof v);
        if (!load_eval(ip, &v)) { izl_value_free(&v); return 0; }
        /* bei frame: Titel ueber dem Rahmen */
        if (o->type == IZL_O_FILE || o->type == IZL_O_GRAPHIC) {
            izl_value_free(&v);
            izl_err(ip, DE ? "display ist hier nicht erlaubt" : "Invalid object for DISPLAY statement", 0, 0);
            return 0;
        }
        for (i = 0; i < n; i++) {
            IzlObject *oi = &ip->objs[first + i];
            if (oi->type == IZL_O_VALUE) {
                double d;
                if (!izl_tonum(ip, &v, &d)) {
                    izl_value_free(&v);
                    izl_err(ip, DE ? "Typfehler in display" : "Type mismatch in DISPLAY stmt", 0, 0);
                    return 0;
                }
                izl_vnum(&oi->content, d);
            } else izl_vcopy(&oi->content, &v);
        }
        izl_value_free(&v);
        return expect(ip, ';');
    }
    if (!izl_stricmp(w, "invokes")) {
        char fn[IZL_MAX_NAME + 1];
        int fs;
        if (!izl_read_name(ip, fn)) { izl_err(ip, DE ? "Funktionsname fehlt bei invokes" : "Bad func name on INVOKES", 0, 0); return 0; }
        fs = func_sym(ip, fn);
        if (fs < 0) return 0;
        for (i = 0; i < n; i++) ip->objs[first + i].invokes = fs;
        return expect(ip, ';');
    }
    if (!izl_stricmp(w, "position") || !izl_stricmp(w, "char_size") || !izl_stricmp(w, "pixel_size")) {
        if (!load_int(ip, &a) || !expect(ip, ',') || !load_int(ip, &b)) return 0;
        for (i = 0; i < n; i++) {
            IzlObject *oi = &ip->objs[first + i];
            if (w[0] == 'p' || w[0] == 'P') {
                if (w[1] == 'o' || w[1] == 'O') { oi->x = a; oi->y = b; oi->flags |= IZL_F_POS; }
                else { oi->pw = a; oi->ph = b; }
            } else { oi->cw = a; oi->ch = b; }
        }
        return expect(ip, ';');
    }
    if (!izl_stricmp(w, "wrap")) {
        if (!load_int(ip, &a)) { izl_err(ip, DE ? "Fehler im wrap-Argument." : "Error in WRAP argument.", 0, 0); return 0; }
        for (i = 0; i < n; i++) ip->objs[first + i].wrap = a;
        return expect(ip, ';');
    }
    if (!izl_stricmp(w, "single_line")) fl = IZL_F_SINGLE;
    else if (!izl_stricmp(w, "hidden")) fl = IZL_F_HIDDEN;
    else if (!izl_stricmp(w, "box")) fl = IZL_F_BOX;
    else if (!izl_stricmp(w, "horizontal")) fl = IZL_F_HORIZ;
    else if (!izl_stricmp(w, "vertical")) fl = IZL_F_VERT;
    else if (!izl_stricmp(w, "center_h")) fl = IZL_F_CENTER_H;
    else if (!izl_stricmp(w, "center_v")) fl = IZL_F_CENTER_V;
    else if (!izl_stricmp(w, "top")) fl = IZL_F_TOP;
    else if (!izl_stricmp(w, "bottom")) fl = IZL_F_BOTTOM;
    else if (!izl_stricmp(w, "hug_left")) fl = IZL_F_LEFT;
    else if (!izl_stricmp(w, "hug_right")) fl = IZL_F_RIGHT;
    if (fl) {
        for (i = 0; i < n; i++) {
            ip->objs[first + i].flags |= fl;
            if (fl == IZL_F_HIDDEN) ip->objs[first + i].visible = 0;
        }
        return expect(ip, ';');
    }
    izl_err(ip, DE ? "Unbekannte Objektanweisung: %s" : "Unknown object mod record: %s", w, 0);
    return 0;
}

/* ===================================================================== */
/*  Funktionen: Anweisungen uebersetzen                                  */
/* ===================================================================== */

/* Ziel einer Zuweisung oder eines get: Variable, Feldzelle oder
 * beschreibbare interne Variable. Letztere hat kein Symbol; sie wird
 * in st->sub als BV_... vermerkt und st->sym bleibt -1. */
static int read_target(IzlInterp *ip, const char *name, Stmt *st, int allow_whole_array)
{
    int s = izl_sym_find(ip, name);
    if (s < 0) {
        int bv = izl_bvar_lookup(name);
        if (bv && bvar_writable(bv)) {
            if (peek(ip, '[')) {
                izl_err(ip, DE ? "%s ist kein Feld" : "Non-array referenced with index", name, 0);
                return 0;
            }
            st->sym = -1;
            st->idx = -1;
            st->sub = (unsigned char)bv;
            return 1;
        }
        if (bv) {
            izl_err(ip, DE ? "%s ist eine interne Variable und nur lesbar"
                           : "%s is a built-in variable and read-only", name, 0);
            return 0;
        }
        izl_err(ip, DE ? "Unbekanntes Ziel: %s (Variable zuerst unter variables definieren)"
                       : "Unknown assign destination:%s", name, 0);
        return 0;
    }
    st->sym = (short)s;
    st->idx = -1;
    if (peek(ip, '[')) {
        int e;
        ip->p++;
        e = izl_parse_expr(ip);
        if (e < 0 || !expect(ip, ']')) return 0;
        if (ip->syms[s].kind != S_ARR) {
            izl_err(ip, DE ? "%s ist kein Feld" : "Non-array referenced with index", name, 0);
            return 0;
        }
        st->idx = (short)e;
    } else if (ip->syms[s].kind == S_ARR && !allow_whole_array) {
        izl_err(ip, DE ? "Feld %s ohne Index benutzt" : "Array referenced without index", name, 0);
        return 0;
    }
    return 1;
}

/* Ausdruck hinter einem Komma lesen, wenn eines da ist
 * (z. B. die Anzahl bei get/put); sonst -1 fuer "nicht
 * angegeben". need_expr verlangt den Ausdruck dagegen. */
static int opt_expr(IzlInterp *ip, short *e)
{
    *e = -1;
    if (peek(ip, ',')) {
        int n;
        ip->p++;
        n = izl_parse_expr(ip);
        if (n < 0) return 0;
        *e = (short)n;
    }
    return 1;
}

static int need_expr(IzlInterp *ip, short *e)
{
    int n = izl_parse_expr(ip);
    if (n < 0) return 0;
    *e = (short)n;
    return 1;
}

/* Eine Anweisung innerhalb einer Funktion uebersetzen. Jede
 * Anweisung wird ein Stmt im Vorrat; Ausdruecke darin sind
 * Knotennummern aus izl_expr.c. Die Reihenfolge der Pruefungen
 * ist die der Schluesselwoerter; was keines davon ist, muss
 * eine Zuweisung an eine Variable sein (ganz unten).
 * if/while/else werden hier schon in Spruenge aufgeloest:
 * ip->cstack merkt sich die offenen Bloecke, und sobald das
 * passende else/end_if/end_while kommt, wird das Sprungziel
 * in die wartende Anweisung nachgetragen. */
static int func_statement(IzlInterp *ip, const char *w)
{
    int si;
    Stmt *st;
    char name[IZL_MAX_NAME + 1];

    if (!izl_stricmp(w, "end")) {
        if (ip->csp > 0) {
            izl_err(ip, DE ? "Funktion %s endet mit offenem if/while"
                           : "Function %s ended with unclosed IF/WHILE", ip->syms[ip->curfunc].name, 0);
            return 0;
        }
        if (new_stmt(ip, ST_RETURN) < 0) return 0;
        ip->section = 0;
        return expect(ip, ';');
    }
    if (!izl_stricmp(w, "if") || !izl_stricmp(w, "while")) {
        int iswhile = (w[0] == 'w' || w[0] == 'W');
        si = new_stmt(ip, iswhile ? ST_WHILE : ST_IF);
        if (si < 0 || !need_expr(ip, &ip->stmts[si].e1)) return 0;
        if (ip->csp >= 64) { izl_err(ip, DE ? "Zu tief verschachtelt" : "Too many nested IF/WHILEs in %s", ip->syms[ip->curfunc].name, 0); return 0; }
        ip->cstack[ip->csp++] = si;
        return expect(ip, ';');
    }
    /* else: Der if-Sprung (bei falscher Bedingung) zielt auf
     * die erste Anweisung hinter dem else; die else-Anweisung
     * selbst springt spaeter ans Ende, ihr Ziel traegt end_if
     * nach. Darum ersetzt else den if-Eintrag im Stapel. */
    if (!izl_stricmp(w, "else")) {
        int top;
        if (ip->csp == 0 || ip->stmts[ip->cstack[ip->csp - 1]].kind != ST_IF) {
            izl_err(ip, DE ? "else ohne if" : "Badly constructed IF", 0, 0);
            return 0;
        }
        top = ip->cstack[ip->csp - 1];
        si = new_stmt(ip, ST_ELSE);
        if (si < 0) return 0;
        ip->stmts[top].jump = (short)(si + 1);
        ip->cstack[ip->csp - 1] = si;
        return expect(ip, ';');
    }
    if (!izl_stricmp(w, "end_if")) {
        int top;
        if (ip->csp == 0 || (ip->stmts[ip->cstack[ip->csp - 1]].kind != ST_IF &&
                             ip->stmts[ip->cstack[ip->csp - 1]].kind != ST_ELSE)) {
            izl_err(ip, DE ? "end_if ohne if" : "Invalid nested IF/WHILEs in %s", ip->syms[ip->curfunc].name, 0);
            return 0;
        }
        top = ip->cstack[--ip->csp];
        si = new_stmt(ip, ST_ENDIF);
        if (si < 0) return 0;
        ip->stmts[top].jump = (short)si;
        return expect(ip, ';');
    }
    /* end_while: Ruecksprung an den Schleifenkopf, und der
     * Kopf springt bei falscher Bedingung hinter die Schleife.
     * Beide Ziele stehen damit fest, exec muss nur folgen. */
    if (!izl_stricmp(w, "end_while")) {
        int top;
        if (ip->csp == 0 || ip->stmts[ip->cstack[ip->csp - 1]].kind != ST_WHILE) {
            izl_err(ip, DE ? "end_while ohne while" : "Invalid nested IF/WHILEs in %s", ip->syms[ip->curfunc].name, 0);
            return 0;
        }
        top = ip->cstack[--ip->csp];
        si = new_stmt(ip, ST_ENDWHILE);
        if (si < 0) return 0;
        ip->stmts[si].jump = (short)top;
        ip->stmts[top].jump = (short)(si + 1);
        return expect(ip, ';');
    }
    if (!izl_stricmp(w, "call")) {
        int fs;
        si = new_stmt(ip, ST_CALL);
        if (si < 0) return 0;
        if (!izl_read_name(ip, name)) { izl_err(ip, DE ? "Funktionsname fehlt bei call" : "Bad function identifier in CALL.", 0, 0); return 0; }
        fs = func_sym(ip, name);
        if (fs < 0) return 0;
        ip->stmts[si].sym = (short)fs;
        return expect(ip, ';');
    }
    /* get objekt, ziel {,anzahl}: Das Objekt steht in e3/jump,
     * weil sym/idx schon das Ziel beschreiben (read_target).
     * Ein ganzes Bytefeld darf Ziel sein (Block-Lesen), darum
     * allow_whole_array = 1. */
    if (!izl_stricmp(w, "get")) {
        short osym, oidx;
        si = new_stmt(ip, ST_GET);
        if (si < 0 || !read_objref(ip, &osym, &oidx) || !expect(ip, ',')) return 0;
        st = &ip->stmts[si];
        st->e3 = osym;   /* Objekt */
        st->jump = oidx; /* Objektindex */
        if (!izl_read_name(ip, name)) { izl_err(ip, DE ? "Ziel fehlt bei get" : "Bad destination in GET.", 0, 0); return 0; }
        if (!read_target(ip, name, &ip->stmts[si], 1)) return 0;
        if (!opt_expr(ip, &ip->stmts[si].e2)) return 0;
        return expect(ip, ';');
    }
    if (!izl_stricmp(w, "put") || !izl_stricmp(w, "append")) {
        si = new_stmt(ip, (w[0] == 'p' || w[0] == 'P') ? ST_PUT : ST_APPEND);
        if (si < 0) return 0;
        st = &ip->stmts[si];
        if (!read_objref(ip, &st->sym, &st->idx) || !expect(ip, ',')) return 0;
        if (!need_expr(ip, &ip->stmts[si].e1) || !opt_expr(ip, &ip->stmts[si].e2)) return 0;
        return expect(ip, ';');
    }
    if (!izl_stricmp(w, "hide") || !izl_stricmp(w, "show") || !izl_stricmp(w, "close")) {
        int k = !izl_stricmp(w, "hide") ? ST_HIDE : (!izl_stricmp(w, "show") ? ST_SHOW : ST_CLOSE);
        si = new_stmt(ip, k);
        if (si < 0) return 0;
        st = &ip->stmts[si];
        if (!read_objref(ip, &st->sym, &st->idx)) return 0;
        return expect(ip, ';');
    }
    /* set objekt, attribut, wert: Das Attribut wird als
     * Nummer in sub abgelegt (0 Stiftposition mit zwei Werten,
     * 1 Stiftfarbe, 2 Fuellfarbe, 3 Stiftbreite), damit exec
     * keine Texte mehr vergleichen muss. Dasselbe Muster bei
     * draw/fill (Form als Nummer) und seek (Art als Nummer). */
    if (!izl_stricmp(w, "set")) {
        char attr[IZL_MAX_NAME + 1];
        si = new_stmt(ip, ST_SET);
        if (si < 0) return 0;
        st = &ip->stmts[si];
        if (!read_objref(ip, &st->sym, &st->idx) || !expect(ip, ',')) return 0;
        if (!izl_read_name(ip, attr)) { izl_err(ip, DE ? "Unbekanntes set-Attribut" : "Bad SET item name.", 0, 0); return 0; }
        st = &ip->stmts[si];
        if (!izl_stricmp(attr, "pen")) st->sub = 0;
        else if (!izl_stricmp(attr, "pen_color")) st->sub = 1;
        else if (!izl_stricmp(attr, "fill_color")) st->sub = 2;
        else if (!izl_stricmp(attr, "pen_width")) st->sub = 3;
        else { izl_err(ip, DE ? "Unbekanntes set-Attribut %s" : "Bad SET item name. %s", attr, 0); return 0; }
        if (!expect(ip, ',') || !need_expr(ip, &ip->stmts[si].e1)) return 0;
        if (ip->stmts[si].sub == 0) {
            if (!expect(ip, ',') || !need_expr(ip, &ip->stmts[si].e2)) return 0;
        }
        return expect(ip, ';');
    }
    if (!izl_stricmp(w, "draw") || !izl_stricmp(w, "fill")) {
        char shape[IZL_MAX_NAME + 1];
        si = new_stmt(ip, (w[0] == 'd' || w[0] == 'D') ? ST_DRAW : ST_FILL);
        if (si < 0) return 0;
        st = &ip->stmts[si];
        if (!read_objref(ip, &st->sym, &st->idx) || !expect(ip, ',')) return 0;
        if (!izl_read_name(ip, shape)) { izl_err(ip, DE ? "Unbekannte Form" : "Bad draw/fill shape name.", 0, 0); return 0; }
        st = &ip->stmts[si];
        if (!izl_stricmp(shape, "line")) st->sub = 0;
        else if (!izl_stricmp(shape, "rectangle")) st->sub = 1;
        else if (!izl_stricmp(shape, "ellipse")) st->sub = 2;
        else { izl_err(ip, DE ? "Unbekannte Form %s" : "Bad draw/fill shape name. %s", shape, 0); return 0; }
        if (!expect(ip, ',') || !need_expr(ip, &ip->stmts[si].e1) ||
            !expect(ip, ',') || !need_expr(ip, &ip->stmts[si].e2)) return 0;
        return expect(ip, ';');
    }
    if (!izl_stricmp(w, "move") || !izl_stricmp(w, "timer")) {
        int mv = (w[0] == 'm' || w[0] == 'M');
        si = new_stmt(ip, mv ? ST_MOVE : ST_TIMER);
        if (si < 0) return 0;
        st = &ip->stmts[si];
        if (!read_objref(ip, &st->sym, &st->idx) || !expect(ip, ',') || !need_expr(ip, &ip->stmts[si].e1)) return 0;
        if (mv && (!expect(ip, ',') || !need_expr(ip, &ip->stmts[si].e2))) return 0;
        return expect(ip, ';');
    }
    /* play ist zweideutig: ein eingebauter Klangname oder ein
     * Ausdruck mit Dateinamen. Erst wird der Name versucht;
     * ist es keiner der Klaenge oder gibt es eine Variable
     * dieses Namens, wird der Lesezeiger zurueckgesetzt und
     * die Stelle als Ausdruck gelesen. */
    if (!izl_stricmp(w, "play")) {
        const char *save = ip->p;
        int sl = ip->line, k;
        si = new_stmt(ip, ST_PLAY);
        if (si < 0) return 0;
        if (izl_read_name(ip, name) && (k = kw_index(soundnames, name)) >= 0 && izl_sym_find(ip, name) < 0) {
            ip->stmts[si].sub = (unsigned char)(k + 1);
            return expect(ip, ';');
        }
        ip->p = save; ip->line = sl;
        if (!need_expr(ip, &ip->stmts[si].e1)) return 0;
        return expect(ip, ';');
    }
    if (!izl_stricmp(w, "open") || !izl_stricmp(w, "seek_start") || !izl_stricmp(w, "seek_here") || !izl_stricmp(w, "seek_end")) {
        int op = !izl_stricmp(w, "open");
        si = new_stmt(ip, op ? ST_OPEN : ST_SEEK);
        if (si < 0) return 0;
        st = &ip->stmts[si];
        if (!op) st->sub = (unsigned char)(!izl_stricmp(w, "seek_start") ? 0 : (!izl_stricmp(w, "seek_here") ? 1 : 2));
        if (!read_objref(ip, &st->sym, &st->idx) || !expect(ip, ',') || !need_expr(ip, &ip->stmts[si].e1)) return 0;
        return expect(ip, ';');
    }
    if (!izl_stricmp(w, "copy") || !izl_stricmp(w, "rename")) {
        si = new_stmt(ip, (w[0] == 'c' || w[0] == 'C') ? ST_COPY : ST_RENAME);
        if (si < 0 || !need_expr(ip, &ip->stmts[si].e1) || !expect(ip, ',') || !need_expr(ip, &ip->stmts[si].e2)) return 0;
        return expect(ip, ';');
    }
    if (!izl_stricmp(w, "delete") || !izl_stricmp(w, "setdir") || !izl_stricmp(w, "eval")) {
        int k = !izl_stricmp(w, "delete") ? ST_DELETE : (!izl_stricmp(w, "setdir") ? ST_SETDIR : ST_ASSIGN);
        si = new_stmt(ip, k);
        if (si < 0 || !need_expr(ip, &ip->stmts[si].e1)) return 0;
        return expect(ip, ';');
    }
    /* Kein Schluesselwort: Dann muss es eine Zuweisung sein.
     * read_target prueft, ob das Ziel existiert; ein
     * unbekanntes Wort wird so zur verstaendlichen Meldung
     * statt zu einem Raetsel. Die eval-Anweisung oben benutzt
     * dieselbe Anweisungsart ohne Ziel (nur auswerten). */
    /* Zuweisung: name {[index]} = ausdruck */
    si = new_stmt(ip, ST_ASSIGN);
    if (si < 0) return 0;
    if (!read_target(ip, w, &ip->stmts[si], 0)) return 0;
    if (!expect(ip, '=')) return 0;
    if (!need_expr(ip, &ip->stmts[si].e1)) return 0;
    return expect(ip, ';');
}

/* ===================================================================== */
/*  Laden                                                                */
/* ===================================================================== */

/* Interpreter anlegen: alle Vorraete in fester Groesse aus
 * izl.h (Symbole, Objekte, Knoten, Anweisungen). Feste
 * Groessen statt wachsender Listen halten den Kern einfach
 * und den Speicherverbrauch vorhersehbar - wichtig auf den
 * Zielsystemen. Schlaegt eine Anforderung fehl, wird alles
 * wieder freigegeben und 0 zurueckgegeben. */
IzlInterp *izl_new(const IzlBackend *be, const IzlLocale *loc)
{
    IzlInterp *ip;
    IZLDBG("new 1");
    ip = (IzlInterp *)izl_alloc(sizeof(IzlInterp));
    IZLDBG("new 2");
    if (!ip) return 0;
    ip->syms = (Sym *)izl_alloc(sizeof(Sym) * IZL_MAX_SYMS);
    ip->objs = (IzlObject *)izl_alloc(sizeof(IzlObject) * IZL_MAX_OBJS);
    ip->nodes = (Node *)izl_alloc(sizeof(Node) * IZL_MAX_NODES);
    ip->stmts = (Stmt *)izl_alloc(sizeof(Stmt) * IZL_MAX_STMTS);
    /* Arbeits-Puffer fuer exec() (siehe izl_int.h): gross genug fuer
     * einen Text (IZL_MAX_STR) und fuer einen Dateipfad (260). */
    ip->scratch1 = (char *)izl_alloc(IZL_MAX_STR > 260 ? IZL_MAX_STR : 260);
    ip->scratch2 = (char *)izl_alloc(IZL_MAX_STR > 260 ? IZL_MAX_STR : 260);
    IZLDBG("new 3");
    if (!ip->syms || !ip->objs || !ip->nodes || !ip->stmts || !ip->scratch1 || !ip->scratch2) {
        izl_mfree(ip->syms); izl_mfree(ip->objs); izl_mfree(ip->nodes); izl_mfree(ip->stmts);
        izl_mfree(ip->scratch1); izl_mfree(ip->scratch2);
        izl_mfree(ip);
        return 0;
    }
    /* Vorgaben: Zahlenformat ist erst einmal das der
     * Sprachversion, aber ohne Tausenderzeichen, damit
     * Rechenergebnisse wieder lesbar bleiben; "numbers local;"
     * im Programm kann das aendern. Der Zufalls-Startwert ist
     * fest, damit RANDOM-Folgen reproduzierbar sind; die Zahl
     * wirkt wie ein Datum, ihre Herkunft ist nicht
     * dokumentiert. Zum Schluss fragt der Kern das Backend
     * nach dem aktuellen Verzeichnis fuer curdir. */
    ip->be = *be;
    ip->loc = loc ? *loc : izl_locale_en;
    ip->numloc = ip->loc;
    ip->numloc.thousands = 0;
    ip->invoker = -1;
    ip->curobj = -1;
    ip->curfunc = -1;
    ip->rnd = 20261214UL;
    IZLDBG("new 4");
    if (ip->be.setdir) ip->be.setdir(ip->be.user, 0, ip->curdir, sizeof ip->curdir);
    IZLDBG("new 5");
    return ip;
}

/* Interpreter samt allem Inhalt freigeben: offene Dateien
 * werden ueber das Backend geschlossen, Objektinhalte,
 * Variablenwerte, Feldzellen und Ausdruckstexte freigegeben,
 * dann die Vorraete selbst. Reihenfolge ist gleichgueltig,
 * weil nichts davon auf etwas anderes zeigt, das hier schon
 * weg waere. */
void izl_free(IzlInterp *ip)
{
    int i, k;
    if (!ip) return;
    for (i = 0; i < ip->nobjs; i++) {
        if (ip->objs[i].fh && ip->be.fclose_) ip->be.fclose_(ip->be.user, ip->objs[i].fh);
        izl_value_free(&ip->objs[i].content);
    }
    for (i = 0; i < ip->nsyms; i++) {
        Sym *s = &ip->syms[i];
        izl_value_free(&s->val);
        if (s->arr) { for (k = 0; k < s->count; k++) izl_value_free(&s->arr[k]); izl_mfree(s->arr); }
        if (s->bytes) izl_mfree(s->bytes);
    }
    for (i = 0; i < ip->nnodes; i++) if (ip->nodes[i].str) izl_mfree(ip->nodes[i].str);
    izl_mfree(ip->syms); izl_mfree(ip->objs); izl_mfree(ip->nodes); izl_mfree(ip->stmts);
    izl_mfree(ip->scratch1); izl_mfree(ip->scratch2);
    izl_mfree(ip);
}

/* Programm laden. Eine einfache Zustandsmaschine: ip->section
 * sagt, wo wir sind (0 ausserhalb, 1 variables, 2 Objekt,
 * 3 Funktion), und jedes gelesene Wort wird an die passende
 * Behandlung gegeben. Ausserhalb darf nur ein Abschnitt
 * beginnen: Objektart, variables, numbers oder function.
 * "numbers local;/neutral;" stellt das Zahlenformat des
 * Programms um. Beim ersten Fehler bricht das Laden ab
 * (ip->haserr), die Meldung nennt die Zeile.
 * Am Ende wird geprueft, ob alle Abschnitte geschlossen sind
 * und jede aufgerufene Funktion auch definiert wurde -
 * Vorwaertsverweise sind damit erlaubt, Tippfehler fallen
 * trotzdem auf. */
int izl_load(IzlInterp *ip, const char *src, const char *name)
{
    char w[IZL_MAX_NAME + 1];
    ip->src = src;
    ip->p = src;
    ip->line = 1;
    ip->section = 0;
    izl_strlcpy(ip->progname, name ? name : "", sizeof ip->progname);
    while (!ip->haserr) {
        if (at_end(ip)) break;
        if (*ip->p == ';') { ip->p++; continue; }
        IZLDBG("anweisung");
        if (!izl_read_name(ip, w)) {
            char t[2]; t[0] = *ip->p; t[1] = 0;
            izl_err(ip, DE ? "Unerwartetes Zeichen \"%s\"" : "Invalid: %s", t, 0);
            break;
        }
        IZLDBG(w);
        switch (ip->section) {
        case 0: {
            int t = kw_index(objkw, w);
            if (t > 0) { obj_definition(ip, t); break; }
            if (!izl_stricmp(w, "variables")) { if (expect(ip, ';')) ip->section = 1; break; }
            if (!izl_stricmp(w, "numbers")) {
                char m[IZL_MAX_NAME + 1];
                izl_read_name(ip, m);
                if (!izl_stricmp(m, "neutral")) { ip->numloc.decimal = '.'; }
                else if (!izl_stricmp(m, "local")) { ip->numloc.decimal = ip->loc.decimal; }
                else { izl_err(ip, DE ? "numbers local; oder numbers neutral; erwartet" : "Expected numbers local; or numbers neutral;", 0, 0); break; }
                expect(ip, ';');
                break;
            }
            if (!izl_stricmp(w, "function")) {
                char fn[IZL_MAX_NAME + 1];
                int fs;
                if (!izl_read_name(ip, fn)) { izl_err(ip, DE ? "Funktionsname fehlt" : "Bad func name", 0, 0); break; }
                fs = func_sym(ip, fn);
                if (fs < 0) break;
                if (ip->syms[fs].fstart >= 0) { izl_err(ip, DE ? "Funktion %s doppelt definiert" : "Function %s defined twice", fn, 0); break; }
                ip->syms[fs].fstart = ip->nstmts;
                ip->curfunc = fs;
                ip->csp = 0;
                if (expect(ip, ';')) ip->section = 3;
                break;
            }
            izl_err(ip, DE ? "Unbekannte Anweisung au\247erhalb von Funktionen: %s"
                           : "%s statement not in function definition", w, 0);
            break;
        }
        case 1:
            if (!izl_stricmp(w, "end")) { if (expect(ip, ';')) ip->section = 0; }
            else var_definition(ip, w);
            break;
        case 2:
            obj_modifier(ip, w);
            break;
        case 3:
            func_statement(ip, w);
            break;
        }
    }
    if (!ip->haserr && ip->section != 0) {
        izl_err(ip, DE ? "Programm endet vor \"end;\"" : "Program ends before \"end;\"", 0, 0);
    }
    if (!ip->haserr) {
        int i;
        for (i = 0; i < ip->nsyms; i++)
            if (ip->syms[i].kind == S_FUNC && ip->syms[i].fstart < 0) {
                izl_err(ip, DE ? "Funktion %s nicht gefunden" : "Function %s not found", ip->syms[i].name, 0);
                break;
            }
    }
    ip->line = 0;
    return ip->haserr ? 1 : 0;
}

/* ===================================================================== */
/*  Ausfuehren                                                           */
/* ===================================================================== */

/* Objektverweis einer Anweisung in eine Instanznummer
 * aufloesen, bei jedem Ausfuehren neu: invoker ist das
 * gerade ausloesende Objekt, ein Indexausdruck wird jetzt
 * ausgewertet und gegen die Feldgroesse geprueft. */
static int resolve_obj(IzlInterp *ip, int sym, int idx, int *obj)
{
    if (sym == REF_INVOKER) {
        if (ip->invoker < 0) { izl_err(ip, DE ? "Kein ausl\232sendes Objekt" : "Bad object identifier.", 0, 0); return 0; }
        *obj = ip->invoker;
        return 1;
    }
    if (idx >= 0) {
        IzlValue v;
        double d;
        int i;
        memset(&v, 0, sizeof v);
        izl_eval(ip, idx, &v);
        if (!izl_tonum(ip, &v, &d)) {
            izl_value_free(&v);
            izl_err(ip, DE ? "Objektindex ist keine Zahl" : "Object array index not numeric.", 0, 0);
            return 0;
        }
        izl_value_free(&v);
        i = (int)floor(d);
        if (i < 0 || i >= ip->syms[sym].count) {
            izl_err(ip, DE ? "%s[%d] Index au\247erhalb des Feldes" : "%s[%d] subscript out of range", ip->syms[sym].name, i);
            return 0;
        }
        *obj = ip->syms[sym].first + i;
        return 1;
    }
    *obj = ip->syms[sym].first;
    return 1;
}

/* Ausdruck auswerten und Fehler in eine Meldung verwandeln.
 * Anweisungen arbeiten damit einfacher: Entweder steht ein
 * brauchbarer Wert in v, oder die Meldung ist schon raus und
 * die Funktion bricht ab. Die Fehlertexte stehen in beiden
 * Sprachen in der Reihenfolge der IZL_E_...-Nummern. */
static int eval_ok(IzlInterp *ip, int node, IzlValue *v)
{
    static const char *en[] = { "", "gen err", "divide by zero", "wrong type", "bad arg count",
                                "out of range", "undefined name", "number out of range" };
    static const char *de[] = { "", "allgemeiner Fehler", "Division durch Null", "falscher Typ",
                                "falsche Anzahl Argumente", "au\247erhalb des Bereichs",
                                "unbekannter Name", "Zahl au\247erhalb des Bereichs" };
    izl_eval(ip, node, v);
    if (ip->haserr) return 0;
    if (v->type == IZL_T_ERR) {
        int e = v->err;
        if (e < 0 || e > 7) e = 1;
        izl_err(ip, DE ? "Fehler beim Auswerten: %s" : "Evaluation error: %s", DE ? de[e] : en[e], 0);
        return 0;
    }
    return 1;
}

/* Wie eval_ok, aber das Ergebnis muss eine Zahl sein
 * (eval_str unten: als Text in einen Puffer). */
static int eval_num(IzlInterp *ip, int node, double *d)
{
    IzlValue v;
    int ok;
    memset(&v, 0, sizeof v);
    ok = eval_ok(ip, node, &v) && izl_tonum(ip, &v, d);
    if (!ok && !ip->haserr) izl_err(ip, DE ? "Zahl erwartet" : "wrong type", 0, 0);
    izl_value_free(&v);
    return ok;
}

static int eval_str(IzlInterp *ip, int node, char *buf, int max)
{
    IzlValue v;
    memset(&v, 0, sizeof v);
    if (!eval_ok(ip, node, &v)) { izl_value_free(&v); return 0; }
    izl_tostr(ip, &v, buf, max);
    izl_value_free(&v);
    return 1;
}

/* Wert in Variable/Feldzelle schreiben, mit Umwandlung in den Typ */
/* Wert in das Ziel einer Anweisung schreiben. Der Typ der
 * Variablen (vtype, vom Anfangswert) entscheidet ueber die
 * Umwandlung: Zahl in Textvariable wird Text, Text in
 * Zahlenvariable muss eine Zahl sein, sonst Meldung.
 * Bytefeld-Zellen nehmen nur das untere Byte. */
static int store(IzlInterp *ip, Stmt *st, IzlValue *v)
{
    Sym *s;
    IzlValue *dst;
    int vt;
    /* Interne Variable als Ziel (siehe read_target): kein Symbol,
     * die BV_...-Nummer steht in st->sub. */
    if (st->sym < 0 && st->sub) return store_bvar(ip, st->sub, v);
    s = &ip->syms[st->sym];
    if (st->idx >= 0) {
        double d;
        int i;
        if (!eval_num(ip, st->idx, &d)) return 0;
        i = (int)floor(d);
        if (i < 0 || i >= s->count) {
            izl_err(ip, DE ? "%s[%d] Index au\247erhalb des Feldes" : "%s[%d] subscript out of range", s->name, i);
            return 0;
        }
        if (s->isbyte) {
            double x;
            if (!izl_tonum(ip, v, &x)) { izl_err(ip, DE ? "Zahl erwartet f\237r Bytefeld" : "wrong type", 0, 0); return 0; }
            s->bytes[i] = (unsigned char)((long)x & 255);
            return 1;
        }
        dst = &s->arr[i];
        vt = s->vtype;
    } else {
        if (s->kind == S_ARR) {
            izl_err(ip, DE ? "Feld %s ohne Index benutzt" : "Array referenced without index", s->name, 0);
            return 0;
        }
        dst = &s->val;
        vt = s->vtype;
    }
    if (vt == IZL_T_STR && v->type == IZL_T_NUM) {
        char b[64];
        izl_tostr(ip, v, b, sizeof b);
        izl_vstr(dst, b);
    } else if (vt == IZL_T_NUM && v->type == IZL_T_STR) {
        double d;
        if (!izl_tonum(ip, v, &d)) {
            izl_err(ip, DE ? "Text kann nicht in die Zahlenvariable %s" : "Type mismatch on %s", s->name, 0);
            return 0;
        }
        izl_vnum(dst, d);
    } else izl_vcopy(dst, v);
    return 1;
}

/* Dem Backend sagen, dass sich der Inhalt eines Objekts
 * geaendert hat und es neu gezeichnet werden soll. */
static void obj_update(IzlInterp *ip, int obj)
{
    if (ip->be.update) ip->be.update(ip->be.user, ip, obj);
}

/* Datei-/Seriell-Ein- und Ausgabe ------------------------------------- */

/* Zeichensatz fuer Textdateien: IZL-Programme und Textobjekte
   arbeiten im GEOS-Zeichensatz, Textdateien auf der Platte sind
   DOS-Dateien (Codepage 850, wie sie der Text-Editor schreibt,
   Zeilenende CR+LF). Darum setzt get in eine Textvariable die
   gelesenen Bytes von DOS nach GEOS um und put aus einem Text
   umgekehrt, sonst stand "Gr\237\247e" aus einer DOS-Datei als
   "Gr\201'e" im Textobjekt. Bytefelder und Zahlen bleiben roh
   (Block-Lesen wie in der Demo, Binaerdaten), nur der Textweg wird
   umgesetzt. Zeichen ohne Entsprechung werden zu "?".
   Tabellen: Index = Byte - 128.

   Bernd meldete zu 3.5, das Textformat einzulesender Dateien
   scheine sich "von DOS nach Windows" geaendert zu haben. Zwei
   Ursachen sind in 3.6 behoben: put schrieb einen Zeilenumbruch
   nur als CR in die Datei (kein DOS-Text mehr, Editoren zeigten
   eine Zeile), und eine UTF-8-Textdatei vom Windows-/Linux-
   Rechner wurde als CP850 gelesen und ihre Umlaute gingen
   kaputt. Jetzt gilt:
   - put schreibt jeden Umbruch als CR+LF (DOS-Text), egal ob im
     Text CR, LF oder CR+LF steht.
   - TXT-Dateien benutzen das Standard-DOS-Textformat von damals:
     CP850 und CR+LF, beim Lesen wie beim Schreiben, wie IZL 2
     und PC/GEOS es taten (Johannes' Vorgabe vom 22.12.2026).
     Kein Windows-ANSI und kein reines CR oder LF als
     Schreibformat. Nur als Lese-Toleranz wird eine gueltige
     UTF-8-Datei (Windows-/Linux-Editor) erkannt und umgesetzt;
     geschrieben wird trotzdem immer DOS-Format. Wer Bytes roh
     braucht, liest in ein Bytefeld - dort wird nie umgesetzt. */
static const unsigned char dos2geos[128] = {
    130,159,142,137,138,136,140,141,144,145,143,149,148,147,128,129,
    131,190,174,153,154,152,158,157,216,133,134,191,163,175,63,196,
    135,146,151,156,150,132,187,188,192,168,194,63,63,193,199,200,
    63,63,63,63,63,231,229,203,169,63,63,63,63,162,180,63,
    63,63,63,63,63,63,139,204,63,63,63,63,63,63,63,63,
    63,63,230,232,233,245,234,235,236,63,63,63,63,63,237,63,
    238,167,239,241,155,205,181,63,63,242,243,244,63,63,248,171,
    63,177,63,63,166,164,214,252,161,172,225,63,63,63,63,202
};
static const unsigned char geos2dos[128] = {
    142,143,128,144,165,153,154,160,133,131,132,198,134,135,130,138,
    136,137,161,141,140,139,164,162,149,147,148,228,163,151,150,129,
    63,248,189,156,245,63,244,225,169,184,63,239,249,63,146,157,
    63,241,63,63,190,230,63,63,63,63,63,166,167,63,145,155,
    168,173,170,63,159,63,63,174,175,63,255,183,199,229,63,63,
    63,63,63,63,63,63,246,63,152,63,63,63,63,63,63,63,
    63,250,63,63,63,182,210,181,211,212,214,215,216,222,224,226,
    63,227,233,234,235,213,63,63,238,63,63,63,247,63,63,63
};
/* Die obere Haelfte des GEOS-Zeichensatzes als Unicode-Zeichen
   (Byte 128 = erster Eintrag). Damit lassen sich Windows-1252-
   und UTF-8-Texte in den GEOS-Zeichensatz umsetzen; dieselbe
   Tabelle steht in freegeos/izlapp.goh und host/izlhost.c. */
static const unsigned short geos_high[128] = {
    0xC4,0xC5,0xC7,0xC9,0xD1,0xD6,0xDC,0xE1,0xE0,0xE2,0xE4,0xE3,0xE5,0xE7,0xE9,0xE8,
    0xEA,0xEB,0xED,0xEC,0xEE,0xEF,0xF1,0xF3,0xF2,0xF4,0xF6,0xF5,0xFA,0xF9,0xFB,0xFC,
    0x2020,0xB0,0xA2,0xA3,0xA7,0x2022,0xB6,0xDF,0xAE,0xA9,0x2122,0xB4,0xA8,0x2260,0xC6,0xD8,
    0x221E,0xB1,0x2264,0x2265,0xA5,0xB5,0x2202,0x2211,0x220F,0x3C0,0x222B,0xAA,0xBA,0x3A9,0xE6,0xF8,
    0xBF,0xA1,0xAC,0x221A,0x192,0x2248,0x2206,0xAB,0xBB,0x2026,0xA0,0xC0,0xC3,0xD5,0x152,0x153,
    0x2013,0x2014,0x201C,0x201D,0x2018,0x2019,0xF7,0x25CA,0xFF,0x178,0x2044,0x20AC,0x2039,0x203A,0xFB01,0xFB02,
    0x2021,0xB7,0x201A,0x201E,0x2030,0xC2,0xCA,0xC1,0xCB,0xC8,0xCD,0xCE,0xCF,0xCC,0xD3,0xD4,
    0xF8FF,0xD2,0xDA,0xDB,0xD9,0x131,0x2C6,0x2DC,0xAF,0x2D8,0x2D9,0x2DA,0xB8,0x2DD,0x2DB,0x2C7
};
static int geos_of_unicode(unsigned long c)
{
    int i;
    if (c < 128) return (int)c;
    for (i = 0; i < 128; i++)
        if (geos_high[i] == c) return 128 + i;
    return '?';
}

/* Text aus einer Datei in den GEOS-Zeichensatz umsetzen. Rueckgabe
   ist die neue Laenge (UTF-8 wird kuerzer). Standard ist das
   DOS-Textformat von damals (CP850, CR+LF) wie in IZL 2. Nur
   gueltiges UTF-8 mit mindestens einer Mehrbyte-Folge wird als
   Lese-Toleranz erkannt (BOM wird weggelassen), damit eine am
   Windows-/Linux-Rechner geschriebene Datei nicht kaputtgeht;
   zurueckgeschrieben wird sie dann im DOS-Format. */
static long text_from_dos(char *buf, long n)
{
    long i, w;
    int utf8 = 1, multi = 0;
    /* UTF-8 streng pruefen, wie beim Laden von Programmen */
    for (i = 0; i < n; ) {
        unsigned c = (unsigned char)buf[i];
        int k, need;
        if (c < 0x80) { i++; continue; }
        if (c >= 0xC2 && c <= 0xDF) need = 2;
        else if (c >= 0xE0 && c <= 0xEF) need = 3;
        else if (c >= 0xF0 && c <= 0xF4) need = 4;
        else { utf8 = 0; break; }
        if (i + need > n) { utf8 = 0; break; }
        for (k = 1; k < need; k++)
            if (((unsigned char)buf[i + k] & 0xC0) != 0x80) { utf8 = 0; break; }
        if (!utf8) break;
        multi = 1;
        i += need;
    }
    if (utf8 && multi) {
        w = 0;
        for (i = 0; i < n; ) {
            unsigned c = (unsigned char)buf[i];
            unsigned long u;
            int k, need;
            if (c < 0x80) { buf[w++] = buf[i++]; continue; }
            need = c <= 0xDF ? 2 : (c <= 0xEF ? 3 : 4);
            u = c & (need == 2 ? 0x1F : (need == 3 ? 0x0F : 0x07));
            for (k = 1; k < need; k++)
                u = (u << 6) | ((unsigned char)buf[i + k] & 0x3F);
            i += need;
            if (u == 0xFEFF) continue;      /* BOM */
            buf[w++] = (char)geos_of_unicode(u);
        }
        return w;
    }
    for (i = 0; i < n; i++)
        if ((unsigned char)buf[i] >= 128)
            buf[i] = (char)dos2geos[(unsigned char)buf[i] - 128];
    return n;
}
static void text_to_dos(char *buf, long n)
{
    long i;
    for (i = 0; i < n; i++)
        if ((unsigned char)buf[i] >= 128)
            buf[i] = (char)geos2dos[(unsigned char)buf[i] - 128];
}

/* get aus einer Datei. Drei Zielarten:
 * - ganzes Bytefeld: Block roh lesen, Anzahl aus der
 *   Anweisung oder Feldgroesse;
 * - Textvariable: mit Anzahl genau so viele Bytes, ohne
 *   Anzahl eine Zeile mit Umbruch (ausfuehrlich unten);
 * - Zahlenvariable: 4 Bytes als WWFixed (Bruchteil zuerst),
 *   weniger Bytes als reine Ganzzahl - so schrieb IZL 2.0
 *   Zahlen in Dateien.
 * bytesread meldet immer die wirklich gelesenen Bytes. */
static int file_get(IzlInterp *ip, IzlObject *o, Stmt *st)
{
    /* Ziel kann eine interne Variable sein (st->sym = -1, BV_... in
     * st->sub); bytesread/error_code sind Zahlenvariablen. */
    Sym *s = st->sym >= 0 ? &ip->syms[st->sym] : 0;
    double cnt = -1;
    long n;
    if (!o->fh) { izl_err(ip, DE ? "Datei bei get nicht ge\232ffnet." : "File not open on GET.", 0, 0); return 0; }
    if (st->e2 >= 0 && !eval_num(ip, st->e2, &cnt)) return 0;
    if (s && s->kind == S_ARR && s->isbyte && st->idx < 0) {
        long want = cnt >= 0 ? (long)cnt : s->count;
        if (want > s->count) { izl_err(ip, DE ? "Zu viele Bytes f\237r Feld" : "Text too large for byte array.", 0, 0); return 0; }
        n = ip->be.fread_(ip->be.user, o->fh, s->bytes, want);
        ip->bytesread = (double)(n < 0 ? 0 : n);
        return 1;
    }
    if (s && s->vtype == IZL_T_STR) {
        /* Puffer auf dem Heap statt auf dem Stapel: exec() laeuft
         * bei jedem call eine Ebene tiefer, und 1025 Byte je
         * Ebene sprengen den 16-KB-GEOS-Stapel (siehe OP_CAT in
         * izl_expr.c, Bernds CSV-Fund). */
        char *buf = (char *)izl_alloc(IZL_MAX_STR);
        long k = 0;
        IzlValue v;
        if (!buf) return 0;
        memset(&v, 0, sizeof v);
        if (cnt >= 0) {
            long want = (long)cnt;
            if (want > IZL_MAX_STR - 1) want = IZL_MAX_STR - 1;
            k = ip->be.fread_(ip->be.user, o->fh, buf, want);
            if (k < 0) k = 0;
            ip->bytesread = (double)k;
        } else {
            /* Zeilenweise lesen (get ohne Anzahl): Die Zeile wird
               MIT ihrem Umbruch geliefert, als einzelnes \r am Ende
               (das Absatzzeichen der GEOS-Textobjekte). Programme
               wie der Text File Reader haengen jede gelesene Zeile
               mit append an ein Textobjekt; ohne den Umbruch
               klebten alle Zeilen aneinander (Bernds Fund).
               Ob die Datei CR+LF, nur LF oder nur CR benutzt, ist
               gleich: heraus kommt immer genau ein \r. Die letzte
               Zeile ohne Umbruch bekommt auch keines angehaengt.
               bytesread zaehlt weiter die wirklich gelesenen
               Datei-Bytes einschliesslich CR/LF. Wer den Umbruch
               nicht will, liest mit Anzahl (get f, var, n;) oder
               in ein Bytefeld - dort wird nichts eingefuegt, damit
               Block-Lesen wie in der Demo unveraendert bleibt. */
            char c;
            long total = 0;
            int ended = 0;
            while (k < IZL_MAX_STR - 2 && ip->be.fread_(ip->be.user, o->fh, &c, 1) == 1) {
                total++;
                if (c == '\n') { ended = 1; break; }
                if (c == '\r') {
                    char c2;
                    if (ip->be.fread_(ip->be.user, o->fh, &c2, 1) == 1) {
                        if (c2 == '\n') total++;
                        else ip->be.fseek_(ip->be.user, o->fh, -1, 1);
                    }
                    ended = 1;
                    break;
                }
                buf[k++] = c;
            }
            if (ended) buf[k++] = '\r';
            ip->bytesread = (double)total;
        }
        k = text_from_dos(buf, k);
        buf[k] = 0;
        izl_vstr(&v, buf);
        izl_mfree(buf);
        k = store(ip, st, &v);
        izl_value_free(&v);
        return (int)k;
    } else {
        /* Zahl: 4 Bytes WWFixed (2 Bytes Bruch, 2 Bytes Ganzzahl), weniger
           Bytes = nur Ganzzahlteil */
        unsigned char b[4];
        long want = cnt >= 0 ? (long)cnt : 4, val;
        IzlValue v;
        double d;
        if (want > 4) { izl_err(ip, DE ? "H\232chstens 4 Bytes f\237r Zahlen" : "Type mismatch on GET.", 0, 0); return 0; }
        memset(b, 0, sizeof b);
        n = ip->be.fread_(ip->be.user, o->fh, b, want);
        ip->bytesread = (double)(n < 0 ? 0 : n);
        if (want == 4) {
            long iv = (long)(short)(b[2] | (b[3] << 8));
            d = iv + (b[0] | (b[1] << 8)) / 65536.0;
        } else {
            val = (long)b[0] | ((long)b[1] << 8) | ((long)b[2] << 16);
            d = (double)val;
        }
        memset(&v, 0, sizeof v);
        izl_vnum(&v, d);
        n = store(ip, st, &v);
        izl_value_free(&v);
        return (int)n;
    }
}

/* Ein Stueck in eine Datei schreiben und error_code setzen:
 * 0, wenn alles ankam, sonst 1. Programme koennen so selbst
 * pruefen, ob ihre Zeile wirklich in der Datei steht, statt
 * still weiterzumachen (Bernds CSV-Fund: keine Meldung, aber
 * auch keine neuen Zeilen mehr). */
static void file_write(IzlInterp *ip, IzlObject *o, const void *buf, long want)
{
    long written = ip->be.fwrite_(ip->be.user, o->fh, buf, want);
    ip->errorcode = written == want ? 0 : 1;
}

/* put in eine Datei, Gegenstueck zu file_get: ganzes
 * Bytefeld roh, Text mit Zeichensatz-Umsetzung und
 * CR+LF-Umbruch (ausfuehrlich unten), Zahl als WWFixed
 * oder mit weniger Bytes als Ganzzahl. Eine Anzahl in der
 * Anweisung begrenzt, wie viel wirklich geschrieben wird. */
static int file_put(IzlInterp *ip, IzlObject *o, Stmt *st)
{
    IzlValue v;
    double cnt = -1;
    Node *en = &ip->nodes[st->e1];
    if (!o->fh) { izl_err(ip, DE ? "Datei bei put nicht ge\232ffnet." : "File not open on PUT.", 0, 0); return 0; }
    if (st->e2 >= 0 && !eval_num(ip, st->e2, &cnt)) return 0;
    if (en->kind == N_VAR && ip->syms[en->sym].kind == S_ARR) {
        Sym *s = &ip->syms[en->sym];
        long want = cnt >= 0 ? (long)cnt : s->count;
        if (!s->isbyte) { izl_err(ip, DE ? "Nur Bytefelder als Ganzes schreiben" : "PUT byte array to non-file/text object.", 0, 0); return 0; }
        if (want > s->count) want = s->count;
        file_write(ip, o, s->bytes, want);
        return 1;
    }
    memset(&v, 0, sizeof v);
    if (!eval_ok(ip, st->e1, &v)) { izl_value_free(&v); return 0; }
    if (v.type == IZL_T_STR) {
        /* Text in eine Datei: GEOS-Zeichensatz nach DOS umsetzen
           (Gegenstueck zu get, siehe Tabellen oben), damit die
           Datei im Text-Editor richtige Umlaute zeigt. Gearbeitet
           wird auf einer Kopie im Arbeits-Puffer, der Wert der
           Variablen bleibt unveraendert. */
        long len = (long)strlen(v.str), i, start;
        char *b = ip->scratch1;
        if (len > IZL_MAX_STR - 1) len = IZL_MAX_STR - 1;
        memcpy(b, v.str, (size_t)len);
        text_to_dos(b, len);
        if (cnt >= 0 && cnt < len) len = (long)cnt;
        /* Zeilenumbruch als CR+LF schreiben (DOS-Text, wie ihn der
           Text-Editor und IZL 2 erzeugen). Im Programmtext steht
           ein Umbruch als einzelnes CR (Absatzzeichen der
           Textobjekte, so liefert ihn auch get zeilenweise); bis
           3.5 landete er als blosses CR in der Datei, und die war
           dann kein DOS-Text mehr (Bernds Fund). CR, LF und CR+LF
           im Text werden alle zu genau einem CR+LF. Wer einzelne
           Steuerbytes roh schreiben will, nimmt ein Bytefeld oder
           put mit Zahl und Anzahl - das bleibt unveraendert. */
        start = 0;
        for (i = 0; i < len; i++) {
            if (b[i] == '\r' || b[i] == '\n') {
                if (i > start)
                    file_write(ip, o, b + start, i - start);
                file_write(ip, o, "\r\n", 2);
                if (b[i] == '\r' && i + 1 < len && b[i + 1] == '\n') i++;
                start = i + 1;
            }
        }
        if (len > start)
            file_write(ip, o, b + start, len - start);
    } else {
        unsigned char b[4];
        long want = cnt >= 0 ? (long)cnt : 4, iv;
        double d = v.num;
        if (want > 4) { izl_value_free(&v); izl_err(ip, DE ? "H\232chstens 4 Bytes f\237r Zahlen" : "Type mismatch", 0, 0); return 0; }
        if (want == 4) {
            double fl = floor(d);
            long fr = (long)floor((d - fl) * 65536.0 + 0.5);
            iv = (long)fl;
            if (fr > 65535L) { fr = 0; iv++; }
            b[0] = (unsigned char)(fr & 255); b[1] = (unsigned char)((fr >> 8) & 255);
            b[2] = (unsigned char)(iv & 255); b[3] = (unsigned char)((iv >> 8) & 255);
        } else {
            iv = (long)d;
            b[0] = (unsigned char)(iv & 255); b[1] = (unsigned char)((iv >> 8) & 255);
            b[2] = (unsigned char)((iv >> 16) & 255); b[3] = 0;
        }
        file_write(ip, o, b, want);
    }
    izl_value_free(&v);
    return 1;
}

/* ---- Funktion ausfuehren -------------------------------------------- */

static int run_function(IzlInterp *ip, int fsym);

/* Anweisungen ab pc ausfuehren, bis ein ST_RETURN (Funktions-
 * ende) oder ein Fehler kommt; Rueckgabe 1 = normal zu Ende.
 * pc ist die laufende Anweisungsnummer; Spruenge setzen ihn
 * auf das vorbereitete Ziel, sonst geht es eine weiter.
 * ip->steps ist ein Budget je Ereignis gegen Endlosschleifen:
 * Jede Anweisung kostet einen Schritt, bei 0 ist Schluss mit
 * Meldung statt Haenger. Die Zeilennummer wird vor jeder
 * Anweisung gesetzt, damit Meldungen stimmen; im Trace-Modus
 * wird jede Anweisung mit Zeile und Art gemeldet (die Namen
 * stehen in der Reihenfolge der ST_...-Nummern). */
static int exec(IzlInterp *ip, int pc)
{
    while (!ip->stopped) {
        Stmt *st = &ip->stmts[pc];
        int obj = -1;
        ip->line = st->line;
        if (--ip->steps < 0) {
            izl_err(ip, DE ? "Programm l\212uft zu lange (Endlosschleife?) und wurde abgebrochen"
                           : "Program runs too long (endless loop?) and was stopped", 0, 0);
            return 0;
        }
        if (ip->trace) {
            static const char *kn[] = { "nop", "assign", "if", "else", "end_if", "while", "end_while",
                "call", "get", "put", "append", "hide", "show", "set", "draw", "fill", "move", "timer",
                "play", "open", "close", "seek", "copy", "rename", "delete", "setdir", "end" };
            char *t = ip->scratch1, num[16];
            izl_num_to_str((double)st->line, num, 0, 0);
            izl_strlcpy(t, num, 80);
            izl_strlcpy(t + strlen(t), ": ", 4);
            izl_strlcpy(t + strlen(t), kn[st->kind], 20);
            izl_msg(ip, 2, t);
        }
        switch (st->kind) {
        case ST_NOP: case ST_ENDIF: break;
        case ST_RETURN: return 1;
        /* Zuweisung: Ausdruck auswerten und ins Ziel schreiben.
         * Ohne Ziel ist es die eval-Anweisung, die nur wegen
         * ihrer Wirkung (z. B. EVAL mit Seiteneffekt) laeuft. */
        case ST_ASSIGN: {
            IzlValue v;
            memset(&v, 0, sizeof v);
            if (!eval_ok(ip, st->e1, &v)) { izl_value_free(&v); return 0; }
            /* Ziel: Symbol oder interne Variable (st->sub); bei der
             * reinen eval-Anweisung gibt es gar kein Ziel. */
            if ((st->sym >= 0 || st->sub) && !store(ip, st, &v)) { izl_value_free(&v); return 0; }
            izl_value_free(&v);
            break;
        }
        /* Bedingung: 0 ist falsch und springt ans vorbereitete
         * Ziel (else, hinter end_if oder hinter die Schleife),
         * alles andere laeuft einfach in den Block hinein.
         * else und end_while sind reine Spruenge. */
        case ST_IF: case ST_WHILE: {
            double d;
            if (!eval_num(ip, st->e1, &d)) return 0;
            if (d == 0.0) { pc = st->jump; continue; }
            break;
        }
        case ST_ELSE: pc = st->jump; continue;
        case ST_ENDWHILE: pc = st->jump; continue;
        case ST_CALL:
            if (!run_function(ip, st->sym)) return 0;
            break;
        /* get aus einem Objekt (Datei ist oben schon erledigt):
         * Den aktuellen Inhalt holt das Backend (readobj), weil
         * der Benutzer ihn geaendert haben kann; sonst gilt der
         * gespeicherte Inhalt. Bei filesel wird danach curdir
         * aufgefrischt. Dann wird je nach Zielart umgewandelt:
         * Bytefeld roh, Zahlenziel als Zahl gelesen (leer = 0,
         * sonst Meldung), Textziel als Text. */
        case ST_GET: {
            IzlObject *o;
            if (!resolve_obj(ip, st->e3, st->jump, &obj)) return 0;
            o = &ip->objs[obj];
            if (o->type == IZL_O_FILE) { if (!file_get(ip, o, st)) return 0; break; }
            {
                char *buf = ip->scratch1;
                IzlValue v;
                /* Ziel kann eine interne Variable sein (kein Symbol);
                 * bytesread/error_code sind Zahlenvariablen. */
                Sym *s = st->sym >= 0 ? &ip->syms[st->sym] : 0;
                int ok;
                memset(&v, 0, sizeof v);
                if (o->type == IZL_O_FRAME || o->type == IZL_O_GRAPHIC) {
                    izl_err(ip, DE ? "Von diesem Objekt kann nicht gelesen werden" : "Invalid object for GET", 0, 0);
                    return 0;
                }
                if (ip->be.readobj && (o->type == IZL_O_TEXT || o->type == IZL_O_VALUE || o->type == IZL_O_FILESEL)
                    && ip->be.readobj(ip->be.user, ip, obj, buf, IZL_MAX_STR)) {
                    if (o->type == IZL_O_FILESEL) {
                        if (ip->be.setdir) ip->be.setdir(ip->be.user, 0, ip->curdir, sizeof ip->curdir);
                    }
                } else if (o->type == IZL_O_VALUE && o->content.type == IZL_T_NUM) {
                    izl_num_to_str(o->content.num, buf, -1, 0);
                } else izl_tostr(ip, &o->content, buf, IZL_MAX_STR);
                if (s && s->kind == S_ARR && s->isbyte && st->idx < 0) {
                    int k, l = (int)strlen(buf);
                    if (l > s->count) { izl_err(ip, DE ? "Text zu lang f\237r Bytefeld." : "Text too large for byte array.", 0, 0); return 0; }
                    for (k = 0; k < l; k++) s->bytes[k] = (unsigned char)buf[k];
                    break;
                }
                if (!s || s->vtype == IZL_T_NUM || (o->type == IZL_O_VALUE && s->vtype != IZL_T_STR)) {
                    double d;
                    if (!izl_str_to_num(buf, &d, &ip->loc)) {
                        if (buf[0]) { izl_err(ip, DE ? "Eingabe ist keine Zahl (get)." : "Type mismatch on GET.", 0, 0); return 0; }
                        d = 0;
                    }
                    izl_vnum(&v, d);
                } else izl_vstr(&v, buf);
                ok = store(ip, st, &v);
                izl_value_free(&v);
                if (!ok) return 0;
            }
            break;
        }
        /* put/append in ein Objekt (Datei oben erledigt).
         * Zwei Wege: have_text sammelt alles, was als Text ins
         * Objekt geht (append immer, put mit Anzahl, Bytefeld);
         * der andere Weg schreibt den Wert selbst, bei value
         * als Zahl. append haengt den neuen Text an den alten
         * Inhalt an, put ersetzt ihn. Danach obj_update, damit
         * die Oberflaeche neu zeichnet. */
        case ST_PUT: case ST_APPEND: {
            IzlObject *o;
            IzlValue v;
            if (!resolve_obj(ip, st->sym, st->idx, &obj)) return 0;
            o = &ip->objs[obj];
            if (o->type == IZL_O_FILE) {
                if (st->kind == ST_APPEND) { izl_err(ip, DE ? "append nur f\237r Textobjekte." : "APPEND only valid for text objects.", 0, 0); return 0; }
                if (!file_put(ip, o, st)) return 0;
                break;
            }
            if (o->type == IZL_O_FRAME || o->type == IZL_O_GRAPHIC) {
                izl_err(ip, DE ? "put an dieses Objekt nicht m\232glich" : "Unknown object for PUT", 0, 0);
                return 0;
            }
            memset(&v, 0, sizeof v);
            {
                /* Anzahl hinter dem Ausdruck, z. B. in
                 * "append lines, rawbuf, bytesread;": Sie begrenzt,
                 * wie viele Bytes/Zeichen wirklich uebernommen werden.
                 * Ein Bytefeld als Ganzes ist kein Ausdruckswert
                 * ("Feld ohne Index"), darum wird es hier wie bei
                 * put in eine Datei gesondert behandelt. */
                double cnt = -1;
                Node *en = &ip->nodes[st->e1];
                char *b = ip->scratch1;
                int have_text = 0;
                if (st->e2 >= 0 && !eval_num(ip, st->e2, &cnt)) return 0;
                if (en->kind == N_VAR && ip->syms[en->sym].kind == S_ARR) {
                    Sym *s = &ip->syms[en->sym];
                    long want, k;
                    if (!s->isbyte) { izl_err(ip, DE ? "Nur Bytefelder als Ganzes schreiben" : "PUT byte array to non-file/text object.", 0, 0); return 0; }
                    if (o->type == IZL_O_VALUE) { izl_err(ip, DE ? "Bytefeld kann nicht in ein value-Objekt" : "Byte array cannot go into a value object", 0, 0); return 0; }
                    want = cnt >= 0 ? (long)cnt : s->count;
                    if (want > s->count) want = s->count;
                    if (want > IZL_MAX_STR - 1) want = IZL_MAX_STR - 1;
                    if (want < 0) want = 0;
                    /* Textobjekte halten C-Zeichenketten: Ein Nullbyte
                     * im Feld beendet den uebernommenen Abschnitt.
                     * 3.7 (Bernds BYTEFELD-Fund): Die Bytes stammen
                     * fast immer aus einer DOS-Textdatei (get f,
                     * puffer, n) und stehen in CP850; das Textobjekt
                     * zeigt den GEOS-Zeichensatz. Darum wie beim
                     * zeilenweisen get von DOS nach GEOS wandeln
                     * (text_from_dos: Umlaute, CR+LF zu einem Umbruch),
                     * sonst stehen die Umlaute falsch im Feld.
                     * Bytefelder in Dateien bleiben roh. */
                    for (k = 0; k < want && s->bytes[k]; k++) b[k] = (char)s->bytes[k];
                    k = text_from_dos(b, k);
                    /* CR+LF der DOS-Datei ist im Textobjekt ein
                     * Umbruch (CR); ein einzelnes LF ebenso. */
                    {
                        long srcPos, dstPos = 0;
                        for (srcPos = 0; srcPos < k; srcPos++) {
                            if (b[srcPos] == '\r' && srcPos + 1 < k && b[srcPos + 1] == '\n') srcPos++;
                            else if (b[srcPos] == '\n') b[srcPos] = '\r';
                            b[dstPos++] = b[srcPos];
                        }
                        k = dstPos;
                    }
                    b[k] = 0;
                    have_text = 1;
                } else {
                    if (!eval_ok(ip, st->e1, &v)) { izl_value_free(&v); return 0; }
                    if (st->kind == ST_APPEND || (cnt >= 0 && o->type != IZL_O_VALUE)) {
                        if (v.type == IZL_T_NUM) izl_num_to_str(v.num, b, -1, &ip->numloc);
                        else izl_tostr(ip, &v, b, IZL_MAX_STR);
                        if (cnt >= 0 && cnt < (double)strlen(b)) b[(long)cnt < 0 ? 0 : (long)cnt] = 0;
                        have_text = 1;
                    }
                }
                if (have_text) {
                    if (st->kind == ST_APPEND) {
                        char *a = ip->scratch2;
                        int la;
                        izl_obj_text(ip, obj, a, IZL_MAX_STR);
                        la = (int)strlen(a);
                        izl_strlcpy(a + la, b, IZL_MAX_STR - la);
                        izl_vstr(&o->content, a);
                    } else izl_vstr(&o->content, b);
                    izl_value_free(&v);
                    obj_update(ip, obj);
                    break;
                }
            }
            if (o->type == IZL_O_VALUE) {
                double d;
                if (!izl_tonum(ip, &v, &d) && !(v.type == IZL_T_STR && izl_str_to_num(v.str, &d, &ip->loc))) {
                    izl_value_free(&v);
                    izl_err(ip, DE ? "Zahl erwartet (value-Objekt)" : "Type mismatch on PUT", 0, 0);
                    return 0;
                }
                izl_vnum(&o->content, d);
            } else izl_vcopy(&o->content, &v);
            izl_value_free(&v);
            obj_update(ip, obj);
            break;
        }
        /* Sichtbarkeit umschalten und dem Backend melden;
         * versteckte Objekte loesen auch keinen Timer aus
         * (izl_timer_fired). */
        case ST_HIDE: case ST_SHOW:
            if (!resolve_obj(ip, st->sym, st->idx, &obj)) return 0;
            ip->objs[obj].visible = st->kind == ST_SHOW;
            if (ip->be.visible) ip->be.visible(ip->be.user, ip, obj, st->kind == ST_SHOW);
            break;
        /* set auf einem graphic-Objekt: Stiftposition, Farben
         * oder Stiftbreite (sub-Nummern aus func_statement).
         * Die Werte bleiben im Objekt stehen und gelten fuer
         * die folgenden draw/fill-Anweisungen. */
        case ST_SET: {
            IzlObject *o;
            IzlValue v;
            if (!resolve_obj(ip, st->sym, st->idx, &obj)) return 0;
            o = &ip->objs[obj];
            if (o->type != IZL_O_GRAPHIC) { izl_err(ip, DE ? "set nur f\237r graphic-Objekte" : "Bad object for SET.", 0, 0); return 0; }
            if (st->sub == 0) {
                double x, y;
                if (!eval_num(ip, st->e1, &x) || !eval_num(ip, st->e2, &y)) return 0;
                o->penx = (int)floor(x + 0.5); o->peny = (int)floor(y + 0.5);
            } else if (st->sub == 3) {
                double x;
                if (!eval_num(ip, st->e1, &x)) return 0;
                /* set ..., pen_width, wert: Strichstaerke in Pixeln.
                   Sie gilt ab dem naechsten draw-Befehl fuer Linien und
                   fuer die Umrisse von Rechteck und Ellipse; gefuellte
                   Formen (fill) haben keinen Strich und bleiben gleich.
                   0 oder negativ waere unsichtbar und wird darum 1,
                   mehr als 255 passt nicht in das Byte, in dem die
                   Oberflaeche die Staerke je Zeichenbefehl speichert.
                   Darum schon hier im Kern auf 1..255 begrenzen, damit
                   Kern, Oberflaeche und Host denselben Wert sehen und
                   kein Programm mit einem Riesenwert Schaden anrichtet. */
                o->penw = (int)x;
                if (o->penw < 1) o->penw = 1;
                if (o->penw > 255) o->penw = 255;
            } else {
                memset(&v, 0, sizeof v);
                if (!eval_ok(ip, st->e1, &v)) { izl_value_free(&v); return 0; }
                if (st->sub == 1) o->pencolor = color_of(ip, &v); else o->fillcolor = color_of(ip, &v);
                izl_value_free(&v);
            }
            break;
        }
        /* Form zeichnen oder fuellen, ab der Stiftposition.
         * Nur eine Linie bewegt den Stift ans Linienende
         * weiter, damit man Streckenzuege aus einzelnen Linien
         * bauen kann; Rechteck und Ellipse lassen ihn stehen.
         * Das Zeichnen selbst macht das Backend. */
        case ST_DRAW: case ST_FILL: {
            IzlObject *o;
            double w, h;
            int iw, ih;
            if (!resolve_obj(ip, st->sym, st->idx, &obj)) return 0;
            o = &ip->objs[obj];
            if (o->type != IZL_O_GRAPHIC) { izl_err(ip, DE ? "draw/fill nur f\237r graphic-Objekte" : "Bad object for draw/fill/move.", 0, 0); return 0; }
            if (st->kind == ST_FILL && st->sub == 0) { izl_err(ip, DE ? "Linien k\232nnen nicht gef\237llt werden" : "Bad draw/fill shape name.", 0, 0); return 0; }
            if (!eval_num(ip, st->e1, &w) || !eval_num(ip, st->e2, &h)) return 0;
            iw = (int)floor(w + 0.5); ih = (int)floor(h + 0.5);
            if (ip->be.draw) ip->be.draw(ip->be.user, ip, obj, st->sub, st->kind == ST_FILL, o->penx, o->peny, iw, ih);
            if (st->sub == 0) { o->penx += iw; o->peny += ih; }
            break;
        }
        /* Objekt an eine neue Position setzen; IZL_F_POS sagt
         * der Oberflaeche, dass die Lage ausdruecklich gemeint
         * ist und nicht automatisch angeordnet werden soll. */
        case ST_MOVE: {
            double x, y;
            if (!resolve_obj(ip, st->sym, st->idx, &obj)) return 0;
            if (!eval_num(ip, st->e1, &x) || !eval_num(ip, st->e2, &y)) return 0;
            ip->objs[obj].x = (int)x; ip->objs[obj].y = (int)y;
            ip->objs[obj].flags |= IZL_F_POS;
            if (ip->be.moveobj) ip->be.moveobj(ip->be.user, ip, obj);
            break;
        }
        /* Timer auf ein Objekt setzen: Nach der Zeit loest das
         * Backend die Funktion des Objekts aus, als waere es
         * angeklickt worden. Nur anklickbare Arten duerfen das. */
        case ST_TIMER: {
            double t;
            int ty;
            if (!resolve_obj(ip, st->sym, st->idx, &obj)) return 0;
            ty = ip->objs[obj].type;
            if (ty != IZL_O_BUTTON && ty != IZL_O_MENUITEM && ty != IZL_O_FILESEL) {
                izl_err(ip, DE ? "timer nur f\237r button, menu_item, filesel" : "Error setting timer", 0, 0);
                return 0;
            }
            if (!eval_num(ip, st->e1, &t)) return 0;
            if (ip->be.timer) ip->be.timer(ip->be.user, ip, obj, (long)t);
            break;
        }
        /* Klang abspielen: sub != 0 ist ein eingebauter Klang
         * (Nummer in soundnames), sonst ist der Ausdruck ein
         * Dateiname - oder doch ein Klangname als Text, das
         * entscheidet der zweite Parameter ans Backend. */
        case ST_PLAY:
            if (st->sub) { if (ip->be.play) ip->be.play(ip->be.user, soundnames[st->sub - 1], 1); }
            else {
                char *f = ip->scratch1;
                if (!eval_str(ip, st->e1, f, 260)) return 0;
                if (ip->be.play) ip->be.play(ip->be.user, f, kw_index(soundnames, f) >= 0);
            }
            break;
        /* Datei oeffnen: Eine noch offene Datei desselben
         * Objekts wird vorher geschlossen. errorcode bekommt
         * den Fehler des Backends (0 = gut); schlaegt das
         * Oeffnen fehl, bricht die Funktion mit Meldung ab. */
        case ST_OPEN: {
            char *f = ip->scratch1;
            int err = 0;
            IzlObject *o;
            if (!resolve_obj(ip, st->sym, st->idx, &obj)) return 0;
            o = &ip->objs[obj];
            if (o->type != IZL_O_FILE) { izl_err(ip, DE ? "open nur f\237r file-Objekte" : "Non-file used in file op", 0, 0); return 0; }
            if (!eval_str(ip, st->e1, f, 260)) return 0;
            if (o->fh && ip->be.fclose_) { ip->be.fclose_(ip->be.user, o->fh); o->fh = 0; }
            o->fh = ip->be.fopen_ ? ip->be.fopen_(ip->be.user, f, &err) : 0;
            ip->errorcode = err;
            /* \205 ist das grosse Oe im GEOS-Zeichensatz (\232 waere
               das kleine oe, \231 ein o mit Zirkumflex - genau der
               Fehler, den Bernd im Forum gezeigt hat). */
            if (!o->fh) { izl_err(ip, DE ? "Fehler beim \205ffnen von %s" : "Error opening %s", f, 0); return 0; }
            break;
        }
        case ST_CLOSE: {
            IzlObject *o;
            if (!resolve_obj(ip, st->sym, st->idx, &obj)) return 0;
            o = &ip->objs[obj];
            if (o->type != IZL_O_FILE) { izl_err(ip, DE ? "close nur f\237r file-Objekte" : "Object for close: %s, is not file.", ip->syms[o->sym].name, 0); return 0; }
            if (o->fh && ip->be.fclose_) ip->be.fclose_(ip->be.user, o->fh);
            o->fh = 0;
            break;
        }
        /* Dateiposition setzen: sub sagt, ab wo (Anfang, hier,
         * Ende). Bei seek_end ist der Wert der Abstand vom
         * Ende und wird darum negiert uebergeben. */
        case ST_SEEK: {
            IzlObject *o;
            double d;
            if (!resolve_obj(ip, st->sym, st->idx, &obj)) return 0;
            o = &ip->objs[obj];
            if (!o->fh) { izl_err(ip, DE ? "Datei bei seek nicht ge\232ffnet." : "File not open on SEEK.", 0, 0); return 0; }
            if (!eval_num(ip, st->e1, &d)) return 0;
            if (st->sub == 2) d = -d;  /* seek_end: Abstand vom Ende */
            ip->errorcode = ip->be.fseek_(ip->be.user, o->fh, (long)d, st->sub);
            break;
        }
        /* Datei kopieren/umbenennen/loeschen und Verzeichnis
         * wechseln: alles Backend-Arbeit, der Kern meldet nur
         * das Ergebnis in errorcode zurueck, statt abzubrechen -
         * Programme duerfen Fehler hier selbst behandeln. */
        case ST_COPY: case ST_RENAME: {
            char *a = ip->scratch1, *b = ip->scratch2;
            if (!eval_str(ip, st->e1, a, 260) || !eval_str(ip, st->e2, b, 260)) return 0;
            if (st->kind == ST_COPY) ip->errorcode = ip->be.fcopy ? ip->be.fcopy(ip->be.user, a, b) : 1;
            else ip->errorcode = ip->be.frename ? ip->be.frename(ip->be.user, a, b) : 1;
            break;
        }
        case ST_DELETE: {
            char *a = ip->scratch1;
            if (!eval_str(ip, st->e1, a, 260)) return 0;
            ip->errorcode = ip->be.fdelete ? ip->be.fdelete(ip->be.user, a) : 1;
            break;
        }
        case ST_SETDIR: {
            char *a = ip->scratch1;
            if (!eval_str(ip, st->e1, a, 260)) return 0;
            ip->errorcode = ip->be.setdir ? ip->be.setdir(ip->be.user, a, ip->curdir, sizeof ip->curdir) : 1;
            break;
        }
        }
        pc++;
    }
    return 0;
}

/* Eine Funktion ausfuehren, mit Tiefenbegrenzung gegen
 * endlose Rekursion: Mehr als IZL_MAX_CALLDEPTH verschachtelte
 * call geben eine Meldung statt eines Absturzes. Die Tiefe
 * wird auch bei Fehlern wieder heruntergezaehlt. */
static int run_function(IzlInterp *ip, int fsym)
{
    int r;
    if (fsym < 0 || ip->syms[fsym].fstart < 0) {
        izl_err(ip, DE ? "Funktion %s nicht gefunden" : "Function %s not found", fsym >= 0 ? ip->syms[fsym].name : "?", 0);
        return 0;
    }
    if (ip->depth >= IZL_MAX_CALLDEPTH) {
        izl_err(ip, DE ? "call zu tief verschachtelt!" : "CALL invocations too deep!", 0, 0);
        return 0;
    }
    ip->depth++;
    r = exec(ip, ip->syms[fsym].fstart);
    ip->depth--;
    return r;
}

/* ===================================================================== */
/*  Oeffentliche Schnittstelle                                           */
/* ===================================================================== */

/* Programm starten: Gibt es eine Funktion "startup", laeuft
 * sie einmal ohne ausloesendes Objekt. Schrittbudget und
 * Fehlerzustand werden frisch gesetzt, damit ein Neustart
 * nach einem Fehler wieder geht. */
int izl_start(IzlInterp *ip)
{
    int fs = izl_sym_find_kind(ip, "startup", S_FUNC);
    if (ip->haserr) return 1;
    if (fs >= 0 && ip->syms[fs].fstart >= 0) {
        ip->invoker = -1;
        ip->haserr = 0;
        ip->steps = IZL_MAX_STEPS;
        run_function(ip, fs);
        ip->line = 0;
        return ip->haserr;
    }
    return 0;
}

/* Ereignis eines Objekts ausfuehren (Klick, Menue, Timer):
 * Funktion ist die mit invokes gesetzte oder sonst die
 * gleichnamige Funktion. invoker wird fuer die Dauer gesetzt
 * und danach wiederhergestellt, damit verschachtelte Aufrufe
 * (call in einer Ereignisfunktion) den Ausloeser nicht
 * verlieren. Gibt es keine Funktion, ist das eine Meldung,
 * kein stilles Nichts. */
int izl_invoke(IzlInterp *ip, int obj)
{
    IzlObject *o;
    int fs, save;
    if (obj < 0 || obj >= ip->nobjs || ip->stopped) return 1;
    o = &ip->objs[obj];
    fs = o->invokes >= 0 ? o->invokes : izl_sym_find_kind(ip, ip->syms[o->sym].name, S_FUNC);
    if (fs < 0 || ip->syms[fs].fstart < 0) {
        char n[64];
        izl_strlcpy(n, izl_obj_name(ip, obj), sizeof n);
        ip->line = 0;
        izl_err(ip, DE ? "Keine Funktion f\237r Objekt: %s" : "No function associated with object: %s", n, 0);
        return 1;
    }
    save = ip->invoker;
    ip->invoker = obj;
    ip->haserr = 0;
    ip->steps = IZL_MAX_STEPS;
    run_function(ip, fs);
    ip->invoker = save;
    ip->line = 0;
    return ip->haserr;
}

int izl_timer_fired(IzlInterp *ip, int obj)
{
    if (obj < 0 || obj >= ip->nobjs) return 1;
    if (!ip->objs[obj].visible) return 0;   /* versteckte Objekte loesen nicht aus */
    return izl_invoke(ip, obj);
}

void izl_set_trace(IzlInterp *ip, int on) { ip->trace = on; }
void izl_stop(IzlInterp *ip) { ip->stopped = 1; }
int izl_obj_count(IzlInterp *ip) { return ip->nobjs; }
IzlObject *izl_obj(IzlInterp *ip, int obj) { return (obj >= 0 && obj < ip->nobjs) ? &ip->objs[obj] : 0; }
int izl_has_error(IzlInterp *ip) { return ip->haserr; }
const char *izl_last_error(IzlInterp *ip) { return ip->lasterr; }

/* Anzeigename eines Objekts, bei Feldern mit Index wie
 * "knopf[3]". Achtung: Der Puffer ist statisch, der naechste
 * Aufruf ueberschreibt das Ergebnis - wer es laenger braucht,
 * muss es kopieren. */
const char *izl_obj_name(IzlInterp *ip, int obj)
{
    static char buf[IZL_MAX_NAME + 16];
    IzlObject *o = &ip->objs[obj];
    izl_strlcpy(buf, ip->syms[o->sym].name, sizeof buf);
    if (o->index >= 0) {
        char num[12];
        int l = (int)strlen(buf);
        izl_num_to_str((double)o->index, num, 0, 0);
        buf[l++] = '[';
        izl_strlcpy(buf + l, num, 12);
        l = (int)strlen(buf);
        buf[l++] = ']';
        buf[l] = 0;
    }
    return buf;
}

/* Objekt ueber Name und Index finden, fuer die Oberflaeche.
 * Bei doppelten Namen gewinnt das zuerst definierte. */
int izl_find_obj(IzlInterp *ip, const char *name, int index)
{
    int s = izl_sym_find_kind(ip, name, S_OBJ);
    if (s < 0) return -1;
    if (ip->syms[s].count) {
        if (index < 0 || index >= ip->syms[s].count) return -1;
        return ip->syms[s].first + index;
    }
    return ip->syms[s].first;
}

/* Anzeigetext: Zahlen im Format der Sprachversion */
void izl_obj_text(IzlInterp *ip, int obj, char *buf, int max)
{
    IzlObject *o = &ip->objs[obj];
    if (o->content.type == IZL_T_NUM) {
        char t[64];
        izl_num_to_str(o->content.num, t, -1, &ip->numloc);
        izl_strlcpy(buf, t, max);
    } else izl_tostr(ip, &o->content, buf, max);
}

/* Variablenwert als Text fuer Tests und Fehlersuche: Text in
 * Anfuehrungszeichen, Felder in geschweiften Klammern mit
 * Semikolon dazwischen. Interne Variablen werden oben
 * gesondert behandelt, weil sie kein Symbol haben. */
const char *izl_var_dump(IzlInterp *ip, const char *name, char *buf, int max)
{
    int s = izl_sym_find(ip, name);
    if (s < 0) {
        /* Interne Variablen haben kein Symbol, sollen in der
         * Testausgabe aber trotzdem ihren Wert zeigen. */
        int bv = izl_bvar_lookup(name);
        IzlValue v;
        if (!bv) { izl_strlcpy(buf, "?", max); return buf; }
        memset(&v, 0, sizeof v);
        if (bv == BV_BYTESREAD) izl_vnum(&v, ip->bytesread);
        else if (bv == BV_ERRORCODE) izl_vnum(&v, ip->errorcode);
        else if (bv == BV_CURDIR) izl_vstr(&v, ip->curdir);
        else if (bv == BV_INVOKERSUB)
            izl_vnum(&v, ip->invoker >= 0 && ip->objs[ip->invoker].index >= 0
                         ? (double)ip->objs[ip->invoker].index : 0.0);
        else izl_vstr(&v, ip->invoker >= 0 ? ip->syms[ip->objs[ip->invoker].sym].name : "");
        if (v.type == IZL_T_STR) {
            int l;
            buf[0] = '"';
            izl_strlcpy(buf + 1, v.str ? v.str : "", max - 2);
            l = (int)strlen(buf);
            if (l < max - 1) { buf[l] = '"'; buf[l + 1] = 0; }
        } else izl_tostr(ip, &v, buf, max);
        izl_value_free(&v);
        return buf;
    }
    if (ip->syms[s].kind == S_VAR) {
        if (ip->syms[s].val.type == IZL_T_STR) {
            int l;
            buf[0] = '"';
            izl_strlcpy(buf + 1, ip->syms[s].val.str ? ip->syms[s].val.str : "", max - 2);
            l = (int)strlen(buf);
            if (l < max - 1) { buf[l] = '"'; buf[l + 1] = 0; }
        } else izl_tostr(ip, &ip->syms[s].val, buf, max);
    } else {
        Sym *sy = &ip->syms[s];
        int i, l = 0;
        buf[l++] = '{';
        for (i = 0; i < sy->count && l < max - 40; i++) {
            char t[64];
            if (i) { buf[l++] = ';'; buf[l++] = ' '; }
            if (sy->isbyte) izl_num_to_str((double)sy->bytes[i], t, 0, 0);
            else izl_tostr(ip, &sy->arr[i], t, sizeof t);
            izl_strlcpy(buf + l, t, max - l);
            l = (int)strlen(buf);
        }
        buf[l++] = '}';
        buf[l] = 0;
    }
    return buf;
}
