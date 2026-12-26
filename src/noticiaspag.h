/* Ionosphera — la pestaña «Noticias» (ver noticiaspag.c).
 * Copyright (C) 2026 Santiago Roland, Sculptor Astro Soft. GPL v3 o posterior. */
#ifndef IONO_NOTICIASPAG_H
#define IONO_NOTICIASPAG_H
#include "app.h"
GtkWidget *noticias_fuentes(App *a);        /* las fuentes, para la barra izquierda; primero esta */
GtkWidget *noticias_pagina(void);
void noticias_actualizar(void);
void abrir_enlace(const char *u);            /* en el navegador; solo http y https */
#endif
