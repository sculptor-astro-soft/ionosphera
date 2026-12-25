/* La estación: dónde está, en qué país y quién la usa. Todo queda en la computadora del usuario.
 * Copyright (C) 2026 Santiago Roland, Sculptor Astro Soft. GPL v3 o posterior.
 * Sin GTK ni GLib. */
#ifndef IONO_ESTACION_H
#define IONO_ESTACION_H

#include <stddef.h>

typedef struct {
    char   nombre[64];
    char   pais[4];           /* ISO 3166, dos letras */
    double lat, lon;          /* grados, Este y Norte positivos; NAN si no se dijo */
    int    aficionado;        /* 0: radioescucha */
    char   indicativo[20];
    char   categoria[24];     /* una de las del plan de su país; "" si no la dijo */
} Estacion;

typedef struct {
    char        codigo[3];
    int         region;       /* de la UIT */
    const char *nombre[4];    /* español, inglés, francés, portugués */
} Pais;

int         paises_n(void);
const Pais *paises_dato(int k);
const Pais *pais_buscar(const char *codigo);                  /* NULL si no está */
const char *pais_nombre(const Pais *p, const char *idioma);   /* "es", "en", "fr", "pt"; si no, inglés */

/* Localizador Maidenhead. De coordenadas a 2, 4, 6 u 8 caracteres ("GF15wc"), y al revés, al centro del cuadro.
 * coord_a_locator devuelve out; "" si las coordenadas no valen. locator_a_coord, 1 si el texto es un localizador. */
const char *coord_a_locator(double lat, double lon, int largo, char *out, size_t n);
int         locator_a_coord(const char *s, double *lat, double *lon);

/* Una coordenada como la escribe una persona: "-34.9", "34,9 S", "34°54'S", "34 54 12 S", "56 W", "56 O".
 * 1 si se entendió y está en rango. */
int leer_coordenada(const char *s, int es_latitud, double *v);

#endif
