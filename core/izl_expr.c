/*
 * IZL 3 - Ausdruecke: Zerlegen und Auswerten
 *
 * Vorrang und Schreibweise folgen der GEOS-Parse-Library, die IZL 2.0
 * benutzt hat (Library/Parse, opPrecedenceTable):
 *   Vorzeichen -, Prozent %   170
 *   ^                         140
 *   *  /                      110
 *   %  (Rest)                  80
 *   +  -  &                    50
 *   =  <>  <  >  <=  >=        20
 * Anders als die Parse-Library haengt hier nichts von den
 * GEOS-Einstellungen ab: Dezimalpunkt "." und Argumenttrenner "," gelten
 * immer. Das behebt das Zahlenproblem unter deutschem GEOS.
 *
 * Copyright 2026 Johannes Moeller, Apache License 2.0
 */
/*
 * So haengt diese Datei zusammen:
 * Beim Laden wird jeder Ausdruck einmal in einen Knotenbaum uebersetzt
 * (izl_parse_expr -> parse_binary/parse_unary/parse_primary). Die
 * Knoten liegen in einem festen Vorrat (ip->nodes, hoechstens
 * IZL_MAX_NODES); ein Knoten verweist ueber Nummern (a, b, next) auf
 * seine Kinder, nicht ueber Zeiger. Darum bleibt der Baum gueltig,
 * auch wenn der Interpreter zwischendurch Speicher bewegt, und er
 * laesst sich ohne Freigabe-Logik einfach verwerfen.
 * Beim Ausfuehren wertet izl_eval denselben Baum immer wieder aus;
 * geaendert wird er dabei nicht. Fehler in einem Teilausdruck werden
 * als Fehlerwert (IZL_T_ERR) nach oben gereicht statt als Abbruch,
 * damit z. B. ISERR(...) sie abfangen kann.
 * Der Lesezeiger ip->p laeuft dabei ueber den Quelltext, ip->line
 * zaehlt die Zeilen fuer Fehlermeldungen mit.
 */
#include <string.h>
#include <math.h>
#include "izl_int.h"

/* Eigene Zeichenpruefung statt <ctype.h>: Die haengt von der
 * eingestellten Sprache ab und kennt den GEOS-Zeichensatz nicht.
 * Namen duerfen nur aus ASCII-Buchstaben und "_" bestehen, darum
 * genuegt dieser enge Bereich und ist ueberall gleich. */
static int isalpha_(int c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; }
static int isdigit_(int c) { return c >= '0' && c <= '9'; }

/* Alles ueberspringen, was zwischen zwei Zeichen des Programms
 * stehen darf: Leerzeichen, Tabulatoren, Zeilenenden und
 * "#"-Kommentare bis zum Zeilenende. Nur das "\n" zaehlt die
 * Zeilennummer hoch; "\r" allein (DOS-Text) wird still ueberlesen,
 * damit CR+LF nicht doppelt zaehlt. 12 (Seitenvorschub) und 26
 * (DOS-Dateiende) gelten ebenfalls als Leerraum, damit alte
 * Dateien mit solchen Resten noch laden. */
void izl_skip_ws(IzlInterp *ip)
{
    for (;;) {
        char c = *ip->p;
        if (c == '\n') { ip->line++; ip->p++; }
        else if (c == ' ' || c == '\t' || c == '\r' || c == 12 || c == 26) ip->p++;
        else if (c == '#') { while (*ip->p && *ip->p != '\n') ip->p++; }
        else break;
    }
}

/* Einen Namen lesen: Buchstabe oder "_" am Anfang, danach auch
 * Ziffern. Ein "$" darf im Namen stehen (alte Programme nennen
 * Textvariablen gern z. B. "name$"). Ist der Name laenger als
 * IZL_MAX_NAME, wird er abgeschnitten, aber trotzdem ganz
 * ueberlesen, damit der Lesezeiger hinter dem Namen steht.
 * Rueckgabe 0 heisst: hier steht kein Name. */
int izl_read_name(IzlInterp *ip, char *buf)
{
    int n = 0;
    izl_skip_ws(ip);
    if (!isalpha_((unsigned char)*ip->p)) { buf[0] = 0; return 0; }
    while (isalpha_((unsigned char)*ip->p) || isdigit_((unsigned char)*ip->p) || *ip->p == '$') {
        if (n < IZL_MAX_NAME) buf[n++] = *ip->p;
        ip->p++;
    }
    buf[n] = 0;
    return n;
}

/* Variablen, Objekte und Funktionen haben getrennte Namensraeume:
 * "button deal" und "function deal" gehoeren zusammen. */
int izl_sym_find_kind(IzlInterp *ip, const char *name, int kind)
{
    int i;
    for (i = 0; i < ip->nsyms; i++) {
        int k = ip->syms[i].kind;
        if (kind == S_VAR ? (k == S_VAR || k == S_ARR) : k == kind)
            if (izl_stricmp(ip->syms[i].name, name) == 0) return i;
    }
    return -1;
}

int izl_sym_find(IzlInterp *ip, const char *name)
{
    return izl_sym_find_kind(ip, name, S_VAR);
}

/* Die internen Variablen der Sprache. Sie haben kein eigenes
 * Symbol, sondern eine BV_...-Nummer; gelesen werden sie in
 * izl_eval (N_BVAR), geschrieben nur bytesread und error_code
 * (siehe bvar_writable in izl_run.c). Rueckgabe 0 = kein Treffer,
 * darum beginnen die BV_...-Werte bei 1. */
int izl_bvar_lookup(const char *name)
{
    if (!izl_stricmp(name, "invoker")) return BV_INVOKER;
    if (!izl_stricmp(name, "invokersub")) return BV_INVOKERSUB;
    if (!izl_stricmp(name, "bytesread")) return BV_BYTESREAD;
    if (!izl_stricmp(name, "error_code")) return BV_ERRORCODE;
    if (!izl_stricmp(name, "curdir")) return BV_CURDIR;
    return 0;
}

/* Naechsten freien Knoten aus dem Vorrat holen und leer
 * zurueckgeben. a/b/next/sym stehen auf -1 ("nichts"), damit der
 * Aufrufer nur fuellen muss, was seine Knotenart braucht.
 * Ist der Vorrat voll, ist das ein Ladefehler mit Meldung;
 * Rueckgabe -1 muss jeder Aufrufer weiterreichen. */
static int new_node(IzlInterp *ip, int kind)
{
    Node *n;
    if (ip->nnodes >= IZL_MAX_NODES) {
        izl_err(ip, ip->loc.german ? "Ausdruck zu lang." : "Expr too long.", 0, 0);
        return -1;
    }
    n = &ip->nodes[ip->nnodes];
    memset(n, 0, sizeof *n);
    n->kind = (unsigned char)kind;
    n->a = n->b = n->next = n->sym = -1;
    return ip->nnodes++;
}

static int parse_binary(IzlInterp *ip, int minprec);

/* Zahl aus dem Quelltext lesen und als N_NUM-Knoten ablegen.
 * Schritt fuer Schritt: erst die Ziffern vor dem Punkt, dann die
 * Nachkommastellen mit immer kleinerem Stellenwert (0.1, 0.01 ...),
 * zuletzt ein moeglicher Exponent wie "e-3".
 * Im Quelltext gilt immer der Dezimalpunkt. Nur bei EVAL mit
 * deutschen Zahlen (ip->evalde) darf auch ein Komma der
 * Dezimaltrenner sein - aber nur, wenn direkt eine Ziffer folgt,
 * sonst waere es der Argumenttrenner einer Funktion.
 * Der Exponent wird nur genommen, wenn wirklich Ziffern folgen;
 * ein blosses "e" dahinter gehoert nicht zur Zahl (z. B. wenn eine
 * Variable so heisst). Vorzeichen behandelt parse_unary. */
static int parse_number(IzlInterp *ip)
{
    double v, f;
    int node;
    IZLDBG("zahl: Gleitkomma beginnt");
    v = 0.0; f = 0.1;
    IZLDBG("zahl: 0.0 gesetzt");
    while (isdigit_((unsigned char)*ip->p)) { v = v * 10.0 + (*ip->p - '0'); ip->p++; }
    if (*ip->p == '.' || (ip->evalde && *ip->p == ',' && isdigit_((unsigned char)ip->p[1]))) {
        ip->p++;
        while (isdigit_((unsigned char)*ip->p)) { v += (*ip->p - '0') * f; f /= 10.0; ip->p++; }
    }
    if ((*ip->p == 'e' || *ip->p == 'E') &&
        (isdigit_((unsigned char)ip->p[1]) || ((ip->p[1] == '-' || ip->p[1] == '+') && isdigit_((unsigned char)ip->p[2])))) {
        int neg = 0, e = 0;
        ip->p++;
        if (*ip->p == '-' || *ip->p == '+') { neg = *ip->p == '-'; ip->p++; }
        while (isdigit_((unsigned char)*ip->p)) { e = e * 10 + (*ip->p - '0'); ip->p++; }
        v *= izl_pow10(neg ? -e : e);
    }
    IZLDBG("zahl: gelesen");
    node = new_node(ip, N_NUM);
    if (node >= 0) ip->nodes[node].num = v;
    return node;
}

/* Zeichenkette in Anfuehrungszeichen lesen. Erlaubte
 * Ersatzschreibweisen: \n wird zum Absatzzeichen \r der
 * GEOS-Textobjekte (nicht zu \n), \t Tabulator, \f
 * Seitenvorschub, \b Rueckschritt; jedes andere Zeichen nach
 * einem "\" steht fuer sich selbst, also auch \" und \\.
 * Laengere Texte als IZL_MAX_STR werden still abgeschnitten,
 * aber bis zum schliessenden Zeichen weitergelesen.
 * Fehlt das Schlusszeichen, ist das ein Ladefehler. */
static int parse_string(IzlInterp *ip)
{
    /* Puffer auf dem Heap: Der Parser steigt bei Klammern
     * rekursiv ab, und 1025 Byte auf dem 16-KB-GEOS-Stapel
     * summieren sich mit den uebrigen Rahmen (siehe OP_CAT). */
    char *buf = (char *)izl_alloc(IZL_MAX_STR);
    int n = 0, node;
    if (!buf) return -1;
    ip->p++;  /* " */
    while (*ip->p && *ip->p != '"') {
        char c = *ip->p++;
        if (c == '\n') ip->line++;
        if (c == '\\' && *ip->p) {
            c = *ip->p++;
            if (c == 'n') c = '\r';
            else if (c == 't') c = '\t';
            else if (c == 'f') c = 12;
            else if (c == 'b') c = 8;
        }
        if (n < IZL_MAX_STR - 1) buf[n++] = c;
    }
    if (*ip->p != '"') {
        izl_err(ip, ip->loc.german ? "Schlie\247endes Anf\237hrungszeichen fehlt" : "Bad string constant", 0, 0);
        izl_mfree(buf);
        return -1;
    }
    ip->p++;
    buf[n] = 0;
    node = new_node(ip, N_STR);
    if (node >= 0) ip->nodes[node].str = izl_strdup(buf);
    izl_mfree(buf);
    return node;
}

/* Die kleinste Einheit eines Ausdrucks: Zahl, Text, Klammer oder
 * Name. Die Reihenfolge der Pruefungen ist wichtig:
 * 1. Zahl (auch ".5" ohne fuehrende Null),
 * 2. Text in Anfuehrungszeichen,
 * 3. Klammerausdruck - innen wieder ein voller Ausdruck,
 * 4. Name: mit "(" dahinter ist es ein Funktionsaufruf, sonst
 *    Variable/Feld, interne Variable oder eine Funktion ohne
 *    Klammern wie PI oder NOW.
 * Ein unbekannter Name ist schon beim Laden ein Fehler; Variablen
 * muessen also vor Gebrauch unter "variables" definiert sein. */
static int parse_primary(IzlInterp *ip)
{
    char name[IZL_MAX_NAME + 1];
    int node;
    izl_skip_ws(ip);
    if (isdigit_((unsigned char)*ip->p) || (*ip->p == '.' && isdigit_((unsigned char)ip->p[1])))
        return parse_number(ip);
    if (*ip->p == '"') return parse_string(ip);
    if (*ip->p == '(') {
        ip->p++;
        node = parse_binary(ip, 0);
        izl_skip_ws(ip);
        if (*ip->p != ')') {
            izl_err(ip, ip->loc.german ? "Schlie\247ende Klammer fehlt" : "missing close paren", 0, 0);
            return -1;
        }
        ip->p++;
        return node;
    }
    if (izl_read_name(ip, name)) {
        int fn, s, bv;
        izl_skip_ws(ip);
        /* Funktionsaufruf: Die Argumente werden als Kette ueber
         * "next" an den Aufrufknoten gehaengt (a = erstes
         * Argument). So braucht der Knoten kein Feld fester
         * Groesse, und izl_eval kann die Kette der Reihe nach
         * auswerten. Argumenttrenner ist ","; bei deutschem EVAL
         * zusaetzlich ";", weil dort das Komma in Zahlen steckt. */
        if (*ip->p == '(') {
            int last = -1, arg;
            fn = izl_func_lookup(name);
            if (fn < 0) {
                izl_err(ip, ip->loc.german ? "Unbekannte Funktion %s" : "unknown identifier %s", name, 0);
                return -1;
            }
            node = new_node(ip, N_CALL);
            if (node < 0) return -1;
            ip->nodes[node].sym = (short)fn;
            ip->p++;
            izl_skip_ws(ip);
            if (*ip->p == ')') { ip->p++; return node; }
            for (;;) {
                arg = parse_binary(ip, 0);
                if (arg < 0) return -1;
                if (last < 0) ip->nodes[node].a = (short)arg;
                else ip->nodes[last].next = (short)arg;
                last = arg;
                izl_skip_ws(ip);
                if (*ip->p == ',' || (ip->evalde && *ip->p == ';')) { ip->p++; continue; }
                if (*ip->p == ')') { ip->p++; break; }
                izl_err(ip, ip->loc.german ? "Schlie\247ende Klammer fehlt" : "expected close paren", 0, 0);
                return -1;
            }
            return node;
        }
        /* Kein Aufruf: erst als Variable/Feld suchen. Ein Feld
         * braucht hier einen Index in eckigen Klammern; der
         * Indexausdruck wird nur uebersetzt, ausgewertet wird er
         * erst beim Ausfuehren, weil er Variablen enthalten kann.
         * Ein Feld ohne Index ist an dieser Stelle ein Fehler -
         * ausser als ganzes Argument mancher Funktionen, das
         * regelt izl_eval beim Aufruf gesondert. */
        s = izl_sym_find(ip, name);
        if (s >= 0 && (ip->syms[s].kind == S_VAR || ip->syms[s].kind == S_ARR)) {
            if (*ip->p == '[') {
                int ix;
                ip->p++;
                ix = parse_binary(ip, 0);
                if (ix < 0) return -1;
                izl_skip_ws(ip);
                if (*ip->p != ']') { izl_err(ip, "Missing ]", 0, 0); return -1; }
                ip->p++;
                if (ip->syms[s].kind != S_ARR) {
                    izl_err(ip, ip->loc.german ? "%s ist kein Feld" : "Non-array referenced with index", name, 0);
                    return -1;
                }
                node = new_node(ip, N_IDX);
                if (node < 0) return -1;
                ip->nodes[node].sym = (short)s;
                ip->nodes[node].a = (short)ix;
                return node;
            }
            node = new_node(ip, N_VAR);
            if (node >= 0) ip->nodes[node].sym = (short)s;
            return node;
        }
        bv = izl_bvar_lookup(name);
        if (bv) {
            node = new_node(ip, N_BVAR);
            if (node >= 0) ip->nodes[node].sym = (short)bv;
            return node;
        }
        fn = izl_func_lookup(name);   /* ERR, PI, NOW ... ohne Klammern */
        if (fn >= 0) {
            node = new_node(ip, N_CALL);
            if (node >= 0) ip->nodes[node].sym = (short)fn;
            return node;
        }
        izl_err(ip, ip->loc.german ? "Unbekannter Name %s (Variablen vor Gebrauch definieren)"
                                   : "undefined name %s", name, 0);
        return -1;
    }
    izl_err(ip, ip->loc.german ? "Fehler im Ausdruck" : "bad expression", 0, 0);
    return -1;
}

/* Beginnt hinter der aktuellen Stelle ein neuer Wert? Das
 * entscheidet, ob ein "%" Prozentzeichen ist ("50%") oder der
 * Rest-Operator ("10 % 3"): Folgt ein Wert, ist es der Operator,
 * sonst das Prozentzeichen. Nur Leerzeichen werden uebersprungen,
 * ein Zeilenumbruch beendet den Ausdruck ohnehin. */
static int starts_operand(const char *p)
{
    while (*p == ' ' || *p == '\t') p++;
    return isdigit_((unsigned char)*p) || isalpha_((unsigned char)*p) || *p == '(' || *p == '"' || *p == '.';
}

/* Vorzeichen und Prozentzeichen, die am staerksten binden.
 * Ein "-" vor einer blossen Zahl wird gleich in die Zahl
 * eingerechnet statt einen eigenen Knoten zu kosten; vor allem
 * anderen entsteht ein N_NEG-Knoten. Ein "+" ist wirkungslos.
 * Danach darf noch ein Prozentzeichen folgen ("50%" = 0.5),
 * auch mehrfach. Rekursion statt Schleife beim Vorzeichen,
 * damit "--5" und "-(a+b)" von selbst richtig laufen. */
static int parse_unary(IzlInterp *ip)
{
    int node, a;
    izl_skip_ws(ip);
    if (*ip->p == '-') {
        ip->p++;
        a = parse_unary(ip);
        if (a < 0) return -1;
        if (ip->nodes[a].kind == N_NUM) { ip->nodes[a].num = -ip->nodes[a].num; return a; }
        node = new_node(ip, N_NEG);
        if (node >= 0) ip->nodes[node].a = (short)a;
        return node;
    }
    if (*ip->p == '+') { ip->p++; return parse_unary(ip); }
    a = parse_primary(ip);
    if (a < 0) return -1;
    for (;;) {
        izl_skip_ws(ip);
        if (*ip->p == '%' && !starts_operand(ip->p + 1)) {
            ip->p++;
            node = new_node(ip, N_PCT);
            if (node < 0) return -1;
            ip->nodes[node].a = (short)a;
            a = node;
        } else break;
    }
    return a;
}

/* Welcher zweistellige Operator steht als naechstes da, und wie
 * stark bindet er (Vorrangtabelle im Dateikopf)? Die Funktion
 * schaut nur hin und verbraucht nichts; erst parse_binary
 * rueckt den Lesezeiger um "len" Zeichen weiter, wenn es den
 * Operator auch nimmt. Zwei Zeichen sind nur <>, <= und >=.
 * Rueckgabe 0 heisst: hier endet der Ausdruck. */
static int peek_op(IzlInterp *ip, int *prec, int *len)
{
    const char *p;
    izl_skip_ws(ip);
    p = ip->p;
    *len = 1;
    switch (*p) {
    case '^': *prec = 140; return OP_POW;
    case '*': *prec = 110; return OP_MUL;
    case '/': *prec = 110; return OP_DIV;
    case '%': *prec = 80; return OP_MOD;
    case '+': *prec = 50; return OP_ADD;
    case '-': *prec = 50; return OP_SUB;
    case '&': *prec = 50; return OP_CAT;
    case '=': *prec = 20; return OP_EQ;
    case '<':
        *prec = 20;
        if (p[1] == '>') { *len = 2; return OP_NE; }
        if (p[1] == '=') { *len = 2; return OP_LE; }
        return OP_LT;
    case '>':
        *prec = 20;
        if (p[1] == '=') { *len = 2; return OP_GE; }
        return OP_GT;
    }
    return 0;
}

/* Ausdruck mit Operatoren lesen (Verfahren "Vorrang-Klettern"):
 * Links steht ein Wert; solange der naechste Operator mindestens
 * so stark bindet wie "minprec", wird er genommen und die rechte
 * Seite mit hoeherer Schwelle (prec + 1) gelesen. Dadurch bindet
 * "*" staerker als "+" und gleich starke Operatoren rechnen von
 * links nach rechts, auch "^". Ein schwaecherer Operator bleibt
 * fuer die aeussere Ebene liegen. */
static int parse_binary(IzlInterp *ip, int minprec)
{
    int left = parse_unary(ip);
    for (;;) {
        int prec, len, op, right, node;
        if (left < 0) return -1;
        op = peek_op(ip, &prec, &len);
        if (!op || prec < minprec) return left;
        ip->p += len;
        right = parse_binary(ip, prec + 1);
        if (right < 0) return -1;
        node = new_node(ip, N_BIN);
        if (node < 0) return -1;
        ip->nodes[node].op = (unsigned char)op;
        ip->nodes[node].a = (short)left;
        ip->nodes[node].b = (short)right;
        left = node;
    }
}

int izl_parse_expr(IzlInterp *ip) { return parse_binary(ip, 0); }

/* ---- Auswerten ------------------------------------------------------ */

/* Zwei Werte vergleichen, Ergebnis -1/0/1 wie bei strcmp.
 * Zwei Zahlen werden als Zahlen verglichen. Ist nur eine Seite
 * eine Zahl, wird die andere umzuwandeln versucht, damit
 * "x = \"5\"" nicht am Typ scheitert. Sonst entscheidet der
 * Textvergleich ohne Ruecksicht auf Gross-/Kleinschreibung -
 * so verhaelt sich auch die Parse-Library. */
static int cmp_values(IzlInterp *ip, const IzlValue *a, const IzlValue *b)
{
    double x, y;
    /* Textpuffer auf dem Heap statt auf dem Stapel (siehe
     * OP_CAT): Vergleiche stehen in Ausdruecken, die rekursiv
     * ausgewertet werden, und 2 x 1025 Byte je Stufe sind auf
     * dem 16-KB-GEOS-Stapel zu viel. */
    char *sa, *sb;
    int result;
    if (a->type == IZL_T_NUM && b->type == IZL_T_NUM) {
        x = a->num; y = b->num;
        return x < y ? -1 : (x > y ? 1 : 0);
    }
    if ((a->type == IZL_T_NUM || b->type == IZL_T_NUM) && izl_tonum(ip, a, &x) && izl_tonum(ip, b, &y))
        return x < y ? -1 : (x > y ? 1 : 0);
    sa = (char *)izl_alloc(IZL_MAX_STR);
    sb = (char *)izl_alloc(IZL_MAX_STR);
    if (!sa || !sb) { izl_mfree(sa); izl_mfree(sb); return 0; }
    izl_tostr(ip, a, sa, IZL_MAX_STR);
    izl_tostr(ip, b, sb, IZL_MAX_STR);
    result = izl_stricmp(sa, sb);
    izl_mfree(sa); izl_mfree(sb);
    return result;
}

/* Eine Feldzelle als Wert herausgeben. Bytefelder ($-Felder)
 * speichern rohe Bytes und liefern darum immer eine Zahl;
 * normale Felder kopieren ihren Wert (Text wird dupliziert,
 * damit der Aufrufer ihn gefahrlos freigeben kann).
 * Der Index ist hier schon geprueft. */
static void array_cell(IzlInterp *ip, Sym *s, int i, IzlValue *out)
{
    if (s->isbyte) izl_vnum(out, (double)s->bytes[i]);
    else izl_vcopy(out, &s->arr[i]);
    (void)ip;
}

/* Einen Knotenbaum auswerten und das Ergebnis in "out" ablegen.
 * Rueckgabe 1 heisst "Wert steht in out" - auch dann, wenn der
 * Wert ein Fehlerwert ist; nur bei kaputtem Knoten oder
 * Feldindex-Fehlern kommt 0 zurueck und die Meldung ist schon
 * ausgegeben. Teilwerte a und b werden am Ende jedes Zweigs
 * freigegeben, weil Texte darin eigene Kopien sind. */
int izl_eval(IzlInterp *ip, int ni, IzlValue *out)
{
    Node *n;
    IzlValue a, b;
    double x, y;
    if (ni < 0) { izl_verr(out, IZL_E_GEN); return 0; }
    n = &ip->nodes[ni];
    memset(&a, 0, sizeof a);
    memset(&b, 0, sizeof b);
    switch (n->kind) {
    case N_NUM: izl_vnum(out, n->num); return 1;
    case N_STR: izl_vstr(out, n->str ? n->str : ""); return 1;
    /* Variable lesen: kopieren, nicht verweisen, damit eine
     * spaetere Zuweisung an dieselbe Variable das schon
     * gelesene Ergebnis nicht veraendert. Ein Feld ohne Index
     * ist hier ein Fehler (siehe parse_primary). */
    case N_VAR: {
        Sym *s = &ip->syms[n->sym];
        if (s->kind == S_ARR) {
            izl_err(ip, ip->loc.german ? "Feld %s ohne Index benutzt" : "Array referenced without index", s->name, 0);
            izl_verr(out, IZL_E_GEN);
            return 0;
        }
        izl_vcopy(out, &s->val);
        return 1;
    }
    /* Feldzelle lesen: Index auswerten, auf ganze Zahl abrunden
     * (floor, also auch bei negativen Werten nach unten) und
     * gegen die Feldgroesse pruefen, bevor zugegriffen wird. */
    case N_IDX: {
        Sym *s = &ip->syms[n->sym];
        int i;
        izl_eval(ip, n->a, &a);
        if (!izl_tonum(ip, &a, &x)) {
            izl_err(ip, ip->loc.german ? "Feldindex ist keine Zahl" : "Invalid expr type for array index.", 0, 0);
            izl_value_free(&a); izl_verr(out, IZL_E_TYPE); return 0;
        }
        izl_value_free(&a);
        i = (int)floor(x);
        if (i < 0 || i >= s->count) {
            izl_err(ip, ip->loc.german ? "%s[%d] Index au\247erhalb des Feldes" : "%s[%d] subscript out of range", s->name, i);
            izl_verr(out, IZL_E_RANGE);
            return 0;
        }
        array_cell(ip, s, i, out);
        return 1;
    }
    /* Interne Variable: invoker/invokersub beschreiben das
     * Objekt, dessen Funktion gerade laeuft (leer bzw. 0, wenn
     * keines); bytesread/error_code sind die Statuswerte der
     * letzten Dateioperation; curdir ist das Verzeichnis, das
     * das Backend zuletzt gemeldet hat. */
    case N_BVAR:
        switch (n->sym) {
        case BV_INVOKER:
            izl_vstr(out, ip->invoker >= 0 ? ip->syms[ip->objs[ip->invoker].sym].name : "");
            return 1;
        case BV_INVOKERSUB:
            izl_vnum(out, ip->invoker >= 0 && ip->objs[ip->invoker].index >= 0 ? (double)ip->objs[ip->invoker].index : 0.0);
            return 1;
        case BV_BYTESREAD: izl_vnum(out, ip->bytesread); return 1;
        case BV_ERRORCODE: izl_vnum(out, ip->errorcode); return 1;
        case BV_CURDIR: izl_vstr(out, ip->curdir); return 1;
        }
        izl_verr(out, IZL_E_GEN);
        return 0;
    /* Vorzeichen und Prozent (naechster Fall) reichen einen
     * Fehlerwert unveraendert weiter, statt ihn in eine zweite
     * Meldung zu verwandeln; ein Text, der keine Zahl ist,
     * wird zum Typfehler-Wert. */
    case N_NEG:
        izl_eval(ip, n->a, &a);
        if (a.type == IZL_T_ERR) { izl_vcopy(out, &a); izl_value_free(&a); return 1; }
        if (!izl_tonum(ip, &a, &x)) { izl_value_free(&a); izl_verr(out, IZL_E_TYPE); return 1; }
        izl_value_free(&a);
        izl_vnum(out, -x);
        return 1;
    case N_PCT:
        izl_eval(ip, n->a, &a);
        if (a.type == IZL_T_ERR) { izl_vcopy(out, &a); izl_value_free(&a); return 1; }
        if (!izl_tonum(ip, &a, &x)) { izl_value_free(&a); izl_verr(out, IZL_E_TYPE); return 1; }
        izl_value_free(&a);
        izl_vnum(out, x / 100.0);
        return 1;
    /* Zweistelliger Operator: erst beide Seiten auswerten.
     * Ein Fehlerwert auf einer Seite gewinnt und wird als
     * Ergebnis weitergereicht. "&" haengt Texte aneinander
     * (abgeschnitten auf IZL_MAX_STR), Vergleiche liefern
     * 1 oder 0, alles andere rechnet mit Zahlen. Division und
     * Rest durch Null sowie eine gebrochene Potenz einer
     * negativen Zahl werden Fehlerwerte statt Absturz. */
    case N_BIN: {
        int r = 1;
        izl_eval(ip, n->a, &a);
        izl_eval(ip, n->b, &b);
        if (a.type == IZL_T_ERR || b.type == IZL_T_ERR) {
            izl_verr(out, a.type == IZL_T_ERR ? a.err : b.err);
        } else if (n->op == OP_CAT) {
            /* Die beiden Textpuffer liegen auf dem Heap, nicht auf
             * dem Stapel: Eine Verkettung wie a & "," & b & "," & c
             * wertet rekursiv aus, jede Stufe haelt ihre Puffer,
             * bis die innere fertig ist. Mit IZL_MAX_STR = 1025
             * (3.7, 1024-Zeichen-Textfelder) waren das 2050 Byte
             * je Stufe; Dirks CSV-Programm mit 13 Teilen brauchte
             * ueber 24 KB und sprengte den 16-KB-GEOS-Stapel -
             * danach wurde nichts mehr in die Datei geschrieben
             * (Bernds Fund, 1.1.2027). */
            char *sa = (char *)izl_alloc(IZL_MAX_STR);
            char *sb = (char *)izl_alloc(IZL_MAX_STR);
            int la;
            if (!sa || !sb) {
                izl_mfree(sa); izl_mfree(sb);
                izl_verr(out, IZL_E_GEN);
                izl_value_free(&a); izl_value_free(&b);
                return 0;
            }
            izl_tostr(ip, &a, sa, IZL_MAX_STR);
            izl_tostr(ip, &b, sb, IZL_MAX_STR);
            la = (int)strlen(sa);
            izl_strlcpy(sa + la, sb, IZL_MAX_STR - la);
            izl_vstr(out, sa);
            izl_mfree(sa); izl_mfree(sb);
        } else if (n->op >= OP_EQ) {
            int c = cmp_values(ip, &a, &b), t = 0;
            switch (n->op) {
            case OP_EQ: t = c == 0; break;
            case OP_NE: t = c != 0; break;
            case OP_LT: t = c < 0; break;
            case OP_GT: t = c > 0; break;
            case OP_LE: t = c <= 0; break;
            case OP_GE: t = c >= 0; break;
            }
            izl_vnum(out, t ? 1.0 : 0.0);
        } else if (!izl_tonum(ip, &a, &x) || !izl_tonum(ip, &b, &y)) {
            izl_verr(out, IZL_E_TYPE);
        } else {
            switch (n->op) {
            case OP_ADD: izl_vnum(out, x + y); break;
            case OP_SUB: izl_vnum(out, x - y); break;
            case OP_MUL: izl_vnum(out, x * y); break;
            case OP_DIV:
                if (y == 0.0) izl_verr(out, IZL_E_DIV0); else izl_vnum(out, x / y);
                break;
            case OP_MOD:
                if (y == 0.0) izl_verr(out, IZL_E_DIV0); else izl_vnum(out, fmod(x, y));
                break;
            case OP_POW:
                if (x < 0 && y != floor(y)) izl_verr(out, IZL_E_NUM);
                else izl_vnum(out, izl_pow(x, y));
                break;
            default: izl_verr(out, IZL_E_GEN); r = 0;
            }
        }
        izl_value_free(&a);
        izl_value_free(&b);
        return r;
    }
    /* Funktionsaufruf: Argumentkette auswerten und der Reihe
     * nach in ein Feld legen. Funktionen mit "expand" (SUM,
     * MAX, AND ...) bekommen ein ganzes Feld als einzelne
     * Argumente ausgerollt; bei allen anderen ist ein Feld
     * ohne Index ein Fehler. Mehr als IZL_ARGMAX Argumente
     * werden still abgeschnitten. Die Argumentwerte gehoeren
     * danach dem Aufrufer und werden hier freigegeben; das
     * Ergebnis hat die Funktion schon in "out" kopiert. */
    case N_CALL: {
        IzlValue *args;
        int argc = 0, k, r, exp = izl_func_expands(n->sym);
        args = (IzlValue *)izl_alloc(sizeof(IzlValue) * IZL_ARGMAX);
        if (!args) { izl_verr(out, IZL_E_GEN); return 0; }
        for (k = n->a; k >= 0; k = ip->nodes[k].next) {
            Node *an = &ip->nodes[k];
            if (an->kind == N_VAR && ip->syms[an->sym].kind == S_ARR) {
                Sym *s = &ip->syms[an->sym];
                int i;
                if (!exp) {
                    izl_err(ip, ip->loc.german ? "Feld %s ohne Index benutzt" : "Array referenced without index", s->name, 0);
                    break;
                }
                for (i = 0; i < s->count && argc < IZL_ARGMAX; i++) array_cell(ip, s, i, &args[argc++]);
                continue;
            }
            if (argc >= IZL_ARGMAX) break;
            izl_eval(ip, k, &args[argc++]);
        }
        r = izl_func_call(ip, n->sym, args, argc, out);
        for (k = 0; k < argc; k++) izl_value_free(&args[k]);
        izl_mfree(args);
        return r;
    }
    }
    izl_verr(out, IZL_E_GEN);
    return 0;
}

/* Ausdruck aus einer Zeichenkette (EVAL und Tests) */
/* Ausdruck aus einer Zeichenkette auswerten (EVAL-Funktion und
 * Tests). Dazu wird der Lesezeiger kurz auf den Text umgehaengt
 * und danach wieder zurueckgesetzt; auch die Zeilennummer wird
 * gerettet, damit Fehlermeldungen weiter zur Programmzeile
 * gehoeren. Die neu gebauten Knoten werden am Ende wieder aus
 * dem Vorrat entfernt (samt ihrer Texte), sonst wuerde jeder
 * EVAL-Aufruf Knoten verbrauchen, bis der Vorrat voll ist.
 * Ein einzelnes ";" am Ende wird geduldet, anderer Rest ist
 * ein Fehler. */
int izl_eval_string(IzlInterp *ip, const char *expr, IzlValue *out)
{
    const char *sp = ip->p;
    int sline = ip->line, snodes = ip->nnodes, node, ok, i;
    ip->p = expr;
    ip->line = 0;
    node = izl_parse_expr(ip);
    izl_skip_ws(ip);
    if (node >= 0 && *ip->p) {
        if (*ip->p == ';') ip->p++;
        izl_skip_ws(ip);
        if (*ip->p) node = -1;
    }
    if (node < 0) { izl_verr(out, IZL_E_GEN); ok = 0; }
    else ok = izl_eval(ip, node, out);
    for (i = snodes; i < ip->nnodes; i++)
        if (ip->nodes[i].str) { izl_mfree(ip->nodes[i].str); ip->nodes[i].str = 0; }
    ip->nnodes = snodes;
    ip->p = sp;
    ip->line = sline;
    return ok;
}
