/* Medidas de antenas, de tablas calculadas con NEC-2 (tools/nec/tablas.py), y cuentas de líneas y potencias.
 * Copyright (C) 2026 Santiago Roland, Sculptor Astro Soft. GPL v3 o posterior.
 *
 * Las medidas son en el vacío y con conductor perfecto: el suelo, los mástiles y la aislación las corren. Sirven para
 * cortar un poco más largo y ajustar midiendo. Sin GTK ni GLib. */
#ifndef IONO_ANTENA_H
#define IONO_ANTENA_H

#include "bandas.h"

enum { A_DIPOLO, A_UVE120, A_UVE90, A_PLANO0, A_PLANO45, A_CUADRO, A_DELTA, A_YAGI3, A_YAGI5, N_ANTENAS };

typedef struct {
    double onda;                 /* m */
    double largo;                /* m. Dipolo y V: de punta a punta; vertical: el irradiante, y cada radial; lazos: el perímetro */
    int    n;                    /* elementos de una Yagi; 0 en las otras */
    double elemento[5], lugar[5];    /* m: largo de cada uno, y a qué distancia del reflector */
    double ohms;                 /* resistencia en resonancia */
    double dbi, atras_db;        /* de una Yagi: ganancia, y adelante/atrás. NAN en las otras */
} Antena;

/* f en Hz; diametro del conductor en mm; factor: cuánto acorta la aislación del alambre, 1 si está desnudo (0,8 a 1).
 * Devuelve 1; 0 si algo no vale; -1 si el conductor es demasiado grueso o fino para las tablas. */
int antena_calcular(int tipo, Hz f, double diametro, double factor, Antena *a);

double linea_largo(Hz f, double parte, double velocidad);     /* m: una parte de la onda dentro del cable */
double roe(double directa, double reflejada);                 /* 1 a infinito; NAN si no vale */
double perdida_retorno(double directa, double reflejada);     /* dB */
double pire(double watts, double linea_db, double dbi);       /* W, respecto de la isótropa */

#endif
