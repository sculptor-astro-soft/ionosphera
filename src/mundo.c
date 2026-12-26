/* Ionosphera — la costa del mundo (ver mundo.h). Natural Earth 1:110m, dominio público.
 * Copyright (C) 2026 Santiago Roland, Sculptor Astro Soft. GPL v3 o posterior. */
#include "mundo.h"
#include "app.h"

#include <string.h>

static GPtrArray *costa;                 /* de GArray de puntos (lon, lat) */

static void leer_costa(void)
{
    char *r = g_build_filename(dir_datos(), "map", "world.txt", NULL), *t = NULL;
    costa = g_ptr_array_new();
    if (g_file_get_contents(r, &t, NULL, NULL)) {
        char **l = g_strsplit(t, "\n", -1);
        for (int i = 0; l[i]; i++) {
            if (strncmp(l[i], "L ", 2)) continue;
            char **q = g_strsplit(l[i] + 2, " ", -1);
            GArray *a = g_array_new(FALSE, FALSE, 2 * sizeof(double));
            for (int k = 0; q[k]; k++) {
                char *fin;
                double c[2] = { g_ascii_strtod(q[k], &fin), 0 };
                if (*fin != ',') continue;
                c[1] = g_ascii_strtod(fin + 1, NULL);
                g_array_append_vals(a, c, 1);
            }
            g_ptr_array_add(costa, a);
            g_strfreev(q);
        }
        g_strfreev(l);
    }
    g_free(t);
    g_free(r);
}

void mundo_costa(cairo_t *cr, double x, double y, double w, double h)
{
    if (!costa) leer_costa();
    for (guint i = 0; i < costa->len; i++) {
        const GArray *a = g_ptr_array_index(costa, i);
        const double (*c)[2] = (const double (*)[2])(const void *)a->data;
        for (guint k = 0; k < a->len; k++) {
            double px = x + (c[k][0] + 180) / 360 * w, py = y + (90 - c[k][1]) / 180 * h;
            if (k) cairo_line_to(cr, px, py); else cairo_move_to(cr, px, py);
        }
        cairo_stroke(cr);
    }
}
