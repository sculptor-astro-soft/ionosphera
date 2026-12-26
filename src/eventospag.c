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
    char         va[MAXIMO];                /* 1 si pasa el filtro */
    int          sobre;                     /* en el tablero, la que está bajo el puntero */
    GtkWidget   *tipo, *lista, *ficha, *reglas, *vistas, *tablero;
} V = { .cual = -1, .sobre = -1 };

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

static const char *const MES[] = { N_("enero"), N_("febrero"), N_("marzo"), N_("abril"), N_("mayo"), N_("junio"), N_("julio"), N_("agosto"), N_("setiembre"), N_("octubre"), N_("noviembre"), N_("diciembre") };

static char *regla(const Evento *e)
{
    static const char *const CUAL[] = { N_("último"), "", N_("primer"), N_("segundo"), N_("tercer"), N_("cuarto") };
    const char *m = _(MES[e->mes - 1]);
    if (e->regla == REGLA_DIA) return g_strdup_printf(_("Todos los años, el %d de %s"), e->n, m);
    const char *c = _(CUAL[e->n + 1]);
    if (e->regla == REGLA_DOMINGO) return g_strdup_printf(_("Todos los años, el %s domingo de %s"), c, m);
    if (e->regla == REGLA_FIN_DE_SEMANA) return g_strdup_printf(_("Todos los años, el %s fin de semana de %s"), c, m);
    return g_strdup_printf(_("Todos los años, el %s fin de semana completo de %s"), c, m);
}

static void mostrar(void)
{
    gtk_widget_queue_draw(V.tablero);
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

/* ---- el tablero: una columna por mes ---- */

#define COL_AN 176
#define TARJ_AL 60
#define CABEZA 26

static struct tm del_evento(const FechaEvento *f)
{
    time_t x = (time_t)f->desde;
    struct tm m;
    if (f->e->con_hora) localtime_r(&x, &m); else gmtime_r(&x, &m);
    return m;
}

/* Dónde va cada tarjeta. Devuelve el alto que hace falta; en `an`, el ancho. */
static int acomodar(int cual, GdkRectangle *r, int *an, char meses[][40], int *cuantas)
{
    int col = -1, fila = 0, mes = -1, alto = 0;
    for (int k = 0; k < V.n; k++) {
        if (!V.va[k]) continue;
        struct tm m = del_evento(&V.v[k]);
        int este = m.tm_year * 12 + m.tm_mon;
        if (este != mes) {
            mes = este; col++; fila = 0;
            if (meses && col < 14) g_snprintf(meses[col], 40, "%s %d", _(MES[m.tm_mon]), m.tm_year + 1900);
        }
        if (cuantas && col < 14) cuantas[col] = fila + 1;
        if (k == cual && r) { r->x = 4 + col * (COL_AN + 8); r->y = CABEZA + fila * (TARJ_AL + 6); r->width = COL_AN; r->height = TARJ_AL; }
        fila++;
        alto = MAX(alto, CABEZA + fila * (TARJ_AL + 6));
    }
    if (an) *an = 4 + (col + 1) * (COL_AN + 8);
    return alto;
}

static void renglon(cairo_t *cr, double x, double y, int an, const char *formato, const char *t)
{
    PangoLayout *l = gtk_widget_create_pango_layout(V.tablero, NULL);
    char *s = g_markup_printf_escaped(formato, t);
    pango_layout_set_markup(l, s, -1);
    pango_layout_set_width(l, an * PANGO_SCALE);
    pango_layout_set_ellipsize(l, PANGO_ELLIPSIZE_END);
    cairo_move_to(cr, x, y);
    pango_cairo_show_layout(cr, l);
    cairo_new_path(cr);
    g_object_unref(l);
    g_free(s);
}

/* Los colores de los tableros de Ephemerides: relleno, borde y letra. */
static const double TINTA[4][3][3] = {
    { { .882, .961, .933 }, { .114, .620, .459 }, { .031, .314, .255 } },       /* concurso */
    { { .980, .933, .855 }, { .729, .459, .090 }, { .388, .220, .024 } },       /* actividad */
    { { .933, .929, .996 }, { .498, .467, .867 }, { .235, .204, .537 } },       /* día */
    { { .945, .937, .910 }, { .533, .529, .502 }, { .267, .267, .255 } } };     /* temporada */

static gboolean al_dibujar(GtkWidget *w, GdkEventExpose *ev, gpointer nada)
{
    cairo_t *cr = gdk_cairo_create(w->window);
    char meses[14][40] = { "" };
    int cuantas[14] = { 0 };
    gdk_cairo_region(cr, ev->region);
    cairo_clip(cr);
    gdk_cairo_set_source_color(cr, &w->style->base[GTK_STATE_NORMAL]);
    cairo_paint(cr);
    acomodar(-1, NULL, NULL, meses, cuantas);
    for (int c = 0; c < 14 && *meses[c]; c++) {
        gdk_cairo_set_source_color(cr, &w->style->text[GTK_STATE_NORMAL]);
        renglon(cr, 8 + c * (COL_AN + 8), 4, COL_AN - 8, "<b>%s</b>", meses[c]);
        if (!c) continue;
        cairo_set_source_rgba(cr, 0.5, 0.5, 0.5, 0.35);
        cairo_rectangle(cr, c * (COL_AN + 8), 0, 1, w->allocation.height);
        cairo_fill(cr);
    }
    for (int k = 0; k < V.n; k++) {
        if (!V.va[k]) continue;
        GdkRectangle r = { 0, 0, 0, 0 };
        const FechaEvento *f = &V.v[k];
        const Evento *e = f->e;
        const double (*t)[3] = TINTA[e->tipo];
        acomodar(k, &r, NULL, NULL, NULL);
        cairo_rectangle(cr, r.x + 0.5, r.y + 0.5, r.width - 1, r.height - 1);
        cairo_set_source_rgb(cr, t[0][0], t[0][1], t[0][2]);
        cairo_fill_preserve(cr);
        cairo_set_line_width(cr, k == V.cual ? 2.5 : 1);
        cairo_set_source_rgba(cr, t[1][0], t[1][1], t[1][2], k == V.cual || k == V.sobre ? 1 : 0.55);
        cairo_stroke(cr);
        cairo_set_source_rgb(cr, t[1][0], t[1][1], t[1][2]);
        cairo_rectangle(cr, r.x, r.y, 4, r.height);
        cairo_fill(cr);
        cairo_set_source_rgb(cr, t[2][0], t[2][1], t[2][2]);
        char *d = fecha(f->desde, !e->con_hora, e->con_hora), *q = f->a_confirmar ? g_strconcat(d, " ?", NULL) : g_strdup(d);
        char *b = *e->modos || *e->bandas ? g_strdup_printf("%s%s%s", e->modos, *e->modos && *e->bandas ? " · " : "", e->bandas) : g_strdup(e->organiza);
        renglon(cr, r.x + 10, r.y + 3, r.width - 14, "<b>%s</b>", _(e->nombre));
        renglon(cr, r.x + 10, r.y + 22, r.width - 14, "<small>%s</small>", q);
        renglon(cr, r.x + 10, r.y + 39, r.width - 14, "<small>%s</small>", b);
        g_free(b);
        g_free(q);
        g_free(d);
    }
    cairo_destroy(cr);
    return TRUE;
}

static int cual_en(double x, double y)
{
    for (int k = 0; k < V.n; k++) {
        GdkRectangle r = { 0, 0, 0, 0 };
        if (!V.va[k]) continue;
        acomodar(k, &r, NULL, NULL, NULL);
        if (x >= r.x && x < r.x + r.width && y >= r.y && y < r.y + r.height) return k;
    }
    return -1;
}

static void medir_tablero(void)
{
    int an, al = acomodar(-1, NULL, &an, NULL, NULL);
    gtk_widget_set_size_request(V.tablero, an, al);
    gtk_widget_queue_draw(V.tablero);
}

/* Elige el evento también en la lista, para que las dos vistas digan lo mismo. */
static void elegir(int cual)
{
    GtkTreeIter it;
    GtkTreeModel *m = GTK_TREE_MODEL(V.m);
    for (gboolean si = gtk_tree_model_get_iter_first(m, &it); si; si = gtk_tree_model_iter_next(m, &it)) {
        int k;
        gtk_tree_model_get(m, &it, C_CUAL, &k, -1);
        if (k == cual) { gtk_tree_selection_select_iter(gtk_tree_view_get_selection(GTK_TREE_VIEW(V.lista)), &it); return; }
    }
}

static gboolean al_clic(GtkWidget *w, GdkEventButton *ev, gpointer nada)
{
    int k = cual_en(ev->x, ev->y);
    if (ev->button != 1 || k < 0) return FALSE;
    if (ev->type == GDK_2BUTTON_PRESS) abrir_enlace(V.v[k].e->url); else if (ev->type == GDK_BUTTON_PRESS) elegir(k);
    return TRUE;
}
static void poner_sobre(int k) { if (k != V.sobre) { V.sobre = k; gtk_widget_queue_draw(V.tablero); } }
static gboolean al_mover(GtkWidget *w, GdkEventMotion *ev, gpointer nada) { poner_sobre(cual_en(ev->x, ev->y)); return FALSE; }
static gboolean al_salir(GtkWidget *w, GdkEventCrossing *ev, gpointer nada) { poner_sobre(-1); return FALSE; }

static void llenar(void)
{
    const Evento *antes = V.cual >= 0 ? V.v[V.cual].e : NULL;
    double cuando = V.cual >= 0 ? V.v[V.cual].desde : 0;
    int tipo = gtk_combo_box_get_active(GTK_COMBO_BOX(V.tipo));
    V.n = eventos_proximos((double)time(NULL), DIAS, V.v, MAXIMO);
    V.cual = -1;
    V.sobre = -1;
    V.llenando++;
    gtk_list_store_clear(V.m);
    for (int k = 0; k < V.n; k++) {
        const FechaEvento *f = &V.v[k];
        V.va[k] = !tipo || (tipo == 1) == (f->e->tipo == EV_CONCURSO);
        if (!V.va[k]) continue;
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
    medir_tablero();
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
static void al_vista(GtkToggleButton *b, gpointer nada) { gtk_notebook_set_current_page(GTK_NOTEBOOK(V.vistas), gtk_toggle_button_get_active(b)); }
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
    GtkWidget *r1 = gtk_radio_button_new_with_mnemonic(NULL, _("_Lista")), *r2 = gtk_radio_button_new_with_mnemonic_from_widget(GTK_RADIO_BUTTON(r1), _("_Tablero"));
    gtk_toggle_button_set_mode(GTK_TOGGLE_BUTTON(r1), FALSE);
    gtk_toggle_button_set_mode(GTK_TOGGLE_BUTTON(r2), FALSE);
    gtk_widget_set_tooltip_text(r2, _("Una columna por mes. Un clic muestra los detalles; doble clic abre las reglas"));
    g_signal_connect(r2, "toggled", G_CALLBACK(al_vista), NULL);
    GtkWidget *hr = gtk_hbox_new(FALSE, 0);
    gtk_box_pack_start(GTK_BOX(hr), r1, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(hr), r2, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(h), hr, FALSE, FALSE, 0);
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
    V.vistas = gtk_notebook_new();
    gtk_notebook_set_show_tabs(GTK_NOTEBOOK(V.vistas), FALSE);
    gtk_notebook_set_show_border(GTK_NOTEBOOK(V.vistas), FALSE);
    gtk_notebook_append_page(GTK_NOTEBOOK(V.vistas), s, NULL);
    V.tablero = gtk_drawing_area_new();
    gtk_widget_add_events(V.tablero, GDK_BUTTON_PRESS_MASK | GDK_POINTER_MOTION_MASK | GDK_LEAVE_NOTIFY_MASK);
    g_signal_connect(V.tablero, "expose-event", G_CALLBACK(al_dibujar), NULL);
    g_signal_connect(V.tablero, "button-press-event", G_CALLBACK(al_clic), NULL);
    g_signal_connect(V.tablero, "motion-notify-event", G_CALLBACK(al_mover), NULL);
    g_signal_connect(V.tablero, "leave-notify-event", G_CALLBACK(al_salir), NULL);
    s = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(s), GTK_POLICY_AUTOMATIC, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_add_with_viewport(GTK_SCROLLED_WINDOW(s), V.tablero);
    gtk_notebook_append_page(GTK_NOTEBOOK(V.vistas), s, NULL);
    gtk_box_pack_start(GTK_BOX(v), V.vistas, TRUE, TRUE, 0);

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
