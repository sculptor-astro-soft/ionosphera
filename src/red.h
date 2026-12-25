/* Ionosphera — bajar archivos con curl o wget, de a uno, sin trabar la ventana.
 * Copyright (C) 2026 Santiago Roland, Sculptor Astro Soft. GPL v3 o posterior.
 *
 * Se manda solo el pedido: ni la ubicación ni el indicativo. El sitio ve la dirección IP, como con un navegador. */
#ifndef IONO_RED_H
#define IONO_RED_H

#include <glib.h>

/* Baja url a destino. Se baja a un temporal y `sirve` lo revisa: si no sirve, queda el que había. fin(ok) corre en el
 * bucle de GLib. Las dos funciones pueden ser NULL. */
typedef int  (*RedSirve)(const char *ruta, gpointer dato);
typedef void (*RedFin)(int ok, gpointer dato);
void red_bajar(const char *url, const char *destino, RedSirve sirve, RedFin fin, gpointer dato);
int  red_ocupada(void);
int  red_hay_programa(void);       /* 0 si no están curl ni wget */

#endif
