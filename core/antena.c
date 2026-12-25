/* Medidas de antenas (ver antena.h).
 * Copyright (C) 2026 Santiago Roland, Sculptor Astro Soft. GPL v3 o posterior. */
#include "antena.h"
#include "antena_tabla.h"

#include <math.h>
#include <string.h>

#define C_LUZ 299792458.0

/* Dónde cae x en la tabla, con el logaritmo de la relación onda/diámetro. 0 si queda afuera. */
static int ubicar(const double *t, int n, double x, int *k, double *u)
{
    if (!(x >= t[0] && x <= t[n - 1])) return 0;
    for (*k = 0; *k < n - 2 && x > t[*k + 1]; ++*k) {}
    *u = log(x / t[*k]) / log(t[*k + 1] / t[*k]);
    return 1;
}

int antena_calcular(int tipo, Hz f, double diametro, double factor, Antena *a)
{
    static const double (*const T[])[2] = { DIPOLO, UVE_120, UVE_90, PLANO_0, PLANO_45, CUADRO, DELTA };
    int k;
    double u;
    memset(a, 0, sizeof *a);
    a->dbi = a->atras_db = NAN;
    if (tipo < 0 || tipo >= N_ANTENAS || f <= 0 || !(diametro > 0) || !(factor >= 0.8 && factor <= 1)) return 0;
    a->onda = C_LUZ / (double)f;
    double x = a->onda / (diametro / 1000);
    if (tipo < A_YAGI3) {
        if (!ubicar(RELACION, N_RELACION, x, &k, &u)) return -1;
        const double (*t)[2] = T[tipo];
        a->largo = (t[k][0] + u * (t[k + 1][0] - t[k][0])) * a->onda * factor;
        a->ohms = t[k][1] + u * (t[k + 1][1] - t[k][1]);
        return 1;
    }
    if (!ubicar(RELACION_YAGI, N_YAGI, x, &k, &u)) return -1;
    a->n = tipo == A_YAGI3 ? 3 : 5;
    const double *p = a->n == 3 ? YAGI3[k] : YAGI5[k], *q = a->n == 3 ? YAGI3[k + 1] : YAGI5[k + 1], *l = a->n == 3 ? YAGI3_LUGAR : YAGI5_LUGAR;
#define ENTRE(j) (p[j] + u * (q[j] - p[j]))
    for (int j = 0; j < a->n; j++) { a->elemento[j] = ENTRE(j) * a->onda; a->lugar[j] = l[j] * a->onda; }
    a->ohms = ENTRE(a->n);
    a->dbi = ENTRE(a->n + 1);
    a->atras_db = ENTRE(a->n + 2);
    a->largo = a->lugar[a->n - 1];
    return 1;
}

double linea_largo(Hz f, double parte, double velocidad) { return f > 0 && velocidad > 0 && velocidad <= 1 ? C_LUZ / (double)f * parte * velocidad : NAN; }

double roe(double d, double r)
{
    if (!(d > 0) || !(r >= 0) || r > d) return NAN;
    double g = sqrt(r / d);
    return g >= 1 ? INFINITY : (1 + g) / (1 - g);
}

double perdida_retorno(double d, double r) { return !(d > 0) || !(r >= 0) || r > d ? NAN : r == 0 ? INFINITY : 10 * log10(d / r); }
double pire(double w, double linea_db, double dbi) { return w >= 0 && linea_db >= 0 && isfinite(dbi) ? w * pow(10, (dbi - linea_db) / 10) : NAN; }
