/* Ionosphera — lo básico para dibujar tarjetas y gráficos, siempre sobre papel blanco.
 * Copyright (C) 2026 Santiago Roland, Sculptor Astro Soft. GPL v3 o posterior. */
#ifndef IONO_DIBUJO_H
#define IONO_DIBUJO_H
#include <gtk/gtk.h>

typedef struct { cairo_t *cr; GtkWidget *w; } D;

void   color(D *d, double r, double g, double b);
void   tinta(D *d, double fuerza);                     /* 0, papel; 1, tinta */
/* alin: 0 izquierda, 1 centro, 2 derecha. y es el medio. Devuelve el ancho. */
double texto(D *d, const char *t, double x, double y, int tam, int alin, gboolean negrita);
double parrafo(D *d, const char *t, double x, double y, double ancho, int tam);        /* y es el borde de arriba; devuelve el alto */
void   marco(D *d, double x, double y, double w, double h, const char *titulo);

#endif
