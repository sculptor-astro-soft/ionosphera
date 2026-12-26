/* Las sesiones de escucha (ver escuchas.h).
 * Copyright (C) 2026 Santiago Roland, Sculptor Astro Soft. GPL v3 o posterior. */
#include "escuchas.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "sas_compat.h"

double escucha_numero(const Contacto *c, const char *campo)
{
    const char *v = contacto_dar(c, campo);
    char *fin;
    double x = strtod(v, &fin);
    return *v && !*fin && isfinite(x) ? x : NAN;
}

void escucha_poner_numero(Contacto *c, const char *campo, double v)
{
    char b[40];
    snprintf(b, sizeof b, "%.7g", v);
    contacto_poner(c, campo, isfinite(v) ? b : NULL);
}

Contacto escucha_de(const Emisora *m, const char *dia)
{
    Contacto c = { NULL, 0 };
    int voz = m->idioma[0] != '-';                  /* en EiBi, «-CW», «-HF»… no son idiomas: son otros modos */
    contacto_poner(&c, ESC_DIA, dia);
    contacto_poner(&c, "CALL", m->emisora);
    contacto_poner_frecuencia(&c, (Hz)llround(m->khz * 1000));
    contacto_poner(&c, "SWL", "Y");
    if (!strcmp(m->idioma, "-CW")) contacto_poner(&c, "MODE", "CW");
    else if (!strcmp(m->nota, "USB") || !strcmp(m->nota, "LSB")) { contacto_poner(&c, "MODE", "SSB"); contacto_poner(&c, "SUBMODE", m->nota); }
    else if (voz && !*m->nota) contacto_poner(&c, "MODE", "AM");
    contacto_poner(&c, "QTH", m->sitio);
    contacto_poner(&c, "COUNTRY", m->tx_nombre);
    contacto_poner(&c, ESC_IDIOMA, *m->idioma_nombre ? m->idioma_nombre : m->idioma);
    contacto_poner(&c, ESC_DESTINO, m->destino);
    escucha_poner_numero(&c, ESC_DESDE, m->desde);
    escucha_poner_numero(&c, ESC_HASTA, m->hasta);
    escucha_poner_numero(&c, ESC_KW, m->kw > 0 ? m->kw : NAN);
    escucha_poner_numero(&c, ESC_ACIMUT, m->acimut >= 0 ? m->acimut : NAN);
    escucha_poner_numero(&c, ESC_LAT, m->lat);
    escucha_poner_numero(&c, ESC_LON, m->lon);
    return c;
}

int escucha_es(const Contacto *c, const Emisora *m)
{
    return contacto_frecuencia(c) == (Hz)llround(m->khz * 1000) && !strcmp(contacto_dar(c, "CALL"), m->emisora) && escucha_numero(c, ESC_DESDE) == m->desde
        && escucha_numero(c, ESC_HASTA) == m->hasta && !strcmp(contacto_dar(c, "QTH"), m->sitio) && !strcmp(contacto_dar(c, "COUNTRY"), m->tx_nombre)
        && !strcmp(contacto_dar(c, ESC_IDIOMA), *m->idioma_nombre ? m->idioma_nombre : m->idioma);
}

int escucha_estado(const Contacto *c)
{
    const char *e = contacto_dar(c, ESC_ESTADO);
    return !strcmp(e, "SI") ? ESC_OIDA : !strcmp(e, "NO") ? ESC_NO_OIDA : ESC_SIN_ANOTAR;
}

void escucha_poner_estado(Contacto *c, int estado)
{
    static const char *const V[] = { NULL, "SI", "NO" };
    contacto_poner(c, ESC_ESTADO, V[estado]);
    if (estado != ESC_OIDA) contacto_poner(c, "RST_SENT", NULL);
    if (estado != ESC_SIN_ANOTAR) return;
    contacto_poner(c, "QSO_DATE", NULL);
    contacto_poner(c, "TIME_ON", NULL);
    contacto_poner(c, ESC_SENAL, NULL);
}

int escucha_vacia(const Contacto *c) { return escucha_estado(c) == ESC_SIN_ANOTAR && !*contacto_dar(c, "NOTES"); }

int escucha_poner_hora(Contacto *c, const char *hhmm, double hasta)
{
    char h[7], f[9];
    double antes = contacto_hora(c);
    if (!adif_hora(hhmm, h)) return 0;
    h[4] = 0;
    double s = ((h[0] - '0') * 10 + h[1] - '0') * 3600 + ((h[2] - '0') * 10 + h[3] - '0') * 60, t;
    if (isfinite(antes)) t = floor((antes - s) / 86400 + 0.5) * 86400 + s;
    else t = floor((hasta + 600 - s) / 86400) * 86400 + s;
    time_t x = (time_t)t;
    struct tm m;
    gmtime_r(&x, &m);
    strftime(f, sizeof f, "%Y%m%d", &m);
    contacto_poner(c, "QSO_DATE", f);
    contacto_poner(c, "TIME_ON", h);
    return 1;
}

int sinpo_vale(const char *s)
{
    int k = 0;
    while (k < 5 && ((s[k] >= '1' && s[k] <= '5') || s[k] == 'X')) k++;
    return k == 5 && !s[5];
}

int escucha_sinpo(const Contacto *c, int lugar)
{
    const char *s = contacto_dar(c, "RST_SENT");
    return lugar >= 0 && lugar < 5 && sinpo_vale(s) && s[lugar] != 'X' ? s[lugar] - '0' : 0;
}

void escucha_poner_sinpo(Contacto *c, int lugar, int valor)
{
    char s[6] = "XXXXX";
    if (lugar < 0 || lugar > 4 || valor < 0 || valor > 5) return;
    if (sinpo_vale(contacto_dar(c, "RST_SENT"))) memcpy(s, contacto_dar(c, "RST_SENT"), 6);
    s[lugar] = valor ? (char)('0' + valor) : 'X';
    contacto_poner(c, "RST_SENT", strcmp(s, "XXXXX") ? s : NULL);
}

static int por_dia(const void *a, const void *b) { return strcmp(((const DiaEscucha *)b)->dia, ((const DiaEscucha *)a)->dia); }

int escuchas_dias(const Registro *r, DiaEscucha **v)
{
    int n = 0;
    DiaEscucha *d = calloc((size_t)r->n + 1, sizeof *d);
    if (!d) abort();
    for (int k = 0; k < r->n; k++) {
        const char *q = contacto_dar(&r->v[k], ESC_DIA);
        int j = 0, e = escucha_estado(&r->v[k]);
        if (strlen(q) != 8) continue;
        while (j < n && strcmp(d[j].dia, q)) j++;
        if (j == n) memcpy(d[n++].dia, q, 9);
        d[j].todas++;
        d[j].oidas += e == ESC_OIDA;
        d[j].no_oidas += e == ESC_NO_OIDA;
    }
    qsort(d, (size_t)n, sizeof *d, por_dia);
    *v = d;
    return n;
}
