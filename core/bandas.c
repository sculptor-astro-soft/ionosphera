/* Planes de banda (ver bandas.h).
 * Copyright (C) 2026 Santiago Roland, Sculptor Astro Soft. GPL v3 o posterior. */
#include "bandas.h"

#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define COLUMNAS "tipo;desde_khz;hasta_khz;servicio;banda;estado;modos;ancho_hz;potencias;nota"
#define N_COLUMNAS 10
#define MAX_ARCHIVO (1024 * 1024)
#define MAX_HZ 3000000000000LL      /* 3000 GHz, donde termina el espectro que regula la UIT */

/* ---- texto ---- */

static int fallo(char *err, size_t n, const char *fmt, ...)
{
    if (err && n) {
        va_list ap;
        va_start(ap, fmt);
        vsnprintf(err, n, fmt, ap);
        va_end(ap);
    }
    return -1;
}

static char *recortar(char *s)
{
    while (*s == ' ' || *s == '\t') s++;
    size_t n = strlen(s);
    while (n && (s[n - 1] == ' ' || s[n - 1] == '\t' || s[n - 1] == '\r')) s[--n] = 0;
    return s;
}

/* Solo ASCII: no depende del idioma del sistema (en turco, tolower('I') no es 'i'). */
static int minuscula(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }

static int igual(const char *a, const char *b)
{
    while (*a && minuscula((unsigned char)*a) == minuscula((unsigned char)*b)) a++, b++;
    return !*a && !*b;
}

/* Copia si entra. Un texto cortado en silencio puede cambiar lo que dice. */
static int copiar(char *dst, size_t n, const char *src)
{
    if (strlen(src) >= n) return -1;
    strcpy(dst, src);
    return 0;
}

/* Un decimal con hasta `cifras_dec` decimales, como entero corrido esas cifras. */
static Hz leer_decimal(const char *s, int cifras_dec)
{
    Hz v = 0;
    int cifras = 0, decimales = -1;
    for (; *s; s++) {
        if (*s >= '0' && *s <= '9') {
            if (decimales >= 0 && ++decimales > cifras_dec) {
                if (*s != '0') return -1;
                decimales = cifras_dec;
                continue;
            }
            v = v * 10 + (*s - '0');
            cifras++;
            if (v > MAX_HZ) return -1;
        } else if ((*s == '.' || *s == ',') && decimales < 0) {
            decimales = 0;
        } else {
            return -1;
        }
    }
    if (!cifras) return -1;
    for (int k = decimales < 0 ? 0 : decimales; k < cifras_dec; k++) {
        v *= 10;
        if (v > MAX_HZ) return -1;
    }
    return v;
}

Hz leer_khz(const char *s) { return leer_decimal(s, 3); }

Hz leer_frecuencia(const char *s)
{
    static const struct { const char *u; int dec; } U[] = { { "khz", 3 }, { "k", 3 }, { "mhz", 6 }, { "m", 6 }, { "ghz", 9 }, { "g", 9 }, { "hz", 0 } };
    char num[40];
    size_t n = 0;
    while (*s == ' ' || *s == '\t') s++;
    while ((*s >= '0' && *s <= '9') || *s == '.' || *s == ',') {
        if (n >= sizeof num - 1) return -1;
        num[n++] = *s++;
    }
    num[n] = 0;
    while (*s == ' ' || *s == '\t') s++;
    char uni[8];
    if (strlen(s) >= sizeof uni) return -1;
    strcpy(uni, s);
    char *u = recortar(uni);
    if (!*u) {
        Hz k = leer_decimal(num, 3), m = leer_decimal(num, 6);
        return m >= 0 && m < 100000000LL ? m : k;
    }
    for (size_t k = 0; k < sizeof U / sizeof U[0]; k++)
        if (igual(u, U[k].u)) return leer_decimal(num, U[k].dec);
    return -1;
}

const char *texto_frecuencia(Hz f, char *buf, size_t n)
{
    char t[32];
    if (f < 30000000) snprintf(buf, n, "%s kHz", escribir_khz(f, t, sizeof t));
    else {
        int giga = f >= 10000000000LL;
        Hz u = giga ? 1000000000LL : 1000000;
        char dec[16];
        snprintf(dec, sizeof dec, giga ? "%09d" : "%06d", (int)(f % u));
        for (size_t k = strlen(dec); k && dec[k - 1] == '0'; k--) dec[k - 1] = 0;
        snprintf(buf, n, "%d%s%s %s", (int)(f / u), dec[0] ? "." : "", dec, giga ? "GHz" : "MHz");
    }
    return buf;
}

const char *escribir_khz(Hz f, char *buf, size_t n)
{
    char dec[16];
    snprintf(dec, sizeof dec, "%03d", (int)(f % 1000));
    for (int k = 2; k >= 0 && dec[k] == '0'; k--) dec[k] = 0;
    snprintf(buf, n, "%lld%s%s", f / 1000, dec[0] ? "." : "", dec);
    return buf;
}

static int leer_entero(const char *s, int *v)
{
    long r = 0;
    if (!*s) return -1;
    for (; *s; s++) {
        if (*s < '0' || *s > '9') return -1;
        r = r * 10 + (*s - '0');
        if (r > 100000000L) return -1;
    }
    *v = (int)r;
    return 0;
}

/* ---- modos ---- */

static const struct { const char *clave, *nombre; unsigned bit; } MODOS[] = {
    { "CW", "CW", MODO_CW }, { "DIGI", "digital", MODO_DIGI }, { "SSB", "SSB", MODO_SSB }, { "AM", "AM", MODO_AM },
    { "FM", "FM", MODO_FM }, { "DV", "voz digital", MODO_DV }, { "ATV", "televisión", MODO_ATV },
    { "TODOS", "todos los modos", MODO_TODOS }, { "GUARDA", "guarda: no transmitir", MODO_GUARDA },
};
#define N_MODOS ((int)(sizeof MODOS / sizeof MODOS[0]))

const char *nombre_modos(unsigned modos, char *buf, size_t n)
{
    size_t usado = 0;
    if (n) buf[0] = 0;
    for (int k = 0; k < N_MODOS; k++)
        if (modos & MODOS[k].bit && usado < n) {
            int r = snprintf(buf + usado, n - usado, "%s%s", usado ? ", " : "", MODOS[k].nombre);
            if (r > 0) usado += (size_t)r;
        }
    return buf;
}

static int leer_modos(char *s, unsigned *modos)
{
    *modos = 0;
    for (char *t = strtok(s, ","); t; t = strtok(NULL, ",")) {
        int k;
        t = recortar(t);
        for (k = 0; k < N_MODOS && !igual(t, MODOS[k].clave); k++) ;
        if (k == N_MODOS) return -1;
        *modos |= MODOS[k].bit;
    }
    return 0;
}

/* ---- lectura ---- */

/* "Inicial=100 PEP,General=600 PEP". La categoría que no se nombra no puede usar la banda. */
static int leer_potencias(char *s, const Plan *p, Fila *f, char *err, size_t nerr)
{
    if (!*s) return 0;
    for (int k = 0; k < p->n_categorias; k++) f->potencia[k].watts = 0;
    for (char *t = strtok(s, ","); t; t = strtok(NULL, ",")) {
        char *ig = strchr(t, '=');
        if (!ig) return fallo(err, nerr, "línea %d: en potencias se espera «categoría=vatios»", f->linea);
        *ig = 0;
        char *cat = recortar(t), *val = recortar(ig + 1), *medida = strchr(val, ' ');
        int k, w;
        for (k = 0; k < p->n_categorias && !igual(cat, p->categorias[k]); k++) ;
        if (k == p->n_categorias) return fallo(err, nerr, "línea %d: la categoría «%s» no está en «categorias»", f->linea, cat);
        if (medida) { *medida = 0; medida = recortar(medida + 1); }
        if (leer_entero(val, &w) || w == 0) return fallo(err, nerr, "línea %d: «%s» no es una potencia en vatios", f->linea, val);
        if (medida && !igual(medida, "PEP") && !igual(medida, "PIRE"))
            return fallo(err, nerr, "línea %d: la potencia va en PEP o PIRE, no en «%s»", f->linea, medida);
        if (f->potencia[k].watts > 0) return fallo(err, nerr, "línea %d: la categoría «%s» está dos veces", f->linea, cat);
        f->potencia[k].watts = w;
        copiar(f->potencia[k].medida, sizeof f->potencia[k].medida, medida ? medida : "");
    }
    return 0;
}

static int leer_fila(char *linea, int n, const Plan *p, Fila *f, char *err, size_t nerr)
{
    char *c[N_COLUMNAS];
    int k = 0;
    memset(f, 0, sizeof *f);
    f->linea = n;
    for (int j = 0; j < MAX_CATEGORIAS; j++) f->potencia[j].watts = -1;
    for (char *s = linea; s; k++) {
        char *sig = strchr(s, ';');
        if (sig) *sig++ = 0;
        if (k < N_COLUMNAS) c[k] = recortar(s);
        s = sig;
    }
    if (k != N_COLUMNAS) return fallo(err, nerr, "línea %d: tiene %d columnas y van %d", n, k, N_COLUMNAS);

    if (igual(c[0], "tramo")) f->es_tramo = 1;
    else if (!igual(c[0], "banda")) return fallo(err, nerr, "línea %d: el tipo es «banda» o «tramo», no «%s»", n, c[0]);
    f->desde = leer_khz(c[1]);
    f->hasta = leer_khz(c[2]);
    if (f->desde < 0) return fallo(err, nerr, "línea %d: «%s» no es una frecuencia en kHz", n, c[1]);
    if (f->hasta < 0) return fallo(err, nerr, "línea %d: «%s» no es una frecuencia en kHz", n, c[2]);
    if (f->desde >= f->hasta) return fallo(err, nerr, "línea %d: el límite de abajo (%s) no es menor que el de arriba (%s)", n, c[1], c[2]);
    if (!*c[3]) return fallo(err, nerr, "línea %d: falta el servicio", n);
    if (copiar(f->servicio, sizeof f->servicio, c[3]) || copiar(f->banda, sizeof f->banda, c[4])
        || copiar(f->nota, sizeof f->nota, c[9]))
        return fallo(err, nerr, "línea %d: un texto es demasiado largo", n);
    if (igual(c[5], "primario")) f->estado = ESTADO_PRIMARIO;
    else if (igual(c[5], "secundario")) f->estado = ESTADO_SECUNDARIO;
    else if (*c[5]) return fallo(err, nerr, "línea %d: el estado es «primario» o «secundario», no «%s»", n, c[5]);
    if (leer_modos(c[6], &f->modos)) return fallo(err, nerr, "línea %d: hay un modo que no conozco", n);
    if (*c[7] && leer_entero(c[7], &f->ancho_hz)) return fallo(err, nerr, "línea %d: «%s» no es un ancho en Hz", n, c[7]);
    return leer_potencias(c[8], p, f, err, nerr);
}

/* "# clave: valor". Las claves que no conoce son comentarios. */
static int leer_dato(char *s, int n, Plan *p, int *tiene_capa, char *err, size_t nerr)
{
    static const char *CAPAS[] = { "uit", "iaru", "pais", "propia" };
    char *dos = strchr(s, ':');
    if (!dos) return 0;
    *dos = 0;
    char *clave = recortar(s), *v = recortar(dos + 1);
    int largo = 0;
    if (igual(clave, "nombre")) largo = copiar(p->nombre, sizeof p->nombre, v);
    else if (igual(clave, "codigo")) largo = copiar(p->codigo, sizeof p->codigo, v);
    else if (igual(clave, "fuente")) largo = copiar(p->fuente, sizeof p->fuente, v);
    else if (igual(clave, "norma")) largo = copiar(p->norma, sizeof p->norma, v);
    else if (igual(clave, "revisado")) largo = copiar(p->revisado, sizeof p->revisado, v);
    else if (igual(clave, "region")) {
        if (leer_entero(v, &p->region) || p->region < 1 || p->region > 3)
            return fallo(err, nerr, "línea %d: la región es 1, 2 o 3", n);
    } else if (igual(clave, "capa")) {
        int k;
        for (k = 0; k < 4 && !igual(v, CAPAS[k]); k++) ;
        if (k == 4) return fallo(err, nerr, "línea %d: la capa es uit, iaru, pais o propia, no «%s»", n, v);
        p->capa = (Capa)k;
        *tiene_capa = 1;
    } else if (igual(clave, "categorias")) {
        p->n_categorias = 0;
        for (char *t = strtok(v, ","); t; t = strtok(NULL, ",")) {
            if (p->n_categorias == MAX_CATEGORIAS) return fallo(err, nerr, "línea %d: hay más de %d categorías", n, MAX_CATEGORIAS);
            if (copiar(p->categorias[p->n_categorias++], sizeof p->categorias[0], recortar(t))) largo = -1;
        }
    }
    return largo ? fallo(err, nerr, "línea %d: el texto de «%s» es demasiado largo", n, clave) : 0;
}

static int leer(char *s, Plan *p, char *err, size_t nerr)
{
    int n = 0, capacidad = 0, encabezado = 0, tiene_capa = 0;
    if (!strncmp(s, "\xEF\xBB\xBF", 3)) s += 3;         /* la marca que pone el Bloc de notas */
    while (s) {
        char *sig = strchr(s, '\n');
        if (sig) *sig++ = 0;
        char *linea = recortar(s);
        s = sig;
        n++;
        if (!*linea) continue;
        if (*linea == '#') {
            if (!encabezado && leer_dato(linea + 1, n, p, &tiene_capa, err, nerr)) return -1;
            continue;
        }
        if (!encabezado) {
            if (!igual(linea, COLUMNAS)) return fallo(err, nerr, "línea %d: se esperaba el encabezado «" COLUMNAS "»", n);
            encabezado = 1;
            continue;
        }
        if (p->n == capacidad) {
            capacidad = capacidad ? capacidad * 2 : 64;
            Fila *mas = realloc(p->filas, (size_t)capacidad * sizeof *mas);
            if (!mas) return fallo(err, nerr, "no hay memoria");
            p->filas = mas;
        }
        if (leer_fila(linea, n, p, &p->filas[p->n], err, nerr)) return -1;
        p->n++;
    }
    if (!encabezado) return fallo(err, nerr, "no es un plan de banda: falta el encabezado");
    if (!*p->nombre || !*p->codigo || !tiene_capa) return fallo(err, nerr, "faltan datos: nombre, codigo y capa son obligatorios");
    if (!*p->fuente) return fallo(err, nerr, "falta la fuente: de dónde salió el plan");
    if (!p->n) return fallo(err, nerr, "el plan no tiene ninguna fila");
    return 0;
}

int plan_leer_texto(const char *texto, Plan *p, char *err, size_t nerr)
{
    memset(p, 0, sizeof *p);
    size_t n = strlen(texto) + 1;
    char *copia = malloc(n);
    if (!copia) return fallo(err, nerr, "no hay memoria");
    memcpy(copia, texto, n);
    int r = leer(copia, p, err, nerr);
    free(copia);
    if (r) plan_liberar(p);
    return r;
}

int plan_leer(const char *ruta, Plan *p, char *err, size_t nerr)
{
    memset(p, 0, sizeof *p);
    FILE *f = fopen(ruta, "rb");
    if (!f) return fallo(err, nerr, "%s: %s", ruta, strerror(errno));
    char *t = malloc(MAX_ARCHIVO + 2);
    size_t n = t ? fread(t, 1, MAX_ARCHIVO + 1, f) : 0;
    int mal = !t || ferror(f);
    fclose(f);
    if (mal) { free(t); return fallo(err, nerr, "%s: no se pudo leer", ruta); }
    if (n > MAX_ARCHIVO) { free(t); return fallo(err, nerr, "%s: es demasiado grande para ser un plan de banda", ruta); }
    t[n] = 0;
    int r = memchr(t, 0, n) ? fallo(err, nerr, "%s: no es un archivo de texto", ruta) : plan_leer_texto(t, p, err, nerr);
    free(t);
    return r;
}

void plan_liberar(Plan *p)
{
    free(p->filas);
    memset(p, 0, sizeof *p);
}

/* ---- consultas ---- */

static const Fila *buscar(const Plan *p, Hz f, int tramo)
{
    const Fila *mejor = NULL, *borde = NULL;
    for (int k = 0; k < p->n; k++) {
        const Fila *r = &p->filas[k];
        if (r->es_tramo != tramo) continue;
        if (f >= r->desde && f < r->hasta) {
            if (!mejor || r->hasta - r->desde < mejor->hasta - mejor->desde) mejor = r;
        } else if (f == r->hasta) {
            borde = r;                       /* 7300 kHz justo todavía es la banda, si no empieza otra */
        }
    }
    return mejor ? mejor : borde;
}

const Fila *plan_banda(const Plan *p, Hz f) { return buscar(p, f, 0); }
const Fila *plan_tramo(const Plan *p, Hz f) { return buscar(p, f, 1); }

Potencia plan_potencia(const Plan *p, Hz f, const char *categoria)
{
    Potencia nada = { -1, "" };
    int k;
    for (k = 0; k < p->n_categorias && !igual(categoria, p->categorias[k]); k++) ;
    if (k == p->n_categorias) return nada;
    const Fila *b = plan_banda(p, f);
    if (b) return b->potencia[k];
    nada.watts = 0;
    return nada;
}

/* ---- avisos ---- */

static int por_frecuencia(const void *a, const void *b)
{
    const Fila *x = *(const Fila *const *)a, *y = *(const Fila *const *)b;
    if (x->desde != y->desde) return x->desde < y->desde ? -1 : 1;
    if (x->hasta != y->hasta) return x->hasta < y->hasta ? -1 : 1;
    return x->linea - y->linea;
}

typedef struct { char *out; size_t n, usado; int cuantos; } Avisos;

static void avisar(Avisos *a, const char *que, Hz desde, Hz hasta, int linea)
{
    char x[32], y[32];
    a->cuantos++;
    if (!a->out || a->usado >= a->n) return;
    int r = snprintf(a->out + a->usado, a->n - a->usado, "%s de %s a %s kHz (línea %d)\n", que, escribir_khz(desde, x, sizeof x),
                     escribir_khz(hasta, y, sizeof y), linea);
    if (r > 0) a->usado += (size_t)r;
}

int plan_avisos(const Plan *p, char *out, size_t nout)
{
    Avisos a = { out, nout, 0, 0 };
    if (out && nout) out[0] = 0;
    const Fila **o = malloc((size_t)(p->n ? p->n : 1) * sizeof *o);
    if (!o) return 0;
    for (int k = 0; k < p->n; k++) o[k] = &p->filas[k];
    qsort(o, (size_t)p->n, sizeof *o, por_frecuencia);

    Hz fin = -1;
    for (int k = 0; k < p->n; k++) {
        if (o[k]->es_tramo) continue;
        if (o[k]->desde < fin) avisar(&a, "bandas superpuestas", o[k]->desde, o[k]->hasta < fin ? o[k]->hasta : fin, o[k]->linea);
        if (o[k]->hasta > fin) fin = o[k]->hasta;
    }
    /* Cada tramo, dentro de bandas contiguas (los 24 GHz de Uruguay son dos: una primaria y otra secundaria). */
    for (int k = 0; k < p->n; k++) {
        if (!o[k]->es_tramo) continue;
        Hz h = o[k]->desde;
        for (int j = 0; j < p->n && h < o[k]->hasta; j++)
            if (!o[j]->es_tramo && o[j]->desde <= h && o[j]->hasta > h) h = o[j]->hasta;
        if (h < o[k]->hasta) avisar(&a, "tramo fuera de su banda", h, o[k]->hasta, o[k]->linea);
    }
    /* Superposiciones y huecos, dentro de cada banda que tenga tramos. */
    for (int b = 0; b < p->n; b++) {
        if (o[b]->es_tramo) continue;
        int hay = 0;
        Hz h = o[b]->desde;
        for (int k = 0; k < p->n; k++) {
            const Fila *t = o[k];
            if (!t->es_tramo || t->hasta <= o[b]->desde || t->desde >= o[b]->hasta) continue;
            hay = 1;
            if (t->desde < h && t->desde >= o[b]->desde) avisar(&a, "tramos superpuestos", t->desde, t->hasta < h ? t->hasta : h, t->linea);
            if (t->desde > h) avisar(&a, "hueco", h, t->desde, t->linea);
            if (t->hasta > h) h = t->hasta;
        }
        if (hay && h < o[b]->hasta) avisar(&a, "hueco", h, o[b]->hasta, o[b]->linea);
    }
    free(o);
    return a.cuantos;
}

/* ---- carpetas ---- */

int plan_buscar(const char *const *carpetas, const char *codigo, Plan *p, char *err, size_t nerr)
{
    char nombre[16], ruta[1200];
    size_t k;
    memset(p, 0, sizeof *p);
    /* El código termina en el nombre de un archivo: solo letras, números y guiones. */
    for (k = 0; codigo[k]; k++) {
        int c = minuscula((unsigned char)codigo[k]);
        if (k >= sizeof nombre - 1 || !((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-'))
            return fallo(err, nerr, "«%s» no es un código de plan", codigo);
        nombre[k] = (char)c;
    }
    nombre[k] = 0;
    if (!k) return fallo(err, nerr, "falta el código del plan");
    for (; *carpetas; carpetas++) {
        if ((size_t)snprintf(ruta, sizeof ruta, "%s/%s.csv", *carpetas, nombre) >= sizeof ruta) continue;
        FILE *f = fopen(ruta, "rb");
        if (!f) {
            if (errno == ENOENT || errno == ENOTDIR) continue;
            return fallo(err, nerr, "%s: %s", ruta, strerror(errno));
        }
        fclose(f);
        if (plan_leer(ruta, p, err, nerr)) return -1;
        if (!igual(p->codigo, codigo)) {
            char otro[16];
            strcpy(otro, p->codigo);
            plan_liberar(p);
            return fallo(err, nerr, "%s: el código de adentro es «%s»", ruta, otro);
        }
        return 1;
    }
    return 0;
}
