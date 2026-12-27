/* Ionosphera — los gráficos y la tabla de la pestaña «Solar» (ver solargraf.c).
 * Copyright (C) 2026 Santiago Roland, Sculptor Astro Soft. GPL v3 o posterior. */
#ifndef IONO_SOLARGRAF_H
#define IONO_SOLARGRAF_H
#include "dibujo.h"
#include "../core/solar.h"

enum { SOL_RAYOS, SOL_RAYOS_7, SOL_PROTONES, SOL_ELECTRONES, SOL_MES, SOL_CICLO, SOL_FLUJO, SOL_HISTORIA, N_SOL };

const char *solar_nombre(int cual);                     /* para la lista: ya traducido */
void solar_grafico(D *d, int cual, double x, double y, double w, double h, const Clima *c, const Solar *s);
void solar_regiones(D *d, double x, double y, double abajo, const Solar *s);
#endif
