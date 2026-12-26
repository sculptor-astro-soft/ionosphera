/* Ionosphera — un registro ADIF propio en el disco: se lee una vez y se escribe con cuidado de no pisar nada.
 * Copyright (C) 2026 Santiago Roland, Sculptor Astro Soft. GPL v3 o posterior. */
#ifndef IONO_ARCHIVO_H
#define IONO_ARCHIVO_H
#include <glib.h>
#include <time.h>
#include "../core/contacto.h"

typedef struct {
    char  *ruta;
    int    roto;                       /* no se pudo leer: no se escribe encima */
    int    respaldado;
    time_t fecha;                      /* del archivo, cuando se leyó o escribió por última vez */
    gint64 largo;
} Archivo;

/* En ~/.local/share/ionosphera/. Devuelve cuántos había cortados; si hubo, dejó una copia en nombre.incompleto. */
int archivo_leer(Archivo *a, Registro *r, const char *nombre);
/* NULL si quedó en el disco. Si no, qué pasó, para mostrarlo; en `detalle`, qué hacer o qué archivo es. */
const char *archivo_escribir(Archivo *a, const Registro *r, const char **detalle);
#endif
