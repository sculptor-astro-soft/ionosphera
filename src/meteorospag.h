/* Ionosphera — la pestaña «Meteoros» (ver meteorospag.c).
 * Copyright (C) 2026 Santiago Roland, Sculptor Astro Soft. GPL v3 o posterior. */
#ifndef IONO_METEOROSPAG_H
#define IONO_METEOROSPAG_H
#include "app.h"
GtkWidget *meteoros_tarjetas(App *a);           /* los días contados, para la barra izquierda; primero esta */
GtkWidget *meteoros_pagina(void);
void meteoros_al_ver(void);
void meteoros_estacion_cambio(void);
int  meteoros_tecla(guint k);                   /* 1 si la usó: mientras se cuenta */
void meteoros_terminar(void);                   /* cierra el conteo abierto */
#endif
