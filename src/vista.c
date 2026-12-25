/* Ionosphera — la regla de bandas: cada plan en su carril, uno debajo del otro, sobre la misma escala de frecuencias.
 * La escala es logarítmica: así entran de la onda larga a las microondas, y de cerca es casi lineal.
 * Copyright (C) 2026 Santiago Roland, Sculptor Astro Soft. GPL v3 o posterior. */
#include "app.h"
#include "i18n.h"

#include <gdk/gdkkeysyms.h>
#include <math.h>
#include <string.h>

#define F_MIN 100000.0            /* 100 kHz */
#define F_MAX 100000000000.0      /* 100 GHz */
#define ANCHO_MIN 2000.0          /* lo más cerca: 2 kHz de punta a punta */
#define REGLA 30
#define TITULO 20
#define NOMBRES 14             /* el renglón de los nombres que no entran en su bloque */
#define ALTO_BANDA 26
#define ALTO_TRAMO 30
#define SEPARA 16

static int ancho(App *a) { return a->area->allocation.width > 1 ? a->area->allocation.width : 1; }
static double x_de(App *a, double f) { return (log(f) - a->v0) / (a->v1 - a->v0) * ancho(a); }
static double f_de(App *a, double x) { return exp(a->v0 + x / ancho(a) * (a->v1 - a->v0)); }

/* 1, 2 o 5 por una potencia de diez, no menor que v. */
static double redondo(double v)
{
    double p = pow(10, floor(log10(v))), m = v / p;
    return (m <= 1.0001 ? 1 : m <= 2.0001 ? 2 : m <= 5.0001 ? 5 : 10) * p;
}

/* ---- qué se ve ---- */

static void poner(App *a, double v0, double v1)
{
    double min = log(F_MIN), max = log(F_MAX), medio = (v0 + v1) / 2;
    double corto = 2 * asinh(ANCHO_MIN / 2 / exp(medio));      /* e^(m+d/2) − e^(m−d/2) = ANCHO_MIN */
    if (v1 - v0 < corto) { v0 = medio - corto / 2; v1 = medio + corto / 2; }
    if (v1 - v0 > max - min) { v0 = min; v1 = max; }
    if (v0 < min) { v1 += min - v0; v0 = min; }
    if (v1 > max) { v0 -= v1 - max; v1 = max; }
    a->v0 = v0;
    a->v1 = v1;
    if (a->area) gtk_widget_queue_draw(a->area);
}

void vista_mostrar(App *a, Hz desde, Hz hasta)
{
    double l0 = log((double)desde), l1 = log((double)hasta), m = (l1 - l0) * 0.12;
    poner(a, l0 - m, l1 + m);
}

void vista_zoom(App *a, double factor, double x)
{
    double c = a->v0 + x * (a->v1 - a->v0), n = (a->v1 - a->v0) * factor;
    poner(a, c - x * n, c + (1 - x) * n);
}

void vista_correr(App *a, double parte)
{
    double d = parte * (a->v1 - a->v0);
    poner(a, a->v0 + d, a->v1 + d);
}

const char *carril_titulo(const App *a, int c)
{
    return c == CARRIL_UIT ? _("Radiodifusión (UIT)") : c == CARRIL_IARU ? _("Recomendado (IARU)")
         : a->carril[c].propio ? _("Tu plan") : _("Permitido en tu país");
}

/* ---- dibujo ---- */

typedef struct { double r, g, b; } Color;

/* De noche, todo en rojos: se distinguen por el brillo y por el texto. */
static Color color_modos(unsigned m, int noche)
{
    static const struct { unsigned bit; Color dia; double rojo; } C[] = {
        { MODO_GUARDA, { 0.62, 0.62, 0.62 }, 0.10 }, { MODO_TODOS, { 0.96, 0.84, 0.55 }, 0.42 }, { MODO_ATV, { 0.86, 0.66, 0.80 }, 0.36 },
        { MODO_FM | MODO_DV, { 0.76, 0.70, 0.90 }, 0.32 }, { MODO_SSB | MODO_AM, { 0.97, 0.74, 0.58 }, 0.37 }, { MODO_DIGI, { 0.66, 0.84, 0.66 }, 0.27 },
        { MODO_CW, { 0.62, 0.78, 0.95 }, 0.20 } };
    for (guint k = 0; k < G_N_ELEMENTS(C); k++)
        if (m & C[k].bit) return noche ? (Color){ C[k].rojo, 0, 0 } : C[k].dia;
    return noche ? (Color){ 0.12, 0, 0 } : (Color){ 0.90, 0.90, 0.88 };
}

static void tinta(App *a, cairo_t *cr, double fuerza)
{
    if (a->aj.nocturna) cairo_set_source_rgb(cr, 0.35 + 0.5 * fuerza, 0, 0);
    else { double v = 0.55 * (1 - fuerza) + 0.08; cairo_set_source_rgb(cr, v, v, v + 0.04); }
}

/* Un texto; devuelve su ancho. En x se centra si `centro`. No dibuja si no entra en `lugar` (0: siempre). */
static double escribir(App *a, cairo_t *cr, const char *t, double x, double y, int tam, int centro, double lugar, gboolean negrita)
{
    PangoLayout *l = gtk_widget_create_pango_layout(a->area, t);
    PangoFontDescription *d = pango_font_description_copy(pango_context_get_font_description(gtk_widget_get_pango_context(a->area)));
    pango_font_description_set_absolute_size(d, tam * PANGO_SCALE);
    if (negrita) pango_font_description_set_weight(d, PANGO_WEIGHT_BOLD);
    pango_layout_set_font_description(l, d);
    int w, h;
    pango_layout_get_pixel_size(l, &w, &h);
    if (lugar <= 0 || w + 4 <= lugar) {
        cairo_move_to(cr, centro ? x - w / 2.0 : x, y - h / 2.0);
        pango_cairo_show_layout(cr, l);
    } else w = 0;
    pango_font_description_free(d);
    g_object_unref(l);
    return w;
}

static void marca(App *a, cairo_t *cr, double f, double *ultimo, int con_texto)
{
    double x = floor(x_de(a, f)) + 0.5;
    char t[40];
    if (x < 0 || x > ancho(a)) return;
    tinta(a, cr, con_texto ? 0.6 : 0.1);
    cairo_set_line_width(cr, 1);
    cairo_move_to(cr, x, con_texto ? REGLA - 9 : REGLA - 5);
    cairo_line_to(cr, x, REGLA);
    cairo_stroke(cr);
    if (!con_texto || x < *ultimo) return;
    tinta(a, cr, 1);
    double w = escribir(a, cr, texto_frecuencia((Hz)(f + 0.5), t, sizeof t), x, 10, 11, 1, 0, FALSE);
    *ultimo = x + w + 14;
}

static void dibujar_regla(App *a, cairo_t *cr)
{
    double f0 = exp(a->v0), f1 = exp(a->v1), ultimo = 34;
    if (f1 / f0 < 6) {                              /* de cerca: un paso parejo */
        double paso = redondo((f1 - f0) * 105 / ancho(a)), chico = paso / 5;
        for (double f = ceil(f0 / chico) * chico; f <= f1; f += chico) marca(a, cr, f, &ultimo, 0);
        for (double f = ceil(f0 / paso) * paso; f <= f1; f += paso) marca(a, cr, f, &ultimo, 1);
    } else {                                        /* de lejos: 1, 2, 3 y 5 de cada década */
        int lejos = f1 / f0 > 3000;
        for (double p = pow(10, floor(log10(f0))); p <= f1; p *= 10)
            for (int m = 1; m < 10; m++)
                marca(a, cr, m * p, &ultimo, m == 1 || (!lejos && (m == 2 || m == 3 || m == 5)) || (lejos && m == 3));
    }
    tinta(a, cr, 0.4);
    cairo_move_to(cr, 0, REGLA + 0.5);
    cairo_line_to(cr, ancho(a), REGLA + 0.5);
    cairo_stroke(cr);
}

/* Devuelve si entró el texto. */
static int bloque(App *a, cairo_t *cr, const Fila *f, double y, double alto, Color c, const char *largo, const char *corto, int rayado)
{
    double x0 = x_de(a, (double)f->desde), x1 = x_de(a, (double)f->hasta);
    if (x1 < 0 || x0 > ancho(a)) return 1;
    double x = MAX(x0, -2), w = MIN(x1, ancho(a) + 2) - x;
    if (w < 1.5) w = 1.5;                           /* una banda angosta se ve igual, como una raya */
    cairo_rectangle(cr, x, y, w, alto);
    cairo_set_source_rgb(cr, c.r, c.g, c.b);
    cairo_fill_preserve(cr);
    if (rayado && w > 6) {                          /* rayado: servicio secundario, o banda de guarda */
        cairo_save(cr);
        cairo_clip_preserve(cr);
        cairo_path_t *borde = cairo_copy_path(cr);
        cairo_new_path(cr);
        for (double d = floor(x / 8) * 8 - alto; d < x + w; d += 8) { cairo_move_to(cr, d, y + alto); cairo_line_to(cr, d + alto, y); }
        if (a->aj.nocturna) cairo_set_source_rgba(cr, 0, 0, 0, 0.45); else cairo_set_source_rgba(cr, 1, 1, 1, 0.5);
        cairo_set_line_width(cr, 2);
        cairo_stroke(cr);
        cairo_restore(cr);
        cairo_append_path(cr, borde);
        cairo_path_destroy(borde);
    }
    if (w > 4) {
        if (a->aj.nocturna) cairo_set_source_rgb(cr, 0.45, 0, 0); else cairo_set_source_rgba(cr, 0, 0, 0, 0.35);
        cairo_set_line_width(cr, 1);
        cairo_stroke(cr);
    } else cairo_new_path(cr);
    double v0 = MAX(x0, 0), v1 = MIN(x1, ancho(a));      /* el texto, en el medio de lo que se ve */
    if (a->aj.nocturna) cairo_set_source_rgb(cr, 1, 0.25, 0.2); else cairo_set_source_rgb(cr, 0.08, 0.08, 0.12);
    if (v1 - v0 < 5) return 0;
    if (escribir(a, cr, largo, (v0 + v1) / 2, y + alto / 2, 11, 1, v1 - v0, FALSE) > 0) return 1;
    return corto && *corto && escribir(a, cr, corto, (v0 + v1) / 2, y + alto / 2, 11, 1, v1 - v0, FALSE) > 0;
}

static double dibujar_carril(App *a, cairo_t *cr, int c, double y)
{
    Carril *k = &a->carril[c];
    int noche = a->aj.nocturna, tramos = 0;
    tinta(a, cr, 1);
    double w = escribir(a, cr, carril_titulo(a, c), 6, y + TITULO / 2.0, 12, 0, 0, TRUE);
    tinta(a, cr, 0.5);
    if (k->hay == 1) {
        const Pais *pa = pais_buscar(k->codigo);
        char *t = c == CARRIL_PAIS && !k->propio && pa ? g_strdup(pais_nombre(pa, i18n_lang()))
                : k->plan.region && !k->propio ? g_strdup_printf(_("Región %d de la UIT"), k->plan.region) : g_strdup(k->plan.nombre);
        escribir(a, cr, t, 18 + w, y + TITULO / 2.0, 11, 0, 0, FALSE);
        g_free(t);
    }
    y += TITULO;
    if (k->hay != 1) {
        char *t;
        const Estacion *e = ajustes_estacion(&a->aj);
        if (k->hay < 0) t = g_strdup_printf(_("No se pudo leer: %s"), k->err);
        else if (!e) t = g_strdup(_("Decí dónde está tu estación para verlo."));
        else if (c == CARRIL_PAIS) t = g_strdup_printf(_("No hay plan de %s. Podés cargar uno desde el menú Archivo."), pais_nombre(pais_buscar(e->pais), i18n_lang()));
        else t = g_strdup_printf(_("Todavía no está el de la Región %d."), pais_buscar(e->pais)->region);
        tinta(a, cr, 0.45);
        escribir(a, cr, t, 6, y + ALTO_BANDA / 2.0, 11, 0, 0, FALSE);
        g_free(t);
        return y + ALTO_BANDA + SEPARA;
    }
    const Plan *p = &k->plan;
    Color base = noche ? (Color){ c == CARRIL_UIT ? 0.30 : 0.22, 0, 0 }
               : c == CARRIL_UIT ? (Color){ 0.90, 0.80, 0.52 } : (Color){ 0.70, 0.78, 0.88 };
    double libre = 0;
    y += NOMBRES;
    for (int i = 0; i < p->n; i++) {
        const Fila *f = &p->filas[i];
        if (f->es_tramo) { tramos = 1; continue; }
        const char *b = texto_banda(f->banda);
        double m = (x_de(a, (double)f->desde) + x_de(a, (double)f->hasta)) / 2;
        char *largo = g_strdup_printf("%s · %s", b, texto_servicio(f->servicio));
        int entro = bloque(a, cr, f, y, ALTO_BANDA, base, largo, b, f->estado == ESTADO_SECUNDARIO);
        g_free(largo);
        if (!entro && m > 0 && m < ancho(a) && m - 4 * (double)g_utf8_strlen(b, -1) > libre) {
            tinta(a, cr, 0.75);
            double t = escribir(a, cr, b, m, y - NOMBRES / 2.0, 10, 1, 0, FALSE);
            libre = m + t / 2 + 3;
        }
    }
    y += ALTO_BANDA;
    if (tramos) {
        y += 3;
        for (int i = 0; i < p->n; i++) {
            const Fila *f = &p->filas[i];
            if (!f->es_tramo) continue;
            double x0 = x_de(a, (double)f->desde), x1 = x_de(a, (double)f->hasta);
            if (x1 < 0 || x0 > ancho(a)) continue;
            char *m = texto_modos(f->modos);
            bloque(a, cr, f, y, ALTO_TRAMO, color_modos(f->modos, noche), m, NULL, f->modos == MODO_GUARDA);
            g_free(m);
        }
        y += ALTO_TRAMO;
    }
    return y + SEPARA;
}

static void leyenda(App *a, cairo_t *cr, double y)
{
    static const unsigned M[] = { MODO_CW, MODO_DIGI, MODO_SSB, MODO_FM | MODO_DV, MODO_ATV, MODO_TODOS, MODO_GUARDA };
    double x = 8;
    for (guint k = 0; k < G_N_ELEMENTS(M); k++) {
        Color c = color_modos(M[k], a->aj.nocturna);
        char *t = M[k] == MODO_GUARDA ? g_strdup(_("guarda")) : texto_modos(M[k]);
        cairo_rectangle(cr, x + 0.5, y - 5.5, 12, 11);
        cairo_set_source_rgb(cr, c.r, c.g, c.b);
        cairo_fill_preserve(cr);
        tinta(a, cr, 0.3);
        cairo_set_line_width(cr, 1);
        cairo_stroke(cr);
        tinta(a, cr, 0.7);
        x += 18 + escribir(a, cr, t, x + 17, y, 11, 0, 0, FALSE) + 14;
        g_free(t);
    }
    tinta(a, cr, 0.7);
    escribir(a, cr, _("Rayado: servicio secundario, que no puede interferir al primario"), 8, y + 17, 11, 0, 0, FALSE);
}

static void raya(App *a, cairo_t *cr, Hz f, double fuerza, double abajo)
{
    double x = floor(x_de(a, (double)f)) + 0.5;
    if (!f || x < 0 || x > ancho(a)) return;
    if (a->aj.nocturna) cairo_set_source_rgba(cr, 1, 0.2, 0.1, fuerza); else cairo_set_source_rgba(cr, 0.8, 0.1, 0.05, fuerza);
    cairo_set_line_width(cr, 1.4);
    cairo_move_to(cr, x, REGLA - 9);
    cairo_line_to(cr, x, abajo);
    cairo_stroke(cr);
}

static gboolean al_dibujar(GtkWidget *w, GdkEventExpose *e, App *a)
{
    cairo_t *cr = gdk_cairo_create(w->window);
    gdk_cairo_region(cr, e->region);
    cairo_clip(cr);
    if (a->aj.nocturna) cairo_set_source_rgb(cr, 0.03, 0, 0); else cairo_set_source_rgb(cr, 1, 1, 1);
    cairo_paint(cr);
    dibujar_regla(a, cr);
    double y = REGLA + SEPARA;
    for (int c = 0; c < N_CARRILES; c++) y = dibujar_carril(a, cr, c, y);
    leyenda(a, cr, y + 6);
    raya(a, cr, a->cursor, 0.9, y - SEPARA / 2.0);
    raya(a, cr, a->encima, 0.35, y - SEPARA / 2.0);
    cairo_destroy(cr);
    return TRUE;
}

/* ---- la ficha ---- */

static void frec_a_frec(GString *s, Hz a, Hz b)
{
    char x[40], y[40];
    g_string_append_printf(s, "%s – %s", texto_frecuencia(a, x, sizeof x), texto_frecuencia(b, y, sizeof y));
}

char *vista_ficha(App *a, Hz f)
{
    GString *s = g_string_new(NULL);
    const Estacion *e = ajustes_estacion(&a->aj);
    for (int c = 0; c < N_CARRILES; c++) {
        const Carril *k = &a->carril[c];
        char *t = g_markup_printf_escaped("%s<b>%s</b>\n", c ? "\n\n" : "", carril_titulo(a, c));
        g_string_append(s, t);
        g_free(t);
        if (k->hay != 1) { g_string_append(s, k->hay < 0 ? _("No se pudo leer el plan.") : _("Sin plan.")); continue; }
        const Fila *b = plan_banda(&k->plan, f), *r = plan_tramo(&k->plan, f);
        if (!b) { g_string_append(s, _("Fuera de sus bandas.")); continue; }
        char *m = g_markup_printf_escaped("%s, %s%s\n", texto_banda(b->banda), texto_servicio(b->servicio),
            b->estado == ESTADO_PRIMARIO ? _(", primario") : b->estado == ESTADO_SECUNDARIO ? _(", secundario") : "");
        g_string_append(s, m);
        g_free(m);
        frec_a_frec(s, b->desde, b->hasta);
        if (*b->nota) {
            char *n = texto_nota(b->nota), *q = g_markup_printf_escaped("\n<small>%s</small>", n);
            g_string_append(s, q);
            g_free(n); g_free(q);
        }
        if (r) {
            char *n = texto_modos(r->modos), *q = g_markup_printf_escaped("\n<i>%s</i>", *n ? n : _("sin modo fijado"));
            g_string_append(s, q);
            g_free(n); g_free(q);
            if (r->ancho_hz) g_string_append_printf(s, _(", hasta %d Hz de ancho"), r->ancho_hz);
            g_string_append(s, "\n");
            frec_a_frec(s, r->desde, r->hasta);
            if (*r->nota) {
                n = texto_nota(r->nota);
                q = g_markup_printf_escaped("\n<small>%s</small>", n);
                g_string_append(s, q);
                g_free(n); g_free(q);
            }
        }
        if (c == CARRIL_PAIS && e && e->aficionado && *e->categoria) {
            Potencia w = plan_potencia(&k->plan, f, e->categoria);
            char *q = NULL;
            if (w.watts > 0) q = g_markup_printf_escaped(_("\n<b>%s: hasta %g W %s</b>"), e->categoria, w.watts, _(w.medida));
            else if (w.watts == 0) q = g_markup_printf_escaped(_("\n<b>%s: no puede transmitir acá</b>"), e->categoria);
            if (q) g_string_append(s, q);
            g_free(q);
        }
    }
    /* Desde América se oyen emisoras adentro de los 40 m: allá esa parte es de radiodifusión. */
    if (f >= 7200000 && f < 7300000 && a->carril[CARRIL_UIT].hay == 1 && a->carril[CARRIL_UIT].plan.region == 2) {
        char *q = g_markup_escape_text(_("De 7200 a 7300 kHz, en las regiones 1 y 3 es de radiodifusión: se pueden oír emisoras de esos lugares."), -1);
        g_string_append_printf(s, "\n\n<small>%s</small>", q);
        g_free(q);
    }
    return g_string_free(s, FALSE);
}

/* ---- el mouse ---- */

/* La frecuencia de un punto, con las cifras que da la escala: ni más ni menos. */
static Hz frec_en(App *a, double x)
{
    double f = f_de(a, CLAMP(x, 0, ancho(a))), paso = redondo(MAX(f * (a->v1 - a->v0) / ancho(a) / 2, 1));
    return (Hz)(floor(f / paso + 0.5) * paso + 0.5);
}

static void refrescar(App *a, Hz f)
{
    char t[40];
    if (!f) return;
    char *m = vista_ficha(a, f), *todo = g_strdup_printf("<big><b>%s</b></big>\n\n%s", texto_frecuencia(f, t, sizeof t), m);
    gtk_label_set_markup(GTK_LABEL(a->ficha), todo);
    g_free(m);
    g_free(todo);
}

static gboolean al_apretar(GtkWidget *w, GdkEventButton *e, App *a)
{
    gtk_widget_grab_focus(w);
    if (e->button != 1) return FALSE;
    if (e->type == GDK_2BUTTON_PRESS) { vista_zoom(a, 0.4, e->x / ancho(a)); a->arrastrando = 0; return TRUE; }
    a->arrastrando = 1;
    a->movido = 0;
    a->arrastre_x = e->x;
    a->arrastre_v0 = a->v0;
    return TRUE;
}

static gboolean al_soltar(GtkWidget *w, GdkEventButton *e, App *a)
{
    if (e->button != 1 || !a->arrastrando) return FALSE;
    a->arrastrando = 0;
    if (!a->movido) app_elegir(a, frec_en(a, e->x));
    return TRUE;
}

static gboolean al_mover(GtkWidget *w, GdkEventMotion *e, App *a)
{
    if (a->arrastrando) {
        double d = e->x - a->arrastre_x, l = a->v1 - a->v0;
        if (fabs(d) > 4) a->movido = 1;
        if (a->movido) { double v = a->arrastre_v0 - d / ancho(a) * l; poner(a, v, v + l); }
    }
    a->encima = frec_en(a, e->x);
    refrescar(a, a->encima);
    gtk_widget_queue_draw(w);
    return TRUE;
}

static gboolean al_salir(GtkWidget *w, GdkEventCrossing *e, App *a)
{
    a->encima = 0;
    refrescar(a, a->cursor);
    gtk_widget_queue_draw(w);
    return FALSE;
}

static gboolean al_rodar(GtkWidget *w, GdkEventScroll *e, App *a)
{
    if (e->direction == GDK_SCROLL_LEFT || (e->direction == GDK_SCROLL_UP && e->state & GDK_SHIFT_MASK)) vista_correr(a, -0.12);
    else if (e->direction == GDK_SCROLL_RIGHT || (e->direction == GDK_SCROLL_DOWN && e->state & GDK_SHIFT_MASK)) vista_correr(a, 0.12);
    else vista_zoom(a, e->direction == GDK_SCROLL_UP ? 0.8 : 1.25, e->x / ancho(a));
    return TRUE;
}

static gboolean al_teclear(GtkWidget *w, GdkEventKey *e, App *a)
{
    if (e->state & (GDK_CONTROL_MASK | GDK_MOD1_MASK)) return FALSE;
    switch (e->keyval) {
    case GDK_Left:  case GDK_KP_Left:  vista_correr(a, -0.15); return TRUE;
    case GDK_Right: case GDK_KP_Right: vista_correr(a, 0.15); return TRUE;
    case GDK_Up:    case GDK_KP_Up:    vista_zoom(a, 0.75, 0.5); return TRUE;
    case GDK_Down:  case GDK_KP_Down:  vista_zoom(a, 1.33, 0.5); return TRUE;
    }
    return FALSE;
}

GtkWidget *vista_crear(App *a)
{
    GtkWidget *w = a->area = gtk_drawing_area_new();
    gtk_widget_set_size_request(w, 420, 430);
    GTK_WIDGET_SET_FLAGS(w, GTK_CAN_FOCUS);
    gtk_widget_add_events(w, GDK_BUTTON_PRESS_MASK | GDK_BUTTON_RELEASE_MASK | GDK_POINTER_MOTION_MASK | GDK_LEAVE_NOTIFY_MASK | GDK_SCROLL_MASK | GDK_KEY_PRESS_MASK);
    g_signal_connect(w, "expose-event", G_CALLBACK(al_dibujar), a);
    g_signal_connect(w, "button-press-event", G_CALLBACK(al_apretar), a);
    g_signal_connect(w, "button-release-event", G_CALLBACK(al_soltar), a);
    g_signal_connect(w, "motion-notify-event", G_CALLBACK(al_mover), a);
    g_signal_connect(w, "leave-notify-event", G_CALLBACK(al_salir), a);
    g_signal_connect(w, "scroll-event", G_CALLBACK(al_rodar), a);
    g_signal_connect(w, "key-press-event", G_CALLBACK(al_teclear), a);
    return w;
}
