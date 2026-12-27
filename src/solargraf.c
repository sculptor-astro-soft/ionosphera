/* Ionosphera — los gráficos y la tabla de la pestaña «Solar».
 * Copyright (C) 2026 Santiago Roland, Sculptor Astro Soft. GPL v3 o posterior. */
#include "solargraf.h"
#include "i18n.h"

#include <math.h>
#include <string.h>
#include <time.h>
#include "../core/sas_compat.h"

#define DIA 86400.0
#define ANIO (365.2425 * DIA)

const char *solar_nombre(int cual)
{
    static const char *const T[N_SOL] = {
        N_("Rayos X, 24 horas"), N_("Rayos X y fulguraciones, 7 días"), N_("Protones, 7 días"), N_("Electrones, 7 días"),
        N_("Manchas y flujo, el último mes"), N_("Manchas, el ciclo actual"), N_("Flujo de 10,7 cm, por mes"), N_("Manchas, desde 1749") };
    return _(T[cual]);
}

/* ---- los ejes ---- */

typedef struct { double x, y, w, h, t0, t1, v0, v1; int log; } Ejes;

static double en_x(const Ejes *e, double t) { return e->x + (t - e->t0) / (e->t1 - e->t0) * e->w; }
static double en_y(const Ejes *e, double v)
{
    double f = e->log ? log10(MAX(v, 1e-30) / e->v0) / log10(e->v1 / e->v0) : (v - e->v0) / (e->v1 - e->v0);
    return e->y + e->h - f * e->h;
}

static void raya(D *d, const Ejes *e, double v, double fuerza)
{
    double yy = floor(en_y(e, v)) + 0.5;
    tinta(d, fuerza);
    cairo_set_line_width(d->cr, 1);
    cairo_move_to(d->cr, e->x, yy);
    cairo_line_to(d->cr, e->x + e->w, yy);
    cairo_stroke(d->cr);
}

/* Lo que separa las marcas del tiempo depende de cuánto abarca: horas, días o años. */
static void eje_tiempo(D *d, const Ejes *e)
{
    double largo = e->t1 - e->t0, hueco = -1e9;
    double anios = largo / ANIO;
    int por_anio = anios > 2, salto = anios > 100 ? 25 : anios > 30 ? 5 : anios > 14 ? 2 : 1;
    double paso = largo <= 1.5 * DIA ? 6 * 3600 : largo <= 10 * DIA ? DIA : 5 * DIA;
    time_t t0 = (time_t)e->t0;
    struct tm m;
    gmtime_r(&t0, &m);
    int anio = m.tm_year + 1901;
    anio += (salto - anio % salto) % salto;
    for (double t = por_anio ? 0 : ceil(e->t0 / paso) * paso;; t += paso) {
        char b[24];
        if (por_anio) {
            g_snprintf(b, sizeof b, "%04d-01-01T00:00:00Z", anio);
            t = leer_hora(b);
            g_snprintf(b, sizeof b, "%d", anio);
            anio += salto;
        } else {
            time_t q = (time_t)t;
            gmtime_r(&q, &m);
            strftime(b, sizeof b, paso < DIA ? "%H:%M" : "%d/%m", &m);
        }
        if (!(t < e->t1)) break;
        double xx = floor(en_x(e, t)) + 0.5;
        tinta(d, 0.18);
        cairo_set_line_width(d->cr, 1);
        cairo_move_to(d->cr, xx, e->y); cairo_line_to(d->cr, xx, e->y + e->h); cairo_stroke(d->cr);
        tinta(d, 0.7);
        if (xx - hueco < 34) continue;
        texto(d, b, CLAMP(xx, e->x + 14, e->x + e->w - 14), e->y + e->h + 9, 10, 1, FALSE);
        hueco = xx;
    }
}

/* Marcas parejas, desde cero. */
static void eje_valor(D *d, const Ejes *e)
{
    static const double P[] = { 1, 2, 5, 10, 20, 25, 50, 100, 200 };
    int k = 0;
    while (k < 8 && (e->v1 - e->v0) / P[k] > MAX(e->h / 32, 2)) k++;
    for (double v = ceil(e->v0 / P[k]) * P[k]; v <= e->v1; v += P[k]) {
        char b[16];
        if (v > e->v0) raya(d, e, v, 0.18);
        g_snprintf(b, sizeof b, "%.0f", v);
        tinta(d, 0.7);
        texto(d, b, e->x - 4, CLAMP(en_y(e, v), e->y + 5, e->y + e->h - 4), 10, 2, FALSE);
    }
}

/* Las potencias de diez, con el nombre de los umbrales a la derecha. */
static void eje_diez(D *d, const Ejes *e)
{
    static const char *const EXP[] = { "10⁴", "10⁵", "10⁶", "10⁷" };
    int n0 = (int)round(log10(e->v0)), n1 = (int)round(log10(e->v1));
    for (int n = n0; n <= n1; n++) {
        if (n > n0 && n < n1) raya(d, e, pow(10, n), 0.18);
        tinta(d, 0.7);
        if (n > 7) continue;
        char b[16];
        g_snprintf(b, sizeof b, "%.*f", MAX(-n, 0), pow(10, n));
        texto(d, n > 3 ? EXP[n - 4] : b, e->x - 4, CLAMP(en_y(e, pow(10, n)), e->y + 5, e->y + e->h - 4), 10, 2, FALSE);
    }
}

static void umbral(D *d, const Ejes *e, double v, const char *nombre)
{
    double yy = floor(en_y(e, v)) + 0.5, r[] = { 4, 3 };
    if (yy < e->y + 6 || yy > e->y + e->h - 2) return;
    cairo_set_dash(d->cr, r, 2, 0);
    color(d, 0.75, 0.45, 0.10);
    cairo_set_line_width(d->cr, 1);
    cairo_move_to(d->cr, e->x, yy); cairo_line_to(d->cr, e->x + e->w, yy); cairo_stroke(d->cr);
    cairo_set_dash(d->cr, NULL, 0, 0);
    color(d, 0.60, 0.33, 0.02);
    texto(d, nombre, e->x + e->w - 4, yy - 7, 10, 2, FALSE);
}

/* ---- las curvas ---- */

typedef struct { double c[3], ancho; int rayas; } Trazo;

static void curva(D *d, const Ejes *e, const Serie *s, double hueco, Trazo z)
{
    double antes = 0, r[] = { 5, 3 };
    int lapiz = 0;
    cairo_save(d->cr);
    cairo_rectangle(d->cr, e->x, e->y, e->w, e->h);
    cairo_clip(d->cr);
    for (int k = 0; k < s->n; k++) {
        const Medida *m = &s->v[k];
        if (m->t < e->t0 - hueco || m->t > e->t1 + hueco) continue;
        if (!isfinite(m->v)) { lapiz = 0; continue; }
        double xx = en_x(e, m->t), yy = en_y(e, m->v);
        if (lapiz && m->t - antes <= hueco) cairo_line_to(d->cr, xx, yy); else cairo_move_to(d->cr, xx, yy);
        lapiz = 1;
        antes = m->t;
    }
    if (z.rayas) cairo_set_dash(d->cr, r, 2, 0);
    color(d, z.c[0], z.c[1], z.c[2]);
    cairo_set_line_width(d->cr, z.ancho);
    cairo_set_line_join(d->cr, CAIRO_LINE_JOIN_ROUND);
    cairo_stroke(d->cr);
    cairo_restore(d->cr);
}

/* Una muestra del trazo y su nombre, arriba a la derecha del marco. Devuelve dónde sigue la de la izquierda. */
static double clave(D *d, double x, double y, const char *nombre, Trazo z)
{
    double r[] = { 5, 3 };
    tinta(d, 0.75);
    double w = texto(d, nombre, x, y, 10, 2, FALSE);
    if (z.rayas) cairo_set_dash(d->cr, r, 2, 0);
    color(d, z.c[0], z.c[1], z.c[2]);
    cairo_set_line_width(d->cr, MAX(z.ancho, 1.5));
    cairo_move_to(d->cr, x - w - 22, y); cairo_line_to(d->cr, x - w - 4, y); cairo_stroke(d->cr);
    cairo_set_dash(d->cr, NULL, 0, 0);
    return x - w - 34;
}

static double tope(const Serie *s, double t0, double v)
{
    for (int k = 0; k < s->n; k++) if (s->v[k].t >= t0 && s->v[k].v > v) v = s->v[k].v;
    return v;
}

static void nada(D *d, double x, double y, double w, double h)
{
    tinta(d, 0.6);
    texto(d, _("No hay datos guardados: apretá «Actualizar»."), x + w / 2, y + h / 2, 12, 1, FALSE);
}

/* Hasta ahora; si lo último es viejo, hasta ahí. */
static void ventana(Ejes *e, const Serie *s, double largo)
{
    double ahora = (double)time(NULL), ultimo = s->v[s->n - 1].t;
    e->t1 = ahora - ultimo > 7200 || ultimo > ahora ? ultimo : ahora;
    e->t0 = e->t1 - largo;
}

static const Trazo ROJO = { { 0.80, 0.20, 0.10 }, 1.5, 0 }, AZUL = { { 0.10, 0.30, 0.75 }, 1.5, 0 },
                   GRIS = { { 0.62, 0.64, 0.68 }, 1.0, 0 }, FUERTE = { { 0.10, 0.30, 0.75 }, 2.2, 0 }, PRONOSTICO = { { 0.80, 0.35, 0.05 }, 2.0, 1 };

/* Los nombres de las fulguraciones más fuertes, donde no se pisen. */
static void nombres_ful(D *d, const Ejes *e, const Solar *s)
{
    double puestos[16];
    char *usada = g_new0(char, s->n_ful + 1);
    int n = 0;
    while (n < 16) {
        int k = -1;
        for (int i = 0; i < s->n_ful; i++)
            if (!usada[i] && s->ful[i].flujo >= 9.95e-7 && s->ful[i].t >= e->t0 && s->ful[i].t <= e->t1 && (k < 0 || s->ful[i].flujo > s->ful[k].flujo)) k = i;
        if (k < 0) break;
        usada[k] = 1;
        double xx = CLAMP(en_x(e, s->ful[k].t), e->x + 14, e->x + e->w - 14);
        int libre = 1;
        for (int i = 0; i < n; i++) if (fabs(puestos[i] - xx) < 30) libre = 0;
        if (!libre) continue;
        char b[16];
        puestos[n++] = xx;
        tinta(d, 0.95);
        texto(d, clase_rayos(s->ful[k].flujo, b, sizeof b), xx, MAX(en_y(e, s->ful[k].flujo) - 9, e->y + 7), 10, 1, s->ful[k].flujo >= 9.95e-6);
    }
    g_free(usada);
}

static void rayos(D *d, Ejes e, const Serie *r, double largo, const Solar *s)
{
    static const char *const CL[] = { "A", "B", "C", "M", "X" };
    if (!r->n) { nada(d, e.x, e.y, e.w, e.h); return; }
    ventana(&e, r, largo);
    e.log = 1;
    e.v0 = 1e-8;
    e.v1 = 2e-3;
    for (int k = 0; k < 5; k++) {
        double v = pow(10, k - 8);
        if (k) raya(d, &e, v, 0.18);
        tinta(d, 0.7);
        texto(d, CL[k], e.x - 10, k == 4 ? (en_y(&e, v) + e.y) / 2 : en_y(&e, v * 3.162), 11, 1, FALSE);
    }
    eje_tiempo(d, &e);
    umbral(d, &e, 1e-5, "R1");
    umbral(d, &e, 5e-5, "R2");
    umbral(d, &e, 1e-4, "R3");
    curva(d, &e, r, 900, ROJO);
    nombres_ful(d, &e, s);
}

static void particulas(D *d, Ejes e, const Serie *v[], const char *const nombre[], const Trazo z[], int n, double v0, double v1)
{
    if (!v[0]->n) { nada(d, e.x, e.y, e.w, e.h); return; }
    ventana(&e, v[0], 7 * DIA);
    e.log = 1;
    e.v0 = v0;
    double mayor = v1;
    for (int k = 0; k < n; k++) mayor = tope(v[k], e.t0, mayor);
    e.v1 = pow(10, ceil(log10(mayor) - 1e-9));
    eje_diez(d, &e);
    eje_tiempo(d, &e);
    if (n > 1) for (int k = 1; k <= 5; k++) { char b[8]; g_snprintf(b, sizeof b, "S%d", k); umbral(d, &e, pow(10, k), b); }
    else umbral(d, &e, 1000, _("aviso de NOAA"));
    double x = e.x + e.w;
    for (int k = n - 1; k >= 0; k--) { curva(d, &e, v[k], 1800, z[k]); x = clave(d, x, e.y - 11, nombre[k], z[k]); }
}

static void un_mes(D *d, Ejes e, const Solar *s)
{
    if (!s->n_dia) { nada(d, e.x, e.y, e.w, e.h); return; }
    Medida f[40];
    Serie flujo = { f, 0 };
    e.t0 = s->dia[0].t;
    e.t1 = s->dia[s->n_dia - 1].t + DIA;
    e.v1 = 50;
    for (int k = 0; k < s->n_dia; k++) {
        if (s->dia[k].manchas > e.v1) e.v1 = s->dia[k].manchas;
        if (s->dia[k].flujo > e.v1) e.v1 = s->dia[k].flujo;
        f[flujo.n++] = (Medida){ s->dia[k].t + DIA / 2, s->dia[k].flujo };
    }
    e.v1 *= 1.15;
    eje_valor(d, &e);
    eje_tiempo(d, &e);
    double an = MAX(e.w * DIA / (e.t1 - e.t0) - 3, 1);
    for (int k = 0; k < s->n_dia; k++) {
        const DiaSolar *q = &s->dia[k];
        double xx = en_x(&e, q->t) + 1.5;
        if (q->manchas > 0) {
            cairo_rectangle(d->cr, xx, en_y(&e, q->manchas), an, e.y + e.h - en_y(&e, q->manchas));
            color(d, 0.62, 0.70, 0.85);
            cairo_fill(d->cr);
        }
        if (q->m > 0 || q->x > 0) {                     /* un día con fulguraciones M o X */
            char b[24];
            if (q->x > 0 && q->m > 0) g_snprintf(b, sizeof b, "%dX %dM", q->x, q->m); else g_snprintf(b, sizeof b, "%d%c", q->x > 0 ? q->x : q->m, q->x > 0 ? 'X' : 'M');
            color(d, 0.75, 0.15, 0.10);
            texto(d, b, xx + an / 2, e.y + 8, 10, 1, TRUE);
        }
    }
    curva(d, &e, &flujo, 1.5 * DIA, ROJO);
    Trazo barra = { { 0.62, 0.70, 0.85 }, 8, 0 };
    clave(d, clave(d, e.x + e.w, e.y - 11, _("flujo de 10,7 cm"), ROJO), e.y - 11, _("número de manchas"), barra);
}

/* Por mes: lo medido, el promedio de 13 meses y, si entra, lo que pronostica NOAA. */
static void meses(D *d, Ejes e, const Serie *m, const Serie *suave, const Serie *pron, double t0, double t1)
{
    if (!m->n) { nada(d, e.x, e.y, e.w, e.h); return; }
    e.t0 = MAX(t0, m->v[0].t);
    e.t1 = isfinite(t1) ? t1 : m->v[m->n - 1].t + ANIO;
    e.v1 = 1.08 * tope(m, e.t0, 50);
    eje_valor(d, &e);
    eje_tiempo(d, &e);
    curva(d, &e, m, 50 * DIA, GRIS);
    curva(d, &e, suave, 50 * DIA, FUERTE);
    double x = e.x + e.w;
    if (pron) {
        Serie q = { pron->v, pron->n };                 /* solo lo que está por delante de lo medido */
        while (q.n && q.v->t < m->v[m->n - 1].t - 20 * DIA) { q.v++; q.n--; }
        curva(d, &e, &q, 50 * DIA, PRONOSTICO);
        if (q.n) x = clave(d, x, e.y - 11, _("pronóstico de NOAA"), PRONOSTICO);
    }
    clave(d, clave(d, x, e.y - 11, _("promedio de 13 meses"), FUERTE), e.y - 11, _("cada mes"), GRIS);
}

void solar_grafico(D *d, int cual, double x, double y, double w, double h, const Clima *c, const Solar *s)
{
    static const char *const T[N_SOL] = {
        N_("Rayos X del Sol (UTC)"), N_("Rayos X del Sol (UTC)"), N_("Protones en la órbita de GOES, por cm² s sr"), N_("Electrones de más de 2 MeV, por cm² s sr"),
        N_("Cada día"), N_("Número de manchas, ciclo 25"), N_("Flujo de 10,7 cm"), N_("Número de manchas") };
    static const Trazo P[] = { { { 0.80, 0.20, 0.10 }, 1.5, 0 }, { { 0.10, 0.30, 0.75 }, 1.5, 0 }, { { 0.10, 0.50, 0.35 }, 1.5, 0 } };
    static const char *const NP[] = { "> 10 MeV", "> 50 MeV", "> 100 MeV" };
    Ejes e = { x, y, w, h, 0, 1, 0, 1, 0 };
    marco(d, x, y, w, h, _(T[cual]));
    Serie hoy = { c->rayos, c->n_rayos };
    const Serie *prot[] = { &s->protones[0], &s->protones[1], &s->protones[2] }, *elec[] = { &s->electrones };
    switch (cual) {
    case SOL_RAYOS:      rayos(d, e, &hoy, DIA, s); break;
    case SOL_RAYOS_7:    rayos(d, e, &s->rayos, 7 * DIA, s); break;
    case SOL_PROTONES:   particulas(d, e, prot, NP, P, 3, 1e-2, 100); break;
    case SOL_ELECTRONES: particulas(d, e, elec, (const char *const[]){ "> 2 MeV" }, &AZUL, 1, 1, 1e4); break;
    case SOL_MES:        un_mes(d, e, s); break;
    case SOL_CICLO:      meses(d, e, &s->manchas, &s->manchas_suaves, &s->manchas_pron, 1575158400.0, s->manchas_pron.n ? s->manchas_pron.v[s->manchas_pron.n - 1].t : NAN); break;      /* desde diciembre de 2019 */
    case SOL_FLUJO:      meses(d, e, &s->flujo, &s->flujo_suave, &s->flujo_pron, -1e12, s->flujo_pron.n ? s->flujo_pron.v[s->flujo_pron.n - 1].t : NAN); break;
    default:             meses(d, e, &s->manchas, &s->manchas_suaves, NULL, -1e12, NAN);
    }
}

/* ---- las regiones activas ---- */

void solar_regiones(D *d, double x, double y, double abajo, const Solar *s)
{
    static const double CX[] = { 0, 58, 130, 178, 236, 292, 330, 368 };
    const char *cab[] = { _("Región"), _("Lugar"), _("Área"), _("Clase"), _("Manchas"), "C", "M", "X" };
    char b[48], f[16];
    int n = 0, sin = 0;
    tinta(d, 0.95);
    if (!s->n_reg) {
        texto(d, _("Regiones activas"), x, y, 12, 0, TRUE);
        tinta(d, 0.6);
        texto(d, _("sin dato"), x, y + 21, 12, 0, FALSE);
        return;
    }
    time_t t = (time_t)s->reg[0].t;
    struct tm m;
    gmtime_r(&t, &m);
    strftime(f, sizeof f, "%d/%m", &m);
    char *q = g_strdup_printf(_("Regiones activas, el %s"), f);
    texto(d, q, x, y, 12, 0, TRUE);
    g_free(q);
    tinta(d, 0.6);
    for (int k = 0; k < 8; k++) texto(d, cab[k], x + CX[k] + (k ? 20 : 0), y + 21, 11, k ? 1 : 0, FALSE);
    int entran = MAX((int)((abajo - y - 32 - 30) / 18), 1);
    for (int k = 0; k < s->n_reg; k++) {
        const Region *r = &s->reg[k];
        if (!*r->clase || n >= entran) { sin++; continue; }
        double yy = y + 40 + 18 * n++;
        const int v[] = { r->area, r->manchas, r->pc, r->pm, r->px };
        static const int COL[] = { 2, 4, 5, 6, 7 };
        tinta(d, 0.9);
        g_snprintf(b, sizeof b, "%d", r->numero);
        texto(d, b, x, yy, 12, 0, FALSE);
        texto(d, r->lugar, x + CX[1] + 20, yy, 12, 1, FALSE);
        texto(d, r->clase, x + CX[3] + 20, yy, 12, 1, FALSE);
        for (int i = 0; i < 5; i++) {
            if (v[i] < 0) strcpy(b, "—"); else g_snprintf(b, sizeof b, i > 1 ? "%d %%" : "%d", v[i]);
            texto(d, b, x + CX[COL[i]] + 20, yy, 12, 1, i > 2 && v[i] >= 25);
        }
    }
    tinta(d, 0.6);
    GString *g = g_string_new(NULL);
    if (sin) { g_string_append_printf(g, n ? _("Otras: %d.") : _("Sin manchas: %d."), sin); g_string_append_c(g, ' '); }
    g_string_append(g, _("Área en millonésimas del hemisferio. C, M y X: probabilidad de una fulguración ese día."));
    parrafo(d, g->str, x, y + 32 + 18 * n + 4, 410, 11);
    g_string_free(g, TRUE);
}
