/* Ionosphera — la pestaña «Mapa DX»: el mundo visto desde la estación.
 *
 * Proyección acimutal equidistante, con la estación en el centro: desde ahí, cualquier línea recta es el camino más corto,
 * su ángulo es el rumbo de la antena y su largo la distancia. El borde es el punto opuesto del mundo.
 * Copyright (C) 2026 Santiago Roland, Sculptor Astro Soft. GPL v3 o posterior. */
#include "mapadx.h"
#include "contactos.h"
#include "i18n.h"
#include "../core/geo.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "../core/sas_compat.h"

#define RAD (G_PI / 180)
#define ALCANCE_MIN 400.0
#define CREPUSCULO 6.0                /* la línea gris: el Sol hasta 6° bajo el horizonte */

typedef struct { int es_borde, n; double (*p)[2]; } Linea;

static struct {
    App       *a;
    GtkWidget *area, *destino, *dato, *ver_contactos, *guardar;
    GArray    *lineas;
    unsigned char *tierra;            /* 1440 × 720, una celda cada 0,25°: 1 si es tierra */
    double     alcance;               /* km del centro al borde del círculo */
    int        hay;                   /* un destino elegido */
    double     lat, lon;
    char       nombre[48];            /* el indicativo, si se eligió por él */
    /* el fondo, que solo se rehace si cambia algo */
    cairo_surface_t *fondo;
    int        f_lado, f_noche, llenando;
    double     f_lat, f_lon, f_alcance, f_t;
} M;

static const Estacion *centro(void)
{
    const Estacion *e = ajustes_estacion(&M.a->aj);
    return e && isfinite(e->lat) && isfinite(e->lon) ? e : NULL;
}

/* ---- los datos del mapa ---- */

static void leer_mapa(void)
{
    char *r = g_build_filename(dir_datos(), "map", "world.txt", NULL), *t = NULL;
    M.lineas = g_array_new(FALSE, FALSE, sizeof(Linea));
    if (g_file_get_contents(r, &t, NULL, NULL)) {
        char **l = g_strsplit(t, "\n", -1);
        for (int i = 0; l[i]; i++) {
            if ((l[i][0] != 'L' && l[i][0] != 'B') || l[i][1] != ' ') continue;
            char **q = g_strsplit(l[i] + 2, " ", -1), *fin;
            Linea x = { l[i][0] == 'B', 0, g_malloc_n(g_strv_length(q) + 1, sizeof *x.p) };
            for (int k = 0; q[k]; k++) {
                double lon = g_ascii_strtod(q[k], &fin);
                if (*fin != ',') continue;
                x.p[x.n][0] = lon;
                x.p[x.n++][1] = g_ascii_strtod(fin + 1, NULL);
            }
            g_array_append_val(M.lineas, x);
            g_strfreev(q);
        }
        g_strfreev(l);
    }
    g_free(t);
    g_free(r);
    /* La tierra, pintada una vez en un mapa común: al acimutal pasa punto por punto. */
    cairo_surface_t *s = cairo_image_surface_create(CAIRO_FORMAT_A8, 1440, 720);
    cairo_t *cr = cairo_create(s);
    cairo_set_antialias(cr, CAIRO_ANTIALIAS_NONE);
    for (guint i = 0; i < M.lineas->len; i++) {
        const Linea *x = &g_array_index(M.lineas, Linea, i);
        if (x->es_borde) continue;
        for (int k = 0; k < x->n; k++) cairo_line_to(cr, (x->p[k][0] + 180) * 4, (90 - x->p[k][1]) * 4);
        cairo_close_path(cr);
        cairo_fill(cr);
    }
    cairo_destroy(cr);
    cairo_surface_flush(s);
    M.tierra = g_malloc0(1440 * 720);
    int paso = cairo_image_surface_get_stride(s);
    const unsigned char *d = cairo_image_surface_get_data(s);
    if (d) for (int y = 0; y < 720; y++) for (int k = 0; k < 1440; k++) M.tierra[y * 1440 + k] = d[y * paso + k] > 127;
    cairo_surface_destroy(s);
}

/* ---- la proyección ---- */

typedef struct { double x, y, r, px; const Estacion *e; } Vista;      /* centro y radio del círculo, y px por km */

static int vista(Vista *v)
{
    v->e = centro();
    int an = M.area->allocation.width, al = M.area->allocation.height;
    v->r = floor(MIN(an, al) / 2.0) - 26;
    v->x = floor(an / 2.0);
    v->y = floor(al / 2.0);
    v->px = v->r / M.alcance;
    return v->e && v->r > 40;
}

static void a_pantalla(const Vista *v, double lat, double lon, double *x, double *y, double *km)
{
    double d = geo_distancia(v->e->lat, v->e->lon, lat, lon), r = geo_rumbo(v->e->lat, v->e->lon, lat, lon) * RAD;
    *x = v->x + d * v->px * sin(r);
    *y = v->y - d * v->px * cos(r);
    if (km) *km = d;
}

/* 1 si el punto de la ventana cae en el mapa. */
static int de_pantalla(const Vista *v, double x, double y, double *lat, double *lon)
{
    double dx = x - v->x, dy = v->y - y, d = hypot(dx, dy) / v->px;
    if (d > M.alcance || d > MEDIA_VUELTA) return 0;
    geo_destino(v->e->lat, v->e->lon, atan2(dx, dy) / RAD, d, lat, lon);
    return 1;
}

/* ---- el dibujo ---- */

static void tinta(cairo_t *cr, double f)
{
    if (M.a->aj.nocturna) cairo_set_source_rgb(cr, 0.1 + 0.75 * f, 0, 0);
    else cairo_set_source_rgb(cr, 1 - 0.92 * f, 1 - 0.92 * f, 1 - 0.88 * f);
}

static void texto(cairo_t *cr, const char *t, double x, double y, int tam, double ax, gboolean negrita, gboolean halo)
{
    PangoLayout *l = gtk_widget_create_pango_layout(M.area, t);
    PangoFontDescription *f = pango_font_description_copy(pango_context_get_font_description(gtk_widget_get_pango_context(M.area)));
    int w, h;
    pango_font_description_set_absolute_size(f, tam * PANGO_SCALE);
    if (negrita) pango_font_description_set_weight(f, PANGO_WEIGHT_BOLD);
    pango_layout_set_font_description(l, f);
    pango_layout_get_pixel_size(l, &w, &h);
    double px = floor(x - ax * w), py = floor(y - h / 2.0);
    if (halo) {
        cairo_save(cr);
        cairo_rectangle(cr, px - 2, py, w + 4, h);
        if (M.a->aj.nocturna) cairo_set_source_rgba(cr, 0.05, 0, 0, 0.75); else cairo_set_source_rgba(cr, 1, 1, 1, 0.75);
        cairo_fill(cr);
        cairo_restore(cr);
    }
    cairo_move_to(cr, px, py);
    pango_cairo_show_layout(cr, l);
    pango_font_description_free(f);
    g_object_unref(l);
}

/* Mar y tierra, día, crepúsculo y noche. */
static void hacer_fondo(const Vista *v, double t)
{
    int n = (int)(2 * v->r) + 1, noche = M.a->aj.nocturna;
    if (M.fondo && M.f_lado == n && M.f_noche == noche && M.f_lat == v->e->lat && M.f_lon == v->e->lon && M.f_alcance == M.alcance && fabs(t - M.f_t) < 55) return;
    if (M.fondo) cairo_surface_destroy(M.fondo);
    M.fondo = cairo_image_surface_create(CAIRO_FORMAT_RGB24, n, n);
    M.f_lado = n;
    M.f_noche = noche;
    M.f_lat = v->e->lat;
    M.f_lon = v->e->lon;
    M.f_alcance = M.alcance;
    M.f_t = t;
    /* Vectores: hacia afuera del centro, al norte y al este. Con ellos cada punto sale sin trigonometría inversa de más. */
    double a = v->e->lat * RAD, o = v->e->lon * RAD, la, lo, sol[3];
    double c[3] = { cos(a) * cos(o), cos(a) * sin(o), sin(a) }, nor[3] = { -sin(a) * cos(o), -sin(a) * sin(o), cos(a) }, est[3] = { -sin(o), cos(o), 0 };
    geo_subsolar(t, &la, &lo);
    sol[0] = cos(la * RAD) * cos(lo * RAD);
    sol[1] = cos(la * RAD) * sin(lo * RAD);
    sol[2] = sin(la * RAD);
    static const guint32 COL[2][2][3] = { { { 0xE9F1F7, 0xC3CFDB, 0xA3B1C2 }, { 0xF3EBD3, 0xCFC7B4, 0xACA799 } }, { { 0x180000, 0x0E0000, 0x070000 }, { 0x480000, 0x300000, 0x200000 } } };
    double gris = sin(-CREPUSCULO * RAD);
    unsigned char *d = cairo_image_surface_get_data(M.fondo);
    int paso = cairo_image_surface_get_stride(M.fondo);
    if (!d) return;
    cairo_surface_flush(M.fondo);
    for (int y = 0; y < n; y++) {
        guint32 *f = (guint32 *)(void *)(d + y * paso);
        for (int x = 0; x < n; x++) {
            double dx = x - v->r, dy = v->r - y, q = hypot(dx, dy), ang = q / v->px / RADIO_TIERRA;
            if (ang > G_PI) ang = G_PI;
            double s = q > 0 ? sin(ang) / q : 0, k = cos(ang), p[3];
            for (int j = 0; j < 3; j++) p[j] = k * c[j] + s * (dy * nor[j] + dx * est[j]);
            int col = (int)((atan2(p[1], p[0]) / RAD + 180) * 4), fil = (int)((90 - asin(CLAMP(p[2], -1, 1)) / RAD) * 4);
            double h = p[0] * sol[0] + p[1] * sol[1] + p[2] * sol[2];
            f[x] = COL[noche][M.tierra[CLAMP(fil, 0, 719) * 1440 + CLAMP(col, 0, 1439)]][h > 0 ? 0 : h > gris ? 1 : 2];
        }
    }
    cairo_surface_mark_dirty(M.fondo);
}

/* Una línea del mapa, partiendo los tramos largos: cerca del borde una recta del mapa común es una curva grande. */
static void trazar(cairo_t *cr, const Vista *v, const Linea *l)
{
    double x0 = 0, y0 = 0, x, y, km;
    int lapiz = 0;
    for (int k = 0; k < l->n; k++) {
        const double *b = l->p[k], *a = k ? l->p[k - 1] : b;
        /* el corte de los 180° y el borde del polo no son costa */
        int corte = k && ((fabs(a[0]) > 179.9 && fabs(b[0]) > 179.9) || (fabs(a[1]) > 89.5 && fabs(b[1]) > 89.5));
        int partes = k ? 1 + (int)(MAX(fabs(b[0] - a[0]), fabs(b[1] - a[1])) / 1.5) : 1;
        for (int j = 1; j <= partes; j++) {
            a_pantalla(v, a[1] + (b[1] - a[1]) * j / partes, a[0] + (b[0] - a[0]) * j / partes, &x, &y, &km);
            int cerca = km < M.alcance * 1.3;
            if (lapiz && !corte && cerca && hypot(x - x0, y - y0) < v->r / 2) cairo_line_to(cr, x, y); else if (cerca) cairo_move_to(cr, x, y);
            lapiz = cerca;
            x0 = x;
            y0 = y;
        }
    }
}

static double paso_anillos(void)
{
    static const double P[] = { 100, 200, 500, 1000, 2000, 5000 };
    for (guint k = 0; k < G_N_ELEMENTS(P); k++) if (M.alcance / P[k] <= 5) return P[k];
    return 5000;
}

static void punto(cairo_t *cr, double x, double y, double r, double R, double G_, double B)
{
    cairo_new_path(cr);
    cairo_arc(cr, x, y, r, 0, 2 * G_PI);
    if (M.a->aj.nocturna) cairo_set_source_rgb(cr, 1, 0.1, 0.1); else cairo_set_source_rgb(cr, R, G_, B);
    cairo_fill_preserve(cr);
    if (M.a->aj.nocturna) cairo_set_source_rgb(cr, 0, 0, 0); else cairo_set_source_rgb(cr, 1, 1, 1);
    cairo_set_line_width(cr, 1);
    cairo_stroke(cr);
}

static void dibujar(cairo_t *cr, int an, int al)
{
    Vista v;
    double t = (double)time(NULL), x, y, km;
    char b[64];
    if (M.a->aj.nocturna) cairo_set_source_rgb(cr, 0.03, 0, 0); else cairo_set_source_rgb(cr, 1, 1, 1);
    cairo_paint(cr);
    if (!vista(&v)) {
        tinta(cr, 0.7);
        texto(cr, _("Poné las coordenadas de tu estación: el mapa va centrado en ella."), an / 2.0, al / 2.0, 13, 0.5, FALSE, FALSE);
        return;
    }
    hacer_fondo(&v, t);
    cairo_save(cr);
    cairo_arc(cr, v.x, v.y, v.r, 0, 2 * G_PI);
    cairo_clip(cr);
    cairo_set_source_surface(cr, M.fondo, v.x - v.r, v.y - v.r);
    cairo_paint(cr);
    for (int borde = 1; borde >= 0; borde--) {
        for (guint i = 0; i < M.lineas->len; i++) if (g_array_index(M.lineas, Linea, i).es_borde == borde) trazar(cr, &v, &g_array_index(M.lineas, Linea, i));
        tinta(cr, borde ? 0.35 : 0.75);
        cairo_set_line_width(cr, borde ? 0.6 : 0.9);
        cairo_stroke(cr);
    }
    double paso = paso_anillos();
    cairo_set_line_width(cr, 0.7);
    tinta(cr, 0.5);
    const double raya[] = { 4, 4 };
    cairo_set_dash(cr, raya, 2, 0);
    for (double d = paso; d < M.alcance - 1; d += paso) { cairo_new_sub_path(cr); cairo_arc(cr, v.x, v.y, d * v.px, 0, 2 * G_PI); }
    for (int r = 0; r < 360; r += 30) { cairo_move_to(cr, v.x + 12 * sin(r * RAD), v.y - 12 * cos(r * RAD)); cairo_line_to(cr, v.x + v.r * sin(r * RAD), v.y - v.r * cos(r * RAD)); }
    cairo_stroke(cr);
    cairo_set_dash(cr, NULL, 0, 0);

    if (gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(M.ver_contactos))) {
        const Registro *g = contactos_registro();
        for (int k = 0; k < g->n; k++) {
            double la, lo;
            if (!locator_a_coord(contacto_dar(&g->v[k], "GRIDSQUARE"), &la, &lo)) continue;
            a_pantalla(&v, la, lo, &x, &y, &km);
            if (km > M.alcance) continue;
            if (contacto_es_escucha(&g->v[k])) punto(cr, x, y, 3.5, 0.10, 0.50, 0.35); else punto(cr, x, y, 3.5, 0.10, 0.35, 0.80);
        }
    }
    if (M.hay) {
        a_pantalla(&v, M.lat, M.lon, &x, &y, &km);
        double r = geo_rumbo(v.e->lat, v.e->lon, M.lat, M.lon) * RAD;
        if (M.a->aj.nocturna) cairo_set_source_rgb(cr, 1, 0.15, 0.15); else cairo_set_source_rgb(cr, 0.80, 0.15, 0.10);
        cairo_set_line_width(cr, 2);
        cairo_move_to(cr, v.x, v.y);
        cairo_line_to(cr, x, y);
        cairo_stroke(cr);
        cairo_set_line_width(cr, 1.5);
        const double corta[] = { 7, 5 };              /* el camino largo sale para el otro lado y entra por el borde */
        cairo_set_dash(cr, corta, 2, 0);
        cairo_move_to(cr, v.x, v.y);
        cairo_line_to(cr, v.x - v.r * sin(r), v.y + v.r * cos(r));
        if (km < M.alcance) { cairo_move_to(cr, x, y); cairo_line_to(cr, v.x + v.r * sin(r), v.y - v.r * cos(r)); }
        cairo_stroke(cr);
        cairo_set_dash(cr, NULL, 0, 0);
        if (km <= M.alcance) punto(cr, x, y, 5, 0.80, 0.15, 0.10);
    }
    double sla, slo;
    geo_subsolar(t, &sla, &slo);
    a_pantalla(&v, sla, slo, &x, &y, &km);
    if (km < M.alcance) punto(cr, x, y, 7, 0.95, 0.72, 0.10);
    punto(cr, v.x, v.y, 4, 0.05, 0.05, 0.05);
    tinta(cr, 0.85);
    for (double d = paso; d < M.alcance * 0.95; d += paso) {
        g_snprintf(b, sizeof b, "%.0f km", d);
        tinta(cr, 0.85);
        texto(cr, b, v.x + d * v.px * sin(15 * RAD), v.y - d * v.px * cos(15 * RAD), 10, 0.5, FALSE, TRUE);
    }
    cairo_restore(cr);
    cairo_new_path(cr);
    cairo_arc(cr, v.x, v.y, v.r, 0, 2 * G_PI);
    tinta(cr, 0.8);
    cairo_set_line_width(cr, 1.2);
    cairo_stroke(cr);
    for (int r = 0; r < 360; r += 10) {
        double s = sin(r * RAD), c = cos(r * RAD), l = r % 30 ? 4 : 8;
        cairo_move_to(cr, v.x + v.r * s, v.y - v.r * c);
        cairo_line_to(cr, v.x + (v.r + l) * s, v.y - (v.r + l) * c);
        cairo_stroke(cr);
        if (r % 30) continue;
        if (r % 90) g_snprintf(b, sizeof b, "%d", r); else g_strlcpy(b, !r ? _("N") : r == 90 ? _("E") : r == 180 ? _("S") : _("O"), sizeof b);
        texto(cr, b, v.x + (v.r + 17) * s, v.y - (v.r + 17) * c, r % 90 ? 11 : 13, 0.5, r % 90 == 0, FALSE);
    }
}

static gboolean al_dibujar(GtkWidget *w, GdkEventExpose *e, gpointer nada)
{
    cairo_t *cr = gdk_cairo_create(w->window);
    gdk_cairo_region(cr, e->region);
    cairo_clip(cr);
    dibujar(cr, w->allocation.width, w->allocation.height);
    cairo_destroy(cr);
    return TRUE;
}

/* ---- el destino ---- */

static void hora(double t, char *b, size_t n)
{
    time_t x = (time_t)(t + 30);
    struct tm m;
    gmtime_r(&x, &m);
    strftime(b, n, "%H:%M", &m);
}

static void agregar_sol(GString *s, const char *de, double lat, double lon)
{
    double t = (double)time(NULL), al = geo_altura_sol(t, lat, lon), sale, pone;
    char a[8], b[8];
    geo_proximo_sol(t, lat, lon, &sale, &pone);
    char *m = g_markup_printf_escaped("\n\n<b>%s</b>\n", de);
    g_string_append(s, m);
    g_free(m);
    g_string_append(s, al > 0 ? _("Es de día") : al > -CREPUSCULO ? _("Está en la línea gris") : _("Es de noche"));
    g_string_append_printf(s, _(", el Sol a %.0f°"), al);
    if (isfinite(sale) && isfinite(pone)) {
        hora(sale, a, sizeof a);
        hora(pone, b, sizeof b);
        g_string_append_c(s, '\n');
        if (sale < pone) g_string_append_printf(s, _("Sale %s, se pone %s UTC"), a, b); else g_string_append_printf(s, _("Se pone %s, sale %s UTC"), b, a);
    }
}

static void poner_dato(void)
{
    const Estacion *e = centro();
    GString *s = g_string_new(NULL);
    char l[12];
    if (!e) g_string_append(s, _("Falta la ubicación de tu estación."));
    else if (!M.hay) g_string_append(s, _("Hacé clic en el mapa, o escribí un destino."));
    else {
        double km = geo_distancia(e->lat, e->lon, M.lat, M.lon), r = geo_rumbo(e->lat, e->lon, M.lat, M.lon);
        char *n = g_markup_printf_escaped("<big><b>%s</b></big>\n", *M.nombre ? M.nombre : coord_a_locator(M.lat, M.lon, 6, l, sizeof l));
        g_string_append(s, n);
        g_free(n);
        g_string_append_printf(s, "%.2f°, %.2f°", M.lat, M.lon);
        if (*M.nombre) g_string_append_printf(s, "  %s", coord_a_locator(M.lat, M.lon, 4, l, sizeof l));
        n = g_markup_printf_escaped("\n\n<b>%s</b>\n", _("Camino corto"));
        g_string_append(s, n);
        g_free(n);
        g_string_append_printf(s, _("rumbo %.0f°, %.0f km"), r, km);
        n = g_markup_printf_escaped("\n<b>%s</b>\n", _("Camino largo"));
        g_string_append(s, n);
        g_free(n);
        g_string_append_printf(s, _("rumbo %.0f°, %.0f km"), fmod(r + 180, 360), 2 * MEDIA_VUELTA - km);
        agregar_sol(s, _("En el destino"), M.lat, M.lon);
    }
    if (e) agregar_sol(s, _("En tu estación"), e->lat, e->lon);
    gtk_label_set_markup(GTK_LABEL(M.dato), s->str);
    g_string_free(s, TRUE);
}

static void elegir(double lat, double lon, const char *nombre)
{
    M.hay = 1;
    M.lat = lat;
    M.lon = lon;
    g_strlcpy(M.nombre, nombre, sizeof M.nombre);
    poner_dato();
    gtk_widget_queue_draw(M.area);
}

/* Un localizador, dos coordenadas separadas por coma, o un indicativo que esté en el registro con su localizador. */
static void al_ir(GtkEntry *e, gpointer nada)
{
    char *t = g_strstrip(g_strdup(gtk_entry_get_text(e)));
    double la, lo;
    char *c = strchr(t, ',');
    int ok = 0;
    if (!*t) { M.hay = 0; poner_dato(); gtk_widget_queue_draw(M.area); g_free(t); return; }
    if (c) {
        char *a = g_strndup(t, (gsize)(c - t));
        ok = leer_coordenada(a, 1, &la) && leer_coordenada(c + 1, 0, &lo);
        g_free(a);
        if (ok) elegir(la, lo, "");
    } else if ((ok = locator_a_coord(t, &la, &lo))) elegir(la, lo, "");
    const Registro *r = contactos_registro();
    for (int k = r->n - 1; k >= 0 && !ok; k--)
        if (!g_ascii_strcasecmp(contacto_dar(&r->v[k], "CALL"), t) && locator_a_coord(contacto_dar(&r->v[k], "GRIDSQUARE"), &la, &lo)) { ok = 1; elegir(la, lo, contacto_dar(&r->v[k], "CALL")); }
    if (ok) app_estado(M.a, " ");
    else { app_estado(M.a, _("No entiendo ese destino. Un localizador (JN18), coordenadas (48.85, 2.35) o un indicativo de tus contactos con localizador.")); gdk_beep(); }
    g_free(t);
}

static gboolean al_apretar(GtkWidget *w, GdkEventButton *e, gpointer nada)
{
    Vista v;
    double la, lo, x, y, mejor = 7;
    const char *nombre = "";
    gtk_widget_grab_focus(w);
    if (e->button != 1 || e->type != GDK_BUTTON_PRESS || !vista(&v) || !de_pantalla(&v, e->x, e->y, &la, &lo)) return FALSE;
    if (gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(M.ver_contactos))) {
        const Registro *g = contactos_registro();
        for (int k = 0; k < g->n; k++) {
            double a, o;
            if (!locator_a_coord(contacto_dar(&g->v[k], "GRIDSQUARE"), &a, &o)) continue;
            a_pantalla(&v, a, o, &x, &y, NULL);
            if (hypot(x - e->x, y - e->y) >= mejor) continue;
            mejor = hypot(x - e->x, y - e->y);
            la = a;
            lo = o;
            nombre = contacto_dar(&g->v[k], "CALL");
        }
    }
    elegir(la, lo, nombre);
    return TRUE;
}

static gboolean al_mover(GtkWidget *w, GdkEventMotion *e, gpointer nada)
{
    Vista v;
    double la, lo;
    char l[12];
    int x, y;
    if (e->is_hint) gdk_window_get_pointer(w->window, &x, &y, NULL); else { x = (int)e->x; y = (int)e->y; }
    if (!vista(&v) || !de_pantalla(&v, x, y, &la, &lo)) return FALSE;
    app_estado(M.a, _("%s   %.1f°, %.1f°   rumbo %.0f°   %.0f km"), coord_a_locator(la, lo, 4, l, sizeof l), la, lo, geo_rumbo(v.e->lat, v.e->lon, la, lo), geo_distancia(v.e->lat, v.e->lon, la, lo));
    return FALSE;
}

void mapadx_zoom(double factor)
{
    M.alcance = CLAMP(M.alcance * factor, ALCANCE_MIN, MEDIA_VUELTA);
    gtk_widget_queue_draw(M.area);
}

static gboolean al_rodar(GtkWidget *w, GdkEventScroll *e, gpointer nada)
{
    if (e->direction == GDK_SCROLL_UP) mapadx_zoom(0.8); else if (e->direction == GDK_SCROLL_DOWN) mapadx_zoom(1.25);
    return TRUE;
}

void mapadx_redibujar(void)
{
    if (!M.area) return;
    poner_dato();
    gtk_widget_queue_draw(M.area);
}

static void al_tildar(GtkWidget *w, gpointer nada) { gtk_widget_queue_draw(M.area); }
static gboolean cada_minuto(gpointer nada) { if (gtk_widget_get_mapped(M.area)) mapadx_redibujar(); return TRUE; }
static void al_mostrar(GtkWidget *w, gpointer nada) { poner_dato(); }

static void al_guardar(GtkButton *b, gpointer nada)
{
    GtkWidget *d = gtk_file_chooser_dialog_new(_("Guardar el mapa"), GTK_WINDOW(M.a->win), GTK_FILE_CHOOSER_ACTION_SAVE, GTK_STOCK_CANCEL, GTK_RESPONSE_CANCEL, GTK_STOCK_SAVE, GTK_RESPONSE_OK, NULL);
    gtk_file_chooser_set_current_folder(GTK_FILE_CHOOSER(d), g_get_home_dir());
    gtk_file_chooser_set_current_name(GTK_FILE_CHOOSER(d), "mapa-dx.png");
    gtk_file_chooser_set_do_overwrite_confirmation(GTK_FILE_CHOOSER(d), TRUE);
    char *r = gtk_dialog_run(GTK_DIALOG(d)) == GTK_RESPONSE_OK ? gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(d)) : NULL;
    gtk_widget_destroy(d);
    if (!r) return;
    int an = M.area->allocation.width, al = M.area->allocation.height;
    cairo_surface_t *s = cairo_image_surface_create(CAIRO_FORMAT_RGB24, an, al);
    cairo_t *cr = cairo_create(s);
    dibujar(cr, an, al);
    cairo_destroy(cr);
    int ok = cairo_surface_write_to_png(s, r) == CAIRO_STATUS_SUCCESS;
    cairo_surface_destroy(s);
    app_estado(M.a, ok ? _("Mapa guardado en %s") : _("No se pudo escribir %s"), r);
    g_free(r);
}

GtkWidget *mapadx_crear(App *a)
{
    GtkWidget *h = gtk_hbox_new(FALSE, 0), *v = gtk_vbox_new(FALSE, 6), *l = gtk_label_new_with_mnemonic(_("_Destino:"));
    M.a = a;
    M.alcance = MEDIA_VUELTA;
    leer_mapa();
    M.area = gtk_drawing_area_new();
    gtk_widget_set_size_request(M.area, 380, 380);
    gtk_widget_set_can_focus(M.area, TRUE);
    gtk_widget_add_events(M.area, GDK_BUTTON_PRESS_MASK | GDK_POINTER_MOTION_MASK | GDK_POINTER_MOTION_HINT_MASK | GDK_SCROLL_MASK);
    g_signal_connect(M.area, "expose-event", G_CALLBACK(al_dibujar), NULL);
    g_signal_connect(M.area, "button-press-event", G_CALLBACK(al_apretar), NULL);
    g_signal_connect(M.area, "motion-notify-event", G_CALLBACK(al_mover), NULL);
    g_signal_connect(M.area, "scroll-event", G_CALLBACK(al_rodar), NULL);
    g_signal_connect(M.area, "map", G_CALLBACK(al_mostrar), NULL);
    gtk_box_pack_start(GTK_BOX(h), M.area, TRUE, TRUE, 0);

    gtk_container_set_border_width(GTK_CONTAINER(v), 8);
    M.destino = gtk_entry_new();
    gtk_widget_set_tooltip_text(M.destino, _("Un localizador (JN18), coordenadas (48.85, 2.35) o un indicativo de tus contactos. Enter lo busca"));
    gtk_label_set_mnemonic_widget(GTK_LABEL(l), M.destino);
    gtk_misc_set_alignment(GTK_MISC(l), 0, 0.5);
    g_signal_connect(M.destino, "activate", G_CALLBACK(al_ir), NULL);
    M.dato = gtk_label_new(NULL);
    gtk_misc_set_alignment(GTK_MISC(M.dato), 0, 0);
    gtk_label_set_line_wrap(GTK_LABEL(M.dato), TRUE);
    gtk_widget_set_size_request(M.dato, 214, -1);
    M.ver_contactos = gtk_check_button_new_with_mnemonic(_("_Mis contactos y escuchas"));
    gtk_widget_set_tooltip_text(M.ver_contactos, _("Los que tienen localizador. Azul: contactos; verde: escuchas"));
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(M.ver_contactos), TRUE);
    g_signal_connect(M.ver_contactos, "toggled", G_CALLBACK(al_tildar), NULL);
    M.guardar = gtk_button_new_with_mnemonic(_("_Guardar el mapa…"));
    g_signal_connect(M.guardar, "clicked", G_CALLBACK(al_guardar), NULL);
    gtk_box_pack_start(GTK_BOX(v), l, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(v), M.destino, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(v), M.dato, TRUE, TRUE, 4);
    gtk_box_pack_start(GTK_BOX(v), M.ver_contactos, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(v), M.guardar, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(h), v, FALSE, FALSE, 0);
    g_timeout_add_seconds(60, cada_minuto, NULL);
    return h;
}
