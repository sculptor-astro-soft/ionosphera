/* Ionosphera — la costa del mundo, para los mapas comunes (longitud a lo ancho y latitud a lo alto).
 * Copyright (C) 2026 Santiago Roland, Sculptor Astro Soft. GPL v3 o posterior. */
#ifndef IONO_MUNDO_H
#define IONO_MUNDO_H
#include <gtk/gtk.h>
/* Traza la costa en el rectángulo, con el color y el grosor que ya tenga cr. */
void mundo_costa(cairo_t *cr, double x, double y, double w, double h);

/* El planisferio, para «Onda corta» y «Mis estaciones». */
typedef struct { double x, y, w, h; } Marco;
#define MUNDO_X(m, lon) ((m).x + ((lon) + 180) / 360 * (m).w)
#define MUNDO_Y(m, lat) ((m).y + (90 - (lat)) / 180 * (m).h)
void mundo_fondo(cairo_t *cr, Marco m, double t);                       /* con la noche en t; NAN, sin ella */
void mundo_camino(cairo_t *cr, Marco m, double lat0, double lon0, double lat1, double lon1);        /* el corto */
typedef enum { PUNTO_ELEGIDO, PUNTO_SOBRE, PUNTO_COMUN, PUNTO_PROPIO } Punto;
void mundo_punto(cairo_t *cr, double x, double y, Punto que);
/* El mundo visto desde un lugar: a cada punto se llega saliendo con el rumbo que muestra el dibujo, con el norte arriba. */
void mundo_acimutal(cairo_t *cr, double cx, double cy, double r, double lat0, double lon0);
void mundo_acimutal_punto(double cx, double cy, double r, double lat0, double lon0, double lat, double lon, double *x, double *y);
#endif
