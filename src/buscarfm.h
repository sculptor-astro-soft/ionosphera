/* Ionosphera — buscar emisoras de FM lejanas para oír meteoros (ver buscarfm.c).
 * Copyright (C) 2026 Santiago Roland, Sculptor Astro Soft. GPL v3 o posterior. */
#ifndef IONO_BUSCARFM_H
#define IONO_BUSCARFM_H
#include "app.h"
#include "../core/meteoros.h"
/* Abre el cuadro. 1 si se eligió una: llena nombre y t. `lluvia` y t0 (0 UTC del día) son para comparar los reflejos. */
int buscarfm(App *a, const Estacion *e, int lluvia, double t0, char *nombre, int n, Transmisor *t);
#endif
