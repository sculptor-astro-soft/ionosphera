/* La Tierra como una esfera: distancias, rumbos, la proyección acimutal y dónde está el Sol.
 * Copyright (C) 2026 Santiago Roland, Sculptor Astro Soft. GPL v3 o posterior.
 *
 * Grados, Este y Norte positivos; kilómetros. La esfera se aparta del elipsoide menos de 0,6 % en distancia. */
#ifndef IONO_GEO_H
#define IONO_GEO_H

#define RADIO_TIERRA 6371.0
#define MEDIA_VUELTA (RADIO_TIERRA * 3.14159265358979323846)     /* lo más lejos que se puede estar: 20 015 km */

double geo_distancia(double lat0, double lon0, double lat1, double lon1);
/* Rumbo inicial, 0 a 360 desde el norte verdadero hacia el este. El camino largo es el opuesto. */
double geo_rumbo(double lat0, double lon0, double lat1, double lon1);
/* Adónde se llega saliendo con un rumbo y andando unos km. */
void   geo_destino(double lat0, double lon0, double rumbo, double km, double *lat, double *lon);

/* El punto de la Tierra con el Sol en el cenit. t: segundos desde 1970, UTC. Fórmulas de baja precisión del
 * Astronomical Almanac: mejor que 0,02° entre 1950 y 2050. */
void   geo_subsolar(double t, double *lat, double *lon);
/* La altura del Sol (°), sin refracción. */
double geo_altura_sol(double t, double lat, double lon);
/* La próxima salida y la próxima puesta del Sol después de t, dentro de 24 horas y media; NAN si no hay. Cuenta la
 * refracción y el radio del Sol (−0,833°), con el horizonte a nivel. */
void   geo_proximo_sol(double t, double lat, double lon, double *sale, double *pone);

#endif
