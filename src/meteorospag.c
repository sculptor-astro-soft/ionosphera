/* Ionosphera — la pestaña «Meteoros»: las lluvias, a qué horas conviene escuchar los reflejos de un transmisor lejano y hacia dónde
 * apuntar, y un contador a mano.
 *
 * El conteo queda en ~/.local/share/ionosphera/meteoros.csv, un renglón por hecho, y los transmisores agregados en transmisores.csv.
 * No se manda a ningún lado. Los días son los de UTC.
 * Copyright (C) 2026 Santiago Roland, Sculptor Astro Soft. GPL v3 o posterior. */
#include "meteorospag.h"
#include "i18n.h"
#include "noticiaspag.h"
#include "buscarfm.h"
#include "../core/geo.h"
#include "../core/meteoros.h"

#include <gdk/gdkkeysyms.h>
#include <glib/gstdio.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "../core/sas_compat.h"

#define DIA 86400.0
#define PASOS 96                        /* cada 15 minutos */

enum { L_NOMBRE, L_MAXIMO, L_THZ, L_KMS, L_ALTURA, L_CUAL, L_PESO, L_N };
enum { D_TEXTO, D_DIA, D_N };

typedef struct { char nombre[80]; Transmisor t; int propio; const char *nota; } Emisor;

static struct {
    App          *a;
    GArray       *tx;                   /* de Emisor */
    int           cual_tx, cual, llenando;
    double        t0;                   /* el comienzo del día que se ve */
    double        altura[PASOS + 1];
    Reflejo       r[PASOS + 1];
    double        mayor;                /* el índice más alto del día */
    int           mejor, sobre;         /* pasos; −1 si no hay */
    GString      *texto;                /* todo el conteo */
    DiaMeteoros  *dias;
    int           n_dias;
    int           contando;
    double        desde;
    int           cortos, largos;       /* de este conteo */
    char          ultimo;               /* 'c' o 'l', para deshacer; 0 si no hay */
    GtkListStore *ml, *md;
    GtkWidget    *lista, *dias_v, *borrar, *combo, *buscar, *quitar_tx, *info, *grafico, *cielo, *fecha, *ficha, *empezar, *corto, *largo, *deshacer, *cuenta, *tablero, *marco_t;
    Periodo       per[200];             /* el tablero: los próximos doce meses */
    int           n_per, filas, sobre_per;
    double        tab0, tab1;
} M = { .mejor = -1, .sobre = -1, .sobre_per = -1 };

/* Los nombres de core/meteoros.c, para traducir. */
static const char *const TRADUCIR[] G_GNUC_UNUSED = {
    N_("Cuadrántidas"), N_("γ-Úrsidas Menóridas"), N_("α-Centáuridas"), N_("Líridas"), N_("π-Púppidas"),
    N_("η-Acuáridas"), N_("η-Líridas"), N_("Ariétidas diurnas"), N_("Bootidas de junio"), N_("Pegásidas de julio"),
    N_("γ-Dracónidas de julio"), N_("α-Capricórnidas"), N_("δ-Acuáridas del Sur"), N_("η-Eridánidas"), N_("Perseidas"),
    N_("κ-Cígnidas"), N_("Aurígidas"), N_("ε-Perseidas de setiembre"), N_("Líncidas de setiembre"), N_("Sextántidas diurnas"),
    N_("Camelopardálidas de octubre"), N_("Dracónidas"), N_("ε-Gemínidas"), N_("Oriónidas"), N_("Leo Menóridas"),
    N_("Táuridas del Sur"), N_("Táuridas del Norte"), N_("Leónidas"), N_("α-Monocerótidas"), N_("Oriónidas de noviembre"),
    N_("Fenícidas"), N_("Andromédidas"), N_("Púppidas-Vélidas"), N_("Monocerótidas"), N_("σ-Hídridas"),
    N_("Gemínidas"), N_("Úrsidas"), N_("Coma Berenícidas"), N_("Píscidas de abril"), N_("ω-Cétidas del Norte"),
    N_("ω-Cétidas del Sur"), N_("Ariétidas de mayo del Sur"), N_("ζ-Perseidas"), N_("β-Táuridas"), N_("κ-Leónidas"),
    N_("Radar de meteoros de Santa Maria, Brasil"), N_("GRAVES, Francia"), N_("BRAMS, Bélgica") };

/* Los que trae el programa. Santa Maria: «Earth, Planets and Space» 72, 2020, doi 10.1186/s40623-020-01149-7; 12 kW de pico.
 * BRAMS: brams.aeronomie.be. GRAVES: el lugar, de Wikipedia; la potencia no es pública. */
static const Emisor DE_FABRICA[] = {
    { "Radar de meteoros de Santa Maria, Brasil", { -29.7, -53.7, 35.24, 12 }, 0, N_("Es un radar: transmite pulsos muy cortos. No está comprobado que se oiga.") },
    { "GRAVES, Francia", { 47.348, 5.5151, 143.05, 0 }, 0, N_("Es un radar de satélites, de onda continua, que apunta al sur. Su potencia no es pública.") },
    { "BRAMS, Bélgica", { 50.0972, 4.5847, 49.97, 0.12 }, 0, N_("Es una baliza hecha para contar meteoros, de onda continua.") } };

static const Estacion *lugar(void)
{
    const Estacion *e = ajustes_estacion(&M.a->aj);
    return e && isfinite(e->lat) && isfinite(e->lon) ? e : NULL;
}
static const Emisor *emisor(void) { return M.cual_tx >= 0 && M.cual_tx < (int)M.tx->len ? &g_array_index(M.tx, Emisor, M.cual_tx) : NULL; }
static double grado(double g) { return g >= 359.5 ? 0 : g; }

static char *archivo(const char *nombre)
{
    char base[700];
    return g_build_filename(sas_user_data_dir(base, sizeof base), "ionosphera", nombre, NULL);
}

static char *dia_mes(double t)
{
    time_t x = (time_t)t;
    struct tm m;
    gmtime_r(&x, &m);
    return g_strdup_printf("%d/%d", m.tm_mday, m.tm_mon + 1);
}
static void el_dia(double t, char d[9])
{
    time_t x = (time_t)t;
    struct tm m;
    gmtime_r(&x, &m);
    strftime(d, 9, "%Y%m%d", &m);
}
static double comienzo(double t) { return floor(t / DIA) * DIA; }
static int es_hoy(void) { return comienzo((double)time(NULL)) == M.t0; }

/* ---- los transmisores ---- */

static void leer_transmisores(void)
{
    char *p = archivo("transmisores.csv"), *s = NULL;
    M.tx = g_array_new(FALSE, TRUE, sizeof(Emisor));
    g_array_append_vals(M.tx, DE_FABRICA, G_N_ELEMENTS(DE_FABRICA));
    if (g_file_get_contents(p, &s, NULL, NULL)) {
        char **l = g_strsplit(s, "\n", -1);
        for (int k = 0; l[k]; k++) {
            char **c = g_strsplit(l[k], ";", -1);
            if (g_strv_length(c) >= 5 && g_utf8_validate(c[0], -1, NULL)) {
                Emisor e;
                memset(&e, 0, sizeof e);
                g_strlcpy(e.nombre, c[0], sizeof e.nombre);
                e.t.mhz = g_ascii_strtod(c[1], NULL);
                e.t.kw = g_ascii_strtod(c[2], NULL);
                e.t.lat = g_ascii_strtod(c[3], NULL);
                e.t.lon = g_ascii_strtod(c[4], NULL);
                e.propio = 1;
                if (*e.nombre && e.t.mhz >= 20 && e.t.mhz <= 500 && fabs(e.t.lat) <= 90 && fabs(e.t.lon) <= 180) g_array_append_val(M.tx, e);
            }
            g_strfreev(c);
        }
        g_strfreev(l);
        g_free(s);
    }
    g_free(p);
}

static int guardar_transmisores(void)
{
    char *p = archivo("transmisores.csv"), *d = g_path_get_dirname(p), n[4][G_ASCII_DTOSTR_BUF_SIZE];
    GString *s = g_string_new("nombre;MHz;kW;lat;lon\n");
    for (guint k = 0; k < M.tx->len; k++) {
        const Emisor *e = &g_array_index(M.tx, Emisor, k);
        if (!e->propio) continue;
        const double v[4] = { e->t.mhz, e->t.kw, e->t.lat, e->t.lon };
        for (int i = 0; i < 4; i++) g_ascii_formatd(n[i], sizeof n[i], "%.8g", v[i]);
        g_string_append_printf(s, "%s;%s;%s;%s;%s\n", e->nombre, n[0], n[1], n[2], n[3]);
    }
    g_mkdir_with_parents(d, 0700);
    int ok = g_file_set_contents(p, s->str, -1, NULL);
    g_string_free(s, TRUE);
    g_free(d);
    g_free(p);
    return ok;
}

static void llenar_transmisores(void)
{
    M.llenando++;
    gtk_list_store_clear(GTK_LIST_STORE(gtk_combo_box_get_model(GTK_COMBO_BOX(M.combo))));
    for (guint k = 0; k < M.tx->len; k++) {
        const Emisor *e = &g_array_index(M.tx, Emisor, k);
        char *s = g_strdup_printf("%s, %g MHz", e->propio ? e->nombre : _(e->nombre), e->t.mhz);
        gtk_combo_box_append_text(GTK_COMBO_BOX(M.combo), s);
        g_free(s);
    }
    gtk_combo_box_set_active(GTK_COMBO_BOX(M.combo), M.cual_tx);
    M.llenando--;
}

static void mostrar_transmisor(void)
{
    const Emisor *e = emisor();
    const Estacion *y = lugar();
    int lejos = 0;
    gtk_widget_set_sensitive(M.buscar, y && !M.contando);
    gtk_widget_set_sensitive(M.quitar_tx, e && e->propio && !M.contando);
    gtk_widget_set_sensitive(M.combo, !M.contando);
    if (!e) { gtk_label_set_text(GTK_LABEL(M.info), ""); return; }
    GString *s = g_string_new(NULL);
    if (y) {
        double km = geo_distancia(y->lat, y->lon, e->t.lat, e->t.lon);
        g_string_append_printf(s, _("A %.0f km, rumbo %.0f°."), km, grado(geo_rumbo(y->lat, y->lon, e->t.lat, e->t.lon)));
        if (km < 400) g_string_append_printf(s, " %s", _("Está cerca: puede oírse siempre, y tapar los meteoros."));
        else if ((lejos = !(M.mayor > 0) && km > 1900)) g_string_append_printf(s, " %s", _("Está demasiado lejos: a la altura de los meteoros, el horizonte no llega a los dos."));
    } else g_string_append(s, _("Falta el lugar de tu estación."));
    if (e->nota) { if (!lejos) g_string_append_printf(s, " %s", _(e->nota)); }
    else if (!(e->t.kw > 0)) g_string_append_printf(s, " %s", _("Sin potencia: el índice igual sirve para comparar horas."));
    gtk_label_set_text(GTK_LABEL(M.info), s->str);
    g_string_free(s, TRUE);
}

/* ---- las cuentas del día ---- */

static void calcular(void)
{
    const Estacion *e = lugar();
    const Emisor *x = emisor();
    const Lluvia *l = &LLUVIAS[M.cual];
    M.mayor = 0;
    M.mejor = -1;
    for (int k = 0; k <= PASOS; k++) {
        double t = M.t0 + k * DIA / PASOS, ar, dec;
        M.altura[k] = NAN;
        M.r[k].indice = 0;
        M.r[k].az = M.r[k].alt = NAN;
        if (!e) continue;
        lluvia_radiante(l, t, &ar, &dec);
        cielo_altura(ar, dec, t, e->lat, e->lon, &M.altura[k], NULL);
        if (!x) continue;
        M.r[k] = meteoros_reflejo(&x->t, e->lat, e->lon, ar, dec, l->kms, t);
        if (M.r[k].indice > M.mayor) { M.mayor = M.r[k].indice; M.mejor = k; }
    }
}

/* El paso que se describe: el que está bajo el puntero, ahora si es hoy, o el mejor. */
static int el_paso(void)
{
    if (M.sobre >= 0) return M.sobre;
    if (es_hoy()) return CLAMP((int)floor(((double)time(NULL) - M.t0) / DIA * PASOS + 0.5), 0, PASOS);
    return M.mejor;
}

static const DiaMeteoros *contado(void)
{
    char d[9];
    el_dia(M.t0, d);
    for (int k = 0; k < M.n_dias; k++) if (!strcmp(M.dias[k].dia, d)) return &M.dias[k];
    return NULL;
}

static char *hora(int paso)
{
    int m = paso * 1440 / PASOS;
    time_t x = (time_t)(M.t0 + m * 60);
    struct tm l;
    localtime_r(&x, &l);
    return g_strdup_printf(_("%02d:%02d UTC (%02d:%02d en esta PC)"), m / 60 % 24, m % 60, l.tm_hour, l.tm_min);
}

#define AZUL "#1A4DD9"
#define NARANJA "#C2560C"
#define ROJO "#C62828"

static void mostrar_ficha(void)
{
    const Lluvia *l = &LLUVIAS[M.cual];
    const Estacion *e = lugar();
    const Emisor *x = emisor();
    int k = el_paso();
    GString *g = g_string_new(NULL);
    char *t = g_markup_printf_escaped("<b>%s</b> (%s)", _(l->nombre), l->codigo);
    g_string_append(g, t);
    g_free(t);
#define R(...) do { t = g_markup_printf_escaped(__VA_ARGS__); g_string_append_c(g, '\n'); g_string_append(g, t); g_free(t); } while (0)
#define P(color, ...) do { char *z = g_strdup_printf(__VA_ARGS__); t = g_markup_printf_escaped("\n<span foreground='" color "'>●</span> %s", z); g_string_append(g, t); g_free(t); g_free(z); } while (0)
    R(_("Activa: %d/%d – %d/%d"), l->desde % 100, l->desde / 100, l->hasta % 100, l->hasta / 100);
    if (!lluvia_activa(l, M.t0 + DIA / 2)) R("%s", _("Ese día no está activa."));
    if (e && k >= 0) {
        double ar, dec, al, az, tt = M.t0 + k * DIA / PASOS;
        int nunca = 1;
        for (int i = 0; i <= PASOS; i++) if (M.altura[i] > 0) nunca = 0;
        char *h = hora(k);
        R("%s", h);
        g_free(h);
        lluvia_radiante(l, tt, &ar, &dec);
        cielo_altura(ar, dec, tt, e->lat, e->lon, &al, &az);
        if (al > 0) P(NARANJA, _("Radiante a %.0f° de altura, rumbo %.0f°"), al, grado(az)); else R("%s", nunca ? _("Desde tu lugar no sale en todo el día.") : _("El radiante está bajo el horizonte."));
        if (x) P(AZUL, _("Transmisor, rumbo %.0f°"), grado(geo_rumbo(e->lat, e->lon, x->t.lat, x->t.lon)));
        if (x && M.r[k].indice > 0) {
            P(ROJO, _("Apuntar al rumbo %.0f°, a %.0f° de altura"), grado(M.r[k].az), M.r[k].alt);
            R(_("Reflejos: %.0f %% de la mejor hora"), 100 * M.r[k].indice / M.mayor);
        } else if (x) R("%s", _("A esa hora no hay reflejos."));
    }
    if (M.mejor >= 0) { char *h = hora(M.mejor); R(_("Mejor hora: %s"), h); g_free(h); }
#undef P
#undef R
    gtk_label_set_markup(GTK_LABEL(M.ficha), g->str);
    g_string_free(g, TRUE);
    gtk_widget_queue_draw(M.grafico);
    gtk_widget_queue_draw(M.cielo);
    gtk_widget_queue_draw(M.tablero);
}

static void mostrar(void)
{
    time_t x = (time_t)M.t0;
    struct tm m;
    gmtime_r(&x, &m);
    char *t = g_strdup_printf("<b>%02d/%02d/%d</b>", m.tm_mday, m.tm_mon + 1, m.tm_year + 1900);
    gtk_label_set_markup(GTK_LABEL(M.fecha), t);
    g_free(t);
    calcular();
    mostrar_transmisor();
    mostrar_ficha();
}

/* ---- los dibujos ---- */

static void letra(cairo_t *cr, GtkWidget *w, const char *t, double x, double y, double ax, double ay)
{
    PangoLayout *l = gtk_widget_create_pango_layout(w, NULL);
    int an, al;
    char *s = g_markup_printf_escaped("<small>%s</small>", t);
    pango_layout_set_markup(l, s, -1);
    g_free(s);
    pango_layout_get_pixel_size(l, &an, &al);
    cairo_move_to(cr, floor(x - an * ax), floor(y - al * ay));
    pango_cairo_show_layout(cr, l);
    cairo_new_path(cr);
    g_object_unref(l);
}

#define IZQ 40
static double x_paso(double k) { return IZQ + k * (M.grafico->allocation.width - IZQ - 10.0) / PASOS; }

static void cuadro(cairo_t *cr, double y, double al, const char *titulo, const char *arriba, const char *abajo)
{
    GtkStyle *s = M.grafico->style;
    double x0 = x_paso(0), an = x_paso(PASOS) - x0;
    gdk_cairo_set_source_color(cr, &s->base[GTK_STATE_NORMAL]);
    cairo_rectangle(cr, x0, y, an, al);
    cairo_fill(cr);
    const Estacion *e = lugar();
    for (int k = 0; e && k < PASOS; k++) if (geo_altura_sol(M.t0 + (k + 0.5) * DIA / PASOS, e->lat, e->lon) < -0.833) {
        cairo_set_source_rgba(cr, 0.35, 0.42, 0.65, 0.22);                    /* de noche */
        cairo_rectangle(cr, x_paso(k), y, x_paso(k + 1) - x_paso(k), al);
        cairo_fill(cr);
    }
    cairo_set_line_width(cr, 1);
    for (int h = 0; h <= 24; h += 3) {
        double x = floor(x_paso(h * 4)) + 0.5;
        cairo_set_source_rgba(cr, 0.5, 0.5, 0.5, 0.3);
        cairo_move_to(cr, x, y);
        cairo_line_to(cr, x, y + al);
        cairo_stroke(cr);
    }
    cairo_set_source_rgba(cr, 0.5, 0.5, 0.5, 0.8);
    cairo_rectangle(cr, floor(x0) + 0.5, floor(y) + 0.5, floor(an), floor(al));
    cairo_stroke(cr);
    gdk_cairo_set_source_color(cr, &s->fg[GTK_STATE_NORMAL]);
    letra(cr, M.grafico, titulo, x0, y - 2, 0, 1);
    letra(cr, M.grafico, arriba, x0 - 4, y, 1, 0.3);
    letra(cr, M.grafico, abajo, x0 - 4, y + al, 1, 0.7);
}

static gboolean al_grafico(GtkWidget *w, GdkEventExpose *ev, gpointer nada)
{
    cairo_t *cr = gdk_cairo_create(w->window);
    double alto = w->allocation.height, al = floor((alto - 2 * 17 - 17) / 2), y1 = 17, y2 = 17 + al + 17;
    const DiaMeteoros *d = contado();
    int pico = 0;
    gdk_cairo_region(cr, ev->region);
    cairo_clip(cr);
    gdk_cairo_set_source_color(cr, &w->style->bg[GTK_STATE_NORMAL]);
    cairo_paint(cr);
    cuadro(cr, y1, al, _("Altura del radiante"), "90°", "0°");
    cuadro(cr, y2, al, d ? _("Reflejos esperados, y los contados en cada hora") : _("Reflejos esperados, sobre la mejor hora"), "100 %", "0");
    for (int h = 0; h <= 24; h += 3) {
        char b[8];
        g_snprintf(b, sizeof b, "%d", h);
        letra(cr, w, b, x_paso(h * 4), y2 + al + 1, 0.5, 0);
    }
    letra(cr, w, "UTC", IZQ - 6, y2 + al + 1, 1, 0);
    if (d) {
        for (int h = 0; h < 24; h++) pico = MAX(pico, d->cortos[h] + d->largos[h]);
        for (int h = 0; h < 24; h++) {
            int n = d->cortos[h] + d->largos[h];
            double x = x_paso(h * 4), an = x_paso(h * 4 + 4) - x, q = pico ? (al - 16) * n / pico : 0;
            if (!(d->segundos[h] > 0) && !n) continue;
            cairo_set_source_rgb(cr, 0.93, 0.74, 0.52);
            cairo_rectangle(cr, floor(x) + 2, y2 + al - q, floor(an) - 3, q);
            cairo_fill(cr);
            char b[12];
            g_snprintf(b, sizeof b, "%d", n);
            cairo_set_source_rgb(cr, 0.45, 0.20, 0.02);
            letra(cr, w, b, x + an / 2, y2 + al - q, 0.5, 1);
        }
    }
    cairo_save(cr);
    cairo_rectangle(cr, x_paso(0), y1, x_paso(PASOS) - x_paso(0), alto);
    cairo_clip(cr);
    cairo_set_line_width(cr, 2);
    for (int k = 0; k <= PASOS; k++) {                                       /* bajo el horizonte queda fuera del cuadro */
        double h = M.altura[k];
        if (!isfinite(h)) continue;
        if (h < 0 && (k == PASOS || M.altura[k + 1] < 0) && (!k || M.altura[k - 1] < 0)) { cairo_new_sub_path(cr); continue; }
        cairo_line_to(cr, x_paso(k), y1 + al * (1 - MAX(h, 0) / 90));
    }
    cairo_set_source_rgb(cr, 0.76, 0.34, 0.05);
    cairo_stroke(cr);
    if (M.mayor > 0) {
        for (int k = 0; k <= PASOS; k++) cairo_line_to(cr, x_paso(k), y2 + al * (1 - 0.96 * M.r[k].indice / M.mayor));
        cairo_set_source_rgb(cr, 0.10, 0.30, 0.85);
        cairo_stroke(cr);
    }
    cairo_restore(cr);
    if (es_hoy()) {
        double x = floor(x_paso(((double)time(NULL) - M.t0) / DIA * PASOS)) + 0.5;
        cairo_set_line_width(cr, 1);
        cairo_set_source_rgb(cr, 0.78, 0.16, 0.16);
        cairo_move_to(cr, x, y1); cairo_line_to(cr, x, y1 + al);
        cairo_move_to(cr, x, y2); cairo_line_to(cr, x, y2 + al);
        cairo_stroke(cr);
    }
    if (M.sobre >= 0) {
        double x = floor(x_paso(M.sobre)) + 0.5, r[] = { 3, 2 };
        cairo_set_line_width(cr, 1);
        cairo_set_dash(cr, r, 2, 0);
        gdk_cairo_set_source_color(cr, &w->style->text[GTK_STATE_NORMAL]);
        cairo_move_to(cr, x, y1); cairo_line_to(cr, x, y1 + al);
        cairo_move_to(cr, x, y2); cairo_line_to(cr, x, y2 + al);
        cairo_stroke(cr);
    }
    cairo_destroy(cr);
    return TRUE;
}

/* El cielo entero, con el cenit en el centro y el este a la derecha, como en los mapas. */
static void en_el_cielo(double cx, double cy, double r, double az, double alt, double *x, double *y)
{
    double q = r * (90 - MAX(alt, 0)) / 90;
    *x = cx + q * sin(az * G_PI / 180);
    *y = cy - q * cos(az * G_PI / 180);
}
static void bolita(cairo_t *cr, double x, double y, double r, double g, double b)
{
    cairo_arc(cr, x, y, 5, 0, 2 * G_PI);
    cairo_set_source_rgb(cr, r, g, b);
    cairo_fill_preserve(cr);
    cairo_set_source_rgb(cr, 1, 1, 1);
    cairo_set_line_width(cr, 1.2);
    cairo_stroke(cr);
}

static gboolean al_cielo(GtkWidget *w, GdkEventExpose *ev, gpointer nada)
{
    cairo_t *cr = gdk_cairo_create(w->window);
    double an = w->allocation.width, al = w->allocation.height, r = MIN(an, al) / 2 - 15, cx = an / 2, cy = al / 2, x, y;
    const Estacion *e = lugar();
    const Emisor *t = emisor();
    int k = el_paso();
    gdk_cairo_region(cr, ev->region);
    cairo_clip(cr);
    gdk_cairo_set_source_color(cr, &w->style->bg[GTK_STATE_NORMAL]);
    cairo_paint(cr);
    if (r < 20) { cairo_destroy(cr); return TRUE; }
    cairo_arc(cr, cx, cy, r, 0, 2 * G_PI);
    gdk_cairo_set_source_color(cr, &w->style->base[GTK_STATE_NORMAL]);
    cairo_fill(cr);
    cairo_set_line_width(cr, 1);
    for (int h = 0; h < 90; h += 30) {
        cairo_arc(cr, cx, cy, r * (90 - h) / 90, 0, 2 * G_PI);
        cairo_set_source_rgba(cr, 0.5, 0.5, 0.5, h ? 0.35 : 0.9);
        cairo_stroke(cr);
    }
    cairo_set_source_rgba(cr, 0.5, 0.5, 0.5, 0.35);
    cairo_move_to(cr, cx - r, cy); cairo_line_to(cr, cx + r, cy);
    cairo_move_to(cr, cx, cy - r); cairo_line_to(cr, cx, cy + r);
    cairo_stroke(cr);
    gdk_cairo_set_source_color(cr, &w->style->fg[GTK_STATE_NORMAL]);
    letra(cr, w, _("N"), cx, cy - r - 1, 0.5, 1);
    letra(cr, w, _("S"), cx, cy + r + 1, 0.5, 0);
    letra(cr, w, _("E"), cx + r + 3, cy, 0, 0.5);
    letra(cr, w, _("O"), cx - r - 3, cy, 1, 0.5);
    if (e && t) {
        en_el_cielo(cx, cy, r, geo_rumbo(e->lat, e->lon, t->t.lat, t->t.lon), 0, &x, &y);
        cairo_move_to(cr, cx, cy);
        cairo_line_to(cr, x, y);
        cairo_set_source_rgb(cr, 0.10, 0.30, 0.85);
        cairo_set_line_width(cr, 1.5);
        cairo_stroke(cr);
        bolita(cr, x, y, 0.10, 0.30, 0.85);
    }
    if (e && k >= 0) {
        double ar, dec, h, az, tt = M.t0 + k * DIA / PASOS;
        lluvia_radiante(&LLUVIAS[M.cual], tt, &ar, &dec);
        cielo_altura(ar, dec, tt, e->lat, e->lon, &h, &az);
        if (h > 0) { en_el_cielo(cx, cy, r, az, h, &x, &y); bolita(cr, x, y, 0.76, 0.34, 0.05); }
        if (t && M.r[k].indice > 0) { en_el_cielo(cx, cy, r, M.r[k].az, M.r[k].alt, &x, &y); bolita(cr, x, y, 0.78, 0.16, 0.16); }
    }
    cairo_destroy(cr);
    return TRUE;
}

static void poner_sobre(int k) { if (k != M.sobre) { M.sobre = k; mostrar_ficha(); } }
static gboolean al_mover(GtkWidget *w, GdkEventMotion *ev, gpointer nada)
{
    double k = (ev->x - x_paso(0)) / (x_paso(1) - x_paso(0));
    poner_sobre(k < -0.5 || k > PASOS + 0.5 ? -1 : (int)floor(k + 0.5));
    return FALSE;
}
static gboolean al_salir(GtkWidget *w, GdkEventCrossing *ev, gpointer nada) { poner_sobre(-1); return FALSE; }

/* ---- la lista de lluvias ---- */

typedef struct { int k, activa; double maximo; } Orden;
static double ahora_orden;
static int por_fecha(const void *a, const void *b)
{
    const Orden *x = a, *y = b;
    if (x->activa != y->activa) return y->activa - x->activa;
    double d = x->activa ? fabs(x->maximo - ahora_orden) - fabs(y->maximo - ahora_orden) : x->maximo - y->maximo;
    return d < 0 ? -1 : d > 0;
}

/* Lo más alto que llega el radiante desde la estación. */
static double mas_alta(const Lluvia *l, double t, const Estacion *e)
{
    double ar, dec;
    lluvia_radiante(l, t, &ar, &dec);
    return 90 - fabs(e->lat - dec);
}

static void llenar_lluvias(void)
{
    double t = ahora_orden = (double)time(NULL);
    const Estacion *e = lugar();
    Orden *o = g_new(Orden, N_LLUVIAS);
    for (int k = 0; k < N_LLUVIAS; k++) {
        o[k].k = k;
        o[k].activa = lluvia_activa(&LLUVIAS[k], t);
        o[k].maximo = lluvia_maximo(&LLUVIAS[k], t);
        if (!o[k].activa && o[k].maximo < t) o[k].maximo = lluvia_maximo(&LLUVIAS[k], o[k].maximo + 365.25 * DIA);
    }
    qsort(o, (size_t)N_LLUVIAS, sizeof *o, por_fecha);
    for (int i = 0; M.cual < 0 && i < N_LLUVIAS; i++) if (!e || mas_alta(&LLUVIAS[o[i].k], t, e) > 10) M.cual = o[i].k;        /* la primera que se levanta */
    if (M.cual < 0) M.cual = o[0].k;
    M.llenando++;
    gtk_list_store_clear(M.ml);
    for (int i = 0; i < N_LLUVIAS; i++) {
        const Lluvia *l = &LLUVIAS[o[i].k];
        GtkTreeIter it;
        char z[16] = "–", v[16] = "–", h[24] = "", *m = dia_mes(o[i].maximo);
        char *n = l->diurna && !strstr(l->nombre, "diurnas") ? g_strdup_printf("%s (%s)", _(l->nombre), _("de día")) : g_strdup(_(l->nombre));
        if (l->thz == 0) g_strlcpy(z, _("variable"), sizeof z); else if (isfinite(l->thz)) g_snprintf(z, sizeof z, "%.0f", l->thz);
        if (isfinite(l->kms)) g_snprintf(v, sizeof v, "%.0f", l->kms);
        if (e) {
            double al = mas_alta(l, o[i].maximo, e);
            if (al >= 1) g_snprintf(h, sizeof h, "%.0f°", al); else g_strlcpy(h, _("no sale"), sizeof h);
        }
        gtk_list_store_insert_with_values(M.ml, &it, -1, L_NOMBRE, n, L_MAXIMO, m, L_THZ, z, L_KMS, v, L_ALTURA, h, L_CUAL, o[i].k, L_PESO, o[i].activa ? PANGO_WEIGHT_BOLD : PANGO_WEIGHT_NORMAL, -1);
        if (o[i].k == M.cual) {
            GtkTreePath *p = gtk_tree_model_get_path(GTK_TREE_MODEL(M.ml), &it);
            gtk_tree_view_set_cursor(GTK_TREE_VIEW(M.lista), p, NULL, FALSE);
            gtk_tree_path_free(p);
        }
        g_free(n);
        g_free(m);
    }
    M.llenando--;
    g_free(o);
}

/* ---- el tablero: una barra por lluvia, del comienzo al fin de su actividad ---- */

#define TAB_PX 4.6                      /* por día */
#define TAB_CABEZA 20
#define TAB_FILA 23
static double x_dia(double t) { return (t - M.tab0) / DIA * TAB_PX; }

static void llenar_tablero(void)
{
    time_t x = time(NULL);
    struct tm m;
    gmtime_r(&x, &m);
    m.tm_mday = 1;
    m.tm_hour = m.tm_min = m.tm_sec = 0;
    M.tab0 = (double)timegm(&m);
    m.tm_year++;
    M.tab1 = (double)timegm(&m);
    M.n_per = lluvias_periodos(comienzo((double)time(NULL)), M.tab1, M.per, G_N_ELEMENTS(M.per));
    double fin = x_dia(M.tab1);
    for (int k = 0; k < M.n_per; k++) {                                     /* el nombre siempre entero: si no entra, sigue a la derecha */
        Periodo *p = &M.per[k];
        int an;
        char *s = g_markup_printf_escaped("<small><b>%s</b></small>", _(LLUVIAS[p->cual].nombre));
        PangoLayout *l = gtk_widget_create_pango_layout(M.tablero, NULL);
        pango_layout_set_markup(l, s, -1);
        pango_layout_get_pixel_size(l, &an, NULL);
        g_object_unref(l);
        g_free(s);
        p->ocupa = MAX(p->hasta, MAX(p->desde, M.tab0) + (an + 14) / TAB_PX * DIA);
        fin = MAX(fin, x_dia(p->ocupa));
    }
    M.filas = periodos_acomodar(M.per, M.n_per);
    M.sobre_per = -1;
    gtk_widget_set_size_request(M.tablero, (int)fin + 2, TAB_CABEZA + M.filas * TAB_FILA + 2);
    gtk_widget_queue_draw(M.tablero);
}

static gboolean al_tablero(GtkWidget *w, GdkEventExpose *ev, gpointer nada)
{
    static const char *const MES[] = { N_("enero"), N_("febrero"), N_("marzo"), N_("abril"), N_("mayo"), N_("junio"), N_("julio"), N_("agosto"), N_("setiembre"), N_("octubre"), N_("noviembre"), N_("diciembre") };
    /* Los colores de los tableros de Ephemerides: relleno, borde y letra; de noche y de día. */
    static const double TINTA[2][3][3] = { { { .933, .929, .996 }, { .498, .467, .867 }, { .235, .204, .537 } }, { { .980, .933, .855 }, { .729, .459, .090 }, { .388, .220, .024 } } };
    cairo_t *cr = gdk_cairo_create(w->window);
    gdk_cairo_region(cr, ev->region);
    cairo_clip(cr);
    gdk_cairo_set_source_color(cr, &w->style->base[GTK_STATE_NORMAL]);
    cairo_paint(cr);
    time_t x0 = (time_t)M.tab0;
    struct tm m;
    gmtime_r(&x0, &m);
    for (int k = 0; k < 12; k++) {
        struct tm q = m;
        q.tm_mon = m.tm_mon + k;
        double x = floor(x_dia((double)timegm(&q)));                         /* timegm acomoda el mes y el año */
        char *t = g_strdup_printf("%s %d", _(MES[q.tm_mon]), q.tm_year + 1900);
        gdk_cairo_set_source_color(cr, &w->style->text[GTK_STATE_NORMAL]);
        letra(cr, w, t, x + 5, 3, 0, 0);
        g_free(t);
        if (!k) continue;
        cairo_set_source_rgba(cr, 0.5, 0.5, 0.5, 0.35);
        cairo_rectangle(cr, x, 0, 1, w->allocation.height);
        cairo_fill(cr);
    }
    for (int k = 0; k < M.n_per; k++) {
        const Periodo *p = &M.per[k];
        const Lluvia *l = &LLUVIAS[p->cual];
        const double (*t)[3] = TINTA[l->diurna != 0];
        double a = floor(x_dia(MAX(p->desde, M.tab0))), b = floor(x_dia(MIN(p->hasta, M.tab1))), y = TAB_CABEZA + p->renglon * TAB_FILA, xm = floor(x_dia(p->maximo));
        int fuerte = p->cual == M.cual;
        cairo_rectangle(cr, a + 0.5, y + 0.5, b - a - 1, TAB_FILA - 4);
        cairo_set_source_rgb(cr, t[0][0], t[0][1], t[0][2]);
        cairo_fill_preserve(cr);
        cairo_set_line_width(cr, fuerte ? 2.5 : 1);
        cairo_set_source_rgba(cr, t[1][0], t[1][1], t[1][2], fuerte || k == M.sobre_per ? 1 : 0.55);
        cairo_stroke(cr);
        if (p->maximo >= M.tab0 && p->maximo < M.tab1) {                     /* el máximo, un triángulo que apunta al día */
            cairo_move_to(cr, xm - 4, y + TAB_FILA - 3);
            cairo_line_to(cr, xm + 5, y + TAB_FILA - 3);
            cairo_line_to(cr, xm + 0.5, y + TAB_FILA - 8);
            cairo_close_path(cr);
            cairo_set_source_rgb(cr, t[1][0], t[1][1], t[1][2]);
            cairo_fill(cr);
        }
        PangoLayout *q = gtk_widget_create_pango_layout(w, NULL);
        char *s = g_markup_printf_escaped(fuerte ? "<small><b>%s</b></small>" : "<small>%s</small>", _(l->nombre));
        pango_layout_set_markup(q, s, -1);
        cairo_set_source_rgb(cr, t[2][0], t[2][1], t[2][2]);
        cairo_move_to(cr, a + 6, y);
        pango_cairo_show_layout(cr, q);
        cairo_new_path(cr);
        g_object_unref(q);
        g_free(s);
    }
    double hoy = floor(x_dia((double)time(NULL))), ver = floor(x_dia(M.t0 + DIA / 2));
    if (!es_hoy()) {                                                         /* el día que se está viendo arriba */
        double r[] = { 3, 2 };
        cairo_set_dash(cr, r, 2, 0);
        cairo_set_line_width(cr, 1);
        gdk_cairo_set_source_color(cr, &w->style->text[GTK_STATE_NORMAL]);
        cairo_move_to(cr, ver + 0.5, TAB_CABEZA - 2);
        cairo_line_to(cr, ver + 0.5, w->allocation.height);
        cairo_stroke(cr);
    }
    cairo_set_source_rgb(cr, 0.78, 0.16, 0.16);
    cairo_rectangle(cr, hoy, TAB_CABEZA - 2, 1, w->allocation.height);
    cairo_fill(cr);
    cairo_destroy(cr);
    return TRUE;
}

static int periodo_en(double x, double y)
{
    int f = (int)floor((y - TAB_CABEZA) / TAB_FILA);
    if (y < TAB_CABEZA) return -1;
    for (int k = 0; k < M.n_per; k++) if (M.per[k].renglon == f && x >= x_dia(MAX(M.per[k].desde, M.tab0)) && x < x_dia(M.per[k].ocupa)) return k;
    return -1;
}

static void sobre_periodo(int k)
{
    if (k == M.sobre_per) return;
    M.sobre_per = k;
    if (k >= 0) {
        const Lluvia *l = &LLUVIAS[M.per[k].cual];
        char *m = dia_mes(M.per[k].maximo), *t = g_strdup_printf(_("%s: del %d/%d al %d/%d, máximo el %s"), _(l->nombre), l->desde % 100, l->desde / 100, l->hasta % 100, l->hasta / 100, m);
        gtk_widget_set_tooltip_text(M.tablero, t);
        g_free(m);
        g_free(t);
    } else gtk_widget_set_tooltip_text(M.tablero, NULL);
    gtk_widget_queue_draw(M.tablero);
}
static gboolean al_mover_t(GtkWidget *w, GdkEventMotion *ev, gpointer nada) { sobre_periodo(periodo_en(ev->x, ev->y)); return FALSE; }
static gboolean al_salir_t(GtkWidget *w, GdkEventCrossing *ev, gpointer nada) { sobre_periodo(-1); return FALSE; }

/* Un clic en una barra elige su lluvia en la lista, que hace el resto. */
static gboolean al_clic_t(GtkWidget *w, GdkEventButton *ev, gpointer nada)
{
    int k = periodo_en(ev->x, ev->y), c;
    GtkTreeModel *m = GTK_TREE_MODEL(M.ml);
    GtkTreeIter it;
    if (ev->button != 1 || ev->type != GDK_BUTTON_PRESS || k < 0) return FALSE;
    for (gboolean si = gtk_tree_model_get_iter_first(m, &it); si; si = gtk_tree_model_iter_next(m, &it)) {
        gtk_tree_model_get(m, &it, L_CUAL, &c, -1);
        if (c != M.per[k].cual) continue;
        GtkTreePath *p = gtk_tree_model_get_path(m, &it);
        gtk_tree_view_set_cursor(GTK_TREE_VIEW(M.lista), p, NULL, FALSE);
        gtk_tree_path_free(p);
        break;
    }
    return TRUE;
}

/* Corre el tablero hasta la lluvia elegida, si no se ve. */
static void mostrar_periodo(void)
{
    GtkAdjustment *h = gtk_scrolled_window_get_hadjustment(GTK_SCROLLED_WINDOW(M.marco_t)), *v = gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(M.marco_t));
    int cual = -1;
    for (int k = 0; k < M.n_per; k++) if (M.per[k].cual == M.cual) {
        double a = x_dia(MAX(M.per[k].desde, M.tab0)), b = x_dia(M.per[k].hasta), p = gtk_adjustment_get_value(h);
        if (b > p + 20 && a < p + gtk_adjustment_get_page_size(h) - 40) { cual = k; break; }          /* ya se ve, aunque sea una parte */
        if (cual < 0) cual = k;
    }
    if (cual < 0) return;
    double a = x_dia(MAX(M.per[cual].desde, M.tab0)), b = x_dia(M.per[cual].hasta), p = gtk_adjustment_get_value(h), y = TAB_CABEZA + M.per[cual].renglon * TAB_FILA;
    if (b <= p + 20 || a >= p + gtk_adjustment_get_page_size(h) - 40) gtk_adjustment_set_value(h, CLAMP(a - 30, 0, MAX(0, gtk_adjustment_get_upper(h) - gtk_adjustment_get_page_size(h))));
    gtk_adjustment_clamp_page(v, y, y + TAB_FILA);
}

/* ---- el conteo ---- */

static char *duracion(double s) { int m = (int)(s / 60); return m >= 60 ? g_strdup_printf("%d h %02d min", m / 60, m % 60) : g_strdup_printf("%d min", m); }

static void rehacer_dias(void)
{
    char ver[9];
    el_dia(M.t0, ver);
    free(M.dias);
    M.n_dias = meteoros_dias(M.texto->str, (double)time(NULL), M.contando, &M.dias);
    M.llenando++;
    gtk_list_store_clear(M.md);
    for (int k = 0; k < M.n_dias; k++) {
        const DiaMeteoros *d = &M.dias[k];
        GtkTreeIter it;
        int c = 0, l = 0;
        double s = 0;
        for (int h = 0; h < 24; h++) { c += d->cortos[h]; l += d->largos[h]; s += d->segundos[h]; }
        char *q = duracion(s), *t = g_markup_printf_escaped("<b>%.2s/%.2s/%.4s</b>  · %s\n<small>%s %d · %s %d</small>", d->dia + 6, d->dia + 4, d->dia, q, _("Cortos:"), c, _("largos:"), l);
        gtk_list_store_insert_with_values(M.md, &it, -1, D_TEXTO, t, D_DIA, d->dia, -1);
        if (!strcmp(d->dia, ver)) gtk_tree_selection_select_iter(gtk_tree_view_get_selection(GTK_TREE_VIEW(M.dias_v)), &it);
        g_free(q);
        g_free(t);
    }
    M.llenando--;
    gtk_widget_set_sensitive(M.borrar, contado() != NULL && !(M.contando && es_hoy()));
}

static void mostrar_cuenta(void)
{
    gtk_button_set_label(GTK_BUTTON(M.empezar), M.contando ? _("Terminar") : _("Empezar a contar"));
    gtk_widget_set_sensitive(M.corto, M.contando);
    gtk_widget_set_sensitive(M.largo, M.contando);
    gtk_widget_set_sensitive(M.deshacer, M.contando && M.ultimo);
    if (!M.contando) return;
    char *q = duracion((double)time(NULL) - M.desde), *t = g_strdup_printf(_("%s · cortos: %d · largos: %d"), q, M.cortos, M.largos);
    gtk_label_set_text(GTK_LABEL(M.cuenta), t);
    g_free(q);
    g_free(t);
}

/* Cada hecho se escribe en el momento, al final del archivo: un corte de luz no pierde lo contado. */
static int escribir(double t, const char *que)
{
    const Emisor *e = emisor();
    char b[200], *p = archivo("meteoros.csv"), *d = g_path_get_dirname(p);
    meteoros_renglon(t, que, e ? e->nombre : "", e ? e->t.mhz : 0, b, sizeof b);
    g_mkdir_with_parents(d, 0700);
    FILE *f = fopen(p, "a");
    int cortado = M.texto->len && M.texto->str[M.texto->len - 1] != '\n', ok = f != NULL;
    if (f) {
        if (cortado) ok = fputc('\n', f) != EOF;
        ok = fputs(b, f) >= 0 && ok;
        ok = fclose(f) == 0 && ok;
    }
    if (ok) { if (cortado) g_string_append_c(M.texto, '\n'); g_string_append(M.texto, b); }
    else app_estado(M.a, _("No se pudo guardar en %s"), p);
    g_free(d);
    g_free(p);
    return ok;
}

static void anotar(char que)
{
    if (!M.contando || !escribir((double)time(NULL), que == 'l' ? "largo" : "corto")) return;
    if (que == 'l') M.largos++; else M.cortos++;
    M.ultimo = que;
    rehacer_dias();
    mostrar_cuenta();
    gtk_widget_queue_draw(M.grafico);
}
static void al_corto(GtkButton *b, gpointer nada) { anotar('c'); }
static void al_largo(GtkButton *b, gpointer nada) { anotar('l'); }
static void al_deshacer(GtkButton *b, gpointer nada)
{
    if (!M.contando || !M.ultimo || !escribir((double)time(NULL), "borrar")) return;
    if (M.ultimo == 'l') M.largos--; else M.cortos--;
    M.ultimo = 0;
    rehacer_dias();
    mostrar_cuenta();
    gtk_widget_queue_draw(M.grafico);
}

static void ver_dia(double t) { M.t0 = comienzo(t); M.sobre = -1; mostrar(); rehacer_dias(); }

static void al_empezar(GtkButton *b, gpointer nada)
{
    double t = (double)time(NULL);
    if (M.contando) {
        if (!escribir(t, "fin")) return;
        M.contando = 0;
    } else {
        if (!escribir(t, "inicio")) return;
        M.contando = 1;
        M.desde = t;
        M.cortos = M.largos = M.ultimo = 0;
        app_estado(M.a, _("Espacio: uno corto. L: uno largo. Retroceso: deshacer el último."));
    }
    mostrar_cuenta();
    ver_dia(t);
}

int meteoros_tecla(guint k)
{
    if (!M.contando || gtk_notebook_get_current_page(GTK_NOTEBOOK(M.a->paginas)) != PAG_METEOROS) return 0;
    if (k == GDK_space) anotar('c'); else if (k == 'l') anotar('l'); else if (k == GDK_BackSpace) al_deshacer(NULL, NULL); else return 0;
    return 1;
}

void meteoros_terminar(void) { if (M.contando && escribir((double)time(NULL), "fin")) M.contando = 0; }

static gboolean cada_segundo(gpointer nada)
{
    static double minuto;
    double t = (double)time(NULL), m = floor(t / 60);
    if (M.contando && comienzo(t) != comienzo(M.desde) && escribir(comienzo(t) - 1, "fin") && escribir(comienzo(t), "inicio")) {        /* a las 0 UTC empieza otra tarjeta */
        int seguia = es_hoy() || M.t0 == comienzo(M.desde);
        M.desde = comienzo(t);
        M.cortos = M.largos = M.ultimo = 0;
        if (seguia) ver_dia(t); else rehacer_dias();
    }
    if (m == minuto) return TRUE;
    minuto = m;
    if (M.contando) { rehacer_dias(); mostrar_cuenta(); }
    if (gtk_notebook_get_current_page(GTK_NOTEBOOK(M.a->paginas)) != PAG_METEOROS) return TRUE;
    if (M.sobre < 0) mostrar_ficha();
    return TRUE;
}

static void al_borrar(GtkButton *b, gpointer nada)
{
    char d[9], pre[11];
    if (!contado()) return;
    el_dia(M.t0, d);
    GtkWidget *q = gtk_message_dialog_new(GTK_WINDOW(M.a->win), GTK_DIALOG_MODAL, GTK_MESSAGE_QUESTION, GTK_BUTTONS_NONE, _("¿Borrar la tarjeta del %.2s/%.2s/%.4s, con todo lo anotado?"), d + 6, d + 4, d);
    gtk_dialog_add_buttons(GTK_DIALOG(q), GTK_STOCK_CANCEL, GTK_RESPONSE_CANCEL, GTK_STOCK_DELETE, GTK_RESPONSE_OK, NULL);
    int r = gtk_dialog_run(GTK_DIALOG(q));
    gtk_widget_destroy(q);
    if (r != GTK_RESPONSE_OK) return;
    g_snprintf(pre, sizeof pre, "%.4s-%.2s-%.2s", d, d + 4, d + 6);
    GString *s = g_string_new(NULL);
    for (const char *p = M.texto->str; *p; ) {
        const char *f = strchr(p, '\n');
        gsize n = f ? (gsize)(f - p) + 1 : strlen(p);
        if (strncmp(p, pre, 10)) g_string_append_len(s, p, (gssize)n);
        p += n;
    }
    char *p = archivo("meteoros.csv"), *a = g_strconcat(p, ".anterior", NULL);
    if (g_file_set_contents(a, M.texto->str, (gssize)M.texto->len, NULL) && g_file_set_contents(p, s->str, (gssize)s->len, NULL)) { g_string_free(M.texto, TRUE); M.texto = s; }
    else { app_estado(M.a, _("No se pudo guardar en %s"), p); g_string_free(s, TRUE); }
    g_free(a);
    g_free(p);
    rehacer_dias();
    gtk_widget_queue_draw(M.grafico);
}

/* ---- agregar un transmisor ---- */

static double numero(GtkWidget *w)
{
    char *s = g_strdelimit(g_strstrip(g_strdup(gtk_entry_get_text(GTK_ENTRY(w)))), ",", '.'), *f;
    double v = g_ascii_strtod(s, &f);
    if (f == s || *f) v = NAN;
    g_free(s);
    return v;
}

static void al_agregar(GtkButton *b, gpointer nada)
{
    static const char *const ROT[] = { N_("_Nombre:"), N_("_Frecuencia (MHz):"), N_("_Potencia (kW):"), N_("Lo_calizador:"), N_("L_atitud:"), N_("L_ongitud:") };
    GtkWidget *d = gtk_dialog_new_with_buttons(_("Agregar un transmisor"), GTK_WINDOW(M.a->win), GTK_DIALOG_MODAL, GTK_STOCK_CANCEL, GTK_RESPONSE_CANCEL, GTK_STOCK_ADD, GTK_RESPONSE_OK, NULL);
    GtkWidget *t = gtk_table_new(8, 2, FALSE), *c[6], *l = gtk_label_new(_("Uno que no se oiga desde tu lugar, entre 500 y 2000 km: una FM en una frecuencia libre donde estás, una baliza de 50 MHz o un radar."));
    gtk_container_set_border_width(GTK_CONTAINER(t), 10);
    gtk_table_set_row_spacings(GTK_TABLE(t), 6);
    gtk_table_set_col_spacings(GTK_TABLE(t), 8);
    gtk_label_set_line_wrap(GTK_LABEL(l), TRUE);
    gtk_misc_set_alignment(GTK_MISC(l), 0, 0);
    gtk_widget_set_size_request(l, 400, -1);
    gtk_table_attach(GTK_TABLE(t), l, 0, 2, 0, 1, GTK_FILL, 0, 0, 0);
    for (int k = 0; k < 6; k++) {
        GtkWidget *r = gtk_label_new_with_mnemonic(_(ROT[k]));
        c[k] = gtk_entry_new();
        gtk_entry_set_activates_default(GTK_ENTRY(c[k]), TRUE);
        gtk_misc_set_alignment(GTK_MISC(r), 0, 0.5);
        gtk_label_set_mnemonic_widget(GTK_LABEL(r), c[k]);
        gtk_table_attach(GTK_TABLE(t), r, 0, 1, k + 1, k + 2, GTK_FILL, 0, 0, 0);
        gtk_table_attach(GTK_TABLE(t), c[k], 1, 2, k + 1, k + 2, GTK_EXPAND | GTK_FILL, 0, 0, 0);
    }
    gtk_widget_set_tooltip_text(c[2], _("Si no la sabés, dejala vacía"));
    gtk_widget_set_tooltip_text(c[3], _("O la latitud y la longitud, en grados: Sur y Oeste con signo menos"));
    GtkWidget *mal = gtk_label_new("");
    gtk_misc_set_alignment(GTK_MISC(mal), 0, 0.5);
    gtk_table_attach(GTK_TABLE(t), mal, 0, 2, 7, 8, GTK_FILL, 0, 0, 0);
    gtk_box_pack_start(GTK_BOX(gtk_dialog_get_content_area(GTK_DIALOG(d))), t, TRUE, TRUE, 0);
    gtk_dialog_set_default_response(GTK_DIALOG(d), GTK_RESPONSE_OK);
    gtk_widget_show_all(d);
    while (gtk_dialog_run(GTK_DIALOG(d)) == GTK_RESPONSE_OK) {
        Emisor e;
        const char *error = NULL, *kw = gtk_entry_get_text(GTK_ENTRY(c[2]));
        char *n = g_strdelimit(g_strstrip(g_strdup(gtk_entry_get_text(GTK_ENTRY(c[0])))), ";", ',');
        memset(&e, 0, sizeof e);
        e.propio = 1;
        for (char *p = n; *p; p = g_utf8_next_char(p)) if ((gsize)(g_utf8_next_char(p) - n) >= sizeof e.nombre) { *p = 0; break; }
        g_strlcpy(e.nombre, n, sizeof e.nombre);
        g_free(n);
        e.t.mhz = numero(c[1]);
        e.t.kw = *kw ? numero(c[2]) : 0;
        if (*gtk_entry_get_text(GTK_ENTRY(c[3]))) { if (!locator_a_coord(gtk_entry_get_text(GTK_ENTRY(c[3])), &e.t.lat, &e.t.lon)) error = _("El localizador no se entiende."); }
        else { e.t.lat = numero(c[4]); e.t.lon = numero(c[5]); }
        if (!error && !(fabs(e.t.lat) <= 90 && fabs(e.t.lon) <= 180)) error = _("Falta el lugar.");
        if (!(e.t.kw >= 0 && e.t.kw < 1e5)) error = _("La potencia no se entiende.");
        if (!(e.t.mhz >= 20 && e.t.mhz <= 500)) error = _("La frecuencia tiene que estar entre 20 y 500 MHz.");
        if (!*e.nombre) error = _("Falta el nombre.");
        if (error) { gtk_label_set_text(GTK_LABEL(mal), error); continue; }
        g_array_append_val(M.tx, e);
        M.cual_tx = (int)M.tx->len - 1;
        if (!guardar_transmisores()) app_estado(M.a, "%s", _("No se pudo guardar el transmisor."));
        llenar_transmisores();
        mostrar();
        break;
    }
    gtk_widget_destroy(d);
}

static void al_buscar(GtkButton *b, gpointer nada)
{
    Emisor e;
    memset(&e, 0, sizeof e);
    e.propio = 1;
    if (!lugar() || !buscarfm(M.a, lugar(), M.cual, M.t0, e.nombre, sizeof e.nombre, &e.t)) return;
    int ya = -1;
    for (guint k = 0; k < M.tx->len; k++) {
        const Emisor *o = &g_array_index(M.tx, Emisor, k);
        if (!strcmp(o->nombre, e.nombre) && fabs(o->t.mhz - e.t.mhz) < 0.01) ya = (int)k;
    }
    if (ya < 0) {
        g_array_append_val(M.tx, e);
        ya = (int)M.tx->len - 1;
        if (!guardar_transmisores()) app_estado(M.a, "%s", _("No se pudo guardar el transmisor."));
    }
    M.cual_tx = ya;
    llenar_transmisores();
    mostrar();
}

static void al_quitar(GtkButton *b, gpointer nada)
{
    if (!emisor() || !emisor()->propio) return;
    g_array_remove_index(M.tx, (guint)M.cual_tx);
    M.cual_tx = MIN(M.cual_tx, (int)M.tx->len - 1);
    if (!guardar_transmisores()) app_estado(M.a, "%s", _("No se pudo guardar el transmisor."));
    llenar_transmisores();
    mostrar();
}

/* ---- señales ---- */

static void al_transmisor(GtkComboBox *w, gpointer nada) { if (!M.llenando) { M.cual_tx = gtk_combo_box_get_active(w); mostrar(); } }
static void al_lluvia(GtkTreeSelection *s, gpointer nada)
{
    GtkTreeIter it;
    if (M.llenando || !gtk_tree_selection_get_selected(s, NULL, &it)) return;
    gtk_tree_model_get(GTK_TREE_MODEL(M.ml), &it, L_CUAL, &M.cual, -1);
    mostrar();
    mostrar_periodo();
}
static void al_dia(GtkTreeSelection *s, gpointer nada)
{
    GtkTreeIter it;
    char *d;
    struct tm m;
    if (M.llenando || !gtk_tree_selection_get_selected(s, NULL, &it)) return;
    gtk_tree_model_get(GTK_TREE_MODEL(M.md), &it, D_DIA, &d, -1);
    memset(&m, 0, sizeof m);
    if (sscanf(d, "%4d%2d%2d", &m.tm_year, &m.tm_mon, &m.tm_mday) == 3) {
        m.tm_year -= 1900;
        m.tm_mon--;
        M.t0 = (double)timegm(&m);
        mostrar();
        gtk_widget_set_sensitive(M.borrar, !(M.contando && es_hoy()));
    }
    g_free(d);
}
static void al_correr(GtkButton *b, gpointer dias) { ver_dia(M.t0 + GPOINTER_TO_INT(dias) * DIA); }
static void al_hoy(GtkButton *b, gpointer nada) { ver_dia((double)time(NULL)); }
static void al_maximo(GtkButton *b, gpointer nada)
{
    const Lluvia *l = &LLUVIAS[M.cual];
    double t = (double)time(NULL), m = lluvia_maximo(l, t);
    if (m < t && !lluvia_activa(l, t)) m = lluvia_maximo(l, m + 365.25 * DIA);
    ver_dia(m);
}

void meteoros_al_ver(void) { if (M.lista) { llenar_lluvias(); llenar_tablero(); mostrar(); rehacer_dias(); mostrar_cuenta(); } }
void meteoros_estacion_cambio(void) { if (M.lista && gtk_notebook_get_current_page(GTK_NOTEBOOK(M.a->paginas)) == PAG_METEOROS) meteoros_al_ver(); }

/* ---- armar ---- */

static GtkWidget *con_barras(GtkWidget *w)
{
    GtkWidget *s = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(s), GTK_POLICY_AUTOMATIC, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_shadow_type(GTK_SCROLLED_WINDOW(s), GTK_SHADOW_IN);
    gtk_container_add(GTK_CONTAINER(s), w);
    return s;
}
static GtkWidget *boton(GtkWidget *caja, const char *t, const char *ayuda, GCallback f, gpointer dato)
{
    GtkWidget *b = gtk_button_new_with_mnemonic(t);
    if (ayuda) gtk_widget_set_tooltip_text(b, ayuda);
    g_signal_connect(b, "clicked", f, dato);
    gtk_box_pack_start(GTK_BOX(caja), b, FALSE, FALSE, 0);
    return b;
}
static GtkWidget *rotulo(int an, int al)
{
    GtkWidget *l = gtk_label_new("");
    gtk_misc_set_alignment(GTK_MISC(l), 0, 0);
    gtk_label_set_line_wrap(GTK_LABEL(l), TRUE);
    gtk_widget_set_size_request(l, an, al);
    return l;
}

GtkWidget *meteoros_tarjetas(App *a)
{
    GtkWidget *v = gtk_vbox_new(FALSE, 5), *h = gtk_hbox_new(FALSE, 0);
    M.a = a;
    M.md = gtk_list_store_new(D_N, G_TYPE_STRING, G_TYPE_STRING);
    M.dias_v = gtk_tree_view_new_with_model(GTK_TREE_MODEL(M.md));
    gtk_tree_view_set_headers_visible(GTK_TREE_VIEW(M.dias_v), FALSE);
    gtk_tree_view_set_enable_search(GTK_TREE_VIEW(M.dias_v), FALSE);
    gtk_tree_view_set_rules_hint(GTK_TREE_VIEW(M.dias_v), TRUE);
    GtkCellRenderer *r = gtk_cell_renderer_text_new();
    g_object_set(r, "ypad", 3, "ellipsize", PANGO_ELLIPSIZE_END, NULL);
    gtk_tree_view_append_column(GTK_TREE_VIEW(M.dias_v), gtk_tree_view_column_new_with_attributes("", r, "markup", D_TEXTO, NULL));
    g_signal_connect(gtk_tree_view_get_selection(GTK_TREE_VIEW(M.dias_v)), "changed", G_CALLBACK(al_dia), NULL);
    M.borrar = gtk_button_new_with_mnemonic(_("_Borrar la tarjeta…"));
    g_signal_connect(M.borrar, "clicked", G_CALLBACK(al_borrar), NULL);
    gtk_box_pack_end(GTK_BOX(h), M.borrar, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(v), con_barras(M.dias_v), TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(v), h, FALSE, FALSE, 0);
    return v;
}

static gboolean al_enlace(GtkLabel *l, const char *u, gpointer nada) { abrir_enlace(u); return TRUE; }

GtkWidget *meteoros_pagina(void)
{
    static const struct { const char *t; int ancho, derecha; } COL[] = { { N_("Lluvia"), 170, 0 }, { N_("Máximo"), 62, 1 }, { N_("THZ"), 62, 1 }, { "km/s", 44, 1 }, { N_("Más alta"), 66, 1 } };
    GtkWidget *v = gtk_vbox_new(FALSE, 6), *h = gtk_hbox_new(FALSE, 6), *l = gtk_label_new_with_mnemonic(_("_Transmisor:"));
    char *p = archivo("meteoros.csv"), *s = NULL;
    gsize n = 0;
    M.texto = g_string_new(NULL);
    if (g_file_get_contents(p, &s, &n, NULL)) g_string_append(M.texto, s);
    g_free(s);
    g_free(p);
    M.cual = -1;
    M.t0 = comienzo((double)time(NULL));
    leer_transmisores();
    M.cual_tx = (int)M.tx->len - 1;                    /* el último agregado; si no hay, el más cercano */
    if (!emisor()->propio && lugar()) for (guint k = 0; k < M.tx->len; k++) {
        const Transmisor *a = &g_array_index(M.tx, Emisor, k).t, *b = &emisor()->t;
        if (geo_distancia(lugar()->lat, lugar()->lon, a->lat, a->lon) < geo_distancia(lugar()->lat, lugar()->lon, b->lat, b->lon)) M.cual_tx = (int)k;
    }

    gtk_container_set_border_width(GTK_CONTAINER(v), 8);
    M.combo = gtk_combo_box_new_text();
    gtk_label_set_mnemonic_widget(GTK_LABEL(l), M.combo);
    g_signal_connect(M.combo, "changed", G_CALLBACK(al_transmisor), NULL);
    gtk_box_pack_start(GTK_BOX(h), l, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(h), M.combo, TRUE, TRUE, 0);
    M.buscar = boton(h, _("Buscar FM…"), _("Emisoras de FM lejanas, en frecuencias libres donde estás"), G_CALLBACK(al_buscar), NULL);
    boton(h, _("A_gregar…"), _("Agregar un transmisor"), G_CALLBACK(al_agregar), NULL);
    M.quitar_tx = boton(h, _("Quitar"), _("Quitar de la lista el transmisor elegido"), G_CALLBACK(al_quitar), NULL);
    gtk_box_pack_start(GTK_BOX(v), h, FALSE, FALSE, 0);
    M.info = gtk_label_new("");
    gtk_misc_set_alignment(GTK_MISC(M.info), 0, 0.5);
    gtk_label_set_ellipsize(GTK_LABEL(M.info), PANGO_ELLIPSIZE_END);
    gtk_box_pack_start(GTK_BOX(v), M.info, FALSE, FALSE, 0);

    M.ml = gtk_list_store_new(L_N, G_TYPE_STRING, G_TYPE_STRING, G_TYPE_STRING, G_TYPE_STRING, G_TYPE_STRING, G_TYPE_INT, G_TYPE_INT);
    M.lista = gtk_tree_view_new_with_model(GTK_TREE_MODEL(M.ml));
    gtk_tree_view_set_rules_hint(GTK_TREE_VIEW(M.lista), TRUE);
    gtk_tree_view_set_enable_search(GTK_TREE_VIEW(M.lista), FALSE);
    for (guint k = 0; k < G_N_ELEMENTS(COL); k++) {
        GtkCellRenderer *r = gtk_cell_renderer_text_new();
        g_object_set(r, "ellipsize", COL[k].derecha ? PANGO_ELLIPSIZE_NONE : PANGO_ELLIPSIZE_END, "xalign", COL[k].derecha ? 1.0 : 0.0, NULL);
        GtkTreeViewColumn *c = gtk_tree_view_column_new_with_attributes(k == L_KMS ? COL[k].t : _(COL[k].t), r, "text", (int)k, "weight", L_PESO, NULL);
        gtk_tree_view_column_set_sizing(c, GTK_TREE_VIEW_COLUMN_FIXED);
        gtk_tree_view_column_set_fixed_width(c, COL[k].ancho);
        gtk_tree_view_column_set_resizable(c, TRUE);
        gtk_tree_view_column_set_expand(c, k == L_NOMBRE);
        gtk_tree_view_append_column(GTK_TREE_VIEW(M.lista), c);
        if (k == L_THZ && c->button) gtk_widget_set_tooltip_text(c->button, _("Tasa horaria cenital: cuántos vería una persona en una hora, con el radiante en el cenit y un cielo muy oscuro"));
        if (k == L_ALTURA && c->button) gtk_widget_set_tooltip_text(c->button, _("La mayor altura a la que llega el radiante desde tu estación"));
        if (k == L_NOMBRE && c->button) gtk_widget_set_tooltip_text(c->button, _("En negrita, las activas hoy. Las de día tienen el radiante cerca del Sol: solo se siguen por radio"));
    }
    g_signal_connect(gtk_tree_view_get_selection(GTK_TREE_VIEW(M.lista)), "changed", G_CALLBACK(al_lluvia), NULL);
    GtkWidget *arriba = gtk_hbox_new(FALSE, 8), *der = gtk_vbox_new(FALSE, 4), *sl = con_barras(M.lista);
    gtk_widget_set_size_request(sl, 430, 200);
    gtk_box_pack_start(GTK_BOX(arriba), sl, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(arriba), der, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(v), arriba, TRUE, TRUE, 0);

    h = gtk_hbox_new(FALSE, 4);
    boton(h, "◀", _("El día anterior"), G_CALLBACK(al_correr), GINT_TO_POINTER(-1));
    M.fecha = gtk_label_new("");
    gtk_box_pack_start(GTK_BOX(h), M.fecha, FALSE, FALSE, 4);
    boton(h, "▶", _("El día siguiente"), G_CALLBACK(al_correr), GINT_TO_POINTER(1));
    boton(h, _("Hoy"), NULL, G_CALLBACK(al_hoy), NULL);
    boton(h, _("El día del máximo"), _("El de la lluvia elegida"), G_CALLBACK(al_maximo), NULL);
    gtk_box_pack_start(GTK_BOX(der), h, FALSE, FALSE, 0);

    h = gtk_hbox_new(FALSE, 8);
    M.grafico = gtk_drawing_area_new();
    gtk_widget_set_size_request(M.grafico, 300, 176);
    gtk_widget_add_events(M.grafico, GDK_POINTER_MOTION_MASK | GDK_LEAVE_NOTIFY_MASK);
    g_signal_connect(M.grafico, "expose-event", G_CALLBACK(al_grafico), NULL);
    g_signal_connect(M.grafico, "motion-notify-event", G_CALLBACK(al_mover), NULL);
    g_signal_connect(M.grafico, "leave-notify-event", G_CALLBACK(al_salir), NULL);
    M.cielo = gtk_drawing_area_new();
    gtk_widget_set_size_request(M.cielo, 170, 170);
    gtk_widget_set_tooltip_text(M.cielo, _("Tu cielo, con el cenit en el centro y el norte arriba"));
    g_signal_connect(M.cielo, "expose-event", G_CALLBACK(al_cielo), NULL);
    M.ficha = rotulo(236, 190);
    gtk_box_pack_start(GTK_BOX(der), M.grafico, TRUE, TRUE, 0);
    M.tablero = gtk_drawing_area_new();
    gtk_widget_add_events(M.tablero, GDK_BUTTON_PRESS_MASK | GDK_POINTER_MOTION_MASK | GDK_LEAVE_NOTIFY_MASK);
    g_signal_connect(M.tablero, "expose-event", G_CALLBACK(al_tablero), NULL);
    g_signal_connect(M.tablero, "button-press-event", G_CALLBACK(al_clic_t), NULL);
    g_signal_connect(M.tablero, "motion-notify-event", G_CALLBACK(al_mover_t), NULL);
    g_signal_connect(M.tablero, "leave-notify-event", G_CALLBACK(al_salir_t), NULL);
    M.marco_t = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(M.marco_t), GTK_POLICY_AUTOMATIC, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_add_with_viewport(GTK_SCROLLED_WINDOW(M.marco_t), M.tablero);
    gtk_box_pack_start(GTK_BOX(h), M.cielo, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(h), M.ficha, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(h), M.marco_t, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(v), h, TRUE, TRUE, 0);

    h = gtk_hbox_new(FALSE, 6);
    M.empezar = boton(h, _("Empezar a contar"), _("Anota los ecos que oigas del transmisor elegido"), G_CALLBACK(al_empezar), NULL);
    M.corto = boton(h, _("Corto"), _("Un golpe, de menos de un segundo (barra espaciadora)"), G_CALLBACK(al_corto), NULL);
    M.largo = boton(h, _("Largo"), _("Uno que dura más (L)"), G_CALLBACK(al_largo), NULL);
    M.deshacer = boton(h, _("Deshacer"), _("Quitar el último (Retroceso)"), G_CALLBACK(al_deshacer), NULL);
    M.cuenta = gtk_label_new("");
    gtk_box_pack_start(GTK_BOX(h), M.cuenta, FALSE, FALSE, 6);
    gtk_box_pack_start(GTK_BOX(v), h, FALSE, FALSE, 0);
    l = gtk_label_new(_("Los reflejos esperados son por geometría, para comparar horas: no dicen cuántos se van a oír, ni cuentan los esporádicos."));
    gtk_misc_set_alignment(GTK_MISC(l), 0, 0.5);
    gtk_label_set_ellipsize(GTK_LABEL(l), PANGO_ELLIPSIZE_END);
    gtk_box_pack_start(GTK_BOX(v), l, FALSE, FALSE, 0);

    l = gtk_label_new(NULL);                            /* el crédito, con el texto que pide la IMO: no se traduce */
    gtk_label_set_markup(GTK_LABEL(l), "<small><a href=\"https://www.imo.net\">Source: International Meteor Organization (IMO) – www.imo.net</a>, Meteor Shower Calendar 2027</small>");
    gtk_misc_set_alignment(GTK_MISC(l), 0, 0.5);
    g_signal_connect(l, "activate-link", G_CALLBACK(al_enlace), NULL);
    gtk_box_pack_start(GTK_BOX(v), l, FALSE, FALSE, 0);

    llenar_transmisores();
    mostrar_cuenta();
    g_timeout_add_seconds(1, cada_segundo, NULL);
    return v;
}
