/* Ionosphera — la pestaña «Antenas»: medidas para cortar, y las cuentas de la línea y de la potencia.
 * Copyright (C) 2026 Santiago Roland, Sculptor Astro Soft. GPL v3 o posterior. */
#include "antenas.h"
#include "i18n.h"
#include "../core/antena.h"

#include <math.h>
#include <string.h>

enum { E_FREC, E_DIAM, E_FACTOR, E_VEL, E_DIR, E_REF, E_POT, E_PERD, E_GAN, N_E };

static struct {
    App       *a;
    GtkWidget *tipo, *e[N_E], *area, *medidas, *linea, *roe, *pire;
    int        ok, cual;
    Antena     r;
} T;

static const char *const NOMBRE[N_ANTENAS] = { N_("Dipolo de media onda"), N_("V invertida, 120° en el vértice"), N_("V invertida, 90° en el vértice"), N_("Vertical ¼ de onda, 4 radiales horizontales"),
    N_("Vertical ¼ de onda, 4 radiales a 45°"), N_("Cuadro de onda completa"), N_("Delta de onda completa"), N_("Yagi de 3 elementos"), N_("Yagi de 5 elementos") };

static double numero(int k)
{
    char *t = g_strdelimit(g_strstrip(g_strdup(gtk_entry_get_text(GTK_ENTRY(T.e[k])))), ",", '.'), *fin;
    double v = g_ascii_strtod(t, &fin);
    if (fin == t || *fin) v = NAN;
    g_free(t);
    return v;
}

static void metros(char *b, size_t n, double m)
{
    if (m >= 1) g_snprintf(b, n, "%.2f m", m); else g_snprintf(b, n, "%.1f cm", m * 100);
    if (m < 0.1) g_snprintf(b, n, "%.1f mm", m * 1000);
}

/* ---- el dibujo ---- */

static void tinta(cairo_t *cr, double f)
{
    if (T.a->aj.nocturna) cairo_set_source_rgb(cr, 0.1 + 0.75 * f, 0, 0); else cairo_set_source_rgb(cr, 1 - 0.92 * f, 1 - 0.92 * f, 1 - 0.88 * f);
}
static void metal(cairo_t *cr) { if (T.a->aj.nocturna) cairo_set_source_rgb(cr, 1, 0.2, 0.2); else cairo_set_source_rgb(cr, 0.72, 0.38, 0.14); }

static void texto(cairo_t *cr, const char *t, double x, double y, double ax)
{
    PangoLayout *l = gtk_widget_create_pango_layout(T.area, t);
    int w, h;
    pango_layout_get_pixel_size(l, &w, &h);
    cairo_move_to(cr, floor(x - ax * w), floor(y - h / 2.0));
    pango_cairo_show_layout(cr, l);
    g_object_unref(l);
}

/* Una cota: la línea con sus topes, y el largo escrito al costado. */
static void cota(cairo_t *cr, double x0, double y0, double x1, double y1, double m)
{
    char b[24];
    double d = hypot(x1 - x0, y1 - y0), ux = (y1 - y0) / d * 5, uy = -(x1 - x0) / d * 5;
    tinta(cr, 0.55);
    cairo_set_line_width(cr, 1);
    cairo_move_to(cr, x0, y0); cairo_line_to(cr, x1, y1);
    cairo_move_to(cr, x0 - ux, y0 - uy); cairo_line_to(cr, x0 + ux, y0 + uy);
    cairo_move_to(cr, x1 - ux, y1 - uy); cairo_line_to(cr, x1 + ux, y1 + uy);
    cairo_stroke(cr);
    metros(b, sizeof b, m);
    tinta(cr, 0.95);
    if (fabs(x1 - x0) > 20 && fabs(y1 - y0) > 20) texto(cr, b, (x0 + x1) / 2 + 8, (y0 + y1) / 2 - 10, 0);
    else if (fabs(x1 - x0) >= fabs(y1 - y0)) texto(cr, b, (x0 + x1) / 2, (y0 + y1) / 2 + 13, 0.5); else texto(cr, b, (x0 + x1) / 2 + 9, (y0 + y1) / 2, 0);
}

static void alimentacion(cairo_t *cr, double x, double y)
{
    cairo_new_path(cr);
    cairo_arc(cr, x, y, 5, 0, 2 * G_PI);
    tinta(cr, 0);
    cairo_fill_preserve(cr);
    tinta(cr, 1);
    cairo_set_line_width(cr, 1.6);
    cairo_stroke(cr);
}

static void trazo(cairo_t *cr, double x0, double y0, double x1, double y1) { cairo_move_to(cr, x0, y0); cairo_line_to(cr, x1, y1); cairo_stroke(cr); }

static gboolean al_dibujar(GtkWidget *w, GdkEventExpose *e, gpointer nada)
{
    cairo_t *cr = gdk_cairo_create(w->window);
    double an = w->allocation.width, al = w->allocation.height, cx = floor(an / 2), cy = floor(al / 2), L, m = MIN(an - 60, 520);
    const Antena *r = &T.r;
    tinta(cr, 0);
    cairo_paint(cr);
    if (!T.ok) { cairo_destroy(cr); return TRUE; }
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
#define ALAMBRE() do { metal(cr); cairo_set_line_width(cr, 3); } while (0)
    if (T.cual == A_DIPOLO) {
        ALAMBRE();
        trazo(cr, cx - m / 2, cy - 10, cx + m / 2, cy - 10);
        alimentacion(cr, cx, cy - 10);
        cota(cr, cx - m / 2, cy + 14, cx, cy + 14, r->largo / 2);
        cota(cr, cx, cy + 14, cx + m / 2, cy + 14, r->largo / 2);
    } else if (T.cual == A_UVE120 || T.cual == A_UVE90) {
        double a = (T.cual == A_UVE120 ? 60 : 45) * G_PI / 180;
        L = MIN((al - 70) / cos(a), m / 2 / sin(a));
        double x = L * sin(a), y = L * cos(a), y0 = floor((al - y) / 2) - 8;
        ALAMBRE();
        trazo(cr, cx, y0, cx - x, y0 + y);
        trazo(cr, cx, y0, cx + x, y0 + y);
        alimentacion(cr, cx, y0);
        cota(cr, cx + 10 * cos(a), y0 - 10 * sin(a), cx + x + 10 * cos(a), y0 + y - 10 * sin(a), r->largo / 2);
        cota(cr, cx - x, y0 + y + 12, cx + x, y0 + y + 12, r->largo * sin(a));
    } else if (T.cual == A_PLANO0 || T.cual == A_PLANO45) {
        double c = T.cual == A_PLANO45 ? G_PI / 4 : 0;
        L = c > 0 ? (al - 50) / (1 + sin(c) + 0.2) : MIN(al - 60, 150);
        double y0 = c > 0 ? 20 + L : cy + L / 2;
        metal(cr);
        cairo_set_line_width(cr, 2);
        for (int k = 0; k < 4; k++) {                  /* los radiales, en perspectiva */
            double q = k * G_PI / 2 + 0.35, x = L * cos(c) * cos(q), z = L * cos(c) * sin(q) * 0.3;
            trazo(cr, cx, y0, cx + x, y0 + L * sin(c) + z);
        }
        ALAMBRE();
        trazo(cr, cx, y0, cx, y0 - L);
        alimentacion(cr, cx, y0);
        cota(cr, cx + 16, y0 - 6, cx + 16, y0 - L, r->largo);
    } else if (T.cual == A_CUADRO || T.cual == A_DELTA) {
        int d = T.cual == A_DELTA;
        L = al - 56;
        double lado = d ? L / 0.866 : L, y0 = 14 + L;
        ALAMBRE();
        cairo_move_to(cr, cx - lado / 2, y0);
        cairo_line_to(cr, cx + lado / 2, y0);
        if (d) cairo_line_to(cr, cx, y0 - L); else { cairo_line_to(cr, cx + lado / 2, y0 - L); cairo_line_to(cr, cx - lado / 2, y0 - L); }
        cairo_close_path(cr);
        cairo_stroke(cr);
        alimentacion(cr, cx, y0);
        cota(cr, cx - lado / 2, y0 + 14, cx + lado / 2, y0 + 14, r->largo / (d ? 3 : 4));
    } else {
        double px = MIN(m / r->largo, (al - 76) / r->elemento[0]), x0 = cx - r->largo * px / 2, yb = 22 + r->elemento[0] * px / 2;
        tinta(cr, 0.35);
        cairo_set_line_width(cr, 2);
        trazo(cr, x0 - 8, yb, x0 + r->largo * px + 8, yb);
        for (int k = 0; k < r->n; k++) {
            char b[24];
            double x = x0 + r->lugar[k] * px, h = r->elemento[k] * px / 2;
            ALAMBRE();
            trazo(cr, x, yb - h, x, yb + h);
            if (k == 1) alimentacion(cr, x, yb);
            metros(b, sizeof b, r->elemento[k]);
            tinta(cr, 0.95);
            texto(cr, b, x, yb - r->elemento[0] * px / 2 - 11, 0.5);
            if (k) cota(cr, x0 + r->lugar[k - 1] * px + 2, yb + r->elemento[0] * px / 2 + 12, x - 2, yb + r->elemento[0] * px / 2 + 12, r->lugar[k] - r->lugar[k - 1]);
        }
    }
    cairo_destroy(cr);
    return TRUE;
}

/* ---- las cuentas ---- */

static void poner(GtkWidget *l, GString *s) { gtk_label_set_markup(GTK_LABEL(l), s->str); g_string_free(s, TRUE); }

static void calcular(void)
{
    static const char *const ELEMENTO[] = { N_("Reflector"), N_("Excitado"), N_("Director 1"), N_("Director 2"), N_("Director 3") };
    if (!T.pire) return;
    char b[24], c[24], *f_ = g_strdup(gtk_entry_get_text(GTK_ENTRY(T.e[E_FREC])));
    Hz f = leer_frecuencia(f_);
    g_free(f_);
    T.cual = gtk_combo_box_get_active(GTK_COMBO_BOX(T.tipo));
    gtk_widget_set_sensitive(T.e[E_FACTOR], T.cual < A_YAGI3);
    double d = numero(E_DIAM), k = numero(E_FACTOR), v = numero(E_VEL);
    if (T.cual >= A_YAGI3) k = 1;
    int r = antena_calcular(T.cual, f, d, k, &T.r);
    T.ok = r == 1;
    GString *s = g_string_new(NULL);
    if (f <= 0) g_string_append(s, _("Falta la frecuencia: por ejemplo 7100, 14.2 MHz."));
    else if (!(d > 0)) g_string_append(s, _("Falta el diámetro del conductor, en milímetros."));
    else if (r == 0) g_string_append(s, _("El acortamiento va de 0.8 a 1; con alambre desnudo es 1."));
    else if (r < 0) {
        double o = 299792458.0 / (double)f * 1000;
        if (T.cual < A_YAGI3) g_string_append_printf(s, _("Con ese diámetro no hay cálculo. En esta frecuencia vale de %.2g a %.3g mm."), o / 1e6, o / 100);
        else g_string_append_printf(s, _("Con ese diámetro no hay cálculo. En esta frecuencia, la Yagi vale de %.2g a %.3g mm."), o / 2000, o / 100);
    } else {
        const Antena *a = &T.r;
        metros(b, sizeof b, a->largo);
        if (T.cual <= A_UVE90) { metros(c, sizeof c, a->largo / 2); g_string_append_printf(s, _("<b>Largo total: %s</b>, cada rama %s"), b, c); }
        else if (T.cual <= A_PLANO45) g_string_append_printf(s, _("<b>Irradiante: %s</b>, y cada radial igual"), b);
        else if (T.cual <= A_DELTA) { metros(c, sizeof c, a->largo / (T.cual == A_DELTA ? 3 : 4)); g_string_append_printf(s, _("<b>Perímetro: %s</b>, cada lado %s"), b, c); }
        else for (int j = 0; j < a->n; j++) {
            metros(b, sizeof b, a->elemento[j]);
            metros(c, sizeof c, a->lugar[j]);
            if (j) g_string_append_c(s, '\n');
            if (j) g_string_append_printf(s, _("%s: <b>%s</b>, a %s del reflector"), _(ELEMENTO[j]), b, c); else g_string_append_printf(s, "%s: <b>%s</b>", _(ELEMENTO[j]), b);
        }
        if (T.cual >= A_YAGI3) g_string_append_printf(s, _("\nGanancia %.1f dBi (%.1f dBd), adelante/atrás %.0f dB"), a->dbi, a->dbi - 2.15, a->atras_db);
        g_string_append_printf(s, _("\nEn resonancia, unos %.0f Ω"), a->ohms);
        double x = a->ohms > 50 ? a->ohms / 50 : 50 / a->ohms;
        if (x > 1.6) g_string_append_printf(s, _(": con cable de 50 Ω, ROE %.1f; hace falta adaptar"), x); else g_string_append_printf(s, _(": con cable de 50 Ω, ROE %.1f"), x);
        metros(b, sizeof b, a->onda);
        g_string_append_printf(s, _("\nLongitud de onda: %s"), b);
    }
    poner(T.medidas, s);

    s = g_string_new(NULL);
    if (f > 0 && v > 0 && v <= 1) {
        metros(b, sizeof b, linea_largo(f, 0.25, v));
        metros(c, sizeof c, linea_largo(f, 0.5, v));
        g_string_append_printf(s, _("¼ de onda: <b>%s</b>\n½ onda: <b>%s</b>"), b, c);
    } else g_string_append(s, _("Entre 0 y 1: está en la hoja del cable."));
    poner(T.linea, s);

    s = g_string_new(NULL);
    double x = roe(numero(E_DIR), numero(E_REF)), pr = perdida_retorno(numero(E_DIR), numero(E_REF));
    if (isnan(x)) g_string_append(s, " "); else if (isinf(x)) g_string_append(s, _("ROE <b>infinita</b>: vuelve todo"));
    else if (isinf(pr)) g_string_append(s, _("ROE <b>1.00</b>: no vuelve nada")); else g_string_append_printf(s, _("ROE <b>%.2f</b>, pérdida de retorno %.1f dB"), x, pr);
    poner(T.roe, s);

    s = g_string_new(NULL);
    x = pire(numero(E_POT), numero(E_PERD), numero(E_GAN));
    if (isnan(x)) g_string_append(s, " "); else g_string_append_printf(s, _("PIRE <b>%.4g W</b>; PRA (sobre un dipolo) %.4g W"), x, x / pow(10, 0.215));
    poner(T.pire, s);
    gtk_widget_queue_draw(T.area);
}

static void al_cambiar(GtkWidget *w, gpointer nada) { calcular(); }
void antenas_redibujar(void) { if (T.area) gtk_widget_queue_draw(T.area); }

/* ---- armar ---- */

static void fila(GtkWidget *t, int n, const char *rot, int k, const char *v, const char *ayuda)
{
    GtkWidget *l = gtk_label_new_with_mnemonic(rot);
    T.e[k] = gtk_entry_new();
    gtk_entry_set_width_chars(GTK_ENTRY(T.e[k]), 9);
    gtk_entry_set_text(GTK_ENTRY(T.e[k]), v);
    gtk_widget_set_tooltip_text(T.e[k], ayuda);
    gtk_label_set_mnemonic_widget(GTK_LABEL(l), T.e[k]);
    gtk_misc_set_alignment(GTK_MISC(l), 0, 0.5);
    g_signal_connect(T.e[k], "changed", G_CALLBACK(al_cambiar), NULL);
    gtk_table_attach(GTK_TABLE(t), l, 0, 1, (guint)n, (guint)n + 1, GTK_EXPAND | GTK_FILL, 0, 4, 2);
    gtk_table_attach(GTK_TABLE(t), T.e[k], 1, 2, (guint)n, (guint)n + 1, 0, 0, 4, 2);
}

static GtkWidget *rotulo(void)
{
    GtkWidget *l = gtk_label_new(NULL);
    gtk_misc_set_alignment(GTK_MISC(l), 0, 0);
    gtk_misc_set_padding(GTK_MISC(l), 4, 2);
    gtk_label_set_selectable(GTK_LABEL(l), TRUE);
    gtk_widget_set_can_focus(l, FALSE);
    return l;
}

static GtkWidget *cuadro(GtkWidget *v, const char *titulo, int filas, GtkWidget **res)
{
    GtkWidget *f = gtk_frame_new(titulo), *b = gtk_vbox_new(FALSE, 2), *t = gtk_table_new((guint)filas, 2, FALSE);
    gtk_container_set_border_width(GTK_CONTAINER(b), 5);
    gtk_container_add(GTK_CONTAINER(f), b);
    gtk_box_pack_start(GTK_BOX(b), t, FALSE, FALSE, 0);
    if (res) { *res = rotulo(); gtk_label_set_line_wrap(GTK_LABEL(*res), TRUE); gtk_widget_set_size_request(*res, 264, -1); gtk_box_pack_start(GTK_BOX(b), *res, FALSE, FALSE, 0); }
    gtk_box_pack_start(GTK_BOX(v), f, FALSE, FALSE, 0);
    return t;
}

GtkWidget *antenas_crear(App *a)
{
    GtkWidget *h = gtk_hbox_new(FALSE, 10), *iz = gtk_vbox_new(FALSE, 8), *de = gtk_vbox_new(FALSE, 8), *t, *l;
    T.a = a;
    gtk_container_set_border_width(GTK_CONTAINER(h), 8);
    T.tipo = gtk_combo_box_new_text();
    for (int k = 0; k < N_ANTENAS; k++) gtk_combo_box_append_text(GTK_COMBO_BOX(T.tipo), _(NOMBRE[k]));
    gtk_combo_box_set_active(GTK_COMBO_BOX(T.tipo), 0);
    g_signal_connect(T.tipo, "changed", G_CALLBACK(al_cambiar), NULL);
    t = cuadro(iz, _("El conductor"), 3, NULL);
    fila(t, 0, _("_Frecuencia:"), E_FREC, "7100 kHz", _("En kHz, o con su unidad: 7150, 14.2 MHz"));
    fila(t, 1, _("_Diámetro (mm):"), E_DIAM, "2", _("Del alambre o del caño, sin la aislación"));
    fila(t, 2, _("Acorta_miento:"), E_FACTOR, "1", _("1 si el alambre está desnudo. La aislación acorta la antena; cuánto, depende del forro: se sabe midiendo la primera"));
    t = cuadro(iz, _("El cable"), 1, &T.linea);
    fila(t, 0, _("Factor de _velocidad:"), E_VEL, "0.66", _("De la hoja del cable: 0.66 es lo habitual con polietileno macizo"));
    t = cuadro(iz, _("ROE con un vatímetro"), 2, &T.roe);
    fila(t, 0, _("Potencia di_recta (W):"), E_DIR, "", NULL);
    fila(t, 1, _("Potencia re_flejada (W):"), E_REF, "", NULL);
    t = cuadro(iz, _("Potencia irradiada"), 3, &T.pire);
    fila(t, 0, _("Pote_ncia (W):"), E_POT, "", NULL);
    fila(t, 1, _("_Pérdida de la línea (dB):"), E_PERD, "", NULL);
    fila(t, 2, _("_Ganancia (dBi):"), E_GAN, "", _("Un dipolo en el vacío tiene 2.15 dBi"));
    gtk_box_pack_start(GTK_BOX(h), iz, FALSE, FALSE, 0);

    T.area = gtk_drawing_area_new();
    gtk_widget_set_size_request(T.area, 380, 210);
    g_signal_connect(T.area, "expose-event", G_CALLBACK(al_dibujar), NULL);
    T.medidas = rotulo();
    gtk_label_set_line_wrap(GTK_LABEL(T.medidas), TRUE);
    gtk_widget_set_size_request(T.medidas, 500, -1);
    gtk_box_pack_start(GTK_BOX(de), T.tipo, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(de), T.area, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(de), T.medidas, FALSE, FALSE, 0);
    l = gtk_label_new(NULL);
    char *m = g_markup_printf_escaped("<small><i>%s</i></small>", _("Calculado con NEC-2 en el vacío. El suelo, el mástil y lo que haya cerca lo corren: cortá un poco más largo y ajustá midiendo. En las Yagi, los elementos van aislados del soporte y sin pasar por adentro de metal."));
    gtk_label_set_markup(GTK_LABEL(l), m);
    g_free(m);
    gtk_label_set_line_wrap(GTK_LABEL(l), TRUE);
    gtk_misc_set_alignment(GTK_MISC(l), 0, 0);
    gtk_widget_set_size_request(l, 500, -1);
    gtk_box_pack_start(GTK_BOX(de), l, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(h), de, TRUE, TRUE, 0);
    calcular();
    return h;
}
