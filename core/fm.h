/* Emisoras de FM lejanas para oír meteoros: lee las listas oficiales y busca frecuencias libres donde está la estación.
 * Copyright (C) 2026 Santiago Roland, Sculptor Astro Soft. GPL v3 o posterior.
 *
 * Cada país tiene su lector, y todos llenan la misma lista: para sumar un país alcanza con escribir el suyo. Sin GTK ni GLib. */
#ifndef IONO_FM_H
#define IONO_FM_H

#include <stddef.h>

typedef struct {
    double mhz, kw;                     /* potencia radiada; 0 si no se sabe */
    double lat, lon;
    int    emite;                       /* 1: figura una estación; 0: solo un canal previsto, que puede no usarse */
    char   lugar[64], pais[3];
} Fm;
typedef struct { Fm *v; int n, cabe; } ListaFm;

/* PBFM.csv, del Plano Básico de Anatel (Brasil). La potencia se limita a la máxima de la clase, según el Ato 8104/2022: el plan
 * trae algunas mayores, hasta 1468 kW, que no se toman. Devuelven cuántas sumaron. */
int  fm_sumar_anatel(ListaFm *l, const char *csv, size_t n);
/* La titularidad de servicios de la URSEC (Uruguay): sin potencia, y con el lugar aproximado a la localidad. */
int  fm_sumar_ursec(ListaFm *l, const char *csv, size_t n);
void fm_liberar(ListaFm *l);

#define FM_CERCA  500.0                 /* km: más cerca, se puede oír sin meteoros */
#define FM_LEJOS 1800.0                 /* más lejos, casi no hay cielo común a la altura de los rastros */

typedef struct {
    double mhz;
    int    cuantas;                     /* las que sirven en esa frecuencia */
    int    cual;                        /* la de más potencia, en la lista */
} FmLibre;

/* Las frecuencias que ninguna emisora conocida ocupa cerca y que tienen alguna a la distancia justa. Primero, la de más
 * potencia. Se da por ocupada con una en la misma a menos de 250 km (80, si es de menos de 1 kW), o en una vecina, hasta
 * 200 kHz, a menos de 100 (30). Son distancias prudentes, no un cálculo de cobertura. Devuelve cuántas. */
int fm_libres(const ListaFm *l, double lat, double lon, FmLibre *v, int max);

#endif
