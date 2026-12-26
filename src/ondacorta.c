/* Ionosphera — la pestaña «Onda corta»: qué emisoras están al aire, según sus horarios.
 *
 * Los horarios los baja cada computadora directo de EiBi y del HFCC, solo cuando el usuario lo pide. El HFCC no dice que se pueda
 * redistribuir: lo suyo no sale de acá. La distancia, el rumbo y la señal estimada se calculan acá y no se mandan a ningún lado.
 * Copyright (C) 2026 Santiago Roland, Sculptor Astro Soft. GPL v3 o posterior. */
#include "ondacorta.h"
#include "escuchaspag.h"
#include "noticiaspag.h"
#include "i18n.h"
#include "mundo.h"
#include "red.h"
#include "../core/emisoras.h"
#include "../core/clima.h"
#include "../core/geo.h"
#include "../core/propagacion.h"

#include <gdk/gdkkeysyms.h>
#include <glib/gstdio.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include "../core/sas_compat.h"

enum { ARCH_README, ARCH_EIBI, ARCH_HFCC, ARCH_CICLO, N_ARCH };
static const struct { const char *url, *archivo, *nombre; } ARCH[N_ARCH] = {
    { "http://www.eibispace.de/dx/README.TXT", "eibi-README.TXT", "EiBi" },
    { "http://www.eibispace.de/dx/sked-%s.csv", "eibi-%s.csv", "EiBi" },
    { "https://new.hfcc.org/data/%s/%sallx2.zip", "hfcc-%s.zip", "HFCC" },
    { "https://services.swpc.noaa.gov/json/solar-cycle/predicted-solar-cycle.json", "ciclo-solar.json", "NOAA" } };

#define ANCHO 5000.0                    /* Hz del receptor, para el ruido que entra: el de una radio común en AM */
#define SIN_CALCULAR -1000.0f
#define SIN_SENAL -999.0f               /* no se puede: falta la potencia, el lugar o las manchas */
#define BANDA_CORTA 1                   /* lo que se muestra al empezar; 0 es todo, desde la onda larga */
enum { CUANDO_AHORA, CUANDO_HORA, CUANDO_HOY };
enum { S_CUAL, S_ESTADO, S_KHZ, S_EMISORA, S_IDIOMA, S_DESDE, S_DIAS, S_SITIO, S_KW, S_KM, S_RUMBO, S_SENAL, S_COLUMNAS };

static struct {
    App       *a;
    Emisoras   e;
    char       temp[4];                 /* la temporada de lo que está leído */
    int        intentado;               /* ya se buscó en el disco */
    double     bajado;
    int        pendientes, fallas, llenando, bandas_hechas;
    GString   *fallaron;
    GArray    *visibles;                /* int: los índices de la lista, para no rehacerla si no cambió nada */
    GArray    *candidatas;              /* int: las que pasan los demás filtros, antes de mirar la señal */
    int        cual, sobre;             /* la elegida y la que está bajo el puntero; −1 si no hay */
    char       otras_de[200];           /* la emisora de la lista de otras emisiones, que se ve en «Mis estaciones» */
    int        otras_menos;             /* y cuál no va, porque es la elegida ahí */
    GtkListStore *mo;
    GtkWidget *otras, *lo, *web, *fuente;
    int        falta, forzar;           /* el filtro de la señal espera el cálculo; y hay que rehacer la lista cuando termine */
    guint      espera;
    /* la señal estimada, de todas las emisiones, para una hora y un lugar */
    Propagacion *prop;
    float     *senal;
    char      *ciclo;                   /* el pronóstico del ciclo solar de NOAA, como vino */
    double     manchas, lat, lon;
    int        hora_utc, mes, ruido_usado, paso;
    guint      calculo;
    GtkListStore *m;
    GtkWidget *emisora, *idioma, *banda, *cuando, *hora, *khz, *ruido, *minima, *cuantas;
    GtkWidget *lista, *ficha, *mapa, *estado, *boton, *anotar;
    GPtrArray *idiomas;                 /* los códigos del combo, en su orden */
    GArray    *bandas;                  /* Hz desde y hasta, de a pares */
} O = { .cual = -1, .sobre = -1, .otras_menos = -1 };

/* ---- los archivos ---- */

static char *ruta(int k, const char *t)
{
    char base[700], *n = g_strdup_printf(ARCH[k].archivo, t);
    char *r = g_build_filename(sas_user_cache_dir(base, sizeof base), "ionosphera", "emisoras", n, NULL);
    g_free(n);
    return r;
}

static int por_nombre(const void *a, const void *b) { return g_utf8_collate((*(const Codigo *const *)a)->nombre, (*(const Codigo *const *)b)->nombre); }

/* Los idiomas que aparecen en los horarios. */
static void llenar_idiomas(void)
{
    GHashTable *h = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    GPtrArray *v = g_ptr_array_new();
    char *antes = NULL;
    int k = gtk_combo_box_get_active(GTK_COMBO_BOX(O.idioma));
    if (k > 0 && (guint)k <= O.idiomas->len) antes = g_strdup(g_ptr_array_index(O.idiomas, k - 1));
    for (int i = 0; i < O.e.n; i++) {
        char **p = g_strsplit(O.e.v[i].idioma, ",", -1);
        for (int j = 0; p[j]; j++) if (*p[j]) g_hash_table_replace(h, g_strdup(p[j]), GINT_TO_POINTER(1));
        g_strfreev(p);
    }
    for (int i = 0; i < O.e.n_idiomas; i++) if (g_hash_table_lookup(h, O.e.idiomas[i].codigo)) g_ptr_array_add(v, &O.e.idiomas[i]);
    if (v->len) qsort(v->pdata, v->len, sizeof(gpointer), por_nombre);
    O.llenando++;
    gtk_list_store_clear(GTK_LIST_STORE(gtk_combo_box_get_model(GTK_COMBO_BOX(O.idioma))));
    gtk_combo_box_append_text(GTK_COMBO_BOX(O.idioma), _("Todos"));
    g_ptr_array_set_size(O.idiomas, 0);
    int activo = 0;
    for (guint i = 0; i < v->len; i++) {
        const Codigo *c = g_ptr_array_index(v, i);
        gtk_combo_box_append_text(GTK_COMBO_BOX(O.idioma), c->nombre);
        g_ptr_array_add(O.idiomas, g_strdup(c->codigo));
        if (antes && !strcmp(antes, c->codigo)) activo = (int)i + 1;
    }
    gtk_combo_box_set_active(GTK_COMBO_BOX(O.idioma), activo);
    O.llenando--;
    g_free(antes);
    g_ptr_array_free(v, TRUE);
    g_hash_table_destroy(h);
}

static void parar_calculo(void) { if (O.calculo) g_source_remove(O.calculo); O.calculo = 0; }

/* Lee lo bajado de la temporada en curso. 1 si hay algo. */
static int leer(void)
{
    char t[4], *d[N_ARCH] = { NULL };
    gsize n[N_ARCH] = { 0 };
    struct stat st;
    temporada((double)time(NULL), t);
    O.intentado = 1;
    O.bajado = 0;
    for (int k = 0; k < N_ARCH; k++) {
        char *r = ruta(k, t);
        if (g_file_get_contents(r, &d[k], &n[k], NULL) && k == ARCH_EIBI && stat(r, &st) == 0) O.bajado = (double)st.st_mtime;
        g_free(r);
    }
    parar_calculo();
    g_free(O.senal);
    O.senal = NULL;
    g_free(O.ciclo);
    O.ciclo = d[ARCH_CICLO];
    d[ARCH_CICLO] = NULL;
    O.cual = O.sobre = -1;
    O.otras_menos = -2;                                 /* los índices ya no valen */
    if (O.mo) gtk_list_store_clear(O.mo);
    O.falta = 0;
    g_array_set_size(O.visibles, 0);
    g_array_set_size(O.candidatas, 0);
    gtk_list_store_clear(O.m);                         /* antes de liberar: la lista apunta a los índices */
    emisoras_liberar(&O.e);
    int ok = d[ARCH_EIBI] && d[ARCH_README] && emisoras_leer(&O.e, d[ARCH_EIBI], n[ARCH_EIBI], d[ARCH_README], n[ARCH_README]);
    if (ok && d[ARCH_HFCC]) emisoras_sumar_hfcc(&O.e, d[ARCH_HFCC], n[ARCH_HFCC]);
    g_strlcpy(O.temp, ok ? t : "", sizeof O.temp);
    for (int k = 0; k < N_ARCH; k++) g_free(d[k]);
    llenar_idiomas();
    return ok;
}

/* ---- la señal estimada ---- */

static const char *const GRADO[] = { N_("demasiado débil"), N_("apenas utilizable"), N_("aceptable"), N_("buena") };      /* los de prop_grado() */
static const Estacion *mia(void);
static void mostrar_ficha(void);
static int momento(double *t);
static void filtrar(int forzar);

/* Los mapas de ese mes, de 1 a 12. */
static int abrir_mes(int mes)
{
    if (O.prop && prop_mes(O.prop) == mes) return 1;
    char *r = g_build_filename(dir_datos(), "propagacion", "coef.bin", NULL);
    prop_cerrar(O.prop);
    O.prop = prop_abrir(r, mes);
    g_free(r);
    return O.prop != NULL;
}

/* Prepara todo para la hora que se mira. Si cambió algo, lo calculado antes ya no vale. 0 si no se puede calcular. */
static int preparar(void)
{
    const Estacion *e = mia();
    double t;
    struct tm m;
    if (!e || !O.e.n || !O.ciclo || !momento(&t) || gtk_combo_box_get_active(GTK_COMBO_BOX(O.cuando)) == CUANDO_HOY) return 0;
    time_t x = (time_t)(t + 1800);                       /* P.533 va de hora en hora: la más cercana */
    gmtime_r(&x, &m);
    double manchas = clima_manchas(O.ciclo, m.tm_year + 1900, m.tm_mon + 1);
    if (!abrir_mes(m.tm_mon + 1) || !isfinite(manchas)) return 0;
    if (!O.senal || O.hora_utc != m.tm_hour || O.mes != m.tm_mon || O.manchas != manchas || O.lat != e->lat || O.lon != e->lon || O.ruido_usado != O.a->aj.ruido) {
        O.senal = g_renew(float, O.senal, O.e.n);
        for (int k = 0; k < O.e.n; k++) O.senal[k] = SIN_CALCULAR;
        O.hora_utc = m.tm_hour;
        O.mes = m.tm_mon;
        O.manchas = manchas;
        O.lat = e->lat;
        O.lon = e->lon;
        O.ruido_usado = O.a->aj.ruido;
    }
    return 1;
}

/* Una emisión. Con kw en 0, la antena y la potencia de siempre: sirve para la MUF. */
static int una_senal(const Emisora *m, PropSalida *s)
{
    PropPedido q = { m->lat, m->lon, O.lat, O.lon, m->khz, m->kw > 0 ? m->kw : 1, O.hora_utc, O.manchas, ANCHO, (Ruido)O.a->aj.ruido };
    return isfinite(m->lat) && abrir_mes(O.mes + 1) && prop_calcular(O.prop, &q, s);
}

/* Pone en la lista lo calculado, sin que se mueva mientras tanto. */
static void poner_senales(void)
{
    GtkTreeIter it;
    int col = 0;
    GtkSortType orden = GTK_SORT_ASCENDING;
    gboolean ord = gtk_tree_sortable_get_sort_column_id(GTK_TREE_SORTABLE(O.m), &col, &orden);
    if (ord && col == S_SENAL) gtk_tree_sortable_set_sort_column_id(GTK_TREE_SORTABLE(O.m), GTK_TREE_SORTABLE_UNSORTED_SORT_COLUMN_ID, GTK_SORT_ASCENDING);
    for (gboolean si = gtk_tree_model_get_iter_first(GTK_TREE_MODEL(O.m), &it); si; si = gtk_tree_model_iter_next(GTK_TREE_MODEL(O.m), &it)) {
        int k;
        gtk_tree_model_get(GTK_TREE_MODEL(O.m), &it, S_CUAL, &k, -1);
        gtk_list_store_set(O.m, &it, S_SENAL, (double)(O.senal ? O.senal[k] : SIN_SENAL), -1);
    }
    if (ord && col == S_SENAL) gtk_tree_sortable_set_sort_column_id(GTK_TREE_SORTABLE(O.m), col, orden);
}

/* De a poco, cuando la ventana no tiene otra cosa que hacer. */
static gboolean calcular(gpointer nada)
{
    gint64 fin = g_get_monotonic_time() + 15000;
    while (O.paso < (int)O.candidatas->len) {
        int k = g_array_index(O.candidatas, int, O.paso++);
        PropSalida s;
        if (O.senal[k] > SIN_CALCULAR) continue;
        O.senal[k] = O.e.v[k].kw > 0 && una_senal(&O.e.v[k], &s) ? (float)s.sr : SIN_SENAL;
        if (g_get_monotonic_time() > fin) return TRUE;
    }
    O.calculo = 0;
    poner_senales();
    if (O.falta) { O.falta = 0; filtrar(O.forzar); }
    else mostrar_ficha();
    return FALSE;
}

static void empezar_calculo(void)
{
    int se_puede = preparar();
    parar_calculo();
    gtk_widget_set_sensitive(O.minima, se_puede);
    if (!se_puede) { g_free(O.senal); O.senal = NULL; poner_senales(); return; }
    O.paso = 0;
    O.calculo = g_idle_add(calcular, NULL);
}

/* ---- la lista ---- */

static const Estacion *mia(void)
{
    const Estacion *e = ajustes_estacion(&O.a->aj);
    return e && isfinite(e->lat) && isfinite(e->lon) ? e : NULL;
}

/* El momento que se mira. 0 si la hora escrita no se entiende. */
static int momento(double *t)
{
    char h[7];
    *t = (double)time(NULL);
    if (gtk_combo_box_get_active(GTK_COMBO_BOX(O.cuando)) != CUANDO_HORA) return 1;
    char *s = g_strstrip(g_strdup(gtk_entry_get_text(GTK_ENTRY(O.hora))));
    int ok = adif_hora(s, h);
    if (ok) *t = floor(*t / 86400) * 86400 + ((h[0] - '0') * 10 + h[1] - '0') * 3600 + ((h[2] - '0') * 10 + h[3] - '0') * 60;
    g_free(s);
    return ok;
}

static char *dias_visible(const Emisora *m)
{
    static const char *const D[7] = { N_("lu"), N_("ma"), N_("mi"), N_("ju"), N_("vi"), N_("sá"), N_("do") };
    static const struct { const char *c, *t; } NOTA[] = { { "irr", N_("irregular") }, { "alt", N_("alternativa") }, { "tent", N_("a confirmar") }, { "test", N_("a prueba") } };
    if (!m->dias) {
        for (guint k = 0; k < G_N_ELEMENTS(NOTA); k++) if (!strcmp(m->nota, NOTA[k].c)) return g_strdup(_(NOTA[k].t));
        return g_strdup(m->nota);
    }
    if (m->dias == 127) return g_strdup("");
    GString *s = g_string_new(NULL);
    for (int k = 0; k < 7; k++) {
        if (!(m->dias >> k & 1)) continue;
        int z = k;
        while (z < 6 && m->dias >> (z + 1) & 1) z++;
        if (s->len) g_string_append_c(s, ' ');
        g_string_append(s, _(D[k]));
        if (z > k + 1) { g_string_append_printf(s, "–%s", _(D[z])); k = z; }
    }
    return g_string_free(s, FALSE);
}

/* «Mul» y «Und» son del HFCC: varios idiomas, y no lo dice. */
static const char *nombre_idioma(const Emisora *m)
{
    return *m->idioma_nombre ? m->idioma_nombre : !strcmp(m->idioma, "Mul") ? _("varios idiomas") : !strcmp(m->idioma, "Und") ? "" : m->idioma;
}

static const char *lugar(const Emisora *m) { return *m->sitio ? m->sitio : m->tx_nombre; }

static int tiene_idioma(const char *lista, const char *c)
{
    size_t n = strlen(c);
    for (const char *p = lista; (p = strstr(p, c)); p++) if ((p == lista || p[-1] == ',') && (!p[n] || p[n] == ',')) return 1;
    return 0;
}

static char *simple(const char *s) { char *a = g_utf8_normalize(s, -1, G_NORMALIZE_ALL), *b = a ? g_utf8_casefold(a, -1) : g_strdup(""), *w = b; g_free(a);
    for (const char *p = b; *p; p = g_utf8_next_char(p)) if (g_unichar_type(g_utf8_get_char(p)) != G_UNICODE_NON_SPACING_MARK) { int n = g_utf8_skip[*(const guchar *)p]; memmove(w, p, (size_t)n); w += n; }
    *w = 0; return b; }

static void mostrar_ficha(void);

static void contar(int n, int dudosas, int sin_estimar)
{
    char *t;
    if (!O.e.n) t = g_strdup("");
    else if (sin_estimar) t = g_strdup_printf(_("%d emisiones. Otras %d no se muestran: falta un dato para estimar su señal."), n, sin_estimar);
    else if (dudosas) t = g_strdup_printf(_("%d emisiones, %d dudosas (?)"), n, dudosas);
    else t = g_strdup_printf(_("%d emisiones"), n);
    gtk_label_set_text(GTK_LABEL(O.cuantas), t);
    g_free(t);
}

/* Rehace la lista con los filtros. Si queda igual que antes, no la toca: así no salta mientras se mira. Para filtrar por la señal
 * primero hay que calcularla: mientras tanto queda la lista de antes. */
static void filtrar(int forzar)
{
    double t, khz = 0, b0 = 0, b1 = 0;
    int cu = gtk_combo_box_get_active(GTK_COMBO_BOX(O.cuando)), id = gtk_combo_box_get_active(GTK_COMBO_BOX(O.idioma)), ba = gtk_combo_box_get_active(GTK_COMBO_BOX(O.banda)), dudosas = 0, minima = gtk_combo_box_get_active(GTK_COMBO_BOX(O.minima)), sin_estimar = 0;
    if (O.llenando || !O.lista) return;
    if (!momento(&t)) { gtk_label_set_text(GTK_LABEL(O.cuantas), _("La hora no se entiende: por ejemplo 21:05, en UTC.")); return; }
    char *s = g_strstrip(g_strdup(gtk_entry_get_text(GTK_ENTRY(O.khz))));
    if (*s) { Hz f = leer_frecuencia(s); khz = f > 0 ? (double)f / 1000 : -1; }
    g_free(s);
    if (khz < 0) { gtk_label_set_text(GTK_LABEL(O.cuantas), _("Esa frecuencia no se entiende. Por ejemplo: 7150, 14.2 MHz.")); return; }
    if (ba > 0 && 2 * (guint)ba <= O.bandas->len) { b0 = (double)g_array_index(O.bandas, Hz, 2 * ba - 2) / 1000; b1 = (double)g_array_index(O.bandas, Hz, 2 * ba - 1) / 1000; }
    char *texto = simple(gtk_entry_get_text(GTK_ENTRY(O.emisora))), **pal = g_strsplit_set(texto, " \t", -1);
    const char *idioma = id > 0 && (guint)id <= O.idiomas->len ? g_ptr_array_index(O.idiomas, id - 1) : NULL;
    GArray *v = g_array_new(FALSE, FALSE, sizeof(int)), *es = g_array_new(FALSE, FALSE, sizeof(int));
    for (int k = 0; k < O.e.n; k++) {
        const Emisora *m = &O.e.v[k];
        if ((khz > 0 && fabs(m->khz - khz) > 5) || (b1 > 0 && (m->khz < b0 || m->khz > b1)) || (idioma && !tiene_idioma(m->idioma, idioma))) continue;
        int x = cu == CUANDO_HOY ? emisora_ese_dia(m, t) : emisora_al_aire(m, t), va = x != 0;
        if (va && *texto) {
            char *j = g_strjoin(" ", m->emisora, m->sitio, m->tx_nombre, NULL), *q = simple(j);
            for (int i = 0; pal[i] && va; i++) va = strstr(q, pal[i]) != NULL;
            g_free(j);
            g_free(q);
        }
        if (!va) continue;
        g_array_append_val(v, k);
        g_array_append_val(es, x);
    }
    g_strfreev(pal);
    g_free(texto);
    g_array_set_size(O.candidatas, 0);
    if (v->len) g_array_append_vals(O.candidatas, v->data, v->len);
    O.falta = 0;
    if (minima > 0 && preparar()) {
        guint q = 0;
        for (guint i = 0; i < v->len; i++) O.falta |= O.senal[g_array_index(v, int, i)] <= SIN_CALCULAR;
        if (O.falta) {
            O.forzar = forzar;
            g_array_free(v, TRUE);
            g_array_free(es, TRUE);
            gtk_label_set_text(GTK_LABEL(O.cuantas), _("Calculando la señal…"));
            empezar_calculo();
            return;
        }
        for (guint i = 0; i < v->len; i++) {
            float s = O.senal[g_array_index(v, int, i)];
            sin_estimar += s == SIN_SENAL;
            if (s == SIN_SENAL || prop_grado(s, ANCHO) < minima) continue;
            g_array_index(v, int, q) = g_array_index(v, int, i);
            g_array_index(es, int, q++) = g_array_index(es, int, i);
        }
        g_array_set_size(v, q);
        g_array_set_size(es, q);
    }
    for (guint i = 0; i < es->len; i++) dudosas += g_array_index(es, int, i) < 0;
    contar((int)v->len, dudosas, sin_estimar);
    if (forzar || v->len != O.visibles->len || (v->len && memcmp(v->data, O.visibles->data, v->len * sizeof(int)))) {
        const Estacion *e = mia();
        GtkTreeIter it, elegida;
        int hay = 0, col;
        GtkSortType orden;
        O.llenando++;
        gtk_tree_view_set_model(GTK_TREE_VIEW(O.lista), NULL);
        int ord = gtk_tree_sortable_get_sort_column_id(GTK_TREE_SORTABLE(O.m), &col, &orden);
        gtk_tree_sortable_set_sort_column_id(GTK_TREE_SORTABLE(O.m), GTK_TREE_SORTABLE_UNSORTED_SORT_COLUMN_ID, GTK_SORT_ASCENDING);
        gtk_list_store_clear(O.m);
        for (guint i = 0; i < v->len; i++) {
            int k = g_array_index(v, int, i);
            const Emisora *m = &O.e.v[k];
            char *d = dias_visible(m);
            int con = e && isfinite(m->lat);
            gtk_list_store_insert_with_values(O.m, &it, -1, S_CUAL, k, S_ESTADO, g_array_index(es, int, i), S_KHZ, m->khz, S_EMISORA, m->emisora, S_IDIOMA, nombre_idioma(m),
                S_DESDE, m->desde, S_DIAS, d, S_SITIO, lugar(m), S_KW, m->kw, S_KM, con ? geo_distancia(e->lat, e->lon, m->lat, m->lon) : -1.0, S_RUMBO, con ? geo_rumbo(e->lat, e->lon, m->lat, m->lon) : -1.0, S_SENAL, (double)(O.senal ? O.senal[k] : SIN_SENAL), -1);
            if (k == O.cual) { elegida = it; hay = 1; }
            g_free(d);
        }
        if (ord) gtk_tree_sortable_set_sort_column_id(GTK_TREE_SORTABLE(O.m), col, orden);
        gtk_tree_view_set_model(GTK_TREE_VIEW(O.lista), GTK_TREE_MODEL(O.m));
        if (hay) {
            GtkTreePath *p = gtk_tree_model_get_path(GTK_TREE_MODEL(O.m), &elegida);
            gtk_tree_selection_select_path(gtk_tree_view_get_selection(GTK_TREE_VIEW(O.lista)), p);
            gtk_tree_view_scroll_to_cell(GTK_TREE_VIEW(O.lista), p, NULL, FALSE, 0, 0);
            gtk_tree_path_free(p);
        } else O.cual = -1;
        O.sobre = -1;
        O.llenando--;
        g_array_set_size(O.visibles, 0);
        if (v->len) g_array_append_vals(O.visibles, v->data, v->len);
    }
    g_array_free(v, TRUE);
    g_array_free(es, TRUE);
    empezar_calculo();
    mostrar_ficha();
}

/* ---- la ficha ---- */

/* Las otras emisiones de la misma emisora: primero las que están al aire. */
static int al_aire_ahora(int k) { return emisora_al_aire(&O.e.v[k], (double)time(NULL)) == 1; }
static int por_otras(const void *a, const void *b)
{
    int p = *(const int *)a, q = *(const int *)b, x = al_aire_ahora(q) - al_aire_ahora(p);
    const Emisora *m = &O.e.v[p], *n = &O.e.v[q];
    return x ? x : m->khz < n->khz ? -1 : m->khz > n->khz ? 1 : m->desde != n->desde ? m->desde - n->desde : p - q;
}
static void llenar_otras(void)
{
    GArray *v = g_array_new(FALSE, FALSE, sizeof(int));
    for (int k = 0; *O.otras_de && k < O.e.n; k++) if (k != O.otras_menos && !strcmp(O.e.v[k].emisora, O.otras_de)) g_array_append_val(v, k);
    if (v->len) qsort(v->data, v->len, sizeof(int), por_otras);
    gtk_list_store_clear(O.mo);
    for (guint i = 0; i < v->len; i++) {
        int k = g_array_index(v, int, i);
        const Emisora *n = &O.e.v[k];
        char f[32], h[32], *d = dias_visible(n);
        g_snprintf(f, sizeof f, "%g", n->khz);
        g_snprintf(h, sizeof h, "%02d:%02d–%02d:%02d", n->desde / 60, n->desde % 60, n->hasta / 60, n->hasta % 60);
        gtk_list_store_insert_with_values(O.mo, NULL, -1, 0, k, 1, f, 2, h, 3, nombre_idioma(n), 4, al_aire_ahora(k) ? PANGO_WEIGHT_BOLD : PANGO_WEIGHT_NORMAL, 5, d, -1);
        g_free(d);
    }
    char *t = !*O.otras_de ? g_strdup("") : v->len ? g_strdup_printf(_("Otras emisiones de %s: %d"), O.otras_de, (int)v->len) : g_strdup_printf(_("%s no tiene otras emisiones en el horario."), O.otras_de);
    gtk_label_set_text(GTK_LABEL(O.otras), t);
    g_free(t);
    g_array_free(v, TRUE);
}

void ondacorta_otras_de(const Contacto *c)
{
    const Emisora *m = c ? ondacorta_buscar(c) : NULL;
    const char *n = c ? contacto_dar(c, "CALL") : "";
    int menos = m ? (int)(m - O.e.v) : -1;
    if (O.otras_menos == menos && !strcmp(O.otras_de, n)) return;          /* sin rehacerla: se perdería por dónde iba */
    O.otras_menos = menos;
    g_strlcpy(O.otras_de, n, sizeof O.otras_de);
    llenar_otras();
}

static void mostrar_ficha(void)
{
    gtk_widget_set_sensitive(O.web, O.cual >= 0);
    gtk_widget_set_sensitive(O.fuente, O.cual >= 0);
    gtk_widget_queue_draw(O.mapa);
    gtk_widget_set_sensitive(O.anotar, O.cual >= 0);
    if (O.cual < 0) {
        gtk_label_set_text(GTK_LABEL(O.ficha), !O.e.n ? _("Apretá «Actualizar» para bajar los horarios de esta temporada. Son unos 800 kB, y después sirven sin conexión.") : _("Elegí una emisora de la lista, o un transmisor del mapa."));
        return;
    }
    const Emisora *m = &O.e.v[O.cual];
    const Estacion *e = mia();
    GString *s = g_string_new(NULL);
    char *t = g_markup_printf_escaped("<b>%s</b>, <b>%g kHz</b>", m->emisora, m->khz);
    g_string_append(s, t);
    g_free(t);
#define R(...) do { t = g_markup_printf_escaped(__VA_ARGS__); g_string_append_c(s, '\n'); g_string_append(s, t); g_free(t); } while (0)
    if (*nombre_idioma(m)) R("%s", nombre_idioma(m));
    char *d = dias_visible(m);
    R("%02d:%02d–%02d:%02d UTC%s%s", m->desde / 60, m->desde % 60, m->hasta / 60, m->hasta % 60, *d ? ", " : "", d);
    g_free(d);
    if (*m->destino) R(_("Hacia: %s"), m->destino);
    if (*m->sitio) R(_("Transmisor: %s, %s"), m->sitio, m->tx_nombre);
    else if (*m->tx_nombre) R(_("Transmisor: %s"), m->tx_nombre);
    else R("%s", _("No se sabe desde dónde transmite."));
    if (m->kw > 0 && m->acimut >= 0) R(_("%g kW, antena a %d°"), m->kw, m->acimut);
    else if (m->kw > 0) R("%g kW", m->kw);
    if (e && isfinite(m->lat)) R(_("Desde tu estación: %.0f km, rumbo %.0f°"), geo_distancia(e->lat, e->lon, m->lat, m->lon), geo_rumbo(e->lat, e->lon, m->lat, m->lon));
    if (e && isfinite(m->lat) && m->acimut >= 0) R(_("La antena apunta a %.0f° de tu rumbo"), fabs(remainder(m->acimut - geo_rumbo(m->lat, m->lon, e->lat, e->lon), 360)));
    PropSalida s533;
    if (e && isfinite(m->lat) && m->khz >= 2000 && m->khz <= 30000) {
        if (preparar() && una_senal(m, &s533)) {
            if (m->kw <= 0) R("%s", _("No se sabe la potencia: no se estima la señal."));
            else if (s533.sr < -40) R("%s", _("Señal estimada: ninguna."));
            else R(_("Señal estimada: %.0f dB sobre el ruido, %s"), s533.sr, _(GRADO[prop_grado(s533.sr, ANCHO)]));
            R(_("MUF: %.1f MHz a las %02d UTC"), s533.muf, O.hora_utc);
        } else if (!O.ciclo) R("%s", _("Para estimar la señal, apretá «Actualizar»: falta el pronóstico de manchas solares."));
    }
    if (m->oida) R(_("Última escucha anotada en EiBi: %02d/%d"), m->oida % 100, m->oida / 100);
    g_string_append_printf(s, "\n<small>%s</small>", m->solo_hfcc ? "HFCC" : m->kw > 0 ? _("EiBi; la potencia, del HFCC") : "EiBi");
#undef R
    gtk_label_set_markup(GTK_LABEL(O.ficha), s->str);
    g_string_free(s, TRUE);
}

/* ---- el mapa ---- */

static Marco marco(void)
{
    double an = O.mapa->allocation.width - 8, al = O.mapa->allocation.height - 8;
    Marco m = { 0, 0, MIN(an, al * 2), 0 };
    m.h = m.w / 2;
    m.x = floor(an + 8 - m.w - 4);                      /* a la derecha: el resto es para la información */
    m.y = 4;
    return m;
}
#define MX(lon) MUNDO_X(m, lon)
#define MY(lat) MUNDO_Y(m, lat)

static gboolean al_dibujar(GtkWidget *w, GdkEventExpose *ev, gpointer nada)
{
    cairo_t *cr = gdk_cairo_create(w->window);
    Marco m = marco();
    const Estacion *e = mia();
    double t;
    gdk_cairo_region(cr, ev->region);
    cairo_clip(cr);
    gdk_cairo_set_source_color(cr, &w->style->bg[GTK_STATE_NORMAL]);
    cairo_paint(cr);
    if (m.w < 60) { cairo_destroy(cr); return TRUE; }
    momento(&t);
    mundo_fondo(cr, m, gtk_combo_box_get_active(GTK_COMBO_BOX(O.cuando)) != CUANDO_HOY ? t : NAN);
    cairo_set_source_rgb(cr, 0.80, 0.35, 0.10);
    for (guint i = 0; i < O.visibles->len; i++) {
        const Emisora *x = &O.e.v[g_array_index(O.visibles, int, i)];
        if (isfinite(x->lat)) { cairo_rectangle(cr, floor(MX(x->lon)) - 1, floor(MY(x->lat)) - 1, 3, 3); }
    }
    cairo_fill(cr);
    const Emisora *x = O.cual >= 0 && isfinite(O.e.v[O.cual].lat) ? &O.e.v[O.cual] : NULL;
    if (x && e) mundo_camino(cr, m, e->lat, e->lon, x->lat, x->lon);
    if (x) mundo_punto(cr, MX(x->lon), MY(x->lat), PUNTO_ELEGIDO);
    x = O.sobre >= 0 && O.sobre != O.cual && isfinite(O.e.v[O.sobre].lat) ? &O.e.v[O.sobre] : NULL;
    if (x) mundo_punto(cr, MX(x->lon), MY(x->lat), PUNTO_SOBRE);                    /* la que está bajo el puntero en la lista */
    if (e) mundo_punto(cr, MX(e->lon), MY(e->lat), PUNTO_PROPIO);
    cairo_destroy(cr);
    return TRUE;
}

static void elegir(int cual)
{
    GtkTreeIter it;
    GtkTreeModel *mo = GTK_TREE_MODEL(O.m);
    for (gboolean si = gtk_tree_model_get_iter_first(mo, &it); si; si = gtk_tree_model_iter_next(mo, &it)) {
        int k;
        gtk_tree_model_get(mo, &it, S_CUAL, &k, -1);
        if (k != cual) continue;
        GtkTreePath *p = gtk_tree_model_get_path(mo, &it);
        gtk_tree_view_set_cursor(GTK_TREE_VIEW(O.lista), p, NULL, FALSE);
        gtk_tree_view_scroll_to_cell(GTK_TREE_VIEW(O.lista), p, NULL, TRUE, 0.4f, 0);
        gtk_tree_path_free(p);
        return;
    }
}

/* La fila bajo el puntero, para marcarla en el mapa. */
static void poner_sobre(int k)
{
    if (k == O.sobre) return;
    O.sobre = k;
    gtk_widget_queue_draw(O.mapa);
}
static gboolean al_pasar(GtkWidget *w, GdkEventMotion *ev, gpointer nada)
{
    GtkTreePath *p = NULL;
    GtkTreeIter it;
    int k = -1;
    if (ev->window == gtk_tree_view_get_bin_window(GTK_TREE_VIEW(w)) && gtk_tree_view_get_path_at_pos(GTK_TREE_VIEW(w), (int)ev->x, (int)ev->y, &p, NULL, NULL, NULL)) {
        if (gtk_tree_model_get_iter(GTK_TREE_MODEL(O.m), &it, p)) gtk_tree_model_get(GTK_TREE_MODEL(O.m), &it, S_CUAL, &k, -1);
        gtk_tree_path_free(p);
    }
    poner_sobre(k);
    return FALSE;
}
static gboolean al_salir(GtkWidget *w, GdkEventCrossing *ev, gpointer nada) { poner_sobre(-1); return FALSE; }

/* Un clic elige el transmisor más cercano. Si ahí hay varias emisiones, cada clic pasa a la siguiente. */
static gboolean al_clic(GtkWidget *w, GdkEventButton *ev, gpointer nada)
{
    Marco m = marco();
    double mejor = 144;
    int cerca = -1, primera = -1, sigue = -1;
    if (ev->button != 1 || ev->type != GDK_BUTTON_PRESS) return FALSE;
    for (guint i = 0; i < O.visibles->len; i++) {
        int k = g_array_index(O.visibles, int, i);
        const Emisora *x = &O.e.v[k];
        double d = isfinite(x->lat) ? pow(MX(x->lon) - ev->x, 2) + pow(MY(x->lat) - ev->y, 2) : 1e9;
        if (d < mejor) { mejor = d; cerca = k; }
    }
    if (cerca < 0) return TRUE;
    for (guint i = 0; i < O.visibles->len; i++) {
        int k = g_array_index(O.visibles, int, i);
        if (O.e.v[k].lat != O.e.v[cerca].lat || O.e.v[k].lon != O.e.v[cerca].lon) continue;
        if (primera < 0) primera = k;
        if (sigue < 0 && O.cual >= 0 && k > O.cual && O.e.v[O.cual].lat == O.e.v[cerca].lat && O.e.v[O.cual].lon == O.e.v[cerca].lon) sigue = k;
    }
    elegir(sigue >= 0 ? sigue : primera);
    return TRUE;
}
#undef MX
#undef MY

/* ---- la bajada ---- */

static void poner_estado(const char *extra)
{
    char d[64] = "", *t;
    if (O.e.n && O.bajado > 0) {
        time_t x = (time_t)O.bajado;
        struct tm m;
        localtime_r(&x, &m);
        strftime(d, sizeof d, "%d/%m/%Y %H:%M", &m);
        t = g_strdup_printf(_("Temporada %c%s, bajada el %s."), g_ascii_toupper(O.temp[0]), O.temp + 1, d);
    } else t = g_strdup(_("Se bajan directo de EiBi, del HFCC y de NOAA, solo cuando lo pedís."));
    char *m = extra ? g_strdup_printf("%s %s", extra, t) : g_strdup(t);
    gtk_label_set_text(GTK_LABEL(O.estado), m);
    g_free(t);
    g_free(m);
}

static int sirve(const char *r, gpointer k)
{
    char *t = NULL;
    gsize n = 0;
    int ok = 0;
    if (!g_file_get_contents(r, &t, &n, NULL)) return 0;
    if (GPOINTER_TO_INT(k) == ARCH_README) ok = eibi_codigos_vale(t, n);
    else if (GPOINTER_TO_INT(k) == ARCH_EIBI) ok = n > 1000 && !strncmp(t, "kHz:", 4);
    else if (GPOINTER_TO_INT(k) == ARCH_HFCC) ok = n > 1000 && !memcmp(t, "PK\3\4", 4);
    else {
        time_t x = time(NULL);
        struct tm m;
        gmtime_r(&x, &m);
        ok = isfinite(clima_manchas(t, m.tm_year + 1900, m.tm_mon + 1));
    }
    g_free(t);
    return ok;
}

static void al_bajar(int ok, gpointer k)
{
    const char *n = ARCH[GPOINTER_TO_INT(k)].nombre;
    if (!ok) { O.fallas++; if (!strstr(O.fallaron->str, n)) g_string_append_printf(O.fallaron, "%s%s", O.fallaron->len ? ", " : "", n); }
    if (--O.pendientes > 0) return;
    leer();
    filtrar(1);
    gtk_widget_set_sensitive(O.boton, TRUE);
    char *m = O.fallas ? g_strdup_printf(_("No se pudo con: %s."), O.fallaron->str) : NULL;
    poner_estado(m);
    g_free(m);
    escuchas_estacion_cambio();                         /* si se está viendo «Mis estaciones», que se ponga al día */
}

void ondacorta_actualizar(void)
{
    char t[4];
    if (O.pendientes) return;
    if (!red_hay_programa()) { poner_estado(_("Hace falta curl o wget.")); return; }
    temporada((double)time(NULL), t);
    O.fallas = 0;
    g_string_truncate(O.fallaron, 0);
    O.pendientes = N_ARCH;
    gtk_widget_set_sensitive(O.boton, FALSE);
    gtk_label_set_text(GTK_LABEL(O.estado), _("Bajando los horarios…"));
    for (int k = 0; k < N_ARCH; k++) {
        char *u = k == ARCH_HFCC ? g_strdup_printf(ARCH[k].url, t, t) : k == ARCH_EIBI ? g_strdup_printf(ARCH[k].url, t) : g_strdup(ARCH[k].url), *r = ruta(k, t);
        red_bajar(u, r, sirve, al_bajar, GINT_TO_POINTER(k));
        g_free(u);
        g_free(r);
    }
}

/* ---- señales ---- */

static gboolean ya(gpointer nada) { O.espera = 0; filtrar(0); return FALSE; }
static void al_escribir(GtkWidget *w, gpointer nada)            /* un respiro, para no filtrar en cada letra */
{
    if (O.llenando) return;
    if (O.espera) g_source_remove(O.espera);
    O.espera = g_timeout_add(200, ya, NULL);
}
static void al_filtrar(GtkWidget *w, gpointer nada) { filtrar(0); }
static void al_cuando(GtkWidget *w, gpointer nada)
{
    gtk_widget_set_sensitive(O.hora, gtk_combo_box_get_active(GTK_COMBO_BOX(O.cuando)) == CUANDO_HORA);
    filtrar(1);
}
static void al_ruido(GtkComboBox *w, gpointer nada)
{
    O.a->aj.ruido = MAX(0, gtk_combo_box_get_active(w));
    ajustes_guardar(&O.a->aj);
    filtrar(0);
}
static void al_boton(GtkButton *b, gpointer nada) { ondacorta_actualizar(); }

static void al_limpiar(GtkButton *b, gpointer nada)
{
    O.llenando++;
    gtk_entry_set_text(GTK_ENTRY(O.emisora), "");
    gtk_entry_set_text(GTK_ENTRY(O.khz), "");
    gtk_combo_box_set_active(GTK_COMBO_BOX(O.idioma), 0);
    gtk_combo_box_set_active(GTK_COMBO_BOX(O.banda), BANDA_CORTA);
    gtk_combo_box_set_active(GTK_COMBO_BOX(O.cuando), CUANDO_AHORA);
    gtk_combo_box_set_active(GTK_COMBO_BOX(O.minima), 0);
    O.llenando--;
    filtrar(1);
}

static void al_elegir(GtkTreeSelection *s, gpointer nada)
{
    GtkTreeIter it;
    if (O.llenando) return;
    O.cual = -1;
    if (gtk_tree_selection_get_selected(s, NULL, &it)) gtk_tree_model_get(GTK_TREE_MODEL(O.m), &it, S_CUAL, &O.cual, -1);
    mostrar_ficha();
}

static void al_anotar(GtkButton *b, gpointer nada) { if (O.cual >= 0) escuchas_anotar(&O.e.v[O.cual]); }

/* Va a otra emisión. Si los filtros la dejan afuera, los saca. */
static gboolean ir_a_emision(gpointer cual)
{
    int k = GPOINTER_TO_INT(cual), esta = 0;
    double t = (double)time(NULL);
    if (k >= O.e.n) return FALSE;
    for (guint i = 0; i < O.visibles->len; i++) esta |= g_array_index(O.visibles, int, i) == k;
    if (!esta) {
        if (!emisora_ese_dia(&O.e.v[k], t)) { app_estado(O.a, _("Esa emisión hoy no sale.")); return FALSE; }
        al_limpiar(NULL, NULL);
        if (!emisora_al_aire(&O.e.v[k], t)) gtk_combo_box_set_active(GTK_COMBO_BOX(O.cuando), CUANDO_HOY);
    }
    elegir(k);
    return FALSE;
}
/* Doble clic en la lista de otras emisiones: la abre en esta pestaña. */
static void al_otra(GtkTreeView *v, GtkTreePath *p, GtkTreeViewColumn *c, gpointer nada)
{
    GtkTreeIter it;
    int k;
    if (!gtk_tree_model_get_iter(GTK_TREE_MODEL(O.mo), &it, p)) return;
    gtk_tree_model_get(GTK_TREE_MODEL(O.mo), &it, 0, &k, -1);
    if (!emisora_ese_dia(&O.e.v[k], (double)time(NULL))) { app_estado(O.a, _("Esa emisión hoy no sale.")); return; }
    gtk_notebook_set_current_page(GTK_NOTEBOOK(O.a->paginas), PAG_EMISORAS);
    g_idle_add(ir_a_emision, GINT_TO_POINTER(k));
}

/* La dirección de cada emisora no está en ninguna de las dos fuentes: se busca por su nombre. */
void ondacorta_abrir_web(const char *emisora)
{
    char *q = g_strconcat(emisora, " shortwave radio", NULL), *c = g_uri_escape_string(q, NULL, FALSE), *u = g_strconcat("https://duckduckgo.com/?q=", c, NULL);
    abrir_enlace(u);
    g_free(u);
    g_free(c);
    g_free(q);
}
void ondacorta_abrir_fuente(const Emisora *m) { abrir_enlace(m && m->solo_hfcc ? "https://new.hfcc.org/data/" : "http://www.eibispace.de/"); }
static void al_web(GtkButton *b, gpointer nada) { if (O.cual >= 0) ondacorta_abrir_web(O.e.v[O.cual].emisora); }
static void al_fuente(GtkButton *b, gpointer nada) { if (O.cual >= 0) ondacorta_abrir_fuente(&O.e.v[O.cual]); }

static void cambiar_marca(int k) { escuchas_marcar(&O.e.v[k], !escuchas_marcada(&O.e.v[k])); }
static gboolean marcar_otra(gpointer k) { if (GPOINTER_TO_INT(k) < O.e.n) cambiar_marca(GPOINTER_TO_INT(k)); return FALSE; }
static void al_marcar_otra(GtkCellRendererToggle *r, char *camino, gpointer nada)
{
    GtkTreeIter it;
    int k;
    if (!gtk_tree_model_get_iter_from_string(GTK_TREE_MODEL(O.mo), &it, camino)) return;
    gtk_tree_model_get(GTK_TREE_MODEL(O.mo), &it, 0, &k, -1);
    g_idle_add(marcar_otra, GINT_TO_POINTER(k));
}
static void al_marcar(GtkCellRendererToggle *r, char *camino, gpointer nada)
{
    GtkTreeIter it;
    int k;
    if (!gtk_tree_model_get_iter_from_string(GTK_TREE_MODEL(O.m), &it, camino)) return;
    gtk_tree_model_get(GTK_TREE_MODEL(O.m), &it, S_CUAL, &k, -1);
    cambiar_marca(k);
}
static gboolean al_teclear(GtkWidget *w, GdkEventKey *ev, gpointer nada)
{
    if (ev->keyval != GDK_space || O.cual < 0) return FALSE;
    cambiar_marca(O.cual);
    return TRUE;
}
static void al_activar(GtkTreeView *v, GtkTreePath *p, GtkTreeViewColumn *c, gpointer nada) { al_anotar(NULL, NULL); }

static int a_la_vista(void) { return gtk_notebook_get_current_page(GTK_NOTEBOOK(O.a->paginas)) == PAG_EMISORAS; }

static gboolean cada_minuto(gpointer nada)
{
    char t[4];
    GtkTreeIter it;
    int k;
    for (gboolean si = O.mo && gtk_tree_model_get_iter_first(GTK_TREE_MODEL(O.mo), &it); si; si = gtk_tree_model_iter_next(GTK_TREE_MODEL(O.mo), &it)) {
        gtk_tree_model_get(GTK_TREE_MODEL(O.mo), &it, 0, &k, -1);
        gtk_list_store_set(O.mo, &it, 4, al_aire_ahora(k) ? PANGO_WEIGHT_BOLD : PANGO_WEIGHT_NORMAL, -1);
    }
    temporada((double)time(NULL), t);
    if (*O.temp && strcmp(t, O.temp)) { leer(); poner_estado(NULL); filtrar(1); }      /* empezó otra temporada: lo viejo ya no vale */
    else if (a_la_vista()) filtrar(0);
    return TRUE;
}

/* Se lee la primera vez que se abre la pestaña: no demora el arranque. */
void ondacorta_al_ver(void)
{
    if (!O.lista) return;
    if (!O.intentado) { leer(); poner_estado(NULL); filtrar(1); } else filtrar(0);
}

void ondacorta_estacion_cambio(void)
{
    if (!O.lista) return;
    /* Las bandas de radiodifusión de su región; VHF y UHF no van acá. */
    const Carril *c = &O.a->carril[CARRIL_UIT];
    int k = gtk_combo_box_get_active(GTK_COMBO_BOX(O.banda));
    O.llenando++;
    gtk_list_store_clear(GTK_LIST_STORE(gtk_combo_box_get_model(GTK_COMBO_BOX(O.banda))));
    gtk_combo_box_append_text(GTK_COMBO_BOX(O.banda), _("Todas"));
    g_array_set_size(O.bandas, 0);
    static const Hz CORTA[2] = { 2300000, 30000000 };
    gtk_combo_box_append_text(GTK_COMBO_BOX(O.banda), _("Toda la onda corta (2300–30000)"));
    g_array_append_vals(O.bandas, CORTA, 2);
    for (int i = 0; c->hay == 1 && i < c->plan.n; i++) {
        const Fila *f = &c->plan.filas[i];
        if (f->es_tramo || f->desde >= 30000000) continue;
        char a[24], b[24], *t = g_strdup_printf("%s (%s–%s)", texto_banda(f->banda), escribir_khz(f->desde, a, sizeof a), escribir_khz(f->hasta, b, sizeof b));
        gtk_combo_box_append_text(GTK_COMBO_BOX(O.banda), t);
        g_array_append_val(O.bandas, f->desde);
        g_array_append_val(O.bandas, f->hasta);
        g_free(t);
    }
    gtk_combo_box_set_active(GTK_COMBO_BOX(O.banda), k == 0 && O.bandas_hechas ? 0 : k > 0 && 2 * (guint)k <= O.bandas->len ? k : BANDA_CORTA);
    O.bandas_hechas = 1;
    O.llenando--;
    if (O.intentado) filtrar(1);
}

/* ---- armar ---- */

static GtkWidget *renglon(GtkWidget *t, int f, const char *rot, GtkWidget *w)
{
    GtkWidget *l = gtk_label_new_with_mnemonic(rot);
    gtk_misc_set_alignment(GTK_MISC(l), 0, 0.5);
    gtk_label_set_mnemonic_widget(GTK_LABEL(l), w);
    gtk_table_attach(GTK_TABLE(t), l, 0, 1, f, f + 1, GTK_FILL, 0, 0, 0);
    gtk_table_attach(GTK_TABLE(t), w, 1, 2, f, f + 1, GTK_EXPAND | GTK_FILL, 0, 0, 0);
    return w;
}

static void combo_angosto(GtkWidget *c)
{
    GList *r = gtk_cell_layout_get_cells(GTK_CELL_LAYOUT(c));
    if (r) g_object_set(r->data, "ellipsize", PANGO_ELLIPSIZE_END, NULL);
    g_list_free(r);
    gtk_widget_set_size_request(c, 120, -1);
}

GtkWidget *ondacorta_buscador(App *a)
{
    GtkWidget *v = gtk_vbox_new(FALSE, 6), *f = gtk_frame_new(_("Buscar")), *t = gtk_table_new(9, 2, FALSE), *b = gtk_button_new_with_mnemonic(_("_Limpiar")), *h = gtk_hbox_new(FALSE, 0);
    O.a = a;
    O.fallaron = g_string_new(NULL);
    O.visibles = g_array_new(FALSE, FALSE, sizeof(int));
    O.candidatas = g_array_new(FALSE, FALSE, sizeof(int));
    O.idiomas = g_ptr_array_new_with_free_func(g_free);
    O.bandas = g_array_new(FALSE, FALSE, sizeof(Hz));
    gtk_container_set_border_width(GTK_CONTAINER(t), 6);
    gtk_table_set_row_spacings(GTK_TABLE(t), 5);
    gtk_table_set_col_spacings(GTK_TABLE(t), 8);
    O.cuando = renglon(t, 0, _("_Cuándo:"), gtk_combo_box_new_text());
    gtk_combo_box_append_text(GTK_COMBO_BOX(O.cuando), _("Ahora"));
    gtk_combo_box_append_text(GTK_COMBO_BOX(O.cuando), _("Hoy, a esta hora:"));
    gtk_combo_box_append_text(GTK_COMBO_BOX(O.cuando), _("Hoy, a cualquier hora"));
    gtk_combo_box_set_active(GTK_COMBO_BOX(O.cuando), CUANDO_AHORA);
    O.hora = renglon(t, 1, _("_Hora (UTC):"), gtk_entry_new());
    gtk_entry_set_width_chars(GTK_ENTRY(O.hora), 8);
    gtk_entry_set_text(GTK_ENTRY(O.hora), "00:00");
    gtk_widget_set_sensitive(O.hora, FALSE);
    O.emisora = renglon(t, 2, _("E_misora:"), gtk_entry_new());
    gtk_entry_set_width_chars(GTK_ENTRY(O.emisora), 8);
    gtk_widget_set_tooltip_text(O.emisora, _("Parte del nombre, del lugar o del país del transmisor"));
    O.idioma = renglon(t, 3, _("_Idioma:"), gtk_combo_box_new_text());
    gtk_combo_box_append_text(GTK_COMBO_BOX(O.idioma), _("Todos"));
    gtk_combo_box_set_active(GTK_COMBO_BOX(O.idioma), 0);
    O.banda = renglon(t, 4, _("_Banda:"), gtk_combo_box_new_text());
    gtk_combo_box_append_text(GTK_COMBO_BOX(O.banda), _("Todas"));
    gtk_combo_box_set_active(GTK_COMBO_BOX(O.banda), 0);
    O.khz = renglon(t, 5, _("C_erca de (kHz):"), gtk_entry_new());
    gtk_entry_set_width_chars(GTK_ENTRY(O.khz), 8);
    gtk_widget_set_tooltip_text(O.khz, _("Lo que marca tu radio: busca 5 kHz para cada lado"));
    static const char *const MINIMA[] = { N_("Cualquiera"), N_("Apenas utilizable o mejor"), N_("Aceptable o mejor"), N_("Buena") };
    O.minima = renglon(t, 6, _("_Señal:"), gtk_combo_box_new_text());
    for (guint k = 0; k < G_N_ELEMENTS(MINIMA); k++) gtk_combo_box_append_text(GTK_COMBO_BOX(O.minima), _(MINIMA[k]));
    gtk_combo_box_set_active(GTK_COMBO_BOX(O.minima), 0);
    gtk_widget_set_sensitive(O.minima, FALSE);
    gtk_widget_set_tooltip_text(O.minima, _("Según la señal estimada: una, dos o tres barras. Hace falta tu estación en el mapa y mirar una hora sola"));
    g_signal_connect(O.minima, "changed", G_CALLBACK(al_filtrar), NULL);
    combo_angosto(O.minima);
    static const char *const LUGAR[] = { N_("Ciudad"), N_("Residencial"), N_("Rural"), N_("Rural tranquilo") };      /* las categorías de la P.372 */
    O.ruido = renglon(t, 7, _("_Ruido del lugar:"), gtk_combo_box_new_text());
    for (guint k = 0; k < G_N_ELEMENTS(LUGAR); k++) gtk_combo_box_append_text(GTK_COMBO_BOX(O.ruido), _(LUGAR[k]));
    gtk_combo_box_set_active(GTK_COMBO_BOX(O.ruido), a->aj.ruido);
    gtk_widget_set_tooltip_text(O.ruido, _("El ruido eléctrico donde escuchás, para estimar la señal"));
    g_signal_connect(O.ruido, "changed", G_CALLBACK(al_ruido), NULL);
    combo_angosto(O.ruido);
    combo_angosto(O.idioma);
    combo_angosto(O.banda);
    g_signal_connect(O.cuando, "changed", G_CALLBACK(al_cuando), NULL);
    g_signal_connect(O.idioma, "changed", G_CALLBACK(al_filtrar), NULL);
    g_signal_connect(O.banda, "changed", G_CALLBACK(al_filtrar), NULL);
    g_signal_connect(O.hora, "changed", G_CALLBACK(al_escribir), NULL);
    g_signal_connect(O.emisora, "changed", G_CALLBACK(al_escribir), NULL);
    g_signal_connect(O.khz, "changed", G_CALLBACK(al_escribir), NULL);
    g_signal_connect(b, "clicked", G_CALLBACK(al_limpiar), NULL);
    gtk_box_pack_end(GTK_BOX(h), b, FALSE, FALSE, 0);
    gtk_table_attach(GTK_TABLE(t), h, 0, 2, 8, 9, GTK_FILL, 0, 0, 0);
    gtk_container_add(GTK_CONTAINER(f), t);
    O.cuantas = gtk_label_new("");
    gtk_misc_set_alignment(GTK_MISC(O.cuantas), 0, 0);
    gtk_label_set_line_wrap(GTK_LABEL(O.cuantas), TRUE);
    gtk_widget_set_size_request(O.cuantas, 310, -1);
    gtk_box_pack_start(GTK_BOX(v), f, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(v), O.cuantas, FALSE, FALSE, 0);
    return v;
}

/* Los números se guardan como números, para ordenar bien, y se escriben acá. */
static void escribir(GtkTreeViewColumn *c, GtkCellRenderer *r, GtkTreeModel *m, GtkTreeIter *it, gpointer que)
{
    char b[48] = "";
    double v;
    int k, x;
    switch (GPOINTER_TO_INT(que)) {
    case S_KHZ: gtk_tree_model_get(m, it, S_KHZ, &v, -1); g_snprintf(b, sizeof b, "%g", v); break;
    case S_KW: gtk_tree_model_get(m, it, S_KW, &v, -1); if (v > 0) g_snprintf(b, sizeof b, "%g", v); break;
    case S_KM: gtk_tree_model_get(m, it, S_KM, &v, -1); if (v >= 0) g_snprintf(b, sizeof b, "%.0f", v); break;
    case S_RUMBO: gtk_tree_model_get(m, it, S_RUMBO, &v, -1); if (v >= 0) g_snprintf(b, sizeof b, "%.0f°", v >= 359.5 ? 0 : v); break;
    case S_SENAL: gtk_tree_model_get(m, it, S_SENAL, &v, -1); if (v >= -40) g_snprintf(b, sizeof b, "%.0f", v); else if (v > SIN_SENAL) g_strlcpy(b, "–", sizeof b); break;
    case S_DESDE:
        gtk_tree_model_get(m, it, S_CUAL, &k, S_ESTADO, &x, -1);
        if (k < O.e.n) g_snprintf(b, sizeof b, "%02d:%02d–%02d:%02d%s", O.e.v[k].desde / 60, O.e.v[k].desde % 60, O.e.v[k].hasta / 60, O.e.v[k].hasta % 60, x < 0 ? " ?" : "");
    }
    g_object_set(r, "text", b, NULL);
}

static void dibujar_marca(GtkTreeViewColumn *c, GtkCellRenderer *r, GtkTreeModel *m, GtkTreeIter *it, gpointer nada)
{
    int k;
    gtk_tree_model_get(m, it, S_CUAL, &k, -1);
    g_object_set(r, "active", k < O.e.n && escuchas_marcada(&O.e.v[k]), NULL);
}

/* Las barras: tantas llenas como el grado. En la fila elegida van en blanco, que si no se pierden. */
GdkPixbuf *ondacorta_barras(int grado, int elegida)
{
    static GdkPixbuf *hechas[4][2];
    GdkPixbuf **b = &hechas[grado][elegida];
    if (!*b) {
        *b = gdk_pixbuf_new(GDK_COLORSPACE_RGB, TRUE, 8, 17, 14);
        gdk_pixbuf_fill(*b, 0);
        for (int k = 0; k < 3; k++) {
            GdkPixbuf *una = gdk_pixbuf_new_subpixbuf(*b, 6 * k, 9 - 4 * k, 5, 5 + 4 * k);
            gdk_pixbuf_fill(una, k < grado ? (elegida ? 0xffffffff : 0x1f7a3dff) : elegida ? 0xffffff50 : 0x00000028);
            g_object_unref(una);
        }
    }
    return *b;
}

static void dibujar_barras(GtkTreeViewColumn *c, GtkCellRenderer *r, GtkTreeModel *m, GtkTreeIter *it, gpointer nada)
{
    double v;
    gtk_tree_model_get(m, it, S_SENAL, &v, -1);
    int elegida = gtk_tree_selection_iter_is_selected(gtk_tree_view_get_selection(GTK_TREE_VIEW(O.lista)), it);
    g_object_set(r, "pixbuf", v > SIN_SENAL ? ondacorta_barras(prop_grado(v, ANCHO), elegida) : NULL, NULL);
}

static GtkWidget *con_barras(GtkWidget *w)
{
    GtkWidget *s = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(s), GTK_POLICY_AUTOMATIC, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_shadow_type(GTK_SCROLLED_WINDOW(s), GTK_SHADOW_IN);
    gtk_container_add(GTK_CONTAINER(s), w);
    return s;
}

/* La lista de otras emisiones de una emisora, para «Mis estaciones». */
static void marca_otra(GtkTreeViewColumn *c, GtkCellRenderer *r, GtkTreeModel *m, GtkTreeIter *it, gpointer nada)
{
    int k;
    gtk_tree_model_get(m, it, 0, &k, -1);
    g_object_set(r, "active", k < O.e.n && escuchas_marcada(&O.e.v[k]), NULL);
}
GtkWidget *ondacorta_otras(void)
{
    static const int ORDEN[] = { 1, 2, 5, 3 };                               /* kHz, horas, días e idioma */
    GtkWidget *v = gtk_vbox_new(FALSE, 4), *so = gtk_scrolled_window_new(NULL, NULL);
    O.otras = gtk_label_new("");
    gtk_misc_set_alignment(GTK_MISC(O.otras), 0, 0.5);
    gtk_label_set_ellipsize(GTK_LABEL(O.otras), PANGO_ELLIPSIZE_END);
    O.mo = gtk_list_store_new(6, G_TYPE_INT, G_TYPE_STRING, G_TYPE_STRING, G_TYPE_STRING, G_TYPE_INT, G_TYPE_STRING);
    O.lo = gtk_tree_view_new_with_model(GTK_TREE_MODEL(O.mo));
    gtk_tree_view_set_headers_visible(GTK_TREE_VIEW(O.lo), FALSE);
    gtk_tree_view_set_rules_hint(GTK_TREE_VIEW(O.lo), TRUE);
    gtk_tree_view_set_enable_search(GTK_TREE_VIEW(O.lo), FALSE);
    GtkCellRenderer *r = gtk_cell_renderer_toggle_new();
    GtkTreeViewColumn *c = gtk_tree_view_column_new_with_attributes("", r, NULL);
    gtk_tree_view_column_set_cell_data_func(c, r, marca_otra, NULL, NULL);
    gtk_tree_view_append_column(GTK_TREE_VIEW(O.lo), c);
    g_signal_connect(r, "toggled", G_CALLBACK(al_marcar_otra), NULL);
    for (guint k = 0; k < G_N_ELEMENTS(ORDEN); k++) {
        r = gtk_cell_renderer_text_new();
        g_object_set(r, "scale", 0.9, NULL);
        if (ORDEN[k] == 1) g_object_set(r, "xalign", 1.0, NULL);
        if (ORDEN[k] == 3) g_object_set(r, "ellipsize", PANGO_ELLIPSIZE_END, NULL);
        c = gtk_tree_view_column_new_with_attributes("", r, "text", ORDEN[k], "weight", 4, NULL);
        gtk_tree_view_column_set_expand(c, ORDEN[k] == 3);
        gtk_tree_view_append_column(GTK_TREE_VIEW(O.lo), c);
    }
    gtk_widget_set_tooltip_text(O.lo, _("En negrita, las que están al aire. El tilde la suma a esta lista; doble clic la abre en «Onda corta». Horas en UTC"));
    g_signal_connect(O.lo, "row-activated", G_CALLBACK(al_otra), NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(so), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_shadow_type(GTK_SCROLLED_WINDOW(so), GTK_SHADOW_IN);
    gtk_container_add(GTK_CONTAINER(so), O.lo);
    gtk_box_pack_start(GTK_BOX(v), O.otras, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(v), so, TRUE, TRUE, 0);
    return v;
}

GtkWidget *ondacorta_pagina(void)
{
    static const struct { const char *t; int col, ancho, numero; } COL[] = {
        { "kHz", S_KHZ, 58, 1 }, { N_("Emisora"), S_EMISORA, 108, 0 }, { N_("Idioma"), S_IDIOMA, 90, 0 }, { N_("Horas UTC"), S_DESDE, 110, 2 }, { N_("Días"), S_DIAS, 58, 0 },
        { N_("Transmisor"), S_SITIO, 90, 0 }, { "kW", S_KW, 48, 1 }, { "km", S_KM, 54, 1 }, { N_("Rumbo"), S_RUMBO, 74, 1 },
        { N_("Señal"), S_SENAL, 76, 1 } };
    GtkWidget *v = gtk_vbox_new(FALSE, 0), *h = gtk_hbox_new(FALSE, 8), *p = gtk_vpaned_new(), *ab = gtk_hbox_new(FALSE, 0), *vf = gtk_vbox_new(FALSE, 6), *hb = gtk_hbox_new(FALSE, 6);
    gtk_container_set_border_width(GTK_CONTAINER(h), 6);
    O.boton = gtk_button_new_with_mnemonic(_("_Actualizar"));
    gtk_widget_set_tooltip_text(O.boton, _("Bajar los horarios de EiBi y del HFCC (R)"));
    g_signal_connect(O.boton, "clicked", G_CALLBACK(al_boton), NULL);
    O.estado = gtk_label_new("");
    gtk_misc_set_alignment(GTK_MISC(O.estado), 0, 0.5);
    gtk_label_set_ellipsize(GTK_LABEL(O.estado), PANGO_ELLIPSIZE_END);
    gtk_box_pack_start(GTK_BOX(h), O.boton, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(h), O.estado, TRUE, TRUE, 0);

    O.m = gtk_list_store_new(S_COLUMNAS, G_TYPE_INT, G_TYPE_INT, G_TYPE_DOUBLE, G_TYPE_STRING, G_TYPE_STRING, G_TYPE_INT, G_TYPE_STRING, G_TYPE_STRING, G_TYPE_DOUBLE, G_TYPE_DOUBLE, G_TYPE_DOUBLE, G_TYPE_DOUBLE);
    gtk_tree_sortable_set_sort_column_id(GTK_TREE_SORTABLE(O.m), S_KHZ, GTK_SORT_ASCENDING);
    O.lista = gtk_tree_view_new_with_model(GTK_TREE_MODEL(O.m));
    gtk_tree_view_set_rules_hint(GTK_TREE_VIEW(O.lista), TRUE);
    gtk_tree_view_set_enable_search(GTK_TREE_VIEW(O.lista), FALSE);
    GtkCellRenderer *tilde = gtk_cell_renderer_toggle_new();
    GtkTreeViewColumn *cm = gtk_tree_view_column_new_with_attributes("", tilde, NULL);
    gtk_tree_view_column_set_cell_data_func(cm, tilde, dibujar_marca, NULL, NULL);
    gtk_tree_view_column_set_sizing(cm, GTK_TREE_VIEW_COLUMN_FIXED);
    gtk_tree_view_column_set_fixed_width(cm, 26);
    gtk_tree_view_append_column(GTK_TREE_VIEW(O.lista), cm);
    if (cm->button) gtk_widget_set_tooltip_text(cm->button, _("Las marcadas van a «Mis estaciones» (la barra espaciadora marca la elegida)"));
    g_signal_connect(tilde, "toggled", G_CALLBACK(al_marcar), NULL);
    g_signal_connect(O.lista, "key-press-event", G_CALLBACK(al_teclear), NULL);
    for (guint k = 0; k < G_N_ELEMENTS(COL); k++) {
        GtkCellRenderer *r = gtk_cell_renderer_text_new();
        GtkTreeViewColumn *c = gtk_tree_view_column_new_with_attributes(k == 0 || !strcmp(COL[k].t, "kW") || !strcmp(COL[k].t, "km") ? COL[k].t : _(COL[k].t), r, NULL);
        g_object_set(r, "ellipsize", COL[k].numero ? PANGO_ELLIPSIZE_NONE : PANGO_ELLIPSIZE_END, "xalign", COL[k].numero == 1 ? 1.0 : 0.0, NULL);
        if (COL[k].numero) gtk_tree_view_column_set_cell_data_func(c, r, escribir, GINT_TO_POINTER(COL[k].col), NULL);
        else gtk_tree_view_column_add_attribute(c, r, "text", COL[k].col);
        if (COL[k].col == S_SENAL) {
            GtkCellRenderer *b = gtk_cell_renderer_pixbuf_new();
            gtk_cell_renderer_set_fixed_size(b, 21, -1);       /* si no, al medir una lista todavía sin señal queda sin lugar */
            gtk_cell_layout_pack_start(GTK_CELL_LAYOUT(c), b, FALSE);
            gtk_cell_layout_reorder(GTK_CELL_LAYOUT(c), b, 0);
            gtk_tree_view_column_set_cell_data_func(c, b, dibujar_barras, NULL, NULL);
        }
        gtk_tree_view_column_set_sizing(c, GTK_TREE_VIEW_COLUMN_FIXED);
        gtk_tree_view_column_set_fixed_width(c, COL[k].ancho);
        gtk_tree_view_column_set_resizable(c, TRUE);
        gtk_tree_view_column_set_expand(c, COL[k].col == S_EMISORA || COL[k].col == S_SITIO);
        gtk_tree_view_column_set_sort_column_id(c, COL[k].col);
        gtk_tree_view_append_column(GTK_TREE_VIEW(O.lista), c);
        if (COL[k].col == S_SENAL && c->button) gtk_widget_set_tooltip_text(c->button, _("dB sobre el ruido, estimados con la Recomendación UIT-R P.533: la mitad de los días del mes es mejor y la mitad, peor. No cuenta lo que gana la antena de la emisora.\n\nLas barras siguen la Recomendación UIT-R F.339, para voz en AM con desvanecimiento: una, apenas utilizable; dos, aceptable; tres, buena"));
    }
    gtk_tree_view_set_fixed_height_mode(GTK_TREE_VIEW(O.lista), TRUE);
    g_signal_connect(gtk_tree_view_get_selection(GTK_TREE_VIEW(O.lista)), "changed", G_CALLBACK(al_elegir), NULL);
    gtk_widget_add_events(O.lista, GDK_POINTER_MOTION_MASK | GDK_LEAVE_NOTIFY_MASK);
    g_signal_connect(O.lista, "motion-notify-event", G_CALLBACK(al_pasar), NULL);
    g_signal_connect(O.lista, "leave-notify-event", G_CALLBACK(al_salir), NULL);
    g_signal_connect(O.lista, "row-activated", G_CALLBACK(al_activar), NULL);

    O.ficha = gtk_label_new("");
    gtk_misc_set_alignment(GTK_MISC(O.ficha), 0, 0);
    gtk_label_set_line_wrap(GTK_LABEL(O.ficha), TRUE);
    gtk_label_set_selectable(GTK_LABEL(O.ficha), TRUE);
    gtk_widget_set_can_focus(O.ficha, FALSE);
    gtk_widget_set_size_request(O.ficha, 330, -1);
    O.anotar = gtk_button_new_with_mnemonic(_("An_otar la escucha…"));
    gtk_widget_set_tooltip_text(O.anotar, _("La marca y la abre en «Mis estaciones» (Enter o doble clic en la lista)"));
    g_signal_connect(O.anotar, "clicked", G_CALLBACK(al_anotar), NULL);
    gtk_box_pack_start(GTK_BOX(hb), O.anotar, FALSE, FALSE, 0);
    O.web = gtk_button_new_with_label(_("Buscar su web"));
    gtk_widget_set_tooltip_text(O.web, _("Busca la emisora por su nombre en DuckDuckGo, en el navegador: los horarios no traen su dirección"));
    g_signal_connect(O.web, "clicked", G_CALLBACK(al_web), NULL);
    O.fuente = gtk_button_new_with_label(_("El horario"));
    gtk_widget_set_tooltip_text(O.fuente, _("Abre en el navegador la página de donde sale este horario: EiBi o el HFCC"));
    g_signal_connect(O.fuente, "clicked", G_CALLBACK(al_fuente), NULL);
    gtk_box_pack_start(GTK_BOX(hb), O.web, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(hb), O.fuente, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vf), O.ficha, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(vf), hb, FALSE, FALSE, 0);
    gtk_container_set_border_width(GTK_CONTAINER(vf), 8);
    O.mapa = gtk_drawing_area_new();
    gtk_widget_set_size_request(O.mapa, 300, 270);
    gtk_widget_add_events(O.mapa, GDK_BUTTON_PRESS_MASK);
    gtk_widget_set_tooltip_text(O.mapa, _("Los transmisores de la lista. Un clic elige el más cercano"));
    g_signal_connect(O.mapa, "expose-event", G_CALLBACK(al_dibujar), NULL);
    g_signal_connect(O.mapa, "button-press-event", G_CALLBACK(al_clic), NULL);
    gtk_box_pack_start(GTK_BOX(ab), vf, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(ab), O.mapa, TRUE, TRUE, 0);
    gtk_paned_pack1(GTK_PANED(p), con_barras(O.lista), TRUE, FALSE);
    gtk_paned_pack2(GTK_PANED(p), ab, FALSE, FALSE);
    gtk_paned_set_position(GTK_PANED(p), 200);
    gtk_box_pack_start(GTK_BOX(v), h, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(v), p, TRUE, TRUE, 0);
    GtkWidget *nota = gtk_label_new(_("Según el horario. La señal es una estimación para el mes, no lo que pasa hoy, y no cuenta la antena de la emisora."));
    gtk_misc_set_alignment(GTK_MISC(nota), 0, 0.5);
    gtk_misc_set_padding(GTK_MISC(nota), 8, 3);
    gtk_box_pack_start(GTK_BOX(v), nota, FALSE, FALSE, 0);
    poner_estado(NULL);
    mostrar_ficha();
    g_timeout_add_seconds(60, cada_minuto, NULL);
    return v;
}

/* ---- para «Mis estaciones» ---- */

const Emisora *ondacorta_buscar(const Contacto *c)
{
    if (!O.intentado) ondacorta_al_ver();
    for (int k = 0; k < O.e.n; k++) if (escucha_es(c, &O.e.v[k])) return &O.e.v[k];
    return NULL;
}

double ondacorta_senal(const Contacto *c, double t)
{
    const Estacion *e = mia();
    time_t x = (time_t)(t + 1800);
    struct tm m;
    PropSalida s;
    if (!O.intentado) ondacorta_al_ver();
    if (!e || !O.ciclo) return NAN;
    gmtime_r(&x, &m);
    PropPedido q = { escucha_numero(c, ESC_LAT), escucha_numero(c, ESC_LON), e->lat, e->lon, (double)contacto_frecuencia(c) / 1000, escucha_numero(c, ESC_KW), m.tm_hour,
                     clima_manchas(O.ciclo, m.tm_year + 1900, m.tm_mon + 1), ANCHO, (Ruido)O.a->aj.ruido };
    if (!isfinite(q.manchas) || !abrir_mes(m.tm_mon + 1)) return NAN;
    return prop_calcular(O.prop, &q, &s) ? s.sr : NAN;
}

int ondacorta_grado(double sr) { return prop_grado(sr, ANCHO); }
void ondacorta_marcas_cambio(void) { if (O.lista) gtk_widget_queue_draw(O.lista); if (O.lo) gtk_widget_queue_draw(O.lo); }
