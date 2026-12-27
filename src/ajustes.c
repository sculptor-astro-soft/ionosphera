/* Ionosphera — preferencias, estaciones y carpetas. Nada de esto sale de la computadora.
 * Copyright (C) 2026 Santiago Roland, Sculptor Astro Soft. GPL v3 o posterior. */
#include "app.h"

#include <glib/gstdio.h>

#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "../core/sas_compat.h"

#ifndef DATADIR
#define DATADIR "/usr/local/share/ionosphera"
#endif

static char *ruta_ini(void)
{
    char base[700];
    return g_build_filename(sas_user_config_dir(base, sizeof base), "ionosphera", "desktop.ini", NULL);
}

const char *dir_planes(void)
{
    static char *d;
    char base[700];
    if (!d) d = g_build_filename(sas_user_config_dir(base, sizeof base), "ionosphera", "bandas", NULL);
    return d;
}

static int entero(GKeyFile *k, const char *g, const char *c, int def)
{
    GError *e = NULL;
    int v = g_key_file_get_integer(k, g, c, &e);
    if (e) { g_error_free(e); return def; }
    return v;
}

static void texto(GKeyFile *k, const char *g, const char *c, char *dst, size_t n)
{
    char *s = g_key_file_get_string(k, g, c, NULL);
    g_strlcpy(dst, s ? s : "", n);
    g_free(s);
}

static double numero(GKeyFile *k, const char *g, const char *c, double max)
{
    char *s = g_key_file_get_string(k, g, c, NULL), *fin = NULL;
    double v = s && *s ? g_ascii_strtod(s, &fin) : NAN;
    if (!fin || fin == s || !isfinite(v) || fabs(v) > max) v = NAN;
    g_free(s);
    return v;
}

void ajustes_leer(Ajustes *a)
{
    memset(a, 0, sizeof *a);
    a->presentacion = 1;
    a->ruido = 1;
    a->actual = -1;
    a->estaciones = g_array_new(FALSE, TRUE, sizeof(Estacion));
    char *p = ruta_ini();
    GKeyFile *k = g_key_file_new();
    if (g_key_file_load_from_file(k, p, G_KEY_FILE_NONE, NULL)) {
        a->presentacion = entero(k, "app", "presentacion", 1);
        a->clasico = entero(k, "app", "tema", 0);
        a->ruido = CLAMP(entero(k, "app", "ruido", 1), 0, 3);
        a->clima_solo = entero(k, "app", "clima_solo", 0) != 0;
        texto(k, "app", "servicio", a->servicio, sizeof a->servicio);
        char g[32];
        for (int i = 1; g_snprintf(g, sizeof g, "estacion %d", i), g_key_file_has_group(k, g); i++) {
            Estacion e;
            memset(&e, 0, sizeof e);
            texto(k, g, "nombre", e.nombre, sizeof e.nombre);
            texto(k, g, "pais", e.pais, sizeof e.pais);
            if (!pais_buscar(e.pais)) e.pais[0] = 0;
            e.lat = numero(k, g, "lat", 90);
            e.lon = numero(k, g, "lon", 180);
            e.aficionado = entero(k, g, "aficionado", 0) != 0;
            texto(k, g, "indicativo", e.indicativo, sizeof e.indicativo);
            texto(k, g, "categoria", e.categoria, sizeof e.categoria);
            g_array_append_val(a->estaciones, e);
        }
        a->actual = entero(k, "app", "estacion", 1) - 1;
        if (a->actual < 0 || a->actual >= (int)a->estaciones->len) a->actual = a->estaciones->len ? 0 : -1;
    }
    g_key_file_free(k);
    g_free(p);
}

int ajustes_guardar(const Ajustes *a)
{
    char *p = ruta_ini(), *dir = g_path_get_dirname(p), g[32], n[G_ASCII_DTOSTR_BUF_SIZE];
    /* 0700: acá está dónde vive quien lo usa */
    g_mkdir_with_parents(dir, 0700);
    GKeyFile *k = g_key_file_new();
    g_key_file_set_integer(k, "app", "presentacion", a->presentacion);
    g_key_file_set_integer(k, "app", "tema", a->clasico);
    g_key_file_remove_key(k, "app", "nocturna", NULL);
    g_key_file_set_integer(k, "app", "ruido", a->ruido);
    g_key_file_set_integer(k, "app", "clima_solo", a->clima_solo);
    g_key_file_set_string(k, "app", "servicio", a->servicio);
    g_key_file_set_integer(k, "app", "estacion", a->actual + 1);
    for (guint i = 0; i < a->estaciones->len; i++) {
        const Estacion *e = &g_array_index(a->estaciones, Estacion, i);
        g_snprintf(g, sizeof g, "estacion %u", i + 1);
        g_key_file_set_string(k, g, "nombre", e->nombre);
        g_key_file_set_string(k, g, "pais", e->pais);
        if (isfinite(e->lat) && isfinite(e->lon)) {
            g_key_file_set_string(k, g, "lat", g_ascii_formatd(n, sizeof n, "%.6f", e->lat));
            g_key_file_set_string(k, g, "lon", g_ascii_formatd(n, sizeof n, "%.6f", e->lon));
        }
        g_key_file_set_integer(k, g, "aficionado", e->aficionado);
        g_key_file_set_string(k, g, "indicativo", e->indicativo);
        g_key_file_set_string(k, g, "categoria", e->categoria);
    }
    gsize largo;
    char *datos = g_key_file_to_data(k, &largo, NULL);
    int ok = g_file_set_contents(p, datos, (gssize)largo, NULL);     /* temporal y renombrar */
    if (ok) g_chmod(p, 0600);
    g_free(datos);
    g_key_file_free(k);
    g_free(dir);
    g_free(p);
    return ok;
}

const Estacion *ajustes_estacion(const Ajustes *a)
{
    return a->actual >= 0 ? &g_array_index(a->estaciones, Estacion, a->actual) : NULL;
}

static int tiene_datos(const char *d)
{
    char *p = g_build_filename(d, "bandas", "uit-r2.csv", NULL);
    int ok = g_file_test(p, G_FILE_TEST_EXISTS);
    g_free(p);
    return ok;
}

const char *dir_datos(void)
{
    static char d[1024];
    if (d[0]) return d;
    const char *env = g_getenv("IONO_DATOS");
    if (env && tiene_datos(env)) { g_strlcpy(d, env, sizeof d); return d; }
#ifndef _WIN32
    char exe[1024];
    ssize_t n = readlink("/proc/self/exe", exe, sizeof exe - 1);
    if (n <= 0) n = readlink("/proc/curproc/exe", exe, sizeof exe - 1);
    if (n > 0) {
        exe[n] = 0;
        char *arriba = g_path_get_dirname(exe);
        static const char *const REL[] = { "data", "../share/ionosphera" };
        for (int i = 0; i < 2 && !d[0]; i++) {
            char *c = g_build_filename(arriba, REL[i], NULL);
            if (tiene_datos(c)) g_strlcpy(d, c, sizeof d);
            g_free(c);
        }
        g_free(arriba);
        if (d[0]) return d;
    }
#endif
    char top[700];
    if (sas_prog_dir(top, sizeof top)) g_snprintf(d, sizeof d, "%s\\share\\ionosphera", top);
    else g_strlcpy(d, DATADIR, sizeof d);
    return d;
}
