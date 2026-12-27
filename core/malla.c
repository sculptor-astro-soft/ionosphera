/* Un campo sobre el mundo (ver malla.h).
 * Copyright (C) 2026 Santiago Roland, Sculptor Astro Soft. GPL v3 o posterior. */
#include "malla.h"
#include "clima.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* El borde de arriba de cada una donde es distinto según la región: el más bajo, para que valga en las tres. */
const BandaMalla MALLA_BANDA[MALLA_N_BANDAS] = {
    { "10 m", 28.0 }, { "12 m", 24.89 }, { "15 m", 21.0 }, { "17 m", 18.068 }, { "20 m", 14.0 },
    { "30 m", 10.1 }, { "40 m", 7.0 }, { "80 m", 3.5 }, { "160 m", 1.81 } };

int malla_banda(double muf, double margen)
{
    for (int k = 0; k < MALLA_N_BANDAS; k++) if (MALLA_BANDA[k].mhz <= muf * margen) return k;
    return -1;
}

void malla_liberar(Malla *m)
{
    free(m->v);
    memset(m, 0, sizeof *m);
    m->plazo = -1;
}

/* ¿Son parejos y en aumento? Devuelve cuántos, o 0. */
static int eje(const JVal *a, double *desde, double *paso)
{
    int n = json_is(a, J_ARR) ? json_len(a) : 0;
    if (n < 2 || n > 3600) return 0;
    *desde = json_num(json_at(a, 0), NAN);
    *paso = (json_num(json_at(a, n - 1), NAN) - *desde) / (n - 1);
    if (!(*paso > 0)) return 0;
    for (int k = 0; k < n; k++) if (!(fabs(json_num(json_at(a, k), NAN) - *desde - k * *paso) < 0.02 * *paso)) return 0;
    return n;
}

int malla_leer(Malla *m, const JVal *j, const char *campo)
{
    const char *estado = json_str(json_get(j, "estado"), NULL);
    if (!estado) return 0;
    if (strcmp(estado, "ok")) { malla_liberar(m); return -1; }
    Malla q;
    memset(&q, 0, sizeof q);
    const JVal *filas = json_get(j, campo);
    q.nlat = eje(json_get(j, "lats"), &q.lat0, &q.dlat);
    q.nlon = eje(json_get(j, "lons"), &q.lon0, &q.dlon);
    q.dato = leer_hora(json_str(json_get(j, "dato_utc"), NULL));
    if (!q.nlat || !q.nlon || !isfinite(q.dato) || json_len(filas) != q.nlat || q.lat0 < -90.01 || q.lat0 + (q.nlat - 1) * q.dlat > 90.01) return 0;
    if (!(q.v = malloc((size_t)q.nlat * (size_t)q.nlon * sizeof *q.v))) return 0;
    for (int f = 0; f < q.nlat; f++) {
        const JVal *fila = json_at(filas, f);
        if (!json_is(fila, J_ARR) || json_len(fila) != q.nlon) { free(q.v); return 0; }
        for (int c = 0; c < q.nlon; c++) {
            const JVal *x = json_at(fila, c);
            q.v[f * q.nlon + c] = json_is(x, J_NUM) ? (float)json_num(x, NAN) : NAN;
        }
    }
    q.plazo = (int)json_num(json_get(j, "plazo_h"), -1);
    q.experimental = json_bool(json_get(j, "experimental"), 0);
    snprintf(q.corrida, sizeof q.corrida, "%s", json_str(json_get(j, "corrida"), ""));
    snprintf(q.fuente, sizeof q.fuente, "%s", json_str(json_get(j, "fuente"), ""));
    malla_liberar(m);
    *m = q;
    return 1;
}

double malla_valor(const Malla *m, double lat, double lon)
{
    if (!m->nlat) return NAN;
    double f = (lat - m->lat0) / m->dlat, c = (lon - m->lon0) / m->dlon, vuelta = 360 / m->dlon;
    f = f < 0 ? 0 : f > m->nlat - 1 ? m->nlat - 1 : f;                  /* cerca del polo, la última fila */
    c -= floor(c / vuelta) * vuelta;
    int f0 = (int)f, f1 = f0 + 1 < m->nlat ? f0 + 1 : f0, c0 = (int)c, c1 = c0 + 1;
    if (c0 >= m->nlon) c0 = m->nlon - 1;
    if (c1 >= m->nlon) c1 = 0;
    double a = f - f0, b = c - c0, s = 0;
    b = b > 1 ? 1 : b;
    const double p[4] = { (1 - a) * (1 - b), (1 - a) * b, a * (1 - b), a * b };
    const float  v[4] = { m->v[f0 * m->nlon + c0], m->v[f0 * m->nlon + c1], m->v[f1 * m->nlon + c0], m->v[f1 * m->nlon + c1] };
    for (int k = 0; k < 4; k++) if (p[k] > 1e-9) s += p[k] * v[k];
    return s;
}
