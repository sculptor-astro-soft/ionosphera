/* Actividad solar (ver solar.h).
 * Copyright (C) 2026 Santiago Roland, Sculptor Astro Soft. GPL v3 o posterior. */
#include "solar.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void solar_iniciar(Solar *s) { memset(s, 0, sizeof *s); }

void solar_liberar(Solar *s)
{
    Serie *S[] = { &s->rayos, &s->protones[0], &s->protones[1], &s->protones[2], &s->electrones, &s->manchas, &s->manchas_suaves, &s->flujo, &s->flujo_suave, &s->manchas_pron, &s->flujo_pron };
    for (size_t k = 0; k < sizeof S / sizeof *S; k++) free(S[k]->v);
    free(s->ful);
    free(s->reg);
    solar_iniciar(s);
}

static int lista(const JVal *j) { return json_is(j, J_ARR) && json_len(j) > 0 && json_is(json_at(j, 0), J_OBJ); }
static double num(const JVal *o, const char *k) { return json_num(json_get(o, k), NAN); }
static const char *cad(const JVal *o, const char *k) { return json_str(json_get(o, k), ""); }

static int por_hora(const void *a, const void *b)
{
    double x = *(const double *)a, y = *(const double *)b;      /* la hora es lo primero */
    return x < y ? -1 : x > y;
}

static void poner(Serie *s, Serie nueva)
{
    free(s->v);
    *s = nueva;
}

/* Los valores de `campo` donde `energy` es la pedida. 0 o menos es un hueco. */
static Serie de_goes(const JVal *j, const char *energia)
{
    Serie s = { NULL, 0 };
    if (!lista(j) || !(s.v = malloc((size_t)json_len(j) * sizeof *s.v))) return s;
    for (int k = 0; k < json_len(j); k++) {
        const JVal *o = json_at(j, k);
        if (strcmp(cad(o, "energy"), energia)) continue;
        Medida m = { leer_hora(json_str(json_get(o, "time_tag"), NULL)), num(o, "flux") };
        if (!isfinite(m.t)) continue;
        if (!(m.v > 0)) m.v = NAN;
        s.v[s.n++] = m;
    }
    if (!s.n) { free(s.v); s.v = NULL; return s; }
    qsort(s.v, (size_t)s.n, sizeof *s.v, por_hora);
    return s;
}

static int una(Serie *donde, const JVal *j, const char *energia)
{
    Serie s = de_goes(j, energia);
    if (!s.n) return 0;
    poner(donde, s);
    return 1;
}

int solar_leer_rayos(Solar *s, const JVal *j) { return una(&s->rayos, j, "0.1-0.8nm"); }
int solar_leer_electrones(Solar *s, const JVal *j) { return una(&s->electrones, j, ">=2 MeV"); }

int solar_leer_protones(Solar *s, const JVal *j)
{
    if (!una(&s->protones[0], j, ">=10 MeV")) return 0;
    Serie nada = { NULL, 0 };
    if (!una(&s->protones[1], j, ">=50 MeV")) poner(&s->protones[1], nada);
    if (!una(&s->protones[2], j, ">=100 MeV")) poner(&s->protones[2], nada);
    return 1;
}

int solar_leer_fulguraciones(Solar *s, const JVal *j)
{
    if (!json_is(j, J_ARR)) return 0;                   /* vacía también vale: una semana sin fulguraciones */
    Fulguracion *v = malloc((size_t)(json_len(j) + 1) * sizeof *v);
    int n = 0;
    if (!v) return 0;
    for (int k = 0; k < json_len(j); k++) {
        const JVal *o = json_at(j, k);
        Fulguracion f = { leer_hora(json_str(json_get(o, "max_time"), NULL)), num(o, "max_xrlong") };
        if (isfinite(f.t) && f.flujo > 0) v[n++] = f;
    }
    if (!n && json_len(j)) { free(v); return 0; }
    qsort(v, (size_t)n, sizeof *v, por_hora);
    free(s->ful);
    s->ful = v;
    s->n_ful = n;
    return 1;
}

static int entero(const JVal *o, const char *k)
{
    double v = num(o, k);
    return v >= 0 && v < 1e6 ? (int)v : -1;
}

static int por_region(const void *a, const void *b)
{
    const Region *x = a, *y = b;
    int mx = *x->clase != 0, my = *y->clase != 0;
    return mx != my ? my - mx : x->numero - y->numero;
}

int solar_leer_regiones(Solar *s, const JVal *j)
{
    if (!lista(j)) return 0;
    char ultimo[11] = "", dia[32];
    for (int k = 0; k < json_len(j); k++) {
        const char *d = cad(json_at(j, k), "observed_date");
        if (strlen(d) == 10 && strcmp(d, ultimo) > 0) strcpy(ultimo, d);
    }
    snprintf(dia, sizeof dia, "%sT00:00:00Z", ultimo);
    double t = leer_hora(dia);
    if (!isfinite(t)) return 0;
    Region *v = calloc((size_t)json_len(j), sizeof *v);
    int n = 0;
    if (!v) return 0;
    for (int k = 0; k < json_len(j); k++) {
        const JVal *o = json_at(j, k);
        Region *r = &v[n];
        if (strcmp(cad(o, "observed_date"), ultimo) || (r->numero = entero(o, "region")) < 0) continue;
        r->t = t;
        snprintf(r->lugar, sizeof r->lugar, "%s", cad(o, "location"));
        snprintf(r->clase, sizeof r->clase, "%s", cad(o, "spot_class"));
        snprintf(r->magnetica, sizeof r->magnetica, "%s", cad(o, "mag_class"));
        r->area = entero(o, "area");
        r->manchas = entero(o, "number_spots");
        r->pc = entero(o, "c_flare_probability");
        r->pm = entero(o, "m_flare_probability");
        r->px = entero(o, "x_flare_probability");
        n++;
    }
    qsort(v, (size_t)n, sizeof *v, por_region);
    free(s->reg);
    s->reg = v;
    s->n_reg = n;
    return 1;
}

/* Una columna de un archivo por mes. La hora es la mitad del mes; −1 quiere decir que no hay. */
static Serie por_mes(const JVal *j, const char *campo)
{
    Serie s = { NULL, 0 };
    if (!lista(j) || !(s.v = malloc((size_t)json_len(j) * sizeof *s.v))) return s;
    for (int k = 0; k < json_len(j); k++) {
        const JVal *o = json_at(j, k);
        const char *m = cad(o, "time-tag");
        double v = num(o, campo);
        char t[32];
        if (strlen(m) != 7 || !(v >= 0)) continue;
        snprintf(t, sizeof t, "%s-15T12:00:00Z", m);
        Medida x = { leer_hora(t), v };
        if (isfinite(x.t)) s.v[s.n++] = x;
    }
    if (!s.n) { free(s.v); s.v = NULL; return s; }
    qsort(s.v, (size_t)s.n, sizeof *s.v, por_hora);
    return s;
}

int solar_leer_ciclo(Solar *s, const JVal *j)
{
    Serie m = por_mes(j, "ssn");
    if (!m.n) return 0;
    poner(&s->manchas, m);
    poner(&s->manchas_suaves, por_mes(j, "smoothed_ssn"));
    poner(&s->flujo, por_mes(j, "f10.7"));
    poner(&s->flujo_suave, por_mes(j, "smoothed_f10.7"));
    return 1;
}

int solar_leer_pronostico(Solar *s, const JVal *j)
{
    Serie m = por_mes(j, "predicted_ssn");
    if (!m.n) return 0;
    poner(&s->manchas_pron, m);
    poner(&s->flujo_pron, por_mes(j, "predicted_f10.7"));
    return 1;
}

int solar_leer_dias(Solar *s, const char *texto)
{
    DiaSolar v[40];
    int n = 0;
    for (const char *p = texto; p && *p && n < 40; p = strchr(p, '\n'), p = p ? p + 1 : p) {
        int a, me, d, flujo, manchas, area, nuevas, c, m, x;
        char campo[16], fondo[16], t[32];
        if (sscanf(p, " %4d %2d %2d %d %d %d %d %15s %15s %d %d %d", &a, &me, &d, &flujo, &manchas, &area, &nuevas, campo, fondo, &c, &m, &x) != 12) continue;
        snprintf(t, sizeof t, "%04d-%02d-%02dT00:00:00Z", a, me, d);
        DiaSolar q = { leer_hora(t), manchas >= 0 ? manchas : NAN, flujo > 0 ? flujo : NAN, area >= 0 ? area : NAN, c, m, x };
        if (isfinite(q.t)) v[n++] = q;
    }
    if (!n) return 0;
    memcpy(s->dia, v, (size_t)n * sizeof *v);
    s->n_dia = n;
    return 1;
}

static int mes_de(const char *s)
{
    static const char M[] = "JanFebMarAprMayJunJulAugSepOctNovDec";
    for (int k = 0; k < 12; k++) if (!strncmp(M + 3 * k, s, 3)) return k + 1;
    return 0;
}

/* «Minor storm           05/15/05», desde el título de las probabilidades. */
static int tres(const char *desde, const char *cual, int v[3])
{
    const char *p = strstr(desde, cual);
    if (!p || sscanf(p + strlen(cual), " %d/%d/%d", &v[0], &v[1], &v[2]) != 3) return 0;
    for (int k = 0; k < 3; k++) if (v[k] < 0 || v[k] > 100) return 0;
    return 1;
}

int solar_leer_geo(Solar *s, const char *texto)
{
    static const char T[] = "Geomagnetic Activity Probabilities";
    int anio, dia, me, a[3], g1[3], g2[3], g3[3];
    char emitido[8], mes[8], t[32];
    const char *e = texto ? strstr(texto, ":Issued:") : NULL, *p = texto ? strstr(texto, T) : NULL;
    if (!e || !p || sscanf(e + 8, " %d %3s", &anio, emitido) != 2 || sscanf(p + sizeof T - 1, " %d %3s", &dia, mes) != 2 || !(me = mes_de(mes))) return 0;
    if (!tres(p, "Active", a) || !tres(p, "Minor storm", g1) || !tres(p, "Moderate storm", g2) || !tres(p, "Strong-Extreme storm", g3)) return 0;
    if (me == 1 && mes_de(emitido) == 12) anio++;       /* emitido en diciembre, para enero */
    snprintf(t, sizeof t, "%04d-%02d-%02dT00:00:00Z", anio, me, dia);
    double t0 = leer_hora(t);
    if (!isfinite(t0)) return 0;
    for (int k = 0; k < 3; k++) s->geo[k] = (ProbGeo){ t0 + 86400.0 * k, a[k], g1[k], g2[k], g3[k] };
    s->n_geo = 3;
    return 1;
}

int nivel_s(double f)
{
    int s = 0;
    for (double u = 10; s < 5 && f >= u; u *= 10) s++;
    return s;
}
