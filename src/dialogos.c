/* Ionosphera — los diálogos: la estación, los planes propios, las preferencias y la ayuda.
 * Copyright (C) 2026 Santiago Roland, Sculptor Astro Soft. GPL v3 o posterior. */
#include "app.h"
#include "i18n.h"
#include "version.h"
#include "../core/profile.h"

#include <glib/gstdio.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

static void fila(GtkWidget *t, int n, const char *rotulo, GtkWidget *w)
{
    GtkWidget *l = gtk_label_new_with_mnemonic(rotulo);
    gtk_misc_set_alignment(GTK_MISC(l), 0, 0.5);
    gtk_label_set_mnemonic_widget(GTK_LABEL(l), w);
    gtk_table_attach(GTK_TABLE(t), l, 0, 1, (guint)n, (guint)n + 1, GTK_FILL, 0, 4, 3);
    gtk_table_attach(GTK_TABLE(t), w, 1, 2, (guint)n, (guint)n + 1, GTK_EXPAND | GTK_FILL, 0, 4, 3);
}

static void avisar(GtkWindow *w, GtkMessageType tipo, const char *t, const char *detalle)
{
    GtkWidget *d = gtk_message_dialog_new(w, GTK_DIALOG_MODAL, tipo, GTK_BUTTONS_CLOSE, "%s", t);
    if (detalle && *detalle) gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(d), "%s", detalle);
    gtk_dialog_run(GTK_DIALOG(d));
    gtk_widget_destroy(d);
}

/* ---- la estación ---- */

typedef struct {
    GtkWidget *nombre, *pais, *lat, *lon, *loc, *aficionado, *escucha, *indicativo, *categoria, *caja;
    SasProfile perfil;
    int sinc;                          /* se está copiando de un campo a otro */
    char quiere[24];                   /* la categoría que tenía, para volver a elegirla */
} DlgEstacion;

/* Sin mayúsculas ni tildes: «peru» encuentra Perú. */
static char *simple(const char *t)
{
    char *d = g_utf8_normalize(t, -1, G_NORMALIZE_NFD), *c = d ? g_utf8_casefold(d, -1) : g_strdup("");
    GString *s = g_string_new(NULL);
    for (const char *q = c; *q; q = g_utf8_next_char(q)) {
        gunichar u = g_utf8_get_char(q);
        if (g_unichar_type(u) != G_UNICODE_NON_SPACING_MARK) g_string_append_unichar(s, u);
    }
    g_free(d);
    g_free(c);
    return g_string_free(s, FALSE);
}

static gboolean coincide(GtkEntryCompletion *c, const char *clave, GtkTreeIter *it, gpointer nada)
{
    char *n = NULL;
    gtk_tree_model_get(gtk_entry_completion_get_model(c), it, 0, &n, -1);
    if (!n) return FALSE;
    char *a = simple(n), *b = simple(clave), *q = strstr(a, b);
    gboolean ok = q && (q == a || q[-1] == ' ' || q[-1] == '-' || q[-1] == '(');     /* el comienzo de una palabra */
    g_free(a);
    g_free(b);
    g_free(n);
    return ok;
}

/* El país escrito: su nombre, su código, o el comienzo si hay uno solo que empiece así. "" si no se sabe cuál es. */
static const char *pais_elegido(DlgEstacion *d, char *cod)
{
    char *t = g_strstrip(simple(gtk_entry_get_text(GTK_ENTRY(d->pais))));
    int empiezan = 0;
    const Pais *uno = NULL, *igual = pais_buscar(t);
    for (int k = 0; k < paises_n() && *t; k++) {
        const Pais *p = paises_dato(k);
        char *n = simple(pais_nombre(p, i18n_lang()));
        if (!strcmp(n, t)) igual = p;
        if (g_str_has_prefix(n, t)) { empiezan++; uno = p; }
        g_free(n);
    }
    if (!igual && empiezan == 1) igual = uno;
    g_strlcpy(cod, igual ? igual->codigo : "", 4);
    g_free(t);
    return cod;
}

/* Las categorías son las del plan del país elegido. Si no hay plan, no hay lista. */
static void llenar_categorias(DlgEstacion *d)
{
    char cod[4], err[400];
    char *incluidos = g_build_filename(dir_datos(), "bandas", NULL);
    const char *dirs[] = { dir_planes(), incluidos, NULL };
    Plan p;
    gtk_list_store_clear(GTK_LIST_STORE(gtk_combo_box_get_model(GTK_COMBO_BOX(d->categoria))));
    gtk_combo_box_append_text(GTK_COMBO_BOX(d->categoria), _("(sin decir)"));
    int sel = 0, n = 0;
    if (*pais_elegido(d, cod) && plan_buscar(dirs, cod, &p, err, sizeof err) == 1) {
        n = p.n_categorias;
        for (int k = 0; k < n; k++) {
            gtk_combo_box_append_text(GTK_COMBO_BOX(d->categoria), p.categorias[k]);
            if (!strcmp(p.categorias[k], d->quiere)) sel = k + 1;
        }
        plan_liberar(&p);
    }
    gtk_combo_box_set_active(GTK_COMBO_BOX(d->categoria), sel);
    gboolean af = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(d->aficionado));
    gtk_widget_set_sensitive(d->categoria, af && n > 0);
    gtk_widget_set_sensitive(d->indicativo, af);
    g_free(incluidos);
}

static void al_pais(GtkWidget *w, DlgEstacion *d) { llenar_categorias(d); }

static void al_coord(GtkEditable *e, DlgEstacion *d)
{
    double la, lo;
    char t[12];
    if (d->sinc) return;
    d->sinc = 1;
    int ok = leer_coordenada(gtk_entry_get_text(GTK_ENTRY(d->lat)), 1, &la) && leer_coordenada(gtk_entry_get_text(GTK_ENTRY(d->lon)), 0, &lo);
    gtk_entry_set_text(GTK_ENTRY(d->loc), ok ? coord_a_locator(la, lo, 6, t, sizeof t) : "");
    d->sinc = 0;
}

static void poner_coord(DlgEstacion *d, double la, double lo, int cifras)
{
    char *s = g_strdup_printf("%.*f", cifras, la);
    gtk_entry_set_text(GTK_ENTRY(d->lat), s);
    g_free(s);
    s = g_strdup_printf("%.*f", cifras, lo);
    gtk_entry_set_text(GTK_ENTRY(d->lon), s);
    g_free(s);
}

static void al_locator(GtkEditable *e, DlgEstacion *d)
{
    double la, lo;
    if (d->sinc) return;
    const char *s = gtk_entry_get_text(GTK_ENTRY(d->loc));
    if (strlen(s) < 4 || !locator_a_coord(s, &la, &lo)) return;
    d->sinc = 1;
    poner_coord(d, la, lo, strlen(s) >= 6 ? 3 : 1);
    d->sinc = 0;
}

static void al_lugar(GtkComboBox *c, DlgEstacion *d)
{
    int k = gtk_combo_box_get_active(c) - 1;
    if (k < 0 || k >= d->perfil.nsites) return;
    const SasSite *s = &d->perfil.sites[k];
    if (!*gtk_entry_get_text(GTK_ENTRY(d->nombre))) gtk_entry_set_text(GTK_ENTRY(d->nombre), s->name);
    poner_coord(d, s->lat, s->lon, 4);
}

static GtkWidget *entrada(const char *s, int max, const char *ayuda)
{
    GtkWidget *e = gtk_entry_new();
    gtk_entry_set_max_length(GTK_ENTRY(e), max);
    gtk_entry_set_text(GTK_ENTRY(e), s);
    gtk_entry_set_activates_default(GTK_ENTRY(e), TRUE);
    if (ayuda) gtk_widget_set_tooltip_text(e, ayuda);
    return e;
}

/* Pasa lo escrito a e. NULL si está bien; si no, qué falta. */
static const char *leer_dialogo(DlgEstacion *d, Estacion *e)
{
    memset(e, 0, sizeof *e);
    char *n = g_strstrip(g_strdup(gtk_entry_get_text(GTK_ENTRY(d->nombre))));
    g_utf8_strncpy(e->nombre, n, 15);          /* 15 letras de hasta 4 bytes entran seguro */
    if (strlen(n) < sizeof e->nombre) strcpy(e->nombre, n);
    g_free(n);
    pais_elegido(d, e->pais);
    if (!*e->nombre) return _("Ponele un nombre: Casa, Campo…");
    if (!*e->pais) return _("Falta el país, o no lo reconozco: de ahí salen los planes de banda.");
    const char *la = gtk_entry_get_text(GTK_ENTRY(d->lat)), *lo = gtk_entry_get_text(GTK_ENTRY(d->lon));
    e->lat = e->lon = NAN;
    if (*la || *lo) {
        if (!leer_coordenada(la, 1, &e->lat)) return _("No entiendo la latitud. Por ejemplo: -34.9 o 34°54' S");
        if (!leer_coordenada(lo, 0, &e->lon)) return _("No entiendo la longitud. Por ejemplo: -56.16 o 56°10' O");
    } else if (*gtk_entry_get_text(GTK_ENTRY(d->loc))) return _("No entiendo el localizador. Son 4 o 6 caracteres, como GF15 o GF15wc.");
    e->aficionado = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(d->aficionado));
    if (e->aficionado) {
        char *i = g_ascii_strup(gtk_entry_get_text(GTK_ENTRY(d->indicativo)), -1);
        g_strlcpy(e->indicativo, g_strstrip(i), sizeof e->indicativo);
        g_free(i);
        if (gtk_combo_box_get_active(GTK_COMBO_BOX(d->categoria)) > 0) {
            char *c = gtk_combo_box_get_active_text(GTK_COMBO_BOX(d->categoria));
            g_strlcpy(e->categoria, c, sizeof e->categoria);
            g_free(c);
        }
    }
    return NULL;
}

int dialogo_estacion(App *a, int cual)
{
    DlgEstacion d;
    Estacion e;
    memset(&d, 0, sizeof d);
    memset(&e, 0, sizeof e);
    e.lat = e.lon = NAN;
    if (cual >= 0) e = g_array_index(a->aj.estaciones, Estacion, cual);
    g_strlcpy(d.quiere, e.categoria, sizeof d.quiere);

    GtkWidget *w = gtk_dialog_new_with_buttons(cual < 0 ? _("Una estación nueva") : _("Mi estación"), GTK_WINDOW(a->win), GTK_DIALOG_MODAL,
                                               GTK_STOCK_CANCEL, GTK_RESPONSE_CANCEL, GTK_STOCK_OK, GTK_RESPONSE_OK, NULL);
    gtk_dialog_set_default_response(GTK_DIALOG(w), GTK_RESPONSE_OK);
    GtkWidget *t = gtk_table_new(10, 2, FALSE), *h;
    gtk_container_set_border_width(GTK_CONTAINER(t), 8);
    gtk_box_pack_start(GTK_BOX(GTK_DIALOG(w)->vbox), t, TRUE, TRUE, 0);
    int n = 0;
    d.nombre = entrada(e.nombre, 60, NULL);
    fila(t, n++, _("_Nombre:"), d.nombre);

    const Pais *pa = pais_buscar(e.pais);
    d.pais = entrada(pa ? pais_nombre(pa, i18n_lang()) : "", 80, _("Escribí las primeras letras, o el código de dos letras"));
    GtkListStore *ls = gtk_list_store_new(1, G_TYPE_STRING);
    gtk_tree_sortable_set_sort_column_id(GTK_TREE_SORTABLE(ls), 0, GTK_SORT_ASCENDING);
    for (int k = 0; k < paises_n(); k++) {
        GtkTreeIter it;
        gtk_list_store_append(ls, &it);
        gtk_list_store_set(ls, &it, 0, pais_nombre(paises_dato(k), i18n_lang()), -1);
    }
    GtkEntryCompletion *co = gtk_entry_completion_new();
    gtk_entry_completion_set_model(co, GTK_TREE_MODEL(ls));
    gtk_entry_completion_set_text_column(co, 0);
    gtk_entry_completion_set_match_func(co, coincide, NULL, NULL);
    gtk_entry_set_completion(GTK_ENTRY(d.pais), co);
    g_object_unref(co);
    g_object_unref(ls);
    fila(t, n++, _("_País:"), d.pais);

    sas_profile_load(&d.perfil, sas_profile_path());             /* solo se lee: el perfil de la familia no cambia */
    if (d.perfil.nsites) {
        GtkWidget *c = gtk_combo_box_new_text();
        gtk_combo_box_append_text(GTK_COMBO_BOX(c), _("(elegir)"));
        for (int k = 0; k < d.perfil.nsites; k++) gtk_combo_box_append_text(GTK_COMBO_BOX(c), d.perfil.sites[k].name);
        gtk_combo_box_set_active(GTK_COMBO_BOX(c), 0);
        gtk_widget_set_tooltip_text(c, _("Los lugares que ya cargaste en las otras aplicaciones de Sculptor Astro Soft"));
        g_signal_connect(c, "changed", G_CALLBACK(al_lugar), &d);
        fila(t, n++, _("_Tomar de mis lugares:"), c);
    }
    const char *ay = _("En grados, o con minutos y segundos: -34.9, 34°54' S, 34 54 12 S");
    d.lat = entrada("", 30, ay);
    d.lon = entrada("", 30, ay);
    d.loc = entrada("", 8, _("Maidenhead, 4 o 6 caracteres. Se calcula de las coordenadas, o al revés"));
    fila(t, n++, _("_Latitud:"), d.lat);
    fila(t, n++, _("L_ongitud:"), d.lon);
    fila(t, n++, _("Lo_calizador:"), d.loc);
    g_signal_connect(d.lat, "changed", G_CALLBACK(al_coord), &d);
    g_signal_connect(d.lon, "changed", G_CALLBACK(al_coord), &d);
    g_signal_connect(d.loc, "changed", G_CALLBACK(al_locator), &d);
    if (isfinite(e.lat) && isfinite(e.lon)) poner_coord(&d, e.lat, e.lon, 4);

    h = gtk_hbox_new(FALSE, 10);
    d.escucha = gtk_radio_button_new_with_mnemonic(NULL, _("Radio_escucha"));
    d.aficionado = gtk_radio_button_new_with_mnemonic_from_widget(GTK_RADIO_BUTTON(d.escucha), _("Radio_aficionado"));
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(e.aficionado ? d.aficionado : d.escucha), TRUE);
    gtk_box_pack_start(GTK_BOX(h), d.escucha, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(h), d.aficionado, FALSE, FALSE, 0);
    fila(t, n++, _("Soy:"), h);
    d.indicativo = entrada(e.indicativo, 19, _("Opcional"));
    d.categoria = gtk_combo_box_new_text();
    gtk_widget_set_tooltip_text(d.categoria, _("Opcional. Las categorías salen del plan de tu país"));
    fila(t, n++, _("_Indicativo:"), d.indicativo);
    fila(t, n++, _("Cate_goría:"), d.categoria);
    llenar_categorias(&d);
    g_signal_connect(d.pais, "changed", G_CALLBACK(al_pais), &d);
    g_signal_connect(d.aficionado, "toggled", G_CALLBACK(al_pais), &d);
    GtkWidget *l = gtk_label_new(NULL);
    char *m = g_markup_printf_escaped("<small>%s</small>", _("Todo esto queda en esta computadora: no se manda a ningún lado."));
    gtk_label_set_markup(GTK_LABEL(l), m);
    g_free(m);
    gtk_misc_set_alignment(GTK_MISC(l), 0, 0.5);
    gtk_table_attach(GTK_TABLE(t), l, 0, 2, (guint)n, (guint)n + 1, GTK_FILL, 0, 4, 6);
    gtk_widget_show_all(w);

    int ok = 0;
    while (gtk_dialog_run(GTK_DIALOG(w)) == GTK_RESPONSE_OK) {
        const char *falta = leer_dialogo(&d, &e);
        if (falta) { avisar(GTK_WINDOW(w), GTK_MESSAGE_INFO, falta, NULL); continue; }
        if (cual < 0) { g_array_append_val(a->aj.estaciones, e); a->aj.actual = (int)a->aj.estaciones->len - 1; }
        else g_array_index(a->aj.estaciones, Estacion, cual) = e;
        if (!ajustes_guardar(&a->aj)) avisar(GTK_WINDOW(w), GTK_MESSAGE_WARNING, _("No se pudo guardar la estación en el disco."), NULL);
        ok = 1;
        break;
    }
    gtk_widget_destroy(w);
    sas_profile_free(&d.perfil);
    return ok;
}

/* ---- los planes propios ---- */

static GtkFileFilter *filtro_csv(void)
{
    GtkFileFilter *f = gtk_file_filter_new();
    gtk_file_filter_set_name(f, _("Planes de banda (*.csv)"));
    gtk_file_filter_add_pattern(f, "*.csv");
    gtk_file_filter_add_pattern(f, "*.CSV");
    return f;
}

static char *ruta_propia(const char *codigo)
{
    char *min = g_ascii_strdown(codigo, -1), *n = g_strconcat(min, ".csv", NULL), *r = g_build_filename(dir_planes(), n, NULL);
    g_free(min);
    g_free(n);
    return r;
}

void dialogo_cargar_plan(App *a)
{
    GtkWidget *w = gtk_file_chooser_dialog_new(_("Cargar un plan de banda"), GTK_WINDOW(a->win), GTK_FILE_CHOOSER_ACTION_OPEN,
                                               GTK_STOCK_CANCEL, GTK_RESPONSE_CANCEL, GTK_STOCK_OPEN, GTK_RESPONSE_OK, NULL);
    gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(w), filtro_csv());
    gtk_file_chooser_set_current_folder(GTK_FILE_CHOOSER(w), g_get_home_dir());   /* si no, abre en «recientes», vacío */
    char *ruta = gtk_dialog_run(GTK_DIALOG(w)) == GTK_RESPONSE_OK ? gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(w)) : NULL;
    gtk_widget_destroy(w);
    if (!ruta) return;

    Plan p;
    char err[600], *datos = NULL;
    gsize largo;
    if (plan_leer(ruta, &p, err, sizeof err)) {
        avisar(GTK_WINDOW(a->win), GTK_MESSAGE_ERROR, _("Ese archivo no se puede usar como plan de banda."), err);
        g_free(ruta);
        return;
    }
    const Pais *pais = pais_buscar(p.codigo);
    if (!pais && g_ascii_strncasecmp(p.codigo, "IARU-R", 6) && g_ascii_strncasecmp(p.codigo, "UIT-R", 5)) {
        char *t = g_strdup_printf(_("El código «%s» no es de un país (dos letras, como UY), ni IARU-R1 o UIT-R1."), p.codigo);
        avisar(GTK_WINDOW(a->win), GTK_MESSAGE_ERROR, _("Ese archivo no se puede usar como plan de banda."), t);
        g_free(t);
        plan_liberar(&p);
        g_free(ruta);
        return;
    }
    char avisos[1500];
    int n = plan_avisos(&p, avisos, sizeof avisos);
    if (strlen(avisos) > sizeof avisos - 2) { *g_utf8_prev_char(avisos + sizeof avisos - 4) = 0; strcat(avisos, "…"); }
    char *dst = ruta_propia(p.codigo);
    GtkWidget *d = gtk_message_dialog_new(GTK_WINDOW(a->win), GTK_DIALOG_MODAL, GTK_MESSAGE_QUESTION, GTK_BUTTONS_NONE, _("¿Usar «%s»?"), p.nombre);
    GString *s = g_string_new(NULL);
    g_string_append_printf(s, _("Código: %s\nFuente: %s"), p.codigo, p.fuente);
    if (g_file_test(dst, G_FILE_TEST_EXISTS)) g_string_append_printf(s, "\n\n%s", _("Reemplaza al que habías cargado antes."));
    if (n) { g_string_append(s, "\n\n"); g_string_append_printf(s, _("Para revisar (no impide usarlo):\n%s"), avisos); }
    gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(d), "%s", s->str);
    g_string_free(s, TRUE);
    gtk_dialog_add_buttons(GTK_DIALOG(d), GTK_STOCK_CANCEL, GTK_RESPONSE_CANCEL, _("_Usar"), GTK_RESPONSE_OK, NULL);
    gtk_dialog_set_default_response(GTK_DIALOG(d), GTK_RESPONSE_OK);
    int r = gtk_dialog_run(GTK_DIALOG(d));
    gtk_widget_destroy(d);
    if (r == GTK_RESPONSE_OK) {
        GError *e = NULL;
        g_mkdir_with_parents(dir_planes(), 0700);
        if (g_file_get_contents(ruta, &datos, &largo, &e) && g_file_set_contents(dst, datos, (gssize)largo, &e)) {
            app_estacion_cambio(a);
            const Estacion *es = ajustes_estacion(&a->aj);
            if (pais && (!es || g_ascii_strcasecmp(es->pais, pais->codigo)))
                app_estado(a, _("Guardado. Se ve cuando la estación está en %s."), pais_nombre(pais, i18n_lang()));
            else app_estado(a, _("Se está usando «%s»."), p.nombre);
        } else {
            avisar(GTK_WINDOW(a->win), GTK_MESSAGE_ERROR, _("No se pudo guardar el plan."), e ? e->message : NULL);
            g_clear_error(&e);
        }
        g_free(datos);
    }
    plan_liberar(&p);
    g_free(dst);
    g_free(ruta);
}

void dialogo_copiar_plan(App *a)
{
    const Carril *k = &a->carril[CARRIL_PAIS];
    if (k->hay != 1) return;
    char *min = g_ascii_strdown(k->codigo, -1), *n = g_strconcat(min, ".csv", NULL);
    char *de = k->propio ? ruta_propia(k->codigo) : g_build_filename(dir_datos(), "bandas", n, NULL);
    GtkWidget *w = gtk_file_chooser_dialog_new(_("Guardar una copia del plan"), GTK_WINDOW(a->win), GTK_FILE_CHOOSER_ACTION_SAVE,
                                               GTK_STOCK_CANCEL, GTK_RESPONSE_CANCEL, GTK_STOCK_SAVE, GTK_RESPONSE_OK, NULL);
    gtk_file_chooser_set_current_folder(GTK_FILE_CHOOSER(w), g_get_home_dir());
    gtk_file_chooser_set_do_overwrite_confirmation(GTK_FILE_CHOOSER(w), TRUE);
    gtk_file_chooser_set_current_name(GTK_FILE_CHOOSER(w), n);
    char *a_donde = gtk_dialog_run(GTK_DIALOG(w)) == GTK_RESPONSE_OK ? gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(w)) : NULL;
    gtk_widget_destroy(w);
    if (a_donde) {
        char *datos = NULL;
        gsize largo;
        GError *e = NULL;
        if (g_file_get_contents(de, &datos, &largo, &e) && g_file_set_contents(a_donde, datos, (gssize)largo, &e))
            app_estado(a, _("Copia guardada en %s. Se corrige con cualquier editor de texto."), a_donde);
        else avisar(GTK_WINDOW(a->win), GTK_MESSAGE_ERROR, _("No se pudo guardar la copia."), e ? e->message : NULL);
        g_clear_error(&e);
        g_free(datos);
    }
    g_free(a_donde);
    g_free(de);
    g_free(min);
    g_free(n);
}

void dialogo_quitar_plan(App *a)
{
    const Carril *k = &a->carril[CARRIL_PAIS];
    if (!k->propio) return;
    char *r = ruta_propia(k->codigo);
    GtkWidget *d = gtk_message_dialog_new(GTK_WINDOW(a->win), GTK_DIALOG_MODAL, GTK_MESSAGE_QUESTION, GTK_BUTTONS_NONE, _("¿Quitar el plan que cargaste?"));
    gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(d), _("Se borra %s. El archivo desde el que lo cargaste no se toca."), r);
    gtk_dialog_add_buttons(GTK_DIALOG(d), GTK_STOCK_CANCEL, GTK_RESPONSE_CANCEL, GTK_STOCK_REMOVE, GTK_RESPONSE_OK, NULL);
    int ok = gtk_dialog_run(GTK_DIALOG(d)) == GTK_RESPONSE_OK;
    gtk_widget_destroy(d);
    if (ok) {
        if (g_unlink(r)) avisar(GTK_WINDOW(a->win), GTK_MESSAGE_ERROR, _("No se pudo borrar."), r);
        app_estacion_cambio(a);
    }
    g_free(r);
}

/* ---- preferencias y ayuda ---- */

void dialogo_preferencias(App *a)
{
    GtkWidget *w = gtk_dialog_new_with_buttons(_("Preferencias"), GTK_WINDOW(a->win), GTK_DIALOG_MODAL,
                                               GTK_STOCK_CANCEL, GTK_RESPONSE_CANCEL, GTK_STOCK_OK, GTK_RESPONSE_OK, NULL);
    gtk_dialog_set_default_response(GTK_DIALOG(w), GTK_RESPONSE_OK);
    GtkWidget *v = gtk_vbox_new(FALSE, 8), *h = gtk_hbox_new(FALSE, 8), *idioma = i18n_combo_new();
    gtk_container_set_border_width(GTK_CONTAINER(v), 10);
    gtk_box_pack_start(GTK_BOX(h), gtk_label_new(_("Idioma:")), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(h), idioma, TRUE, TRUE, 0);
    GtkWidget *pr = gtk_check_button_new_with_mnemonic(_("Mostrar la _presentación al iniciar")), *cl = gtk_check_button_new_with_mnemonic(_("Tema _clásico (Motif / NeXT)"));
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(pr), a->aj.presentacion);
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(cl), a->aj.clasico);
    gtk_box_pack_start(GTK_BOX(v), h, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(v), pr, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(v), cl, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(GTK_DIALOG(w)->vbox), v, TRUE, TRUE, 0);
    gtk_widget_show_all(w);
    if (gtk_dialog_run(GTK_DIALOG(w)) == GTK_RESPONSE_OK) {
        a->aj.presentacion = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(pr));
        a->aj.clasico = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(cl));
        ajustes_guardar(&a->aj);
        if (i18n_combo_apply(idioma)) i18n_restart_notice(GTK_WINDOW(w));
    }
    gtk_widget_destroy(w);
}

void dialogo_teclas(App *a)
{
    static const char *const K[][2] = {
        { "1 … 9, 0", N_("Las pestañas") }, { "C", N_("Anotar un contacto o una escucha") }, { "V", N_("Eventos") }, { "M", N_("Meteoros") }, { N_("Espacio, L"), N_("Contar un eco corto o uno largo, en «Meteoros»") }, { N_("Espacio"), N_("Marcar la emisora elegida, en «Onda corta»") }, { "Ctrl+S", N_("Guardar la ficha") }, { "R", N_("Actualizar el clima espacial, los horarios o las noticias") }, { "G", N_("Ir a una frecuencia") }, { "E", N_("Editar mi estación") }, { "N", N_("Una estación nueva") }, { "Ctrl+O", N_("Cargar un plan de banda") },
        { "+  -", N_("Acercar y alejar (también la rueda del mouse)") }, { "←  →", N_("Correr la regla (también arrastrando)") },
        { "T", N_("De onda larga a onda corta") }, { "F11", N_("Pantalla completa") },
        { "Ctrl+P", N_("Preferencias") }, { "Ctrl+Q", N_("Salir") }, { "F1", N_("Esta lista") } };
    GtkWidget *d = gtk_dialog_new_with_buttons(_("Teclas"), GTK_WINDOW(a->win), GTK_DIALOG_MODAL, GTK_STOCK_CLOSE, GTK_RESPONSE_CLOSE, NULL);
    GtkWidget *t = gtk_table_new(G_N_ELEMENTS(K), 2, FALSE);
    gtk_container_set_border_width(GTK_CONTAINER(t), 10);
    for (guint i = 0; i < G_N_ELEMENTS(K); i++) {
        GtkWidget *l = gtk_label_new(_(K[i][1]));
        gtk_misc_set_alignment(GTK_MISC(l), 0, 0.5);
        fila(t, (int)i, _(K[i][0]), l);
    }
    gtk_box_pack_start(GTK_BOX(GTK_DIALOG(d)->vbox), t, TRUE, TRUE, 0);
    gtk_widget_show_all(d);
    gtk_dialog_run(GTK_DIALOG(d));
    gtk_widget_destroy(d);
}

/* Como la de la familia, sin la lista de la suite: Ionosphera no es parte de Sculptor Observatorium. */
void dialogo_acerca(App *a)
{
    GtkWidget *d = gtk_dialog_new_with_buttons(_("Acerca de Ionosphera"), GTK_WINDOW(a->win), GTK_DIALOG_MODAL, GTK_STOCK_CLOSE, GTK_RESPONSE_CLOSE, NULL);
    gtk_window_set_resizable(GTK_WINDOW(d), FALSE);
    GtkWidget *h = gtk_hbox_new(FALSE, 18), *l = gtk_label_new(NULL);
    gtk_container_set_border_width(GTK_CONTAINER(h), 14);
    GList *ic = gtk_window_get_default_icon_list();
    GdkPixbuf *mejor = NULL;
    for (GList *i = ic; i; i = i->next) {
        int n = gdk_pixbuf_get_width(i->data);
        if (n <= 128 && (!mejor || n > gdk_pixbuf_get_width(mejor))) mejor = i->data;
    }
    GtkWidget *img = mejor ? gtk_image_new_from_pixbuf(mejor) : gtk_image_new();
    g_list_free(ic);
    gtk_misc_set_alignment(GTK_MISC(img), 0.5, 0);
    char *v = g_strdup_printf(_("versión %s"), IONO_VERSION);
    char *m = g_markup_printf_escaped(
        "<span font=\"Marcellus SC, Serif 20\">Ionosphera</span>\n<small>%s</small>\n<i>%s</i>\n\n%s\n\n"
        "<b>%s</b>\nMSc. Santiago Roland\nSculptor Astro Soft · Uruguay\n"
        "<a href=\"https://sculptor-astro.net/\">sculptor-astro.net</a>  ·  <a href=\"https://github.com/sculptor-astro-soft/ionosphera\">%s</a>\n\n"
        "<b>%s</b>\n%s\n<a href=\"https://www.paypal.com/ncp/payment/H5UYNH4LHFF68\">%s</a>",
        v, IONO_LEMA,
        _("Utilidades para el radioaficionado y el radioescucha. Radiodifusión: UIT-R. Recomendaciones: IARU Región 2 (2020). "
          "Uruguay: URSEC, Resolución 322/022. Nombres de los países: Unicode CLDR."),
        _("Desarrollo"), _("Código fuente"), _("Apoyá el desarrollo"),
        _("Es software libre (GPL v3 o posterior): gratis, y lo seguirá siendo. Si te resulta "
          "útil, podés apoyar su desarrollo con una contribución voluntaria."),
        _("Contribuir con PayPal"));
    gtk_label_set_markup(GTK_LABEL(l), m);
    g_free(m);
    g_free(v);
    gtk_label_set_line_wrap(GTK_LABEL(l), TRUE);
    gtk_misc_set_alignment(GTK_MISC(l), 0, 0);
    gtk_widget_set_size_request(l, 420, -1);
    gtk_box_pack_start(GTK_BOX(h), img, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(h), l, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(GTK_DIALOG(d)->vbox), h, TRUE, TRUE, 0);
    gtk_widget_show_all(d);
    gtk_dialog_run(GTK_DIALOG(d));
    gtk_widget_destroy(d);
}
