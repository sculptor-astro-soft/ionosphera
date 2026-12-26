/* Ionosphera — la pestaña «Eventos»: los concursos, el JOTA y otras fechas de la radio en los próximos doce meses.
 * Las fechas se calculan acá, sin conectarse (ver core/eventos.c).
 * Copyright (C) 2026 Santiago Roland, Sculptor Astro Soft. GPL v3 o posterior. */
#include "eventospag.h"
#include "i18n.h"
#include "noticiaspag.h"
#include "../core/eventos.h"

#include <math.h>
#include <time.h>
#include "../core/sas_compat.h"

#define DIAS 366
#define MAXIMO 120

enum { C_CUANDO, C_NOMBRE, C_ORGANIZA, C_MODOS, C_FALTA, C_CUAL, N_C };

static struct {
    App         *a;
    FechaEvento  v[MAXIMO];
    int          n, cual, llenando;
    time_t       dia;                       /* para rehacer la lista al cambiar la hora */
    GtkListStore *m;
    GtkWidget   *tipo, *lista, *ficha, *reglas;
} V = { .cual = -1 };

/* Los nombres que no son propios, para traducir. */
static const char *const TRADUCIR[] G_GNUC_UNUSED = {
    N_("Día Mundial de la Radio"), N_("Día Mundial del Radioaficionado"), N_("Fin de semana de los faros (ILLW)"), N_("JOTA-JOTI, los scouts en el aire"),
    N_("Onda corta: empieza la temporada A"), N_("Onda corta: empieza la temporada B"), N_("Solo con Estados Unidos y Canadá"), N_("Entre Europa y el resto del mundo") };

static const char *dia_corto(int k)
{
    static const char *const D[] = { N_("dom"), N_("lun"), N_("mar"), N_("mié"), N_("jue"), N_("vie"), N_("sáb") };
    return _(D[k]);
}

/* «sáb 2/1, 15:00», en la hora de la PC o en UTC. */
static char *fecha(double t, int utc, int hora)
{
    time_t x = (time_t)t;
    struct tm m;
    if (utc) gmtime_r(&x, &m); else localtime_r(&x, &m);
    char *d = g_strdup_printf("%s %d/%d", dia_corto(m.tm_wday), m.tm_mday, m.tm_mon + 1);
    if (!hora) return d;
    char *r = g_strdup_printf("%s, %02d:%02d", d, m.tm_hour, m.tm_min);
    g_free(d);
    return r;
}

/* Sin hora, las fechas son días del calendario: no se pasan a la hora local. */
static char *tramo(const FechaEvento *f, int utc)
{
    int h = f->e->con_hora;
    char *a = fecha(f->desde, utc || !h, h), *b = fecha(h ? f->hasta : f->hasta - 1, utc || !h, h);
    char *r = g_strcmp0(a, b) ? g_strdup_printf("%s – %s", a, b) : g_strdup(a);
    g_free(a);
    g_free(b);
    return r;
}

/* Días de calendario hasta que empieza. */
static int faltan(const FechaEvento *f, double t)
{
    time_t x = (time_t)t, y = (time_t)f->desde;
    struct tm a, b;
    localtime_r(&x, &a);
    if (f->e->con_hora) localtime_r(&y, &b); else gmtime_r(&y, &b);
    a.tm_hour = b.tm_hour = 12;
    a.tm_min = b.tm_min = a.tm_sec = b.tm_sec = 0;
    a.tm_isdst = b.tm_isdst = -1;
    return (int)floor((double)(mktime(&b) - mktime(&a)) / 86400 + 0.5);
}

static char *cuanto_falta(const FechaEvento *f)
{
    double t = (double)time(NULL);
    int d = faltan(f, t);
    if (f->e->con_hora ? f->desde <= t : d <= 0) return g_strdup(_("ahora"));
    if (d <= 0) return g_strdup(_("hoy"));
    return d == 1 ? g_strdup(_("mañana")) : g_strdup_printf(_("en %d días"), d);
}

static char *regla(const Evento *e)
{
    static const char *const CUAL[] = { N_("último"), "", N_("primer"), N_("segundo"), N_("tercer"), N_("cuarto") };
    static const char *const MES[] = { N_("enero"), N_("febrero"), N_("marzo"), N_("abril"), N_("mayo"), N_("junio"), N_("julio"), N_("agosto"), N_("setiembre"), N_("octubre"), N_("noviembre"), N_("diciembre") };
    const char *m = _(MES[e->mes - 1]);
    if (e->regla == REGLA_DIA) return g_strdup_printf(_("Todos los años, el %d de %s"), e->n, m);
    const char *c = _(CUAL[e->n + 1]);
    if (e->regla == REGLA_DOMINGO) return g_strdup_printf(_("Todos los años, el %s domingo de %s"), c, m);
    if (e->regla == REGLA_FIN_DE_SEMANA) return g_strdup_printf(_("Todos los años, el %s fin de semana de %s"), c, m);
    return g_strdup_printf(_("Todos los años, el %s fin de semana completo de %s"), c, m);
}

static void mostrar(void)
{
    gtk_widget_set_sensitive(V.reglas, V.cual >= 0);
    if (V.cual < 0) { gtk_label_set_text(GTK_LABEL(V.ficha), _("Elegí un evento de la lista.")); return; }
    const FechaEvento *f = &V.v[V.cual];
    const Evento *e = f->e;
    GString *g = g_string_new(NULL);
    char *t = g_markup_printf_escaped("<b>%s</b>", _(e->nombre)), *x;
    g_string_append(g, t);
    g_free(t);
#define R(...) do { t = g_markup_printf_escaped(__VA_ARGS__); g_string_append_c(g, '\n'); g_string_append(g, t); g_free(t); } while (0)
    R(_("Organiza: %s"), e->organiza);
    if (e->con_hora) {
        x = tramo(f, 0); R(_("Hora de esta PC: %s"), x); g_free(x);
        x = tramo(f, 1); R("UTC: %s", x); g_free(x);
    } else { x = tramo(f, 1); R("%s", x); g_free(x); }
    if (*e->modos || *e->bandas) R("%s%s%s", e->modos, *e->modos && *e->bandas ? ", " : "", e->bandas);
    if (*e->nota) R("%s", _(e->nota));
    x = regla(e); R("%s", x); g_free(x);
    if (e->no_el_1) R("%s", _("Nunca el 1: en ese caso, el siguiente"));
    if (f->a_confirmar) R("%s", _("A confirmar: el mes empieza en domingo, y el organizador no dice si ese fin de semana cuenta"));
#undef R
    gtk_label_set_markup(GTK_LABEL(V.ficha), g->str);
    g_string_free(g, TRUE);
}

static void llenar(void)
{
    const Evento *antes = V.cual >= 0 ? V.v[V.cual].e : NULL;
    double cuando = V.cual >= 0 ? V.v[V.cual].desde : 0;
    int tipo = gtk_combo_box_get_active(GTK_COMBO_BOX(V.tipo));
    V.n = eventos_proximos((double)time(NULL), DIAS, V.v, MAXIMO);
    V.cual = -1;
    V.llenando++;
    gtk_list_store_clear(V.m);
    for (int k = 0; k < V.n; k++) {
        const FechaEvento *f = &V.v[k];
        if (tipo == 1 && f->e->tipo != EV_CONCURSO) continue;
        if (tipo == 2 && f->e->tipo == EV_CONCURSO) continue;
        GtkTreeIter it;
        char *c = tramo(f, 0), *q = f->a_confirmar ? g_strconcat(c, " ?", NULL) : g_strdup(c), *x = cuanto_falta(f);
        gtk_list_store_insert_with_values(V.m, &it, -1, C_CUANDO, q, C_NOMBRE, _(f->e->nombre), C_ORGANIZA, f->e->organiza, C_MODOS, f->e->modos, C_FALTA, x, C_CUAL, k, -1);
        g_free(c);
        g_free(q);
        g_free(x);
        if (f->e != antes || f->desde != cuando) continue;
        V.cual = k;
        gtk_tree_selection_select_iter(gtk_tree_view_get_selection(GTK_TREE_VIEW(V.lista)), &it);
    }
    V.llenando--;
    mostrar();
}

void eventos_al_ver(void) { if (V.lista) llenar(); }

static gboolean cada_minuto(gpointer nada)
{
    time_t h = time(NULL) / 3600;
    if (h != V.dia && gtk_notebook_get_current_page(GTK_NOTEBOOK(V.a->paginas)) == PAG_EVENTOS) { V.dia = h; llenar(); }
    return TRUE;
}

static void al_filtrar(GtkComboBox *c, gpointer nada) { llenar(); }
static void al_elegir(GtkTreeSelection *s, gpointer nada)
{
    GtkTreeIter it;
    if (V.llenando) return;
    V.cual = -1;
    if (gtk_tree_selection_get_selected(s, NULL, &it)) gtk_tree_model_get(GTK_TREE_MODEL(V.m), &it, C_CUAL, &V.cual, -1);
    mostrar();
}
static void al_reglas(GtkWidget *w, gpointer nada) { if (V.cual >= 0) abrir_enlace(V.v[V.cual].e->url); }
static void al_activar(GtkTreeView *v, GtkTreePath *p, GtkTreeViewColumn *c, gpointer nada) { al_reglas(NULL, NULL); }

GtkWidget *eventos_pagina(App *a)
{
    static const struct { const char *t; int ancho; } COL[] = { { N_("Cuándo (hora de esta PC)"), 240 }, { N_("Evento"), 220 }, { N_("Organiza"), 104 }, { N_("Modos"), 64 }, { N_("Faltan"), 108 } };
    static const char *const TIPO[] = { N_("Todos"), N_("Concursos"), N_("Actividades y fechas") };
    GtkWidget *v = gtk_vbox_new(FALSE, 6), *h = gtk_hbox_new(FALSE, 8), *l = gtk_label_new_with_mnemonic(_("_Mostrar:")), *s = gtk_scrolled_window_new(NULL, NULL);
    V.a = a;
    gtk_container_set_border_width(GTK_CONTAINER(v), 8);
    V.tipo = gtk_combo_box_new_text();
    for (guint k = 0; k < G_N_ELEMENTS(TIPO); k++) gtk_combo_box_append_text(GTK_COMBO_BOX(V.tipo), _(TIPO[k]));
    gtk_combo_box_set_active(GTK_COMBO_BOX(V.tipo), 0);
    gtk_label_set_mnemonic_widget(GTK_LABEL(l), V.tipo);
    gtk_box_pack_start(GTK_BOX(h), l, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(h), V.tipo, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(v), h, FALSE, FALSE, 0);

    V.m = gtk_list_store_new(N_C, G_TYPE_STRING, G_TYPE_STRING, G_TYPE_STRING, G_TYPE_STRING, G_TYPE_STRING, G_TYPE_INT);
    V.lista = gtk_tree_view_new_with_model(GTK_TREE_MODEL(V.m));
    gtk_tree_view_set_rules_hint(GTK_TREE_VIEW(V.lista), TRUE);
    gtk_tree_view_set_search_column(GTK_TREE_VIEW(V.lista), C_NOMBRE);
    for (guint k = 0; k < G_N_ELEMENTS(COL); k++) {
        GtkCellRenderer *r = gtk_cell_renderer_text_new();
        g_object_set(r, "ellipsize", PANGO_ELLIPSIZE_END, NULL);
        GtkTreeViewColumn *c = gtk_tree_view_column_new_with_attributes(_(COL[k].t), r, "text", (int)k, NULL);
        gtk_tree_view_column_set_sizing(c, GTK_TREE_VIEW_COLUMN_FIXED);
        gtk_tree_view_column_set_fixed_width(c, COL[k].ancho);
        gtk_tree_view_column_set_resizable(c, TRUE);
        gtk_tree_view_column_set_expand(c, k == C_NOMBRE);
        gtk_tree_view_append_column(GTK_TREE_VIEW(V.lista), c);
    }
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(s), GTK_POLICY_AUTOMATIC, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_shadow_type(GTK_SCROLLED_WINDOW(s), GTK_SHADOW_IN);
    gtk_container_add(GTK_CONTAINER(s), V.lista);
    gtk_box_pack_start(GTK_BOX(v), s, TRUE, TRUE, 0);

    h = gtk_hbox_new(FALSE, 12);
    V.ficha = gtk_label_new("");
    gtk_misc_set_alignment(GTK_MISC(V.ficha), 0, 0);
    gtk_label_set_selectable(GTK_LABEL(V.ficha), TRUE);
    gtk_label_set_line_wrap(GTK_LABEL(V.ficha), TRUE);
    gtk_widget_set_can_focus(V.ficha, FALSE);
    gtk_widget_set_size_request(V.ficha, 560, 152);
    gtk_box_pack_start(GTK_BOX(h), V.ficha, TRUE, TRUE, 0);
    GtkWidget *b = gtk_vbox_new(FALSE, 0);
    V.reglas = gtk_button_new_with_label(_("Ver las reglas"));
    gtk_widget_set_tooltip_text(V.reglas, _("Abre la página del organizador en el navegador"));
    g_signal_connect(V.reglas, "clicked", G_CALLBACK(al_reglas), NULL);
    gtk_box_pack_start(GTK_BOX(b), V.reglas, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(h), b, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(v), h, FALSE, FALSE, 0);

    l = gtk_label_new(_("Fechas calculadas con la regla de cada organizador, leída el 26/12/2026. Antes de participar, mirá si cambió."));
    gtk_misc_set_alignment(GTK_MISC(l), 0, 0.5);
    gtk_label_set_ellipsize(GTK_LABEL(l), PANGO_ELLIPSIZE_END);
    gtk_box_pack_start(GTK_BOX(v), l, FALSE, FALSE, 0);

    g_signal_connect(V.tipo, "changed", G_CALLBACK(al_filtrar), NULL);
    g_signal_connect(V.lista, "row-activated", G_CALLBACK(al_activar), NULL);
    g_signal_connect(gtk_tree_view_get_selection(GTK_TREE_VIEW(V.lista)), "changed", G_CALLBACK(al_elegir), NULL);
    mostrar();
    g_timeout_add_seconds(60, cada_minuto, NULL);
    return v;
}
