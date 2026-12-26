/* Ionosphera — la ventana principal.
 * Copyright (C) 2026 Santiago Roland, Sculptor Astro Soft. GPL v3 o posterior. */
#include "app.h"
#include "app_icon.h"
#include "antenas.h"
#include "climapag.h"
#include "contactos.h"
#include "escuchaspag.h"
#include "eventospag.h"
#include "i18n.h"
#include "mapadx.h"
#include "meteorospag.h"
#include "noticiaspag.h"
#include "ondacorta.h"
#include "sculptor_icons.h"
#include "splash.h"
#include "splash_img.h"
#include "version.h"

#include <gdk/gdkkeysyms.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "../core/sas_compat.h"

enum { B_TEXTO, B_LIMITES, B_DESDE, B_HASTA, B_NEGRITA, B_COLUMNAS };

void app_estado(App *a, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    char *s = g_strdup_vprintf(fmt, ap);
    va_end(ap);
    guint id = gtk_statusbar_get_context_id(GTK_STATUSBAR(a->estado), "main");
    gtk_statusbar_pop(GTK_STATUSBAR(a->estado), id);
    gtk_statusbar_push(GTK_STATUSBAR(a->estado), id, s);
    g_free(s);
}

static void aplicar_tema(App *a)
{
    char **sys = g_strsplit(a->rc->str, "\n", -1);
    GPtrArray *f = g_ptr_array_new();
    for (int i = 0; sys[i]; i++) if (sys[i][0]) g_ptr_array_add(f, sys[i]);
    char *c = g_build_filename(dir_datos(), "themes", "classic.gtkrc", NULL);
    if (a->aj.clasico) g_ptr_array_add(f, c);
    g_ptr_array_add(f, NULL);
    gtk_rc_set_default_files((char **)f->pdata);
    gtk_rc_reparse_all_for_settings(gtk_settings_get_default(), TRUE);
    gtk_rc_reset_styles(gtk_settings_get_default());
    g_ptr_array_free(f, TRUE);
    g_strfreev(sys);
    g_free(c);
    if (a->barra) sculptor_toolbar_apply(a->barra, 0);
    if (a->win) gtk_widget_queue_draw(a->win);
    clima_redibujar();
    mapadx_redibujar();
    antenas_redibujar();
}

/* ---- la estación y sus planes ---- */

static void cargar_carril(App *a, int c, const char *codigo)
{
    Carril *k = &a->carril[c];
    if (k->hay == 1) plan_liberar(&k->plan);
    memset(k, 0, sizeof *k);
    if (!codigo) return;
    char *incluidos = g_build_filename(dir_datos(), "bandas", NULL);
    const char *propios[] = { dir_planes(), NULL }, *otros[] = { incluidos, NULL };
    g_strlcpy(k->codigo, codigo, sizeof k->codigo);
    k->hay = plan_buscar(propios, codigo, &k->plan, k->err, sizeof k->err);
    k->propio = k->hay != 0;
    if (!k->hay) k->hay = plan_buscar(otros, codigo, &k->plan, k->err, sizeof k->err);
    g_free(incluidos);
}

static void agregar_bandas(App *a, int c, const char *titulo)
{
    const Plan *p = &a->carril[c].plan;
    const Estacion *e = ajustes_estacion(&a->aj);
    GtkTreeIter g, it;
    gtk_tree_store_append(a->bandas, &g, NULL);
    gtk_tree_store_set(a->bandas, &g, B_TEXTO, titulo, B_LIMITES, "", B_NEGRITA, PANGO_WEIGHT_BOLD, -1);
    for (int i = 0; i < p->n; i++) {
        const Fila *f = &p->filas[i];
        if (f->es_tramo) continue;
        char d[40], h[40], *lim;
        if (f->hasta < 30000000) escribir_khz(f->desde, d, sizeof d); else texto_frecuencia(f->desde, d, sizeof d);
        texto_frecuencia(f->hasta, h, sizeof h);
        char *u = strrchr(d, ' '), *v = strrchr(h, ' ');
        if (u && !strcmp(u, v)) *u = 0;                       /* la unidad, una sola vez */
        lim = g_strdup_printf("%s – %s", d, h);
        int no = c == CARRIL_PAIS && e && e->aficionado && *e->categoria && plan_potencia(p, (f->desde + f->hasta) / 2, e->categoria).watts == 0;
        char *t = no ? g_markup_printf_escaped("%s  <small><i>%s</i></small>", texto_banda(f->banda), _("solo oír"))
                     : g_markup_escape_text(texto_banda(f->banda), -1);
        gtk_tree_store_append(a->bandas, &it, &g);
        gtk_tree_store_set(a->bandas, &it, B_TEXTO, t, B_LIMITES, lim, B_DESDE, (gint64)f->desde, B_HASTA, (gint64)f->hasta, B_NEGRITA, PANGO_WEIGHT_NORMAL, -1);
        g_free(t);
        g_free(lim);
    }
}

static void llenar_resumen(App *a)
{
    const Estacion *e = ajustes_estacion(&a->aj);
    if (!e) {
        gtk_label_set_text(GTK_LABEL(a->resumen), _("Todavía no hay ninguna."));
        return;
    }
    const Pais *p = pais_buscar(e->pais);
    GString *s = g_string_new(NULL);
    char loc[12];
    char *t = g_markup_printf_escaped("%s\n%s", p ? pais_nombre(p, i18n_lang()) : _("Sin país"), e->aficionado ? _("Radioaficionado") : _("Radioescucha"));
    g_string_append(s, t);
    g_free(t);
    if (e->aficionado && (*e->indicativo || *e->categoria)) {
        t = g_markup_printf_escaped("\n<b>%s</b>%s%s", e->indicativo, *e->indicativo && *e->categoria ? " · " : "", e->categoria);
        g_string_append(s, t);
        g_free(t);
    }
    if (isfinite(e->lat) && isfinite(e->lon))
        g_string_append_printf(s, "\n%.3f°, %.3f°\n%s", e->lat, e->lon, coord_a_locator(e->lat, e->lon, 6, loc, sizeof loc));
    if (p) { g_string_append_c(s, '\n'); g_string_append_printf(s, _("Región %d de la UIT"), p->region); }
    gtk_label_set_markup(GTK_LABEL(a->resumen), s->str);
    g_string_free(s, TRUE);
}

void app_estacion_cambio(App *a)
{
    const Estacion *e = ajustes_estacion(&a->aj);
    const Pais *p = e ? pais_buscar(e->pais) : NULL;
    char uit[16], iaru[16];
    if (p) { g_snprintf(uit, sizeof uit, "UIT-R%d", p->region); g_snprintf(iaru, sizeof iaru, "IARU-R%d", p->region); }
    cargar_carril(a, CARRIL_UIT, p ? uit : NULL);
    cargar_carril(a, CARRIL_IARU, p ? iaru : NULL);
    cargar_carril(a, CARRIL_PAIS, p ? p->codigo : NULL);

    a->llenando = 1;
    gtk_list_store_clear(GTK_LIST_STORE(gtk_combo_box_get_model(GTK_COMBO_BOX(a->combo))));
    for (guint i = 0; i < a->aj.estaciones->len; i++)
        gtk_combo_box_append_text(GTK_COMBO_BOX(a->combo), g_array_index(a->aj.estaciones, Estacion, i).nombre);
    gtk_combo_box_set_active(GTK_COMBO_BOX(a->combo), a->aj.actual);
    gtk_tree_store_clear(a->bandas);
    int c = a->carril[CARRIL_PAIS].hay == 1 ? CARRIL_PAIS : CARRIL_IARU;
    if (a->carril[c].hay == 1) agregar_bandas(a, c, c == CARRIL_PAIS ? _("Aficionados") : _("Aficionados (IARU)"));
    if (a->carril[CARRIL_UIT].hay == 1) agregar_bandas(a, CARRIL_UIT, _("Radiodifusión"));
    gtk_tree_view_expand_all(GTK_TREE_VIEW(a->lista));
    a->llenando = 0;

    llenar_resumen(a);
    gtk_widget_set_sensitive(a->b_editar, e != NULL);
    gtk_widget_set_sensitive(a->b_quitar, e != NULL);
    gtk_action_set_sensitive(gtk_action_group_get_action(a->acciones, "Editar"), e != NULL);
    gtk_action_set_sensitive(gtk_action_group_get_action(a->acciones, "Copiar"), a->carril[CARRIL_PAIS].hay == 1);
    gtk_action_set_sensitive(gtk_action_group_get_action(a->acciones, "QuitarPlan"), a->carril[CARRIL_PAIS].propio);
    app_elegir(a, a->cursor);
    clima_redibujar();
    contactos_estacion_cambio();
    mapadx_redibujar();
    ondacorta_estacion_cambio();
    escuchas_estacion_cambio();
    meteoros_estacion_cambio();
    if (a->carril[CARRIL_PAIS].hay < 0) app_estado(a, "%s", a->carril[CARRIL_PAIS].err);
}

void app_elegir(App *a, Hz f)
{
    char t[40];
    a->cursor = f;
    if (!f) return;
    char *m = vista_ficha(a, f), *todo = g_strdup_printf("<big><b>%s</b></big>\n\n%s", texto_frecuencia(f, t, sizeof t), m);
    gtk_label_set_markup(GTK_LABEL(a->ficha), todo);
    gtk_entry_set_text(GTK_ENTRY(a->entrada), t);
    g_free(m);
    g_free(todo);
    gtk_widget_queue_draw(a->area);
}

/* ---- las pestañas ---- */

/* Cada pestaña muestra lo suyo a la izquierda y en la barra. */
static void al_pasar(GtkNotebook *n, gpointer hoja, guint k, App *a)
{
    static const char *const DE_BANDAS[] = { "Mas", "Menos", "Todo", "Espectro" };
    for (guint i = 0; i < G_N_ELEMENTS(DE_BANDAS); i++) {
        GtkAction *x = gtk_action_group_get_action(a->acciones, DE_BANDAS[i]);
        int va = k == PAG_BANDAS || (k == PAG_DX && i < 2);
        gtk_action_set_sensitive(x, va);         /* sin esconderlos: la barra cambiaría de alto, y todo saltaría */
    }
    gtk_action_set_sensitive(gtk_action_group_get_action(a->acciones, "GuardarFicha"), k == PAG_CONTACTOS);
    if (k == PAG_BANDAS) gtk_widget_show(a->lista_caja); else gtk_widget_hide(a->lista_caja);
    if (k == PAG_CONTACTOS) gtk_widget_show(a->fichas); else gtk_widget_hide(a->fichas);
    if (k == PAG_NOTICIAS) gtk_widget_show(a->fuentes); else gtk_widget_hide(a->fuentes);
    if (k == PAG_EMISORAS) { gtk_widget_show(a->buscador); ondacorta_al_ver(); } else gtk_widget_hide(a->buscador);
    if (k == PAG_ESCUCHAS) { gtk_widget_show(a->tarjetas); escuchas_al_ver(); } else gtk_widget_hide(a->tarjetas);
    if (k == PAG_EVENTOS) eventos_al_ver();
    if (k == PAG_METEOROS) { gtk_widget_show(a->conteos); meteoros_al_ver(); } else gtk_widget_hide(a->conteos);
    app_estado(a, " ");                          /* lo de la pestaña anterior ya no va */
}

static void ir_a(App *a, int k) { gtk_notebook_set_current_page(GTK_NOTEBOOK(a->paginas), k); }
static void ac_p_bandas(GtkAction *x, App *a) { ir_a(a, PAG_BANDAS); }
static void ac_p_contactos(GtkAction *x, App *a) { ir_a(a, PAG_CONTACTOS); }
static void ac_contacto(GtkAction *x, App *a) { ir_a(a, PAG_CONTACTOS); contactos_nuevo(a); }
static void ac_guardar_ficha(GtkAction *x, App *a) { contactos_guardar(); }
static void ac_importar(GtkAction *x, App *a) { ir_a(a, PAG_CONTACTOS); contactos_importar(a); }
static void ac_exportar(GtkAction *x, App *a) { contactos_exportar(a); }
static void ac_p_dx(GtkAction *x, App *a) { ir_a(a, PAG_DX); }
static void ac_p_antenas(GtkAction *x, App *a) { ir_a(a, PAG_ANTENAS); }
static void ac_p_solar(GtkAction *x, App *a) { ir_a(a, PAG_SOLAR); }
static void ac_p_geo(GtkAction *x, App *a) { ir_a(a, PAG_GEO); }
static void ac_p_iono(GtkAction *x, App *a) { ir_a(a, PAG_IONO); }
static void ac_p_emisoras(GtkAction *x, App *a) { ir_a(a, PAG_EMISORAS); }
static void ac_p_escuchas(GtkAction *x, App *a) { ir_a(a, PAG_ESCUCHAS); }
static void ac_p_eventos(GtkAction *x, App *a) { ir_a(a, PAG_EVENTOS); }
static void ac_p_meteoros(GtkAction *x, App *a) { ir_a(a, PAG_METEOROS); }
static void ac_p_noticias(GtkAction *x, App *a) { ir_a(a, PAG_NOTICIAS); }
/* Lo de la pestaña que se está viendo. */
static void ac_actualizar(GtkAction *x, App *a)
{
    int k = gtk_notebook_get_current_page(GTK_NOTEBOOK(a->paginas));
    if (k == PAG_NOTICIAS) noticias_actualizar(); else if (k == PAG_EMISORAS) ondacorta_actualizar(); else clima_actualizar();
}

/* ---- acciones ---- */

static void ver_todo(App *a) { vista_mostrar(a, 135000, 30000000); }
static void ac_todo(GtkAction *x, App *a) { ver_todo(a); }
static void ac_espectro(GtkAction *x, App *a) { vista_mostrar(a, 100000, 100000000000LL); }
static void acercar(App *a, double f) { if (gtk_notebook_get_current_page(GTK_NOTEBOOK(a->paginas)) == PAG_DX) mapadx_zoom(f); else vista_zoom(a, f, 0.5); }
static void ac_mas(GtkAction *x, App *a) { acercar(a, 0.7); }
static void ac_menos(GtkAction *x, App *a) { acercar(a, 1.43); }
static void ac_nueva(GtkAction *x, App *a) { if (dialogo_estacion(a, -1)) app_estacion_cambio(a); }
static void ac_editar(GtkAction *x, App *a) { if (a->aj.actual >= 0 && dialogo_estacion(a, a->aj.actual)) app_estacion_cambio(a); }
static void ac_cargar(GtkAction *x, App *a) { dialogo_cargar_plan(a); }
static void ac_copiar(GtkAction *x, App *a) { dialogo_copiar_plan(a); }
static void ac_quitar_plan(GtkAction *x, App *a) { dialogo_quitar_plan(a); }
static void ac_pref(GtkAction *x, App *a) { dialogo_preferencias(a); aplicar_tema(a); }
static void ac_teclas(GtkAction *x, App *a) { dialogo_teclas(a); }
static void ac_acerca(GtkAction *x, App *a) { dialogo_acerca(a); }
static void ac_salir(GtkAction *x, App *a) { escuchas_terminar(); if (contactos_puede_salir()) { meteoros_terminar(); gtk_main_quit(); } }
static gboolean al_cerrar(GtkWidget *w, GdkEvent *e, App *a) { escuchas_terminar(); if (!contactos_puede_salir()) return TRUE; meteoros_terminar(); return FALSE; }
static void ac_ir(GtkAction *x, App *a) { ir_a(a, PAG_BANDAS); gtk_widget_grab_focus(a->entrada); }

static void ac_completa(GtkToggleAction *x, App *a)
{
    if (gtk_toggle_action_get_active(x)) gtk_window_fullscreen(GTK_WINDOW(a->win)); else gtk_window_unfullscreen(GTK_WINDOW(a->win));
}

static void al_quitar(GtkButton *b, App *a)
{
    const Estacion *e = ajustes_estacion(&a->aj);
    if (!e) return;
    GtkWidget *d = gtk_message_dialog_new(GTK_WINDOW(a->win), GTK_DIALOG_MODAL, GTK_MESSAGE_QUESTION, GTK_BUTTONS_NONE, _("¿Quitar la estación «%s»?"), e->nombre);
    gtk_dialog_add_buttons(GTK_DIALOG(d), GTK_STOCK_CANCEL, GTK_RESPONSE_CANCEL, GTK_STOCK_REMOVE, GTK_RESPONSE_OK, NULL);
    int r = gtk_dialog_run(GTK_DIALOG(d));
    gtk_widget_destroy(d);
    if (r != GTK_RESPONSE_OK) return;
    g_array_remove_index(a->aj.estaciones, (guint)a->aj.actual);
    if (a->aj.actual >= (int)a->aj.estaciones->len) a->aj.actual = (int)a->aj.estaciones->len - 1;
    ajustes_guardar(&a->aj);
    app_estacion_cambio(a);
}

static void al_nueva(GtkButton *b, App *a) { ac_nueva(NULL, a); }
static void al_editar(GtkButton *b, App *a) { ac_editar(NULL, a); }

static void al_cambiar(GtkComboBox *c, App *a)
{
    int k = gtk_combo_box_get_active(c);
    if (a->llenando || k < 0 || k == a->aj.actual) return;
    a->aj.actual = k;
    ajustes_guardar(&a->aj);
    app_estacion_cambio(a);
}

static void al_banda(GtkTreeSelection *s, App *a)
{
    GtkTreeIter it;
    GtkTreeModel *m;
    gint64 d, h;
    if (a->llenando || !gtk_tree_selection_get_selected(s, &m, &it)) return;
    gtk_tree_model_get(m, &it, B_DESDE, &d, B_HASTA, &h, -1);
    if (!h) return;
    vista_mostrar(a, d, h);
    if (a->cursor < d || a->cursor > h) app_elegir(a, d);
}

static void al_ir(GtkEntry *e, App *a)
{
    Hz f = leer_frecuencia(gtk_entry_get_text(e));
    if (f < 100000 || f > 100000000000LL) {
        app_estado(a, _("No entiendo esa frecuencia. Por ejemplo: 7150, 14.2 MHz, 10.1 GHz (de 100 kHz a 100 GHz)"));
        gdk_beep();
        return;
    }
    app_estado(a, " ");
    app_elegir(a, f);
    double l = log((double)f), margen = (a->v1 - a->v0) * 0.02;
    if (l < a->v0 + margen || l > a->v1 - margen) {           /* no se ve: se lleva la vista a su banda */
        const Fila *b = NULL;
        for (int c = N_CARRILES - 1; c >= 0 && !b; c--) if (a->carril[c].hay == 1) b = plan_banda(&a->carril[c].plan, f);
        if (b) vista_mostrar(a, b->desde, b->hasta); else vista_mostrar(a, f - f / 20, f + f / 20);
    }
    gtk_widget_grab_focus(a->area);
}

/* Las teclas de una letra no actúan mientras se escribe. */
static gboolean al_teclear(GtkWidget *w, GdkEventKey *e, App *a)
{
    GtkWidget *foco = gtk_window_get_focus(GTK_WINDOW(w));
    if (e->state & (GDK_CONTROL_MASK | GDK_MOD1_MASK)) return FALSE;
    if (foco && (GTK_IS_ENTRY(foco) || GTK_IS_TEXT_VIEW(foco))) {
        if (e->keyval == GDK_Escape) { gtk_window_set_focus(GTK_WINDOW(w), NULL); return TRUE; }
        return FALSE;
    }
    static const struct { guint k; const char *ac; } K[] = { { '1', "PEscuchas" }, { '2', "PEmisoras" }, { '3', "PBandas" }, { '4', "PContactos" }, { '5', "PDx" }, { '6', "PSolar" }, { '7', "PGeo" }, { '8', "PIono" }, { '9', "PAntenas" }, { '0', "PNoticias" }, { 'v', "PEventos" }, { 'm', "PMeteoros" }, { 'c', "Contacto" }, { 'r', "Actualizar" }, { 'g', "Ir" }, { 'e', "Editar" }, { 'n', "Nueva" }, { 't', "Todo" },
        { '+', "Mas" }, { '=', "Mas" }, { GDK_KP_Add, "Mas" }, { '-', "Menos" }, { GDK_KP_Subtract, "Menos" } };
    guint k = gdk_keyval_to_lower(e->keyval);
    if (meteoros_tecla(k)) return TRUE;
    for (guint i = 0; i < G_N_ELEMENTS(K); i++)
        if (K[i].k == k) { gtk_action_activate(gtk_action_group_get_action(a->acciones, K[i].ac)); return TRUE; }
    return FALSE;
}

/* ---- armar la ventana ---- */

static const char UI[] =
    "<ui><menubar name='M'>"
    "<menu action='MArchivo'><menuitem action='Cargar'/><menuitem action='Copiar'/><menuitem action='QuitarPlan'/><separator/><menuitem action='Contacto'/><menuitem action='GuardarFicha'/><menuitem action='Importar'/><menuitem action='Exportar'/><separator/><menuitem action='Salir'/></menu>"
    "<menu action='MEstacion'><menuitem action='Nueva'/><menuitem action='Editar'/></menu>"
    "<menu action='MVer'><menuitem action='PEscuchas'/><menuitem action='PEmisoras'/><menuitem action='PBandas'/><menuitem action='PContactos'/><menuitem action='PDx'/><menuitem action='PSolar'/><menuitem action='PGeo'/><menuitem action='PIono'/><menuitem action='PAntenas'/><menuitem action='PNoticias'/><menuitem action='PEventos'/><menuitem action='PMeteoros'/><separator/><menuitem action='Actualizar'/><separator/><menuitem action='Ir'/><separator/><menuitem action='Mas'/><menuitem action='Menos'/><menuitem action='Todo'/><menuitem action='Espectro'/>"
    "<separator/><menuitem action='Completa'/></menu>"
    "<menu action='MPref'><menuitem action='Pref'/></menu>"
    "<menu action='MAyuda'><menuitem action='Teclas'/><menuitem action='Acerca'/></menu></menubar>"
    "<toolbar name='T'><toolitem action='Editar'/><toolitem action='Cargar'/><separator/><toolitem action='Mas'/><toolitem action='Menos'/>"
    "<toolitem action='Todo'/></toolbar></ui>";

static GtkWidget *rotulo(int ancho)
{
    GtkWidget *l = gtk_label_new(NULL);
    gtk_misc_set_alignment(GTK_MISC(l), 0, 0);
    gtk_label_set_line_wrap(GTK_LABEL(l), TRUE);
    gtk_label_set_selectable(GTK_LABEL(l), FALSE);
    gtk_widget_set_size_request(l, ancho, -1);
    return l;
}

static GtkWidget *boton(App *a, const char *t, GCallback cb)
{
    GtkWidget *b = gtk_button_new_with_mnemonic(t);
    g_signal_connect(b, "clicked", cb, a);
    return b;
}

static GtkWidget *con_barras(GtkWidget *w, int con_puerto)
{
    GtkWidget *s = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(s), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    if (con_puerto) {
        gtk_scrolled_window_add_with_viewport(GTK_SCROLLED_WINDOW(s), w);
        gtk_viewport_set_shadow_type(GTK_VIEWPORT(gtk_bin_get_child(GTK_BIN(s))), GTK_SHADOW_NONE);
    } else {
        gtk_scrolled_window_set_shadow_type(GTK_SCROLLED_WINDOW(s), GTK_SHADOW_IN);
        gtk_container_add(GTK_CONTAINER(s), w);
    }
    return s;
}

static GtkWidget *armar_izquierda(App *a)
{
    GtkWidget *v = gtk_vbox_new(FALSE, 6), *f = gtk_frame_new(_("Mi estación")), *vf = gtk_vbox_new(FALSE, 5), *h = gtk_hbox_new(TRUE, 4);
    gtk_container_set_border_width(GTK_CONTAINER(v), 4);
    gtk_container_set_border_width(GTK_CONTAINER(vf), 6);
    a->combo = gtk_combo_box_new_text();
    g_signal_connect(a->combo, "changed", G_CALLBACK(al_cambiar), a);
    a->resumen = rotulo(210);
    a->b_editar = boton(a, _("E_ditar…"), G_CALLBACK(al_editar));
    a->b_quitar = boton(a, _("_Quitar…"), G_CALLBACK(al_quitar));
    gtk_box_pack_start(GTK_BOX(h), boton(a, _("_Nueva…"), G_CALLBACK(al_nueva)), TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(h), a->b_editar, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(h), a->b_quitar, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(vf), a->combo, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vf), a->resumen, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vf), h, FALSE, FALSE, 0);
    gtk_container_add(GTK_CONTAINER(f), vf);
    gtk_box_pack_start(GTK_BOX(v), f, FALSE, FALSE, 0);

    a->bandas = gtk_tree_store_new(B_COLUMNAS, G_TYPE_STRING, G_TYPE_STRING, G_TYPE_INT64, G_TYPE_INT64, G_TYPE_INT);
    a->lista = gtk_tree_view_new_with_model(GTK_TREE_MODEL(a->bandas));
    gtk_tree_view_set_headers_visible(GTK_TREE_VIEW(a->lista), FALSE);
    gtk_tree_view_set_enable_search(GTK_TREE_VIEW(a->lista), FALSE);
    for (int k = 0; k < 2; k++) {
        GtkCellRenderer *r = gtk_cell_renderer_text_new();
        g_object_set(r, "scale", k ? 0.92 : 1.0, "ypad", 1, NULL);
        GtkTreeViewColumn *col = gtk_tree_view_column_new_with_attributes("", r, k ? "text" : "markup", k ? B_LIMITES : B_TEXTO, NULL);
        if (!k) gtk_tree_view_column_add_attribute(col, r, "weight", B_NEGRITA);
        gtk_tree_view_append_column(GTK_TREE_VIEW(a->lista), col);
    }
    g_signal_connect(gtk_tree_view_get_selection(GTK_TREE_VIEW(a->lista)), "changed", G_CALLBACK(al_banda), a);
    a->lista_caja = con_barras(a->lista, 0);
    gtk_box_pack_start(GTK_BOX(v), a->lista_caja, TRUE, TRUE, 0);
    a->fichas = contactos_lista(a);
    gtk_widget_show_all(a->fichas);
    gtk_widget_hide(a->fichas);
    gtk_widget_set_no_show_all(a->fichas, TRUE);
    gtk_box_pack_start(GTK_BOX(v), a->fichas, TRUE, TRUE, 0);
    a->fuentes = noticias_fuentes(a);
    gtk_widget_show_all(a->fuentes);
    gtk_widget_hide(a->fuentes);
    gtk_widget_set_no_show_all(a->fuentes, TRUE);
    gtk_box_pack_start(GTK_BOX(v), a->fuentes, TRUE, TRUE, 0);
    a->buscador = ondacorta_buscador(a);
    gtk_widget_show_all(a->buscador);
    gtk_widget_hide(a->buscador);
    gtk_widget_set_no_show_all(a->buscador, TRUE);
    gtk_box_pack_start(GTK_BOX(v), a->buscador, TRUE, TRUE, 0);
    gtk_widget_show_all(a->lista_caja);
    gtk_widget_hide(a->lista_caja);
    gtk_widget_set_no_show_all(a->lista_caja, TRUE);
    a->tarjetas = escuchas_lista(a);
    gtk_widget_show_all(a->tarjetas);
    gtk_widget_hide(a->tarjetas);
    gtk_widget_set_no_show_all(a->tarjetas, TRUE);
    gtk_box_pack_start(GTK_BOX(v), a->tarjetas, TRUE, TRUE, 0);
    a->conteos = meteoros_tarjetas(a);
    gtk_widget_show_all(a->conteos);
    gtk_widget_hide(a->conteos);
    gtk_widget_set_no_show_all(a->conteos, TRUE);
    gtk_box_pack_start(GTK_BOX(v), a->conteos, TRUE, TRUE, 0);
    gtk_widget_set_size_request(v, 335, -1);
    return v;
}

static GtkWidget *armar_derecha(App *a)
{
    GtkWidget *v = gtk_vbox_new(FALSE, 6), *h = gtk_hbox_new(FALSE, 6), *l = gtk_label_new_with_mnemonic(_("_Frecuencia:"));
    gtk_container_set_border_width(GTK_CONTAINER(v), 6);
    a->entrada = gtk_entry_new();
    gtk_entry_set_width_chars(GTK_ENTRY(a->entrada), 14);
    gtk_widget_set_tooltip_text(a->entrada, _("En kHz, o con su unidad: 7150, 14.2 MHz, 10.1 GHz. Enter la busca (G)"));
    gtk_label_set_mnemonic_widget(GTK_LABEL(l), a->entrada);
    g_signal_connect(a->entrada, "activate", G_CALLBACK(al_ir), a);
    gtk_box_pack_start(GTK_BOX(h), l, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(h), a->entrada, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(v), h, FALSE, FALSE, 0);
    a->ficha = rotulo(232);
    gtk_box_pack_start(GTK_BOX(v), con_barras(a->ficha, 1), TRUE, TRUE, 0);
    GtkWidget *aviso = rotulo(232);
    char *m = g_markup_printf_escaped("<small><i>%s</i></small>", _("Orientativo. Antes de transmitir, consultá la norma de tu país."));
    gtk_label_set_markup(GTK_LABEL(aviso), m);
    g_free(m);
    gtk_box_pack_start(GTK_BOX(v), aviso, FALSE, FALSE, 0);
    gtk_widget_set_size_request(v, 262, -1);
    return v;
}

static void armar(App *a)
{
    const GtkActionEntry E[] = {
        { "MArchivo", NULL, N_("_Archivo"), NULL, NULL, NULL }, { "MEstacion", NULL, N_("_Estación"), NULL, NULL, NULL }, { "MVer", NULL, N_("_Ver"), NULL, NULL, NULL },
        { "MPref", NULL, N_("_Preferencias"), NULL, NULL, NULL }, { "MAyuda", NULL, N_("A_yuda"), NULL, NULL, NULL },
        { "Cargar", "io-plan", N_("_Cargar un plan de banda…"), "<control>O", N_("Cargar un plan de banda (Ctrl+O)"), G_CALLBACK(ac_cargar) },
        { "Copiar", GTK_STOCK_SAVE_AS, N_("_Guardar una copia del plan de mi país…"), "", N_("Para corregirlo o compartirlo"), G_CALLBACK(ac_copiar) },
        { "QuitarPlan", GTK_STOCK_REMOVE, N_("_Quitar mi plan de banda…"), "", N_("Volver al que trae el programa, si lo hay"), G_CALLBACK(ac_quitar_plan) },
        { "Salir", GTK_STOCK_QUIT, N_("_Salir"), "<control>Q", NULL, G_CALLBACK(ac_salir) },
        { "Nueva", GTK_STOCK_ADD, N_("_Nueva estación…"), NULL, N_("Agregar una estación (N)"), G_CALLBACK(ac_nueva) },
        { "Editar", "io-estacion", N_("_Editar mi estación…"), NULL, N_("Editar mi estación (E)"), G_CALLBACK(ac_editar) },
        { "PBandas", NULL, N_("_Bandas"), NULL, N_("Los planes de banda (3)"), G_CALLBACK(ac_p_bandas) },
        { "PContactos", NULL, N_("Con_tactos"), NULL, N_("Mis contactos y escuchas (4)"), G_CALLBACK(ac_p_contactos) },
        { "Contacto", GTK_STOCK_ADD, N_("_Ficha de contacto nueva"), "", N_("Anotar un contacto o una escucha (C)"), G_CALLBACK(ac_contacto) },
        { "GuardarFicha", GTK_STOCK_SAVE, N_("G_uardar la ficha"), "<control>S", N_("Guardar la ficha (Ctrl+S)"), G_CALLBACK(ac_guardar_ficha) },
        { "Importar", NULL, N_("_Importar contactos (ADIF)…"), NULL, NULL, G_CALLBACK(ac_importar) },
        { "Exportar", NULL, N_("_Exportar contactos (ADIF)…"), NULL, NULL, G_CALLBACK(ac_exportar) },
        { "PDx", NULL, N_("Mapa _DX"), NULL, N_("El mundo desde tu estación (5)"), G_CALLBACK(ac_p_dx) },
        { "PEmisoras", NULL, N_("Onda _corta"), NULL, N_("Qué emisoras están al aire (2)"), G_CALLBACK(ac_p_emisoras) },
        { "PEscuchas", NULL, N_("M_is estaciones"), NULL, N_("Las emisoras que sigo, y cómo las oí (1)"), G_CALLBACK(ac_p_escuchas) },
        { "PSolar", NULL, N_("Actividad _solar"), NULL, N_("La actividad solar (6)"), G_CALLBACK(ac_p_solar) },
        { "PGeo", NULL, N_("_Geomagnética"), NULL, N_("La actividad geomagnética (7)"), G_CALLBACK(ac_p_geo) },
        { "PIono", NULL, N_("_Ionosfera"), NULL, N_("La ionosfera (8)"), G_CALLBACK(ac_p_iono) },
        { "PAntenas", NULL, N_("A_ntenas"), NULL, N_("Medidas de antenas (9)"), G_CALLBACK(ac_p_antenas) },
        { "PNoticias", NULL, N_("N_oticias"), NULL, N_("Noticias de radio (0)"), G_CALLBACK(ac_p_noticias) },
        { "PEventos", NULL, N_("E_ventos"), NULL, N_("Concursos, el JOTA y otras fechas (V)"), G_CALLBACK(ac_p_eventos) },
        { "PMeteoros", NULL, N_("_Meteoros"), NULL, N_("Las lluvias de meteoros por radio (M)"), G_CALLBACK(ac_p_meteoros) },
        { "Actualizar", GTK_STOCK_REFRESH, N_("Act_ualizar"), NULL, N_("Bajar ahora lo de la pestaña: los horarios, las noticias o el clima espacial (R)"), G_CALLBACK(ac_actualizar) },
        { "Ir", GTK_STOCK_JUMP_TO, N_("_Ir a una frecuencia"), NULL, N_("Ir a una frecuencia (G)"), G_CALLBACK(ac_ir) },
        { "Mas", GTK_STOCK_ZOOM_IN, N_("_Acercar"), NULL, N_("Acercar (+)"), G_CALLBACK(ac_mas) },
        { "Menos", GTK_STOCK_ZOOM_OUT, N_("A_lejar"), NULL, N_("Alejar (-)"), G_CALLBACK(ac_menos) },
        { "Todo", "io-todo", N_("De onda _larga a onda corta"), NULL, N_("De onda larga a onda corta (T)"), G_CALLBACK(ac_todo) },
        { "Espectro", NULL, N_("_Todo, hasta las microondas"), NULL, NULL, G_CALLBACK(ac_espectro) },
        { "Pref", GTK_STOCK_PREFERENCES, N_("_Preferencias…"), "<control>P", NULL, G_CALLBACK(ac_pref) },
        { "Teclas", GTK_STOCK_HELP, N_("_Teclas"), "F1", NULL, G_CALLBACK(ac_teclas) },
        { "Acerca", GTK_STOCK_ABOUT, N_("_Acerca de Ionosphera"), NULL, NULL, G_CALLBACK(ac_acerca) } };
    const GtkToggleActionEntry G[] = {
        { "Completa", GTK_STOCK_FULLSCREEN, N_("Pantalla _completa"), "F11", NULL, G_CALLBACK(ac_completa), FALSE } };
    a->win = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(a->win), "Ionosphera");
    gtk_window_set_default_size(GTK_WINDOW(a->win), MIN(1264, gdk_screen_width() - 16), 680);
    g_signal_connect(a->win, "destroy", G_CALLBACK(gtk_main_quit), NULL);
    g_signal_connect(a->win, "delete-event", G_CALLBACK(al_cerrar), a);
    a->acciones = gtk_action_group_new("main");
    gtk_action_group_set_translation_domain(a->acciones, GETTEXT_PACKAGE);
    gtk_action_group_add_actions(a->acciones, E, G_N_ELEMENTS(E), a);
    gtk_action_group_add_toggle_actions(a->acciones, G, G_N_ELEMENTS(G), a);
    a->ui = gtk_ui_manager_new();
    gtk_ui_manager_insert_action_group(a->ui, a->acciones, 0);
    gtk_window_add_accel_group(GTK_WINDOW(a->win), gtk_ui_manager_get_accel_group(a->ui));
    GError *err = NULL;
    if (!gtk_ui_manager_add_ui_from_string(a->ui, UI, -1, &err)) g_error("%s", err->message);

    GtkWidget *v = gtk_vbox_new(FALSE, 0), *hp = gtk_hpaned_new(), *h = gtk_hbox_new(FALSE, 0), *nb = a->paginas = gtk_notebook_new();
    gtk_container_add(GTK_CONTAINER(a->win), v);
    gtk_box_pack_start(GTK_BOX(v), gtk_ui_manager_get_widget(a->ui, "/M"), FALSE, FALSE, 0);
    a->barra = gtk_ui_manager_get_widget(a->ui, "/T");
    gtk_box_pack_start(GTK_BOX(v), a->barra, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(v), hp, TRUE, TRUE, 0);
    gtk_paned_pack1(GTK_PANED(hp), armar_izquierda(a), FALSE, FALSE);
    gtk_paned_pack2(GTK_PANED(hp), nb, TRUE, FALSE);
    gtk_box_pack_start(GTK_BOX(h), vista_crear(a), TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(h), armar_derecha(a), FALSE, FALSE, 0);
    gtk_widget_show_all(h);                /* el cuaderno empieza en la primera página visible */
    a->estado = gtk_statusbar_new();
    gtk_notebook_append_page(GTK_NOTEBOOK(nb), escuchas_pagina(), gtk_label_new(_("Mis estaciones")));
    gtk_notebook_append_page(GTK_NOTEBOOK(nb), ondacorta_pagina(), gtk_label_new(_("Onda corta")));
    gtk_notebook_append_page(GTK_NOTEBOOK(nb), h, gtk_label_new(_("Bandas")));
    gtk_notebook_append_page(GTK_NOTEBOOK(nb), contactos_pagina(a), gtk_label_new(_("Contactos")));
    gtk_notebook_append_page(GTK_NOTEBOOK(nb), mapadx_crear(a), gtk_label_new(_("Mapa DX")));
    clima_empezar(a);
    gtk_notebook_append_page(GTK_NOTEBOOK(nb), clima_crear(CLIMA_SOLAR), gtk_label_new(_("Solar")));
    gtk_notebook_append_page(GTK_NOTEBOOK(nb), clima_crear(CLIMA_GEO), gtk_label_new(_("Geomagnética")));
    gtk_notebook_append_page(GTK_NOTEBOOK(nb), clima_crear(CLIMA_IONO), gtk_label_new(_("Ionosfera")));
    gtk_notebook_append_page(GTK_NOTEBOOK(nb), antenas_crear(a), gtk_label_new(_("Antenas")));
    gtk_notebook_append_page(GTK_NOTEBOOK(nb), noticias_pagina(), gtk_label_new(_("Noticias")));
    gtk_notebook_append_page(GTK_NOTEBOOK(nb), eventos_pagina(a), gtk_label_new(_("Eventos")));
    gtk_notebook_append_page(GTK_NOTEBOOK(nb), meteoros_pagina(), gtk_label_new(_("Meteoros")));
    gtk_notebook_set_scrollable(GTK_NOTEBOOK(nb), TRUE);      /* con letra grande u otro idioma pueden no entrar */
    g_signal_connect(nb, "switch-page", G_CALLBACK(al_pasar), a);
    al_pasar(GTK_NOTEBOOK(nb), NULL, 0, a);
    gtk_action_set_sensitive(gtk_action_group_get_action(a->acciones, "GuardarFicha"), FALSE);
    gtk_box_pack_start(GTK_BOX(v), a->estado, FALSE, FALSE, 0);
    g_signal_connect(a->win, "key-press-event", G_CALLBACK(al_teclear), a);
    sculptor_toolbar_apply(a->barra, 0);
}

/* La primera vez se pregunta dónde está la estación: sin eso no hay plan para mostrar. */
static gboolean al_empezar(gpointer d)
{
    App *a = d;
    if (a->aj.actual < 0) ac_nueva(NULL, a);
    return FALSE;
}

int main(int argc, char **argv)
{
    sas_args_utf8(&argc, &argv);
    sas_crash_handler("ionosphera");
    i18n_init(LOCALEDIR);
    if (argc > 1 && (!strcmp(argv[1], "--version") || !strcmp(argv[1], "--help"))) {
        sas_attach_console();
        if (!strcmp(argv[1], "--version")) printf("Ionosphera %s\n", IONO_VERSION);
        else printf("%s\n", _("uso: ionosphera [--version]\nEn la terminal, sin ventana: ionosphera-bandas"));
        return 0;
    }
    if (!gtk_init_check(&argc, &argv)) {
        fprintf(stderr, "%s\n", _("No hay pantalla para abrir la ventana. En la terminal: ionosphera-bandas"));
        return 1;
    }
    App *a = g_new0(App, 1);
    ajustes_leer(&a->aj);
    a->rc = g_string_new(NULL);
    for (char **f = gtk_rc_get_default_files(); f && *f; f++) g_string_append_printf(a->rc, "%s\n", *f);
    app_icon_init();
    iconos_registrar();
    aplicar_tema(a);
    const SplashText t = { "Ionosphera", IONO_LEMA, IONO_VERSION };
    if (a->aj.presentacion) splash_show(splash_png, sizeof splash_png, &t);
    splash_step(0.4, _("Armando la ventana…"));
    armar(a);
    ver_todo(a);
    splash_step(0.7, _("Leyendo los planes de banda…"));
    a->cursor = 7100000;
    app_estacion_cambio(a);
    gtk_widget_show_all(a->win);
    gtk_widget_grab_focus(a->area);
    splash_step(1, "");
    splash_close();
    if (a->carril[CARRIL_PAIS].hay >= 0) app_estado(a, _("Ionosphera %s — F1 muestra las teclas"), IONO_VERSION);
    g_idle_add(al_empezar, a);
    gtk_main();
    return 0;
}
