/* Lector de feeds (ver noticias.h).
 * Copyright (C) 2026 Santiago Roland, Sculptor Astro Soft. GPL v3 o posterior.
 *
 * No es un lector de XML completo: busca las etiquetas que hacen falta. Así tolera los feeds mal formados, que son
 * comunes, y no expande entidades propias del documento ni abre nada externo. */
#include "noticias.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { const char *a, *b; } Parte;          /* [a, b) */

static char min(char c) { return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; }
static int blanco(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }
static int digito(char c) { return c >= '0' && c <= '9'; }
static void *mem(size_t n) { void *p = calloc(1, n); if (!p) abort(); return p; }
static char *copia(const char *s, size_t n) { char *d = mem(n + 1); memcpy(d, s, n); return d; }

static const char *buscar(const char *a, const char *b, const char *que)
{
    size_t n = strlen(que);
    for (; a + n <= b; a++) if (*a == *que && !memcmp(a, que, n)) return a;
    return NULL;
}

/* ¿Empieza en p la etiqueta `nombre` (sin el «<»)? Devuelve dónde sigue. */
static const char *es_nombre(const char *p, const char *b, const char *nombre)
{
    for (; *nombre; nombre++, p++) if (p >= b || min(*p) != *nombre) return NULL;
    return p < b && (blanco(*p) || *p == '>' || *p == '/') ? p : NULL;
}

/* El fin de una etiqueta, sin confundirse con un «>» entre comillas. */
static const char *fin_etiqueta(const char *p, const char *b)
{
    char com = 0;
    for (; p < b; p++) {
        if (com) { if (*p == com) com = 0; } else if (*p == '"' || *p == '\'') com = *p; else if (*p == '>') return p;
    }
    return NULL;
}

/* La próxima etiqueta `nombre` desde *desde. En `dentro`, lo de adentro; en `atr`, sus atributos. Salta los CDATA. */
static int etiqueta(const char **desde, const char *b, const char *nombre, Parte *dentro, Parte *atr)
{
    for (const char *p = *desde; p < b; p++) {
        if (*p != '<') continue;
        if (b - p >= 9 && !memcmp(p, "<![CDATA[", 9)) { const char *f = buscar(p, b, "]]>"); if (!f) return 0; p = f + 2; continue; }
        if (b - p >= 4 && !memcmp(p, "<!--", 4)) { const char *f = buscar(p, b, "-->"); if (!f) return 0; p = f + 2; continue; }
        const char *q = es_nombre(p + 1, b, nombre), *f;
        if (!q) continue;
        if (!(f = fin_etiqueta(q, b))) return 0;
        atr->a = q;
        atr->b = f;
        if (f[-1] == '/') { dentro->a = dentro->b = f; *desde = f + 1; return 1; }
        for (const char *c = f + 1; c < b; c++) {
            if (*c != '<') continue;
            if (b - c >= 9 && !memcmp(c, "<![CDATA[", 9)) { const char *g = buscar(c, b, "]]>"); if (!g) return 0; c = g + 2; continue; }
            if (c + 1 < b && c[1] == '/' && (q = es_nombre(c + 2, b, nombre))) { dentro->a = f + 1; dentro->b = c; *desde = q; return 1; }
        }
        return 0;
    }
    return 0;
}

static int hijo(Parte de, const char *nombre, Parte *dentro, Parte *atr) { const char *p = de.a; Parte x; return etiqueta(&p, de.b, nombre, dentro, atr ? atr : &x); }

static char *atributo(Parte atr, const char *nombre)
{
    size_t n = strlen(nombre);
    for (const char *p = atr.a; p + n + 2 < atr.b; p++) {
        if (!blanco(*p) || strncmp(p + 1, nombre, n)) continue;
        const char *q = p + 1 + n;
        while (q < atr.b && blanco(*q)) q++;
        if (q >= atr.b || *q != '=') continue;
        for (q++; q < atr.b && blanco(*q); q++) {}
        if (q >= atr.b || (*q != '"' && *q != '\'')) continue;
        const char *f = memchr(q + 1, *q, (size_t)(atr.b - q - 1));
        if (f) return copia(q + 1, (size_t)(f - q - 1));
    }
    return copia("", 0);
}

/* ---- texto ---- */

static size_t poner_utf8(char *d, unsigned long u)
{
    if (u < 0x20 && u != '\n' && u != '\t') return 0;
    if (u >= 0x7F && u < 0xA0) return 0;
    if (u < 0x80) { d[0] = (char)u; return 1; }
    if (u < 0x800) { d[0] = (char)(0xC0 | (u >> 6)); d[1] = (char)(0x80 | (u & 63)); return 2; }
    if ((u >= 0xD800 && u < 0xE000) || u > 0x10FFFF) return 0;
    if (u < 0x10000) { d[0] = (char)(0xE0 | (u >> 12)); d[1] = (char)(0x80 | ((u >> 6) & 63)); d[2] = (char)(0x80 | (u & 63)); return 3; }
    d[0] = (char)(0xF0 | (u >> 18)); d[1] = (char)(0x80 | ((u >> 12) & 63)); d[2] = (char)(0x80 | ((u >> 6) & 63)); d[3] = (char)(0x80 | (u & 63));
    return 4;
}

/* Una entidad en s[0] == '&'. Escribe en d (hasta 4 bytes), deja en *usado cuánto ocupaba, o 0 si no es una entidad. */
static size_t entidad(const char *s, size_t n, char *d, size_t *usado)
{
    static const struct { const char *n; unsigned u; } E[] = {
        { "amp", '&' }, { "lt", '<' }, { "gt", '>' }, { "quot", '"' }, { "apos", '\'' }, { "nbsp", ' ' }, { "hellip", 0x2026 }, { "ndash", 0x2013 }, { "mdash", 0x2014 },
        { "lsquo", 0x2018 }, { "rsquo", 0x2019 }, { "ldquo", 0x201C }, { "rdquo", 0x201D }, { "laquo", 0xAB }, { "raquo", 0xBB }, { "deg", 0xB0 }, { "copy", 0xA9 }, { "reg", 0xAE },
        { "aacute", 0xE1 }, { "eacute", 0xE9 }, { "iacute", 0xED }, { "oacute", 0xF3 }, { "uacute", 0xFA }, { "ntilde", 0xF1 }, { "uuml", 0xFC }, { "iquest", 0xBF }, { "iexcl", 0xA1 },
        { "Aacute", 0xC1 }, { "Eacute", 0xC9 }, { "Iacute", 0xCD }, { "Oacute", 0xD3 }, { "Uacute", 0xDA }, { "Ntilde", 0xD1 }, { "ccedil", 0xE7 }, { "atilde", 0xE3 }, { "otilde", 0xF5 },
        { "agrave", 0xE0 }, { "egrave", 0xE8 }, { "ecirc", 0xEA }, { "ouml", 0xF6 }, { "auml", 0xE4 }, { "oslash", 0xF8 }, { "Oslash", 0xD8 }, { "times", 0xD7 }, { "euro", 0x20AC }, { "bull", 0x2022 } };
    size_t k = 1;
    *usado = 0;
    while (k < n && k < 12 && s[k] != ';') k++;
    if (k >= n || s[k] != ';' || k == 1) return 0;
    if (s[1] == '#') {
        unsigned long u = 0;
        int hex = s[2] == 'x' || s[2] == 'X';
        for (size_t j = hex ? 3 : 2; j < k; j++) {
            int c = min(s[j]), v = digito((char)c) ? c - '0' : hex && c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
            if (v < 0) return 0;
            u = u * (hex ? 16 : 10) + (unsigned)v;
        }
        *usado = k + 1;
        return u == 0xA0 ? poner_utf8(d, ' ') : poner_utf8(d, u);
    }
    for (size_t j = 0; j < sizeof E / sizeof *E; j++)
        if (strlen(E[j].n) == k - 1 && !memcmp(E[j].n, s + 1, k - 1)) { *usado = k + 1; return poner_utf8(d, E[j].u); }
    return 0;
}

/* Lo de adentro de una etiqueta de XML: abre los CDATA y resuelve las entidades una vez. */
static char *plano(Parte p)
{
    char *d = mem((size_t)(p.b - p.a) + 5);
    size_t m = 0, u;
    for (const char *s = p.a; s < p.b;) {
        if (p.b - s >= 9 && !memcmp(s, "<![CDATA[", 9)) {
            const char *f = buscar(s, p.b, "]]>");
            if (!f) f = p.b;
            memcpy(d + m, s + 9, (size_t)(f - s - 9));
            m += (size_t)(f - s - 9);
            s = f < p.b ? f + 3 : f;
        } else if (*s == '&') {
            size_t k = entidad(s, (size_t)(p.b - s), d + m, &u);
            m += k;
            if (u) s += u; else d[m++] = *s++;
        } else d[m++] = *s++;
    }
    d[m] = 0;
    return d;
}

static size_t largo_utf8(const unsigned char *s, size_t n)
{
    size_t l = *s < 0x80 ? 1 : *s >= 0xC2 && *s < 0xE0 ? 2 : *s >= 0xE0 && *s < 0xF0 ? 3 : *s >= 0xF0 && *s < 0xF5 ? 4 : 0;
    if (!l || l > n) return 0;
    for (size_t k = 1; k < l; k++) if ((s[k] & 0xC0) != 0x80) return 0;
    if ((*s == 0xE0 && s[1] < 0xA0) || (*s == 0xED && s[1] >= 0xA0) || (*s == 0xF0 && s[1] < 0x90) || (*s == 0xF4 && s[1] >= 0x90)) return 0;
    return l;
}

char *html_a_texto(const char *s, size_t n, size_t max)
{
    char *d = mem(2 * n + 8), t[8];
    size_t m = 0, i = 0;
    int esp = 0;                                      /* hay un espacio pendiente */
    while (i < n) {
        if (s[i] == '<' && i + 1 < n && (s[i + 1] == '/' || s[i + 1] == '!' || (min(s[i + 1]) >= 'a' && min(s[i + 1]) <= 'z'))) {
            const char *f, *q;
            static const char *const FUERA[] = { "script", "style" };
            for (int k = 0; k < 2; k++)
                if (es_nombre(s + i + 1, s + n, FUERA[k])) {      /* su contenido no es texto */
                    for (q = s + i + 1; (q = buscar(q, s + n, "</")) && !es_nombre(q + 2, s + n, FUERA[k]); q += 2) {}
                    if (!q) { i = n; break; }
                    i = (size_t)(q - s);
                }
            if (i >= n) break;
            f = fin_etiqueta(s + i + 1, s + n);
            if (!f) f = memchr(s + i, '>', n - i);
            if (!f) break;
            q = s + i + 1 + (s[i + 1] == '/');
            if (!(es_nombre(q, s + n, "a") || es_nombre(q, s + n, "b") || es_nombre(q, s + n, "i") || es_nombre(q, s + n, "em") || es_nombre(q, s + n, "strong") || es_nombre(q, s + n, "span"))) esp = 1;
            i = (size_t)(f - s) + 1;
            continue;
        }
        size_t k, u = 0;
        if (s[i] == '&') { k = entidad(s + i, n - i, t, &u); if (!u) { t[0] = '&'; k = u = 1; } }
        else if ((k = largo_utf8((const unsigned char *)s + i, n - i))) {
            memcpy(t, s + i, k);
            u = k;
            if (k == 1 && (unsigned char)t[0] < 0x20 && !blanco(t[0])) k = 0;
            if (k == 2 && !memcmp(t, "\xC2\xA0", 2)) { t[0] = ' '; k = 1; }
            else if (k == 2 && (unsigned char)t[0] == 0xC2 && (unsigned char)t[1] < 0xA0) k = 0;
        } else { k = poner_utf8(t, (unsigned char)s[i]); u = 1; }          /* latin-1 suelto */
        i += u;
        if (!k) continue;
        if (k == 1 && blanco(t[0])) { esp = 1; continue; }
        if (m + k + 5 > max) { while (m && d[m - 1] == ' ') m--; memcpy(d + m, "…", 3); m += 3; break; }
        if (esp && m) d[m++] = ' ';
        esp = 0;
        memcpy(d + m, t, k);
        m += k;
    }
    d[m] = 0;
    return d;
}

/* WordPress agrega al final de cada resumen «La entrada … se publicó primero en …». */
static void sacar_cola(char *s)
{
    static const char *const C[][2] = { { "La entrada ", " se publicó primero en " }, { "The post ", " appeared first on " }, { "The post ", " first appeared on " }, { "La entrada ", " aparece primero en " } };
    for (size_t k = 0; k < sizeof C / sizeof *C; k++) {
        char *m = strstr(s, C[k][1]), *a = NULL;
        if (!m) continue;
        for (char *p = s; (p = strstr(p, C[k][0])) && p < m; p++) a = p;
        if (!a) continue;
        while (a > s && a[-1] == ' ') a--;
        *a = 0;
        return;
    }
}

int enlace_vale(const char *s)
{
    if (strncmp(s, "http://", 7) && strncmp(s, "https://", 8)) return 0;
    if (strlen(s) > 2000 || !strchr(s + 7, '.')) return 0;
    for (; *s; s++) if ((unsigned char)*s <= 0x20 || *s == 0x7F || *s == '"' || *s == '<' || *s == '>' || *s == '\\') return 0;
    return 1;
}

static char *enlace(char *s)
{
    size_t a = 0, n = strlen(s);
    while (blanco(s[a])) a++;
    while (n > a && blanco(s[n - 1])) n--;
    char *d = copia(s + a, n - a);
    free(s);
    if (!enlace_vale(d)) *d = 0;
    return d;
}

/* ---- fechas ---- */

static double segundos(int a, int m, int d, int h, int mi, double s)
{
    if (a < 1970 || a > 2200 || m < 1 || m > 12 || d < 1 || d > 31 || h < 0 || h > 23 || mi < 0 || mi > 59 || !(s >= 0 && s < 61)) return NAN;
    long y = m <= 2 ? a - 1 : a, era = y / 400, yo = y - era * 400, dy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    return (double)(era * 146097 + yo * 365 + yo / 4 - yo / 100 + dy - 719468) * 86400.0 + h * 3600 + mi * 60 + s;
}

double leer_fecha_feed(const char *s)
{
    static const char MES[] = "janfebmaraprmayjunjulaugsepoctnovdec";
    int a, m = 0, d, h = 0, mi = 0, se = 0, k = 0, n;
    while (blanco(*s)) s++;
    if (digito(s[0]) && digito(s[1]) && digito(s[2]) && digito(s[3]) && s[4] == '-') {          /* ISO 8601 */
        if (sscanf(s, "%4d-%2d-%2d%n", &a, &m, &d, &n) != 3) return NAN;
        s += n;
        if (*s == 'T' || *s == ' ') {
            if (sscanf(s + 1, "%2d:%2d%n", &h, &mi, &n) != 2) return NAN;
            s += 1 + n;
            if (*s == ':' && sscanf(s, ":%2d%n", &se, &n) == 1) s += n;
            if (*s == '.') for (s++; digito(*s); s++) {}
        }
    } else {                                                        /* RFC 822: el día de la semana es optativo */
        const char *c = strchr(s, ',');
        char mes[4];
        if (c) s = c + 1;
        if (sscanf(s, " %2d %3s%n", &d, mes, &n) != 2) return NAN;
        for (int j = 0; j < 12; j++) if (min(mes[0]) == MES[3 * j] && min(mes[1]) == MES[3 * j + 1] && min(mes[2]) == MES[3 * j + 2]) m = j + 1;
        for (s += n; *s && !blanco(*s); s++) {}                      /* "September" */
        if (sscanf(s, " %4d%n", &a, &n) != 1) return NAN;
        if (a < 100) a += a < 70 ? 2000 : 1900;
        s += n;
        if (sscanf(s, " %2d:%2d%n", &h, &mi, &n) == 2) { s += n; if (*s == ':' && sscanf(s, ":%2d%n", &se, &n) == 1) s += n; }
    }
    while (blanco(*s)) s++;
    if ((*s == '+' || *s == '-') && digito(s[1]) && digito(s[2])) {
        int sg = *s == '-' ? 1 : -1, hh = (s[1] - '0') * 10 + s[2] - '0';
        const char *q = s + 3 + (s[3] == ':');
        k = sg * (hh * 60 + (digito(q[0]) && digito(q[1]) ? (q[0] - '0') * 10 + q[1] - '0' : 0));
    } else {
        static const struct { const char *z; int m; } Z[] = { { "EST", 300 }, { "EDT", 240 }, { "CST", 360 }, { "CDT", 300 }, { "MST", 420 }, { "MDT", 360 }, { "PST", 480 }, { "PDT", 420 } };
        for (size_t j = 0; j < sizeof Z / sizeof *Z; j++) if (!strncmp(s, Z[j].z, 3)) k = Z[j].m;
    }
    return segundos(a, m, d, h, mi, se) + k * 60;
}

/* ---- el feed ---- */

static char *texto_de(Parte de, const char *const *nombres, size_t max)
{
    Parte p;
    for (; *nombres; nombres++) {
        if (!hijo(de, *nombres, &p, NULL)) continue;
        char *x = plano(p), *t = html_a_texto(x, strlen(x), max);
        free(x);
        if (*t) return t;
        free(t);
    }
    return copia("", 0);
}

static void leer_item(Parte de, int atom, Noticia *n)
{
    static const char *const TIT[] = { "title", NULL }, *const RES[] = { "description", "summary", "content:encoded", "content", NULL }, *const FEC[] = { "pubdate", "published", "updated", "dc:date", NULL };
    Parte p, a;
    memset(n, 0, sizeof *n);
    n->titulo = texto_de(de, TIT, 300);
    n->resumen = texto_de(de, RES, RESUMEN_MAX);
    sacar_cola(n->resumen);
    char *f = texto_de(de, FEC, 80);
    n->t = leer_fecha_feed(f);
    free(f);
    if (atom) {
        for (const char *q = de.a; etiqueta(&q, de.b, "link", &p, &a);) {
            char *rel = atributo(a, "rel"), *h = atributo(a, "href");
            if ((!*rel || !strcmp(rel, "alternate")) && !n->enlace) { Parte x = { h, h + strlen(h) }; n->enlace = enlace(plano(x)); }
            free(rel);
            free(h);
        }
    } else if (hijo(de, "link", &p, NULL)) n->enlace = enlace(plano(p));
    if (!n->enlace) n->enlace = copia("", 0);
    for (const char *q = de.a; !n->audio && etiqueta(&q, de.b, "enclosure", &p, &a);) {
        char *tipo = atributo(a, "type"), *u = atributo(a, "url"), *l = atributo(a, "length");
        if (!strncmp(tipo, "audio/", 6)) {
            Parte x = { u, u + strlen(u) };
            n->audio = enlace(plano(x));
            double b = 0;
            for (char *c = l; digito(*c) && b < 1e12; c++) b = b * 10 + (*c - '0');
            n->audio_mb = b / 1e6;
        }
        free(tipo);
        free(u);
        free(l);
    }
    if (!n->audio) n->audio = copia("", 0);
}

int feed_leer_texto(const char *t, size_t n, Feed *f)
{
    static const char *const TIT[] = { "title", NULL };
    const char *fin = t + n, *q = t;
    Parte raiz, canal, it, a;
    int atom = 0;
    memset(f, 0, sizeof *f);
    if (etiqueta(&q, fin, "rss", &raiz, &a)) { if (!hijo(raiz, "channel", &canal, NULL)) return 0; }
    else if (q = t, etiqueta(&q, fin, "rdf:rdf", &raiz, &a)) canal = raiz;
    else if (q = t, etiqueta(&q, fin, "feed", &raiz, &a)) { canal = raiz; atom = 1; }
    else return 0;
    f->v = mem(NOTICIAS_MAX * sizeof *f->v);
    f->nombre = texto_de(canal, TIT, 120);
    for (q = canal.a; f->n < NOTICIAS_MAX && etiqueta(&q, canal.b, atom ? "entry" : "item", &it, &a);) {
        Noticia *x = &f->v[f->n];
        leer_item(it, atom, x);
        if (*x->titulo || *x->resumen) f->n++;
        else { free(x->titulo); free(x->enlace); free(x->resumen); free(x->audio); }
    }
    return 1;
}

int feed_leer(const char *ruta, Feed *f)
{
    FILE *h = fopen(ruta, "rb");
    size_t n = 0, cap = 1 << 16, k;
    char *t;
    memset(f, 0, sizeof *f);
    if (!h) return 0;
    t = malloc(cap);
    while (t && (k = fread(t + n, 1, cap - n, h)) > 0)
        if ((n += k) == cap) { char *x = cap < (32u << 20) ? realloc(t, cap *= 2) : NULL; if (!x) free(t); t = x; }
    fclose(h);
    int ok = t && feed_leer_texto(t, n, f);
    free(t);
    return ok;
}

void feed_liberar(Feed *f)
{
    for (int k = 0; k < f->n; k++) { free(f->v[k].titulo); free(f->v[k].enlace); free(f->v[k].resumen); free(f->v[k].audio); }
    free(f->v);
    free(f->nombre);
    memset(f, 0, sizeof *f);
}
