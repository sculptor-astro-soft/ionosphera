/* Ionosphera — la pestaña «Onda corta» (ver ondacorta.c).
 * Copyright (C) 2026 Santiago Roland, Sculptor Astro Soft. GPL v3 o posterior. */
#ifndef IONO_ONDACORTA_H
#define IONO_ONDACORTA_H
#include "app.h"
#include "../core/emisoras.h"
#include "../core/escuchas.h"
GtkWidget *ondacorta_buscador(App *a);      /* los filtros, para la barra izquierda; primero este */
GtkWidget *ondacorta_pagina(void);
void ondacorta_al_ver(void);                /* se abrió la pestaña */
void ondacorta_actualizar(void);
void ondacorta_estacion_cambio(void);
const Emisora *ondacorta_buscar(const Contacto *c);     /* la misma emisión, en los horarios de ahora; NULL si no está */
double ondacorta_senal(const Contacto *c, double t);    /* estimada para ese momento, dB sobre el ruido; NAN si no se puede */
int  ondacorta_grado(double sr);                        /* 0 a 3 */
GdkPixbuf *ondacorta_barras(int grado, int elegida);    /* no se libera */
void ondacorta_marcas_cambio(void);
/* Para «Mis estaciones»: la lista de las otras emisiones de una emisora, y sus páginas. */
GtkWidget *ondacorta_otras(void);
void ondacorta_otras_de(const Contacto *c);             /* NULL: ninguna */
void ondacorta_abrir_web(const char *emisora);
void ondacorta_abrir_fuente(const Emisora *m);          /* NULL: EiBi */
#endif
