/* Ionosphera — los mapas del servicio propagation-model, en la pestaña «Ionosfera» (ver mapaspag.c).
 * Copyright (C) 2026 Santiago Roland, Sculptor Astro Soft. GPL v3 o posterior. */
#ifndef IONO_MAPASPAG_H
#define IONO_MAPASPAG_H
#include "app.h"
#include "dibujo.h"

void mapas_poner(App *a, GtkWidget *caja, GtkWidget *area);        /* los controles en la caja, y el mouse sobre el dibujo */
int  mapas_dibujar(D *d, double an, double al);                    /* 0: está elegida la absorción por rayos X, que no es de acá */
void mapas_actualizar(void);
void mapas_minuto(int solo);                                       /* cada minuto; solo: se puede bajar sin preguntar */
#endif
