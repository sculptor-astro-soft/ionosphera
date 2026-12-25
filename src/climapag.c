/* Ionosphera — las pestañas «Actividad solar», «Geomagnética» e «Ionosfera»: lo que pasa en el Sol y qué le hace a la
 * onda corta. Comparten los datos y la bajada.
 *
 * Los datos son de NOAA SWPC (dominio público) y se bajan solo si el usuario lo pide. Lo último queda guardado, y cada
 * dato dice de cuándo es: sin conexión se ve igual, pero nunca pasa por actual.
 * Copyright (C) 2026 Santiago Roland, Sculptor Astro Soft. GPL v3 o posterior. */
#include "app.h"
#include "climapag.h"
#include "i18n.h"
#include "red.h"
#include "../core/clima.h"
#include "../core/geo.h"

#include <math.h>
#include <string.h>
#include <time.h>
#include "../core/sas_compat.h"

#define SWPC "https://services.swpc.noaa.gov/"
#define CADA 600                      /* s, entre actualizaciones automáticas */

static const struct { const char *ruta, *archivo; int (*leer)(Clima *, const JVal *); } FUENTES[] = {
    { "products/noaa-scales.json", "escalas.json", clima_leer_escalas },
    { "json/goes/primary/xrays-1-day.json", "rayos.json", clima_leer_rayos },
    { "products/noaa-planetary-k-index-forecast.json", "kp.json", clima_leer_kp },
    { "products/summary/solar-wind-speed.json", "velocidad.json", clima_leer_velocidad },
    { "products/summary/solar-wind-mag-field.json", "campo.json", clima_leer_campo },
    { "products/summary/10cm-flux.json", "flujo.json", clima_leer_flujo },
};
#define N_FUENTES ((int)G_N_ELEMENTS(FUENTES))

static struct {
    App       *a;
    Clima      c;
    GtkWidget *area[N_CLIMA], *estado[N_CLIMA], *boton[N_CLIMA], *solo[N_CLIMA];
    int        sinc;                  /* se está copiando la tilde de una pestaña a las otras */
    GPtrArray *costa;                 /* de GArray de puntos (lon, lat) */
    int        pendientes, fallas;
    double     bajado;                /* cuándo terminó la última bajada buena; 0 si nunca */
} P;

static char *ruta(int k)
{
    char base[700];
    return g_build_filename(sas_user_cache_dir(base, sizeof base), "ionosphera", "noaa", FUENTES[k].archivo, NULL);
}

static int leer(int k, const char *r)
{
    JVal *j = json_load(r);
    int ok = j && FUENTES[k].leer(&P.c, j);
    if (j) json_free(j);
    return ok;
}

/* ---- tiempos ---- */

static char *hace(double t)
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

/* ---- dibujo ---- */

typedef struct { cairo_t *cr; int noche; GtkWidget *w; } D;

static void color(D *d, double r, double g, double b)
{
    if (d->noche) cairo_set_source_rgb(d->cr, 0.25 + 0.65 * (0.5 * r + 0.3 * g + 0.2 * b), 0, 0);
    else cairo_set_source_rgb(d->cr, r, g, b);
}

/* 0 papel, 1 tinta: de noche se invierte solo. */
static void tinta(D *d, double fuerza)
{
    if (d->noche) cairo_set_source_rgb(d->cr, 0.1 + 0.75 * fuerza, 0, 0);
    else cairo_set_source_rgb(d->cr, 1 - 0.92 * fuerza, 1 - 0.92 * fuerza, 1 - 0.88 * fuerza);
}

/* alin: 0 izquierda, 1 centro, 2 derecha. y es el medio. Devuelve el ancho. */
static double texto(D *d, const char *t, double x, double y, int tam, int alin, gboolean negrita)
{
    PangoLayout *l = gtk_widget_create_pango_layout(d->w, t);
    PangoFontDescription *f = pango_font_description_copy(pango_context_get_font_description(gtk_widget_get_pango_context(d->w)));
    int w, h;
    pango_font_description_set_absolute_size(f, tam * PANGO_SCALE);
    if (negrita) pango_font_description_set_weight(f, PANGO_WEIGHT_BOLD);
    pango_layout_set_font_description(l, f);
    pango_layout_get_pixel_size(l, &w, &h);
    cairo_move_to(d->cr, floor(alin == 1 ? x - w / 2.0 : alin == 2 ? x - w : x), floor(y - h / 2.0));
    pango_cairo_show_layout(d->cr, l);
    pango_font_description_free(f);
    g_object_unref(l);
    return w;
}

static double parrafo(D *d, const char *t, double x, double y, double ancho, int tam)
{
    PangoLayout *l = gtk_widget_create_pango_layout(d->w, t);
    PangoFontDescription *f = pango_font_description_copy(pango_context_get_font_description(gtk_widget_get_pango_context(d->w)));
    int w, h;
    pango_font_description_set_absolute_size(f, tam * PANGO_SCALE);
    pango_layout_set_font_description(l, f);
    pango_layout_set_width(l, (int)(ancho * PANGO_SCALE));
    pango_layout_get_pixel_size(l, &w, &h);
    cairo_move_to(d->cr, x, y);
    pango_cairo_show_layout(d->cr, l);
    pango_font_description_free(f);
    g_object_unref(l);
    return h;
}

/* De 0 (nada) a 5: el color acompaña al número, que siempre está escrito. */
static void color_nivel(D *d, int n)
{
    static const double C[6][3] = { { 0.80, 0.90, 0.80 }, { 0.98, 0.93, 0.62 }, { 0.99, 0.82, 0.45 }, { 0.97, 0.63, 0.36 }, { 0.90, 0.40, 0.32 }, { 0.72, 0.16, 0.20 } };
    if (d->noche) cairo_set_source_rgb(d->cr, n < 0 ? 0.08 : 0.10 + 0.09 * n, 0, 0);
    else if (n < 0) cairo_set_source_rgb(d->cr, 0.92, 0.92, 0.91);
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
    if (!esta_viejo && nivel >= 5 && !d->noche) cairo_set_source_rgb(d->cr, 1, 1, 1); else tinta(d, 0.95);
    texto(d, titulo, x + w / 2, y + 12, 11, 1, FALSE);
    texto(d, valor, x + w / 2, y + h / 2 + 1, 20, 1, TRUE);
    texto(d, abajo, x + w / 2, y + h - 11, 10, 1, FALSE);
}

static void tarjeta_escala(D *d, double x, double y, double w, double h, char letra, int n, double t, const char *titulo)
{
    char v[8];
    int v_ = viejo(t, 3 * 3600);
    if (n < 0) strcpy(v, "—"); else if (!n) g_snprintf(v, sizeof v, "%c0", letra); else g_snprintf(v, sizeof v, "%c%d", letra, n);
    char *ha = hace(t);
    tarjeta(d, x, y, w, h, n, titulo, v, ha, v_);
    g_free(ha);
}

static void tarjeta_medida(D *d, double x, double y, double w, double h, const char *titulo, const char *forma, const Medida *m, int nivel, double limite)
{
    char *v = isfinite(m->v) ? g_strdup_printf(forma, m->v) : g_strdup("—"), *ha = hace(m->t);
    tarjeta(d, x, y, w, h, nivel, titulo, v, *ha ? ha : _("sin dato"), viejo(m->t, limite));
    g_free(v);
    g_free(ha);
}

static void marco(D *d, double x, double y, double w, double h, const char *titulo)
{
    tinta(d, 0.95);
    texto(d, titulo, x, y - 11, 12, 0, TRUE);
    cairo_rectangle(d->cr, x + 0.5, y + 0.5, w, h);
    tinta(d, 0.4);
    cairo_set_line_width(d->cr, 1);
    cairo_stroke(d->cr);
}

/* Los rayos X de las últimas 24 horas, con las clases de las fulguraciones. */
static void grafico_rayos(D *d, double x, double y, double w, double h)
{
    static const char *CL[] = { "A", "B", "C", "M", "X" };
    marco(d, x, y, w, h, _("Rayos X del Sol, 24 horas (UTC)"));
    double t1 = (double)time(NULL), t0 = t1 - 86400;
    if (P.c.n_rayos && viejo(P.c.rayos[P.c.n_rayos - 1].t, 7200)) { t1 = P.c.rayos[P.c.n_rayos - 1].t; t0 = t1 - 86400; }
#define YR(v) (y + h - (log10(v) + 8) / 5.3 * h)
    for (int k = 0; k < 5; k++) {
        double yy = floor(YR(pow(10, k - 8))) + 0.5;
        tinta(d, 0.18);
        if (k) { cairo_move_to(d->cr, x, yy); cairo_line_to(d->cr, x + w, yy); cairo_stroke(d->cr); }
        tinta(d, 0.7);
        texto(d, CL[k], x - 10, k == 4 ? (yy + y) / 2 : YR(pow(10, k - 7.5)), 11, 1, FALSE);
    }
    for (double t = ceil(t0 / 21600) * 21600; t < t1; t += 21600) {
        char b[16];
        double xx = floor(x + (t - t0) / 86400 * w) + 0.5;
        tinta(d, 0.18);
        cairo_move_to(d->cr, xx, y); cairo_line_to(d->cr, xx, y + h); cairo_stroke(d->cr);
        fecha(t, "%H:%M", b, sizeof b);
        tinta(d, 0.7);
        texto(d, b, CLAMP(xx, x + 14, x + w - 14), y + h + 9, 10, 1, FALSE);
    }
    cairo_save(d->cr);
    cairo_rectangle(d->cr, x, y, w, h);
    cairo_clip(d->cr);
    int lapiz = 0;
    double antes = 0;
    for (int k = 0; k < P.c.n_rayos; k++) {
        const Medida *m = &P.c.rayos[k];
        if (!isfinite(m->v) || m->t < t0) { lapiz = 0; continue; }
        double xx = x + (m->t - t0) / 86400 * w, yy = YR(m->v);
        if (lapiz && m->t - antes < 900) cairo_line_to(d->cr, xx, yy); else cairo_move_to(d->cr, xx, yy);
        lapiz = 1;
        antes = m->t;
    }
    color(d, 0.80, 0.20, 0.10);
    cairo_set_line_width(d->cr, 1.5);
    cairo_set_line_join(d->cr, CAIRO_LINE_JOIN_ROUND);
    cairo_stroke(d->cr);
    cairo_restore(d->cr);
    if (!P.c.n_rayos) { tinta(d, 0.5); texto(d, _("sin dato"), x + w / 2, y + h / 2, 12, 1, FALSE); }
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
        if (g || d->noche) color_nivel(d, g + (d->noche ? 2 : 0) > 5 ? 5 : g + (d->noche ? 2 : 0)); else color(d, 0.55, 0.72, 0.58);
        cairo_fill(d->cr);
        if (q->pronostico) {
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

static void leer_costa(void)
{
    char *r = g_build_filename(dir_datos(), "map", "world.txt", NULL), *t = NULL;
    P.costa = g_ptr_array_new();
    if (g_file_get_contents(r, &t, NULL, NULL)) {
        char **l = g_strsplit(t, "\n", -1);
        for (int i = 0; l[i]; i++) {
            if (strncmp(l[i], "L ", 2)) continue;
            char **q = g_strsplit(l[i] + 2, " ", -1);
            GArray *a = g_array_new(FALSE, FALSE, 2 * sizeof(double));
            for (int k = 0; q[k]; k++) {
                char *fin;
                double c[2] = { g_ascii_strtod(q[k], &fin), 0 };
                if (*fin != ',') continue;
                c[1] = g_ascii_strtod(fin + 1, NULL);
                g_array_append_vals(a, c, 1);
            }
            g_ptr_array_add(P.costa, a);
            g_strfreev(q);
        }
        g_strfreev(l);
    }
    g_free(t);
    g_free(r);
}

/* La frecuencia que pierde 1 dB, en cada lugar del mundo. */
static void mapa_absorcion(D *d, double x, double y, double w, double h, double f)
{
    static const double PASO[] = { 0, 3, 7, 10, 14, 21, 28 };
    double ahora = (double)time(NULL), celda = 2.5, la0, lo0;
    geo_subsolar(ahora, &la0, &lo0);
#define MX(lon) (x + ((lon) + 180) / 360 * w)
#define MY(lat) (y + (90 - (lat)) / 180 * h)
    for (double la = -90; la < 90; la += celda)
        for (double lo = -180; lo < 180; lo += celda) {
            double al = 90 - geo_distancia(la + celda / 2, lo + celda / 2, la0, lo0) / RADIO_TIERRA * 57.29577951, v = haf(f, al);
            int n = 0;
            while (n < 6 && v >= PASO[n + 1]) n++;
            if (d->noche) cairo_set_source_rgb(d->cr, al <= 0 ? 0.03 : 0.10 + 0.10 * n, 0, 0);
            else if (al <= 0) cairo_set_source_rgb(d->cr, 0.78, 0.81, 0.87);
            else cairo_set_source_rgb(d->cr, 0.98 - 0.02 * n, 0.97 - 0.11 * n, 0.90 - 0.13 * n);
            double x0 = floor(MX(lo)), x1 = floor(MX(lo + celda)), y0 = floor(MY(la + celda)), y1 = floor(MY(la));
            cairo_rectangle(d->cr, x0, y0, x1 - x0, y1 - y0);
            cairo_fill(d->cr);
        }
    tinta(d, 0.65);
    cairo_set_line_width(d->cr, 0.8);
    for (guint i = 0; i < P.costa->len; i++) {
        const GArray *a = g_ptr_array_index(P.costa, i);
        const double (*c)[2] = (const double (*)[2])(const void *)a->data;
        for (guint k = 0; k < a->len; k++) if (k) cairo_line_to(d->cr, MX(c[k][0]), MY(c[k][1])); else cairo_move_to(d->cr, MX(c[k][0]), MY(c[k][1]));
        cairo_stroke(d->cr);
    }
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
        texto(d, e->nombre, ex > x + w - 90 ? ex - 7 : ex + 7, ey, 11, ex > x + w - 90 ? 2 : 0, TRUE);
    }
    double lx = x;                                   /* la leyenda */
    for (int n = 0; n < 7; n++) {
        char b[24];
        if (n == 6) g_snprintf(b, sizeof b, "> %.0f MHz", PASO[6]); else g_snprintf(b, sizeof b, "%.0f–%.0f", PASO[n], PASO[n + 1]);
        cairo_rectangle(d->cr, lx + 0.5, y + h + 8.5, 13, 11);
        if (d->noche) cairo_set_source_rgb(d->cr, 0.10 + 0.10 * n, 0, 0); else cairo_set_source_rgb(d->cr, 0.98 - 0.02 * n, 0.97 - 0.11 * n, 0.90 - 0.13 * n);
        cairo_fill_preserve(d->cr);
        tinta(d, 0.4);
        cairo_stroke(d->cr);
        tinta(d, 0.75);
        lx += 18 + texto(d, b, lx + 18, y + h + 14, 11, 0, FALSE) + 12;
    }
}

static void pagina_ionosfera(D *d, double an, double al)
{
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

/* que: 0, radio y radiación; 1, geomagnético */
static void pronostico(D *d, double x, double y, double w, int que)
{
    const char *cab[] = { _("R1–R2"), _("R3 o más"), _("S1 o más") };
    tinta(d, 0.95);
    texto(d, _("Pronóstico de NOAA, tres días"), x, y, 12, 0, TRUE);
    tinta(d, 0.6);
    if (que) texto(d, _("Lo más alto del día"), x + 150, y + 21, 11, 1, FALSE);
    else for (int k = 0; k < 3; k++) texto(d, cab[k], x + 110 + 95 * k, y + 21, 11, 1, FALSE);
    for (int k = 0; k < 3; k++) {
        const Escalas *e = &P.c.dia[k];
        double yy = y + 41 + 20 * k;
        char b[24];
        tinta(d, e->hay ? 0.9 : 0.4);
        if (!e->hay) { texto(d, "—", x, yy, 12, 0, FALSE); continue; }
        fecha(e->t, "%d/%m", b, sizeof b);
        texto(d, b, x, yy, 12, 0, FALSE);
        if (que) {
            if (e->g < 0) strcpy(b, "—"); else if (!e->g) g_strlcpy(b, _("sin tormenta"), sizeof b); else g_snprintf(b, sizeof b, "G%d", e->g);
            texto(d, b, x + 150, yy, 12, 1, e->g > 0);
            continue;
        }
        const int v[] = { e->p_r12, e->p_r3, e->p_s1 };
        for (int j = 0; j < 3; j++) {
            if (v[j] < 0) strcpy(b, "—"); else g_snprintf(b, sizeof b, "%d %%", v[j]);
            texto(d, b, x + 110 + 95 * j, yy, 12, 1, FALSE);
        }
    }
    tinta(d, 0.6);
    parrafo(d, que ? _("Fechas en UTC.") : _("Probabilidad de cada día, en UTC. R: apagones de radio. S: tormenta de radiación, que corta la onda corta en los polos."), x, y + 98, w, 11);
}

static void pagina_solar(D *d, double an, double al)
{
    double t, f = flujo_ahora(&t), m = 14, g = 10, tw = (an - 2 * m - 3 * g) / 4;
    char cl[16], *ha = hace(t);
    const Escalas *e = &P.c.ahora;
    tarjeta(d, m, 10, tw, 66, isfinite(f) ? nivel_r(f) : -1, _("Rayos X, ahora"), clase_rayos(f, cl, sizeof cl), *ha ? ha : _("sin dato"), viejo(t, 1800));
    tarjeta_escala(d, m + (tw + g), 10, tw, 66, 'R', e->hay ? e->r : -1, e->hay ? e->t : NAN, _("Apagón de radio"));
    tarjeta_escala(d, m + 2 * (tw + g), 10, tw, 66, 'S', e->hay ? e->s : -1, e->hay ? e->t : NAN, _("Tormenta de radiación"));
    tarjeta_medida(d, m + 3 * (tw + g), 10, tw, 66, _("Flujo solar, 10,7 cm"), "%.0f", &P.c.flujo, -1, 2 * 86400);
    g_free(ha);
    double h = CLAMP(al - 300, 150, 360), y = 112 + h + 30;
    grafico_rayos(d, m + 20, 112, an - 2 * m - 20, h);
    tinta(d, 0.95);
    texto(d, _("Qué quiere decir"), m, y + 12, 12, 0, TRUE);
    tinta(d, 0.85);
    double w = an / 2 - m - 16, q = parrafo(d, viejo(t, 1800) ? _("No hay un dato reciente de rayos X.") : efecto_r(nivel_r(f)), m, y + 26, w, 12);
    parrafo(d, _("Una fulguración llega a la Tierra en 8 minutos y afecta solo al lado de día. Cuanto más alto el flujo de 10,7 cm, mejor suelen andar las bandas altas."), m, y + 34 + q, w, 11);
    pronostico(d, an / 2 + 6, y + 12, an / 2 - m - 6, 0);
}

static void pagina_geo(D *d, double an, double al)
{
    double m = 14, g = 10, tw = (an - 2 * m - 4 * g) / 5;
    const Escalas *e = &P.c.ahora;
    Medida kp = { NAN, NAN };
    for (int k = 0; k < P.c.n_kp; k++) if (!P.c.kp[k].pronostico) { kp.t = MIN(P.c.kp[k].t + 10800, (double)time(NULL)); kp.v = P.c.kp[k].kp; }   /* el final del tramo */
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
    D d = { gdk_cairo_create(w->window), P.a->aj.nocturna, w };
    gdk_cairo_region(d.cr, e->region);
    cairo_clip(d.cr);
    if (d.noche) cairo_set_source_rgb(d.cr, 0.03, 0, 0); else cairo_set_source_rgb(d.cr, 1, 1, 1);
    cairo_paint(d.cr);
    PAG[GPOINTER_TO_INT(cual)](&d, w->allocation.width, w->allocation.height);
    cairo_destroy(d.cr);
    return TRUE;
}

/* ---- la bajada ---- */

void clima_redibujar(void) { for (int k = 0; k < N_CLIMA; k++) if (P.area[k]) gtk_widget_queue_draw(P.area[k]); }

static void poner_estado(const char *extra)
{
    char *ha = hace(P.bajado), *t = P.bajado > 0 ? g_strdup_printf(_("Datos de NOAA SWPC, bajados %s."), ha)
             : g_strdup(_("Los datos son de NOAA. Se baja solo lo que ves acá: tu ubicación y tu indicativo no se mandan."));
    char *m = extra ? g_strdup_printf("%s %s", extra, t) : g_strdup(t);
    for (int k = 0; k < N_CLIMA; k++) if (P.estado[k]) gtk_label_set_text(GTK_LABEL(P.estado[k]), m);
    g_free(ha); g_free(t); g_free(m);
}

static int sirve(const char *r, gpointer k) { return leer(GPOINTER_TO_INT(k), r); }

static void al_bajar(int ok, gpointer k)
{
    if (!ok) P.fallas++;
    clima_redibujar();
    if (--P.pendientes > 0) return;
    for (int k_ = 0; k_ < N_CLIMA; k_++) gtk_widget_set_sensitive(P.boton[k_], TRUE);
    if (P.fallas < N_FUENTES) P.bajado = (double)time(NULL);
    poner_estado(P.fallas == N_FUENTES ? _("No se pudo bajar nada: ¿hay conexión?") : P.fallas ? _("Faltó una parte.") : NULL);
}

void clima_actualizar(void)
{
    if (P.pendientes) return;
    if (!red_hay_programa()) { poner_estado(_("Hace falta curl o wget.")); return; }
    P.pendientes = N_FUENTES;
    P.fallas = 0;
    for (int k = 0; k < N_CLIMA; k++) {
        gtk_widget_set_sensitive(P.boton[k], FALSE);
        gtk_label_set_text(GTK_LABEL(P.estado[k]), _("Bajando los datos de NOAA…"));
    }
    const char *base = g_getenv("IONO_SWPC");           /* para las pruebas: otro servidor */
    for (int k = 0; k < N_FUENTES; k++) {
        char *u = g_strconcat(base && *base ? base : SWPC, FUENTES[k].ruta, NULL), *r = ruta(k);
        red_bajar(u, r, sirve, al_bajar, GINT_TO_POINTER(k));
        g_free(u);
        g_free(r);
    }
}

static void al_boton(GtkButton *b, gpointer nada) { clima_actualizar(); }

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
    clima_redibujar();
    return TRUE;
}


static gboolean al_empezar(gpointer nada) { if (P.a->aj.clima_solo) clima_actualizar(); return FALSE; }

/* Lo último que se bajó: se ve aunque no haya conexión. */
void clima_empezar(App *a)
{
    P.a = a;
    clima_iniciar(&P.c);
    leer_costa();
    for (int k = 0; k < N_FUENTES; k++) {
        char *r = ruta(k);
        struct stat st;
        if (leer(k, r) && stat(r, &st) == 0 && (double)st.st_mtime > P.bajado) P.bajado = (double)st.st_mtime;
        g_free(r);
    }
    g_timeout_add_seconds(60, cada_minuto, NULL);
    g_idle_add(al_empezar, NULL);
}

GtkWidget *clima_crear(int cual)
{
    GtkWidget *v = gtk_vbox_new(FALSE, 0), *h = gtk_hbox_new(FALSE, 8), *s = gtk_scrolled_window_new(NULL, NULL);
    gtk_container_set_border_width(GTK_CONTAINER(h), 6);
    GtkWidget *b = P.boton[cual] = gtk_button_new_with_mnemonic(_("_Actualizar")), *t = P.solo[cual] = gtk_check_button_new_with_mnemonic(_("_Solo, cada 10 minutos"));
    gtk_widget_set_tooltip_text(b, _("Bajar los datos de NOAA ahora (R)"));
    g_signal_connect(b, "clicked", G_CALLBACK(al_boton), NULL);
    gtk_widget_set_tooltip_text(t, _("Mientras el programa esté abierto"));
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(t), P.a->aj.clima_solo);
    g_signal_connect(t, "toggled", G_CALLBACK(al_solo), NULL);
    GtkWidget *l = P.estado[cual] = gtk_label_new("");
    gtk_misc_set_alignment(GTK_MISC(l), 0, 0.5);
    gtk_label_set_ellipsize(GTK_LABEL(l), PANGO_ELLIPSIZE_END);
    gtk_box_pack_start(GTK_BOX(h), b, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(h), t, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(h), l, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(v), h, FALSE, FALSE, 0);
    GtkWidget *w = P.area[cual] = gtk_drawing_area_new();
    gtk_widget_set_size_request(w, 640, 470);
    g_signal_connect(w, "expose-event", G_CALLBACK(al_dibujar), GINT_TO_POINTER(cual));
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(s), GTK_POLICY_AUTOMATIC, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_add_with_viewport(GTK_SCROLLED_WINDOW(s), w);
    gtk_viewport_set_shadow_type(GTK_VIEWPORT(gtk_bin_get_child(GTK_BIN(s))), GTK_SHADOW_NONE);
    gtk_box_pack_start(GTK_BOX(v), s, TRUE, TRUE, 0);
    poner_estado(NULL);
    return v;
}
