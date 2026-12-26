/* Clima espacial: lee los JSON que publica NOAA SWPC y calcula la absorción en la capa D.
 * Copyright (C) 2026 Santiago Roland, Sculptor Astro Soft. GPL v3 o posterior.
 *
 * Cada lector devuelve 1 si el archivo sirve. Si no, no toca lo que ya había. Las horas son segundos desde 1970, UTC. */
#ifndef IONO_CLIMA_H
#define IONO_CLIMA_H

#include <stddef.h>
#include "json.h"

typedef struct { double t, v; } Medida;                 /* v NAN: sin dato */
typedef struct { double t, kp; int pronostico; } KpTramo;      /* tres horas desde t; pronostico: todo lo que NOAA no da por medido */

typedef struct {
    int    hay;
    double t;                       /* de cuándo es */
    int    r, s, g;                 /* 0 a 5; -1 si no lo dice */
    int    p_r12, p_r3, p_s1;       /* probabilidad (%), en los pronósticos; -1 si no la dice */
} Escalas;

typedef struct {
    Medida  *rayos; int n_rayos;    /* GOES, 0,1–0,8 nm (W/m²), ordenadas */
    KpTramo *kp;    int n_kp;
    Escalas ayer, ahora, dia[3];    /* dia: hoy, mañana y pasado, según NOAA */
    Medida  velocidad, bt, bz, flujo;     /* km/s; nT; nT; 10,7 cm */
} Clima;

int  clima_leer_rayos(Clima *c, const JVal *j);
int  clima_leer_kp(Clima *c, const JVal *j);
int  clima_leer_escalas(Clima *c, const JVal *j);
int  clima_leer_velocidad(Clima *c, const JVal *j);
int  clima_leer_campo(Clima *c, const JVal *j);
int  clima_leer_flujo(Clima *c, const JVal *j);
/* ¿Es una medida? NOAA marca cada tramo: «observed», «estimated» (el que está en curso y los que faltan del día) o
 * «predicted». Solo vale el primero, y si el tramo ya terminó. */
int  kp_medido(const KpTramo *q, double ahora);
void clima_iniciar(Clima *c);
void clima_liberar(Clima *c);

/* "2026-12-25T16:23:00Z", con espacio o T, con o sin Z: siempre UTC. NAN si no se entiende. */
double leer_hora(const char *s);

/* La clase de una fulguración: "C3.2". */
const char *clase_rayos(double flujo, char *buf, size_t n);
/* El nivel de radio blackout de NOAA (0 a 5) de un flujo. */
int    nivel_r(double flujo);
/* La frecuencia más alta (MHz) que pierde 1 dB en un viaje vertical de ida y vuelta, por los rayos X (D-RAP de NOAA):
 * HAF = 10·log10(F) + 65 con el Sol en el cenit, por cos(χ)^0,75. 0 de noche. */
double haf(double flujo, double altura_sol);
/* Los dB que pierde, en ese mismo viaje, una frecuencia (MHz): van como f^-1,5. */
double absorcion_db(double haf_mhz, double mhz);

/* El promedio de manchas de 12 meses que pronostica NOAA para ese mes (predicted-solar-cycle.json). NAN si no está. */
double clima_manchas(const char *json, int anio, int mes);

#endif
