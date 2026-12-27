/* Ionosphera — las pestañas del clima espacial (ver climapag.c).
 * Copyright (C) 2026 Santiago Roland, Sculptor Astro Soft. GPL v3 o posterior. */
#ifndef IONO_CLIMAPAG_H
#define IONO_CLIMAPAG_H
#include "app.h"
enum { CLIMA_SOLAR, CLIMA_GEO, CLIMA_IONO, N_CLIMA };
void clima_empezar(App *a);            /* una vez, antes de crear las pestañas */
GtkWidget *clima_crear(int cual);
void clima_actualizar(void);
void clima_redibujar(void);
char *clima_hace(double t);            /* «hace 5 min»; g_free */
#endif
