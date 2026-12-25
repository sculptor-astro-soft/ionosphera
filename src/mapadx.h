/* Ionosphera — la pestaña «Mapa DX» (ver mapadx.c).
 * Copyright (C) 2026 Santiago Roland, Sculptor Astro Soft. GPL v3 o posterior. */
#ifndef IONO_MAPADX_H
#define IONO_MAPADX_H
#include "app.h"
GtkWidget *mapadx_crear(App *a);
void mapadx_zoom(double factor);
void mapadx_redibujar(void);                 /* cambió la estación, el tema o el registro */
#endif
