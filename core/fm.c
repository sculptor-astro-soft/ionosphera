/* Emisoras de FM lejanas (ver fm.h).
 * Copyright (C) 2026 Santiago Roland, Sculptor Astro Soft. GPL v3 o posterior. */
#include "fm.h"
#include "geo.h"
#include "localidades.h"

#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define CAMPOS 40

/* Un renglón de CSV: parte `r`, que se modifica. Entiende las comillas. Devuelve cuántos campos. */
static int partir(char *r, char sep, char **c, int max)
{
    int n = 0;
    while (n < max) {
        char *w = r;
        int com = 0, sigue = 0;
        c[n++] = w;
        for (; *r; r++) {
            if (*r == '"') { if (com && r[1] == '"') *w++ = *r++; else com = !com; }
            else if (*r == sep && !com) { sigue = 1; r++; break; }
            else *w++ = *r;
        }
        *w = 0;
        if (!sigue) break;
    }
    return n;
}

static char *recortar(char *s)
{
    while (isspace((unsigned char)*s)) s++;
    for (size_t n = strlen(s); n && isspace((unsigned char)s[n - 1]); ) s[--n] = 0;
    return s;
}

static int columna(char **c, int n, const char *nombre)
{
    for (int k = 0; k < n; k++) if (!strcmp(recortar(c[k]), nombre)) return k;
    return -1;
}

/* Un número con punto o coma, sin depender del idioma. NAN si no empieza con uno; en *fin, dónde termina. */
static double numero(const char *s, const char **fin)
{
    double v = 0, d = 1;
    int hay = 0, menos;
    while (*s == ' ') s++;
    if ((menos = *s == '-')) s++;
    for (; *s >= '0' && *s <= '9'; s++, hay = 1) v = v * 10 + (*s - '0');
    if ((*s == '.' || *s == ',') && s[1] >= '0' && s[1] <= '9') for (s++; *s >= '0' && *s <= '9'; s++, hay = 1) v += (*s - '0') * (d /= 10);
    if (fin) *fin = s;
    return hay ? menos ? -v : v : NAN;
}

static void copiar(char *a, const char *b, size_t n)
{
    size_t k = strlen(b);
    if (k >= n) { k = n - 1; while (k && ((unsigned char)b[k] & 0xC0) == 0x80) k--; }          /* sin cortar una letra */
    memcpy(a, b, k);
    a[k] = 0;
}

static int sumar(ListaFm *l, const Fm *f)
{
    if (!(f->mhz >= 60 && f->mhz <= 110) || !(fabs(f->lat) <= 90) || !(fabs(f->lon) <= 180)) return 0;
    if (l->n == l->cabe) {
        l->cabe = l->cabe ? 2 * l->cabe : 1024;
        if (!(l->v = realloc(l->v, (size_t)l->cabe * sizeof *l->v))) abort();
    }
    l->v[l->n++] = *f;
    return 1;
}

void fm_liberar(ListaFm *l) { free(l->v); memset(l, 0, sizeof *l); }

/* Recorre los renglones; f recibe los campos, y con n < 0 el encabezado. Las comillas pueden traer un salto de renglón. */
static char *renglon(char **p)
{
    char *a = *p, *b = a;
    int com = 0;
    if (!*a) return NULL;
    for (; *b && (com || *b != '\n'); b++) if (*b == '"') com = !com;
    *p = *b ? b + 1 : b;
    if (b > a && b[-1] == '\r') b[-1] = 0;
    *b = 0;
    return a;
}
static char *copia(const char *s, size_t n)
{
    char *t = malloc(n + 1);
    if (!t) return NULL;
    if (n >= 3 && !memcmp(s, "\xEF\xBB\xBF", 3)) { s += 3; n -= 3; }
    memcpy(t, s, n);
    t[n] = 0;
    return t;
}

int fm_sumar_anatel(ListaFm *l, const char *csv, size_t n)
{
    static const struct { const char *clase; double kw; } MAXIMA[] = { { "E1", 100 }, { "E2", 75 }, { "E3", 60 }, { "A1", 50 }, { "A2", 30 }, { "A3", 15 }, { "A4", 5 }, { "B1", 3 }, { "B2", 1 }, { "C", 0.3 } };
    char *t = copia(csv, n), *p = t, *r, *c[CAMPOS];
    int sumadas = 0;
    if (!t || !(r = renglon(&p))) { free(t); return 0; }
    int m = partir(r, ';', c, CAMPOS), k_mhz = columna(c, m, "Frequência PBFM"), k_un = columna(c, m, "Medida da Freq. PBFM"), k_cl = columna(c, m, "Classe PBFM"), k_kw = columna(c, m, "ERP PBFM"),
        k_cat = columna(c, m, "Categoria da Estação PBFM"), k_lat = columna(c, m, "Latitude Decimal"), k_lon = columna(c, m, "Longitude Decimal"), k_lu = columna(c, m, "Município-UF");
    if (k_mhz < 0 || k_un < 0 || k_cl < 0 || k_kw < 0 || k_cat < 0 || k_lat < 0 || k_lon < 0 || k_lu < 0) { free(t); return 0; }
    while ((r = renglon(&p))) {
        Fm f;
        if (partir(r, ';', c, CAMPOS) != m || strcmp(c[k_un], "MHz")) continue;
        memset(&f, 0, sizeof f);
        f.mhz = numero(c[k_mhz], NULL);
        f.lat = numero(c[k_lat], NULL);
        f.lon = numero(c[k_lon], NULL);
        f.kw = numero(c[k_kw], NULL);
        if (!(f.kw > 0)) f.kw = 0;
        for (size_t k = 0; k < sizeof MAXIMA / sizeof *MAXIMA; k++) if (!strcmp(c[k_cl], MAXIMA[k].clase) && f.kw > MAXIMA[k].kw) f.kw = MAXIMA[k].kw;
        f.emite = !strcmp(c[k_cat], "Principal") || !strcmp(c[k_cat], "Complementar");       /* sin categoría, casi todos son canales del plan con la potencia máxima */
        copiar(f.lugar, c[k_lu], sizeof f.lugar);
        strcpy(f.pais, "BR");
        sumadas += sumar(l, &f);
    }
    free(t);
    return sumadas;
}

/* A mayúsculas y sin acentos, para comparar nombres de lugares en español. */
static void llano(const char *s, char *o, size_t n)
{
    static const struct { const char *a; char b; } T[] = { { "á", 'A' }, { "é", 'E' }, { "í", 'I' }, { "ó", 'O' }, { "ú", 'U' }, { "ü", 'U' }, { "ñ", 'N' }, { "Á", 'A' }, { "É", 'E' }, { "Í", 'I' }, { "Ó", 'O' }, { "Ú", 'U' }, { "Ü", 'U' }, { "Ñ", 'N' } };
    char *w = o;
    while (*s && w < o + n - 1) {
        size_t k = 0;
        while (k < sizeof T / sizeof *T && strncmp(s, T[k].a, 2)) k++;
        if (k < sizeof T / sizeof *T) { *w++ = T[k].b; s += 2; continue; }
        char x = *s++;
        if (x >= 'a' && x <= 'z') x = (char)(x - 'a' + 'A');
        if (x < 'A' || x > 'Z') x = ' ';
        if (x == ' ' && (w == o || w[-1] == ' ')) continue;
        *w++ = x;
    }
    while (w > o && w[-1] == ' ') w--;
    *w = 0;
}

static int donde(const char *depto, const char *loc, double *lat, double *lon)
{
    int capital = -1;
    for (int k = 0; k < (int)(sizeof LOCALIDADES / sizeof *LOCALIDADES); k++) {
        if (strcmp(LOCALIDADES[k].departamento, depto)) continue;
        if (!*LOCALIDADES[k].localidad) capital = k;
        if (*loc && !strcmp(LOCALIDADES[k].localidad, loc)) { capital = k; break; }
    }
    if (capital < 0) return 0;
    *lat = LOCALIDADES[capital].lat;
    *lon = LOCALIDADES[capital].lon;
    return 1;
}

int fm_sumar_ursec(ListaFm *l, const char *csv, size_t n)
{
    char *t = copia(csv, n), *p = t, *r, *c[CAMPOS];
    int sumadas = 0, primera = l->n;
    if (!t || !(r = renglon(&p))) { free(t); return 0; }
    int m = partir(r, ',', c, CAMPOS), k_modo = columna(c, m, "Modo"), k_mhz = columna(c, m, "Frecuencia"), k_nom = columna(c, m, "Nombre fantasia"), k_dep = columna(c, m, "Departamento"), k_loc = columna(c, m, "Localidad");
    if (k_modo < 0 || k_mhz < 0 || k_nom < 0 || k_dep < 0 || k_loc < 0) { free(t); return 0; }
    while ((r = renglon(&p))) {
        char dep[60], uno[60], *q;
        const char *fin;
        if (partir(r, ',', c, CAMPOS) != m || strcmp(recortar(c[k_modo]), "FM")) continue;
        double mhz = numero(c[k_mhz], &fin);
        while (*fin == ' ') fin++;
        if (!isfinite(mhz) || (*fin && strncmp(fin, "MHz", 3))) continue;
        llano(c[k_dep], dep, sizeof dep);
        /* algunas nombran varias localidades, con barras */
        for (char *s = c[k_loc]; s; s = q) {
            Fm f;
            if ((q = strchr(s, '/'))) *q++ = 0;
            memset(&f, 0, sizeof f);
            llano(s, uno, sizeof uno);
            if (!donde(dep, uno, &f.lat, &f.lon)) continue;
            f.mhz = mhz;
            f.emite = 1;
            strcpy(f.pais, "UY");
            s = recortar(s);
            copiar(f.lugar, *s ? s : recortar(c[k_dep]), sizeof f.lugar);
            int esta = 0;                                     /* hay un renglón por cada titular */
            for (int k = primera; k < l->n && !esta; k++) esta = fabs(l->v[k].mhz - f.mhz) < 0.01 && l->v[k].lat == f.lat && l->v[k].lon == f.lon;
            if (!esta) sumadas += sumar(l, &f);
        }
    }
    free(t);
    return sumadas;
}

/* ---- las libres ---- */

static const ListaFm *de;
static int por_potencia(const void *a, const void *b)
{
    const FmLibre *x = a, *y = b;
    double d = de->v[y->cual].kw - de->v[x->cual].kw;
    if (!d) d = y->cuantas - x->cuantas;
    if (!d) d = x->mhz - y->mhz;
    return d < 0 ? -1 : d > 0;
}

int fm_libres(const ListaFm *l, double lat, double lon, FmLibre *v, int max)
{
    enum { DESDE = 600, HASTA = 1100 };                      /* en 100 kHz */
    char ocupada[HASTA - DESDE + 1] = { 0 };
    FmLibre f[HASTA - DESDE + 1];
    int n = 0;
    if (!isfinite(lat) || !isfinite(lon)) return 0;
    for (int k = 0; k <= HASTA - DESDE; k++) { f[k].mhz = (k + DESDE) / 10.0; f[k].cuantas = 0; f[k].cual = -1; }
    for (int i = 0; i < l->n; i++) {
        const Fm *e = &l->v[i];
        double km = geo_distancia(lat, lon, e->lat, e->lon);
        int k = (int)floor(e->mhz * 10 + 0.5) - DESDE, chica = e->kw > 0 && e->kw < 1, ancho = km < (chica ? 30 : 100) ? 2 : km < (chica ? 80 : 250) ? 0 : -1;
        if (k < 0 || k > HASTA - DESDE) continue;
        for (int j = k - ancho; ancho >= 0 && j <= k + ancho; j++) if (j >= 0 && j <= HASTA - DESDE) ocupada[j] = 1;
        if (!e->emite || km < FM_CERCA || km > FM_LEJOS) continue;
        f[k].cuantas++;
        if (f[k].cual < 0 || e->kw > l->v[f[k].cual].kw) f[k].cual = i;
    }
    for (int k = 0; k <= HASTA - DESDE; k++) if (!ocupada[k] && f[k].cuantas) f[n++] = f[k];
    de = l;
    qsort(f, (size_t)n, sizeof *f, por_potencia);
    if (n > max) n = max;
    memcpy(v, f, (size_t)n * sizeof *v);
    return n;
}
