/* Actividad solar: partículas, fulguraciones, regiones activas y el ciclo de manchas, de lo que publica NOAA SWPC.
 * Copyright (C) 2026 Santiago Roland, Sculptor Astro Soft. GPL v3 o posterior.
 *
 * Cada lector devuelve 1 si el archivo sirve. Si no, no toca lo que ya había. Las horas son segundos desde 1970, UTC. */
#ifndef IONO_SOLAR_H
#define IONO_SOLAR_H

#include "clima.h"
#include "json.h"

typedef struct { Medida *v; int n; } Serie;             /* ordenada; v NAN: sin dato */

typedef struct { double t; double manchas, flujo, area; int c, m, x; } DiaSolar;      /* c, m, x: fulguraciones; −1 y NAN, sin dato */
typedef struct { double t, flujo; } Fulguracion;        /* el máximo, en W/m² */
typedef struct {
    double t;                                           /* el día */
    int    numero;
    char   lugar[12], clase[8], magnetica[12];          /* vacías: sin manchas */
    int    area, manchas;                               /* millonésimas del hemisferio; −1, sin dato */
    int    pc, pm, px;                                  /* probabilidad (%) de cada clase de fulguración, ese día; −1, sin dato */
} Region;
typedef struct { double t; int activo, g1, g2, g3; } ProbGeo;                          /* %; g3: G3 o más */

typedef struct {
    Serie rayos;                                        /* 7 días */
    Serie protones[3];                                  /* más de 10, 50 y 100 MeV (partículas/cm²/s/sr) */
    Serie electrones;                                   /* más de 2 MeV */
    Serie manchas, manchas_suaves, flujo, flujo_suave;  /* por mes, medidas */
    Serie manchas_pron, flujo_pron;                     /* por mes, lo que pronostica NOAA */
    Fulguracion *ful;  int n_ful;
    Region      *reg;  int n_reg;                       /* las del último día publicado, primero las que tienen manchas */
    DiaSolar     dia[40]; int n_dia;
    ProbGeo      geo[3]; int n_geo;
} Solar;

void solar_iniciar(Solar *s);
void solar_liberar(Solar *s);

int solar_leer_rayos(Solar *s, const JVal *j);          /* xrays-7-day.json */
int solar_leer_protones(Solar *s, const JVal *j);       /* integral-protons-7-day.json */
int solar_leer_electrones(Solar *s, const JVal *j);     /* integral-electrons-7-day.json */
int solar_leer_fulguraciones(Solar *s, const JVal *j);  /* xray-flares-7-day.json */
int solar_leer_regiones(Solar *s, const JVal *j);       /* solar_regions.json */
int solar_leer_ciclo(Solar *s, const JVal *j);          /* observed-solar-cycle-indices.json */
int solar_leer_pronostico(Solar *s, const JVal *j);     /* predicted-solar-cycle.json */
int solar_leer_dias(Solar *s, const char *texto);       /* daily-solar-indices.txt */
int solar_leer_geo(Solar *s, const char *texto);        /* 3-day-geomag-forecast.txt */

/* El nivel de tormenta de radiación de NOAA (0 a 5), del flujo de protones de más de 10 MeV. */
int nivel_s(double flujo);

#endif
