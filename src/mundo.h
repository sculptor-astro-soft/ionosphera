/* Ionosphera — la costa del mundo, para los mapas comunes (longitud a lo ancho y latitud a lo alto).
 * Copyright (C) 2026 Santiago Roland, Sculptor Astro Soft. GPL v3 o posterior. */
#ifndef IONO_MUNDO_H
#define IONO_MUNDO_H
#include <gtk/gtk.h>
/* Traza la costa en el rectángulo, con el color y el grosor que ya tenga cr. */
void mundo_costa(cairo_t *cr, double x, double y, double w, double h);
#endif
