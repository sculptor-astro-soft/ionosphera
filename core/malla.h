/* Un campo sobre el mundo (MUF, absorción, aurora), como lo publica propagation-model: un JSON con latitudes,
 * longitudes y valores en grilla pareja.
 * Copyright (C) 2026 Santiago Roland, Sculptor Astro Soft. GPL v3 o posterior. */
#ifndef IONO_MALLA_H
#define IONO_MALLA_H

#include "json.h"

typedef struct {
    int    nlat, nlon;                 /* 0: sin nada */
    double lat0, dlat, lon0, dlon;     /* la primera fila es la de más al sur */
    float *v;                          /* nlat × nlon; NAN, sin dato */
    double dato;                       /* para cuándo vale; segundos desde 1970, UTC */
    int    plazo;                      /* horas de pronóstico; −1 si no es un pronóstico */
    int    experimental;
    char   corrida[20], fuente[120];
} Malla;

void malla_liberar(Malla *m);

/* 1, se leyó. −1, el servicio avisa que no hay dato: queda vacía, porque lo viejo ya no vale. 0, no se entiende: queda
 * lo que había. */
int malla_leer(Malla *m, const JVal *j, const char *campo);

/* El valor en un lugar, interpolado entre los cuatro vecinos; NAN si a alguno le falta. Da la vuelta en los 180°. */
double malla_valor(const Malla *m, double lat, double lon);

/* Las bandas de aficionado de HF (la más alta primero) que quedan por debajo de una MUF: índice de la más alta en
 * MALLA_BANDA, o −1. `margen`: la parte de la MUF que se usa, 0,85 para la frecuencia óptima de trabajo. */
#define MALLA_N_BANDAS 9
typedef struct { const char *nombre; double mhz; } BandaMalla;
extern const BandaMalla MALLA_BANDA[MALLA_N_BANDAS];
int malla_banda(double muf, double margen);

#endif
