/* Ionosphera — los íconos de la barra, en 24×24, con el criterio de la familia (sculptor_icons.h).
 * Copyright (C) 2026 Santiago Roland, Sculptor Astro Soft. GPL v3 o posterior. */
#include "app.h"
#include "sculptor_icons.h"

#include <math.h>

#define TINTA 0.1, 0.1, 0.15
#define AZUL 0.2, 0.4, 0.9
#define NARANJA 0.95, 0.5, 0.1
#define VERDE 0.1, 0.55, 0.2

static void linea(cairo_t *cr, double x0, double y0, double x1, double y1)
{
    cairo_move_to(cr, x0, y0);
    cairo_line_to(cr, x1, y1);
    cairo_stroke(cr);
}

/* La estación: una torre con sus ondas. */
static void i_estacion(cairo_t *cr)
{
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    cairo_set_source_rgb(cr, TINTA);
    cairo_set_line_width(cr, 1.5);
    linea(cr, 12, 8, 7.5, 21.5);
    linea(cr, 12, 8, 16.5, 21.5);
    cairo_set_line_width(cr, 1);
    linea(cr, 10.4, 13, 14.8, 17);
    linea(cr, 13.6, 13, 9.2, 17);
    cairo_set_source_rgb(cr, NARANJA);
    cairo_arc(cr, 12, 6.5, 2, 0, 2 * M_PI);
    cairo_fill(cr);
    cairo_set_source_rgb(cr, AZUL);
    cairo_set_line_width(cr, 1.5);
    for (int s = 0; s < 2; s++)
        for (int k = 0; k < 2; k++) {
            cairo_new_path(cr);
            cairo_arc(cr, 12, 6.5, 5 + 3.6 * k, s * M_PI - 0.75, s * M_PI + 0.75);
            cairo_stroke(cr);
        }
}

/* Cargar un plan: la regla de bandas y una flecha que entra. */
static void i_plan(cairo_t *cr)
{
    static const double C[3][3] = { { AZUL }, { NARANJA }, { VERDE } };
    for (int k = 0; k < 3; k++) {
        cairo_set_source_rgb(cr, C[k][0], C[k][1], C[k][2]);
        cairo_rectangle(cr, 2.5 + 6.5 * k, 14, 6, 6);
        cairo_fill(cr);
    }
    cairo_set_source_rgb(cr, TINTA);
    cairo_set_line_width(cr, 1);
    cairo_rectangle(cr, 2, 13.5, 20, 7);
    cairo_stroke(cr);
    cairo_set_line_width(cr, 2);
    linea(cr, 12, 2, 12, 8);
    cairo_move_to(cr, 8, 7);
    cairo_line_to(cr, 16, 7);
    cairo_line_to(cr, 12, 11.5);
    cairo_close_path(cr);
    cairo_fill(cr);
}

/* Todo el espectro: la regla con sus marcas y dos flechas. */
static void i_todo(cairo_t *cr)
{
    cairo_set_source_rgb(cr, TINTA);
    cairo_set_line_width(cr, 1.2);
    cairo_rectangle(cr, 1.6, 12.6, 20.8, 7);
    cairo_stroke(cr);
    for (int k = 0; k < 6; k++) linea(cr, 4.5 + 3 * k, 12.6, 4.5 + 3 * k, k % 2 ? 15.5 : 17);
    cairo_set_source_rgb(cr, AZUL);
    cairo_set_line_width(cr, 1.8);
    linea(cr, 4, 7, 20, 7);
    for (int s = -1; s <= 1; s += 2) {
        cairo_move_to(cr, 12 + s * 7, 3.5);
        cairo_line_to(cr, 12 + s * 10.5, 7);
        cairo_line_to(cr, 12 + s * 7, 10.5);
        cairo_close_path(cr);
        cairo_fill(cr);
    }
}

/* Visión nocturna: la luna, como en el resto de la familia. */
static void i_noche(cairo_t *cr)
{
    cairo_new_path(cr);
    cairo_arc(cr, 12, 12, 8.5, 0.35 * M_PI, 1.65 * M_PI);
    cairo_arc_negative(cr, 16.5, 12, 7.6, 1.52 * M_PI, 0.48 * M_PI);
    cairo_close_path(cr);
    cairo_set_source_rgb(cr, 0.75, 0.1, 0.1);
    cairo_fill_preserve(cr);
    cairo_set_source_rgb(cr, TINTA);
    cairo_set_line_width(cr, 1.1);
    cairo_stroke(cr);
}

void iconos_registrar(void)
{
    static const SculptorIcon I[] = { { "io-estacion", i_estacion }, { "io-plan", i_plan }, { "io-todo", i_todo }, { "io-noche", i_noche } };
    sculptor_icons_add(I, G_N_ELEMENTS(I));
}
