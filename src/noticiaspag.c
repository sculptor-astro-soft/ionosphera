/* Ionosphera — la pestaña «Noticias»: un lector de feeds RSS y Atom.
 *
 * Cada computadora baja los feeds directo de cada sitio, solo cuando el usuario lo pide. Se muestra el título, la fuente, la
 * fecha y el resumen que manda el propio feed; el artículo se abre en el navegador. No se bajan fotos ni audio.
 * Copyright (C) 2026 Santiago Roland, Sculptor Astro Soft. GPL v3 o posterior. */
#include "noticiaspag.h"
#include "i18n.h"
#include "red.h"
#include "../core/noticias.h"

#include <glib/gstdio.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include "../core/sas_compat.h"

typedef struct { char *nombre, *url; int activa, num, bajando; Feed f; } Fuente;

/* Las que vienen. Las dos últimas, apagadas: una es de blogs personales, y la otra publica tanto que taparía al resto. */
static const struct { const char *nombre, *url; int activa; } VIENEN[] = {
    { "La Galena del Sur", "https://lagalenadelsur.com/feed/", 1 },
    { "URE", "https://www.ure.es/noticias-generales/feed/", 1 },
    { "The SWLing Post", "https://swling.com/blog/feed/", 1 },
    { "ARRL", "https://www.arrl.org/arrl.rss", 1 },
    { "Amateur Radio Newsline", "https://www.arnewsline.org/?format=rss", 1 },
    { "AmateurRadio.com", "https://www.amateurradio.com/feed/", 0 },
    { "DX-World", "https://www.dx-world.net/feed/", 0 },
};

enum { F_ACTIVA, F_NOMBRE, F_URL, F_NUM, F_COLUMNAS };
enum { N_FECHA, N_FUENTE, N_TITULO, N_NUM, N_CUAL, N_COLUMNAS };

static struct {
    App       *a;
    GPtrArray *f;                       /* de Fuente */
    int        proximo;                 /* el número de la próxima fuente: las bajadas la buscan por él */
    int        pendientes, fallas;
    GString   *fallaron;
    double     bajado;
    GtkListStore *mf, *mn;
    GtkWidget *fuentes, *lista, *resumen, *estado, *boton, *abrir, *oir, *quitar;
    int        llenando;
    char      *enlace, *audio;
} N;

/* ---- las fuentes ---- */

static char *ruta_ini(void)
{
    char base[700];
    return g_build_filename(sas_user_config_dir(base, sizeof base), "ionosphera", "noticias.ini", NULL);
}

static char *ruta_cache(const char *url)
{
    char base[700], *h = g_compute_checksum_for_string(G_CHECKSUM_MD5, url, -1), *n = g_strconcat(h, ".xml", NULL);
    char *r = g_build_filename(sas_user_cache_dir(base, sizeof base), "ionosphera", "noticias", n, NULL);
    g_free(h);
    g_free(n);
    return r;
}

static void liberar_fuente(gpointer p) { Fuente *f = p; g_free(f->nombre); g_free(f->url); feed_liberar(&f->f); g_free(f); }

static Fuente *agregar(const char *nombre, const char *url, int activa)
{
    Fuente *f = g_new0(Fuente, 1);
    f->nombre = g_strdup(nombre);
    f->url = g_strdup(url);
    f->activa = activa;
    f->num = ++N.proximo;
    char *r = ruta_cache(url);
    struct stat st;
    if (feed_leer(r, &f->f) && stat(r, &st) == 0 && (double)st.st_mtime > N.bajado) N.bajado = (double)st.st_mtime;
    g_free(r);
    g_ptr_array_add(N.f, f);
    return f;
}

static void leer_fuentes(void)
{
    char *p = ruta_ini(), g[32];
    GKeyFile *k = g_key_file_new();
    N.f = g_ptr_array_new_with_free_func(liberar_fuente);
    if (g_key_file_load_from_file(k, p, G_KEY_FILE_NONE, NULL))
        for (int i = 1; g_snprintf(g, sizeof g, "fuente %d", i), g_key_file_has_group(k, g); i++) {
            char *n = g_key_file_get_string(k, g, "nombre", NULL), *u = g_key_file_get_string(k, g, "url", NULL);
            if (u && enlace_vale(u)) agregar(n && *n ? n : u, u, g_key_file_get_integer(k, g, "activa", NULL) != 0);
            g_free(n);
            g_free(u);
        }
    else for (guint i = 0; i < G_N_ELEMENTS(VIENEN); i++) agregar(VIENEN[i].nombre, VIENEN[i].url, VIENEN[i].activa);
    g_key_file_free(k);
    g_free(p);
}

static void guardar_fuentes(void)
{
    char *p = ruta_ini(), *dir = g_path_get_dirname(p), g[32];
    GKeyFile *k = g_key_file_new();
    g_mkdir_with_parents(dir, 0700);
    g_key_file_set_comment(k, NULL, NULL, " Las fuentes de noticias de Ionosphera", NULL);
    for (guint i = 0; i < N.f->len; i++) {
        const Fuente *f = g_ptr_array_index(N.f, i);
        g_snprintf(g, sizeof g, "fuente %u", i + 1);
        g_key_file_set_string(k, g, "nombre", f->nombre);
        g_key_file_set_string(k, g, "url", f->url);
        g_key_file_set_integer(k, g, "activa", f->activa);
    }
    gsize n;
    char *d = g_key_file_to_data(k, &n, NULL);
    if (!g_file_set_contents(p, d, (gssize)n, NULL)) app_estado(N.a, _("No se pudo guardar la lista de fuentes."));
    g_free(d);
    g_key_file_free(k);
    g_free(dir);
    g_free(p);
}

static Fuente *por_numero(int num)
{
    for (guint i = 0; i < N.f->len; i++) { Fuente *f = g_ptr_array_index(N.f, i); if (f->num == num) return f; }
    return NULL;
}

/* ---- las listas ---- */

typedef struct { const Fuente *f; int k; double t; } Renglon;
static int mas_nueva(const void *a, const void *b)
{
    const Renglon *x = a, *y = b;
    if (isnan(x->t) || isnan(y->t)) return isnan(x->t) - isnan(y->t);
    return x->t < y->t ? 1 : x->t > y->t ? -1 : x->k - y->k;
}

static void mostrar(const Fuente *f, const Noticia *n)
{
    g_free(N.enlace);
    g_free(N.audio);
    N.enlace = g_strdup(n ? n->enlace : "");
    N.audio = g_strdup(n ? n->audio : "");
    gtk_widget_set_sensitive(N.abrir, *N.enlace != 0);
    if (*N.audio) gtk_widget_show(N.oir); else gtk_widget_hide(N.oir);
    if (!n) { gtk_label_set_text(GTK_LABEL(N.resumen), N.f->len ? _("Elegí una noticia para ver su resumen.") : _("Agregá una fuente en la lista de la izquierda.")); return; }
    if (*N.audio) {
        char *r = n->audio_mb > 0 ? g_strdup_printf(_("_Oír (%.0f MB)"), n->audio_mb) : g_strdup(_("_Oír"));
        gtk_button_set_label(GTK_BUTTON(N.oir), r);
        g_free(r);
    }
    char *m = g_markup_printf_escaped("<b>%s</b>\n<small>%s</small>\n\n%s", n->titulo, f->nombre, *n->resumen ? n->resumen : _("La fuente no mandó un resumen."));
    gtk_label_set_markup(GTK_LABEL(N.resumen), m);
    g_free(m);
}

static void llenar_noticias(void)
{
    GArray *v = g_array_new(FALSE, FALSE, sizeof(Renglon));
    for (guint i = 0; i < N.f->len; i++) {
        const Fuente *f = g_ptr_array_index(N.f, i);
        for (int k = 0; f->activa && k < f->f.n; k++) { Renglon x = { f, k, f->f.v[k].t }; g_array_append_val(v, x); }
    }
    if (v->len) qsort(v->data, v->len, sizeof(Renglon), mas_nueva);
    N.llenando = 1;
    gtk_tree_view_set_model(GTK_TREE_VIEW(N.lista), NULL);
    gtk_list_store_clear(N.mn);
    for (guint i = 0; i < v->len; i++) {
        const Renglon *x = &g_array_index(v, Renglon, i);
        char d[32] = "";
        if (isfinite(x->t)) { time_t t = (time_t)x->t; struct tm m; localtime_r(&t, &m); strftime(d, sizeof d, "%d/%m/%Y", &m); }
        gtk_list_store_insert_with_values(N.mn, NULL, -1, N_FECHA, d, N_FUENTE, x->f->nombre, N_TITULO, *x->f->f.v[x->k].titulo ? x->f->f.v[x->k].titulo : x->f->f.v[x->k].resumen,
                                          N_NUM, x->f->num, N_CUAL, x->k, -1);
    }
    gtk_tree_view_set_model(GTK_TREE_VIEW(N.lista), GTK_TREE_MODEL(N.mn));
    N.llenando = 0;
    g_array_free(v, TRUE);
    mostrar(NULL, NULL);
}

static void llenar_fuentes(void)
{
    N.llenando = 1;
    gtk_list_store_clear(N.mf);
    for (guint i = 0; i < N.f->len; i++) {
        const Fuente *f = g_ptr_array_index(N.f, i);
        gtk_list_store_insert_with_values(N.mf, NULL, -1, F_ACTIVA, f->activa, F_NOMBRE, f->nombre, F_URL, f->url, F_NUM, f->num, -1);
    }
    N.llenando = 0;
    gtk_widget_set_sensitive(N.quitar, FALSE);
}

/* ---- la bajada ---- */

static void poner_estado(const char *extra)
{
    char d[64] = "", *t;
    if (N.bajado > 0) { time_t x = (time_t)N.bajado; struct tm m; localtime_r(&x, &m); strftime(d, sizeof d, "%d/%m/%Y %H:%M", &m); }
    t = *d ? g_strdup_printf(_("Bajadas el %s."), d) : g_strdup(_("Se bajan directo de cada sitio, solo cuando lo pedís."));
    char *m = extra ? g_strdup_printf("%s %s", extra, t) : g_strdup(t);
    gtk_label_set_text(GTK_LABEL(N.estado), m);
    g_free(t);
    g_free(m);
}

static int sirve(const char *ruta, gpointer num)
{
    Feed f;
    Fuente *u = por_numero(GPOINTER_TO_INT(num));
    if (!feed_leer(ruta, &f)) return 0;
    if (!u) { feed_liberar(&f); return 0; }                 /* la quitaron mientras bajaba */
    feed_liberar(&u->f);
    u->f = f;
    if (!strcmp(u->nombre, u->url) && *f.nombre) { g_free(u->nombre); u->nombre = g_strdup(f.nombre); guardar_fuentes(); }
    return 1;
}

static void al_bajar(int ok, gpointer num)
{
    Fuente *u = por_numero(GPOINTER_TO_INT(num));
    if (u) u->bajando = 0;
    if (!ok && u) { N.fallas++; g_string_append_printf(N.fallaron, "%s%s", N.fallaron->len ? ", " : "", u->nombre); }
    if (ok) N.bajado = (double)time(NULL);
    if (--N.pendientes > 0) return;
    llenar_fuentes();
    llenar_noticias();
    gtk_widget_set_sensitive(N.boton, TRUE);
    if (!N.fallas) { poner_estado(NULL); return; }
    char *m = g_strdup_printf(_("No se pudo con: %s."), N.fallaron->str);
    poner_estado(m);
    g_free(m);
}

static void bajar(Fuente *f)
{
    if (f->bajando) return;
    if (!N.pendientes) { N.fallas = 0; g_string_truncate(N.fallaron, 0); }
    N.pendientes++;
    f->bajando = 1;
    gtk_widget_set_sensitive(N.boton, FALSE);
    gtk_label_set_text(GTK_LABEL(N.estado), _("Bajando las noticias…"));
    char *r = ruta_cache(f->url);
    red_bajar(f->url, r, sirve, al_bajar, GINT_TO_POINTER(f->num));
    g_free(r);
}

void noticias_actualizar(void)
{
    if (N.pendientes) return;
    if (!red_hay_programa()) { poner_estado(_("Hace falta curl o wget.")); return; }
    for (guint i = 0; i < N.f->len; i++) { Fuente *f = g_ptr_array_index(N.f, i); if (f->activa) bajar(f); }
    if (!N.pendientes) poner_estado(_("No hay ninguna fuente marcada."));
}

/* ---- señales ---- */

/* El enlace ya pasó por enlace_vale: es http o https, y va como argumento, sin intérprete de comandos. */
void abrir_enlace(const char *u)
{
    if (!u || !enlace_vale(u) || gtk_show_uri(gtk_widget_get_screen(N.lista), u, GDK_CURRENT_TIME, NULL)) return;
    char *argv[] = { (char *)"xdg-open", (char *)u, NULL };
    if (!g_spawn_async(NULL, argv, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, NULL)) app_estado(N.a, _("No se pudo abrir el navegador: %s"), u);
}

static void al_abrir(GtkButton *b, gpointer nada) { abrir_enlace(N.enlace); }
static void al_oir(GtkButton *b, gpointer nada) { abrir_enlace(N.audio); }
static void al_activar(GtkTreeView *v, GtkTreePath *p, GtkTreeViewColumn *c, gpointer nada) { abrir_enlace(N.enlace); }
static void al_boton(GtkButton *b, gpointer nada) { noticias_actualizar(); }

static void al_noticia(GtkTreeSelection *s, gpointer nada)
{
    GtkTreeIter it;
    int num, k;
    if (N.llenando || !gtk_tree_selection_get_selected(s, NULL, &it)) return;
    gtk_tree_model_get(GTK_TREE_MODEL(N.mn), &it, N_NUM, &num, N_CUAL, &k, -1);
    const Fuente *f = por_numero(num);
    if (f && k < f->f.n) mostrar(f, &f->f.v[k]);
}

static int fuente_elegida(void)
{
    GtkTreeIter it;
    int num = 0;
    if (gtk_tree_selection_get_selected(gtk_tree_view_get_selection(GTK_TREE_VIEW(N.fuentes)), NULL, &it)) gtk_tree_model_get(GTK_TREE_MODEL(N.mf), &it, F_NUM, &num, -1);
    return num;
}

static void al_fuente(GtkTreeSelection *s, gpointer nada) { if (!N.llenando) gtk_widget_set_sensitive(N.quitar, fuente_elegida() != 0); }

static void al_tildar(GtkCellRendererToggle *c, char *p, gpointer nada)
{
    GtkTreeIter it;
    int num;
    if (!gtk_tree_model_get_iter_from_string(GTK_TREE_MODEL(N.mf), &it, p)) return;
    gtk_tree_model_get(GTK_TREE_MODEL(N.mf), &it, F_NUM, &num, -1);
    Fuente *f = por_numero(num);
    if (!f) return;
    f->activa = !f->activa;
    gtk_list_store_set(N.mf, &it, F_ACTIVA, f->activa, -1);
    guardar_fuentes();
    llenar_noticias();
    if (f->activa && !f->f.n) poner_estado(_("Apretá «Actualizar» para bajarla."));
}

static void al_agregar(GtkButton *b, gpointer nada)
{
    GtkWidget *d = gtk_dialog_new_with_buttons(_("Agregar una fuente"), GTK_WINDOW(N.a->win), GTK_DIALOG_MODAL, GTK_STOCK_CANCEL, GTK_RESPONSE_CANCEL, GTK_STOCK_ADD, GTK_RESPONSE_OK, NULL);
    GtkWidget *v = gtk_vbox_new(FALSE, 6), *l = gtk_label_new(_("La dirección de un feed RSS o Atom. Al agregarla se baja, para ver que ande.")), *e = gtk_entry_new();
    gtk_container_set_border_width(GTK_CONTAINER(v), 10);
    gtk_misc_set_alignment(GTK_MISC(l), 0, 0.5);
    gtk_entry_set_width_chars(GTK_ENTRY(e), 56);
    gtk_entry_set_text(GTK_ENTRY(e), "https://");
    gtk_entry_set_activates_default(GTK_ENTRY(e), TRUE);
    gtk_box_pack_start(GTK_BOX(v), l, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(v), e, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(GTK_DIALOG(d)->vbox), v, TRUE, TRUE, 0);
    gtk_dialog_set_default_response(GTK_DIALOG(d), GTK_RESPONSE_OK);
    gtk_widget_show_all(d);
    gtk_widget_grab_focus(e);
    gtk_editable_set_position(GTK_EDITABLE(e), -1);
    while (gtk_dialog_run(GTK_DIALOG(d)) == GTK_RESPONSE_OK) {
        char *u = g_strstrip(g_strdup(gtk_entry_get_text(GTK_ENTRY(e))));
        int esta = 0;
        for (guint i = 0; i < N.f->len; i++) esta |= !strcmp(((Fuente *)g_ptr_array_index(N.f, i))->url, u);
        if (enlace_vale(u) && !esta) {
            Fuente *f = agregar(u, u, 1);
            guardar_fuentes();
            llenar_fuentes();
            bajar(f);
            g_free(u);
            break;
        }
        gtk_label_set_text(GTK_LABEL(l), esta ? _("Esa fuente ya está en la lista.") : _("Esa dirección no vale: tiene que empezar con https:// o http://"));
        gdk_beep();
        g_free(u);
    }
    gtk_widget_destroy(d);
}

static void al_quitar(GtkButton *b, gpointer nada)
{
    Fuente *f = por_numero(fuente_elegida());
    if (!f) return;
    GtkWidget *d = gtk_message_dialog_new(GTK_WINDOW(N.a->win), GTK_DIALOG_MODAL, GTK_MESSAGE_QUESTION, GTK_BUTTONS_NONE, _("¿Quitar la fuente «%s»?"), f->nombre);
    gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(d), _("Para volver a tenerla hay que agregarla de nuevo: %s"), f->url);
    gtk_dialog_add_buttons(GTK_DIALOG(d), GTK_STOCK_CANCEL, GTK_RESPONSE_CANCEL, GTK_STOCK_REMOVE, GTK_RESPONSE_OK, NULL);
    int r = gtk_dialog_run(GTK_DIALOG(d));
    gtk_widget_destroy(d);
    if (r != GTK_RESPONSE_OK) return;
    char *c = ruta_cache(f->url);
    g_unlink(c);
    g_free(c);
    g_ptr_array_remove(N.f, f);
    guardar_fuentes();
    llenar_fuentes();
    llenar_noticias();
}

/* ---- armar ---- */

/* Una etiqueta de GTK 2 no se acomoda sola al ancho: se le dice. */
static void al_medir(GtkWidget *w, GtkAllocation *a, gpointer nada)
{
    static int antes;
    int an = MAX(a->width - 4, 200);
    if (an == antes) return;
    antes = an;
    gtk_widget_set_size_request(N.resumen, an, -1);
}

static GtkWidget *con_barras(GtkWidget *w, GtkPolicyType h, int puerto)
{
    GtkWidget *s = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(s), h, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_shadow_type(GTK_SCROLLED_WINDOW(s), GTK_SHADOW_IN);
    if (puerto) { gtk_scrolled_window_add_with_viewport(GTK_SCROLLED_WINDOW(s), w); gtk_viewport_set_shadow_type(GTK_VIEWPORT(gtk_bin_get_child(GTK_BIN(s))), GTK_SHADOW_NONE); }
    else gtk_container_add(GTK_CONTAINER(s), w);
    return s;
}

GtkWidget *noticias_fuentes(App *a)
{
    GtkWidget *v = gtk_vbox_new(FALSE, 5), *h = gtk_hbox_new(TRUE, 5), *l = gtk_label_new(_("Fuentes")), *b = gtk_button_new_with_mnemonic(_("A_gregar…"));
    N.a = a;
    N.fallaron = g_string_new(NULL);
    leer_fuentes();
    gtk_misc_set_alignment(GTK_MISC(l), 0, 0.5);
    N.mf = gtk_list_store_new(F_COLUMNAS, G_TYPE_BOOLEAN, G_TYPE_STRING, G_TYPE_STRING, G_TYPE_INT);
    N.fuentes = gtk_tree_view_new_with_model(GTK_TREE_MODEL(N.mf));
    gtk_tree_view_set_headers_visible(GTK_TREE_VIEW(N.fuentes), FALSE);
    gtk_tree_view_set_enable_search(GTK_TREE_VIEW(N.fuentes), FALSE);
    gtk_tree_view_set_tooltip_column(GTK_TREE_VIEW(N.fuentes), F_URL);
    GtkCellRenderer *t = gtk_cell_renderer_toggle_new(), *r = gtk_cell_renderer_text_new();
    g_signal_connect(t, "toggled", G_CALLBACK(al_tildar), NULL);
    g_object_set(r, "ellipsize", PANGO_ELLIPSIZE_END, NULL);
    gtk_tree_view_append_column(GTK_TREE_VIEW(N.fuentes), gtk_tree_view_column_new_with_attributes("", t, "active", F_ACTIVA, NULL));
    gtk_tree_view_append_column(GTK_TREE_VIEW(N.fuentes), gtk_tree_view_column_new_with_attributes("", r, "text", F_NOMBRE, NULL));
    g_signal_connect(gtk_tree_view_get_selection(GTK_TREE_VIEW(N.fuentes)), "changed", G_CALLBACK(al_fuente), NULL);
    N.quitar = gtk_button_new_with_mnemonic(_("_Quitar…"));
    g_signal_connect(b, "clicked", G_CALLBACK(al_agregar), NULL);
    g_signal_connect(N.quitar, "clicked", G_CALLBACK(al_quitar), NULL);
    gtk_box_pack_start(GTK_BOX(h), b, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(h), N.quitar, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(v), l, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(v), con_barras(N.fuentes, GTK_POLICY_NEVER, 0), TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(v), h, FALSE, FALSE, 0);
    llenar_fuentes();
    return v;
}

GtkWidget *noticias_pagina(void)
{
    GtkWidget *v = gtk_vbox_new(FALSE, 0), *h = gtk_hbox_new(FALSE, 8), *p = gtk_vpaned_new(), *ab = gtk_vbox_new(FALSE, 4), *hb = gtk_hbox_new(FALSE, 6);
    static const struct { const char *t; int col; } COL[] = { { N_("Fecha"), N_FECHA }, { N_("Fuente"), N_FUENTE }, { N_("Título"), N_TITULO } };
    gtk_container_set_border_width(GTK_CONTAINER(h), 6);
    N.boton = gtk_button_new_with_mnemonic(_("_Actualizar"));
    gtk_widget_set_tooltip_text(N.boton, _("Bajar las noticias de las fuentes marcadas (R)"));
    g_signal_connect(N.boton, "clicked", G_CALLBACK(al_boton), NULL);
    N.estado = gtk_label_new("");
    gtk_misc_set_alignment(GTK_MISC(N.estado), 0, 0.5);
    gtk_label_set_ellipsize(GTK_LABEL(N.estado), PANGO_ELLIPSIZE_END);
    gtk_box_pack_start(GTK_BOX(h), N.boton, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(h), N.estado, TRUE, TRUE, 0);

    N.mn = gtk_list_store_new(N_COLUMNAS, G_TYPE_STRING, G_TYPE_STRING, G_TYPE_STRING, G_TYPE_INT, G_TYPE_INT);
    N.lista = gtk_tree_view_new_with_model(GTK_TREE_MODEL(N.mn));
    gtk_tree_view_set_rules_hint(GTK_TREE_VIEW(N.lista), TRUE);
    gtk_tree_view_set_enable_search(GTK_TREE_VIEW(N.lista), FALSE);
    for (guint k = 0; k < G_N_ELEMENTS(COL); k++) {
        GtkCellRenderer *r = gtk_cell_renderer_text_new();
        GtkTreeViewColumn *c = gtk_tree_view_column_new_with_attributes(_(COL[k].t), r, "text", COL[k].col, NULL);
        g_object_set(r, "ellipsize", k ? PANGO_ELLIPSIZE_END : PANGO_ELLIPSIZE_NONE, "ypad", 2, NULL);
        gtk_tree_view_column_set_sizing(c, GTK_TREE_VIEW_COLUMN_FIXED);
        gtk_tree_view_column_set_fixed_width(c, k == 0 ? 92 : k == 1 ? 170 : 400);
        gtk_tree_view_column_set_resizable(c, k < 2);
        gtk_tree_view_column_set_expand(c, k == 2);
        gtk_tree_view_append_column(GTK_TREE_VIEW(N.lista), c);
    }
    gtk_tree_view_set_fixed_height_mode(GTK_TREE_VIEW(N.lista), TRUE);
    g_signal_connect(gtk_tree_view_get_selection(GTK_TREE_VIEW(N.lista)), "changed", G_CALLBACK(al_noticia), NULL);
    g_signal_connect(N.lista, "row-activated", G_CALLBACK(al_activar), NULL);

    N.resumen = gtk_label_new("");
    gtk_misc_set_alignment(GTK_MISC(N.resumen), 0, 0);
    gtk_misc_set_padding(GTK_MISC(N.resumen), 8, 6);
    gtk_label_set_line_wrap(GTK_LABEL(N.resumen), TRUE);
    gtk_label_set_selectable(GTK_LABEL(N.resumen), TRUE);
    gtk_widget_set_can_focus(N.resumen, FALSE);
    gtk_widget_set_size_request(N.resumen, 640, -1);
    N.abrir = gtk_button_new_with_mnemonic(_("A_brir en el navegador"));
    gtk_widget_set_tooltip_text(N.abrir, _("El artículo entero, en su sitio (Enter o doble clic en la lista)"));
    g_signal_connect(N.abrir, "clicked", G_CALLBACK(al_abrir), NULL);
    N.oir = gtk_button_new_with_mnemonic(_("_Oír"));
    gtk_widget_set_no_show_all(N.oir, TRUE);
    gtk_widget_set_tooltip_text(N.oir, _("Abre el audio en el navegador"));
    g_signal_connect(N.oir, "clicked", G_CALLBACK(al_oir), NULL);
    gtk_box_pack_start(GTK_BOX(hb), N.abrir, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(hb), N.oir, FALSE, FALSE, 0);
    gtk_container_set_border_width(GTK_CONTAINER(hb), 4);
    gtk_box_pack_start(GTK_BOX(ab), con_barras(N.resumen, GTK_POLICY_AUTOMATIC, 1), TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(ab), hb, FALSE, FALSE, 0);
    g_signal_connect(gtk_widget_get_parent(N.resumen), "size-allocate", G_CALLBACK(al_medir), NULL);
    gtk_paned_pack1(GTK_PANED(p), con_barras(N.lista, GTK_POLICY_AUTOMATIC, 0), TRUE, FALSE);
    gtk_paned_pack2(GTK_PANED(p), ab, FALSE, FALSE);
    gtk_paned_set_position(GTK_PANED(p), 310);
    gtk_box_pack_start(GTK_BOX(v), h, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(v), p, TRUE, TRUE, 0);
    poner_estado(NULL);
    llenar_noticias();
    return v;
}
