/* Ionosphera — lo básico para dibujar tarjetas y gráficos (ver dibujo.h).
 * Copyright (C) 2026 Santiago Roland, Sculptor Astro Soft. GPL v3 o posterior. */
#include "dibujo.h"

#include <math.h>

void color(D *d, double r, double g, double b)
{
    cairo_set_source_rgb(d->cr, r, g, b);
}

/* 0 papel, 1 tinta. */
void tinta(D *d, double fuerza)
{
    cairo_set_source_rgb(d->cr, 1 - 0.92 * fuerza, 1 - 0.92 * fuerza, 1 - 0.88 * fuerza);
}

/* alin: 0 izquierda, 1 centro, 2 derecha. y es el medio. Devuelve el ancho. */
double texto(D *d, const char *t, double x, double y, int tam, int alin, gboolean negrita)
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

double parrafo(D *d, const char *t, double x, double y, double ancho, int tam)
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

void marco(D *d, double x, double y, double w, double h, const char *titulo)
{
    tinta(d, 0.95);
    texto(d, titulo, x, y - 11, 12, 0, TRUE);
    cairo_rectangle(d->cr, x + 0.5, y + 0.5, w, h);
    tinta(d, 0.4);
    cairo_set_line_width(d->cr, 1);
    cairo_stroke(d->cr);
}
