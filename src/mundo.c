/* Ionosphera — la costa del mundo (ver mundo.h). Natural Earth 1:110m, dominio público.
 * Copyright (C) 2026 Santiago Roland, Sculptor Astro Soft. GPL v3 o posterior. */
#include "mundo.h"
#include "app.h"
#include "../core/geo.h"

#include <math.h>
#include <string.h>

static GPtrArray *costa;                 /* de GArray de puntos (lon, lat) */

static void leer_costa(void)
{
    char *r = g_build_filename(dir_datos(), "map", "world.txt", NULL), *t = NULL;
    costa = g_ptr_array_new();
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
            g_ptr_array_add(costa, a);
            g_strfreev(q);
        }
        g_strfreev(l);
    }
    g_free(t);
    g_free(r);
}

void mundo_costa(cairo_t *cr, double x, double y, double w, double h)
{
    if (!costa) leer_costa();
    for (guint i = 0; i < costa->len; i++) {
        const GArray *a = g_ptr_array_index(costa, i);
        const double (*c)[2] = (const double (*)[2])(const void *)a->data;
        for (guint k = 0; k < a->len; k++) {
            double px = x + (c[k][0] + 180) / 360 * w, py = y + (90 - c[k][1]) / 180 * h;
            if (k) cairo_line_to(cr, px, py); else cairo_move_to(cr, px, py);
        }
        cairo_stroke(cr);
    }
}

void mundo_fondo(cairo_t *cr, Marco m, double t)
{
    cairo_rectangle(cr, m.x, m.y, m.w, m.h);
    cairo_set_source_rgb(cr, 0.98, 0.97, 0.90);
    cairo_fill(cr);
    if (isfinite(t)) {
        /* la noche: el borde sale de la latitud en que el Sol está en el horizonte, para cada longitud */
        double la0, lo0;
        geo_subsolar(t, &la0, &lo0);
        double z = fabs(la0) < 0.05 ? (la0 < 0 ? -0.05 : 0.05) : la0;
        cairo_move_to(cr, m.x, z > 0 ? m.y + m.h : m.y);
        for (int k = 0; k <= 180; k++) { double lo = -180 + 2.0 * k; cairo_line_to(cr, MUNDO_X(m, lo), MUNDO_Y(m, atan(-cos((lo - lo0) * G_PI / 180) / tan(z * G_PI / 180)) * 180 / G_PI)); }
        cairo_line_to(cr, m.x + m.w, z > 0 ? m.y + m.h : m.y);
        cairo_close_path(cr);
        cairo_set_source_rgb(cr, 0.78, 0.81, 0.87);
        cairo_fill(cr);
    }
    cairo_set_line_width(cr, 0.8);
    cairo_set_source_rgb(cr, 0.40, 0.40, 0.43);
    mundo_costa(cr, m.x, m.y, m.w, m.h);
    cairo_rectangle(cr, m.x + 0.5, m.y + 0.5, m.w - 1, m.h - 1);
    cairo_stroke(cr);
}

void mundo_camino(cairo_t *cr, Marco m, double lat0, double lon0, double lat1, double lon1)
{
    double km = geo_distancia(lat0, lon0, lat1, lon1), r = geo_rumbo(lat0, lon0, lat1, lon1), la, lo, antes = lon0;
    cairo_move_to(cr, MUNDO_X(m, lon0), MUNDO_Y(m, lat0));
    for (int k = 1; k <= 90; k++) {
        geo_destino(lat0, lon0, r, km * k / 90, &la, &lo);
        if (fabs(lo - antes) > 180) cairo_move_to(cr, MUNDO_X(m, lo), MUNDO_Y(m, la)); else cairo_line_to(cr, MUNDO_X(m, lo), MUNDO_Y(m, la));
        antes = lo;
    }
    cairo_set_line_width(cr, 1.5);
    cairo_set_source_rgb(cr, 0.10, 0.30, 0.85);
    cairo_stroke(cr);
}

void mundo_punto(cairo_t *cr, double x, double y, Punto que)
{
    static const struct { double r, c[3], borde[3], ancho; } P[] = {
        { 7, { 0.80, 0.20, 0.05 }, { 1, 1, 1 }, 2 }, { 7, { 1, 0.80, 0.10 }, { 0.15, 0.15, 0.15 }, 2 }, { 4, { 0.80, 0.35, 0.10 }, { 1, 1, 1 }, 1 }, { 4, { 0.10, 0.30, 0.85 }, { 1, 1, 1 }, 0 } };
    cairo_new_path(cr);
    cairo_arc(cr, x, y, P[que].r, 0, 2 * G_PI);
    cairo_set_source_rgb(cr, P[que].c[0], P[que].c[1], P[que].c[2]);
    cairo_fill_preserve(cr);
    cairo_set_source_rgb(cr, P[que].borde[0], P[que].borde[1], P[que].borde[2]);
    cairo_set_line_width(cr, P[que].ancho);
    if (P[que].ancho > 0) cairo_stroke(cr); else cairo_new_path(cr);
}

void mundo_acimutal_punto(double cx, double cy, double r, double lat0, double lon0, double lat, double lon, double *x, double *y)
{
    double d = geo_distancia(lat0, lon0, lat, lon) / MEDIA_VUELTA * r, a = geo_rumbo(lat0, lon0, lat, lon) * G_PI / 180;
    *x = cx + d * sin(a);
    *y = cy - d * cos(a);
}

void mundo_acimutal(cairo_t *cr, double cx, double cy, double r, double lat0, double lon0)
{
    if (!costa) leer_costa();
    cairo_arc(cr, cx, cy, r, 0, 2 * G_PI);
    cairo_set_source_rgb(cr, 0.98, 0.97, 0.90);
    cairo_fill(cr);
    cairo_set_line_width(cr, 0.6);
    cairo_set_source_rgb(cr, 0.80, 0.79, 0.74);
    for (int k = 0; k < 8; k++) { cairo_move_to(cr, cx, cy); cairo_line_to(cr, cx + r * sin(k * G_PI / 4), cy - r * cos(k * G_PI / 4)); }
    cairo_stroke(cr);
    cairo_arc(cr, cx, cy, r / 2, 0, 2 * G_PI);
    cairo_stroke(cr);
    cairo_set_source_rgb(cr, 0.40, 0.40, 0.43);
    for (guint i = 0; i < costa->len; i++) {
        const GArray *a = g_ptr_array_index(costa, i);
        const double (*c)[2] = (const double (*)[2])(const void *)a->data;
        double x = 0, y = 0, ax, ay;
        for (guint k = 0; k < a->len; k++) {
            ax = x; ay = y;
            mundo_acimutal_punto(cx, cy, r, lat0, lon0, c[k][1], c[k][0], &x, &y);
            /* cerca de las antípodas dos puntos vecinos caen en lados opuestos del borde */
            if (k && hypot(x - ax, y - ay) < r / 3) cairo_line_to(cr, x, y); else cairo_move_to(cr, x, y);
        }
        cairo_stroke(cr);
    }
    cairo_arc(cr, cx, cy, r, 0, 2 * G_PI);
    cairo_stroke(cr);
}
