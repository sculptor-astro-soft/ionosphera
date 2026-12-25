/* La Tierra y el Sol (ver geo.h).
 * Copyright (C) 2026 Santiago Roland, Sculptor Astro Soft. GPL v3 o posterior. */
#include "geo.h"

#include <math.h>
#include <stddef.h>

#define G (3.14159265358979323846 / 180)

static double vuelta(double v, double n) { v = fmod(v, n); return v < 0 ? v + n : v; }
static double pm180(double v) { v = vuelta(v + 180, 360) - 180; return v; }

double geo_distancia(double lat0, double lon0, double lat1, double lon1)
{
    /* haversine: exacta también de cerca */
    double a = sin((lat1 - lat0) * G / 2), b = sin((lon1 - lon0) * G / 2);
    double h = a * a + cos(lat0 * G) * cos(lat1 * G) * b * b;
    return 2 * RADIO_TIERRA * asin(sqrt(h > 1 ? 1 : h));
}

double geo_rumbo(double lat0, double lon0, double lat1, double lon1)
{
    double d = (lon1 - lon0) * G, a = lat0 * G, b = lat1 * G;
    return vuelta(atan2(sin(d) * cos(b), cos(a) * sin(b) - sin(a) * cos(b) * cos(d)) / G, 360);
}

void geo_destino(double lat0, double lon0, double rumbo, double km, double *lat, double *lon)
{
    double a = lat0 * G, r = rumbo * G, d = km / RADIO_TIERRA;
    double s = sin(a) * cos(d) + cos(a) * sin(d) * cos(r);
    s = s > 1 ? 1 : s < -1 ? -1 : s;
    *lat = asin(s) / G;
    *lon = pm180(lon0 + atan2(sin(r) * sin(d) * cos(a), cos(d) - sin(a) * s) / G);
}

void geo_subsolar(double t, double *lat, double *lon)
{
    double n = t / 86400.0 + 2440587.5 - 2451545.0;
    double g = vuelta(357.528 + 0.9856003 * n, 360) * G, l = vuelta(280.460 + 0.9856474 * n, 360);
    double ec = (l + 1.915 * sin(g) + 0.020 * sin(2 * g)) * G, ob = (23.439 - 0.0000004 * n) * G;
    double ar = atan2(cos(ob) * sin(ec), cos(ec)) / G, gmst = vuelta(18.697374558 + 24.06570982441908 * n, 24) * 15;
    *lat = asin(sin(ob) * sin(ec)) / G;
    *lon = pm180(ar - gmst);
}

double geo_altura_sol(double t, double lat, double lon)
{
    double la, lo;
    geo_subsolar(t, &la, &lo);
    return 90 - geo_distancia(lat, lon, la, lo) / RADIO_TIERRA / G;
}

#define HORIZONTE (-0.833)
void geo_proximo_sol(double t, double lat, double lon, double *sale, double *pone)
{
    double antes = geo_altura_sol(t, lat, lon) - HORIZONTE;
    *sale = *pone = NAN;
    for (double u = t + 300; u <= t + 88200; u += 300) {
        double h = geo_altura_sol(u, lat, lon) - HORIZONTE, a = u - 300, b = u;
        double *cual = antes < 0 && h >= 0 ? sale : antes >= 0 && h < 0 ? pone : NULL;
        antes = h;
        if (!cual || !isnan(*cual)) continue;
        for (int k = 0; k < 12; k++) { double m = (a + b) / 2; if ((geo_altura_sol(m, lat, lon) - HORIZONTE >= 0) == (cual == sale)) b = m; else a = m; }
        *cual = b;
    }
}
