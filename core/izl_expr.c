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
#include <string.h>
#include <math.h>
#include "izl_int.h"

static int isalpha_(int c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; }
static int isdigit_(int c) { return c >= '0' && c <= '9'; }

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

int izl_bvar_lookup(const char *name)
{
    if (!izl_stricmp(name, "invoker")) return BV_INVOKER;
    if (!izl_stricmp(name, "invokersub")) return BV_INVOKERSUB;
    if (!izl_stricmp(name, "bytesread")) return BV_BYTESREAD;
    if (!izl_stricmp(name, "error_code")) return BV_ERRORCODE;
    if (!izl_stricmp(name, "curdir")) return BV_CURDIR;
    return 0;
}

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

static int parse_string(IzlInterp *ip)
{
    char buf[IZL_MAX_STR];
    int n = 0, node;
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
        return -1;
    }
    ip->p++;
    buf[n] = 0;
    node = new_node(ip, N_STR);
    if (node >= 0) ip->nodes[node].str = izl_strdup(buf);
    return node;
}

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

static int starts_operand(const char *p)
{
    while (*p == ' ' || *p == '\t') p++;
    return isdigit_((unsigned char)*p) || isalpha_((unsigned char)*p) || *p == '(' || *p == '"' || *p == '.';
}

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

static int cmp_values(IzlInterp *ip, const IzlValue *a, const IzlValue *b)
{
    double x, y;
    char sa[IZL_MAX_STR], sb[IZL_MAX_STR];
    if (a->type == IZL_T_NUM && b->type == IZL_T_NUM) {
        x = a->num; y = b->num;
        return x < y ? -1 : (x > y ? 1 : 0);
    }
    if ((a->type == IZL_T_NUM || b->type == IZL_T_NUM) && izl_tonum(ip, a, &x) && izl_tonum(ip, b, &y))
        return x < y ? -1 : (x > y ? 1 : 0);
    izl_tostr(ip, a, sa, sizeof sa);
    izl_tostr(ip, b, sb, sizeof sb);
    return izl_stricmp(sa, sb);
}

static void array_cell(IzlInterp *ip, Sym *s, int i, IzlValue *out)
{
    if (s->isbyte) izl_vnum(out, (double)s->bytes[i]);
    else izl_vcopy(out, &s->arr[i]);
    (void)ip;
}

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
    case N_BIN: {
        int r = 1;
        izl_eval(ip, n->a, &a);
        izl_eval(ip, n->b, &b);
        if (a.type == IZL_T_ERR || b.type == IZL_T_ERR) {
            izl_verr(out, a.type == IZL_T_ERR ? a.err : b.err);
        } else if (n->op == OP_CAT) {
            char sa[IZL_MAX_STR], sb[IZL_MAX_STR];
            int la;
            izl_tostr(ip, &a, sa, sizeof sa);
            izl_tostr(ip, &b, sb, sizeof sb);
            la = (int)strlen(sa);
            izl_strlcpy(sa + la, sb, (int)sizeof sa - la);
            izl_vstr(out, sa);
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
