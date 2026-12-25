/* El registro de contactos y escuchas (ver contacto.h).
 * Copyright (C) 2026 Santiago Roland, Sculptor Astro Soft. GPL v3 o posterior. */
#include "contacto.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "sas_compat.h"

static char may(char c) { return c >= 'a' && c <= 'z' ? (char)(c - 32) : c; }
static int igual_may(const char *a, const char *b)
{
    while (*a && may(*a) == may(*b)) { a++; b++; }
    return may(*a) == may(*b);
}
static int digito(char c) { return c >= '0' && c <= '9'; }

static char *copia(const char *s, size_t n)
{
    char *d = malloc(n + 1);
    if (!d) abort();
    memcpy(d, s, n);
    d[n] = 0;
    return d;
}

static int donde(const Contacto *c, const char *campo)
{
    for (int k = 0; k < c->n; k++) if (igual_may(c->c[k].nombre, campo)) return k;
    return -1;
}

const char *contacto_dar(const Contacto *c, const char *campo)
{
    int k = donde(c, campo);
    return k < 0 ? "" : c->c[k].valor;
}

static void poner_n(Contacto *c, const char *campo, size_t nc, const char *v, size_t nv)
{
    char *nombre = copia(campo, nc);
    for (char *p = nombre; *p; p++) *p = may(*p);
    int k = donde(c, nombre);
    if (!nv) {
        free(nombre);
        if (k < 0) return;
        free(c->c[k].nombre);
        free(c->c[k].valor);
        memmove(c->c + k, c->c + k + 1, (size_t)(c->n - k - 1) * sizeof *c->c);
        c->n--;
        return;
    }
    if (k >= 0) { free(nombre); char *x = copia(v, nv); free(c->c[k].valor); c->c[k].valor = x; return; }
    c->c = realloc(c->c, (size_t)(c->n + 1) * sizeof *c->c);
    if (!c->c) abort();
    c->c[c->n].nombre = nombre;
    c->c[c->n++].valor = copia(v, nv);
}

void contacto_poner(Contacto *c, const char *campo, const char *valor) { poner_n(c, campo, strlen(campo), valor ? valor : "", valor ? strlen(valor) : 0); }

Contacto contacto_copiar(const Contacto *c)
{
    Contacto d = { NULL, 0 };
    for (int k = 0; k < c->n; k++) contacto_poner(&d, c->c[k].nombre, c->c[k].valor);
    return d;
}

int contacto_igual(const Contacto *a, const Contacto *b)
{
    if (a->n != b->n) return 0;
    for (int k = 0; k < a->n; k++) if (strcmp(a->c[k].valor, contacto_dar(b, a->c[k].nombre))) return 0;
    return 1;
}

void contacto_liberar(Contacto *c)
{
    for (int k = 0; k < c->n; k++) { free(c->c[k].nombre); free(c->c[k].valor); }
    free(c->c);
    c->c = NULL;
    c->n = 0;
}

/* ---- lo que dicen los campos ---- */

static int bisiesto(int a) { return (a % 4 == 0 && a % 100) || a % 400 == 0; }
static int dias_mes(int a, int m) { static const int D[] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 }; return D[m - 1] + (m == 2 && bisiesto(a)); }

static int partir_fecha(const char *s, int *a, int *m, int *d)
{
    for (int k = 0; k < 8; k++) if (!digito(s[k])) return 0;
    if (s[8]) return 0;
    *a = (s[0] - '0') * 1000 + (s[1] - '0') * 100 + (s[2] - '0') * 10 + s[3] - '0';
    *m = (s[4] - '0') * 10 + s[5] - '0';
    *d = (s[6] - '0') * 10 + s[7] - '0';
    return *a >= 1890 && *a <= 2200 && *m >= 1 && *m <= 12 && *d >= 1 && *d <= dias_mes(*a, *m);
}

static int partir_hora(const char *s, int *seg)
{
    size_t n = strlen(s);
    for (size_t k = 0; k < n; k++) if (!digito(s[k])) return 0;
    if (n != 4 && n != 6) return 0;
    int h = (s[0] - '0') * 10 + s[1] - '0', m = (s[2] - '0') * 10 + s[3] - '0', g = n == 6 ? (s[4] - '0') * 10 + s[5] - '0' : 0;
    *seg = h * 3600 + m * 60 + g;
    return h < 24 && m < 60 && g < 60;
}

double contacto_hora(const Contacto *c)
{
    int a, m, d, s = 0;
    if (!partir_fecha(contacto_dar(c, "QSO_DATE"), &a, &m, &d)) return NAN;
    if (!partir_hora(contacto_dar(c, "TIME_ON"), &s)) return NAN;
    long y = m <= 2 ? a - 1 : a, era = y / 400, yo = y - era * 400, dy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    return (double)(era * 146097 + yo * 365 + yo / 4 - yo / 100 + dy - 719468) * 86400.0 + s;
}

Hz contacto_frecuencia(const Contacto *c)
{
    const char *s = contacto_dar(c, "FREQ");          /* MHz */
    Hz ent = 0, dec = 0, peso = 1000000;
    if (!digito(*s) && *s != '.') return 0;
    for (; digito(*s); s++) { ent = ent * 10 + (*s - '0'); if (ent > 100000000) return 0; }
    if (*s == '.' || *s == ',') for (s++; digito(*s); s++) { peso /= 10; dec += (*s - '0') * peso; }
    return *s && *s != ' ' ? 0 : ent * 1000000 + dec;
}

int contacto_es_escucha(const Contacto *c) { return may(contacto_dar(c, "SWL")[0]) == 'Y'; }

const char *banda_adif(Hz f)
{
    /* La enumeración «Band» de ADIF, en Hz. */
    static const struct { const char *n; Hz a, b; } B[] = {
        { "2190m", 135700, 137800 }, { "630m", 472000, 479000 }, { "560m", 501000, 504000 }, { "160m", 1800000, 2000000 }, { "80m", 3500000, 4000000 },
        { "60m", 5060000, 5450000 }, { "40m", 7000000, 7300000 }, { "30m", 10100000, 10150000 }, { "20m", 14000000, 14350000 }, { "17m", 18068000, 18168000 },
        { "15m", 21000000, 21450000 }, { "12m", 24890000, 24990000 }, { "10m", 28000000, 29700000 }, { "8m", 40000000, 45000000 }, { "6m", 50000000, 54000000 },
        { "5m", 54000001, 69900000 }, { "4m", 70000000, 71000000 }, { "2m", 144000000, 148000000 }, { "1.25m", 222000000, 225000000 }, { "70cm", 420000000, 450000000 },
        { "33cm", 902000000, 928000000 }, { "23cm", 1240000000, 1300000000 }, { "13cm", 2300000000LL, 2450000000LL }, { "9cm", 3300000000LL, 3500000000LL },
        { "6cm", 5650000000LL, 5925000000LL }, { "3cm", 10000000000LL, 10500000000LL }, { "1.25cm", 24000000000LL, 24250000000LL }, { "6mm", 47000000000LL, 47200000000LL },
        { "4mm", 75500000000LL, 81000000000LL }, { "2.5mm", 119980000000LL, 123000000000LL }, { "2mm", 134000000000LL, 149000000000LL }, { "1mm", 241000000000LL, 250000000000LL } };
    for (size_t k = 0; k < sizeof B / sizeof *B; k++) if (f >= B[k].a && f <= B[k].b) return B[k].n;
    return "";
}

void contacto_poner_frecuencia(Contacto *c, Hz f)
{
    char b[40];
    if (f <= 0) { contacto_poner(c, "FREQ", NULL); contacto_poner(c, "BAND", NULL); return; }
    snprintf(b, sizeof b, "%lld.%06lld", f / 1000000, f % 1000000);
    for (char *p = b + strlen(b) - 1; *p == '0' && p[-1] != '.'; p--) *p = 0;
    contacto_poner(c, "FREQ", b);
    contacto_poner(c, "BAND", banda_adif(f));
}

int adif_fecha(const char *s, char out[9])
{
    char b[48];
    int v[3] = { 0, 0, 0 }, c[3] = { 0, 0, 0 }, k = 0, a, m, d;
    while (*s == ' ') s++;
    for (; *s && k < 3; s++) {
        if (digito(*s)) { if (++c[k] > 8) return 0; v[k] = v[k] * 10 + *s - '0'; }
        else if ((*s == '/' || *s == '-' || *s == '.') && c[k]) k++;
        else if (*s == ' ') break;
        else return 0;
    }
    while (*s == ' ') s++;
    if (*s) return 0;
    if (k == 0 && c[0] == 8) snprintf(b, sizeof b, "%08d", v[0]);
    else if (k == 2 && c[0] == 4 && c[1] <= 2 && c[2] && c[2] <= 2) snprintf(b, sizeof b, "%04d%02d%02d", v[0] % 10000, v[1] % 100, v[2] % 100);
    else if (k == 2 && c[2] == 4 && c[0] <= 2 && c[1] <= 2) snprintf(b, sizeof b, "%04d%02d%02d", v[2] % 10000, v[1] % 100, v[0] % 100);
    else return 0;
    if (!partir_fecha(b, &a, &m, &d)) return 0;
    memcpy(out, b, 9);
    return 1;
}

int adif_hora(const char *s, char out[7])
{
    char b[8];
    int n = 0, seg, puntos = 0;
    while (*s == ' ') s++;
    for (int en = 0; *s && *s != ' '; s++) {
        if (digito(*s)) { if (n >= 6) return 0; b[n++] = *s; en++; }
        else if (*s == ':' && (en == 1 || en == 2)) { if (en == 1) { b[n] = b[n - 1]; b[n - 1] = '0'; n++; } en = 0; puntos++; }
        else return 0;
    }
    while (*s == ' ') s++;
    b[n] = 0;
    if (*s || (puntos && n != 4 + 2 * (puntos - 1)) || !partir_hora(b, &seg)) return 0;
    strcpy(out, b);
    return 1;
}

/* ---- el registro ---- */

void registro_agregar(Registro *r, Contacto c)
{
    if (r->n % 64 == 0) { r->v = realloc(r->v, (size_t)(r->n + 64) * sizeof *r->v); if (!r->v) abort(); }
    r->v[r->n++] = c;
}

void registro_quitar(Registro *r, int k)
{
    if (k < 0 || k >= r->n) return;
    contacto_liberar(&r->v[k]);
    memmove(r->v + k, r->v + k + 1, (size_t)(r->n - k - 1) * sizeof *r->v);
    /* registro_agregar agranda cuando n es múltiplo de 64: acá se ajusta para que siga siendo cierto */
    if (--r->n % 64 == 0 && r->n) { Contacto *v = realloc(r->v, (size_t)r->n * sizeof *r->v); if (v) r->v = v; }
}

void registro_liberar(Registro *r)
{
    for (int k = 0; k < r->n; k++) contacto_liberar(&r->v[k]);
    free(r->v);
    r->v = NULL;
    r->n = 0;
}

/* Cuántos bytes ocupan n letras de UTF-8, sin pasar de max; 0 si no es UTF-8. */
static size_t bytes_utf8(const char *s, size_t n, size_t max)
{
    size_t b = 0;
    while (n--) {
        if (b >= max) return 0;
        unsigned char c = (unsigned char)s[b];
        size_t l = c < 0x80 ? 1 : c >= 0xC2 && c < 0xE0 ? 2 : c >= 0xE0 && c < 0xF0 ? 3 : c >= 0xF0 && c < 0xF5 ? 4 : 0;
        if (!l || b + l > max) return 0;
        for (size_t k = 1; k < l; k++) if (((unsigned char)s[b + k] & 0xC0) != 0x80) return 0;
        b += l;
    }
    return b;
}

static int es_utf8(const char *s, size_t n)
{
    for (size_t b = 0; b < n;) { size_t l = bytes_utf8(s + b, 1, n - b); if (!l) return 0; b += l; }
    return 1;
}

static int termina_bien(const char *t, size_t i, size_t n)
{
    while (i < n && (t[i] == ' ' || t[i] == '\r' || t[i] == '\n' || t[i] == '\t')) i++;
    return i >= n || t[i] == '<';
}

/* Los programas viejos escriben en latin-1. */
static void poner_valor(Contacto *c, const char *nombre, size_t nn, const char *v, size_t nv)
{
    while (nv && (v[nv - 1] == '\r' || v[nv - 1] == '\n' || v[nv - 1] == ' ')) nv--;
    if (memchr(v, 0, nv)) return;
    if (es_utf8(v, nv)) { poner_n(c, nombre, nn, v, nv); return; }
    char *u = malloc(2 * nv + 1);
    size_t m = 0;
    if (!u) abort();
    for (size_t k = 0; k < nv; k++) {
        unsigned char x = (unsigned char)v[k];
        if (x < 0x80) u[m++] = (char)x; else { u[m++] = (char)(0xC0 | (x >> 6)); u[m++] = (char)(0x80 | (x & 0x3F)); }
    }
    poner_n(c, nombre, nn, u, m);
    free(u);
}

/* Lee «<NOMBRE:LARGO:TIPO>» en t[i]='<'. Devuelve dónde sigue, o 0 si no es una etiqueta. largo: -1 si no lo dice. */
static size_t etiqueta(const char *t, size_t i, size_t n, size_t *nombre, size_t *nn, long *largo)
{
    size_t j = i + 1;
    while (j < n && t[j] != ':' && t[j] != '>' && t[j] != '<' && j - i < 80) j++;
    if (j >= n || j == i + 1 || t[j] == '<' || (t[j] != ':' && t[j] != '>')) return 0;
    *nombre = i + 1;
    *nn = j - i - 1;
    *largo = -1;
    if (t[j] == ':') {
        long v = 0;
        int d = 0;
        for (j++; j < n && digito(t[j]); j++, d++) if ((v = v * 10 + t[j] - '0') > 10000000) return 0;
        if (!d) return 0;
        *largo = v;
        if (j < n && t[j] == ':') while (j < n && t[j] != '>' && t[j] != '<') j++;
    }
    return j < n && t[j] == '>' ? j + 1 : 0;
}

int registro_leer_texto(Registro *r, const char *t, size_t n, int *mal)
{
    size_t i = 0, a, na, sigue;
    long largo;
    int leidos = 0, rotos = 0, roto = 0, algo = 0;
    Contacto c = { NULL, 0 };
    if (n >= 3 && !memcmp(t, "\xEF\xBB\xBF", 3)) i = 3;
    while (i < n && (t[i] == ' ' || t[i] == '\r' || t[i] == '\n' || t[i] == '\t')) i++;
    if (i < n && t[i] != '<') {                     /* con encabezado: hasta <EOH> */
        for (; i < n; i++)
            if (t[i] == '<' && (sigue = etiqueta(t, i, n, &a, &na, &largo))) {
                if (na == 3 && may(t[a]) == 'E' && may(t[a + 1]) == 'O' && may(t[a + 2]) == 'H') { i = sigue; algo = 1; break; }
                if (largo > 0 && sigue + (size_t)largo <= n) i = sigue + (size_t)largo - 1; else i = sigue - 1;
            }
        if (!algo) { if (mal) *mal = 0; return -1; }
    }
    while (i < n) {
        if (t[i] != '<' || !(sigue = etiqueta(t, i, n, &a, &na, &largo))) { i++; continue; }
        if (na == 3 && may(t[a]) == 'E' && may(t[a + 1]) == 'O' && may(t[a + 2]) == 'H') { contacto_liberar(&c); roto = 0; algo = 1; i = sigue; continue; }
        if (na == 3 && may(t[a]) == 'E' && may(t[a + 1]) == 'O' && may(t[a + 2]) == 'R') {
            algo = 1;
            if (roto) rotos++;
            if (c.n) { registro_agregar(r, c); leidos++; memset(&c, 0, sizeof c); }
            roto = 0;
            i = sigue;
            continue;
        }
        if (largo < 0) { i = sigue; continue; }
        size_t l = (size_t)largo;
        if (sigue + l > n) { roto = 1; i = sigue; continue; }
        /* El largo debería ser en bytes; hay programas que cuentan letras. */
        if (!termina_bien(t, sigue + l, n)) {
            size_t b = bytes_utf8(t + sigue, l, n - sigue);
            if (b > l && termina_bien(t, sigue + b, n)) l = b;
        }
        poner_valor(&c, t + a, na, t + sigue, l);
        i = sigue + l;
    }
    if (c.n || roto) { rotos++; contacto_liberar(&c); }        /* un contacto sin <EOR>: el archivo está cortado */
    if (mal) *mal = rotos;
    return algo || leidos ? leidos : -1;
}

int registro_leer(Registro *r, const char *ruta, int *mal)
{
    FILE *f = fopen(ruta, "rb");
    if (mal) *mal = 0;
    if (!f) return access(ruta, F_OK) == 0 ? -1 : 0;
    size_t n = 0, cap = 65536, k;
    char *t = malloc(cap);
    while (t && (k = fread(t + n, 1, cap - n, f)) > 0) {
        n += k;
        if (n == cap) {
            char *x = cap < 200000000 ? realloc(t, cap *= 2) : NULL;
            if (!x) { free(t); t = NULL; } else t = x;
        }
    }
    int ok = t && !ferror(f);
    fclose(f);
    if (ok && n) ok = registro_leer_texto(r, t, n, mal) >= 0;
    free(t);
    return ok ? 1 : -1;
}

/* Sin tildes, para los programas que piden ASCII. Lo que no tiene equivalente queda en «?». */
static char *ascii(const char *s)
{
    static const struct { const char *u, *a; } T[] = {
        { "á", "a" }, { "é", "e" }, { "í", "i" }, { "ó", "o" }, { "ú", "u" }, { "ü", "u" }, { "ñ", "n" }, { "ç", "c" }, { "ã", "a" }, { "õ", "o" }, { "â", "a" }, { "ê", "e" },
        { "î", "i" }, { "ô", "o" }, { "û", "u" }, { "à", "a" }, { "è", "e" }, { "ì", "i" }, { "ò", "o" }, { "ù", "u" }, { "ä", "a" }, { "ë", "e" }, { "ï", "i" }, { "ö", "o" }, { "å", "a" }, { "ø", "o" },
        { "Á", "A" }, { "É", "E" }, { "Í", "I" }, { "Ó", "O" }, { "Ú", "U" }, { "Ü", "U" }, { "Ñ", "N" }, { "Ç", "C" }, { "Ã", "A" }, { "Õ", "O" }, { "Â", "A" }, { "Ê", "E" }, { "Ô", "O" }, { "À", "A" },
        { "È", "E" }, { "Ä", "A" }, { "Ö", "O" }, { "Å", "A" }, { "Ø", "O" }, { "æ", "ae" }, { "Æ", "AE" }, { "ß", "ss" }, { "¿", "" }, { "¡", "" }, { "«", "\"" }, { "»", "\"" }, { "“", "\"" }, { "”", "\"" },
        { "’", "'" }, { "‘", "'" }, { "–", "-" }, { "—", "-" }, { "…", "..." }, { "°", " deg" }, { "º", "o" }, { "ª", "a" } };
    char *d = malloc(4 * strlen(s) + 1);
    size_t m = 0;
    if (!d) abort();
    while (*s) {
        unsigned char c = (unsigned char)*s;
        if (c < 0x80) { if ((c >= 32 && c < 127) || c == '\n' || c == '\r') d[m++] = *s; else d[m++] = ' '; s++; continue; }
        size_t k, l = bytes_utf8(s, 1, 4 < strlen(s) ? 4 : strlen(s));
        for (k = 0; k < sizeof T / sizeof *T; k++) if (!strncmp(s, T[k].u, strlen(T[k].u))) break;
        if (k < sizeof T / sizeof *T) { strcpy(d + m, T[k].a); m += strlen(T[k].a); } else d[m++] = '?';
        s += l ? l : 1;
    }
    d[m] = 0;
    return d;
}

int registro_guardar(const Registro *r, const char *ruta, const char *version, int solo_ascii)
{
    char tmp[4200], ts[32];
    time_t t = time(NULL);
    struct tm g;
    if ((size_t)snprintf(tmp, sizeof tmp, "%s.%d.parte", ruta, (int)getpid()) >= sizeof tmp) return 0;
    FILE *f = fopen(tmp, "wb");
    if (!f) return 0;
    gmtime_r(&t, &g);
    strftime(ts, sizeof ts, "%Y%m%d %H%M%S", &g);
    fprintf(f, "Ionosphera - amateur radio and shortwave listening log\n<ADIF_VER:5>3.1.6 <CREATED_TIMESTAMP:15>%s <PROGRAMID:10>Ionosphera <PROGRAMVERSION:%d>%s\n<EOH>\n\n",
            ts, (int)strlen(version), version);
    for (int k = 0; k < r->n; k++) {
        const Contacto *c = &r->v[k];
        for (int j = 0; j < c->n; j++) {
            char *a = solo_ascii ? ascii(c->c[j].valor) : NULL;
            const char *v = a ? a : c->c[j].valor;
            if (*v) fprintf(f, "<%s:%d>%s ", c->c[j].nombre, (int)strlen(v), v);
            free(a);
        }
        fputs("<EOR>\n", f);
    }
    int ok = fflush(f) == 0 && !ferror(f);
#ifndef _WIN32
    ok = ok && fsync(fileno(f)) == 0;
#endif
    if (fclose(f) != 0) ok = 0;
    if (ok && rename(tmp, ruta) == 0) return 1;
    unlink(tmp);
    return 0;
}

static const char *banda_de(const Contacto *c)
{
    const char *b = banda_adif(contacto_frecuencia(c));
    return *b ? b : contacto_dar(c, "BAND");
}

static int el_mismo(const Contacto *a, const Contacto *b)
{
    if (!igual_may(contacto_dar(a, "CALL"), contacto_dar(b, "CALL")) || strcmp(contacto_dar(a, "QSO_DATE"), contacto_dar(b, "QSO_DATE"))) return 0;
    if (strncmp(contacto_dar(a, "TIME_ON"), contacto_dar(b, "TIME_ON"), 4)) return 0;
    if (!igual_may(contacto_dar(a, "MODE"), contacto_dar(b, "MODE")) || contacto_es_escucha(a) != contacto_es_escucha(b)) return 0;
    if (!igual_may(banda_de(a), banda_de(b))) return 0;
    return *banda_de(a) || contacto_frecuencia(a) == contacto_frecuencia(b);
}

/* Ordenados por una clave corta, para no comparar todos con todos. */
typedef struct { const Contacto *c; char clave[32]; } Clave;
static void hacer_clave(Clave *k, const Contacto *c)
{
    memset(k, 0, sizeof *k);
    k->c = c;
    snprintf(k->clave, sizeof k->clave, "%.8s%.4s%.16s", contacto_dar(c, "QSO_DATE"), contacto_dar(c, "TIME_ON"), contacto_dar(c, "CALL"));
    for (char *p = k->clave; *p; p++) *p = may(*p);
}
static int por_clave(const void *a, const void *b) { return strcmp(((const Clave *)a)->clave, ((const Clave *)b)->clave); }

int registro_unir(Registro *dst, Registro *src)
{
    int n0 = dst->n, sumados = 0;
    Clave *o = malloc((size_t)(n0 + 1) * sizeof *o);
    char *nuevo = calloc((size_t)src->n + 1, 1);
    if (!o || !nuevo) abort();
    for (int k = 0; k < n0; k++) hacer_clave(&o[k], &dst->v[k]);
    qsort(o, (size_t)n0, sizeof *o, por_clave);
    for (int j = 0; j < src->n; j++) {
        Clave b;
        hacer_clave(&b, &src->v[j]);
        int a = 0, z = n0, esta = 0;
        while (a < z) { int m = (a + z) / 2; if (strcmp(o[m].clave, b.clave) < 0) a = m + 1; else z = m; }
        for (; a < n0 && !strcmp(o[a].clave, b.clave) && !esta; a++) esta = el_mismo(o[a].c, &src->v[j]);
        nuevo[j] = !esta;
    }
    free(o);                                        /* apuntaba a dst->v, que ahora se mueve */
    for (int j = 0; j < src->n; j++)
        if (nuevo[j]) { registro_agregar(dst, src->v[j]); sumados++; } else contacto_liberar(&src->v[j]);
    free(nuevo);
    free(src->v);
    src->v = NULL;
    src->n = 0;
    return sumados;
}
