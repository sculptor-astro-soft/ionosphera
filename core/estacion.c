/* La estación (ver estacion.h).
 * Copyright (C) 2026 Santiago Roland, Sculptor Astro Soft. GPL v3 o posterior. */
#include "estacion.h"
#include "paises.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define N_PAISES ((int)(sizeof PAISES / sizeof PAISES[0]))

static int mayuscula(int c) { return c >= 'a' && c <= 'z' ? c - 32 : c; }

int paises_n(void) { return N_PAISES; }
const Pais *paises_dato(int k) { return k >= 0 && k < N_PAISES ? &PAISES[k] : NULL; }

const Pais *pais_buscar(const char *codigo)
{
    if (!codigo || strlen(codigo) != 2) return NULL;
    char c[3] = { (char)mayuscula((unsigned char)codigo[0]), (char)mayuscula((unsigned char)codigo[1]), 0 };
    for (int a = 0, b = N_PAISES - 1; a <= b;) {
        int m = (a + b) / 2, r = strcmp(c, PAISES[m].codigo);
        if (!r) return &PAISES[m];
        if (r < 0) b = m - 1; else a = m + 1;
    }
    return NULL;
}

const char *pais_nombre(const Pais *p, const char *idioma)
{
    static const char *ID[] = { "es", "en", "fr", "pt" };
    for (int k = 0; k < 4; k++) if (!strcmp(idioma, ID[k])) return p->nombre[k];
    return p->nombre[1];
}

/* Cada par divide el cuadro anterior: 18, 10, 24 y 10 partes. */
static const int PARTES[4] = { 18, 10, 24, 10 };

const char *coord_a_locator(double lat, double lon, int largo, char *out, size_t n)
{
    if (n) out[0] = 0;
    if (!isfinite(lat) || !isfinite(lon) || fabs(lat) > 90 || fabs(lon) > 180 || (size_t)largo >= n) return out;
    double x = lon + 180, y = lat + 90, dx = 360, dy = 180;
    if (x >= 360) x = 0;                       /* 180° E y 180° O son el mismo meridiano */
    if (y >= 180) y = nextafter(180, 0);       /* el polo entra en el último cuadro */
    int k;
    for (k = 0; k < largo / 2 && k < 4; k++) {
        dx /= PARTES[k]; dy /= PARTES[k];
        int i = (int)(x / dx), j = (int)(y / dy);
        if (i >= PARTES[k]) i = PARTES[k] - 1;
        if (j >= PARTES[k]) j = PARTES[k] - 1;
        x -= i * dx; y -= j * dy;
        if (x < 0) x = 0;
        if (y < 0) y = 0;
        char base = k == 0 ? 'A' : k == 2 ? 'a' : '0';
        out[2 * k] = (char)(base + i);
        out[2 * k + 1] = (char)(base + j);
    }
    out[2 * k] = 0;
    return out;
}

int locator_a_coord(const char *s, double *lat, double *lon)
{
    size_t n = strlen(s);
    double x = 0, y = 0, dx = 360, dy = 180;
    if (n < 2 || n > 8 || n % 2) return 0;
    for (size_t k = 0; k < n / 2; k++) {
        int base = k % 2 ? '0' : 'A';
        int i = mayuscula((unsigned char)s[2 * k]) - base, j = mayuscula((unsigned char)s[2 * k + 1]) - base;
        if (i < 0 || j < 0 || i >= PARTES[k] || j >= PARTES[k]) return 0;
        dx /= PARTES[k]; dy /= PARTES[k];
        x += i * dx; y += j * dy;
    }
    *lon = x + dx / 2 - 180;
    *lat = y + dy / 2 - 90;
    return 1;
}

int leer_coordenada(const char *s, int es_latitud, double *v)
{
    double parte[3] = { 0, 0, 0 };
    int n = 0, signo = 1, letra = 0, con_signo = 0;
    while (*s) {
        unsigned char c = (unsigned char)*s;
        if (c >= '0' && c <= '9') {
            if (n == 3 || letra) return 0;
            double r = 0, peso = 1;
            for (; *s >= '0' && *s <= '9'; s++) r = r * 10 + (*s - '0');
            if ((*s == '.' || *s == ',') && s[1] >= '0' && s[1] <= '9')
                for (s++; *s >= '0' && *s <= '9'; s++) r += (*s - '0') * (peso /= 10);
            parte[n++] = r;
            continue;
        }
        if (c == '-' || c == '+') {
            if (n || con_signo) return 0;
            con_signo = 1;
            if (c == '-') signo = -1;
        } else if (strchr("nNsSeEwWoO", c)) {
            int m = mayuscula(c);
            if (letra || !n || con_signo) return 0;
            if (es_latitud != (m == 'N' || m == 'S')) return 0;
            letra = 1;
            if (m == 'S' || m == 'W' || m == 'O') signo = -1;
        } else if (!strchr(" \t:'\"", c) && c < 0x80) return 0;       /* ° ′ ″ no son ASCII: pasan */
        s++;
    }
    if (!n || parte[1] >= 60 || parte[2] >= 60) return 0;
    double r = parte[0] + parte[1] / 60 + parte[2] / 3600;
    if (r > (es_latitud ? 90 : 180)) return 0;
    *v = signo * r;
    return 1;
}
