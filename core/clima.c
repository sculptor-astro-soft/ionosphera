/* Clima espacial (ver clima.h).
 * Copyright (C) 2026 Santiago Roland, Sculptor Astro Soft. GPL v3 o posterior. */
#include "clima.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Días desde 1970 de una fecha del calendario gregoriano, sin timegm (que no está en todos lados). */
static long dias(int a, int m, int d)
{
    a -= m <= 2;
    long e = (a >= 0 ? a : a - 399) / 400;
    int y = (int)(a - e * 400), doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    return e * 146097 + y * 365 + y / 4 - y / 100 + doy - 719468;
}

double leer_hora(const char *s)
{
    int a, me, d, h = 0, mi = 0, se = 0;
    char sep;
    if (!s) return NAN;
    int n = sscanf(s, "%4d-%2d-%2d%c%2d:%2d:%2d", &a, &me, &d, &sep, &h, &mi, &se);
    if (n < 6 || (sep != 'T' && sep != ' ') || me < 1 || me > 12 || d < 1 || d > 31 || h < 0 || h > 23 || mi < 0 || mi > 59 || se < 0 || se > 60) return NAN;
    return dias(a, me, d) * 86400.0 + h * 3600.0 + mi * 60.0 + se;
}

void clima_iniciar(Clima *c)
{
    memset(c, 0, sizeof *c);
    c->velocidad.v = c->bt.v = c->bz.v = c->flujo.v = NAN;
    c->velocidad.t = c->bt.t = c->bz.t = c->flujo.t = NAN;
}

void clima_liberar(Clima *c)
{
    free(c->rayos);
    free(c->kp);
    clima_iniciar(c);
}

static double num(const JVal *o, const char *k) { return json_num(json_get(o, k), NAN); }
static double hora(const JVal *o) { return leer_hora(json_str(json_get(o, "time_tag"), NULL)); }
static int lista(const JVal *j) { return json_is(j, J_ARR) && json_len(j) > 0 && json_is(json_at(j, 0), J_OBJ); }

static int por_hora(const void *a, const void *b)
{
    double x = *(const double *)a, y = *(const double *)b;      /* la hora es lo primero en Medida y en KpTramo */
    return x < y ? -1 : x > y;
}

int clima_leer_rayos(Clima *c, const JVal *j)
{
    if (!lista(j)) return 0;
    Medida *m = malloc((size_t)json_len(j) * sizeof *m);
    int n = 0;
    if (!m) return 0;
    for (int k = 0; k < json_len(j); k++) {
        const JVal *o = json_at(j, k);
        if (strcmp(json_str(json_get(o, "energy"), ""), "0.1-0.8nm")) continue;     /* el otro canal no define la clase */
        Medida x = { hora(o), num(o, "flux") };
        if (!isfinite(x.t)) continue;
        if (!(x.v > 0)) x.v = NAN;                                  /* 0 es un hueco (un eclipse del satélite, por ejemplo) */
        m[n++] = x;
    }
    if (!n) { free(m); return 0; }
    qsort(m, (size_t)n, sizeof *m, por_hora);
    free(c->rayos);
    c->rayos = m;
    c->n_rayos = n;
    return 1;
}

int kp_medido(const KpTramo *q, double ahora) { return !q->pronostico && q->t + 10800 <= ahora; }

int clima_leer_kp(Clima *c, const JVal *j)
{
    if (!lista(j)) return 0;
    KpTramo *m = malloc((size_t)json_len(j) * sizeof *m);
    int n = 0;
    if (!m) return 0;
    for (int k = 0; k < json_len(j); k++) {
        const JVal *o = json_at(j, k);
        KpTramo x = { hora(o), num(o, "kp"), strcmp(json_str(json_get(o, "observed"), ""), "observed") != 0 };
        if (isfinite(x.t) && x.kp >= 0 && x.kp <= 9) m[n++] = x;
    }
    if (!n) { free(m); return 0; }
    qsort(m, (size_t)n, sizeof *m, por_hora);
    free(c->kp);
    c->kp = m;
    c->n_kp = n;
    return 1;
}

/* NOAA manda estos números como texto, o null. */
static int texto_num(const JVal *o, const char *k, int max)
{
    const char *s = json_str(json_get(o, k), NULL);
    char *fin;
    if (!s || !*s) return -1;
    long v = strtol(s, &fin, 10);
    return *fin || v < 0 || v > max ? -1 : (int)v;
}

static int una_escala(const JVal *j, const char *cual, Escalas *e)
{
    const JVal *o = json_get(j, cual), *r = json_get(o, "R"), *s = json_get(o, "S"), *g = json_get(o, "G");
    char t[64];
    if (!json_is(o, J_OBJ) || !json_is(r, J_OBJ) || !json_is(s, J_OBJ) || !json_is(g, J_OBJ)) return 0;
    snprintf(t, sizeof t, "%.20s %.20s", json_str(json_get(o, "DateStamp"), ""), json_str(json_get(o, "TimeStamp"), ""));
    e->t = leer_hora(t);
    e->r = texto_num(r, "Scale", 5);
    e->s = texto_num(s, "Scale", 5);
    e->g = texto_num(g, "Scale", 5);
    e->p_r12 = texto_num(r, "MinorProb", 100);
    e->p_r3 = texto_num(r, "MajorProb", 100);
    e->p_s1 = texto_num(s, "Prob", 100);
    e->hay = isfinite(e->t);
    return e->hay;
}

int clima_leer_escalas(Clima *c, const JVal *j)
{
    Escalas ahora = { 0 }, x;
    static const char *D[] = { "1", "2", "3" };
    if (!json_is(j, J_OBJ) || !una_escala(j, "0", &ahora)) return 0;
    c->ahora = ahora;
    memset(&x, 0, sizeof x);
    una_escala(j, "-1", &x);
    c->ayer = x;
    for (int k = 0; k < 3; k++) { memset(&x, 0, sizeof x); una_escala(j, D[k], &x); c->dia[k] = x; }
    return 1;
}

static int uno(const JVal *j, const char *clave, Medida *m)
{
    if (!lista(j)) return 0;
    const JVal *o = json_at(j, json_len(j) - 1);
    Medida x = { hora(o), num(o, clave) };
    if (!isfinite(x.t) || !isfinite(x.v)) return 0;
    *m = x;
    return 1;
}

int clima_leer_velocidad(Clima *c, const JVal *j) { return uno(j, "proton_speed", &c->velocidad); }
int clima_leer_flujo(Clima *c, const JVal *j) { return uno(j, "flux", &c->flujo); }

int clima_leer_campo(Clima *c, const JVal *j)
{
    Medida t, z;
    if (!uno(j, "bt", &t) || !uno(j, "bz_gsm", &z)) return 0;
    c->bt = t;
    c->bz = z;
    return 1;
}

const char *clase_rayos(double f, char *buf, size_t n)
{
    static const char L[] = "ABCMX";
    if (!(f > 0)) { snprintf(buf, n, "%s", "—"); return buf; }
    int k = 0;
    double base = 1e-8;
    while (k < 4 && f / base >= 9.95) { base *= 10; k++; }          /* 9,95 se escribiría «10.0»: ya es la siguiente */
    snprintf(buf, n, "%c%.1f", L[k], f / base);
    return buf;
}

int nivel_r(double f)
{
    static const double U[] = { 1e-5, 5e-5, 1e-4, 1e-3, 2e-3 };
    int r = 0;
    while (r < 5 && f >= U[r]) r++;
    return r;
}

double haf(double f, double altura)
{
    if (!(f > 0) || !(altura > 0)) return 0;
    double h = 10 * log10(f) + 65;
    return h > 0 ? h * pow(sin(altura * 3.14159265358979323846 / 180), 0.75) : 0;
}

double absorcion_db(double h, double mhz) { return h > 0 && mhz > 0 ? pow(h / mhz, 1.5) : 0; }

double clima_manchas(const char *json, int anio, int mes)
{
    char t[16];
    double r = NAN;
    JVal *j = json_parse(json);
    snprintf(t, sizeof t, "%04d-%02d", anio, mes);
    for (int k = 0; lista(j) && k < json_len(j); k++) {
        const JVal *o = json_at(j, k);
        if (!strcmp(json_str(json_get(o, "time-tag"), ""), t)) { r = num(o, "predicted_ssn"); break; }
    }
    json_free(j);
    return r >= 0 && r < 400 ? r : NAN;
}
