/* Ionosphera — los registros ADIF en el disco (ver archivo.h).
 * Copyright (C) 2026 Santiago Roland, Sculptor Astro Soft. GPL v3 o posterior. */
#include "archivo.h"
#include "i18n.h"
#include "version.h"

#include <glib/gstdio.h>
#include <sys/stat.h>
#include "../core/sas_compat.h"

static void mirar(Archivo *a)
{
    struct stat st;
    int hay = stat(a->ruta, &st) == 0;
    a->fecha = hay ? st.st_mtime : 0;
    a->largo = hay ? (gint64)st.st_size : -1;
}

static void copiar(const Archivo *a, const char *final)
{
    char *t = NULL, *d = g_strconcat(a->ruta, final, NULL);
    gsize n;
    if (g_file_get_contents(a->ruta, &t, &n, NULL)) g_file_set_contents(d, t, (gssize)n, NULL);
    g_free(t);
    g_free(d);
}

int archivo_leer(Archivo *a, Registro *r, const char *nombre)
{
    char base[700];
    int mal = 0;
    a->ruta = g_build_filename(sas_user_data_dir(base, sizeof base), "ionosphera", nombre, NULL);
    a->roto = registro_leer(r, a->ruta, &mal) < 0;
    if (mal) { copiar(a, ".incompleto"); a->roto = 0; }
    mirar(a);
    return mal;
}

const char *archivo_escribir(Archivo *a, const Registro *r, const char **detalle)
{
    struct stat st;
    int hay = stat(a->ruta, &st) == 0;
    *detalle = a->ruta;
    if (a->roto) return _("El registro no se pudo leer, y no se escribe encima.");
    if ((hay ? (gint64)st.st_size : -1) != a->largo || (hay ? st.st_mtime : 0) != a->fecha) {
        *detalle = _("No se guardó, para no perder esos cambios. Copiá lo que escribiste, cerrá Ionosphera y volvé a abrirlo.");
        return _("Otro programa cambió el registro mientras estaba abierto.");
    }
    char *dir = g_path_get_dirname(a->ruta);
    g_mkdir_with_parents(dir, 0755);
    g_free(dir);
    if (hay && !a->respaldado) copiar(a, ".anterior");
    a->respaldado = 1;
    int ok = registro_guardar(r, a->ruta, IONO_VERSION, 0);
    mirar(a);
    return ok ? NULL : _("No se pudo guardar el registro en el disco.");
}
