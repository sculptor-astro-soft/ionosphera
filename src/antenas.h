/* Ionosphera — la pestaña «Antenas» (ver antenas.c).
 * Copyright (C) 2026 Santiago Roland, Sculptor Astro Soft. GPL v3 o posterior. */
#ifndef IONO_ANTENAS_H
#define IONO_ANTENAS_H
#include "app.h"
GtkWidget *antenas_crear(App *a);
void antenas_redibujar(void);
#endif
