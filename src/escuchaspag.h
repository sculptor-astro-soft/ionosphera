/* Ionosphera — la pestaña «Mis estaciones» (ver escuchaspag.c).
 * Copyright (C) 2026 Santiago Roland, Sculptor Astro Soft. GPL v3 o posterior. */
#ifndef IONO_ESCUCHASPAG_H
#define IONO_ESCUCHASPAG_H
#include "app.h"
#include "../core/emisoras.h"
GtkWidget *escuchas_lista(App *a);              /* las tarjetas, para la barra izquierda; primero esta */
GtkWidget *escuchas_pagina(void);
int  escuchas_marcada(const Emisora *m);        /* en esta sesión */
void escuchas_marcar(const Emisora *m, int si);
void escuchas_anotar(const Emisora *m);         /* la marca y abre la pestaña en ella */
void escuchas_al_ver(void);
void escuchas_estacion_cambio(void);
void escuchas_terminar(void);                   /* escribe lo que falte */
#endif
