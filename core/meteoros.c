/* Meteoros por radio (ver meteoros.h).
 * Copyright (C) 2026 Santiago Roland, Sculptor Astro Soft. GPL v3 o posterior. */
#include "meteoros.h"
#include "geo.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "sas_compat.h"

#define GR (3.14159265358979323846 / 180)

/* Lista visual (tabla 5) y de lluvias diurnas para radio (tabla 7) del «2027 Meteor Shower Calendar» de la IMO, editado por
 * J. Rendtel. Falta la fuente antihelio, que se mueve todo el año. Las derivas las
 * calculamos nosotros: la recta que mejor pasa por las posiciones de la tabla 6. Sin deriva, las que esa tabla no sigue. */
const Lluvia LLUVIAS[] = {
    { 10, "QUA", "Cuadrántidas", 1228, 112, 283.15, 230, 49, 0.64, -0.17, 41, 80, 0 },
    { 404, "GUM", "γ-Úrsidas Menóridas", 110, 122, 298, 228, 67, 0.79, -0.39, 31, 3, 0 },
    { 102, "ACE", "α-Centáuridas", 131, 220, 319.4, 211, -58, 1.2, -0.29, 58, 6, 0 },
    { 6, "LYR", "Líridas", 414, 430, 32.32, 271, 34, 1.09, 0, 49, 18, 0 },
    { 137, "PPU", "π-Púppidas", 415, 428, 33.5, 110, -45, 0.51, -0.1, 18, 0, 0 },
    { 31, "ETA", "η-Acuáridas", 419, 528, 45.5, 338, -1, 0.88, 0.41, 66, 50, 0 },
    { 145, "ELY", "η-Líridas", 505, 514, 50.0, 291, 43, 1.03, 0.1, 43, 3, 0 },
    { 171, "ARI", "Ariétidas diurnas", 514, 624, 76.7, 43, 24, 1.05, 0, 38, 30, 1 },
    { 170, "JBO", "Bootidas de junio", 622, 702, 90.3, 221, 48, 0.21, -0.21, 18, 0, 0 },
    { 175, "JPE", "Pegásidas de julio", 701, 720, 108.0, 347, 11, 0.9, 0.21, 63, 3, 0 },
    { 184, "GDR", "γ-Dracónidas de julio", 725, 731, 125.13, 280, 51, 1.05, 0, 27, 5, 0 },
    { 1, "CAP", "α-Capricórnidas", 703, 815, 128, 307, -10, 0.96, 0.29, 23, 5, 0 },
    { 5, "SDA", "δ-Acuáridas del Sur", 712, 823, 128, 340, -16, 0.79, 0.22, 41, 25, 0 },
    { 191, "ERI", "η-Eridánidas", 731, 819, 135, 41, -11, 0.9, 0.35, 64, 3, 0 },
    { 7, "PER", "Perseidas", 717, 824, 140.0, 48, 58, 1.48, 0.21, 59, 110, 0 },
    { 12, "KCG", "κ-Cígnidas", 803, 828, 144, 286, 59, 0.49, 0.7, 23, 3, 0 },
    { 206, "AUR", "Aurígidas", 828, 905, 158.6, 91, 39, 1.09, -0.06, 66, 6, 0 },
    { 208, "SPE", "ε-Perseidas de setiembre", 905, 921, 166.7, 48, 40, 1.09, 0.06, 64, 8, 0 },
    { 81, "SLY", "Líncidas de setiembre", 910, 1008, 170, 113, 56, 1.36, -0.2, 60, 3, 0 },
    { 221, "DSX", "Sextántidas diurnas", 920, 1006, 188, 156, -2, 0.81, 0, 32, 5, 1 },
    { 281, "OCT", "Camelopardálidas de octubre", 1005, 1006, 192.58, 164, 79, 0, 0, 47, 5, 0 },
    { 9, "DRA", "Dracónidas", 1006, 1010, 195.4, 263, 56, 0, 0, 20, 5, 0 },
    { 23, "EGE", "ε-Gemínidas", 1014, 1027, 205, 102, 27, 1.01, 0, 70, 3, 0 },
    { 8, "ORI", "Oriónidas", 1002, 1107, 208, 95, 16, 0.65, 0.08, 66, 20, 0 },
    { 22, "LMI", "Leo Menóridas", 1019, 1027, 211, 162, 37, 1, -0.4, 62, 2, 0 },
    { 2, "STA", "Táuridas del Sur", 920, 1120, 223, 52, 15, 0.76, 0.2, 27, 7, 0 },
    { 17, "NTA", "Táuridas del Norte", 1020, 1210, 230, 58, 22, 0.87, 0.16, 29, 5, 0 },
    { 13, "LEO", "Leónidas", 1106, 1130, 235.27, 152, 22, 0.59, -0.26, 71, 15, 0 },
    { 246, "AMO", "α-Monocerótidas", 1115, 1125, 239.32, 117, 1, 0.79, -0.2, 65, 0, 0 },
    { 250, "NOO", "Oriónidas de noviembre", 1114, 1206, 246, 91, 16, 0.73, 0, 43, 3, 0 },
    { 254, "PHO", "Fenícidas", 1120, 1205, 249.5, 8, -27, 0.59, -0.1, 15, 0, 0 },
    { 18, "AND", "Andromédidas", 1112, 1210, 254, 25, 51, 0, 0, 18, 5, 0 },
    { 301, "PUP", "Púppidas-Vélidas", 1201, 1215, 255, 123, -45, 0.59, 0, 44, 10, 0 },
    { 19, "MON", "Monocerótidas", 1201, 1219, 257, 100, 8, 0.81, -0.08, 41, 3, 0 },
    { 16, "HYD", "σ-Hídridas", 1203, 1220, 257, 125, 2, 0.79, -0.2, 58, 7, 0 },
    { 4, "GEM", "Gemínidas", 1204, 1220, 262.2, 112, 33, 0.98, -0.06, 35, 150, 0 },
    { 15, "URS", "Úrsidas", 1217, 1226, 270.7, 217, 76, 0, -0.39, 33, 10, 0 },
    { 20, "COM", "Coma Berenícidas", 1204, 130, 271, 164, 29, 0.88, -0.34, 65, 3, 0 },
    { 144, "APS", "Píscidas de abril", 420, 425, 32.6, 5, 5, 0, 0, NAN, NAN, 1 },
    { 152, "NOC", "ω-Cétidas del Norte", 501, 517, 45.5, 9, 17, 0, 0, NAN, NAN, 1 },
    { 153, "OCE", "ω-Cétidas del Sur", 501, 517, 45.5, 20, -6, 0, 0, NAN, NAN, 1 },
    { 156, "SMA", "Ariétidas de mayo del Sur", 501, 517, 47.1, 28, 8, 0, 0, NAN, NAN, 1 },
    { 172, "ZPE", "ζ-Perseidas", 530, 620, 78.6, 67, 23, 0, 0, NAN, NAN, 1 },
    { 173, "BTA", "β-Táuridas", 615, 705, 94, 82, 20, 0, 0, NAN, NAN, 1 },
    { 212, "KLE", "κ-Leónidas", 920, 930, 183, 162, 15, 0, 0, NAN, NAN, 1 },
};
const int N_LLUVIAS = (int)(sizeof LLUVIAS / sizeof *LLUVIAS);

static double vuelta(double x) { x = fmod(x, 360); return x < 0 ? x + 360 : x; }
static double medio(double x) { x = vuelta(x); return x > 180 ? x - 360 : x; }

double sol_longitud(double t)
{
    /* La fórmula de baja precisión del Astronomical Almanac, llevada del equinoccio de la fecha al de J2000. */
    double n = t / 86400 + 2440587.5 - 2451545.0, g = (357.528 + 0.9856003 * n) * GR, l = 280.460 + 0.9856474 * n + 1.915 * sin(g) + 0.020 * sin(2 * g);
    return vuelta(l - n / 36525 * 1.39697);
}

double lluvia_maximo(const Lluvia *l, double t)
{
    for (int k = 0; k < 6; k++) t += medio(l->sol - sol_longitud(t)) / 0.98565 * 86400;
    return t;
}

int lluvia_activa(const Lluvia *l, double t)
{
    time_t x = (time_t)t;
    struct tm m;
    gmtime_r(&x, &m);
    int d = (m.tm_mon + 1) * 100 + m.tm_mday;
    return l->desde <= l->hasta ? d >= l->desde && d <= l->hasta : d >= l->desde || d <= l->hasta;
}

void lluvia_radiante(const Lluvia *l, double t, double *ar, double *dec)
{
    double d = medio(sol_longitud(t) - l->sol);
    *ar = vuelta(l->ar + l->d_ar * d);
    *dec = fmax(-90, fmin(90, l->dec + l->d_dec * d));
}

static double las_cero(int anio, int mesdia)
{
    struct tm m;
    memset(&m, 0, sizeof m);
    m.tm_year = anio - 1900;
    m.tm_mon = mesdia / 100 - 1;
    m.tm_mday = mesdia % 100;
    return (double)timegm(&m);
}

static int por_comienzo(const void *a, const void *b)
{
    const Periodo *p = a, *q = b;
    return p->desde < q->desde ? -1 : p->desde > q->desde ? 1 : p->hasta > q->hasta ? -1 : p->hasta < q->hasta ? 1 : p->cual - q->cual;
}

int lluvias_periodos(double t0, double t1, Periodo *v, int max)
{
    time_t a = (time_t)t0, b = (time_t)t1;
    struct tm m0, m1;
    int n = 0;
    gmtime_r(&a, &m0);
    gmtime_r(&b, &m1);
    for (int y = m0.tm_year + 1899; y <= m1.tm_year + 1900; y++) for (int k = 0; k < N_LLUVIAS && n < max; k++) {
        const Lluvia *l = &LLUVIAS[k];
        double d = las_cero(y, l->desde), h = las_cero(y + (l->desde > l->hasta), l->hasta) + 86400;        /* algunas pasan de un año al otro */
        if (h <= t0 || d >= t1) continue;
        v[n++] = (Periodo){ k, d, h, lluvia_maximo(l, (d + h) / 2), h, 0 };
    }
    if (n) qsort(v, (size_t)n, sizeof *v, por_comienzo);
    return n;
}

int periodos_acomodar(Periodo *v, int n)
{
    int filas = 0;
    for (int k = 0; k < n; k++) {
        int f = 0;
        for (; f < filas; f++) {
            int libre = 1;
            for (int j = 0; j < k && libre; j++) if (v[j].renglon == f && v[j].ocupa > v[k].desde) libre = 0;
            if (libre) break;
        }
        v[k].renglon = f;
        if (f == filas) filas++;
    }
    return filas;
}

/* Hacia el punto del cielo, en un sistema fijo a la Tierra: x al meridiano de Greenwich, z al polo. */
static void al_cielo(double ar, double dec, double t, double v[3])
{
    double gmst = 280.46061837 + 360.98564736629 * (t / 86400 + 2440587.5 - 2451545.0), h = (ar - gmst) * GR;
    v[0] = cos(dec * GR) * cos(h);
    v[1] = cos(dec * GR) * sin(h);
    v[2] = sin(dec * GR);
}
static double por(const double a[3], const double b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static void lugar(double lat, double lon, double r, double v[3])
{
    v[0] = r * cos(lat * GR) * cos(lon * GR);
    v[1] = r * cos(lat * GR) * sin(lon * GR);
    v[2] = r * sin(lat * GR);
}
/* La altura y el acimut de una dirección, desde un lugar. */
static void mirar(const double v[3], double lat, double lon, double *alt, double *az)
{
    double z[3], e[3] = { -sin(lon * GR), cos(lon * GR), 0 }, n[3] = { -sin(lat * GR) * cos(lon * GR), -sin(lat * GR) * sin(lon * GR), cos(lat * GR) }, m = sqrt(por(v, v));
    lugar(lat, lon, 1, z);
    *alt = asin(fmax(-1, fmin(1, por(v, z) / m))) / GR;
    if (az) *az = vuelta(atan2(por(v, e), por(v, n)) / GR);
}

void cielo_altura(double ar, double dec, double t, double lat, double lon, double *alt, double *az)
{
    double v[3];
    al_cielo(ar, dec, t, v);
    mirar(v, lat, lon, alt, az);
}

double meteoros_altura(double mhz) { return fmax(85, 124 - 17 * log10(mhz)); }

/* Un punto de la capa donde se forman los rastros: cuánto se aparta de la condición de reflexión, y cuánto pesa. */
typedef struct { double p[3], g, peso; } Punto;

static void mirar_punto(Punto *q, const double T[3], const double R[3], const double u[3], double landa, double r0, double difusion, double vel)
{
    double a[3], b[3], r1 = 0, r2 = 0, z[3], rm = sqrt(por(q->p, q->p)), grad[3];
    for (int k = 0; k < 3; k++) { a[k] = T[k] - q->p[k]; b[k] = R[k] - q->p[k]; z[k] = q->p[k] / rm; }
    r1 = sqrt(por(a, a));
    r2 = sqrt(por(b, b));
    for (int k = 0; k < 3; k++) { a[k] /= r1; b[k] /= r2; }
    /* tangente al elipsoide: el rastro, perpendicular a la bisectriz de las dos direcciones */
    q->g = por(u, a) + por(u, b);
    q->peso = 0;
    if (por(u, z) <= 0 || por(a, T) >= 0 || por(b, R) >= 0) return;           /* el radiante bajo el horizonte de ahí, o el punto, bajo el de una de las puntas */
    for (int k = 0; k < 3; k++) grad[k] = -(u[k] - por(u, a) * a[k]) / r1 - (u[k] - por(u, b) * b[k]) / r2;
    double vert = por(grad, z), horiz = sqrt(fmax(1e-18, por(grad, grad) - vert * vert));
    /* P.843-1: φ es la mitad del ángulo entre las dos direcciones y β, el del rastro con el plano que forman */
    double c = fmax(-1, fmin(1, por(a, b))), cos2 = (1 + c) / 2, sen2 = 1 - cos2, n[3] = { a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0] }, mn = sqrt(por(n, n));
    double senb = mn > 1e-9 ? por(u, n) / mn : 1, cosb2 = 1 - senb * senb, m1 = r1 * 1000, m2 = r2 * 1000, s = landa * landa / cos2;       /* λ² sec²φ */
    double L = sqrt(landa * m1 * m2 / ((m1 + m2) * fmax(1e-9, 1 - sen2 * cosb2)));                /* ecuación 3 */
    double perdida = exp(-8 * M_PI * M_PI * r0 * r0 / s) * exp(-32 * M_PI * M_PI * difusion * (L / vel) / s);         /* ecuaciones 7 y 8 */
    /* la potencia va con (q · λ L / (R1 R2))² · pérdida: la q mínima que se detecta es la inversa de la raíz, y con más de esa hay 1/q */
    double senal = landa * L / (m1 * m2) * sqrt(perdida);
    /* cuántos de los que caen, por unidad de superficie, tienen su punto de reflexión en la capa, por km de curva */
    /* la q máxima de un rastro es proporcional a la masa y al coseno de la distancia al cenit (Ceplecha y otros, 1998): con el radiante bajo hay menos */
    q->peso = senal * por(u, z) * fabs(por(u, grad)) / horiz;
}

Reflejo meteoros_reflejo(const Transmisor *x, double lat, double lon, double ar, double dec, double kms, double t)
{
    enum { N = 61 };
    static Punto v[N][N];
    Reflejo f = { 0, NAN, NAN };
    if (!x || !(x->mhz > 0) || !isfinite(x->lat) || !isfinite(x->lon) || !isfinite(lat) || !isfinite(lon)) return f;
    double h = meteoros_altura(x->mhz), T[3], R[3], u[3], landa = 299.792458 / x->mhz, r0 = pow(10, 0.035 * h - 3.45), dif = pow(10, 0.067 * h - 5.6), vel = (kms > 0 ? kms : 40) * 1000;
    double km = geo_distancia(lat, lon, x->lat, x->lon), rumbo = geo_rumbo(lat, lon, x->lat, x->lon), cla, clo, alcance = acos(RADIO_TIERRA / (RADIO_TIERRA + h)) * RADIO_TIERRA;
    if (km >= 2 * alcance) return f;                                /* ningún punto de la capa se ve desde los dos */
    lugar(x->lat, x->lon, RADIO_TIERRA, T);
    lugar(lat, lon, RADIO_TIERRA, R);
    al_cielo(ar, dec, t, u);
    geo_destino(lat, lon, rumbo, km / 2, &cla, &clo);
    /* una cuadrícula alrededor del punto medio, tan grande como lo que se ve de los dos lados */
    double mitad = alcance - km / 2 + 10, ancho = sqrt(fmax(0, alcance * alcance - km * km / 4)) + 10;
    for (int i = 0; i < N; i++) for (int j = 0; j < N; j++) {
        double p = (2.0 * i / (N - 1) - 1) * mitad, q = (2.0 * j / (N - 1) - 1) * ancho, la, lo;
        geo_destino(cla, clo, rumbo + atan2(q, p) / GR, hypot(p, q), &la, &lo);
        lugar(la, lo, RADIO_TIERRA + h, v[i][j].p);
        mirar_punto(&v[i][j], T, R, u, landa, r0, dif, vel);
    }
    /* la curva donde la condición se cumple, tramo por tramo, y lo que aporta cada uno; aparte, los dos lados del camino */
    double lado[2][4] = { { 0 } }, norte[3];
    for (int k = 0; k < 3; k++) norte[k] = T[(k + 1) % 3] * R[(k + 2) % 3] - T[(k + 2) % 3] * R[(k + 1) % 3];
    for (int i = 0; i + 1 < N; i++) for (int j = 0; j + 1 < N; j++) for (int tri = 0; tri < 2; tri++) {
        const Punto *e[3] = { &v[i][j], &v[i + 1][j + 1], tri ? &v[i + 1][j] : &v[i][j + 1] };
        double c[2][3], w[2];
        int n = 0;
        for (int k = 0; k < 3; k++) {
            const Punto *a = e[k], *b = e[(k + 1) % 3];
            if ((a->g > 0) == (b->g > 0) || n > 1) continue;
            double s = a->g / (a->g - b->g);
            for (int q = 0; q < 3; q++) c[n][q] = a->p[q] + s * (b->p[q] - a->p[q]);
            w[n++] = a->peso > 0 && b->peso > 0 ? a->peso + s * (b->peso - a->peso) : 0;
        }
        if (n < 2) continue;
        double d[3], m[3], ap;
        for (int q = 0; q < 3; q++) { d[q] = c[1][q] - c[0][q]; m[q] = (c[0][q] + c[1][q]) / 2; }
        ap = (w[0] + w[1]) / 2 * sqrt(por(d, d));
        double *s = lado[por(m, norte) > 0];
        for (int q = 0; q < 3; q++) s[q] += ap * (m[q] - R[q]);
        s[3] += ap;
    }
    f.indice = (lado[0][3] + lado[1][3]) * sqrt(x->kw > 0 ? x->kw : 1) * 1e6;
    if (f.indice > 0) mirar(lado[lado[1][3] > lado[0][3]], lat, lon, &f.alt, &f.az);
    return f;
}

/* ---- el conteo ---- */

void meteoros_renglon(double t, const char *que, const char *transmisor, double mhz, char *b, int n)
{
    char d[24], x[64], *w = x;
    time_t s = (time_t)t;
    struct tm m;
    gmtime_r(&s, &m);
    strftime(d, sizeof d, "%Y-%m-%dT%H:%M:%SZ", &m);
    for (const char *p = transmisor ? transmisor : ""; *p && w < x + sizeof x - 1; p++) if (*p != ';' && (unsigned char)*p >= 32) *w++ = *p;
    while (w > x && ((unsigned char)*w & 0xC0) == 0x80) w--;                  /* si se cortó en medio de una letra */
    *w = 0;
    snprintf(b, (size_t)n, "%s;%s;%s;%g\n", d, que, x, mhz);
}

static double leer_hora(const char *s)
{
    struct tm m;
    memset(&m, 0, sizeof m);
    if (sscanf(s, "%4d-%2d-%2dT%2d:%2d:%2dZ", &m.tm_year, &m.tm_mon, &m.tm_mday, &m.tm_hour, &m.tm_min, &m.tm_sec) != 6) return NAN;
    m.tm_year -= 1900;
    m.tm_mon--;
    return (double)timegm(&m);
}

typedef struct { DiaMeteoros *v; int n, cabe; } Dias;
static DiaMeteoros *el_dia(Dias *d, double t)
{
    char q[9];
    time_t s = (time_t)t;
    struct tm m;
    gmtime_r(&s, &m);
    strftime(q, sizeof q, "%Y%m%d", &m);
    for (int k = d->n - 1; k >= 0; k--) if (!strcmp(d->v[k].dia, q)) return &d->v[k];
    if (d->n == d->cabe) {
        d->cabe = d->cabe ? 2 * d->cabe : 16;
        if (!(d->v = realloc(d->v, (size_t)d->cabe * sizeof *d->v))) abort();
    }
    memset(&d->v[d->n], 0, sizeof *d->v);
    memcpy(d->v[d->n].dia, q, 9);
    return &d->v[d->n++];
}
static int hora_de(double t) { return (int)(fmod(t, 86400) / 3600); }

static void sumar_tiempo(Dias *d, double a, double b)
{
    while (a < b) {
        double fin = fmin(b, (floor(a / 3600) + 1) * 3600);
        el_dia(d, a)->segundos[hora_de(a)] += fin - a;
        a = fin;
    }
}

static int por_dia(const void *a, const void *b) { return strcmp(((const DiaMeteoros *)b)->dia, ((const DiaMeteoros *)a)->dia); }

int meteoros_dias(const char *texto, double ahora, int abierta, DiaMeteoros **v)
{
    Dias d = { NULL, 0, 0 };
    double desde = NAN, ultimo = NAN, ping = NAN;
    int largo = 0;
    for (const char *p = texto; p && *p; ) {
        const char *fin = strchr(p, '\n');
        char l[300], *q, *r;
        size_t n = fin ? (size_t)(fin - p) : strlen(p);
        if (!fin && n) { p += n; break; }                   /* un renglón cortado */
        if (n < sizeof l) {
            memcpy(l, p, n);
            l[n] = 0;
            double t = leer_hora(l);
            if (isfinite(t) && (q = strchr(l, ';'))) {
                r = strchr(++q, ';');
                if (r) *r++ = 0;
                if (!strcmp(q, "inicio")) {
                    if (isfinite(desde)) sumar_tiempo(&d, desde, ultimo);
                    desde = ultimo = t;
                    ping = NAN;
                    DiaMeteoros *x = el_dia(&d, t);
                    char *s = r ? strchr(r, ';') : NULL;
                    if (s) *s = 0;
                    snprintf(x->transmisor, sizeof x->transmisor, "%s", r ? r : "");
                } else if (isfinite(desde) && (!strcmp(q, "corto") || !strcmp(q, "largo"))) {
                    largo = *q == 'l';
                    (largo ? el_dia(&d, t)->largos : el_dia(&d, t)->cortos)[hora_de(t)]++;
                    ping = ultimo = t;
                } else if (!strcmp(q, "borrar") && isfinite(ping)) {
                    (largo ? el_dia(&d, ping)->largos : el_dia(&d, ping)->cortos)[hora_de(ping)]--;
                    ping = NAN;                              /* solo el último */
                } else if (!strcmp(q, "fin") && isfinite(desde)) {
                    sumar_tiempo(&d, desde, t);
                    desde = NAN;
                }
            }
        }
        p = fin ? fin + 1 : p + n;
    }
    if (isfinite(desde)) sumar_tiempo(&d, desde, abierta ? fmax(ahora, ultimo) : ultimo);
    if (d.n) qsort(d.v, (size_t)d.n, sizeof *d.v, por_dia);
    *v = d.v;
    return d.n;
}
