/* Constantes y macros que usa el motor de P.533. Escrito para Ionosphera, en lugar del Common.h original.
 * Copyright (C) 2026 Santiago Roland, Sculptor Astro Soft. GPL v3 o posterior. */
#ifndef COMMON_H
#define COMMON_H

#include <float.h>

#define MAX(x, y) (((x) > (y)) ? (x) : (y))
#define MIN(x, y) (((x) < (y)) ? (x) : (y))
#define max MAX
#define min MIN
#define TRUE 1
#define FALSE 0

#define PI 3.14159265358979323846
#define R0 6371.009                      /* radio medio de la Tierra (UGGI), km */
#define D2R 0.0174532925                 /* con estas cifras, para dar lo mismo que el programa de la UIT */
#define R2D 57.2957795
#define VofL 299792458.0                 /* velocidad de la luz, m/s */
#define TINYDB DBL_MIN_10_EXP            /* −307: «nada», en dB */
#define TOOBIG DBL_MAX

#endif
