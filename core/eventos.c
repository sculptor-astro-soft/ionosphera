/* Los eventos de radio (ver eventos.h).
 * Copyright (C) 2026 Santiago Roland, Sculptor Astro Soft. GPL v3 o posterior. */
#include "eventos.h"

#include <stdlib.h>
#include <time.h>
#include "sas_compat.h"

#define ARRL "https://www.arrl.org/contest-calendar"
#define WAE  "https://www.darc.de/der-club/referate/conteste/wae-dx-contest/en/wae-rules/"
#define DX   "https://www.arrl.org/arrl-dx"
#define CVA  "https://cvadx.org/regulamento/"

/* Reglas leídas en la página de cada organizador el 26-dic-2026. No están, por no haberla podido confirmar ahí: CQ WPX RTTY e IOTA (RSGB). */
const Evento EVENTOS[] = {
    { "ARRL Straight Key Night", "ARRL", "CW", "", "", ARRL, EV_ACTIVIDAD, REGLA_DIA, 1, 1, 0, 0, 0, 0, 2359, 1 },
    { "ARRL RTTY Roundup", "ARRL", "RTTY", "", "", ARRL, EV_CONCURSO, REGLA_COMPLETO, 1, 1, 1, 0, 1800, 1, 2359, 1 },
    { "CQ 160 m, CW", "CQ", "CW", "160 m", "", "https://cq160.com", EV_CONCURSO, REGLA_COMPLETO, 1, -1, 0, -1, 2200, 1, 2200, 1 },
    { "Día Mundial de la Radio", "UNESCO", "", "", "", "https://unesco.org.uk/?p=4482", EV_DIA, REGLA_DIA, 2, 13, 0, 0, 0, 0, 0, 0 },
    { "ARRL International DX, CW", "ARRL", "CW", "160–10 m", "Solo con Estados Unidos y Canadá", DX, EV_CONCURSO, REGLA_COMPLETO, 2, 3, 0, 0, 0, 1, 2359, 1 },
    { "CQ 160 m, SSB", "CQ", "SSB", "160 m", "", "https://cq160.com", EV_CONCURSO, REGLA_COMPLETO, 2, -1, 0, -1, 2200, 1, 2200, 1 },
    { "ARRL International DX, SSB", "ARRL", "SSB", "160–10 m", "Solo con Estados Unidos y Canadá", DX, EV_CONCURSO, REGLA_COMPLETO, 3, 1, 0, 0, 0, 1, 2359, 1 },
    { "CQ WPX, SSB", "CQ", "SSB", "", "", "https://cqwpx.com", EV_CONCURSO, REGLA_COMPLETO, 3, -1, 0, 0, 0, 1, 2359, 1 },
    { "Onda corta: empieza la temporada A", "HFCC", "", "", "", "https://new.hfcc.org/data/", EV_TEMPORADA, REGLA_DOMINGO, 3, -1, 0, 0, 0, 0, 0, 0 },
    { "Día Mundial del Radioaficionado", "IARU", "", "", "", "https://www.iaru.org/on-the-air/world-amateur-radio-day/", EV_DIA, REGLA_DIA, 4, 18, 0, 0, 0, 0, 0, 0 },
    { "CQ WPX, CW", "CQ", "CW", "", "", "https://cqwpx.com", EV_CONCURSO, REGLA_COMPLETO, 5, -1, 0, 0, 0, 1, 2359, 1 },
    { "ARRL International Digital", "ARRL", "Digital", "", "", ARRL, EV_CONCURSO, REGLA_COMPLETO, 6, 1, 0, 0, 1800, 1, 2359, 1 },
    { "GACW World Wide South America", "GACW", "CW", "80–10 m", "", "https://gacw.ar/wwsa/reglas-rules/", EV_CONCURSO, REGLA_FIN_DE_SEMANA, 6, 2, 0, 0, 1500, 1, 1500, 1 },
    { "IARU HF World Championship", "IARU", "", "", "", ARRL, EV_CONCURSO, REGLA_COMPLETO, 7, 2, 0, 0, 1200, 1, 1159, 1 },
    { "Worked All Europe, CW", "DARC", "CW", "80–10 m", "Entre Europa y el resto del mundo", WAE, EV_CONCURSO, REGLA_COMPLETO, 8, 2, 0, 0, 0, 1, 2359, 1 },
    { "CVA DX, CW", "CVA", "CW", "160–10 m", "", CVA, EV_CONCURSO, REGLA_FIN_DE_SEMANA, 8, 3, 0, 0, 1800, 1, 2100, 1 },
    { "Fin de semana de los faros (ILLW)", "ILLW", "", "", "", "https://illw.net/index.php/home", EV_ACTIVIDAD, REGLA_COMPLETO, 8, 3, 0, 0, 1, 1, 2400, 1 },
    { "CVA DX, SSB", "CVA", "SSB", "160–10 m", "", CVA, EV_CONCURSO, REGLA_FIN_DE_SEMANA, 8, 4, 0, 0, 1800, 1, 2100, 1 },
    { "Worked All Europe, SSB", "DARC", "SSB", "80–10 m", "Entre Europa y el resto del mundo", WAE, EV_CONCURSO, REGLA_COMPLETO, 9, 2, 0, 0, 0, 1, 2359, 1 },
    { "CQ WW, RTTY", "CQ", "RTTY", "", "", "https://cqww.com", EV_CONCURSO, REGLA_COMPLETO, 9, -1, 0, 0, 0, 1, 0, 0 },
    { "Worked All Germany", "DARC", "", "", "", "https://www.darc.de/der-club/referate/conteste/wag-contest/en/rules/", EV_CONCURSO, REGLA_COMPLETO, 10, 3, 0, 0, 1500, 1, 1459, 1 },
    { "JOTA-JOTI, los scouts en el aire", "World Scouting", "", "", "", "https://www.jotajoti.info", EV_ACTIVIDAD, REGLA_COMPLETO, 10, 3, 0, -1, 0, 1, 0, 0 },
    { "CQ WW, SSB", "CQ", "SSB", "", "", "https://cqww.com", EV_CONCURSO, REGLA_COMPLETO, 10, -1, 0, 0, 0, 1, 2359, 1 },
    { "Onda corta: empieza la temporada B", "HFCC", "", "", "", "https://new.hfcc.org/data/", EV_TEMPORADA, REGLA_DOMINGO, 10, -1, 0, 0, 0, 0, 0, 0 },
    { "Worked All Europe, RTTY", "DARC", "RTTY", "80–10 m", "", WAE, EV_CONCURSO, REGLA_COMPLETO, 11, 2, 0, 0, 0, 1, 2359, 1 },
    { "CQ WW, CW", "CQ", "CW", "", "", "https://cqww.com", EV_CONCURSO, REGLA_COMPLETO, 11, -1, 0, 0, 0, 1, 2359, 1 },
    { "ARRL 160 m", "ARRL", "CW", "160 m", "", ARRL, EV_CONCURSO, REGLA_COMPLETO, 12, 1, 0, -1, 2200, 1, 1559, 1 },
    { "ARRL 10 m", "ARRL", "", "10 m", "", ARRL, EV_CONCURSO, REGLA_COMPLETO, 12, 2, 0, 0, 0, 1, 2359, 1 },
};
const int N_EVENTOS = (int)(sizeof EVENTOS / sizeof *EVENTOS);

/* Días desde el 1-ene-1970, en el calendario gregoriano. */
static long dias(int a, int m, int d)
{
    a -= m <= 2;
    long era = (a >= 0 ? a : a - 399) / 400, ae = a - era * 400, da = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    return era * 146097 + ae * 365 + ae / 4 - ae / 100 + da - 719468;
}
static int dia_semana(long d) { return (int)(((d + 4) % 7 + 7) % 7); }          /* 0 = domingo */

static double momento(long d, int hhmm) { return d * 86400.0 + hhmm / 100 * 3600 + hhmm % 100 * 60; }

FechaEvento evento_en(const Evento *e, int anio)
{
    long uno = dias(anio, e->mes, 1), sig = e->mes == 12 ? dias(anio + 1, 1, 1) : dias(anio, e->mes + 1, 1), d;
    FechaEvento f = { e, 0, 0, 0 };
    if (e->regla == REGLA_DIA) d = uno + e->n - 1;
    else {
        int cual = e->regla == REGLA_DOMINGO ? 0 : 6;
        d = uno + (cual - dia_semana(uno) + 7) % 7;
        if (e->n > 0) d += 7 * (e->n - 1);
        else while (d + 7 + (cual == 6) < sig) d += 7;                           /* con el domingo adentro del mes */
        if (e->no_el_1 && d == uno) d += 7;
        f.a_confirmar = e->regla == REGLA_FIN_DE_SEMANA && dia_semana(uno) == 0;
    }
    if (e->con_hora) { f.desde = momento(d + e->d0, e->h0); f.hasta = momento(d + e->d1, e->h1); }
    else { f.desde = (d + e->d0) * 86400.0; f.hasta = (d + e->d1 + 1) * 86400.0; }
    return f;
}

static int por_fecha(const void *a, const void *b)
{
    const FechaEvento *x = a, *y = b;
    return x->desde < y->desde ? -1 : x->desde > y->desde ? 1 : x->e < y->e ? -1 : x->e > y->e;
}

int eventos_proximos(double t, int cuantos, FechaEvento *v, int max)
{
    time_t x = (time_t)t;
    struct tm m;
    int n = 0;
    gmtime_r(&x, &m);
    for (int a = m.tm_year + 1899; a <= m.tm_year + 1901 + cuantos / 365; a++)
        for (int k = 0; k < N_EVENTOS && n < max; k++) {
            FechaEvento f = evento_en(&EVENTOS[k], a);
            if (f.hasta > t && f.desde <= t + cuantos * 86400.0) v[n++] = f;
        }
    qsort(v, (size_t)n, sizeof *v, por_fecha);
    return n;
}
