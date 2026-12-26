/* La predicción de P.533 (ver propagacion.h).
 * Copyright (C) 2026 Santiago Roland, Sculptor Astro Soft. GPL v3 o posterior. */
#include "propagacion.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../terceros/p533/P533.h"
#include "sas_compat.h"

#define RAD 0.017453292519943295
enum { NLON = 241, NLAT = 121, NH = 24, NR = 2 };

/* Lo que trae cada mes, en el orden del archivo (lo escribe tools/p533/traer.py). */
enum { N_XF2 = 13 * 76 * 2, N_XM3 = 9 * 49 * 2, N_FAKP = 29 * 16 * 6, N_MES = 10 + N_XF2 + 10 + N_XM3 + N_FAKP + 12 + 300 + 168, N_DECIL = 18 * 19 * 24 };

struct Propagacion {
    struct PathData d;
    int       mes;
    float    *mapa[2];                  /* foF2 y M(3000)F2: [hora][lon][lat][manchas] */
    float   **p1[2], ***p2[2];          /* los punteros con que los recorre el programa de la UIT */
    float  ***p3[2][NH];
    double    dec[3][NH][19][3][2], *d1[3][NH][19][3], **d2[3][NH][19], ***d3[3][NH], ****d4[3];
    double    fakp[6][16][29], *k1[6][16], **k2[6], fakabp[6][2], *a1[6], dud[5][12][5], *u1[5][12], **u2[5], fam[12][14], *f1[12];
    double    gan[91], *g1[360], **g2[1], frec[1];
};

static double flotante(const unsigned char *b)
{
    uint32_t v = (uint32_t)b[0] | (uint32_t)b[1] << 8 | (uint32_t)b[2] << 16 | (uint32_t)b[3] << 24;
    float f;
    memcpy(&f, &v, 4);
    return f;
}

/* Las funciones de la P.1239: potencias de sen(X), con X el «modip», y después por cada armónico de longitud, por
 * cos^k(lat)·cos(k·lon) y cos^k(lat)·sen(k·lon). `corte` es el índice de la última de cada grupo. */
static int funciones(const double corte[10], double lat, double lon, double inclinacion, double *g)
{
    double c = cos(lat), x = sin(atan2(inclinacion, sqrt(c > 1e-12 ? c : 1e-12))), pot = 1;
    int n = 0;
    for (int i = 0; i <= (int)corte[0]; i++, pot *= x) g[n++] = pot;
    double ck = 1;
    for (int k = 1; k < 9 && corte[k] > corte[k - 1]; k++) {
        double cc = cos(k * lon), ss = sin(k * lon);
        ck *= c;
        pot = ck;
        for (int i = 0; i < ((int)corte[k] - (int)corte[k - 1]) / 2 && n + 1 < 76; i++, pot *= x) { g[n++] = pot * cc; g[n++] = pot * ss; }
    }
    return n;
}

/* Un mapa del mes. x: [manchas][función][armónico de la hora]. */
static void armar(float *m, const double corte[10], const double *x, int narm, int nfun, int cual, float *inclinacion)
{
    static const int LARGO[2] = { 76, 49 };
    double c[NR][NH][76], g[76];
    memset(c, 0, sizeof c);
    for (int r = 0; r < NR; r++) for (int h = 0; h < NH; h++) for (int k = 0; k < nfun; k++) {
        const double *a = x + (r * nfun + k) * narm;
        double t = RAD * (15.0 * (h + 1) + 180), s = a[0];                /* la hora 0 del mapa es la 1 UTC */
        for (int j = 1; j <= narm / 2; j++) s += a[2 * j - 1] * sin(j * t) + a[2 * j] * cos(j * t);
        c[r][h][k] = s;
    }
    for (int i = 0; i < NLON; i++) for (int j = 0; j < NLAT; j++) {
        int n = funciones(corte, RAD * (1.5 * j - 90), RAD * (1.5 * i - 180), inclinacion[i * NLAT + j], g);
        if (n > LARGO[cual]) n = LARGO[cual];
        for (int h = 0; h < NH; h++) for (int r = 0; r < NR; r++) {
            double s = 0;
            for (int k = 0; k < n; k++) s += c[r][h][k] * g[k];
            m[((h * NLON + i) * NLAT + j) * NR + r] = (float)s;
        }
    }
}

static int punteros(Propagacion *p)
{
    for (int q = 0; q < 2; q++) {
        p->mapa[q] = malloc(sizeof(float) * NH * NLON * NLAT * NR);
        p->p1[q] = malloc(sizeof(float *) * NH * NLON * NLAT);
        p->p2[q] = malloc(sizeof(float **) * NH * NLON);
        if (!p->mapa[q] || !p->p1[q] || !p->p2[q]) return 0;
        for (int k = 0; k < NH * NLON * NLAT; k++) p->p1[q][k] = p->mapa[q] + k * NR;
        for (int k = 0; k < NH * NLON; k++) p->p2[q][k] = p->p1[q] + k * NLAT;
        for (int h = 0; h < NH; h++) p->p3[q][h] = p->p2[q] + h * NLON;
    }
    p->d.foF2 = p->p3[0];
    p->d.M3kF2 = p->p3[1];
    for (int e = 0; e < 3; e++) {
        for (int h = 0; h < NH; h++) {
            for (int l = 0; l < 19; l++) {
                for (int r = 0; r < 3; r++) p->d1[e][h][l][r] = p->dec[e][h][l][r];
                p->d2[e][h][l] = p->d1[e][h][l];
            }
            p->d3[e][h] = p->d2[e][h];
        }
        p->d4[e] = p->d3[e];
    }
    p->d.foF2var = p->d4;
    for (int i = 0; i < 6; i++) { for (int j = 0; j < 16; j++) p->k1[i][j] = p->fakp[i][j]; p->k2[i] = p->k1[i]; p->a1[i] = p->fakabp[i]; }
    for (int i = 0; i < 5; i++) { for (int j = 0; j < 12; j++) p->u1[i][j] = p->dud[i][j]; p->u2[i] = p->u1[i]; }
    for (int j = 0; j < 12; j++) p->f1[j] = p->fam[j];
    p->d.noiseP.fakp = p->k2;
    p->d.noiseP.fakabp = p->a1;
    p->d.noiseP.dud = p->u2;
    p->d.noiseP.fam = p->f1;
    for (int k = 0; k < 360; k++) p->g1[k] = p->gan;               /* antena isótropa: 0 dBi para todos lados */
    p->g2[0] = p->g1;
    p->d.A_tx.freqn = p->d.A_rx.freqn = 1;
    p->d.A_tx.freqs = p->d.A_rx.freqs = p->frec;
    p->d.A_tx.pattern = p->d.A_rx.pattern = p->g2;
    return 1;
}

void prop_cerrar(Propagacion *p)
{
    if (!p) return;
    for (int q = 0; q < 2; q++) { free(p->mapa[q]); free(p->p1[q]); free(p->p2[q]); }
    free(p);
}

int prop_mes(const Propagacion *p) { return p->mes; }

Propagacion *prop_abrir(const char *archivo, int mes)
{
    size_t largo = 8 + 4 * (size_t)(12 * N_MES + N_DECIL), n = 0;
    unsigned char *b = malloc(largo + 1);
    FILE *f = mes >= 1 && mes <= 12 ? fopen(archivo, "rb") : NULL;
    if (f && b) n = fread(b, 1, largo + 1, f);
    if (f) fclose(f);
    Propagacion *p = n == largo && !memcmp(b, "IONOP533", 8) ? calloc(1, sizeof *p) : NULL;
    double *v = p ? malloc(sizeof(double) * N_MES) : NULL;
    float *inc = v ? malloc(sizeof(float) * NLON * NLAT) : NULL;
    if (!inc || !punteros(p)) { free(b); free(v); free(inc); prop_cerrar(p); return NULL; }
    p->mes = mes;
    const unsigned char *q = b + 8 + 4 * (size_t)((mes - 1) * N_MES);
    for (int k = 0; k < N_MES; k++) v[k] = flotante(q + 4 * k);
    for (int i = 0; i < NLON; i++) for (int j = 0; j < NLAT; j++) {
        struct ControlPt c;
        memset(&c, 0, sizeof c);
        c.L.lat = RAD * (1.5 * j - 90);
        c.L.lng = RAD * (1.5 * i - 180);
        magfit(&c, 300.0);
        inc[i * NLAT + j] = (float)c.dip[HR300km];
    }
    const double *w = v;
    armar(p->mapa[0], w, w + 10, 13, 76, 0, inc);
    w += 10 + N_XF2;
    armar(p->mapa[1], w, w + 10, 9, 49, 1, inc);
    w += 10 + N_XM3;
    for (int i = 0; i < 6; i++) for (int j = 0; j < 16; j++) for (int k = 0; k < 29; k++) p->fakp[i][j][k] = *w++;
    for (int i = 0; i < 6; i++) for (int k = 0; k < 2; k++) p->fakabp[i][k] = *w++;
    for (int i = 0; i < 5; i++) for (int j = 0; j < 12; j++) for (int k = 0; k < 5; k++) p->dud[i][j][k] = *w++;
    for (int j = 0; j < 12; j++) for (int k = 0; k < 14; k++) p->fam[j][k] = *w++;
    q = b + 8 + 4 * (size_t)(12 * N_MES);
    for (int d = 0; d < 2; d++) for (int e = 0; e < 3; e++) for (int r = 0; r < 3; r++) for (int l = 18; l >= 0; l--) for (int h = 0; h < NH; h++, q += 4) p->dec[e][h][l][r][d] = flotante(q);
    free(b); free(v); free(inc);
    return p;
}

void prop_mapa(const Propagacion *p, int hora, double lat, double lon, int manchas, double *fof2, double *m3000)
{
    int i = (int)floor((lon + 180) / 1.5 + 0.5), j = (int)floor((lat + 90) / 1.5 + 0.5), h = (hora + 23) % 24;
    *fof2 = p->p3[0][h][i][j][manchas];
    *m3000 = p->p3[1][h][i][j][manchas];
}

int prop_calcular(Propagacion *p, const PropPedido *q, PropSalida *s)
{
    static const double R[] = { CITY, RESIDENTIAL, RURAL, QUIETRURAL };
    struct PathData *d = &p->d;
    if (!(q->khz >= 2000 && q->khz <= 30000) || !(q->kw > 0) || !isfinite(q->manchas) || q->hora < 0 || q->hora > 23 || !(q->ancho > 0)) return 0;
    if (!(fabs(q->tx_lat) <= 90 && fabs(q->rx_lat) <= 90 && fabs(q->tx_lon) <= 180 && fabs(q->rx_lon) <= 180)) return 0;
    d->year = 2000;                                                 /* no entra en la cuenta */
    d->month = p->mes - 1;
    d->hour = (q->hora + 23) % 24;                                  /* su hora 0 es la 1 UTC */
    d->SSN = (int)floor(q->manchas + 0.5);
    if (d->SSN < 1) d->SSN = 1;
    if (d->SSN > 311) d->SSN = 311;
    d->frequency = q->khz / 1000;
    d->BW = q->ancho;
    d->txpower = 10 * log10(q->kw);
    if (d->txpower < -30) d->txpower = -30;
    if (d->txpower > 60) d->txpower = 60;
    d->SNRXXp = 50;
    d->Modulation = ANALOG;
    d->SorL = SHORTPATH;
    d->L_tx.lat = q->tx_lat * RAD;
    d->L_tx.lng = q->tx_lon * RAD;
    d->L_rx.lat = q->rx_lat * RAD;
    d->L_rx.lng = q->rx_lon * RAD;
    d->noiseP.ManMadeNoise = R[q->ruido];
    InitializeNoise(&d->noiseP);
    if (P533(d) != RTN_P533OK) return 0;
    s->campo = d->Ep > -99 ? d->Ep : -99;
    s->sr = d->SNR > -99 ? d->SNR : -99;
    s->muf = d->OPMUF;
    return 1;
}

int prop_grado(double sr, double ancho)
{
    double d = sr + 10 * log10(ancho);                              /* sobre el ruido en 1 Hz */
    return d >= 75 ? 3 : d >= 64 ? 2 : d >= 51 ? 1 : 0;
}
