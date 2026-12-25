/* Lector JSON mínimo (copiado de Uranographia). */
#include "json.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_DEPTH 200     /* más anidado que esto no es un archivo de las apps */

typedef struct { const char *s; int depth; } P;

static void ws(P *p) { while (*p->s == ' ' || *p->s == '\n' || *p->s == '\r' || *p->s == '\t') p->s++; }

static JVal *mk(JType t) { JVal *v = calloc(1, sizeof(JVal)); v->type = t; return v; }

static void push(JVal *v, char *key, JVal *item, int *cap) {
    if (v->n == *cap) {
        *cap = *cap ? *cap * 2 : 4;
        v->items = realloc(v->items, sizeof(JVal *) * *cap);
        if (v->type == J_OBJ) v->keys = realloc(v->keys, sizeof(char *) * *cap);
    }
    if (v->type == J_OBJ) v->keys[v->n] = key;
    v->items[v->n++] = item;
}

static void utf8(char **o, unsigned c) {
    char *d = *o;
    if (c < 0x80) *d++ = (char)c;
    else if (c < 0x800) { *d++ = (char)(0xC0 | (c >> 6)); *d++ = (char)(0x80 | (c & 0x3F)); }
    else if (c < 0x10000) { *d++ = (char)(0xE0 | (c >> 12)); *d++ = (char)(0x80 | ((c >> 6) & 0x3F)); *d++ = (char)(0x80 | (c & 0x3F)); }
    else { *d++ = (char)(0xF0 | (c >> 18)); *d++ = (char)(0x80 | ((c >> 12) & 0x3F)); *d++ = (char)(0x80 | ((c >> 6) & 0x3F)); *d++ = (char)(0x80 | (c & 0x3F)); }
    *o = d;
}

/* Los cuatro dígitos después de \u; −1 si no lo son. */
static int hex4(const char *s) {
    int c = 0;
    for (int i = 0; i < 4; i++) {
        int h = s[i] >= '0' && s[i] <= '9' ? s[i] - '0' : (s[i] | 32) >= 'a' && (s[i] | 32) <= 'f' ? (s[i] | 32) - 'a' + 10 : -1;
        if (h < 0) return -1;
        c = c * 16 + h;
    }
    return c;
}

static char *pstr(P *p) {
    /* p->s at opening quote */
    const char *s = ++p->s;
    size_t cap = 16; const char *e = s;
    while (*e && *e != '"') { if (*e == '\\' && e[1]) e++; e++; }
    cap = (size_t)(e - s) + 1;
    char *out = malloc(cap * 3 + 1), *o = out;
    while (*p->s && *p->s != '"') {
        if (*p->s == '\\') {
            p->s++;
            switch (*p->s) {
            case 'n': *o++ = '\n'; break;
            case 't': *o++ = '\t'; break;
            case 'r': *o++ = '\r'; break;
            case 'b': *o++ = '\b'; break;
            case 'f': *o++ = '\f'; break;
            case 'u': {
                int c = hex4(p->s + 1), lo;
                if (c < 0) break;
                p->s += 4;
                /* fuera del plano básico van en dos mitades (un emoji); una mitad suelta no es un carácter */
                if (c >= 0xD800 && c < 0xDC00 && p->s[1] == '\\' && p->s[2] == 'u' && (lo = hex4(p->s + 3)) >= 0xDC00 && lo < 0xE000) {
                    c = 0x10000 + ((c - 0xD800) << 10) + (lo - 0xDC00);
                    p->s += 6;
                } else if (c >= 0xD800 && c < 0xE000) c = 0xFFFD;
                if (c) utf8(&o, (unsigned)c);
                break;
            }
            default: *o++ = *p->s;
            }
            if (*p->s) p->s++;
        } else *o++ = *p->s++;
    }
    *o = 0;
    if (*p->s == '"') p->s++;
    return out;
}

static JVal *pval1(P *p);

static JVal *pval(P *p) {
    if (p->depth >= MAX_DEPTH) { p->s += strlen(p->s); return mk(J_NULL); }
    p->depth++;
    JVal *v = pval1(p);
    p->depth--;
    return v;
}

static JVal *pval1(P *p) {
    ws(p);
    char c = *p->s;
    if (c == '{') {
        JVal *v = mk(J_OBJ); int cap = 0;
        p->s++; ws(p);
        if (*p->s == '}') { p->s++; return v; }
        while (*p->s) {
            ws(p);
            if (*p->s != '"') break;
            char *k = pstr(p);
            ws(p); if (*p->s == ':') p->s++;
            push(v, k, pval(p), &cap);
            ws(p);
            if (*p->s == ',') { p->s++; continue; }
            if (*p->s == '}') { p->s++; break; }
            break;
        }
        return v;
    }
    if (c == '[') {
        JVal *v = mk(J_ARR); int cap = 0;
        p->s++; ws(p);
        if (*p->s == ']') { p->s++; return v; }
        while (*p->s) {
            push(v, NULL, pval(p), &cap);
            ws(p);
            if (*p->s == ',') { p->s++; continue; }
            if (*p->s == ']') { p->s++; break; }
            break;
        }
        return v;
    }
    if (c == '"') { JVal *v = mk(J_STR); v->str = pstr(p); return v; }
    if (!strncmp(p->s, "true", 4)) { p->s += 4; JVal *v = mk(J_BOOL); v->num = 1; return v; }
    if (!strncmp(p->s, "false", 5)) { p->s += 5; JVal *v = mk(J_BOOL); v->num = 0; return v; }
    if (!strncmp(p->s, "null", 4)) { p->s += 4; return mk(J_NULL); }
    char *end;
    JVal *v = mk(J_NUM);
    v->num = strtod(p->s, &end);
    if (end != p->s) p->s = end; else if (*p->s) p->s++;
    return v;
}

JVal *json_parse(const char *text) { P p = { text, 0 }; return pval(&p); }

JVal *json_load(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    char *buf = n >= 0 ? malloc((size_t)n + 1) : NULL;
    if (!buf) { fclose(f); return NULL; }
    size_t got = fread(buf, 1, (size_t)n, f);
    buf[got] = 0; fclose(f);
    JVal *v = json_parse(buf);
    free(buf);
    return v;
}

void json_free(JVal *v) {
    if (!v) return;
    for (int i = 0; i < v->n; i++) { json_free(v->items[i]); if (v->keys) free(v->keys[i]); }
    free(v->items); free(v->keys); free(v->str); free(v);
}

JVal *json_get(const JVal *o, const char *key) {
    if (!o || o->type != J_OBJ) return NULL;
    for (int i = 0; i < o->n; i++) if (!strcmp(o->keys[i], key)) return o->items[i];
    return NULL;
}
JVal *json_at(const JVal *a, int i) { return (a && (a->type == J_ARR || a->type == J_OBJ) && i >= 0 && i < a->n) ? a->items[i] : NULL; }
int json_len(const JVal *v) { return (v && (v->type == J_ARR || v->type == J_OBJ)) ? v->n : 0; }
double json_num(const JVal *v, double def) { return (v && (v->type == J_NUM || v->type == J_BOOL)) ? v->num : def; }
int json_bool(const JVal *v, int def) { return (v && v->type == J_BOOL) ? (int)v->num : def; }
const char *json_str(const JVal *v, const char *def) { return (v && v->type == J_STR) ? v->str : def; }
int json_is(const JVal *v, JType t) { return v && v->type == t; }
