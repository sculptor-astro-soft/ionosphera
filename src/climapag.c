/* Ionosphera — las pestañas «Actividad solar», «Geomagnética» e «Ionosfera»: lo que pasa en el Sol y qué le hace a la
 * onda corta. Comparten los datos y la bajada.
 *
 * Los datos son de NOAA SWPC (dominio público) y se bajan solo si el usuario lo pide. Lo último queda guardado, y cada
 * dato dice de cuándo es: sin conexión se ve igual, pero nunca pasa por actual.
 * Copyright (C) 2026 Santiago Roland, Sculptor Astro Soft. GPL v3 o posterior. */
#include "app.h"
#include "climapag.h"
#include "dibujo.h"
#include "i18n.h"
#include "mapaspag.h"
#include "mundo.h"
#include "red.h"
#include "solargraf.h"
#include "../core/clima.h"
#include "../core/geo.h"

#include <math.h>
#include <string.h>
#include <time.h>
#include "../core/sas_compat.h"

#define SWPC "https://services.swpc.noaa.gov/"
#define CADA 600                      /* s, entre actualizaciones automáticas */

#define SDO  "https://sdo.gsfc.nasa.gov/assets/img/latest/"

/* `grafico`: se baja solo si se está viendo ese (−1, siempre). `cada`: no se vuelve a pedir antes de esos segundos, porque la
 * fuente no cambia más seguido o porque pesa. De los tres lectores, uno; ninguno, es una imagen del Sol. */
static const struct { const char *ruta, *archivo; int grafico, cada; int (*clima)(Clima *, const JVal *); int (*solar)(Solar *, const JVal *); int (*texto)(Solar *, const char *); } FUENTES[] = {
    { "products/noaa-scales.json", "escalas.json", -1, 0, .clima = clima_leer_escalas },
    { "json/goes/primary/xrays-1-day.json", "rayos.json", -1, 0, .clima = clima_leer_rayos },
    { "products/noaa-planetary-k-index-forecast.json", "kp.json", -1, 0, .clima = clima_leer_kp },
    { "products/summary/solar-wind-speed.json", "velocidad.json", -1, 0, .clima = clima_leer_velocidad },
    { "products/summary/solar-wind-mag-field.json", "campo.json", -1, 0, .clima = clima_leer_campo },
    { "products/summary/10cm-flux.json", "flujo.json", -1, 0, .clima = clima_leer_flujo },
    { "json/goes/primary/xray-flares-7-day.json", "fulguraciones.json", -1, 0, .solar = solar_leer_fulguraciones },
    { "json/solar_regions.json", "regiones.json", -1, 3600, .solar = solar_leer_regiones },
    { "text/daily-solar-indices.txt", "dias.txt", -1, 3600, .texto = solar_leer_dias },
    { "text/3-day-geomag-forecast.txt", "geomagnetico.txt", -1, 3600, .texto = solar_leer_geo },
    { "json/goes/primary/xrays-7-day.json", "rayos-7.json", SOL_RAYOS_7, 3600, .solar = solar_leer_rayos },
    { "json/goes/primary/integral-protons-7-day.json", "protones.json", SOL_PROTONES, 1200, .solar = solar_leer_protones },
    { "json/goes/primary/integral-electrons-7-day.json", "electrones.json", SOL_ELECTRONES, 1200, .solar = solar_leer_electrones },
    { "json/solar-cycle/observed-solar-cycle-indices.json", "ciclo.json", SOL_CICLO, 86400, .solar = solar_leer_ciclo },
    { "json/solar-cycle/predicted-solar-cycle.json", "ciclo-pronostico.json", SOL_CICLO, 86400, .solar = solar_leer_pronostico },
    { SDO "latest_512_HMIIC.jpg", "sol-manchas.jpg", -1, 900, .texto = NULL },
    { SDO "latest_512_0193.jpg", "sol-corona.jpg", -1, 900, .texto = NULL },
};
#define N_FUENTES ((int)G_N_ELEMENTS(FUENTES))
#define F_SOL (N_FUENTES - 2)                                   /* la primera imagen */
#define ES_IMAGEN(k) ((k) >= F_SOL)

static struct {
    App       *a;
    Clima      c;
    Solar      s;
    GdkPixbuf *sol[2];
    int        grafico, corona;       /* lo elegido en la pestaña del Sol */
    GdkRectangle disco;               /* dónde quedó dibujado */
    char       leido[32];             /* ya se buscó en lo guardado */
    GtkWidget *area[N_CLIMA], *estado[N_CLIMA], *boton[N_CLIMA], *solo[N_CLIMA];
    int        sinc;                  /* se está copiando la tilde de una pestaña a las otras */
    int        pedidas, pendientes, fallas;
    double     bajado;                /* cuándo terminó la última bajada buena; 0 si nunca */
} P;

static char *ruta(int k)
{
    char base[700];
    return g_build_filename(sas_user_cache_dir(base, sizeof base), "ionosphera", "noaa", FUENTES[k].archivo, NULL);
}

static int leer(int k, const char *r)
{
    int ok = 0;
    if (ES_IMAGEN(k)) {
        GdkPixbuf *p = gdk_pixbuf_new_from_file(r, NULL);
        if (!p) return 0;
        if (P.sol[k - F_SOL]) g_object_unref(P.sol[k - F_SOL]);
        P.sol[k - F_SOL] = p;
        return 1;
    }
    if (FUENTES[k].texto) {
        char *t = NULL;
        ok = g_file_get_contents(r, &t, NULL, NULL) && FUENTES[k].texto(&P.s, t);
        g_free(t);
        return ok;
    }
    JVal *j = json_load(r);
    if (j) ok = FUENTES[k].clima ? FUENTES[k].clima(&P.c, j) : FUENTES[k].solar(&P.s, j);
    if (j) json_free(j);
    return ok;
}

/* ¿Hace falta para lo que se está viendo? Los tres gráficos por mes salen de los mismos archivos. */
static int se_usa(int k)
{
    int g = P.grafico >= SOL_CICLO ? SOL_CICLO : P.grafico;
    if (ES_IMAGEN(k)) return k - F_SOL == P.corona;
    return FUENTES[k].grafico < 0 || FUENTES[k].grafico == g;
}

static double guardado(int k)                                   /* de cuándo es el archivo; 0 si no está */
{
    char *r = ruta(k);
    struct stat st;
    double t = stat(r, &st) == 0 ? (double)st.st_mtime : 0;
    g_free(r);
    return t;
}

/* Lee lo guardado que haga falta y todavía no se haya leído. */
static void leer_guardado(void)
{
    for (int k = 0; k < N_FUENTES; k++) {
        if (P.leido[k] || !se_usa(k)) continue;
        P.leido[k] = 1;
        char *r = ruta(k);
        if (leer(k, r) && !FUENTES[k].cada) P.bajado = MAX(P.bajado, guardado(k));
        g_free(r);
    }
}

/* ---- tiempos ---- */

char *clima_hace(double t)
{
    double s = (double)time(NULL) - t;
    if (!isfinite(t)) return g_strdup("");
    if (s < -120) return g_strdup(_("(la hora de la PC está atrasada)"));
    if (s < 90) return g_strdup(_("recién"));
    if (s < 5400) return g_strdup_printf(_("hace %d min"), (int)(s / 60 + 0.5));
    if (s < 172800) return g_strdup_printf(_("hace %d h"), (int)(s / 3600 + 0.5));
    return g_strdup_printf(_("hace %d días"), (int)(s / 86400 + 0.5));
}

static int viejo(double t, double limite) { return !isfinite(t) || (double)time(NULL) - t > limite; }

static void fecha(double t, const char *forma, char *b, size_t n)
{
    time_t x = (time_t)t;
    struct tm m;
    gmtime_r(&x, &m);
    strftime(b, n, forma, &m);
}

/* ---- las tarjetas ---- */

/* De 0 (nada) a 5: el color acompaña al número, que siempre está escrito. */
static void color_nivel(D *d, int n)
{
    static const double C[6][3] = { { 0.80, 0.90, 0.80 }, { 0.98, 0.93, 0.62 }, { 0.99, 0.82, 0.45 }, { 0.97, 0.63, 0.36 }, { 0.90, 0.40, 0.32 }, { 0.72, 0.16, 0.20 } };
    if (n < 0) cairo_set_source_rgb(d->cr, 0.92, 0.92, 0.91);
    else cairo_set_source_rgb(d->cr, C[n][0], C[n][1], C[n][2]);
}

static void tarjeta(D *d, double x, double y, double w, double h, int nivel, const char *titulo, const char *valor, const char *abajo, int esta_viejo)
{
    cairo_rectangle(d->cr, x + 0.5, y + 0.5, w - 1, h - 1);
    color_nivel(d, esta_viejo ? -1 : nivel);
    cairo_fill_preserve(d->cr);
    tinta(d, 0.4);
    cairo_set_line_width(d->cr, 1);
    cairo_stroke(d->cr);
    if (!esta_viejo && nivel >= 5) cairo_set_source_rgb(d->cr, 1, 1, 1); else tinta(d, 0.95);
    texto(d, titulo, x + w / 2, y + 12, 11, 1, FALSE);
    texto(d, valor, x + w / 2, y + h / 2 + 1, 20, 1, TRUE);
    texto(d, abajo, x + w / 2, y + h - 11, 10, 1, FALSE);
}

static void tarjeta_escala(D *d, double x, double y, double w, double h, char letra, int n, double t, const char *titulo)
{
    char v[8];
    int v_ = viejo(t, 3 * 3600);
    if (n < 0) strcpy(v, "—"); else if (!n) g_snprintf(v, sizeof v, "%c0", letra); else g_snprintf(v, sizeof v, "%c%d", letra, n);
    char *ha = clima_hace(t);
    tarjeta(d, x, y, w, h, n, titulo, v, ha, v_);
    g_free(ha);
}

static void tarjeta_medida(D *d, double x, double y, double w, double h, const char *titulo, const char *forma, const Medida *m, int nivel, double limite)
{
    char *v = isfinite(m->v) ? g_strdup_printf(forma, m->v) : g_strdup("—"), *ha = clima_hace(m->t);
    tarjeta(d, x, y, w, h, nivel, titulo, v, *ha ? ha : _("sin dato"), viejo(m->t, limite));
    g_free(v);
    g_free(ha);
}

/* Kp de los últimos días y lo que pronostica NOAA. */
static void grafico_kp(D *d, double x, double y, double w, double h)
{
    marco(d, x, y, w, h, _("Índice Kp: lo medido, y lo que pronostica NOAA (rayado)"));
    for (int k = 3; k <= 9; k += 3) {
        char b[4];
        double yy = floor(y + h - k / 9.5 * h) + 0.5;
        tinta(d, 0.18);
        cairo_move_to(d->cr, x, yy); cairo_line_to(d->cr, x + w, yy); cairo_stroke(d->cr);
        g_snprintf(b, sizeof b, "%d", k);
        tinta(d, 0.7);
        texto(d, b, x - 9, yy, 10, 1, FALSE);
    }
    if (!P.c.n_kp) { tinta(d, 0.5); texto(d, _("sin dato"), x + w / 2, y + h / 2, 12, 1, FALSE); return; }
    double t1 = P.c.kp[P.c.n_kp - 1].t + 10800, t0 = MAX(P.c.kp[0].t, t1 - 8 * 86400), px = w / (t1 - t0);
    for (int k = 0; k < P.c.n_kp; k++) {
        const KpTramo *q = &P.c.kp[k];
        if (q->t < t0) continue;
        double xx = x + (q->t - t0) * px, ww = MAX(10800 * px - 1, 1), hh = MAX(q->kp / 9.5 * h, 1);
        int g = q->kp >= 4.99 ? MIN((int)(q->kp + 0.34) - 4, 5) : 0;
        cairo_rectangle(d->cr, xx, y + h - hh, ww, hh);
        if (g) color_nivel(d, g); else color(d, 0.55, 0.72, 0.58);
        cairo_fill(d->cr);
        if (!kp_medido(q, (double)time(NULL))) {
            cairo_save(d->cr);
            cairo_rectangle(d->cr, xx, y + h - hh, ww, hh);
            cairo_clip(d->cr);
            tinta(d, 0);
            cairo_set_line_width(d->cr, 1.5);
            for (double s = floor(xx / 5) * 5 - h; s < xx + ww; s += 5) { cairo_move_to(d->cr, s, y + h); cairo_line_to(d->cr, s + h, y); }
            cairo_stroke(d->cr);
            cairo_restore(d->cr);
        }
    }
    for (double t = ceil(t0 / 86400) * 86400; t < t1; t += 86400) {
        char b[16];
        double xx = floor(x + (t - t0) * px) + 0.5;
        tinta(d, 0.18);
        cairo_move_to(d->cr, xx, y); cairo_line_to(d->cr, xx, y + h); cairo_stroke(d->cr);
        fecha(t, "%d/%m", b, sizeof b);
        tinta(d, 0.7);
        if (xx + 36 < x + w) texto(d, b, xx + 86400 * px / 2, y + h + 9, 10, 1, FALSE);
    }
}

static const char *efecto_r(int r)
{
    static const char *const T[] = {
        N_("Sin apagones de radio."),
        N_("R1: la onda corta se debilita un poco en el lado de día, con cortes ocasionales."),
        N_("R2: apagón limitado de onda corta en el lado de día, por decenas de minutos."),
        N_("R3: apagón amplio de onda corta en el lado de día, por cerca de una hora."),
        N_("R4: apagón de onda corta en casi todo el lado de día, por una o dos horas."),
        N_("R5: apagón total de onda corta en el lado de día, por varias horas.") };
    return _(T[CLAMP(r, 0, 5)]);
}

/* El último flujo medido, si es de hace menos de media hora. */
static double flujo_ahora(double *t)
{
    for (int k = P.c.n_rayos - 1; k >= 0; k--)
        if (isfinite(P.c.rayos[k].v)) { *t = P.c.rayos[k].t; return P.c.rayos[k].v; }
    *t = NAN;
    return NAN;
}

static const char *efecto_g(int g)
{
    static const char *const T[] = {
        N_("Sin tormenta: el campo magnético está tranquilo o apenas movido."),
        N_("G1, tormenta menor: la onda corta puede debilitarse en latitudes altas."),
        N_("G2, moderada: la onda corta se debilita en latitudes altas."),
        N_("G3, fuerte: la onda corta puede cortarse por ratos."),
        N_("G4, severa: la propagación en onda corta es esporádica."),
        N_("G5, extrema: la onda corta puede ser imposible en muchas zonas, por uno o dos días.") };
    return _(T[CLAMP(g, 0, 5)]);
}

/* ---- la Tierra, para el mapa de absorción ---- */

/* La frecuencia que pierde 1 dB, en cada lugar del mundo. */
static void mapa_absorcion(D *d, double x, double y, double w, double h, double f)
{
    static const double PASO[] = { 0, 3, 7, 10, 14, 21, 28 };
    double ahora = (double)time(NULL), celda = 0.5, la0, lo0;
    geo_subsolar(ahora, &la0, &lo0);
#define MX(lon) (x + ((lon) + 180) / 360 * w)
#define MY(lat) (y + (90 - (lat)) / 180 * h)
    for (double la = -90; la < 90; la += celda) {
        double y0 = floor(MY(la + celda)), y1 = floor(MY(la)), x0 = x;
        int antes = -2;                               /* -1: noche; 0 a 6: el tramo de la leyenda */
        for (double lo = -180; lo <= 180; lo += celda) {      /* los vecinos iguales, de una vez */
            int n = -2;
            if (lo < 180) {
                double al = 90 - geo_distancia(la + celda / 2, lo + celda / 2, la0, lo0) / RADIO_TIERRA * 57.29577951, v = haf(f, al);
                for (n = al <= 0 ? -1 : 0; n >= 0 && n < 6 && v >= PASO[n + 1]; n++) {}
            }
            if (n == antes) continue;
            double xx = floor(MX(lo));
            if (antes == -1) cairo_set_source_rgb(d->cr, 0.78, 0.81, 0.87);
            else if (antes >= 0) cairo_set_source_rgb(d->cr, 0.98 - 0.02 * antes, 0.97 - 0.11 * antes, 0.90 - 0.13 * antes);
            if (antes > -2) { cairo_rectangle(d->cr, x0, y0, xx - x0, y1 - y0); cairo_fill(d->cr); }
            antes = n;
            x0 = xx;
        }
    }
    tinta(d, 0.65);
    cairo_set_line_width(d->cr, 0.8);
    mundo_costa(d->cr, x, y, w, h);
    cairo_rectangle(d->cr, x + 0.5, y + 0.5, w - 1, h - 1);
    tinta(d, 0.4);
    cairo_stroke(d->cr);
    cairo_arc(d->cr, MX(lo0), MY(la0), 6, 0, 2 * G_PI);
    color(d, 0.98, 0.78, 0.20);
    cairo_fill_preserve(d->cr);
    tinta(d, 0.8);
    cairo_stroke(d->cr);
    const Estacion *e = ajustes_estacion(&P.a->aj);
    if (e && isfinite(e->lat) && isfinite(e->lon)) {
        double ex = MX(e->lon), ey = MY(e->lat);
        cairo_arc(d->cr, ex, ey, 4, 0, 2 * G_PI);
        color(d, 0.10, 0.30, 0.85);
        cairo_fill(d->cr);
        tinta(d, 0.95);
        texto(d, *e->indicativo ? e->indicativo : e->nombre, ex > x + w - 90 ? ex - 7 : ex + 7, ey, 11, ex > x + w - 90 ? 2 : 0, TRUE);
    }
    double lx = x;                                   /* la leyenda */
    for (int n = 0; n < 7; n++) {
        char b[24];
        if (n == 6) g_snprintf(b, sizeof b, "> %.0f MHz", PASO[6]); else g_snprintf(b, sizeof b, "%.0f–%.0f", PASO[n], PASO[n + 1]);
        cairo_rectangle(d->cr, lx + 0.5, y + h + 8.5, 13, 11);
        cairo_set_source_rgb(d->cr, 0.98 - 0.02 * n, 0.97 - 0.11 * n, 0.90 - 0.13 * n);
        cairo_fill_preserve(d->cr);
        tinta(d, 0.4);
        cairo_stroke(d->cr);
        tinta(d, 0.75);
        lx += 18 + texto(d, b, lx + 18, y + h + 14, 11, 0, FALSE) + 12;
    }
}

static void pagina_ionosfera(D *d, double an, double al)
{
    if (mapas_dibujar(d, an, al)) return;
    static const double BANDA[] = { 1.85, 3.6, 7.1, 10.12, 14.1, 21.1, 28.3 };
    const Estacion *e = ajustes_estacion(&P.a->aj);
    double t, f = flujo_ahora(&t), m = 14;
    char *q;
    tinta(d, 0.95);
    texto(d, _("Absorción por los rayos X, en la capa D: hasta qué frecuencia se pierde 1 dB o más"), m, 16, 12, 0, TRUE);
    if (viejo(t, 1800)) {
        tinta(d, 0.7);
        parrafo(d, _("Hace falta un dato de rayos X de la última media hora. Apretá «Actualizar»."), m, 32, an - 2 * m, 12);
        return;
    }
    double w = an - 2 * m, h = w / 2, tope = al - 190;
    if (h > tope) { h = MAX(tope, 180); w = 2 * h; }
    mapa_absorcion(d, m, 30, w, h, f);
    double y = 30 + h + 32, cenit = haf(f, 90);
    GString *s = g_string_new(NULL);
    if (cenit > 0) g_string_append_printf(s, _("Con el Sol en lo más alto: %.1f MHz."), cenit);
    else g_string_append(s, _("Los rayos X están tan bajos que no agregan absorción."));
    if (e && isfinite(e->lat) && isfinite(e->lon)) {
        double sol = geo_altura_sol((double)time(NULL), e->lat, e->lon), v = haf(f, sol);
        g_string_append_c(s, ' ');
        if (sol <= 0) g_string_append(s, _("En tu estación es de noche: los rayos X no llegan."));
        else {
            g_string_append_printf(s, _("En tu estación, con el Sol a %.0f°: %.1f MHz. Lo que pierde cada banda ahí:"), sol, v);
            if (v > 0) {
                double cw = MIN((an - 2 * m) / 7, 110);
                for (int k = 0; k < 7; k++) {
                    char b[32];
                    static const char *N[] = { "160 m", "80 m", "40 m", "30 m", "20 m", "15 m", "10 m" };
                    tinta(d, 0.65);
                    texto(d, N[k], m + cw * k + cw / 2, y + 28, 11, 1, FALSE);
                    g_snprintf(b, sizeof b, "%.1f dB", absorcion_db(v, BANDA[k]));
                    tinta(d, 0.95);
                    texto(d, b, m + cw * k + cw / 2, y + 44, 12, 1, TRUE);
                }
            }
        }
    } else { g_string_append_c(s, ' '); g_string_append(s, _("Poné las coordenadas de tu estación para verla ahí.")); }
    tinta(d, 0.9);
    parrafo(d, s->str, m, y, an - 2 * m, 12);
    g_string_free(s, TRUE);
    q = g_strdup_printf("%s %s", _("Es para un viaje vertical de ida y vuelta: en un salto oblicuo es más."),
                        _("Solo cuenta los rayos X; la absorción normal del día y la de las tormentas de radiación van aparte. Cálculo: fórmula de D-RAP, de NOAA."));
    tinta(d, 0.65);
    parrafo(d, q, m, y + 60, an - 2 * m, 11);
    g_free(q);
}

static const ProbGeo *prob_geo(double t)
{
    for (int k = 0; k < P.s.n_geo; k++) if (fabs(P.s.geo[k].t - t) < 3600) return &P.s.geo[k];
    return NULL;
}

/* que: 0, radio y radiación; 1, geomagnético */
static void pronostico(D *d, double x, double y, double w, int que)
{
    const char *radio[] = { _("R1–R2"), _("R3 o más"), _("S1 o más") }, *geo[] = { _("Lo más alto"), _("Activo"), "G1", "G2", _("G3 o más") };
    const char **cab = que ? geo : radio;
    int n = que ? 5 : 3;
    double paso = que ? MIN((w - 112) / 4, 90) : 82, x0 = x + 82;
    tinta(d, 0.95);
    texto(d, _("Pronóstico de NOAA, tres días"), x, y, 12, 0, TRUE);
    tinta(d, 0.6);
    for (int k = 0; k < n; k++) texto(d, cab[k], x0 + paso * k, y + 21, 11, 1, FALSE);
    for (int k = 0; k < 3; k++) {
        const Escalas *e = &P.c.dia[k];
        double yy = y + 41 + 20 * k;
        char b[24];
        tinta(d, e->hay ? 0.9 : 0.4);
        if (!e->hay) { texto(d, "—", x, yy, 12, 0, FALSE); continue; }
        fecha(e->t, "%d/%m", b, sizeof b);
        texto(d, b, x, yy, 12, 0, FALSE);
        int v[5] = { e->p_r12, e->p_r3, e->p_s1, -1, -1 };
        if (que) {
            double dia = floor(e->t / 86400) * 86400;
            const ProbGeo *q = prob_geo(dia);
            if (e->g < 0) strcpy(b, "—"); else if (!e->g) g_strlcpy(b, _("sin tormenta"), sizeof b); else g_snprintf(b, sizeof b, "G%d", e->g);
            texto(d, b, x0, yy, 12, 1, e->g > 0);
            v[1] = q ? q->activo : -1; v[2] = q ? q->g1 : -1; v[3] = q ? q->g2 : -1; v[4] = q ? q->g3 : -1;
        }
        for (int j = que; j < n; j++) {
            if (v[j] < 0) strcpy(b, "—"); else g_snprintf(b, sizeof b, "%d %%", v[j]);
            texto(d, b, x0 + paso * j, yy, 12, 1, v[j] >= 25);
        }
    }
    tinta(d, 0.6);
    parrafo(d, que ? _("Fechas en UTC. Las probabilidades salen una vez por día, para los tres días que siguen.")
                   : _("Probabilidad de cada día, en UTC. R: apagones de radio. S: tormenta de radiación, que corta la onda corta en los polos."), x, y + 98, w, 11);
}

/* La última foto del Sol, de SDO. Un clic pasa de las manchas a la corona. */
static void el_sol(D *d, double x, double y, double lado)
{
    GdkPixbuf *p = P.sol[P.corona];
    char *ha = clima_hace(guardado(F_SOL + P.corona)), *t;
    P.disco = (GdkRectangle){ (int)x, (int)y, (int)lado, (int)lado };
    cairo_rectangle(d->cr, x, y, lado, lado);
    cairo_set_source_rgb(d->cr, 0.05, 0.05, 0.06);
    cairo_fill(d->cr);
    if (p) {
        cairo_save(d->cr);
        cairo_translate(d->cr, x, y);
        cairo_scale(d->cr, lado / gdk_pixbuf_get_width(p), lado / gdk_pixbuf_get_height(p));
        gdk_cairo_set_source_pixbuf(d->cr, p, 0, 0);
        cairo_paint(d->cr);
        cairo_restore(d->cr);
        t = g_strdup_printf(P.corona ? _("La corona, en 193 Å. Bajada %s.") : _("Las manchas, en luz visible. Bajada %s."), ha);
    } else {
        color(d, 0.75, 0.75, 0.75);
        texto(d, _("sin imagen"), x + lado / 2, y + lado / 2, 12, 1, FALSE);
        t = g_strdup(P.corona ? _("La corona, en 193 Å.") : _("Las manchas, en luz visible."));
    }
    tinta(d, 0.85);
    double h = parrafo(d, t, x, y + lado + 3, lado, 11);
    tinta(d, 0.6);
    parrafo(d, _("Cortesía de NASA/SDO y los equipos de AIA, EVE y HMI."), x, y + lado + 4 + h, lado, 10);
    g_free(t);
    g_free(ha);
}

static void pagina_solar(D *d, double an, double al)
{
    double t, f = flujo_ahora(&t), m = 14, g = 10, tw = (an - 2 * m - 4 * g) / 5;
    char cl[16], *ha = clima_hace(t);
    const Escalas *e = &P.c.ahora;
    const DiaSolar *ayer = P.s.n_dia ? &P.s.dia[P.s.n_dia - 1] : NULL;
    tarjeta(d, m, 10, tw, 66, isfinite(f) ? nivel_r(f) : -1, _("Rayos X, ahora"), clase_rayos(f, cl, sizeof cl), *ha ? ha : _("sin dato"), viejo(t, 1800));
    tarjeta_escala(d, m + (tw + g), 10, tw, 66, 'R', e->hay ? e->r : -1, e->hay ? e->t : NAN, _("Apagón de radio"));
    tarjeta_escala(d, m + 2 * (tw + g), 10, tw, 66, 'S', e->hay ? e->s : -1, e->hay ? e->t : NAN, _("Tormenta de radiación"));
    if (ayer && isfinite(ayer->manchas)) {
        char v[16], b[32];
        g_snprintf(v, sizeof v, "%.0f", ayer->manchas);
        fecha(ayer->t, "%d/%m", b, sizeof b);
        char *q = g_strdup_printf(_("el %s"), b);
        tarjeta(d, m + 3 * (tw + g), 10, tw, 66, -1, _("Número de manchas"), v, q, 1);
        g_free(q);
    } else tarjeta(d, m + 3 * (tw + g), 10, tw, 66, -1, _("Número de manchas"), "—", _("sin dato"), 1);
    tarjeta_medida(d, m + 4 * (tw + g), 10, tw, 66, _("Flujo solar, 10,7 cm"), "%.0f", &P.c.flujo, -1, 2 * 86400);
    g_free(ha);
    int angosta = an < 1130;                    /* lo que quiere decir va en un renglón, sobre las tablas */
    double h = CLAMP(al - (angosta ? 334 : 306), 150, 420), lado = MIN(h - 8, an / 3), y = 112 + h + 42;
    const char *efecto = viejo(t, 1800) ? _("No hay un dato reciente de rayos X.") : efecto_r(nivel_r(f)),
               *nota = _("Una fulguración llega a la Tierra en 8 minutos y afecta solo al lado de día. Cuanto más alto el flujo de 10,7 cm, mejor suelen andar las bandas altas.");
    if (P.grafico == SOL_CICLO || P.grafico == SOL_HISTORIA) nota = _("Manchas de cada mes: WDC-SILSO, Observatorio Real de Bélgica, Bruselas (CC BY-NC 4.0), del archivo que publica NOAA.");
    solar_grafico(d, P.grafico, m + 26, 112, an - 2 * m - 26 - lado - 18, h, &P.c, &P.s);
    el_sol(d, an - m - lado, 90, lado);
    tinta(d, 0.85);
    if (angosta) {
        char *q = g_strdup_printf("%s %s", efecto, nota);
        y += parrafo(d, q, m, y - 13, an - 2 * m - lado - 18, 11) + 6;
        g_free(q);
        solar_regiones(d, m, y, al, &P.s);
        pronostico(d, MAX(an - m - 330, m + 412), y, 330, 0);
        return;
    }
    double w = an - 330 - 420 - 4 * m, q = parrafo(d, efecto, m, y + 14, w, 12);
    parrafo(d, nota, m, y + 20 + q, w, 11);
    tinta(d, 0.95);
    texto(d, _("Qué quiere decir"), m, y, 12, 0, TRUE);
    pronostico(d, 2 * m + w, y, 320, 0);
    solar_regiones(d, an - m - 412, y, al, &P.s);
}

static void pagina_geo(D *d, double an, double al)
{
    double m = 14, g = 10, tw = (an - 2 * m - 4 * g) / 5;
    const Escalas *e = &P.c.ahora;
    Medida kp = { NAN, NAN };
    for (int k = 0; k < P.c.n_kp; k++) if (kp_medido(&P.c.kp[k], (double)time(NULL))) { kp.t = P.c.kp[k].t + 10800; kp.v = P.c.kp[k].kp; }   /* el final del tramo */
    tarjeta_escala(d, m, 10, tw, 66, 'G', e->hay ? e->g : -1, e->hay ? e->t : NAN, _("Tormenta, ahora"));
    tarjeta_medida(d, m + (tw + g), 10, tw, 66, _("Kp, último tramo"), "%.1f", &kp, isfinite(kp.v) && kp.v >= 4.99 ? MIN((int)(kp.v + 0.34) - 4, 5) : 0, 7 * 3600);
    tarjeta_medida(d, m + 2 * (tw + g), 10, tw, 66, _("Viento solar, km/s"), "%.0f", &P.c.velocidad, -1, 3600);
    tarjeta_medida(d, m + 3 * (tw + g), 10, tw, 66, _("Bz, nT"), "%+.0f", &P.c.bz, -1, 3600);
    tarjeta_medida(d, m + 4 * (tw + g), 10, tw, 66, _("Bt, nT"), "%.0f", &P.c.bt, -1, 3600);
    double h = CLAMP(al - 300, 150, 360), y = 112 + h + 30;
    grafico_kp(d, m + 20, 112, an - 2 * m - 20, h);
    tinta(d, 0.95);
    texto(d, _("Qué quiere decir"), m, y + 12, 12, 0, TRUE);
    tinta(d, 0.85);
    double w = an / 2 - m - 16, q = parrafo(d, !e->hay || viejo(e->t, 3 * 3600) || e->g < 0 ? _("No hay un dato reciente.") : efecto_g(e->g), m, y + 26, w, 12);
    parrafo(d, _("El viento y el campo se miden a un millón y medio de kilómetros, hacia el Sol: avisan con menos de una hora. Con Bz negativo por un rato largo, la tormenta crece."), m, y + 34 + q, w, 11);
    pronostico(d, an / 2 + 6, y + 12, an / 2 - m - 6, 1);
}

static gboolean al_dibujar(GtkWidget *w, GdkEventExpose *e, gpointer cual)
{
    static void (*const PAG[N_CLIMA])(D *, double, double) = { pagina_solar, pagina_geo, pagina_ionosfera };
    D d = { gdk_cairo_create(w->window), w };
    gdk_cairo_region(d.cr, e->region);
    cairo_clip(d.cr);
    cairo_set_source_rgb(d.cr, 1, 1, 1);
    cairo_paint(d.cr);
    PAG[GPOINTER_TO_INT(cual)](&d, w->allocation.width, w->allocation.height);
    cairo_destroy(d.cr);
    return TRUE;
}

/* ---- la bajada ---- */

void clima_redibujar(void) { for (int k = 0; k < N_CLIMA; k++) if (P.area[k]) gtk_widget_queue_draw(P.area[k]); }

static void poner_estado(const char *extra)
{
    char *ha = clima_hace(P.bajado), *t = P.bajado > 0 ? g_strdup_printf(_("Datos de NOAA SWPC, bajados %s."), ha)
             : g_strdup(_("Los datos son de NOAA, y la foto del Sol, de la NASA. Se baja solo lo que ves acá: tu ubicación y tu indicativo no se mandan."));
    char *m = extra ? g_strdup_printf("%s %s", extra, t) : g_strdup(t);
    for (int k = 0; k < N_CLIMA; k++) if (P.estado[k]) gtk_label_set_text(GTK_LABEL(P.estado[k]), m);
    g_free(ha); g_free(t); g_free(m);
}

static int en_el_disco(double x, double y) { return x >= P.disco.x && x < P.disco.x + P.disco.width && y >= P.disco.y && y < P.disco.y + P.disco.height; }

static int sirve(const char *r, gpointer k) { return leer(GPOINTER_TO_INT(k), r); }

static void al_bajar(int ok, gpointer k)
{
    if (!ok) P.fallas++;
    P.leido[GPOINTER_TO_INT(k)] = 1;
    clima_redibujar();
    if (--P.pendientes > 0) return;
    for (int k_ = 0; k_ < N_CLIMA; k_++) gtk_widget_set_sensitive(P.boton[k_], TRUE);
    if (P.fallas < P.pedidas) P.bajado = (double)time(NULL);
    poner_estado(P.fallas == P.pedidas ? _("No se pudo bajar nada: ¿hay conexión?") : P.fallas ? _("Faltó una parte.") : NULL);
}

/* todo: 0, solo lo que le falte al gráfico y a la imagen elegidos. */
static void bajar(int todo)
{
    int pedir[N_FUENTES];
    if (P.pendientes) return;
    if (!red_hay_programa()) { poner_estado(_("Hace falta curl o wget.")); return; }
    P.pedidas = P.fallas = 0;
    for (int k = 0; k < N_FUENTES; k++) {
        double edad = (double)time(NULL) - guardado(k);
        pedir[k] = se_usa(k) && (todo || FUENTES[k].cada) && !(edad >= 0 && edad < FUENTES[k].cada);
        P.pedidas += pedir[k];
    }
    if (!(P.pendientes = P.pedidas)) return;
    for (int k = 0; k < N_CLIMA; k++) {
        gtk_widget_set_sensitive(P.boton[k], FALSE);
        gtk_label_set_text(GTK_LABEL(P.estado[k]), _("Bajando los datos de NOAA…"));
    }
    const char *base = g_getenv("IONO_SWPC");           /* para las pruebas: otro servidor */
    for (int k = 0; k < N_FUENTES; k++) {
        if (!pedir[k]) continue;
        char *u = ES_IMAGEN(k) ? g_strdup(FUENTES[k].ruta) : g_strconcat(base && *base ? base : SWPC, FUENTES[k].ruta, NULL), *r = ruta(k);
        red_bajar(u, r, sirve, al_bajar, GINT_TO_POINTER(k));
        g_free(u);
        g_free(r);
    }
}

void clima_actualizar(void) { bajar(1); }

static void otra_vista(void)
{
    leer_guardado();
    if (P.a->aj.clima_solo) bajar(0);
    clima_redibujar();
}

static void al_grafico(GtkComboBox *c, gpointer nada) { P.grafico = MAX(gtk_combo_box_get_active(c), 0); otra_vista(); }

static gboolean al_clic(GtkWidget *w, GdkEventButton *e, gpointer nada)
{
    if (e->type != GDK_BUTTON_PRESS || e->button != 1 || !en_el_disco(e->x, e->y)) return FALSE;
    P.corona = !P.corona;
    otra_vista();
    return TRUE;
}

static gboolean al_mover(GtkWidget *w, GdkEventMotion *e, gpointer nada)
{
    static int antes = -1;
    int ahora = en_el_disco(e->x, e->y);
    if (ahora == antes) return FALSE;
    antes = ahora;
    GdkCursor *c = ahora ? gdk_cursor_new(GDK_HAND2) : NULL;
    gdk_window_set_cursor(w->window, c);
    if (c) gdk_cursor_unref(c);
    gtk_widget_set_tooltip_text(w, ahora ? _("Clic: las manchas o la corona") : NULL);
    return FALSE;
}

static void al_boton(GtkButton *b, gpointer iono) { clima_actualizar(); if (iono) mapas_actualizar(); }

static void al_solo(GtkToggleButton *b, gpointer nada)
{
    if (P.sinc) return;
    P.sinc = 1;
    P.a->aj.clima_solo = gtk_toggle_button_get_active(b);
    for (int k = 0; k < N_CLIMA; k++) gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(P.solo[k]), P.a->aj.clima_solo);
    P.sinc = 0;
    ajustes_guardar(&P.a->aj);
    if (P.a->aj.clima_solo && (double)time(NULL) - P.bajado > CADA) clima_actualizar();
}

/* Cada minuto: las edades cambian, y puede tocar bajar de nuevo. */
static gboolean cada_minuto(gpointer nada)
{
    if (P.a->aj.clima_solo && !P.pendientes && (double)time(NULL) - P.bajado >= CADA) clima_actualizar();
    else if (!P.pendientes) poner_estado(NULL);
    mapas_minuto(P.a->aj.clima_solo);
    clima_redibujar();
    return TRUE;
}


static gboolean al_empezar(gpointer nada) { if (P.a->aj.clima_solo) clima_actualizar(); return FALSE; }

/* Lo último que se bajó: se ve aunque no haya conexión. */
void clima_empezar(App *a)
{
    P.a = a;
    clima_iniciar(&P.c);
    solar_iniciar(&P.s);
    leer_guardado();
    g_timeout_add_seconds(60, cada_minuto, NULL);
    g_idle_add(al_empezar, NULL);
}

GtkWidget *clima_crear(int cual)
{
    GtkWidget *v = gtk_vbox_new(FALSE, 0), *h = gtk_hbox_new(FALSE, 8), *s = gtk_scrolled_window_new(NULL, NULL);
    gtk_container_set_border_width(GTK_CONTAINER(h), 6);
    GtkWidget *b = P.boton[cual] = gtk_button_new_with_mnemonic(_("_Actualizar")), *t = P.solo[cual] = gtk_check_button_new_with_mnemonic(_("_Solo, cada 10 minutos"));
    gtk_widget_set_tooltip_text(b, _("Bajar los datos de NOAA ahora (R)"));
    g_signal_connect(b, "clicked", G_CALLBACK(al_boton), GINT_TO_POINTER(cual == CLIMA_IONO));
    gtk_widget_set_tooltip_text(t, _("Mientras el programa esté abierto"));
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(t), P.a->aj.clima_solo);
    g_signal_connect(t, "toggled", G_CALLBACK(al_solo), NULL);
    GtkWidget *l = P.estado[cual] = gtk_label_new("");
    gtk_misc_set_alignment(GTK_MISC(l), 0, 0.5);
    gtk_label_set_ellipsize(GTK_LABEL(l), PANGO_ELLIPSIZE_END);
    gtk_box_pack_start(GTK_BOX(h), b, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(h), t, FALSE, FALSE, 0);
    if (cual == CLIMA_SOLAR) {
        GtkWidget *c = gtk_combo_box_new_text();
        for (int k = 0; k < N_SOL; k++) gtk_combo_box_append_text(GTK_COMBO_BOX(c), solar_nombre(k));
        gtk_combo_box_set_active(GTK_COMBO_BOX(c), P.grafico);
        gtk_widget_set_tooltip_text(c, _("Qué muestra el gráfico"));
        g_signal_connect(c, "changed", G_CALLBACK(al_grafico), NULL);
        gtk_box_pack_start(GTK_BOX(h), c, FALSE, FALSE, 0);
    }
    GtkWidget *w = P.area[cual] = gtk_drawing_area_new();
    if (cual == CLIMA_IONO) mapas_poner(P.a, h, w);
    gtk_box_pack_start(GTK_BOX(h), l, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(v), h, FALSE, FALSE, 0);
    gtk_widget_set_size_request(w, cual == CLIMA_SOLAR ? 800 : 640, 490);
    g_signal_connect(w, "expose-event", G_CALLBACK(al_dibujar), GINT_TO_POINTER(cual));
    if (cual == CLIMA_SOLAR) {
        gtk_widget_add_events(w, GDK_BUTTON_PRESS_MASK | GDK_POINTER_MOTION_MASK);
        g_signal_connect(w, "button-press-event", G_CALLBACK(al_clic), NULL);
        g_signal_connect(w, "motion-notify-event", G_CALLBACK(al_mover), NULL);
    }
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(s), GTK_POLICY_AUTOMATIC, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_add_with_viewport(GTK_SCROLLED_WINDOW(s), w);
    gtk_viewport_set_shadow_type(GTK_VIEWPORT(gtk_bin_get_child(GTK_BIN(s))), GTK_SHADOW_NONE);
    gtk_box_pack_start(GTK_BOX(v), s, TRUE, TRUE, 0);
    poner_estado(NULL);
    return v;
}
