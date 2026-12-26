/* Ionosphera — la pestaña «Onda corta» (ver ondacorta.c).
 * Copyright (C) 2026 Santiago Roland, Sculptor Astro Soft. GPL v3 o posterior. */
#ifndef IONO_ONDACORTA_H
#define IONO_ONDACORTA_H
#include "app.h"
GtkWidget *ondacorta_buscador(App *a);      /* los filtros, para la barra izquierda; primero este */
GtkWidget *ondacorta_pagina(void);
void ondacorta_al_ver(void);                /* se abrió la pestaña */
void ondacorta_actualizar(void);
void ondacorta_estacion_cambio(void);
#endif
