/* Horarios de onda corta (ver emisoras.h).
 * Copyright (C) 2026 Santiago Roland, Sculptor Astro Soft. GPL v3 o posterior. */
#include "emisoras.h"
#include "geo.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <zlib.h>
#include "sas_compat.h"

#define DIA(c) ((c) >= '0' && (c) <= '9')
static const char *const DIAS[7] = { "Mo", "Tu", "We", "Th", "Fr", "Sa", "Su" };

/* ---- textos: bloques encadenados, que se liberan juntos ---- */

typedef struct Bloque { struct Bloque *sig; size_t usado; char d[65536]; } Bloque;

/* Guarda n bytes de s, sin blancos en las puntas. Lo de EiBi y el HFCC viene en latin-1. */
static const char *texto(Emisoras *e, const char *s, size_t n)
{
    while (n && isspace((unsigned char)*s)) { s++; n--; }
    while (n && isspace((unsigned char)s[n - 1])) n--;
    if (!n) return "";
    if (n > 400) n = 400;
    Bloque *b = e->textos;
    if (!b || b->usado + 2 * n + 1 > sizeof b->d) {
        b = malloc(sizeof *b);
        if (!b) return "";
        b->sig = e->textos;
        b->usado = 0;
        e->textos = b;
    }
    char *r = b->d + b->usado, *w = r;
    for (size_t k = 0; k < n; k++) {
        unsigned char c = (unsigned char)s[k];
        if (c < 0x20 || (c >= 0x7F && c < 0xA0)) *w++ = ' ';
        else if (c < 0x80) *w++ = (char)c;
        else { *w++ = (char)(0xC0 | c >> 6); *w++ = (char)(0x80 | (c & 0x3F)); }
    }
    *w++ = 0;
    b->usado += (size_t)(w - r);
    return r;
}

static void copiar(char *d, size_t nd, const char *s, size_t n)
{
    while (n && isspace((unsigned char)*s)) { s++; n--; }
    while (n && isspace((unsigned char)s[n - 1])) n--;
    if (n >= nd) n = nd - 1;
    memcpy(d, s, n);
    d[n] = 0;
}

void emisoras_liberar(Emisoras *e)
{
    for (Bloque *b = e->textos, *s; b; b = s) { s = b->sig; free(b); }
    free(e->v); free(e->idiomas); free(e->paises); free(e->destinos); free(e->sitios);
    memset(e, 0, sizeof *e);
}

/* Lugar para uno más, en cero. NULL si no hay memoria. */
static void *mas(void *pv, int *n, size_t uno)
{
    void **v = pv;
    if (*n == 0 || (*n >= 64 && !(*n & (*n - 1)))) {      /* crece al doble, desde 64 */
        void *q = realloc(*v, uno * (size_t)(*n ? 2 * *n : 64));
        if (!q) return NULL;
        *v = q;
    }
    return memset((char *)*v + uno * (size_t)(*n)++, 0, uno);
}

/* La próxima línea de un texto, sin el fin de línea. 0 si no queda. */
static int linea(const char **p, const char *fin, const char **l, size_t *n)
{
    if (*p >= fin) return 0;
    const char *q = memchr(*p, '\n', (size_t)(fin - *p));
    *l = *p;
    *n = (size_t)((q ? q : fin) - *p);
    *p = q ? q + 1 : fin;
    if (*n && (*l)[*n - 1] == '\r') --*n;
    return 1;
}

static size_t blancos(const char *l, size_t n) { size_t k = 0; while (k < n && l[k] == ' ') k++; return k; }

/* ---- los códigos del README ---- */

static const char *grados(const char *p, const char *fin, int max, const char *letras, double *v)
{
    int g = 0, k = 0, m;
    for (; p < fin && k < max && DIA(*p); p++, k++) g = g * 10 + *p - '0';
    if (!k || p >= fin || (*p != letras[0] && *p != letras[1])) return NULL;
    int menos = *p++ == letras[1];
    if (p < fin && *p == ' ') p++;
    if (fin - p < 2 || !DIA(p[0]) || !DIA(p[1]) || (m = (p[0] - '0') * 10 + p[1] - '0') > 59) return NULL;
    p += 2;
    double s = 0;
    if (fin - p > 1 && *p == '\'' && DIA(p[1])) {
        int c = 0;
        for (p++; p < fin && DIA(*p) && c < 2; p++, c++) s = s * 10 + *p - '0';
        if (fin - p > 1 && *p == '.' && DIA(p[1])) { double f = 0.1; for (p++; p < fin && DIA(*p); p++, f /= 10) s += f * (*p - '0'); }
        if (p < fin && *p == '"') p++;
    }
    *v = (g + m / 60.0 + s / 3600) * (menos ? -1 : 1);
    return p;
}

/* Las coordenadas que hay en un renglón: «48N00-16E28», «26S07'40"-28E12'20"». Devuelve cuántas, y dónde empieza la primera. */
static int coordenadas(const char *l, const char *fin, double *lat, double *lon, const char **ini)
{
    int n = 0;
    *lat = *lon = NAN;
    *ini = fin;
    for (const char *p = l; p < fin; ) {
        double a, o;
        const char *q = grados(p, fin, 2, "NS", &a);
        if (q) {
            if (q < fin && *q == '\'') q++;
            while (q < fin && *q == ' ') q++;
            if (q < fin && *q == '-') q++;
            while (q < fin && *q == ' ') q++;
            q = grados(q, fin, 3, "EW", &o);
        }
        if (!q) { p++; continue; }
        if (!n++) { *lat = a; *lon = o; *ini = p; }
        p = q;
    }
    if (n != 1 || fabs(*lat) > 90 || fabs(*lon) > 180) *lat = *lon = NAN;      /* con dos lugares no se elige ninguno */
    return n;
}

static void un_idioma(Emisoras *e, const char *l, size_t n)
{
    size_t k = 3, c;
    if (n < 6 || blancos(l, n) != 3) return;
    for (c = 0; k + c < n && l[k + c] != ' '; c++) if (!isalpha((unsigned char)l[k + c]) && l[k + c] != '-') return;
    if (c < 1 || c > 4 || k + c >= n || !(isupper((unsigned char)l[k]) || l[k] == '-') || (l[k] != '-' && l[k + c + 1] != ' ')) return;
    const char *nom = l + k + c, *fin = l + n, *iso = "";
    while (nom < fin && *nom == ' ') nom++;
    const char *b = fin;
    while (b > nom && b[-1] == ' ') b--;
    if (b > nom && b[-1] == ']') {
        const char *a = b;
        while (a > nom && *a != '[') a--;
        if (*a == '[') { iso = texto(e, a + 1, (size_t)(b - a - 2)); fin = a; }
    }
    for (const char *q = nom; q + 1 < fin; q++) if ((q[0] == ':' && q[1] == ' ') || (q[0] == ' ' && q[1] == '(')) { fin = q; break; }
    Codigo *x = mas(&e->idiomas, &e->n_idiomas, sizeof *x);
    if (x) { x->codigo = texto(e, l + k, c); x->nombre = texto(e, nom, (size_t)(fin - nom)); x->iso = iso; }
}

static void un_pais(Emisoras *e, const char *l, size_t n)
{
    size_t c = 0;
    if (n < 6 || blancos(l, n) != 3) return;
    while (3 + c < n && isupper((unsigned char)l[3 + c])) c++;
    if (c < 1 || c > 3 || 3 + c >= n || l[3 + c] != ' ') return;
    const char *nom = l + 3 + c, *fin = l + n;
    while (fin > nom && (fin[-1] == ' ' || fin[-1] == '*')) fin--;
    while (nom < fin && *nom == ' ') nom++;
    for (const char *q = nom; q + 1 < fin; q++) if (q[0] == ' ' && q[1] == ' ') return;
    if (nom >= fin) return;
    Codigo *x = mas(&e->paises, &e->n_paises, sizeof *x);
    if (x) { x->codigo = texto(e, l + 3, c); x->nombre = texto(e, nom, (size_t)(fin - nom)); x->iso = ""; }
}

static void un_destino(Emisoras *e, const char *l, size_t n)
{
    size_t c = 0;
    if (n < 6 || blancos(l, n) != 3) return;
    while (3 + c < n && isalpha((unsigned char)l[3 + c])) c++;
    if (c < 2 || c > 3) return;
    const char *q = l + 3 + c, *fin = l + n;
    while (q < fin && *q == ' ') q++;
    if (fin - q < 3 || q[0] != '-' || q[1] != ' ') return;
    q += 2;
    for (const char *z = q; z + 1 < fin; z++) if (z[0] == ' ' && z[1] == '(') { fin = z; break; }
    Codigo *x = mas(&e->destinos, &e->n_destinos, sizeof *x);
    if (x) { x->codigo = texto(e, l + 3, c); x->nombre = texto(e, q, (size_t)(fin - q)); x->iso = ""; }
}

static const SitioTx *buscar_sitio(const Emisoras *e, const char *pais, const char *codigo)
{
    for (int k = 0; k < e->n_sitios; k++) if (!strcmp(e->sitios[k].pais, pais) && !strcmp(e->sitios[k].codigo, codigo)) return &e->sitios[k];
    return NULL;
}

/* pais guarda el del último encabezado: los renglones con más margen son de él. */
static void un_sitio(Emisoras *e, const char *l, size_t n, char pais[4])
{
    size_t b = blancos(l, n), c = 0;
    const char *q = l + b, *fin = l + n;
    if (b == n) return;
    if (b == 3) {
        while (b + c < n && isupper((unsigned char)l[b + c])) c++;
        if (c < 1 || c > 3 || b + c >= n || l[b + c] != ':') { *pais = 0; return; }
        copiar(pais, 4, l + b, c);
        for (q = l + b + c + 1; q < fin && *q == ' '; q++) {}
    } else if (!*pais || b < 6 || b > 12) { *pais = 0; return; }
    char cod[4] = "";
    if (fin - q > 2 && isalpha((unsigned char)q[0])) {
        int m = q[1] == '-' ? 1 : isalnum((unsigned char)q[1]) && q[2] == '-' ? 2 : 0;
        if (m && q + m + 1 < fin && q[m + 1] != ' ') { copiar(cod, sizeof cod, q, (size_t)m); q += m + 1; }
    }
    if (!*cod && buscar_sitio(e, pais, "")) return;                  /* sigue al renglón anterior */
    double lat, lon;
    const char *ini;
    coordenadas(q, fin, &lat, &lon, &ini);
    while (ini > q && strchr(" ,-", ini[-1])) ini--;
    if (ini - q > 8 && !memcmp(ini - 8, " except:", 8)) ini -= 8;
    SitioTx *s = (SitioTx *)buscar_sitio(e, pais, cod);              /* repetido: vale el último, como en emisoras.py */
    if (!s) s = mas(&e->sitios, &e->n_sitios, sizeof *s);
    if (!s) return;
    strcpy(s->pais, pais);
    strcpy(s->codigo, cod);
    s->nombre = texto(e, q, (size_t)(ini - q));
    s->lat = lat;
    s->lon = lon;
}

static int leer_codigos(Emisoras *e, const char *t, size_t n)
{
    const char *p = t, *fin = t + n, *l;
    size_t m;
    /* Las secciones están nombradas en el índice y otra vez donde empiezan: vale la última «D) Codes used». */
    for (const char *q = t; linea(&q, fin, &l, &m); ) if (m > 13 && !memcmp(l, "D) Codes used", 13)) p = q;
    static const char *const SEC[] = { "I)", "II)", "III)", "IV)" };
    int s = -1;
    char pais[4] = "";
    while (linea(&p, fin, &l, &m)) {
        size_t b = blancos(l, m);
        int es = 0;
        for (int k = 0; b >= 1 && b <= 4 && k < 4; k++) {
            size_t z = strlen(SEC[k]);
            if (m > b + z && !memcmp(l + b, SEC[k], z) && l[b + z] == ' ') { es = 1; s = k; }
        }
        if (es) continue;
        if (s == 0) un_idioma(e, l, m);
        else if (s == 1) un_pais(e, l, m);
        else if (s == 2) un_destino(e, l, m);
        else if (s == 3) un_sitio(e, l, m, pais);
    }
    return e->n_idiomas >= 100 && e->n_paises >= 100 && e->n_destinos >= 20 && e->n_sitios >= 300;
}

int eibi_codigos_vale(const char *t, size_t n)
{
    Emisoras e;
    memset(&e, 0, sizeof e);
    int r = leer_codigos(&e, t, n);
    emisoras_liberar(&e);
    return r;
}

static const Codigo *codigo(const Codigo *v, int n, const char *c, size_t nc)
{
    for (int k = 0; k < n; k++) if (strlen(v[k].codigo) == nc && !memcmp(v[k].codigo, c, nc)) return &v[k];
    return NULL;
}

static const char *nombre_destino(Emisoras *e, const char *c)
{
    static const char *const LADO[] = { "C", "Central", "E", "East", "N", "North", "S", "South", "W", "West" };
    size_t n = strlen(c);
    const Codigo *x = codigo(e->destinos, e->n_destinos, c, n);
    if (!x) x = codigo(e->paises, e->n_paises, c, n);
    if (x || n < 2) return x ? x->nombre : "";
    x = codigo(e->destinos, e->n_destinos, c + 1, n - 1);
    for (int k = 0; x && k < 10; k += 2) if (*c == LADO[k][0]) {
        char b[80];
        snprintf(b, sizeof b, "%s %s", LADO[k + 1], !strcmp(x->nombre, "America(s)") ? "America" : x->nombre);
        char igual[16];
        copiar(igual, sizeof igual, c, n);
        Codigo *d = mas(&e->destinos, &e->n_destinos, sizeof *d);     /* queda anotado: la próxima lo encuentra */
        if (!d) return "";
        d->codigo = texto(e, igual, strlen(igual));
        d->nombre = texto(e, b, strlen(b));
        d->iso = "";
        return d->nombre;
    }
    return "";
}

/* ---- el CSV de EiBi ---- */

static int minutos(const char *s, size_t n)
{
    if (n != 4) return -1;
    for (int k = 0; k < 4; k++) if (!DIA(s[k])) return -1;
    int h = (s[0] - '0') * 10 + s[1] - '0', m = (s[2] - '0') * 10 + s[3] - '0';
    return m > 59 || h * 60 + m > 1440 ? -1 : h * 60 + m;
}

static int dia_num(const char *s) { for (int k = 0; k < 7; k++) if (!memcmp(s, DIAS[k], 2)) return k; return -1; }

/* Los días fijos, o 0 si es otra cosa. */
static unsigned leer_dias(const char *s)
{
    size_t n = strlen(s);
    unsigned d = 0;
    if (!n) return 127;
    if (strspn(s, "1234567") == n) { for (; *s; s++) d |= 1u << (*s - '1'); return d; }
    if (n == 5 && s[2] == '-') {
        int a = dia_num(s), b = dia_num(s + 3);
        if (a < 0 || b < 0) return 0;
        for (;; a = (a + 1) % 7) { d |= 1u << a; if (a == b) return d; }
    }
    while (*s) {
        int a = s[1] ? dia_num(s) : -1;
        if (a < 0) return 0;
        d |= 1u << a;
        s += 2;
        if (*s == ',') s++;
    }
    return d;
}

/* «2510», día y mes, a 1025. 0 si está vacío, −1 si está mal. */
static int dia_mes(const char *s, size_t n)
{
    static const int LARGO[] = { 31, 29, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    if (!n) return 0;
    if (n != 4) return -1;
    for (int k = 0; k < 4; k++) if (!DIA(s[k])) return -1;
    int d = (s[0] - '0') * 10 + s[1] - '0', m = (s[2] - '0') * 10 + s[3] - '0';
    return m < 1 || m > 12 || d < 1 || d > LARGO[m - 1] ? -1 : m * 100 + d;
}

/* La última columna: «3110», «[1126]» o «3110[1019]». */
static int fin_y_oida(const char *s, Emisora *m)
{
    const char *c = strchr(s, '[');
    m->termina = dia_mes(s, c ? (size_t)(c - s) : strlen(s));
    if (m->termina < 0) return 0;
    if (!c) return 1;
    if (strlen(c) != 6 || c[5] != ']' || !DIA(c[1]) || !DIA(c[2]) || !DIA(c[3]) || !DIA(c[4])) return 0;
    int mes = (c[1] - '0') * 10 + c[2] - '0';
    if (mes < 1 || mes > 12) return 0;
    m->oida = (2000 + (c[3] - '0') * 10 + c[4] - '0') * 100 + mes;
    return 1;
}

static double leer_khz_pto(const char *s)
{
    double v = 0, f = 0;
    if (!DIA(*s)) return -1;
    for (; *s; s++) {
        if (*s == '.' && !f) f = 1;
        else if (!DIA(*s)) return -1;
        else if (f) v += (*s - '0') * (f /= 10);
        else v = v * 10 + *s - '0';
    }
    return v;
}

static int una_fila(Emisoras *e, const char *l, size_t n)
{
    char c[11][64];
    const char *fin = l + n;
    int k = 0;
    for (const char *p = l; k < 11; k++) {
        const char *q = memchr(p, ';', (size_t)(fin - p));
        if (!q) q = fin;
        copiar(c[k], sizeof c[k], p, (size_t)(q - p));
        if (q == fin) { k++; break; }
        p = q + 1;
    }
    if (k < 11) return 0;
    Emisora m;
    memset(&m, 0, sizeof m);
    m.khz = leer_khz_pto(c[0]);
    if (!(m.khz > 0 && m.khz < 30000) || strlen(c[1]) != 9 || c[1][4] != '-') return 0;
    m.desde = minutos(c[1], 4);
    m.hasta = minutos(c[1] + 5, 4);
    m.dias = leer_dias(c[2]);
    if (!m.dias) copiar(m.nota, sizeof m.nota, c[2], strlen(c[2]));
    m.empieza = dia_mes(c[9], strlen(c[9]));
    if (m.desde < 0 || m.hasta < 0 || m.empieza < 0 || !fin_y_oida(c[10], &m)) return 0;
    m.persistencia = *c[8] ? c[8][strlen(c[8]) - 1] - '0' : 0;
    copiar(m.pais, sizeof m.pais, c[3], strlen(c[3]));
    m.emisora = texto(e, c[4], strlen(c[4]));
    m.idioma = texto(e, c[5], strlen(c[5]));
    m.destino = nombre_destino(e, c[6]);
    m.acimut = -1;
    char nom[160] = "";
    for (const char *p = c[5]; *p; ) {                               /* «F,E» son dos */
        size_t z = strcspn(p, ",");
        const Codigo *x = codigo(e->idiomas, e->n_idiomas, p, z);
        if (x && strlen(nom) + strlen(x->nombre) + 3 < sizeof nom) { if (*nom) strcat(nom, ", "); strcat(nom, x->nombre); }
        p += z;
        if (*p) p++;
    }
    /* el nombre ya está en UTF-8: no pasa otra vez por texto() si es uno solo */
    const Codigo *x = codigo(e->idiomas, e->n_idiomas, c[5], strlen(c[5]));
    m.idioma_nombre = x ? x->nombre : texto(e, nom, strlen(nom));
    /* El sitio: «r», del país de la emisora; «/RUS-s», en otro. Sin código no se sabe, salvo que el país tenga uno solo. */
    const char *cod = c[7];
    if (*cod == '/') {
        size_t z = strcspn(cod + 1, "-");
        copiar(m.tx_pais, sizeof m.tx_pais, cod + 1, z);
        cod += 1 + z;
        if (*cod) cod++;
    } else strcpy(m.tx_pais, m.pais);
    const SitioTx *s = strlen(cod) < 4 ? buscar_sitio(e, m.tx_pais, cod) : NULL;
    m.sitio = s ? s->nombre : "";
    m.lat = s ? s->lat : NAN;
    m.lon = s ? s->lon : NAN;
    if (!s && !*c[7]) *m.tx_pais = 0;
    Emisora *d = mas(&e->v, &e->n, sizeof *d);
    if (d) *d = m;
    return 1;
}

static void poner_paises(Emisoras *e)
{
    for (int k = 0; k < e->n; k++) {
        const Codigo *x = codigo(e->paises, e->n_paises, e->v[k].tx_pais, strlen(e->v[k].tx_pais));
        e->v[k].tx_nombre = x ? x->nombre : "";
    }
}

int emisoras_leer(Emisoras *e, const char *csv, size_t ncsv, const char *readme, size_t nreadme)
{
    static const char CABEZA[] = "kHz:";
    const char *p = csv, *fin = csv + ncsv, *l;
    size_t n;
    memset(e, 0, sizeof *e);
    if (!leer_codigos(e, readme, nreadme) || !linea(&p, fin, &l, &n) || n < 40 || memcmp(l, CABEZA, 4) || !memchr(l, ';', n)) { emisoras_liberar(e); return 0; }
    while (linea(&p, fin, &l, &n)) if (blancos(l, n) < n && !una_fila(e, l, n)) e->errores++;
    if (!e->n) { emisoras_liberar(e); return 0; }
    poner_paises(e);
    return 1;
}

/* ---- el HFCC ---- */

static unsigned le(const unsigned char *p, int n) { unsigned v = 0; while (n--) v = v << 8 | p[n]; return v; }

/* Un archivo de adentro del zip, descomprimido y con un 0 al final. `sirve` dice si es el que se busca. */
static char *del_zip(const unsigned char *z, size_t n, int (*sirve)(const char *nombre), char *cual, size_t *largo)
{
    size_t f;
    if (n < 22) return NULL;
    for (f = n - 22; le(z + f, 4) != 0x06054b50; f--) if (!f || n - f > 66000) return NULL;
    unsigned cuantos = le(z + f + 10, 2);
    size_t p = le(z + f + 16, 4);
    for (; cuantos-- && p + 46 <= n && le(z + p, 4) == 0x02014b50; p += 46 + le(z + p + 28, 2) + le(z + p + 30, 2) + le(z + p + 32, 2)) {
        unsigned met = le(z + p + 10, 2), nn = le(z + p + 28, 2);
        size_t com = le(z + p + 20, 4), des = le(z + p + 24, 4), loc = le(z + p + 42, 4);
        char nom[64];
        if (nn >= sizeof nom || p + 46 + nn > n) continue;
        for (unsigned k = 0; k < nn; k++) nom[k] = (char)tolower(z[p + 46 + k]);
        nom[nn] = 0;
        if (!sirve(nom)) continue;
        if (loc + 30 > n || le(z + loc, 4) != 0x04034b50 || des > 8000000) return NULL;
        size_t d = loc + 30 + le(z + loc + 26, 2) + le(z + loc + 28, 2);
        if (d > n || com > n - d || (met != 0 && met != 8) || (!met && com != des)) return NULL;
        char *r = malloc(des + 1);
        if (!r) return NULL;
        if (met == 0) memcpy(r, z + d, des);
        else {
            z_stream s;
            memset(&s, 0, sizeof s);
            s.next_in = (Bytef *)(z + d);
            s.avail_in = (uInt)com;
            s.next_out = (Bytef *)r;
            s.avail_out = (uInt)des;
            int ok = inflateInit2(&s, -15) == Z_OK && inflate(&s, Z_FINISH) == Z_STREAM_END && s.total_out == des;
            inflateEnd(&s);
            if (!ok) { free(r); return NULL; }
        }
        r[des] = 0;
        *largo = des;
        if (cual) strcpy(cual, nom);
        return r;
    }
    return NULL;
}

static int es_horario(const char *n) { return strlen(n) == 12 && (*n == 'a' || *n == 'b') && DIA(n[1]) && DIA(n[2]) && !memcmp(n + 3, "all", 3) && DIA(n[6]) && DIA(n[7]) && !strcmp(n + 8, ".txt"); }
static int es_sitios(const char *n) { return !strcmp(n, "site.txt"); }
static int es_cadenas(const char *n) { return !strcmp(n, "broadcas.txt"); }

typedef struct { double khz, kw; int desde, hasta, acimut, empieza, termina; unsigned dias; char sitio[4], ant[4], idioma[4], cadena[4]; } Hfcc;
typedef struct { char cod[4], pais[4]; const char *nombre; double lat, lon; } SitioH;

static int por_khz(const void *a, const void *b) { double x = ((const Hfcc *)a)->khz, y = ((const Hfcc *)b)->khz; return (x > y) - (x < y); }

static int comparten(int a0, int a1, int b0, int b1)               /* minutos en común; pueden cruzar la medianoche */
{
    int a[2][2] = { { a0, a1 }, { 0, 0 } }, b[2][2] = { { b0, b1 }, { 0, 0 } }, t = 0;
    if (a0 >= a1) { a[0][1] = 1440; a[1][1] = a1; }
    if (b0 >= b1) { b[0][1] = 1440; b[1][1] = b1; }
    for (int i = 0; i < 2; i++) for (int k = 0; k < 2; k++) {
        int d = a[i][0] > b[k][0] ? a[i][0] : b[k][0], h = a[i][1] < b[k][1] ? a[i][1] : b[k][1];
        if (h > d) t += h - d;
    }
    return t;
}

static int leer_hfcc(const char *t, size_t n, Hfcc **v)
{
    static const char *const COL[] = { "FREQ", "STRT", "STOP", "CIRAF ZONES", "LOC", "POWR", "AZIMUTH", "SLW", "ANT", "DAYS", "FDATE", "TDATE" };
    const char *p = t, *fin = t + n, *l;
    size_t m, a[24], b[24];                                         /* las columnas salen de la línea de regla */
    int nc = 0, visto = 0, nv = 0;
    *v = NULL;
    while (linea(&p, fin, &l, &m)) {
        if (m > 2 && !nc && l[0] == ';' && l[1] == '-') {
            size_t ini = 0;
            for (size_t k = 0; k <= m && nc < 24; k++) if (k == m || l[k] == '+') { a[nc] = ini; b[nc++] = k; ini = k + 1; }
        } else if (m > 5 && !memcmp(l, ";FREQ", 5)) {
            if (nc < 18) break;
            visto = 1;
            for (int k = 0; k < 12; k++) {
                char c[40];
                size_t i = a[k] + (k == 0);
                copiar(c, sizeof c, l + i, b[k] <= m ? b[k] - i : 0);
                if (strcmp(c, COL[k])) visto = 0;
            }
            if (!visto) break;
        } else if (m && *l != ';' && blancos(l, m) < m) {
            if (!visto || m < b[17]) continue;
            char c[18][40];
            for (int k = 0; k < 18; k++) copiar(c[k], sizeof c[k], l + a[k], b[k] - a[k]);
            Hfcc h;
            memset(&h, 0, sizeof h);
            h.khz = leer_khz_pto(c[0]);
            h.desde = minutos(c[1], strlen(c[1]));
            h.hasta = minutos(c[2], strlen(c[2]));
            h.kw = leer_khz_pto(c[5]);
            h.empieza = dia_mes(c[10], strlen(c[10]) == 6 ? 4 : 0);
            h.termina = dia_mes(c[11], strlen(c[11]) == 6 ? 4 : 0);
            for (const char *d = c[9]; *d; d++) if (*d >= '1' && *d <= '7') h.dias |= 1u << (*d - '1' + 6) % 7;      /* acá 1 es domingo */
            if (h.khz <= 0 || h.desde < 0 || h.hasta < 0 || h.kw < 0 || !h.dias || h.empieza < 0 || h.termina < 0) continue;
            /* pone 0 tanto si apunta al norte como si no es direccional: no se puede saber */
            int az = DIA(*c[6]) ? atoi(c[6]) : 0;
            h.acimut = az > 0 && az < 360 ? az : -1;
            copiar(h.sitio, 4, c[4], strlen(c[4]));
            copiar(h.ant, 4, c[8], strlen(c[8]));
            copiar(h.idioma, 4, c[14], strlen(c[14]));
            copiar(h.cadena, 4, c[16], strlen(c[16]));
            Hfcc *d = mas(v, &nv, sizeof h);
            if (d) *d = h;
        }
    }
    return visto ? nv : 0;
}

static int leer_sitios_h(Emisoras *e, const char *t, size_t n, SitioH **v)
{
    const char *p = t, *fin = t + n, *l, *ini;
    size_t m;
    int nv = 0;
    *v = NULL;
    while (linea(&p, fin, &l, &m)) {
        double la, lo;
        if (m < 50 || *l == ';') continue;
        const char *q = l + 39;
        q = grados(q, l + m, 2, "NS", &la);
        while (q && q < l + m && *q == ' ') q++;
        ini = q ? grados(q, l + m, 3, "EW", &lo) : NULL;
        if (!ini) continue;
        SitioH *s = mas(v, &nv, sizeof *s);
        if (!s) break;
        copiar(s->cod, 4, l, 3);
        s->nombre = texto(e, l + 4, 30);
        copiar(s->pais, 4, l + 35, 3);
        s->lat = la;
        s->lon = lo;
    }
    return nv;
}

static const SitioH *sitio_h(const SitioH *v, int n, const char *c)
{
    for (int k = 0; k < n; k++) if (!strcmp(v[k].cod, c)) return &v[k];
    return NULL;
}

/* El HFCC usa ISO 639-3, que EiBi anota al lado de cada idioma. */
static const Codigo *por_iso(const Emisoras *e, const char *h)
{
    char c[4] = "";
    for (int k = 0; k < 3 && h[k]; k++) { c[k] = (char)tolower((unsigned char)h[k]); c[k + 1] = 0; }
    if (!strcmp(c, "zho")) strcpy(c, "cmn");                        /* «chino», a secas: mandarín */
    if (strlen(c) != 3) return NULL;
    for (int k = 0; k < e->n_idiomas; k++) if (!strcmp(e->idiomas[k].iso, c)) return &e->idiomas[k];
    return NULL;
}

int emisoras_sumar_hfcc(Emisoras *e, const void *zip, size_t n)
{
    char nom[64] = "";
    size_t nh = 0, ns = 0, nb = 0;
    char *th = del_zip(zip, n, es_horario, nom, &nh), *ts = del_zip(zip, n, es_sitios, NULL, &ns), *tb = del_zip(zip, n, es_cadenas, NULL, &nb);
    Hfcc *h = NULL;
    SitioH *s = NULL;
    int cuantos = th ? leer_hfcc(th, nh, &h) : 0, cs = ts ? leer_sitios_h(e, ts, ns, &s) : 0, eibi = e->n;
    if (cuantos && cs) {
        char *hay = calloc((size_t)cuantos, 1);
        qsort(h, (size_t)cuantos, sizeof *h, por_khz);
        for (int k = 0; hay && k < eibi; k++) {
            Emisora *m = &e->v[k];
            int a = 0, b = cuantos, quedan = 0, largo = comparten(m->desde, m->hasta, m->desde, m->hasta);
            const Hfcc *cual = NULL;
            if (m->persistencia == 8 || m->persistencia == (*nom == 'b' ? 5 : 4)) continue;
            while (a < b) { int c = (a + b) / 2; if (h[c].khz < m->khz - 1e-6) a = c + 1; else b = c; }
            for (; a < cuantos && h[a].khz <= m->khz + 1e-6; a++) {
                int com = comparten(m->desde, m->hasta, h[a].desde, h[a].hasta);
                if (!com) continue;
                hay[a] = 1;                                         /* EiBi tiene algo ahí a esa hora */
                const SitioH *x = sitio_h(s, cs, h[a].sitio);
                if (!x || !isfinite(m->lat) || 2 * com < largo || (m->dias && !(m->dias & h[a].dias)) || geo_distancia(m->lat, m->lon, x->lat, x->lon) > 100) continue;
                if (!cual) { cual = &h[a]; quedan = 1; }
                else if (h[a].kw != cual->kw || h[a].acimut != cual->acimut || strcmp(h[a].ant, cual->ant)) quedan = 2;
            }
            if (quedan == 1) { m->kw = cual->kw; m->acimut = cual->acimut; e->con_potencia++; }      /* con dos distintas no se elige */
        }
        for (int k = 0; hay && k < cuantos; k++) {
            if (hay[k]) continue;
            const SitioH *x = sitio_h(s, cs, h[k].sitio);
            const Codigo *id = por_iso(e, h[k].idioma), *pa = x ? codigo(e->paises, e->n_paises, x->pais, strlen(x->pais)) : NULL;
            Emisora m;
            memset(&m, 0, sizeof m);
            m.khz = h[k].khz; m.desde = h[k].desde; m.hasta = h[k].hasta; m.dias = h[k].dias; m.kw = h[k].kw; m.acimut = h[k].acimut;
            m.empieza = h[k].empieza; m.termina = h[k].termina;
            m.persistencia = 6;
            m.solo_hfcc = 1;
            m.emisora = texto(e, h[k].cadena, strlen(h[k].cadena));
            const char *p = tb, *l;
            size_t c, nc = strlen(h[k].cadena);
            while (tb && nc && linea(&p, tb + nb, &l, &c)) if (c > 4 && *l != ';' && !memcmp(l, h[k].cadena, nc) && l[3] == ' ') { m.emisora = texto(e, l + 4, c - 4); break; }
            m.idioma = id ? id->codigo : texto(e, h[k].idioma, strlen(h[k].idioma));
            m.idioma_nombre = id ? id->nombre : "";
            m.destino = "";
            m.sitio = x ? x->nombre : "";
            if (x) strcpy(m.tx_pais, x->pais);
            m.tx_nombre = pa ? pa->nombre : "";
            m.lat = x ? x->lat : NAN;
            m.lon = x ? x->lon : NAN;
            Emisora *d = mas(&e->v, &e->n, sizeof *d);
            if (d) { *d = m; e->de_hfcc++; }
        }
        free(hay);
    }
    free(h); free(s); free(th); free(ts); free(tb);
    return cuantos && cs;
}

/* ---- el calendario ---- */

static int dia_semana(const struct tm *t) { return (t->tm_wday + 6) % 7; }          /* 0, lunes */

/* El último domingo de marzo o de octubre, como mes × 100 + día. */
static int ultimo_domingo(int anio, int mes)
{
    int y = anio - (mes < 3), m = mes;                              /* Sakamoto */
    static const int T[] = { 0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4 };
    int w = (y + y / 4 - y / 100 + y / 400 + T[m - 1] + 31) % 7;    /* el día 31; 0, domingo */
    return mes * 100 + 31 - w;
}

static int es_verano(const struct tm *t)
{
    int hoy = (t->tm_mon + 1) * 100 + t->tm_mday;
    return hoy >= ultimo_domingo(t->tm_year + 1900, 3) && hoy < ultimo_domingo(t->tm_year + 1900, 10);
}

void temporada(double t, char out[4])
{
    time_t x = (time_t)t;
    struct tm m;
    gmtime_r(&x, &m);
    int verano = es_verano(&m), anio = m.tm_year % 100;
    if (!verano && m.tm_mon < 6) anio = (anio + 99) % 100;
    out[0] = verano ? 'a' : 'b';
    out[1] = (char)('0' + anio / 10);
    out[2] = (char)('0' + anio % 10);
    out[3] = 0;
}

int emisora_ese_dia(const Emisora *m, double t)
{
    static const char *const MES[] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
    static const int LARGO[] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    time_t x = (time_t)floor(t);
    struct tm f;
    gmtime_r(&x, &f);
    int verano = es_verano(&f), hoy = (f.tm_mon + 1) * 100 + f.tm_mday, a = m->empieza, b = m->termina, d;
    if (m->persistencia == 8 || (m->persistencia == 4 && verano) || (m->persistencia == 5 && !verano)) return 0;
    if (a && b) { if (a <= b ? hoy < a || hoy > b : hoy < a && hoy > b) return 0; }
    else if (m->persistencia == 6 && (a || b)) {
        /* una sola fecha: se cuenta desde el comienzo de la temporada. En las demás es solo un dato, según el README */
        int ini = verano ? 325 : 1025;
#define ORDEN(v) ((v) < ini ? (v) + 10000 : (v))
        if ((a && ORDEN(hoy) < ORDEN(a)) || (b && ORDEN(hoy) > ORDEN(b))) return 0;
    }
    if (m->dias) return (m->dias >> dia_semana(&f)) & 1;
    const char *n = m->nota;
    if (!strcmp(n, "LSB") || !strcmp(n, "USB")) return 1;
    if (!strcmp(n, "Last7")) {
        int y = f.tm_year + 1900, largo = LARGO[f.tm_mon] + (f.tm_mon == 1 && y % 4 == 0 && (y % 100 || y % 400 == 0));
        return dia_semana(&f) == 6 && f.tm_mday + 7 > largo;
    }
    if (n[0] >= '1' && n[0] <= '5' && n[1] == '.' && strlen(n) == 4 && (d = dia_num(n + 2)) >= 0) return dia_semana(&f) == d && (f.tm_mday - 1) / 7 + 1 == n[0] - '0';
    if (DIA(n[0])) {
        size_t c = DIA(n[1]) ? 2 : 1;
        for (int k = 0; k < 12; k++) if (!strcmp(n + c, MES[k])) return f.tm_mday == atoi(n) && f.tm_mon == k;
    }
    return -1;
}

int emisora_al_aire(const Emisora *m, double t)
{
    int ahora = (int)(fmod(floor(t / 60), 1440));
    if (m->desde < m->hasta) return ahora >= m->desde && ahora < m->hasta ? emisora_ese_dia(m, t) : 0;
    if (ahora >= m->desde) return emisora_ese_dia(m, t);
    return ahora < m->hasta ? emisora_ese_dia(m, t - 86400) : 0;
}
