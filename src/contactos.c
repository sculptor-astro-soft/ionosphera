/* Ionosphera — la pestaña «Contactos»: los contactos y las escuchas, cada uno una ficha en la barra izquierda.
 *
 * El registro es un archivo ADIF, ~/.local/share/ionosphera/contactos.adi. No se manda a ningún lado.
 * Copyright (C) 2026 Santiago Roland, Sculptor Astro Soft. GPL v3 o posterior. */
#include "contactos.h"
#include "i18n.h"
#include "version.h"
#include "../core/geo.h"

#include <glib/gstdio.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "../core/sas_compat.h"

/* Los campos que son un renglón de texto. */
enum { E_CALL, E_RST_ENV, E_RST_REC, E_NOMBRE, E_LUGAR, E_PAIS, E_LOC, E_POT, N_E };
static const char *const CAMPO[N_E] = { "CALL", "RST_SENT", "RST_RCVD", "NAME", "QTH", "COUNTRY", "GRIDSQUARE", "TX_PWR" };

/* Los modos que se ofrecen, con su nombre en ADIF. Se puede escribir otro. */
static const struct { const char *n, *modo, *sub; } MODOS[] = {
    { "SSB", "SSB", "" }, { "USB", "SSB", "USB" }, { "LSB", "SSB", "LSB" }, { "CW", "CW", "" }, { "AM", "AM", "" }, { "FM", "FM", "" }, { "FT8", "FT8", "" },
    { "FT4", "MFSK", "FT4" }, { "RTTY", "RTTY", "" }, { "PSK31", "PSK", "PSK31" }, { "JT65", "JT65", "" }, { "SSTV", "SSTV", "" }, { "DMR", "DIGITALVOICE", "DMR" },
    { "C4FM", "DIGITALVOICE", "C4FM" }, { "D-STAR", "DIGITALVOICE", "DSTAR" } };

enum { L_TEXTO, L_INDICE, L_COLUMNAS };

static struct {
    App      *a;
    Registro  r;
    char     *ruta;
    int       roto;                    /* el archivo no se pudo leer: no se escribe encima */
    int       respaldado;
    time_t    fecha;                   /* del archivo, cuando se leyó o escribió por última vez */
    gint64    largo;
    Contacto  c;                       /* el que está en la ficha, como estaba al abrirla */
    int       cual;                    /* su índice; -1: uno nuevo; -2: ninguno */
    int       llenando;
    GtkWidget *lista, *nuevo, *buscar, *filtro, *cuantos, *ficha, *vacio, *titulo, *dato, *contacto, *escucha, *e[N_E], *rot_call, *rot_env, *fecha_e, *hora, *fin, *frec, *banda, *modo, *qsl_env, *qsl_rec,
              *notas, *desde, *b_guardar, *b_descartar, *b_borrar;
    GtkListStore *m;
} C = { .cual = -2 };

const Registro *contactos_registro(void) { return &C.r; }

static void avisar(GtkMessageType tipo, const char *t, const char *detalle)
{
    GtkWidget *d = gtk_message_dialog_new(GTK_WINDOW(C.a->win), GTK_DIALOG_MODAL, tipo, GTK_BUTTONS_CLOSE, "%s", t);
    if (detalle) gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(d), "%s", detalle);
    gtk_dialog_run(GTK_DIALOG(d));
    gtk_widget_destroy(d);
}

/* ---- el archivo ---- */

static void mirar_archivo(void)
{
    struct stat st;
    int hay = stat(C.ruta, &st) == 0;
    C.fecha = hay ? st.st_mtime : 0;
    C.largo = hay ? (gint64)st.st_size : -1;
}

static void copiar_archivo(const char *final)
{
    char *t = NULL, *d = g_strconcat(C.ruta, final, NULL);
    gsize n;
    if (g_file_get_contents(C.ruta, &t, &n, NULL)) g_file_set_contents(d, t, (gssize)n, NULL);
    g_free(t);
    g_free(d);
}

static void leer_registro(void)
{
    char base[700];
    int mal = 0;
    C.ruta = g_build_filename(sas_user_data_dir(base, sizeof base), "ionosphera", "contactos.adi", NULL);
    C.roto = registro_leer(&C.r, C.ruta, &mal) < 0;
    if (mal) { copiar_archivo(".incompleto"); C.roto = 0; app_estado(C.a, _("Había %d contactos cortados en el registro. Quedó una copia en contactos.adi.incompleto"), mal); }
    mirar_archivo();
}

/* 1 si quedó en el disco. */
static int escribir(void)
{
    struct stat st;
    int hay = stat(C.ruta, &st) == 0;
    if (C.roto) {
        avisar(GTK_MESSAGE_ERROR, _("El registro no se pudo leer, y no se escribe encima."), C.ruta);
        return 0;
    }
    if ((hay ? (gint64)st.st_size : -1) != C.largo || (hay ? st.st_mtime : 0) != C.fecha) {
        avisar(GTK_MESSAGE_ERROR, _("Otro programa cambió el registro mientras estaba abierto."), _("No se guardó, para no perder esos cambios. Copiá lo que escribiste, cerrá Ionosphera y volvé a abrirlo."));
        return 0;
    }
    char *dir = g_path_get_dirname(C.ruta);
    g_mkdir_with_parents(dir, 0755);
    g_free(dir);
    if (hay && !C.respaldado) copiar_archivo(".anterior");
    C.respaldado = 1;
    int ok = registro_guardar(&C.r, C.ruta, IONO_VERSION, 0);
    if (!ok) avisar(GTK_MESSAGE_ERROR, _("No se pudo guardar el registro en el disco."), C.ruta);
    mirar_archivo();
    return ok;
}

/* ---- la lista ---- */

static const char *modo_visible(const Contacto *c)
{
    const char *m = contacto_dar(c, "MODE"), *s = contacto_dar(c, "SUBMODE");
    for (guint k = 0; k < G_N_ELEMENTS(MODOS); k++) if (!g_ascii_strcasecmp(MODOS[k].modo, m) && !g_ascii_strcasecmp(MODOS[k].sub, s)) return MODOS[k].n;
    return *s ? s : m;
}

static void fecha_visible(const Contacto *c, char *b, size_t n)
{
    const char *f = contacto_dar(c, "QSO_DATE"), *h = contacto_dar(c, "TIME_ON");
    if (strlen(f) == 8) g_snprintf(b, n, "%.2s/%.2s/%.4s", f + 6, f + 4, f); else g_strlcpy(b, f, n);
    if (strlen(h) >= 4) { size_t k = strlen(b); g_snprintf(b + k, n - k, "  %.2s:%.2s", h, h + 2); }
}

static int coincide(const Contacto *c, char **palabras)
{
    static const char *const EN[] = { "CALL", "NAME", "QTH", "COUNTRY", "GRIDSQUARE", "BAND", "MODE", "SUBMODE", "NOTES", "COMMENT", "QSO_DATE", "FREQ" };
    for (; *palabras; palabras++) {
        int esta = !**palabras;
        for (guint k = 0; k < G_N_ELEMENTS(EN) && !esta; k++) {
            char *v = g_utf8_casefold(contacto_dar(c, EN[k]), -1);
            esta = strstr(v, *palabras) != NULL;
            g_free(v);
        }
        if (!esta) return 0;
    }
    return 1;
}

typedef struct { double t; int k; } Orden;
static int por_hora(const void *a, const void *b)
{
    const Orden *x = a, *y = b;
    if (isnan(x->t) || isnan(y->t)) return isnan(x->t) == isnan(y->t) ? y->k - x->k : isnan(x->t) ? 1 : -1;
    return x->t < y->t ? 1 : x->t > y->t ? -1 : y->k - x->k;
}

/* Los más nuevos primero. */
static void llenar_lista(void)
{
    char *b = g_utf8_casefold(gtk_entry_get_text(GTK_ENTRY(C.buscar)), -1), **pal = g_strsplit(b, " ", -1);
    int que = gtk_combo_box_get_active(GTK_COMBO_BOX(C.filtro)), n = 0;
    Orden *o = g_new(Orden, C.r.n + 1);
    for (int k = 0; k < C.r.n; k++) {
        const Contacto *c = &C.r.v[k];
        if ((que == 1 && contacto_es_escucha(c)) || (que == 2 && !contacto_es_escucha(c)) || !coincide(c, pal)) continue;
        o[n].k = k;
        o[n++].t = contacto_hora(c);
    }
    qsort(o, (size_t)n, sizeof *o, por_hora);
    int antes = C.llenando;
    C.llenando = 1;
    gtk_tree_view_set_model(GTK_TREE_VIEW(C.lista), NULL);
    gtk_list_store_clear(C.m);
    for (int k = 0; k < n; k++) {
        const Contacto *c = &C.r.v[o[k].k];
        char f[40] = "", fe[40];
        Hz hz = contacto_frecuencia(c);
        if (hz) texto_frecuencia(hz, f, sizeof f); else g_strlcpy(f, contacto_dar(c, "BAND"), sizeof f);
        fecha_visible(c, fe, sizeof fe);
        const char *nom = contacto_dar(c, "NAME");
        char *t = g_markup_printf_escaped("<b>%s</b>  %s  %s%s%s\n<small>%s%s%s</small>", contacto_dar(c, "CALL"), f, modo_visible(c), contacto_es_escucha(c) ? "  · " : "",
                                          contacto_es_escucha(c) ? _("escucha") : "", fe, *nom ? " · " : "", nom);
        gtk_list_store_insert_with_values(C.m, NULL, -1, L_TEXTO, t, L_INDICE, o[k].k, -1);
        g_free(t);
    }
    gtk_tree_view_set_model(GTK_TREE_VIEW(C.lista), GTK_TREE_MODEL(C.m));
    GtkTreeIter it;
    for (gboolean s = gtk_tree_model_get_iter_first(GTK_TREE_MODEL(C.m), &it); s; s = gtk_tree_model_iter_next(GTK_TREE_MODEL(C.m), &it)) {
        int k;
        gtk_tree_model_get(GTK_TREE_MODEL(C.m), &it, L_INDICE, &k, -1);
        if (k != C.cual) continue;
        GtkTreePath *p = gtk_tree_model_get_path(GTK_TREE_MODEL(C.m), &it);
        gtk_tree_selection_select_path(gtk_tree_view_get_selection(GTK_TREE_VIEW(C.lista)), p);
        gtk_tree_view_scroll_to_cell(GTK_TREE_VIEW(C.lista), p, NULL, FALSE, 0, 0);
        gtk_tree_path_free(p);
        break;
    }
    C.llenando = antes;
    char *q = n == C.r.n ? g_strdup_printf(_("Fichas: %d"), n) : g_strdup_printf(_("Fichas: %d de %d"), n, C.r.n);
    gtk_label_set_text(GTK_LABEL(C.cuantos), q);
    g_free(q);
    g_free(o);
    g_free(b);
    g_strfreev(pal);
}

/* ---- la ficha ---- */

static void poner(GtkWidget *e, const char *t) { gtk_entry_set_text(GTK_ENTRY(e), t); }
static char *sacar(GtkWidget *e) { return g_strstrip(g_strdup(gtk_entry_get_text(GTK_ENTRY(e)))); }
static GtkWidget *entrada_modo(void) { return gtk_bin_get_child(GTK_BIN(C.modo)); }

/* Cuántas veces ya se habló con ese indicativo, y a qué distancia está. */
static void poner_dato(void)
{
    if (C.llenando) return;
    GString *s = g_string_new(NULL);
    char *call = sacar(C.e[E_CALL]), *loc = sacar(C.e[E_LOC]);
    const Estacion *e = ajustes_estacion(&C.a->aj);
    double la, lo, mla = e ? e->lat : NAN, mlo = e ? e->lon : NAN;
    const char *mi = contacto_dar(&C.c, "MY_GRIDSQUARE");
    if (*mi && !locator_a_coord(mi, &mla, &mlo)) mla = NAN;
    if (*loc && !locator_a_coord(loc, &la, &lo)) g_string_append(s, _("Ese localizador no se entiende."));
    else if (*loc && isfinite(mla) && isfinite(mlo)) {
        double km = geo_distancia(mla, mlo, la, lo), r = geo_rumbo(mla, mlo, la, lo);
        g_string_append_printf(s, _("A %.0f km, rumbo %.0f° (por el camino largo, %.0f°)."), km, r, fmod(r + 180, 360));
    }
    int otros = 0, ult = -1;
    for (int k = 0; k < C.r.n && *call; k++) {
        if (k == C.cual || g_ascii_strcasecmp(contacto_dar(&C.r.v[k], "CALL"), call)) continue;
        otros++;
        if (ult < 0 || contacto_hora(&C.r.v[k]) > contacto_hora(&C.r.v[ult])) ult = k;
    }
    if (otros) {
        char f[40];
        fecha_visible(&C.r.v[ult], f, sizeof f);
        if (s->len) g_string_append_c(s, ' ');
        if (otros == 1) g_string_append_printf(s, _("Está en otra ficha, del %s."), f);
        else g_string_append_printf(s, _("Está en otras %d fichas; la última, del %s."), otros, f);
    }
    gtk_label_set_text(GTK_LABEL(C.dato), s->str);
    g_string_free(s, TRUE);
    char *f = sacar(C.frec);
    Hz hz = leer_frecuencia(f);
    const char *b = hz > 0 ? banda_adif(hz) : "";
    char *t = *b ? g_strdup_printf("%.*s %s", (int)strcspn(b, "mc"), b, b + strcspn(b, "mc")) : g_strdup(*f && hz <= 0 ? _("no se entiende") : *f ? _("fuera de las bandas de aficionados") : "");
    gtk_label_set_text(GTK_LABEL(C.banda), t);
    g_free(t);
    g_free(f);
    g_free(call);
    g_free(loc);
}

static void rotulos(void)
{
    int es = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(C.escucha));
    gtk_label_set_text_with_mnemonic(GTK_LABEL(C.rot_call), es ? _("_Indicativo o emisora:") : _("_Indicativo:"));
    gtk_label_set_text_with_mnemonic(GTK_LABEL(C.rot_env), es ? _("Mi _reporte (RST o SINPO):") : _("_Reporte enviado:"));
}

static void mostrar(void)
{
    char b[40];
    const char *v;
    int hay = C.cual != -2;
    if (hay) { gtk_widget_show(C.ficha); gtk_widget_hide(C.vacio); } else { gtk_widget_hide(C.ficha); gtk_widget_show(C.vacio); return; }
    C.llenando = 1;
    char *m = g_markup_printf_escaped("<big><b>%s</b></big>", C.cual == -1 ? _("Ficha nueva") : contacto_dar(&C.c, "CALL"));
    gtk_label_set_markup(GTK_LABEL(C.titulo), m);
    g_free(m);
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(contacto_es_escucha(&C.c) ? C.escucha : C.contacto), TRUE);
    for (int k = 0; k < N_E; k++) poner(C.e[k], contacto_dar(&C.c, CAMPO[k]));
    v = contacto_dar(&C.c, "QSO_DATE");
    if (strlen(v) == 8) { g_snprintf(b, sizeof b, "%.2s/%.2s/%.4s", v + 6, v + 4, v); v = b; }
    poner(C.fecha_e, v);
    for (int k = 0; k < 2; k++) {
        v = contacto_dar(&C.c, k ? "TIME_OFF" : "TIME_ON");
        if (strlen(v) == 4) { g_snprintf(b, sizeof b, "%.2s:%.2s", v, v + 2); v = b; }
        else if (strlen(v) == 6) { g_snprintf(b, sizeof b, "%.2s:%.2s:%.2s", v, v + 2, v + 4); v = b; }
        poner(k ? C.fin : C.hora, v);
    }
    Hz f = contacto_frecuencia(&C.c);
    poner(C.frec, f ? texto_frecuencia(f, b, sizeof b) : "");
    poner(entrada_modo(), modo_visible(&C.c));
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(C.qsl_env), g_ascii_toupper(contacto_dar(&C.c, "QSL_SENT")[0]) == 'Y');
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(C.qsl_rec), g_ascii_toupper(contacto_dar(&C.c, "QSL_RCVD")[0]) == 'Y');
    gtk_text_buffer_set_text(gtk_text_view_get_buffer(GTK_TEXT_VIEW(C.notas)), contacto_dar(&C.c, "NOTES"), -1);
    const char *mi = contacto_dar(&C.c, "MY_GRIDSQUARE"), *yo = contacto_dar(&C.c, "STATION_CALLSIGN");
    char *d = *mi || *yo ? g_strdup_printf(_("Desde %s"), *mi && *yo ? "" : *mi ? mi : yo) : g_strdup("");
    if (*mi && *yo) { g_free(d); char *j = g_strdup_printf("%s, %s", yo, mi); d = g_strdup_printf(_("Desde %s"), j); g_free(j); }
    gtk_label_set_text(GTK_LABEL(C.desde), d);
    g_free(d);
    gtk_widget_set_sensitive(C.b_borrar, C.cual >= 0);
    C.llenando = 0;
    rotulos();
    poner_dato();
}

/* La ficha como quedó escrita. Si algo no se entiende, devuelve qué, y en `donde` el campo. */
static const char *leer_ficha(Contacto *c, GtkWidget **donde)
{
    const char *falta = NULL;
    char f[9], h[7], *t;
    *c = contacto_copiar(&C.c);
#define FALTA(w, m) do { if (!falta) { falta = m; *donde = w; } } while (0)
    int es = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(C.escucha));
    if (es != contacto_es_escucha(c)) contacto_poner(c, "SWL", es ? "Y" : NULL);
    for (int k = 0; k < N_E; k++) {
        t = sacar(C.e[k]);
        if (k == E_CALL && !es) for (char *p = t; *p; p++) *p = g_ascii_toupper(*p);
        double la, lo;
        if (k == E_LOC && *t && !locator_a_coord(t, &la, &lo)) FALTA(C.e[k], _("Ese localizador no se entiende: tiene que ser como GF15 o GF15wc."));
        if (k == E_POT && *t) {
            for (char *p = t; *p; p++) if (*p == ',') *p = '.';
            char *fin;
            double w = g_ascii_strtod(t, &fin);
            if (*fin || !(w >= 0) || !isfinite(w)) FALTA(C.e[k], _("La potencia va en vatios, solo el número."));
        }
        if (k == E_CALL && !*t) FALTA(C.e[k], es ? _("Falta el indicativo o el nombre de la emisora.") : _("Falta el indicativo."));
        contacto_poner(c, CAMPO[k], t);
        g_free(t);
    }
    t = sacar(C.fecha_e);
    if (adif_fecha(t, f)) contacto_poner(c, "QSO_DATE", f); else FALTA(C.fecha_e, _("La fecha no se entiende: día/mes/año, por ejemplo 05/03/2026."));
    g_free(t);
    t = sacar(C.hora);
    if (adif_hora(t, h)) contacto_poner(c, "TIME_ON", h); else FALTA(C.hora, _("La hora no se entiende: por ejemplo 21:05, en UTC."));
    g_free(t);
    t = sacar(C.fin);
    if (!*t) contacto_poner(c, "TIME_OFF", NULL); else if (adif_hora(t, h)) contacto_poner(c, "TIME_OFF", h); else FALTA(C.fin, _("La hora no se entiende: por ejemplo 21:05, en UTC."));
    g_free(t);
    t = sacar(C.frec);
    Hz hz = *t ? leer_frecuencia(t) : 0;
    if (*t && hz <= 0) FALTA(C.frec, _("Esa frecuencia no se entiende. Por ejemplo: 7150, 14.2 MHz."));
    else if (hz != contacto_frecuencia(c)) contacto_poner_frecuencia(c, hz);
    g_free(t);
    t = sacar(entrada_modo());
    if (strcmp(t, modo_visible(c))) {
        guint k = 0;
        while (k < G_N_ELEMENTS(MODOS) && g_ascii_strcasecmp(MODOS[k].n, t)) k++;
        if (k == G_N_ELEMENTS(MODOS)) for (char *p = t; *p; p++) *p = g_ascii_toupper(*p);
        contacto_poner(c, "MODE", k < G_N_ELEMENTS(MODOS) ? MODOS[k].modo : t);
        contacto_poner(c, "SUBMODE", k < G_N_ELEMENTS(MODOS) ? MODOS[k].sub : NULL);
    }
    g_free(t);
    for (int k = 0; k < 2; k++) {
        const char *n = k ? "QSL_RCVD" : "QSL_SENT";
        int si = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(k ? C.qsl_rec : C.qsl_env));
        if (si != (g_ascii_toupper(contacto_dar(c, n)[0]) == 'Y')) contacto_poner(c, n, si ? "Y" : "N");
    }
    GtkTextBuffer *b = gtk_text_view_get_buffer(GTK_TEXT_VIEW(C.notas));
    GtkTextIter i0, i1;
    gtk_text_buffer_get_bounds(b, &i0, &i1);
    t = g_strchomp(gtk_text_buffer_get_text(b, &i0, &i1, FALSE));
    contacto_poner(c, "NOTES", t);
    g_free(t);
    return falta;
}

static int cambiada(void)
{
    if (C.cual == -2) return 0;
    Contacto c;
    GtkWidget *w;
    const char *falta = leer_ficha(&c, &w);
    int si = !contacto_igual(&c, &C.c);
    if (falta && C.cual >= 0) si = 1;
    if (C.cual == -1 && !*contacto_dar(&c, "CALL") && !*contacto_dar(&c, "NOTES") && !*contacto_dar(&c, "NAME")) si = 0;     /* una nueva sin empezar */
    contacto_liberar(&c);
    return si;
}

static void abrir(int k)
{
    contacto_liberar(&C.c);
    if (k >= 0) C.c = contacto_copiar(&C.r.v[k]);
    C.cual = k;
    mostrar();
}

/* 1 si quedó guardada. */
static int guardar(void)
{
    Contacto c;
    GtkWidget *w = NULL;
    if (C.cual == -2) return 1;
    const char *falta = leer_ficha(&c, &w);
    if (falta) {
        contacto_liberar(&c);
        avisar(GTK_MESSAGE_INFO, falta, NULL);
        gtk_widget_grab_focus(w);
        return 0;
    }
    int k = C.cual;
    Contacto antes = { NULL, 0 };
    if (k < 0) { registro_agregar(&C.r, c); k = C.r.n - 1; } else { antes = C.r.v[k]; C.r.v[k] = c; }
    if (!escribir()) {                              /* no quedó: se deja como estaba, con lo escrito en la ficha */
        if (C.cual < 0) registro_quitar(&C.r, k); else { contacto_liberar(&C.r.v[k]); C.r.v[k] = antes; }
        return 0;
    }
    contacto_liberar(&antes);
    abrir(-2);                                      /* guardada, la ficha se cierra */
    llenar_lista();
    if (gtk_widget_get_mapped(C.nuevo)) gtk_widget_grab_focus(C.nuevo);         /* Enter, y a la siguiente */
    app_estado(C.a, _("Ficha guardada."));
    return 1;
}

/* Antes de irse de la ficha. 1 si se puede seguir. */
static int soltar(void)
{
    if (!cambiada()) return 1;
    GtkWidget *d = gtk_message_dialog_new(GTK_WINDOW(C.a->win), GTK_DIALOG_MODAL, GTK_MESSAGE_QUESTION, GTK_BUTTONS_NONE, "%s", _("La ficha tiene cambios sin guardar."));
    gtk_dialog_add_buttons(GTK_DIALOG(d), _("_No guardar"), GTK_RESPONSE_NO, GTK_STOCK_CANCEL, GTK_RESPONSE_CANCEL, GTK_STOCK_SAVE, GTK_RESPONSE_YES, NULL);
    gtk_dialog_set_default_response(GTK_DIALOG(d), GTK_RESPONSE_YES);
    int r = gtk_dialog_run(GTK_DIALOG(d));
    gtk_widget_destroy(d);
    return r == GTK_RESPONSE_YES ? guardar() : r == GTK_RESPONSE_NO;
}

int contactos_puede_salir(void) { return soltar(); }
void contactos_guardar(void) { guardar(); }

static void ahora(char f[9], char h[7])
{
    time_t t = time(NULL);
    struct tm m;
    gmtime_r(&t, &m);
    strftime(f, 9, "%Y%m%d", &m);
    strftime(h, 7, "%H%M", &m);
}

int contactos_nuevo(App *a)
{
    if (!soltar()) { llenar_lista(); return 0; }
    const Estacion *e = ajustes_estacion(&a->aj);
    char f[9], h[7], l[12];
    int ult = -1;
    /* La frecuencia y el modo, los de la última ficha: lo común es seguir en la misma. */
    for (int k = 0; k < C.r.n; k++) { double t = contacto_hora(&C.r.v[k]); if (isfinite(t) && (ult < 0 || t >= contacto_hora(&C.r.v[ult]))) ult = k; }
    abrir(-1);
    ahora(f, h);
    contacto_poner(&C.c, "QSO_DATE", f);
    contacto_poner(&C.c, "TIME_ON", h);
    if (ult >= 0) {
        static const char *const IGUAL[] = { "FREQ", "BAND", "MODE", "SUBMODE", "TX_PWR", "SWL" };
        for (guint k = 0; k < G_N_ELEMENTS(IGUAL); k++) contacto_poner(&C.c, IGUAL[k], contacto_dar(&C.r.v[ult], IGUAL[k]));
    } else if (e && !e->aficionado) contacto_poner(&C.c, "SWL", "Y");
    if (e && isfinite(e->lat) && isfinite(e->lon)) contacto_poner(&C.c, "MY_GRIDSQUARE", coord_a_locator(e->lat, e->lon, 6, l, sizeof l));
    if (e && *e->indicativo) contacto_poner(&C.c, "STATION_CALLSIGN", e->indicativo);
    mostrar();
    C.llenando = 1;
    gtk_tree_selection_unselect_all(gtk_tree_view_get_selection(GTK_TREE_VIEW(C.lista)));
    C.llenando = 0;
    gtk_widget_grab_focus(C.e[E_CALL]);
    return 1;
}

void contactos_escucha(App *a, const char *emisora, Hz f, const char *lugar, const char *pais)
{
    char b[40];
    if (!contactos_nuevo(a)) return;
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(C.escucha), TRUE);
    poner(C.e[E_CALL], emisora);
    poner(C.e[E_LUGAR], lugar);
    poner(C.e[E_PAIS], pais);
    poner(C.frec, texto_frecuencia(f, b, sizeof b));
    poner(entrada_modo(), "AM");
    gtk_widget_grab_focus(C.e[E_RST_ENV]);
}

void contactos_estacion_cambio(void) { if (C.lista) poner_dato(); }

/* ---- importar y exportar ---- */

static char *elegir_archivo(App *a, int guardar_como, const char *titulo)
{
    GtkWidget *d = gtk_file_chooser_dialog_new(titulo, GTK_WINDOW(a->win), guardar_como ? GTK_FILE_CHOOSER_ACTION_SAVE : GTK_FILE_CHOOSER_ACTION_OPEN, GTK_STOCK_CANCEL,
                                               GTK_RESPONSE_CANCEL, guardar_como ? GTK_STOCK_SAVE : GTK_STOCK_OPEN, GTK_RESPONSE_OK, NULL);
    GtkFileFilter *f = gtk_file_filter_new(), *t = gtk_file_filter_new();
    gtk_file_filter_set_name(f, _("ADIF (.adi)"));
    gtk_file_filter_add_pattern(f, "*.[aA][dD][iI]");
    gtk_file_filter_add_pattern(f, "*.[aA][dD][iI][fF]");
    gtk_file_filter_set_name(t, _("Todos los archivos"));
    gtk_file_filter_add_pattern(t, "*");
    gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(d), f);
    gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(d), t);
    gtk_file_chooser_set_current_folder(GTK_FILE_CHOOSER(d), g_get_home_dir());
    if (guardar_como) { gtk_file_chooser_set_current_name(GTK_FILE_CHOOSER(d), "ionosphera.adi"); gtk_file_chooser_set_do_overwrite_confirmation(GTK_FILE_CHOOSER(d), TRUE); }
    char *r = gtk_dialog_run(GTK_DIALOG(d)) == GTK_RESPONSE_OK ? gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(d)) : NULL;
    gtk_widget_destroy(d);
    return r;
}

void contactos_importar(App *a)
{
    if (!soltar()) return;
    char *r = elegir_archivo(a, 0, _("Importar contactos"));
    if (!r) return;
    Registro n = { NULL, 0 };
    int mal = 0;
    if (registro_leer(&n, r, &mal) != 1 || !n.n) avisar(GTK_MESSAGE_WARNING, _("No encontré contactos en ese archivo. Tiene que ser ADIF, con extensión .adi."), r);
    else {
        int leidos = n.n, antes = C.r.n, sumados = registro_unir(&C.r, &n);
        if (sumados && !escribir()) { while (C.r.n > antes) registro_quitar(&C.r, C.r.n - 1); sumados = -1; }
        if (sumados >= 0) {
            char *t = g_strdup_printf(_("Leídos: %d. Agregados: %d."), leidos, sumados), *d = NULL;
            if (sumados < leidos) d = g_strdup_printf(_("Ya estaban: %d."), leidos - sumados);
            if (mal) { char *x = g_strdup_printf(_("%s Cortados en el archivo: %d."), d ? d : "", mal); g_free(d); d = g_strchug(x); }
            avisar(GTK_MESSAGE_INFO, t, d);
            g_free(t);
            g_free(d);
        }
        abrir(-2);
        llenar_lista();
    }
    registro_liberar(&n);
    g_free(r);
}

void contactos_exportar(App *a)
{
    if (!soltar()) return;
    if (!C.r.n) { avisar(GTK_MESSAGE_INFO, _("Todavía no hay fichas."), NULL); return; }
    char *r = elegir_archivo(a, 1, _("Exportar contactos"));
    if (!r) return;
    if (registro_guardar(&C.r, r, IONO_VERSION, 1)) app_estado(a, _("Exporté %d fichas. Las tildes van sin tilde, como pide ADIF."), C.r.n);
    else avisar(GTK_MESSAGE_ERROR, _("No se pudo escribir ese archivo."), r);
    g_free(r);
}

/* ---- señales ---- */

static void al_elegir(GtkTreeSelection *s, gpointer nada)
{
    GtkTreeIter it;
    int k;
    if (C.llenando || !gtk_tree_selection_get_selected(s, NULL, &it)) return;
    gtk_tree_model_get(GTK_TREE_MODEL(C.m), &it, L_INDICE, &k, -1);
    if (k == C.cual) return;
    if (soltar()) abrir(k);
    llenar_lista();                                 /* la selección vuelve a la que está abierta */
}

static void al_borrar(GtkButton *b, gpointer nada)
{
    if (C.cual < 0) return;
    char f[40];
    fecha_visible(&C.r.v[C.cual], f, sizeof f);
    GtkWidget *d = gtk_message_dialog_new(GTK_WINDOW(C.a->win), GTK_DIALOG_MODAL, GTK_MESSAGE_QUESTION, GTK_BUTTONS_NONE, _("¿Borrar la ficha de %s, del %s?"), contacto_dar(&C.r.v[C.cual], "CALL"), f);
    gtk_dialog_add_buttons(GTK_DIALOG(d), GTK_STOCK_CANCEL, GTK_RESPONSE_CANCEL, GTK_STOCK_DELETE, GTK_RESPONSE_OK, NULL);
    int r = gtk_dialog_run(GTK_DIALOG(d));
    gtk_widget_destroy(d);
    if (r != GTK_RESPONSE_OK) return;
    Contacto c = contacto_copiar(&C.r.v[C.cual]);
    registro_quitar(&C.r, C.cual);
    if (escribir()) contacto_liberar(&c); else registro_agregar(&C.r, c);
    abrir(-2);
    llenar_lista();
}

static void al_guardar(GtkButton *b, gpointer nada) { guardar(); }
static void al_descartar(GtkButton *b, gpointer nada) { if (C.cual == -1) abrir(-2); else abrir(C.cual); }
static void al_nuevo(GtkButton *b, App *a) { contactos_nuevo(a); }
static void al_buscar(GtkWidget *w, gpointer nada) { if (!C.llenando) llenar_lista(); }
static void al_escribir(GtkWidget *w, gpointer nada) { poner_dato(); }
static void al_tipo(GtkWidget *w, gpointer nada) { rotulos(); }
static void al_ahora(GtkButton *b, gpointer nada)
{
    char f[9], h[7], t[16];
    ahora(f, h);
    g_snprintf(t, sizeof t, "%.2s:%.2s", h, h + 2);
    if (b == g_object_get_data(G_OBJECT(C.fin), "ahora")) { poner(C.fin, t); return; }
    poner(C.hora, t);
    g_snprintf(t, sizeof t, "%.2s/%.2s/%.4s", f + 6, f + 4, f);
    poner(C.fecha_e, t);
}

/* ---- armar ---- */

GtkWidget *contactos_lista(App *a)
{
    GtkWidget *v = gtk_vbox_new(FALSE, 5), *h = gtk_hbox_new(FALSE, 5), *s = gtk_scrolled_window_new(NULL, NULL);
    C.a = a;
    GtkWidget *b = C.nuevo = gtk_button_new_with_mnemonic(_("_Ficha nueva"));
    gtk_widget_set_tooltip_text(b, _("Un contacto o una escucha (C)"));
    g_signal_connect(b, "clicked", G_CALLBACK(al_nuevo), a);
    C.filtro = gtk_combo_box_new_text();
    gtk_combo_box_append_text(GTK_COMBO_BOX(C.filtro), _("Todo"));
    gtk_combo_box_append_text(GTK_COMBO_BOX(C.filtro), _("Contactos"));
    gtk_combo_box_append_text(GTK_COMBO_BOX(C.filtro), _("Escuchas"));
    gtk_combo_box_set_active(GTK_COMBO_BOX(C.filtro), 0);
    g_signal_connect(C.filtro, "changed", G_CALLBACK(al_buscar), NULL);
    gtk_box_pack_start(GTK_BOX(h), b, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(h), C.filtro, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(v), h, FALSE, FALSE, 0);
    h = gtk_hbox_new(FALSE, 5);
    C.buscar = gtk_entry_new();
    gtk_widget_set_tooltip_text(C.buscar, _("Indicativo, nombre, lugar, banda, modo o notas"));
    GtkWidget *l = gtk_label_new_with_mnemonic(_("_Buscar:"));
    gtk_label_set_mnemonic_widget(GTK_LABEL(l), C.buscar);
    g_signal_connect(C.buscar, "changed", G_CALLBACK(al_buscar), NULL);
    gtk_box_pack_start(GTK_BOX(h), l, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(h), C.buscar, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(v), h, FALSE, FALSE, 0);

    C.m = gtk_list_store_new(L_COLUMNAS, G_TYPE_STRING, G_TYPE_INT);
    C.lista = gtk_tree_view_new_with_model(GTK_TREE_MODEL(C.m));
    gtk_tree_view_set_headers_visible(GTK_TREE_VIEW(C.lista), FALSE);
    gtk_tree_view_set_enable_search(GTK_TREE_VIEW(C.lista), FALSE);
    gtk_tree_view_set_rules_hint(GTK_TREE_VIEW(C.lista), TRUE);
    GtkCellRenderer *r = gtk_cell_renderer_text_new();
    g_object_set(r, "ypad", 3, "ellipsize", PANGO_ELLIPSIZE_END, NULL);
    GtkTreeViewColumn *col = gtk_tree_view_column_new_with_attributes("", r, "markup", L_TEXTO, NULL);
    gtk_tree_view_column_set_sizing(col, GTK_TREE_VIEW_COLUMN_FIXED);
    gtk_tree_view_append_column(GTK_TREE_VIEW(C.lista), col);
    gtk_tree_view_set_fixed_height_mode(GTK_TREE_VIEW(C.lista), TRUE);
    g_signal_connect(gtk_tree_view_get_selection(GTK_TREE_VIEW(C.lista)), "changed", G_CALLBACK(al_elegir), NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(s), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_shadow_type(GTK_SCROLLED_WINDOW(s), GTK_SHADOW_IN);
    gtk_container_add(GTK_CONTAINER(s), C.lista);
    gtk_box_pack_start(GTK_BOX(v), s, TRUE, TRUE, 0);
    C.cuantos = gtk_label_new("");
    gtk_misc_set_alignment(GTK_MISC(C.cuantos), 0, 0.5);
    gtk_box_pack_start(GTK_BOX(v), C.cuantos, FALSE, FALSE, 0);
    return v;
}

static GtkWidget *renglon(GtkWidget *t, int fila, int col, const char *rot, GtkWidget *w, int ancho)
{
    GtkWidget *l = gtk_label_new_with_mnemonic(rot);
    gtk_misc_set_alignment(GTK_MISC(l), 0, 0.5);
    gtk_label_set_mnemonic_widget(GTK_LABEL(l), GTK_IS_ENTRY(w) || GTK_IS_COMBO_BOX(w) ? w : gtk_container_get_children(GTK_CONTAINER(w))->data);
    gtk_table_attach(GTK_TABLE(t), l, (guint)col, (guint)col + 1, (guint)fila, (guint)fila + 1, GTK_FILL, 0, 6, 4);
    gtk_table_attach(GTK_TABLE(t), w, (guint)col + 1, (guint)(col + 1 + ancho), (guint)fila, (guint)fila + 1, GTK_EXPAND | GTK_FILL, 0, 6, 4);
    return l;
}

static GtkWidget *campo(int ancho, const char *ayuda, gboolean mira)
{
    GtkWidget *e = gtk_entry_new();
    gtk_entry_set_width_chars(GTK_ENTRY(e), ancho);
    gtk_widget_set_tooltip_text(e, ayuda);
    g_signal_connect(e, "activate", G_CALLBACK(al_guardar), NULL);
    if (mira) g_signal_connect(e, "changed", G_CALLBACK(al_escribir), NULL);
    return e;
}

static GtkWidget *con_boton(GtkWidget *e, const char *rot)
{
    GtkWidget *h = gtk_hbox_new(FALSE, 4), *b = gtk_button_new_with_label(rot);
    g_signal_connect(b, "clicked", G_CALLBACK(al_ahora), NULL);
    g_object_set_data(G_OBJECT(e), "ahora", b);
    gtk_box_pack_start(GTK_BOX(h), e, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(h), b, FALSE, FALSE, 0);
    return h;
}

GtkWidget *contactos_pagina(App *a)
{
    GtkWidget *todo = gtk_vbox_new(FALSE, 0), *v = C.ficha = gtk_vbox_new(FALSE, 6), *h, *t = gtk_table_new(8, 4, FALSE);
    gtk_container_set_border_width(GTK_CONTAINER(todo), 10);
    C.vacio = gtk_label_new(_("Elegí una ficha de la lista, o empezá una nueva."));
    gtk_box_pack_start(GTK_BOX(todo), C.vacio, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(todo), v, TRUE, TRUE, 0);

    h = gtk_hbox_new(FALSE, 14);
    C.titulo = gtk_label_new(NULL);
    gtk_misc_set_alignment(GTK_MISC(C.titulo), 0, 0.5);
    C.contacto = gtk_radio_button_new_with_mnemonic(NULL, _("C_ontacto"));
    C.escucha = gtk_radio_button_new_with_mnemonic_from_widget(GTK_RADIO_BUTTON(C.contacto), _("_Escucha"));
    gtk_widget_set_tooltip_text(C.escucha, _("Lo oíste, pero no hablaste"));
    g_signal_connect(C.escucha, "toggled", G_CALLBACK(al_tipo), NULL);
    C.desde = gtk_label_new("");
    gtk_misc_set_alignment(GTK_MISC(C.desde), 1, 0.5);
    gtk_box_pack_start(GTK_BOX(h), C.titulo, FALSE, FALSE, 6);
    gtk_box_pack_start(GTK_BOX(h), C.contacto, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(h), C.escucha, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(h), C.desde, TRUE, TRUE, 6);
    gtk_box_pack_start(GTK_BOX(v), h, FALSE, FALSE, 0);

    for (int k = 0; k < N_E; k++) C.e[k] = campo(12, NULL, k == E_CALL || k == E_LOC);
    gtk_widget_set_tooltip_text(C.e[E_LOC], _("El de la otra estación, de 4 o 6 caracteres"));
    gtk_widget_set_tooltip_text(C.e[E_POT], _("En vatios"));
    C.fecha_e = campo(10, _("Día/mes/año"), FALSE);
    C.hora = campo(8, _("Tiempo universal (UTC)"), FALSE);
    C.fin = campo(8, _("Tiempo universal (UTC). Opcional"), FALSE);
    C.frec = campo(12, _("En kHz, o con su unidad: 7150, 14.2 MHz"), TRUE);
    C.modo = gtk_combo_box_entry_new_text();
    for (guint k = 0; k < G_N_ELEMENTS(MODOS); k++) gtk_combo_box_append_text(GTK_COMBO_BOX(C.modo), MODOS[k].n);
    gtk_entry_set_width_chars(GTK_ENTRY(entrada_modo()), 8);
    g_signal_connect(entrada_modo(), "activate", G_CALLBACK(al_guardar), NULL);
    C.banda = gtk_label_new("");
    gtk_misc_set_alignment(GTK_MISC(C.banda), 0, 0.5);

    C.rot_call = renglon(t, 0, 0, _("_Indicativo:"), C.e[E_CALL], 1);
    renglon(t, 0, 2, _("_Nombre:"), C.e[E_NOMBRE], 1);
    renglon(t, 1, 0, _("Fecha (UTC):"), C.fecha_e, 1);
    renglon(t, 1, 2, _("_Lugar:"), C.e[E_LUGAR], 1);
    renglon(t, 2, 0, _("_Hora (UTC):"), con_boton(C.hora, _("Ahora")), 1);
    renglon(t, 2, 2, _("_País:"), C.e[E_PAIS], 1);
    renglon(t, 3, 0, _("_Terminó (UTC):"), con_boton(C.fin, _("Ahora")), 1);
    renglon(t, 3, 2, _("Lo_calizador:"), C.e[E_LOC], 1);
    h = gtk_hbox_new(FALSE, 6);
    gtk_box_pack_start(GTK_BOX(h), C.frec, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(h), C.banda, TRUE, TRUE, 0);
    renglon(t, 4, 0, _("_Frecuencia:"), h, 1);
    renglon(t, 4, 2, _("_Modo:"), C.modo, 1);
    C.rot_env = renglon(t, 5, 0, _("_Reporte enviado:"), C.e[E_RST_ENV], 1);
    renglon(t, 5, 2, _("Reporte reci_bido:"), C.e[E_RST_REC], 1);
    renglon(t, 6, 0, _("Mi potencia (_W):"), C.e[E_POT], 1);
    h = gtk_hbox_new(FALSE, 10);
    C.qsl_env = gtk_check_button_new_with_mnemonic(_("en_viada"));
    C.qsl_rec = gtk_check_button_new_with_mnemonic(_("recibi_da"));
    gtk_box_pack_start(GTK_BOX(h), C.qsl_env, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(h), C.qsl_rec, FALSE, FALSE, 0);
    renglon(t, 6, 2, _("QSL:"), h, 1);
    gtk_widget_set_size_request(C.rot_call, 176, -1);           /* para que no se mueva todo al pasar a «Escucha» */
    gtk_box_pack_start(GTK_BOX(v), t, FALSE, FALSE, 0);
    C.dato = gtk_label_new("");
    gtk_misc_set_alignment(GTK_MISC(C.dato), 0, 0.5);
    gtk_misc_set_padding(GTK_MISC(C.dato), 6, 2);
    gtk_label_set_ellipsize(GTK_LABEL(C.dato), PANGO_ELLIPSIZE_END);
    gtk_box_pack_start(GTK_BOX(v), C.dato, FALSE, FALSE, 0);

    GtkWidget *l = gtk_label_new_with_mnemonic(_("No_tas:")), *s = gtk_scrolled_window_new(NULL, NULL);
    gtk_misc_set_alignment(GTK_MISC(l), 0, 0.5);
    gtk_misc_set_padding(GTK_MISC(l), 6, 0);
    C.notas = gtk_text_view_new();
    gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(C.notas), GTK_WRAP_WORD_CHAR);
    gtk_text_view_set_accepts_tab(GTK_TEXT_VIEW(C.notas), FALSE);
    gtk_label_set_mnemonic_widget(GTK_LABEL(l), C.notas);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(s), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_shadow_type(GTK_SCROLLED_WINDOW(s), GTK_SHADOW_IN);
    gtk_container_add(GTK_CONTAINER(s), C.notas);
    gtk_box_pack_start(GTK_BOX(v), l, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(v), s, TRUE, TRUE, 0);

    h = gtk_hbox_new(FALSE, 6);
    C.b_borrar = gtk_button_new_with_mnemonic(_("Borrar…"));
    C.b_descartar = gtk_button_new_with_mnemonic(_("Descartar"));
    C.b_guardar = gtk_button_new_with_mnemonic(_("Guardar"));
    gtk_widget_set_tooltip_text(C.b_guardar, _("Guardar la ficha (Ctrl+S, o Enter en un campo)"));
    gtk_widget_set_tooltip_text(C.b_descartar, _("Volver a como estaba"));
    g_signal_connect(C.b_borrar, "clicked", G_CALLBACK(al_borrar), NULL);
    g_signal_connect(C.b_descartar, "clicked", G_CALLBACK(al_descartar), NULL);
    g_signal_connect(C.b_guardar, "clicked", G_CALLBACK(al_guardar), NULL);
    gtk_box_pack_start(GTK_BOX(h), C.b_borrar, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(h), C.b_guardar, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(h), C.b_descartar, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(v), h, FALSE, FALSE, 0);

    leer_registro();
    gtk_widget_show_all(todo);
    gtk_widget_set_no_show_all(C.ficha, TRUE);
    gtk_widget_set_no_show_all(C.vacio, TRUE);
    llenar_lista();
    mostrar();
    return todo;
}
