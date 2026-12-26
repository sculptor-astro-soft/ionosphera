/* Ionosphera — la pestaña «Mis estaciones»: las emisoras marcadas en «Onda corta», juntas aunque sean de bandas distintas, y cómo
 * se oyó cada una. Cada día de escucha es una tarjeta en la barra izquierda.
 *
 * Las marcas duran lo que dura el programa abierto. Lo marcado y lo anotado queda en la tarjeta, en
 * ~/.local/share/ionosphera/escuchas.adi. No se manda a ningún lado.
 * Copyright (C) 2026 Santiago Roland, Sculptor Astro Soft. GPL v3 o posterior. */
#include "escuchaspag.h"
#include "archivo.h"
#include "i18n.h"
#include "mundo.h"
#include "ondacorta.h"
#include "../core/escuchas.h"
#include "../core/geo.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "../core/sas_compat.h"

#define OTRA_SESION (12 * 3600.0)       /* si pasó más que esto sin marcar ni anotar, y el programa siguió abierto, es otra sesión */

enum { T_KHZ, T_EMISORA, T_IDIOMA, T_HORAS, T_AIRE, T_SITIO, T_KM, T_RUMBO, T_SENAL, T_COMO, N_T };
enum { D_TEXTO, D_DIA, D_COLUMNAS };

static struct {
    App       *a;
    Archivo    archivo;
    Registro   r;
    Registro   marcas;                  /* las de esta sesión: copias, para reconocerlas aunque se bajen otros horarios */
    char       sesion[9];               /* el día de la tarjeta en curso; vacío hasta que se marca algo */
    double     ultimo;
    char       dia[9];                  /* la tarjeta abierta; vacío si ninguna */
    int        cual, sobre;             /* índices en r: la elegida y la que está bajo el puntero; −1 si no hay */
    int        llenando;
    guint      por_escribir;
    const char *error;
    GtkListStore *md, *mt;
    GtkWidget *dias, *borrar, *titulo, *tabla, *abajo, *vacio, *datos, *estado[3], *hora, *ahora, *sinpo[5], *notas, *aviso, *quitar, *mapas, *web, *fuente;
} E = { .cual = -1, .sobre = -1 };

/* ---- los días ---- */

static void dia_local(double t, char d[9])
{
    time_t x = (time_t)t;
    struct tm m;
    localtime_r(&x, &m);
    strftime(d, 9, "%Y%m%d", &m);
}

/* Cuándo termina ese día, en hora local. */
static double fin_del_dia(const char *d)
{
    struct tm m;
    int a, me, di;
    memset(&m, 0, sizeof m);
    if (sscanf(d, "%4d%2d%2d", &a, &me, &di) != 3) return (double)time(NULL);
    m.tm_year = a - 1900;
    m.tm_mon = me - 1;
    m.tm_mday = di + 1;
    m.tm_isdst = -1;
    return (double)mktime(&m);
}

static int en_curso(void) { return *E.sesion && !strcmp(E.sesion, E.dia); }

static void empezar_sesion(void)
{
    double t = (double)time(NULL);
    if (*E.sesion && t - E.ultimo > OTRA_SESION) { registro_liberar(&E.marcas); *E.sesion = 0; }
    if (!*E.sesion) dia_local(t, E.sesion);
    E.ultimo = t;
}

/* ---- el archivo: se guarda solo, un momento después del último cambio ---- */

static void poner_aviso(const char *t) { gtk_label_set_text(GTK_LABEL(E.aviso), t ? t : E.error ? E.error : _("Se guarda solo.")); }

static gboolean escribir(gpointer nada)
{
    const char *detalle;
    E.por_escribir = 0;
    E.error = archivo_escribir(&E.archivo, &E.r, &detalle);
    if (E.error) app_estado(E.a, "%s %s", E.error, detalle);
    poner_aviso(NULL);
    return FALSE;
}
static void cambio(void)
{
    if (E.por_escribir) g_source_remove(E.por_escribir);
    E.por_escribir = g_timeout_add(700, escribir, NULL);
}
void escuchas_terminar(void) { if (E.por_escribir) { g_source_remove(E.por_escribir); escribir(NULL); } }

/* ---- las tarjetas ---- */

static void llenar_dias(void)
{
    DiaEscucha *d;
    int n = escuchas_dias(&E.r, &d);
    E.llenando++;
    gtk_list_store_clear(E.md);
    for (int k = 0; k < n; k++) {
        GtkTreeIter it;
        GString *s = g_string_new(NULL);
        g_string_append_printf(s, "<b>%.2s/%.2s/%.4s</b>", d[k].dia + 6, d[k].dia + 4, d[k].dia);
        if (!strcmp(d[k].dia, E.sesion)) g_string_append_printf(s, "  · %s", _("esta sesión"));
        g_string_append_printf(s, "\n<small>%s %d · %s %d · %s %d</small>", _("Marcadas:"), d[k].todas, _("oídas:"), d[k].oidas, _("no oídas:"), d[k].no_oidas);
        gtk_list_store_insert_with_values(E.md, &it, -1, D_TEXTO, s->str, D_DIA, d[k].dia, -1);
        if (!strcmp(d[k].dia, E.dia)) gtk_tree_selection_select_iter(gtk_tree_view_get_selection(GTK_TREE_VIEW(E.dias)), &it);
        g_string_free(s, TRUE);
    }
    free(d);
    gtk_widget_set_sensitive(E.borrar, *E.dia != 0);
    E.llenando--;
}

/* ---- el mapa: el mundo desde la estación, para saber hacia dónde apuntar ---- */

static int donde(const Contacto *c, double *la, double *lo)
{
    *la = escucha_numero(c, ESC_LAT);
    *lo = escucha_numero(c, ESC_LON);
    return isfinite(*la) && isfinite(*lo);
}
static int en_el_mapa(int k) { return k >= 0 && k < E.r.n && *E.dia && !strcmp(contacto_dar(&E.r.v[k], ESC_DIA), E.dia); }

static double centro(double *cx, double *cy)
{
    double an = E.mapas->allocation.width, al = E.mapas->allocation.height;
    *cx = an / 2;
    *cy = al / 2;
    return MIN(an, al) / 2 - 15;                        /* el radio, con lugar para las letras */
}

static void letra(cairo_t *cr, const char *t, double x, double y, double ax, double ay)
{
    PangoLayout *l = gtk_widget_create_pango_layout(E.mapas, NULL);
    int w, h;
    char *s = g_markup_printf_escaped("<small>%s</small>", t);
    pango_layout_set_markup(l, s, -1);
    g_free(s);
    pango_layout_get_pixel_size(l, &w, &h);
    cairo_move_to(cr, floor(x - w * ax), floor(y - h * ay));
    gdk_cairo_set_source_color(cr, &E.mapas->style->fg[GTK_STATE_NORMAL]);
    pango_cairo_show_layout(cr, l);
    cairo_new_path(cr);
    g_object_unref(l);
}

static gboolean al_dibujar(GtkWidget *w, GdkEventExpose *ev, gpointer nada)
{
    cairo_t *cr = gdk_cairo_create(w->window);
    const Estacion *e = ajustes_estacion(&E.a->aj);
    double cx, cy, ra = centro(&cx, &cy), la, lo, x, y;
    int con = e && isfinite(e->lat) && isfinite(e->lon), sobre = en_el_mapa(E.sobre) && E.sobre != E.cual ? E.sobre : -1;
    gdk_cairo_region(cr, ev->region);
    cairo_clip(cr);
    gdk_cairo_set_source_color(cr, &w->style->bg[GTK_STATE_NORMAL]);
    cairo_paint(cr);
    if (!con) letra(cr, _("Falta el lugar de tu estación."), cx, cy, 0.5, 0.5);
    if (!con || ra < 20) { cairo_destroy(cr); return TRUE; }
    mundo_acimutal(cr, cx, cy, ra, e->lat, e->lon);
    letra(cr, _("N"), cx, cy - ra - 1, 0.5, 1);
    letra(cr, _("S"), cx, cy + ra + 1, 0.5, 0);
    letra(cr, _("E"), cx + ra + 3, cy, 0, 0.5);
    letra(cr, _("O"), cx - ra - 3, cy, 1, 0.5);
    int k = sobre >= 0 ? sobre : en_el_mapa(E.cual) ? E.cual : -1;                      /* la que se recorre manda */
    if (k >= 0 && donde(&E.r.v[k], &la, &lo)) {
        double g = geo_rumbo(e->lat, e->lon, la, lo), a = g * G_PI / 180;
        cairo_move_to(cr, cx, cy);
        cairo_line_to(cr, cx + ra * sin(a), cy - ra * cos(a));
        cairo_set_line_width(cr, 1.5);
        cairo_set_source_rgb(cr, 0.10, 0.30, 0.85);
        cairo_stroke(cr);
        char b[16];
        g_snprintf(b, sizeof b, "%.0f°", g >= 359.5 ? 0 : g);
        letra(cr, b, w->allocation.width, w->allocation.height, 1, 1);
    }
    for (int paso = 0; paso < 3; paso++) for (k = 0; k < E.r.n; k++) {
        int que = k == E.cual ? 2 : k == sobre ? 1 : 0;                                   /* las resaltadas, encima */
        if (que != paso || !en_el_mapa(k) || !donde(&E.r.v[k], &la, &lo)) continue;
        mundo_acimutal_punto(cx, cy, ra, e->lat, e->lon, la, lo, &x, &y);
        mundo_punto(cr, x, y, que == 2 ? PUNTO_ELEGIDO : que == 1 ? PUNTO_SOBRE : PUNTO_COMUN);
    }
    mundo_punto(cr, cx, cy, PUNTO_PROPIO);
    cairo_destroy(cr);
    return TRUE;
}

/* ---- la ficha de abajo ---- */

static const Contacto *este(void) { return E.cual >= 0 && E.cual < E.r.n ? &E.r.v[E.cual] : NULL; }

static void habilitar(void)
{
    const Contacto *c = este();
    int x = c ? escucha_estado(c) : ESC_SIN_ANOTAR;
    gtk_widget_set_sensitive(E.hora, x != ESC_SIN_ANOTAR);
    gtk_widget_set_sensitive(E.ahora, x != ESC_SIN_ANOTAR);
    for (int k = 0; k < 5; k++) gtk_widget_set_sensitive(E.sinpo[k], x == ESC_OIDA);
}

static void mostrar_datos(void)
{
    const Contacto *c = este();
    if (!c) return;
    const Estacion *e = ajustes_estacion(&E.a->aj);
    double la = escucha_numero(c, ESC_LAT), lo = escucha_numero(c, ESC_LON), kw = escucha_numero(c, ESC_KW), ac = escucha_numero(c, ESC_ACIMUT), s = escucha_numero(c, ESC_SENAL);
    int d = (int)escucha_numero(c, ESC_DESDE), h = (int)escucha_numero(c, ESC_HASTA);
    GString *g = g_string_new(NULL);
    char *t = g_markup_printf_escaped("<b>%s</b>, <b>%g kHz</b>", contacto_dar(c, "CALL"), (double)contacto_frecuencia(c) / 1000);
    g_string_append(g, t);
    g_free(t);
#define R(...) do { t = g_markup_printf_escaped(__VA_ARGS__); g_string_append_c(g, '\n'); g_string_append(g, t); g_free(t); } while (0)
    if (*contacto_dar(c, ESC_IDIOMA)) R("%s", contacto_dar(c, ESC_IDIOMA));
    if (isfinite(escucha_numero(c, ESC_DESDE)) && isfinite(escucha_numero(c, ESC_HASTA))) R("%02d:%02d–%02d:%02d UTC", d / 60, d % 60, h / 60, h % 60);
    if (*contacto_dar(c, ESC_DESTINO)) R(_("Hacia: %s"), contacto_dar(c, ESC_DESTINO));
    if (*contacto_dar(c, "QTH")) R(_("Transmisor: %s, %s"), contacto_dar(c, "QTH"), contacto_dar(c, "COUNTRY"));
    else if (*contacto_dar(c, "COUNTRY")) R(_("Transmisor: %s"), contacto_dar(c, "COUNTRY"));
    if (kw > 0 && ac >= 0) R(_("%g kW, antena a %d°"), kw, (int)ac); else if (kw > 0) R("%g kW", kw);
    if (e && isfinite(e->lat) && isfinite(e->lon) && isfinite(la) && isfinite(lo)) R(_("Desde tu estación: %.0f km, rumbo %.0f°"), geo_distancia(e->lat, e->lon, la, lo), geo_rumbo(e->lat, e->lon, la, lo));
    if (isfinite(s) && s < -40) R("%s", _("Señal estimada para esa hora: ninguna"));
    else if (isfinite(s)) R(_("Señal estimada para esa hora: %.0f dB sobre el ruido"), s);
#undef R
    gtk_label_set_markup(GTK_LABEL(E.datos), g->str);
    g_string_free(g, TRUE);
}

static void poner_hora_escrita(const Contacto *c)
{
    const char *h = contacto_dar(c, "TIME_ON");
    char b[8] = "";
    if (strlen(h) >= 4) g_snprintf(b, sizeof b, "%.2s:%.2s", h, h + 2);
    gtk_entry_set_text(GTK_ENTRY(E.hora), b);
}

static void mostrar(void)
{
    gtk_widget_queue_draw(E.mapas);
    const Contacto *c = este();
    ondacorta_otras_de(c);
    gtk_widget_set_sensitive(E.web, c != NULL);
    gtk_widget_set_sensitive(E.fuente, c != NULL);
    if (*E.dia) {
        char *t = g_strdup_printf("<big><b>%.2s/%.2s/%.4s</b></big>%s%s", E.dia + 6, E.dia + 4, E.dia, en_curso() ? "  · " : "", en_curso() ? _("esta sesión") : "");
        gtk_label_set_markup(GTK_LABEL(E.titulo), t);
        g_free(t);
    } else gtk_label_set_markup(GTK_LABEL(E.titulo), "");
    if (c) { gtk_widget_show(E.abajo); gtk_widget_hide(E.vacio); } else { gtk_widget_hide(E.abajo); gtk_widget_show(E.vacio); }
    gtk_label_set_text(GTK_LABEL(E.vacio), *E.dia ? _("Elegí una de la lista para anotar cómo se oyó.") : _("Marcá emisoras en «Onda corta»: aparecen acá, aunque sean de bandas distintas.\nLas de otros días están en las tarjetas de la izquierda."));
    if (!c) { gtk_label_set_text(GTK_LABEL(E.datos), ""); return; }
    E.llenando++;
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(E.estado[escucha_estado(c)]), TRUE);
    poner_hora_escrita(c);
    for (int k = 0; k < 5; k++) { int v = escucha_sinpo(c, k); gtk_combo_box_set_active(GTK_COMBO_BOX(E.sinpo[k]), v ? 6 - v : 0); }
    gtk_text_buffer_set_text(gtk_text_view_get_buffer(GTK_TEXT_VIEW(E.notas)), contacto_dar(c, "NOTES"), -1);
    E.llenando--;
    habilitar();
    mostrar_datos();
    poner_aviso(NULL);
}

/* ---- la tabla ---- */

static int por_khz(const void *a, const void *b)
{
    const Contacto *x = &E.r.v[*(const int *)a], *y = &E.r.v[*(const int *)b];
    Hz p = contacto_frecuencia(x), q = contacto_frecuencia(y);
    double d = escucha_numero(x, ESC_DESDE), h = escucha_numero(y, ESC_DESDE);
    return p < q ? -1 : p > q ? 1 : d < h ? -1 : d > h ? 1 : *(const int *)a - *(const int *)b;
}

/* La tarjeta abierta, por frecuencia. Mantiene la elegida si sigue estando. */
static void llenar_tabla(void)
{
    GArray *v = g_array_new(FALSE, FALSE, sizeof(int));
    int hay = 0;
    double ahora = (double)time(NULL);
    for (int k = 0; k < E.r.n && *E.dia; k++) if (!strcmp(contacto_dar(&E.r.v[k], ESC_DIA), E.dia)) g_array_append_val(v, k);
    if (v->len) qsort(v->data, v->len, sizeof(int), por_khz);
    E.llenando++;
    gtk_list_store_clear(E.mt);
    for (guint i = 0; i < v->len; i++) {
        GtkTreeIter it;
        int k = g_array_index(v, int, i), aire = -2;            /* −2: no se dice */
        const Contacto *c = &E.r.v[k];
        double s = escucha_numero(c, ESC_SENAL);
        if (en_curso()) {
            const Emisora *m = ondacorta_buscar(c);
            if (m) aire = emisora_al_aire(m, ahora);
            if (escucha_estado(c) == ESC_SIN_ANOTAR) s = ondacorta_senal(c, ahora);
        }
        gtk_list_store_insert_with_values(E.mt, &it, -1, 0, k, 1, aire, 2, isfinite(s) ? s : -999.0, -1);
        if (k != E.cual) continue;
        GtkTreePath *p = gtk_tree_model_get_path(GTK_TREE_MODEL(E.mt), &it);
        gtk_tree_view_set_cursor(GTK_TREE_VIEW(E.tabla), p, NULL, FALSE);
        gtk_tree_path_free(p);
        hay = 1;
    }
    if (!hay) E.cual = -1;
    E.llenando--;
    g_array_free(v, TRUE);
}

static void rehacer(void) { llenar_dias(); llenar_tabla(); mostrar(); }

static void escribir_celda(GtkTreeViewColumn *col, GtkCellRenderer *r, GtkTreeModel *m, GtkTreeIter *it, gpointer que)
{
    char b[200] = "";
    int k, aire;
    double s;
    gtk_tree_model_get(m, it, 0, &k, 1, &aire, 2, &s, -1);
    if (k >= E.r.n) return;
    const Contacto *c = &E.r.v[k];
    const Estacion *e = ajustes_estacion(&E.a->aj);
    double la = escucha_numero(c, ESC_LAT), lo = escucha_numero(c, ESC_LON), d = escucha_numero(c, ESC_DESDE), h = escucha_numero(c, ESC_HASTA);
    int con = e && isfinite(e->lat) && isfinite(e->lon) && isfinite(la) && isfinite(lo);
    const char *t = b, *hora = contacto_dar(c, "TIME_ON");
    switch (GPOINTER_TO_INT(que)) {
    case T_KHZ: g_snprintf(b, sizeof b, "%g", (double)contacto_frecuencia(c) / 1000); break;
    case T_EMISORA: t = contacto_dar(c, "CALL"); break;
    case T_IDIOMA: t = contacto_dar(c, ESC_IDIOMA); break;
    case T_HORAS: if (isfinite(d) && isfinite(h)) g_snprintf(b, sizeof b, "%02d:%02d–%02d:%02d", (int)d / 60, (int)d % 60, (int)h / 60, (int)h % 60); break;
    case T_AIRE: t = aire == 1 ? _("ahora") : aire == 0 ? _("no") : aire == -1 ? _("dudosa") : ""; break;
    case T_SITIO: t = *contacto_dar(c, "QTH") ? contacto_dar(c, "QTH") : contacto_dar(c, "COUNTRY"); break;
    case T_KM: if (con) g_snprintf(b, sizeof b, "%.0f", geo_distancia(e->lat, e->lon, la, lo)); break;
    case T_RUMBO: if (con) { double x = geo_rumbo(e->lat, e->lon, la, lo); g_snprintf(b, sizeof b, "%.0f°", x >= 359.5 ? 0 : x); } break;
    case T_SENAL: if (s >= -40) g_snprintf(b, sizeof b, "%.0f", s); else if (s > -999) g_strlcpy(b, "–", sizeof b); break;
    case T_COMO: {
        int x = escucha_estado(c);
        if (x != ESC_SIN_ANOTAR) g_snprintf(b, sizeof b, "%s%s%.2s%s%.2s%s%s", x == ESC_OIDA ? _("Oída") : _("No oída"), strlen(hora) >= 4 ? "  " : "", strlen(hora) >= 4 ? hora : "", strlen(hora) >= 4 ? ":" : "",
                                            strlen(hora) >= 4 ? hora + 2 : "", *contacto_dar(c, "RST_SENT") ? "  " : "", contacto_dar(c, "RST_SENT"));
    } }
    g_object_set(r, "text", t, NULL);
}

static void barras_celda(GtkTreeViewColumn *col, GtkCellRenderer *r, GtkTreeModel *m, GtkTreeIter *it, gpointer nada)
{
    double s;
    gtk_tree_model_get(m, it, 2, &s, -1);
    int elegida = gtk_tree_selection_iter_is_selected(gtk_tree_view_get_selection(GTK_TREE_VIEW(E.tabla)), it);
    g_object_set(r, "pixbuf", s > -999 ? ondacorta_barras(ondacorta_grado(s), elegida) : NULL, NULL);
}

/* ---- las marcas, desde «Onda corta» ---- */

int escuchas_marcada(const Emisora *m)
{
    for (int k = 0; k < E.marcas.n; k++) if (escucha_es(&E.marcas.v[k], m)) return 1;
    return 0;
}

static int en_la_tarjeta(const Emisora *m)
{
    for (int k = 0; k < E.r.n; k++) if (!strcmp(contacto_dar(&E.r.v[k], ESC_DIA), E.sesion) && escucha_es(&E.r.v[k], m)) return k;
    return -1;
}

void escuchas_marcar(const Emisora *m, int si)
{
    if (si == escuchas_marcada(m)) return;
    if (si) {
        empezar_sesion();
        registro_agregar(&E.marcas, escucha_de(m, E.sesion));
        if (en_la_tarjeta(m) < 0) { registro_agregar(&E.r, escucha_de(m, E.sesion)); cambio(); }
        if (strcmp(E.dia, E.sesion)) { g_strlcpy(E.dia, E.sesion, sizeof E.dia); E.cual = -1; }
        app_estado(E.a, _("%s, %g kHz: en «Mis estaciones»."), m->emisora, m->khz);
    } else {
        for (int k = 0; k < E.marcas.n; k++) if (escucha_es(&E.marcas.v[k], m)) { registro_quitar(&E.marcas, k); break; }
        int k = en_la_tarjeta(m);
        if (k >= 0 && escucha_vacia(&E.r.v[k])) {
            registro_quitar(&E.r, k);
            if (E.cual == k) E.cual = -1; else if (E.cual > k) E.cual--;
            cambio();
            app_estado(E.a, " ");
        } else if (k >= 0) app_estado(E.a, _("Sin marca, pero sigue en la tarjeta de hoy, porque tiene algo anotado."));
    }
    rehacer();
    ondacorta_marcas_cambio();
}

void escuchas_anotar(const Emisora *m)
{
    escuchas_marcar(m, 1);
    g_strlcpy(E.dia, E.sesion, sizeof E.dia);
    E.cual = en_la_tarjeta(m);
    rehacer();
    gtk_notebook_set_current_page(GTK_NOTEBOOK(E.a->paginas), PAG_ESCUCHAS);
    gtk_widget_grab_focus(E.estado[ESC_OIDA]);
}

void escuchas_al_ver(void) { if (E.tabla) rehacer(); }
void escuchas_estacion_cambio(void) { if (E.tabla && gtk_notebook_get_current_page(GTK_NOTEBOOK(E.a->paginas)) == PAG_ESCUCHAS) rehacer(); }

/* ---- señales ---- */

static void poner_sobre(int k) { if (k != E.sobre) { E.sobre = k; gtk_widget_queue_draw(E.mapas); } }
static gboolean al_pasar(GtkWidget *w, GdkEventMotion *ev, gpointer nada)
{
    GtkTreePath *p = NULL;
    GtkTreeIter it;
    int k = -1;
    if (ev->window == gtk_tree_view_get_bin_window(GTK_TREE_VIEW(w)) && gtk_tree_view_get_path_at_pos(GTK_TREE_VIEW(w), (int)ev->x, (int)ev->y, &p, NULL, NULL, NULL)) {
        if (gtk_tree_model_get_iter(GTK_TREE_MODEL(E.mt), &it, p)) gtk_tree_model_get(GTK_TREE_MODEL(E.mt), &it, 0, &k, -1);
        gtk_tree_path_free(p);
    }
    poner_sobre(k);
    return FALSE;
}
static gboolean al_salir(GtkWidget *w, GdkEventCrossing *ev, gpointer nada) { poner_sobre(-1); return FALSE; }

/* Un clic en el mapa elige la más cercana. */
static gboolean al_clic(GtkWidget *w, GdkEventButton *ev, gpointer nada)
{
    const Estacion *e = ajustes_estacion(&E.a->aj);
    double cx, cy, ra = centro(&cx, &cy), la, lo, x, y, mejor = 144;
    int cerca = -1;
    if (ev->button != 1 || ev->type != GDK_BUTTON_PRESS || !e || !isfinite(e->lat) || !isfinite(e->lon)) return FALSE;
    for (int k = 0; k < E.r.n; k++) {
        if (!en_el_mapa(k) || !donde(&E.r.v[k], &la, &lo)) continue;
        mundo_acimutal_punto(cx, cy, ra, e->lat, e->lon, la, lo, &x, &y);
        double d = pow(x - ev->x, 2) + pow(y - ev->y, 2);
        if (d < mejor) { mejor = d; cerca = k; }
    }
    if (cerca < 0) return TRUE;
    E.cual = cerca;
    llenar_tabla();
    mostrar();
    return TRUE;
}

static void al_elegir_dia(GtkTreeSelection *s, gpointer nada)
{
    GtkTreeIter it;
    char *d;
    if (E.llenando || !gtk_tree_selection_get_selected(s, NULL, &it)) return;
    gtk_tree_model_get(GTK_TREE_MODEL(E.md), &it, D_DIA, &d, -1);
    g_strlcpy(E.dia, d, sizeof E.dia);
    g_free(d);
    E.cual = -1;
    gtk_widget_set_sensitive(E.borrar, TRUE);
    llenar_tabla();
    mostrar();
}

static void al_elegir(GtkTreeSelection *s, gpointer nada)
{
    GtkTreeIter it;
    if (E.llenando) return;
    E.cual = -1;
    if (gtk_tree_selection_get_selected(s, NULL, &it)) gtk_tree_model_get(GTK_TREE_MODEL(E.mt), &it, 0, &E.cual, -1);
    mostrar();
}

/* Se cambió algo de la elegida: la fila, la tarjeta y el disco. */
static void anotado(void)
{
    if (en_curso()) E.ultimo = (double)time(NULL);
    llenar_dias();
    llenar_tabla();
    mostrar_datos();
    cambio();
}

/* La hora de la recepción, y la señal que se esperaba en ese momento. */
static int fijar_hora(Contacto *c, const char *h)
{
    double t = (double)time(NULL), f = fin_del_dia(E.dia);
    if (!escucha_poner_hora(c, h, en_curso() || t < f ? t : f)) return 0;
    escucha_poner_numero(c, ESC_SENAL, ondacorta_senal(c, contacto_hora(c)));
    const Estacion *e = ajustes_estacion(&E.a->aj);
    char l[12];
    if (e && isfinite(e->lat) && isfinite(e->lon)) contacto_poner(c, "MY_GRIDSQUARE", coord_a_locator(e->lat, e->lon, 6, l, sizeof l));
    return 1;
}

static void poner_ahora(Contacto *c)
{
    time_t t = time(NULL);
    struct tm m;
    char h[7];
    gmtime_r(&t, &m);
    strftime(h, sizeof h, "%H%M", &m);
    contacto_poner(c, "QSO_DATE", NULL);                    /* que no busque cerca de la hora anterior */
    contacto_poner(c, "TIME_ON", NULL);
    fijar_hora(c, h);
}

static void al_estado(GtkToggleButton *b, gpointer cual)
{
    if (E.llenando || !gtk_toggle_button_get_active(b) || !este()) return;
    Contacto *c = &E.r.v[E.cual];
    escucha_poner_estado(c, GPOINTER_TO_INT(cual));
    if (GPOINTER_TO_INT(cual) != ESC_SIN_ANOTAR && !*contacto_dar(c, "TIME_ON") && en_curso()) poner_ahora(c);      /* de otro día no se sabe */
    anotado();
    mostrar();
}

static void al_hora(GtkWidget *w, gpointer nada)
{
    if (E.llenando || !este()) return;
    if (!fijar_hora(&E.r.v[E.cual], gtk_entry_get_text(GTK_ENTRY(E.hora)))) { poner_aviso(_("La hora no se entiende: por ejemplo 21:05, en UTC.")); return; }
    poner_aviso(NULL);
    anotado();
}

static void al_ahora(GtkButton *b, gpointer nada)
{
    if (!este()) return;
    poner_ahora(&E.r.v[E.cual]);
    E.llenando++;
    poner_hora_escrita(este());
    E.llenando--;
    poner_aviso(NULL);
    anotado();
}

static void al_sinpo(GtkComboBox *w, gpointer lugar)
{
    int k = gtk_combo_box_get_active(w);
    if (E.llenando || !este() || k < 0) return;
    escucha_poner_sinpo(&E.r.v[E.cual], GPOINTER_TO_INT(lugar), k ? 6 - k : 0);
    anotado();
}

static void al_notas(GtkTextBuffer *b, gpointer nada)
{
    GtkTextIter i, f;
    if (E.llenando || !este()) return;
    gtk_text_buffer_get_bounds(b, &i, &f);
    char *t = g_strchomp(gtk_text_buffer_get_text(b, &i, &f, FALSE));
    contacto_poner(&E.r.v[E.cual], "NOTES", t);
    g_free(t);
    if (en_curso()) E.ultimo = (double)time(NULL);
    cambio();
}

static int confirmar(const char *t)
{
    GtkWidget *d = gtk_message_dialog_new(GTK_WINDOW(E.a->win), GTK_DIALOG_MODAL, GTK_MESSAGE_QUESTION, GTK_BUTTONS_NONE, "%s", t);
    gtk_dialog_add_buttons(GTK_DIALOG(d), GTK_STOCK_CANCEL, GTK_RESPONSE_CANCEL, GTK_STOCK_DELETE, GTK_RESPONSE_OK, NULL);
    int r = gtk_dialog_run(GTK_DIALOG(d));
    gtk_widget_destroy(d);
    return r == GTK_RESPONSE_OK;
}

/* Saca un registro, y su marca si es de esta sesión. */
static void sacar(int k)
{
    const Contacto *c = &E.r.v[k];
    if (!strcmp(contacto_dar(c, ESC_DIA), E.sesion)) {
        static const char *const IGUAL[] = { "FREQ", "CALL", "QTH", "COUNTRY", ESC_IDIOMA, ESC_DESDE, ESC_HASTA };
        for (int j = E.marcas.n - 1; j >= 0; j--) {
            guint i = 0;
            while (i < G_N_ELEMENTS(IGUAL) && !strcmp(contacto_dar(c, IGUAL[i]), contacto_dar(&E.marcas.v[j], IGUAL[i]))) i++;
            if (i == G_N_ELEMENTS(IGUAL)) registro_quitar(&E.marcas, j);
        }
    }
    registro_quitar(&E.r, k);
}

static void al_web(GtkButton *b, gpointer nada) { if (este()) ondacorta_abrir_web(contacto_dar(este(), "CALL")); }
static void al_fuente(GtkButton *b, gpointer nada) { if (este()) ondacorta_abrir_fuente(ondacorta_buscar(este())); }

static void al_quitar(GtkButton *b, gpointer nada)
{
    if (!este()) return;
    if (!escucha_vacia(este()) && !confirmar(_("¿Quitar esta emisora de la tarjeta, con lo que anotaste?"))) return;
    sacar(E.cual);
    E.cual = -1;
    cambio();
    rehacer();
    ondacorta_marcas_cambio();
}

static void al_borrar(GtkButton *b, gpointer nada)
{
    if (!*E.dia) return;
    char *t = g_strdup_printf(_("¿Borrar la tarjeta del %.2s/%.2s/%.4s, con todo lo anotado?"), E.dia + 6, E.dia + 4, E.dia);
    int si = confirmar(t);
    g_free(t);
    if (!si) return;
    for (int k = E.r.n - 1; k >= 0; k--) if (!strcmp(contacto_dar(&E.r.v[k], ESC_DIA), E.dia)) sacar(k);
    *E.dia = 0;
    E.cual = -1;
    cambio();
    rehacer();
    ondacorta_marcas_cambio();
}

static gboolean cada_minuto(gpointer nada)
{
    if (en_curso() && gtk_notebook_get_current_page(GTK_NOTEBOOK(E.a->paginas)) == PAG_ESCUCHAS) llenar_tabla();
    return TRUE;
}

/* ---- armar ---- */

static GtkWidget *con_barras(GtkWidget *w, GtkPolicyType ancho)
{
    GtkWidget *s = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(s), ancho, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_shadow_type(GTK_SCROLLED_WINDOW(s), GTK_SHADOW_IN);
    gtk_container_add(GTK_CONTAINER(s), w);
    return s;
}

GtkWidget *escuchas_lista(App *a)
{
    GtkWidget *v = gtk_vbox_new(FALSE, 5), *h = gtk_hbox_new(FALSE, 0);
    E.a = a;
    E.md = gtk_list_store_new(D_COLUMNAS, G_TYPE_STRING, G_TYPE_STRING);
    E.dias = gtk_tree_view_new_with_model(GTK_TREE_MODEL(E.md));
    gtk_tree_view_set_headers_visible(GTK_TREE_VIEW(E.dias), FALSE);
    gtk_tree_view_set_enable_search(GTK_TREE_VIEW(E.dias), FALSE);
    gtk_tree_view_set_rules_hint(GTK_TREE_VIEW(E.dias), TRUE);
    GtkCellRenderer *r = gtk_cell_renderer_text_new();
    g_object_set(r, "ypad", 3, "ellipsize", PANGO_ELLIPSIZE_END, NULL);
    gtk_tree_view_append_column(GTK_TREE_VIEW(E.dias), gtk_tree_view_column_new_with_attributes("", r, "markup", D_TEXTO, NULL));
    g_signal_connect(gtk_tree_view_get_selection(GTK_TREE_VIEW(E.dias)), "changed", G_CALLBACK(al_elegir_dia), NULL);
    E.borrar = gtk_button_new_with_mnemonic(_("_Borrar la tarjeta…"));
    g_signal_connect(E.borrar, "clicked", G_CALLBACK(al_borrar), NULL);
    gtk_box_pack_end(GTK_BOX(h), E.borrar, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(v), con_barras(E.dias, GTK_POLICY_NEVER), TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(v), h, FALSE, FALSE, 0);
    return v;
}

static void renglon(GtkWidget *t, int f, int col, const char *rot, GtkWidget *w)
{
    GtkWidget *l = gtk_label_new_with_mnemonic(rot);
    gtk_misc_set_alignment(GTK_MISC(l), 0, 0.5);
    gtk_label_set_mnemonic_widget(GTK_LABEL(l), w);
    gtk_table_attach(GTK_TABLE(t), l, col, col + 1, f, f + 1, GTK_FILL, 0, 0, 0);
}

GtkWidget *escuchas_pagina(void)
{
    static const struct { const char *t; int ancho, derecha; } COL[N_T] = {
        { "kHz", 58, 1 }, { N_("Emisora"), 108, 0 }, { N_("Idioma"), 80, 0 }, { N_("Horas UTC"), 98, 0 }, { N_("Al aire"), 58, 0 }, { N_("Transmisor"), 78, 0 }, { "km", 50, 1 }, { N_("Rumbo"), 56, 1 },
        { N_("Señal"), 60, 1 }, { N_("Recepción"), 158, 0 } };
    /* La escala de la Recomendación UIT-R SM.1135, con las palabras de su versión en español. */
    static const char *const QUE[5] = { N_("_Señal:"), N_("_Interferencia:"), N_("_Ruido:"), N_("Propa_gación:"), N_("C_onjunto:") };
    static const char *const ESCALA[5][5] = {
        { N_("Excelente"), N_("Buena"), N_("Aceptable"), N_("Mediocre"), N_("Apenas audible") }, { N_("Nula"), N_("Ligera"), N_("Moderada"), N_("Intensa"), N_("Muy intensa") },
        { N_("Nulo"), N_("Ligero"), N_("Moderado"), N_("Intenso"), N_("Muy intenso") }, { N_("Sin perturbaciones"), N_("Ligeras"), N_("Moderadas"), N_("Intensas"), N_("Muy intensas") },
        { N_("Excelente"), N_("Buena"), N_("Aceptable"), N_("Mediocre"), N_("Inutilizable") } };
    GtkWidget *todo = gtk_vbox_new(FALSE, 6), *v = E.abajo = gtk_vbox_new(FALSE, 0), *f = gtk_vbox_new(FALSE, 6), *t = gtk_table_new(3, 6, FALSE), *h;
    gtk_container_set_border_width(GTK_CONTAINER(todo), 8);
    E.titulo = gtk_label_new("");
    gtk_misc_set_alignment(GTK_MISC(E.titulo), 0, 0.5);
    gtk_box_pack_start(GTK_BOX(todo), E.titulo, FALSE, FALSE, 0);

    E.mt = gtk_list_store_new(3, G_TYPE_INT, G_TYPE_INT, G_TYPE_DOUBLE);           /* el índice, si está al aire y la señal */
    E.tabla = gtk_tree_view_new_with_model(GTK_TREE_MODEL(E.mt));
    gtk_tree_view_set_rules_hint(GTK_TREE_VIEW(E.tabla), TRUE);
    gtk_tree_view_set_enable_search(GTK_TREE_VIEW(E.tabla), FALSE);
    for (int k = 0; k < N_T; k++) {
        GtkCellRenderer *r = gtk_cell_renderer_text_new();
        GtkTreeViewColumn *c = gtk_tree_view_column_new_with_attributes(k == T_KHZ || k == T_KM ? COL[k].t : _(COL[k].t), r, NULL);
        g_object_set(r, "ellipsize", COL[k].derecha ? PANGO_ELLIPSIZE_NONE : PANGO_ELLIPSIZE_END, "xalign", COL[k].derecha ? 1.0 : 0.0, NULL);
        gtk_tree_view_column_set_cell_data_func(c, r, escribir_celda, GINT_TO_POINTER(k), NULL);
        if (k == T_SENAL) {
            GtkCellRenderer *b = gtk_cell_renderer_pixbuf_new();
            gtk_cell_renderer_set_fixed_size(b, 21, -1);
            gtk_cell_layout_pack_start(GTK_CELL_LAYOUT(c), b, FALSE);
            gtk_cell_layout_reorder(GTK_CELL_LAYOUT(c), b, 0);
            gtk_tree_view_column_set_cell_data_func(c, b, barras_celda, NULL, NULL);
        }
        gtk_tree_view_column_set_sizing(c, GTK_TREE_VIEW_COLUMN_FIXED);
        gtk_tree_view_column_set_fixed_width(c, COL[k].ancho);
        gtk_tree_view_column_set_resizable(c, TRUE);
        gtk_tree_view_column_set_expand(c, k == T_EMISORA || k == T_SITIO);
        gtk_tree_view_append_column(GTK_TREE_VIEW(E.tabla), c);
        if (k == T_SENAL && c->button) gtk_widget_set_tooltip_text(c->button, _("La estimada: para ahora, o para la hora anotada. Se puede comparar con lo que oíste"));
        if (k == T_COMO && c->button) gtk_widget_set_tooltip_text(c->button, _("La hora UTC y el reporte SINPO"));
    }
    g_signal_connect(gtk_tree_view_get_selection(GTK_TREE_VIEW(E.tabla)), "changed", G_CALLBACK(al_elegir), NULL);
    gtk_box_pack_start(GTK_BOX(todo), con_barras(E.tabla, GTK_POLICY_AUTOMATIC), TRUE, TRUE, 0);

    gtk_widget_add_events(E.tabla, GDK_POINTER_MOTION_MASK | GDK_LEAVE_NOTIFY_MASK);
    g_signal_connect(E.tabla, "motion-notify-event", G_CALLBACK(al_pasar), NULL);
    g_signal_connect(E.tabla, "leave-notify-event", G_CALLBACK(al_salir), NULL);

    GtkWidget *hm = gtk_hbox_new(FALSE, 10);
    E.mapas = gtk_drawing_area_new();
    gtk_widget_set_size_request(E.mapas, 216, 206);
    gtk_widget_add_events(E.mapas, GDK_BUTTON_PRESS_MASK);
    gtk_widget_set_tooltip_text(E.mapas, _("Las de esta tarjeta, y el mundo desde tu estación: la línea muestra hacia dónde apuntar. Un clic elige"));
    g_signal_connect(E.mapas, "expose-event", G_CALLBACK(al_dibujar), NULL);
    g_signal_connect(E.mapas, "button-press-event", G_CALLBACK(al_clic), NULL);
    gtk_box_pack_start(GTK_BOX(hm), E.mapas, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(todo), hm, FALSE, FALSE, 0);

    E.vacio = gtk_label_new("");
    gtk_label_set_justify(GTK_LABEL(E.vacio), GTK_JUSTIFY_CENTER);
    gtk_misc_set_padding(GTK_MISC(E.vacio), 0, 20);
    gtk_box_pack_start(GTK_BOX(todo), E.vacio, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(todo), v, FALSE, FALSE, 0);

    E.datos = gtk_label_new("");
    gtk_misc_set_alignment(GTK_MISC(E.datos), 0, 0);
    gtk_label_set_line_wrap(GTK_LABEL(E.datos), TRUE);
    gtk_label_set_selectable(GTK_LABEL(E.datos), TRUE);
    gtk_widget_set_can_focus(E.datos, FALSE);
    gtk_widget_set_size_request(E.datos, 260, -1);
    GtkWidget *vd = gtk_vbox_new(FALSE, 4), *hw = gtk_hbox_new(FALSE, 6);
    E.web = gtk_button_new_with_label(_("Buscar su web"));
    gtk_widget_set_tooltip_text(E.web, _("Busca la emisora por su nombre en DuckDuckGo, en el navegador: los horarios no traen su dirección"));
    g_signal_connect(E.web, "clicked", G_CALLBACK(al_web), NULL);
    E.fuente = gtk_button_new_with_label(_("El horario"));
    gtk_widget_set_tooltip_text(E.fuente, _("Abre en el navegador la página de donde sale este horario: EiBi o el HFCC"));
    g_signal_connect(E.fuente, "clicked", G_CALLBACK(al_fuente), NULL);
    gtk_box_pack_start(GTK_BOX(hw), E.web, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(hw), E.fuente, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vd), E.datos, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(vd), hw, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(hm), vd, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(hm), ondacorta_otras(), TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(v), f, TRUE, TRUE, 0);

    static const char *const ESTADO[3] = { N_("Sin anotar"), N_("La oí"), N_("No se oyó") };
    h = gtk_hbox_new(FALSE, 10);
    for (int k = 0; k < 3; k++) {
        E.estado[k] = k ? gtk_radio_button_new_with_mnemonic_from_widget(GTK_RADIO_BUTTON(E.estado[0]), _(ESTADO[k])) : gtk_radio_button_new_with_mnemonic(NULL, _(ESTADO[k]));
        g_signal_connect(E.estado[k], "toggled", G_CALLBACK(al_estado), GINT_TO_POINTER(k));
        gtk_box_pack_start(GTK_BOX(h), E.estado[k], FALSE, FALSE, 0);
    }
    gtk_widget_set_tooltip_text(E.estado[ESC_NO_OIDA], _("La buscaste y no estaba. También sirve: dice si la señal estimada acierta"));
    GtkWidget *arriba = h;
    gtk_box_pack_start(GTK_BOX(f), h, FALSE, FALSE, 0);

    gtk_table_set_row_spacings(GTK_TABLE(t), 5);
    gtk_table_set_col_spacings(GTK_TABLE(t), 8);
    h = gtk_hbox_new(FALSE, 4);
    E.hora = gtk_entry_new();
    gtk_entry_set_width_chars(GTK_ENTRY(E.hora), 6);
    gtk_widget_set_tooltip_text(E.hora, _("Tiempo universal (UTC)"));
    g_signal_connect(E.hora, "changed", G_CALLBACK(al_hora), NULL);
    E.ahora = gtk_button_new_with_label(_("Ahora"));
    g_signal_connect(E.ahora, "clicked", G_CALLBACK(al_ahora), NULL);
    gtk_box_pack_start(GTK_BOX(h), E.hora, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(h), E.ahora, FALSE, FALSE, 0);
    renglon(t, 0, 0, _("_Hora (UTC):"), E.hora);
    gtk_table_attach(GTK_TABLE(t), h, 1, 2, 0, 1, GTK_EXPAND | GTK_FILL, 0, 0, 0);
    for (int k = 0; k < 5; k++) {
        int fi = (k + 1) / 3, co = (k + 1) % 3 * 2;
        E.sinpo[k] = gtk_combo_box_new_text();
        gtk_combo_box_append_text(GTK_COMBO_BOX(E.sinpo[k]), _("sin evaluar"));
        for (int j = 0; j < 5; j++) { char *x = g_strdup_printf("%d  %s", 5 - j, _(ESCALA[k][j])); gtk_combo_box_append_text(GTK_COMBO_BOX(E.sinpo[k]), x); g_free(x); }
        gtk_combo_box_set_active(GTK_COMBO_BOX(E.sinpo[k]), 0);
        g_signal_connect(E.sinpo[k], "changed", G_CALLBACK(al_sinpo), GINT_TO_POINTER(k));
        renglon(t, fi, co, _(QUE[k]), E.sinpo[k]);
        gtk_table_attach(GTK_TABLE(t), E.sinpo[k], co + 1, co + 2, fi, fi + 1, GTK_EXPAND | GTK_FILL, 0, 0, 0);
    }
    E.notas = gtk_text_view_new();
    gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(E.notas), GTK_WRAP_WORD_CHAR);
    gtk_text_view_set_accepts_tab(GTK_TEXT_VIEW(E.notas), FALSE);
    g_signal_connect(gtk_text_view_get_buffer(GTK_TEXT_VIEW(E.notas)), "changed", G_CALLBACK(al_notas), NULL);
    h = con_barras(E.notas, GTK_POLICY_NEVER);
    gtk_widget_set_size_request(h, -1, 42);
    renglon(t, 2, 0, _("No_tas:"), E.notas);
    gtk_table_attach(GTK_TABLE(t), h, 1, 6, 2, 3, GTK_EXPAND | GTK_FILL, GTK_FILL, 0, 0);
    gtk_box_pack_start(GTK_BOX(f), t, FALSE, FALSE, 0);

    E.aviso = gtk_label_new("");
    gtk_misc_set_alignment(GTK_MISC(E.aviso), 1, 0.5);
    gtk_label_set_ellipsize(GTK_LABEL(E.aviso), PANGO_ELLIPSIZE_END);
    E.quitar = gtk_button_new_with_label(_("Quitar"));
    gtk_widget_set_tooltip_text(E.quitar, _("Sacar esta emisora de la tarjeta"));
    g_signal_connect(E.quitar, "clicked", G_CALLBACK(al_quitar), NULL);
    gtk_box_pack_start(GTK_BOX(arriba), E.aviso, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(arriba), E.quitar, FALSE, FALSE, 0);

    int mal = archivo_leer(&E.archivo, &E.r, "escuchas.adi");
    if (mal) app_estado(E.a, _("Había %d escuchas cortadas en el registro. Quedó una copia en escuchas.adi.incompleto"), mal);
    gtk_widget_show_all(todo);
    gtk_widget_set_no_show_all(E.abajo, TRUE);
    gtk_widget_set_no_show_all(E.vacio, TRUE);
    llenar_dias();
    mostrar();
    g_timeout_add_seconds(60, cada_minuto, NULL);
    return todo;
}
