/* Ionosphera — buscar emisoras de FM lejanas, en frecuencias libres donde está la estación.
 *
 * Las listas son oficiales y las baja cada PC del sitio de su país, cuando el usuario lo pide: no pasan por nosotros ni se
 * redistribuyen. Se pide el archivo entero, así que el sitio no sabe dónde está la estación. Para sumar un país: una fila en
 * PAISES y su lector en core/fm.c.
 * Copyright (C) 2026 Santiago Roland, Sculptor Astro Soft. GPL v3 o posterior. */
#include "buscarfm.h"
#include "i18n.h"
#include "red.h"
#include "../core/emisoras.h"
#include "../core/fm.h"
#include "../core/geo.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include "../core/sas_compat.h"

#define MAS 60                                          /* cuántas frecuencias se comparan */

static int es_pbfm(const char *n) { return !strcmp(n, "pbfm.csv"); }

static const struct {
    const char *nombre, *quien, *url, *archivo, *mb;
    int       (*sumar)(ListaFm *l, const char *csv, size_t n);
    int       (*en_zip)(const char *nombre);            /* si viene en un zip, cuál es */
    int         minimo;                                 /* con menos emisoras, el archivo no sirve */
    double      sur, norte, oeste, este;
} PAISES[] = {
    { N_("Brasil"), "Anatel", "https://www.anatel.gov.br/dadosabertos/paineis_de_dados/radiodifusao/planos_basicos.zip", "fm-br.csv", "12,5 MB", fm_sumar_anatel, es_pbfm, 1000, -33.8, 5.3, -74.0, -34.7 },
    { N_("Uruguay"), "URSEC", "https://catalogodatos.gub.uy/dataset/183922c8-bdf5-4c63-ab74-0053180152b8/resource/f6a43e11-9a40-4059-8a8f-37015d188778/download/datos-de-las-concesiones-licencias-permisos-y-autorizaciones-otorgadas.csv", "fm-uy.csv", "0,2 MB", fm_sumar_ursec, NULL, 50, -35.0, -30.1, -58.5, -53.1 } };
#define N_PAISES ((int)G_N_ELEMENTS(PAISES))

enum { C_CUAL, C_INDICE, C_MHZ, C_LUGAR, C_KW, C_KM, C_RUMBO, C_CUANTAS, C_N };

static struct {
    App         *a;
    GtkWidget   *d, *estado, *listas, *bajar, *lista;   /* d: NULL si el cuadro está cerrado */
    GtkListStore *m;
    ListaFm      l;
    FmLibre      v[MAS];
    int          n, van, pendientes, fallas, faltan, lluvia;
    double       lat, lon, t0, mayor;
    guint        calculo;
} B;

static char *ruta(int k)
{
    char base[700];
    return g_build_filename(sas_user_cache_dir(base, sizeof base), "ionosphera", "emisoras", PAISES[k].archivo, NULL);
}

static double km_al_pais(int k) { return geo_distancia(B.lat, B.lon, CLAMP(B.lat, PAISES[k].sur, PAISES[k].norte), CLAMP(B.lon, PAISES[k].oeste, PAISES[k].este)); }
static int interesa(int k) { return km_al_pais(k) < FM_LEJOS; }

static void parar(void) { if (B.calculo) g_source_remove(B.calculo); B.calculo = 0; }

static void contar(void)
{
    char *t = B.van < B.n ? g_strdup_printf(_("Comparando: %d de %d…"), B.van, B.n) : g_strdup_printf(_("Frecuencias libres con alguna emisora entre %.0f y %.0f km: %d"), FM_CERCA, FM_LEJOS, B.n);
    char *s = g_strconcat(t, B.fallas || B.faltan ? "\n" : "", B.fallas ? _("Alguna lista no se pudo bajar. Queda la que había.") : "", B.fallas && B.faltan ? " " : "", B.faltan ? _("Falta la lista de un país cercano: estas frecuencias pueden estar ocupadas.") : "", NULL);
    gtk_label_set_text(GTK_LABEL(B.estado), s);
    g_free(s);
    g_free(t);
}

/* De a una, para no trabar la ventana: la mejor hora de ese día, con la lluvia elegida. */
static gboolean paso(gpointer nada)
{
    const Fm *f = &B.l.v[B.v[B.van].cual];
    Transmisor x = { f->lat, f->lon, f->mhz, f->kw };
    double mejor = 0;
    GtkTreeIter it;
    for (int h = 0; h < 24; h++) {
        double t = B.t0 + h * 3600, ar, dec;
        lluvia_radiante(&LLUVIAS[B.lluvia], t, &ar, &dec);
        mejor = MAX(mejor, meteoros_reflejo(&x, B.lat, B.lon, ar, dec, LLUVIAS[B.lluvia].kms, t).indice);
    }
    B.mayor = MAX(B.mayor, mejor);
    for (gboolean si = gtk_tree_model_get_iter_first(GTK_TREE_MODEL(B.m), &it); si; si = gtk_tree_model_iter_next(GTK_TREE_MODEL(B.m), &it)) {
        int k;
        gtk_tree_model_get(GTK_TREE_MODEL(B.m), &it, C_CUAL, &k, -1);
        if (k == B.van) { gtk_list_store_set(B.m, &it, C_INDICE, mejor, -1); break; }
    }
    B.van++;
    contar();
    gtk_widget_queue_draw(B.lista);
    if (B.van < B.n) return TRUE;
    B.calculo = 0;
    if (gtk_tree_model_get_iter_first(GTK_TREE_MODEL(B.m), &it) && !gtk_tree_selection_get_selected(gtk_tree_view_get_selection(GTK_TREE_VIEW(B.lista)), NULL, NULL))
        gtk_tree_selection_select_iter(gtk_tree_view_get_selection(GTK_TREE_VIEW(B.lista)), &it);
    return FALSE;
}

static void leer(void)
{
    GString *s = g_string_new(NULL);
    int cerca = 0, hay = 0;
    parar();
    gtk_list_store_clear(B.m);
    fm_liberar(&B.l);
    B.faltan = 0;
    for (int k = 0; k < N_PAISES; k++) {
        if (!interesa(k)) continue;
        char *r = ruta(k), *t = NULL;
        gsize n = 0;
        struct stat st;
        int c = g_file_get_contents(r, &t, &n, NULL) ? PAISES[k].sumar(&B.l, t, n) : 0;
        g_string_append_printf(s, "%s<b>%s</b> (%s): ", cerca++ ? "\n" : "", _(PAISES[k].nombre), PAISES[k].quien);
        if (c && stat(r, &st) == 0) {
            struct tm m;
            hay = 1;
            localtime_r(&st.st_mtime, &m);
            g_string_append_printf(s, _("%d emisoras y canales, bajados el %d/%d/%d"), c, m.tm_mday, m.tm_mon + 1, m.tm_year + 1900);
        } else { g_string_append_printf(s, _("sin bajar (%s)"), PAISES[k].mb); if (km_al_pais(k) < 250) B.faltan++; }
        g_free(t);
        g_free(r);
    }
    if (!cerca) g_string_append(s, _("Todavía no hay listas para tu región. Se puede agregar un transmisor a mano."));
    gtk_label_set_markup(GTK_LABEL(B.listas), s->str);
    g_string_free(s, TRUE);
    gtk_widget_set_sensitive(B.bajar, cerca && !B.pendientes);
    B.n = B.van = 0;
    B.mayor = 0;
    gtk_label_set_text(GTK_LABEL(B.estado), "");
    if (!hay) return;
    B.n = fm_libres(&B.l, B.lat, B.lon, B.v, MAS);
    for (int k = 0; k < B.n; k++) {
        const Fm *f = &B.l.v[B.v[k].cual];
        gtk_list_store_insert_with_values(B.m, NULL, -1, C_CUAL, k, C_INDICE, -1.0, C_MHZ, f->mhz, C_LUGAR, f->lugar, C_KW, f->kw, C_KM, geo_distancia(B.lat, B.lon, f->lat, f->lon),
            C_RUMBO, geo_rumbo(B.lat, B.lon, f->lat, f->lon), C_CUANTAS, B.v[k].cuantas, -1);
    }
    contar();
    if (B.n) B.calculo = g_idle_add_full(G_PRIORITY_LOW, paso, NULL, NULL);
}

/* ---- bajar ---- */

/* Revisa lo bajado; si vino en un zip, lo cambia por el archivo de adentro. */
static int sirve(const char *r, gpointer dato)
{
    int k = GPOINTER_TO_INT(dato), ok = 0;
    char *t = NULL, *x = NULL;
    gsize n = 0;
    size_t nx = 0;
    ListaFm l = { NULL, 0, 0 };
    if (!g_file_get_contents(r, &t, &n, NULL)) return 0;
    if (PAISES[k].en_zip) {
        if ((x = zip_sacar((const unsigned char *)t, n, PAISES[k].en_zip, NULL, &nx))) ok = PAISES[k].sumar(&l, x, nx) >= PAISES[k].minimo && g_file_set_contents(r, x, (gssize)nx, NULL);
    } else ok = PAISES[k].sumar(&l, t, n) >= PAISES[k].minimo;
    fm_liberar(&l);
    free(x);
    g_free(t);
    return ok;
}

static void al_bajar(int ok, gpointer nada)
{
    if (!ok) B.fallas++;
    if (--B.pendientes > 0 || !B.d) return;
    leer();
    if (B.fallas && !B.n) gtk_label_set_text(GTK_LABEL(B.estado), _("Alguna lista no se pudo bajar. Queda la que había."));
}

static void al_pedir(GtkButton *b, gpointer nada)
{
    if (B.pendientes) return;
    if (!red_hay_programa()) { gtk_label_set_text(GTK_LABEL(B.estado), _("Hace falta curl o wget.")); return; }
    parar();
    B.fallas = 0;
    gtk_widget_set_sensitive(B.bajar, FALSE);
    gtk_label_set_text(GTK_LABEL(B.estado), _("Bajando las listas…"));
    for (int k = 0; k < N_PAISES; k++) if (interesa(k)) B.pendientes++;
    for (int k = 0; k < N_PAISES; k++) if (interesa(k)) {
        char *r = ruta(k);
        red_bajar(PAISES[k].url, r, sirve, al_bajar, GINT_TO_POINTER(k));
        g_free(r);
    }
}

/* ---- armar ---- */

static void celda(GtkTreeViewColumn *c, GtkCellRenderer *r, GtkTreeModel *m, GtkTreeIter *it, gpointer col)
{
    double v;
    char b[32] = "–";
    gtk_tree_model_get(m, it, GPOINTER_TO_INT(col), &v, -1);
    switch (GPOINTER_TO_INT(col)) {
    case C_INDICE: if (v < 0) strcpy(b, "…"); else if (B.mayor > 0) g_snprintf(b, sizeof b, "%.0f %%", 100 * v / B.mayor); break;
    case C_MHZ: g_snprintf(b, sizeof b, "%.1f", v); break;
    case C_KW: if (v > 0) g_snprintf(b, sizeof b, "%.3g", v); break;
    case C_KM: g_snprintf(b, sizeof b, "%.0f", v); break;
    default: g_snprintf(b, sizeof b, "%.0f°", v >= 359.5 ? 0 : v);
    }
    g_object_set(r, "text", b, NULL);
}

static void al_elegir(GtkTreeSelection *s, gpointer nada) { gtk_dialog_set_response_sensitive(GTK_DIALOG(B.d), GTK_RESPONSE_OK, gtk_tree_selection_get_selected(s, NULL, NULL)); }
static void al_activar(GtkTreeView *v, GtkTreePath *p, GtkTreeViewColumn *c, gpointer nada) { gtk_dialog_response(GTK_DIALOG(B.d), GTK_RESPONSE_OK); }

static GtkWidget *rotulo(const char *t, int an)
{
    GtkWidget *l = gtk_label_new(t);
    gtk_misc_set_alignment(GTK_MISC(l), 0, 0);
    gtk_label_set_line_wrap(GTK_LABEL(l), TRUE);
    gtk_widget_set_size_request(l, an, -1);
    return l;
}

int buscarfm(App *a, const Estacion *e, int lluvia, double t0, char *nombre, int n, Transmisor *t)
{
    static const struct { const char *t; int col, ancho; } COL[] = { { N_("Reflejos"), C_INDICE, 96 }, { "MHz", C_MHZ, 66 }, { N_("Emisora más fuerte"), C_LUGAR, 200 }, { "kW", C_KW, 56 }, { "km", C_KM, 60 }, { N_("Rumbo"), C_RUMBO, 78 }, { N_("Cuántas"), C_CUANTAS, 92 } };
    GtkTreeIter it;
    int ok = 0;
    if (B.d) return 0;
    B.a = a;
    B.lat = e->lat;
    B.lon = e->lon;
    B.lluvia = lluvia;
    B.t0 = t0;
    if (!B.pendientes) B.fallas = 0;
    B.d = gtk_dialog_new_with_buttons(_("Buscar emisoras de FM lejanas"), GTK_WINDOW(a->win), GTK_DIALOG_MODAL, GTK_STOCK_CANCEL, GTK_RESPONSE_CANCEL, _("_Usar esta"), GTK_RESPONSE_OK, NULL);
    GtkWidget *v = gtk_vbox_new(FALSE, 8), *h = gtk_hbox_new(FALSE, 8), *s = gtk_scrolled_window_new(NULL, NULL), *l;
    gtk_container_set_border_width(GTK_CONTAINER(v), 10);
    char *q = g_strdup_printf(_("Una emisora lejana en una frecuencia que donde estás queda vacía se oye solo cuando un meteoro la refleja. Los reflejos son para %s."), _(LLUVIAS[lluvia].nombre));
    gtk_box_pack_start(GTK_BOX(v), rotulo(q, 700), FALSE, FALSE, 0);
    g_free(q);
    B.listas = rotulo("", 480);
    B.bajar = gtk_button_new_with_mnemonic(_("_Bajar las listas"));
    gtk_widget_set_tooltip_text(B.bajar, _("De los sitios oficiales de cada país. Se baja la lista entera: no se manda dónde estás"));
    g_signal_connect(B.bajar, "clicked", G_CALLBACK(al_pedir), NULL);
    l = gtk_alignment_new(1, 0, 0, 0);
    gtk_container_add(GTK_CONTAINER(l), B.bajar);
    gtk_box_pack_start(GTK_BOX(h), B.listas, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(h), l, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(v), h, FALSE, FALSE, 0);

    B.m = gtk_list_store_new(C_N, G_TYPE_INT, G_TYPE_DOUBLE, G_TYPE_DOUBLE, G_TYPE_STRING, G_TYPE_DOUBLE, G_TYPE_DOUBLE, G_TYPE_DOUBLE, G_TYPE_INT);
    B.lista = gtk_tree_view_new_with_model(GTK_TREE_MODEL(B.m));
    g_object_unref(B.m);
    gtk_tree_view_set_rules_hint(GTK_TREE_VIEW(B.lista), TRUE);
    gtk_tree_view_set_enable_search(GTK_TREE_VIEW(B.lista), FALSE);
    for (guint k = 0; k < G_N_ELEMENTS(COL); k++) {
        GtkCellRenderer *r = gtk_cell_renderer_text_new();
        const char *tt = COL[k].col == C_MHZ || COL[k].col == C_KW || COL[k].col == C_KM ? COL[k].t : _(COL[k].t);
        int texto = COL[k].col == C_LUGAR;
        GtkTreeViewColumn *c = gtk_tree_view_column_new_with_attributes(tt, r, NULL);
        if (texto || COL[k].col == C_CUANTAS) gtk_tree_view_column_add_attribute(c, r, "text", COL[k].col);
        else gtk_tree_view_column_set_cell_data_func(c, r, celda, GINT_TO_POINTER(COL[k].col), NULL);
        g_object_set(r, "xalign", texto ? 0.0 : 1.0, NULL);
        gtk_tree_view_column_set_sizing(c, GTK_TREE_VIEW_COLUMN_FIXED);
        gtk_tree_view_column_set_fixed_width(c, COL[k].ancho);
        gtk_tree_view_column_set_resizable(c, TRUE);
        gtk_tree_view_column_set_expand(c, texto);
        gtk_tree_view_column_set_sort_column_id(c, COL[k].col);
        gtk_tree_view_append_column(GTK_TREE_VIEW(B.lista), c);
        if (COL[k].col == C_INDICE && c->button) gtk_widget_set_tooltip_text(c->button, _("Los de su mejor hora de ese día, comparados con la primera. Cuenta la distancia, la potencia y el rumbo respecto del radiante"));
        if (COL[k].col == C_CUANTAS && c->button) gtk_widget_set_tooltip_text(c->button, _("Cuántas emisoras hay en esa frecuencia a la distancia justa: cualquiera puede ser la que se oiga"));
    }
    gtk_tree_sortable_set_sort_column_id(GTK_TREE_SORTABLE(B.m), C_INDICE, GTK_SORT_DESCENDING);
    g_signal_connect(gtk_tree_view_get_selection(GTK_TREE_VIEW(B.lista)), "changed", G_CALLBACK(al_elegir), NULL);
    g_signal_connect(B.lista, "row-activated", G_CALLBACK(al_activar), NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(s), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_shadow_type(GTK_SCROLLED_WINDOW(s), GTK_SHADOW_IN);
    gtk_container_add(GTK_CONTAINER(s), B.lista);
    gtk_widget_set_size_request(s, 700, 260);
    gtk_box_pack_start(GTK_BOX(v), s, TRUE, TRUE, 0);
    B.estado = rotulo("", 700);
    gtk_box_pack_start(GTK_BOX(v), B.estado, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(v), rotulo(_("Escuchá primero que la frecuencia esté vacía. Solo se conocen las emisoras de estas listas: puede haber otra de un país que falta."), 700), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(gtk_dialog_get_content_area(GTK_DIALOG(B.d))), v, TRUE, TRUE, 0);
    gtk_dialog_set_response_sensitive(GTK_DIALOG(B.d), GTK_RESPONSE_OK, FALSE);
    gtk_widget_show_all(B.d);
    leer();
    if (B.pendientes) gtk_label_set_text(GTK_LABEL(B.estado), _("Bajando las listas…"));
    if (gtk_dialog_run(GTK_DIALOG(B.d)) == GTK_RESPONSE_OK && gtk_tree_selection_get_selected(gtk_tree_view_get_selection(GTK_TREE_VIEW(B.lista)), NULL, &it)) {
        int k;
        gtk_tree_model_get(GTK_TREE_MODEL(B.m), &it, C_CUAL, &k, -1);
        const Fm *f = &B.l.v[B.v[k].cual];
        g_strlcpy(nombre, f->lugar, (gsize)n);
        *t = (Transmisor){ f->lat, f->lon, f->mhz, f->kw };
        ok = 1;
    }
    parar();
    gtk_widget_destroy(B.d);
    B.d = NULL;
    fm_liberar(&B.l);
    return ok;
}
