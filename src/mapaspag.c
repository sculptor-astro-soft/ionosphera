/* Ionosphera — los mapas del servicio propagation-model: MUF de ahora y pronosticada, absorción y aurora.
 *
 * El servicio calcula lo que es igual para todos, y de acá se piden los mapas enteros: nunca la ubicación. Puede ser una
 * dirección de internet o una carpeta de esta PC, para quien lo corre en su casa. Lo que llega de internet queda guardado
 * y se ve sin conexión, siempre con su hora. Si el servicio avisa que no hay dato, no se muestra el anterior.
 * Copyright (C) 2026 Santiago Roland, Sculptor Astro Soft. GPL v3 o posterior. */
#include "mapaspag.h"
#include "climapag.h"
#include "i18n.h"
#include "mundo.h"
#include "red.h"
#include "../core/clima.h"
#include "../core/geo.h"
#include "../core/malla.h"

#include <math.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include "../core/sas_compat.h"

enum { ABSORCION, MUF, MUF_PRON, AURORA, DRAP, N_MAPAS };
#define PASO_H 3
#define N_HORAS 17                    /* de 0 a 48 */
#define VENCE (3 * 3600)              /* s: un mapa «de ahora» más viejo que esto se avisa */

typedef struct { double v; unsigned char c[3]; } Color;
/* Un solo recorrido de oscuro a claro: se entiende también en gris y no depende de distinguir el rojo del verde. */
static const Color C_MUF[] = { { 4, { 32, 18, 58 } }, { 8, { 62, 32, 112 } }, { 12, { 58, 72, 150 } }, { 16, { 40, 116, 152 } }, { 21, { 42, 154, 134 } }, { 28, { 128, 190, 88 } }, { 36, { 246, 226, 80 } } },
    /* Hasta 2 % va el color del fondo: OVATION trae 1 % suelto sobre el ecuador, donde no hay aurora. */
    C_AURORA[] = { { 0, { 12, 16, 28 } }, { 2, { 12, 16, 28 } }, { 5, { 14, 44, 46 } }, { 20, { 20, 110, 70 } }, { 50, { 90, 200, 90 } }, { 75, { 225, 230, 100 } }, { 100, { 250, 250, 220 } } },
    C_ABS[] = { { 0, { 18, 24, 38 } }, { 5, { 70, 28, 60 } }, { 10, { 140, 42, 60 } }, { 15, { 205, 84, 42 } }, { 25, { 245, 160, 50 } }, { 35, { 255, 240, 170 } } };
static const double N_MUF[] = { 7, 10, 14, 18, 21, 25, 28 }, N_AURORA[] = { 10, 30, 50, 70, 90 }, N_ABS[] = { 3, 7, 10, 14, 21, 28 };

static const struct { const char *campo, *archivo, *guardado, *unidad; const Color *color; int n_color; const double *nivel; int n_nivel; } MAPA[N_MAPAS] = {
    { NULL, NULL, NULL, NULL, NULL, 0, NULL, 0 },
    { "muf3000", "ahora/f2.json", "muf.json", "MHz", C_MUF, 7, N_MUF, 7 },
    { "muf3000", "pronostico/f2.json", "muf-pronostico.json", "MHz", C_MUF, 7, N_MUF, 7 },
    { "aurora", "ahora/aurora.json", "aurora.json", "%", C_AURORA, 7, N_AURORA, 5 },
    { "haf", "ahora/absorcion.json", "absorcion.json", "MHz", C_ABS, 6, N_ABS, 6 } };

static struct {
    App       *a;
    GtkWidget *combo, *hora, *area;
    int        cual, plazo;           /* plazo: 0 a N_HORAS − 1, de a PASO_H */
    int        aviso;                 /* −1: el servicio dice que no hay dato; 0: no se encontró; 1: hay */
    Malla      m, fof2;
    char       corrida[20];           /* la del pronóstico guardado */
    double     inicio;                /* cuándo empieza esa corrida; NAN si no hay */
    char      *leido;                 /* de qué archivo salió lo que se ve, y de cuándo es */
    time_t     fecha;
    GdkPixbuf *dibujo;                /* el mapa ya pintado, para no hacerlo en cada expose */
    int        pendientes, fallas, pedidas;
    char       bajando[20];           /* la corrida que se está bajando */
    Marco      marco;
    int        sinc;
} P;

/* ---- de dónde salen ---- */

static const char *servicio(void)
{
    const char *s = g_getenv("IONO_SERVICIO");         /* para las pruebas */
    return s && *s ? s : P.a->aj.servicio;
}

static int es_url(const char *s) { return !strncmp(s, "https://", 8) || !strncmp(s, "http://", 7); }

static char *en_servicio(const char *archivo)
{
    char *s = g_strdup(servicio()), *r;
    for (size_t n = strlen(s); n > 1 && s[n - 1] == '/'; n--) s[n - 1] = 0;
    r = g_strconcat(s, "/ionosfera/", archivo, NULL);
    if (!es_url(s) && !g_file_test(r, G_FILE_TEST_EXISTS)) {       /* también vale elegir la carpeta de adentro */
        g_free(r);
        r = g_strconcat(s, "/", archivo, NULL);
    }
    g_free(s);
    return r;
}

static char *en_cache(const char *nombre)
{
    char base[700];
    return g_build_filename(sas_user_cache_dir(base, sizeof base), "ionosphera", "mapas", nombre, NULL);
}

static char *remoto_hora(const char *corrida, int k) { return g_strdup_printf("pronostico/%s/f2.f%03d.json", corrida, k * PASO_H); }

/* El archivo que hay que leer para un mapa; `k`, la hora del pronóstico, o −1. */
static char *ruta(int cual, int k)
{
    char *r, *n;
    if (es_url(servicio())) {
        n = k >= 0 ? g_strdup_printf("muf-f%03d.json", k * PASO_H) : g_strdup(MAPA[cual].guardado);
        r = en_cache(n);
    } else {
        n = k >= 0 ? remoto_hora(P.corrida, k) : g_strdup(MAPA[cual].archivo);
        r = en_servicio(n);
    }
    g_free(n);
    return r;
}

/* ---- leer ---- */

static void soltar_dibujo(void)
{
    if (P.dibujo) g_object_unref(P.dibujo);
    P.dibujo = NULL;
}

static double de_corrida(const char *c)                  /* «20261227T00Z» */
{
    char t[40];
    if (strlen(c) != 12) return NAN;
    g_snprintf(t, sizeof t, "%.4s-%.2s-%.2sT%.2s:00:00Z", c, c + 4, c + 6, c + 9);
    return leer_hora(t);
}

static void leer_corrida(void)
{
    char *r = ruta(MUF_PRON, -1);
    JVal *j = json_load(r);
    P.corrida[0] = 0;
    P.inicio = NAN;
    P.aviso = 0;
    if (j) {
        const char *c = json_str(json_get(j, "corrida"), "");
        if (strcmp(json_str(json_get(j, "estado"), ""), "ok")) P.aviso = json_get(j, "estado") ? -1 : 0;
        else if (isfinite(de_corrida(c))) { g_strlcpy(P.corrida, c, sizeof P.corrida); P.inicio = de_corrida(c); }
        json_free(j);
    }
    g_free(r);
}

/* Lee lo elegido. Sin `aunque`, solo si el archivo cambió. */
static void leer(int aunque)
{
    if (P.cual == ABSORCION) return;
    if (P.cual == MUF_PRON) leer_corrida();
    int falta = P.cual == MUF_PRON && !P.corrida[0];
    char *r = falta ? g_strdup("") : ruta(P.cual, P.cual == MUF_PRON ? P.plazo : -1);
    struct stat st;
    int esta = !falta && stat(r, &st) == 0;
    if (!aunque && esta && P.leido && !strcmp(P.leido, r) && P.fecha == st.st_mtime) { P.aviso = P.m.nlat ? 1 : -1; g_free(r); return; }
    malla_liberar(&P.m);
    malla_liberar(&P.fof2);
    soltar_dibujo();
    g_free(P.leido);
    P.leido = r;
    P.fecha = esta ? st.st_mtime : 0;
    if (!falta) P.aviso = 0;
    JVal *j = esta ? json_load(r) : NULL;
    if (j) {
        P.aviso = malla_leer(&P.m, j, MAPA[P.cual].campo);
        if (P.aviso == 1 && P.cual == MUF_PRON && strcmp(P.m.corrida, P.corrida)) { malla_liberar(&P.m); P.aviso = 0; }       /* quedó de otra corrida */
        else if (P.aviso == 1 && P.cual <= MUF_PRON) malla_leer(&P.fof2, j, "fof2");
        json_free(j);
    }
}

static void redibujar(void) { if (P.area) gtk_widget_queue_draw(P.area); }

/* Pone el control en la próxima hora de la corrida guardada. */
static void hora_de_ahora(void)
{
    leer_corrida();
    if (!isfinite(P.inicio)) return;
    P.plazo = (int)CLAMP(ceil(((double)time(NULL) - P.inicio) / 3600 / PASO_H), 0, N_HORAS - 1);
    P.sinc = 1;
    gtk_range_set_value(GTK_RANGE(P.hora), P.plazo);
    P.sinc = 0;
}

/* ---- bajar ---- */

static int sirve(const char *r, gpointer d)
{
    JVal *j = json_load(r);
    int ok = j && json_str(json_get(j, "estado"), NULL) != NULL;
    if (ok && d && strcmp(json_str(json_get(j, "corrida"), ""), P.bajando)) ok = 0;
    if (j) json_free(j);
    return ok;
}

static void contar(int ok)
{
    if (!ok) P.fallas++;
    if (--P.pendientes > 0) return;
    if (P.fallas) app_estado(P.a, P.fallas == P.pedidas ? _("No se pudo bajar el mapa: ¿hay conexión con el servicio?") : _("Faltaron algunas horas del pronóstico."));
    else app_estado(P.a, " ");
}

static void al_bajar(int ok, gpointer d)
{
    contar(ok);
    leer(1);
    redibujar();
}

/* Primero llega la lista. Las horas se piden si la corrida es nueva o si alguna falta. */
static void al_bajar_lista(int ok, gpointer d)
{
    if (ok) hora_de_ahora();                            /* de paso lee la corrida */
    if (ok && P.corrida[0]) {
        g_strlcpy(P.bajando, P.corrida, sizeof P.bajando);
        for (int k = 0; k < N_HORAS; k++) {
            char *r = ruta(MUF_PRON, k), *q = remoto_hora(P.corrida, k), *u = en_servicio(q);
            if (!sirve(r, "")) { P.pendientes++; P.pedidas++; red_bajar(u, r, sirve, al_bajar, ""); }
            g_free(r); g_free(q); g_free(u);
        }
    }
    al_bajar(ok, NULL);
}

static void pedir(void)
{
    if (P.cual == ABSORCION || P.pendientes || !*servicio()) return;
    if (!es_url(servicio())) { leer(1); redibujar(); return; }
    char *u = en_servicio(MAPA[P.cual].archivo), *r = ruta(P.cual, -1);
    P.pendientes = P.pedidas = 1;
    P.fallas = 0;
    app_estado(P.a, _("Bajando el mapa…"));
    red_bajar(u, r, sirve, P.cual == MUF_PRON ? al_bajar_lista : al_bajar, NULL);
    g_free(u);
    g_free(r);
}

void mapas_actualizar(void) { pedir(); }

void mapas_minuto(int solo)
{
    if (P.cual == ABSORCION || !P.area) return;
    if (!es_url(servicio())) leer(0);                   /* una carpeta de esta PC: mirar si cambió no es conectarse */
    else if (solo && (double)time(NULL) - (double)P.fecha >= 600) pedir();
}

/* ---- el dibujo ---- */

static void de_color(const Color *c, int n, double v, unsigned char *p)
{
    int k = 0;
    if (!isfinite(v)) { p[0] = p[1] = p[2] = 90; return; }
    while (k < n - 2 && v > c[k + 1].v) k++;
    double f = CLAMP((v - c[k].v) / (c[k + 1].v - c[k].v), 0, 1);
    for (int i = 0; i < 3; i++) p[i] = (unsigned char)(c[k].c[i] + f * (c[k + 1].c[i] - c[k].c[i]) + 0.5);
}

/* Los colores y las líneas de nivel, un punto por píxel. */
static void pintar(int w, int h)
{
    if (P.dibujo && gdk_pixbuf_get_width(P.dibujo) == w && gdk_pixbuf_get_height(P.dibujo) == h) return;
    soltar_dibujo();
    float *v = g_new(float, (gsize)w * h);
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) v[y * w + x] = (float)malla_valor(&P.m, 90 - (y + 0.5) * 180 / h, -180 + (x + 0.5) * 360 / w);
    P.dibujo = gdk_pixbuf_new(GDK_COLORSPACE_RGB, FALSE, 8, w, h);
    int paso = gdk_pixbuf_get_rowstride(P.dibujo);
    guchar *px = gdk_pixbuf_get_pixels(P.dibujo);
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        guchar *p = px + y * paso + 3 * x;
        float a = v[y * w + x], b = x + 1 < w ? v[y * w + x + 1] : a, c = y + 1 < h ? v[(y + 1) * w + x] : a;
        de_color(MAPA[P.cual].color, MAPA[P.cual].n_color, a, p);
        for (int k = 0; k < MAPA[P.cual].n_nivel; k++) {
            float n = (float)MAPA[P.cual].nivel[k];
            if (isfinite(a) && isfinite(b) && isfinite(c) && ((a >= n) != (b >= n) || (a >= n) != (c >= n))) for (int i = 0; i < 3; i++) p[i] = (guchar)((p[i] + 2 * 245) / 3);
        }
    }
    g_free(v);
}

/* Los números de las líneas, sobre cuatro meridianos, donde no se pisen ni tapen a la estación (ex, ey; NAN si no hay). */
static void numeros(D *d, Marco m, double ex, double ey)
{
    static const double EN[] = { 0.12, 0.38, 0.62, 0.88 };
    for (int q = 0; q < 4; q++) {
        double lon = -180 + 360 * EN[q], puesto = -1e9, antes = malla_valor(&P.m, 88, lon);
        for (double y = m.y + 14; y < m.y + m.h - 12; y += 1) {
            double v = malla_valor(&P.m, 90 - (y - m.y) * 180 / m.h, lon);
            for (int k = 0; k < MAPA[P.cual].n_nivel; k++) {
                double n = MAPA[P.cual].nivel[k];
                if (!isfinite(v) || !isfinite(antes) || (v >= n) == (antes >= n) || y - puesto < 24) continue;
                char b[16];
                double x = MUNDO_X(m, lon);
                if (fabs(y - ey) < 15 && fabs(x - ex) < 90) continue;
                g_snprintf(b, sizeof b, "%.0f", n);
                cairo_rectangle(d->cr, x - 10, y - 7, 20, 14);
                cairo_set_source_rgba(d->cr, 0.05, 0.05, 0.10, 0.65);
                cairo_fill(d->cr);
                color(d, 1, 1, 1);
                texto(d, b, x, y, 10, 1, TRUE);
                puesto = y;
            }
            antes = v;
        }
    }
}

static void borde_noche(cairo_t *cr, Marco m, double t)
{
    double la0, lo0, r[] = { 4, 4 };
    geo_subsolar(t, &la0, &lo0);
    double z = fabs(la0) < 0.05 ? (la0 < 0 ? -0.05 : 0.05) : la0;
    for (int k = 0; k <= 180; k++) {
        double lo = -180 + 2.0 * k, la = atan(-cos((lo - lo0) * G_PI / 180) / tan(z * G_PI / 180)) * 180 / G_PI;
        if (k) cairo_line_to(cr, MUNDO_X(m, lo), MUNDO_Y(m, la)); else cairo_move_to(cr, MUNDO_X(m, lo), MUNDO_Y(m, la));
    }
    cairo_set_dash(cr, r, 2, 0);
    cairo_set_source_rgba(cr, 1, 1, 1, 0.75);
    cairo_set_line_width(cr, 1);
    cairo_stroke(cr);
    cairo_set_dash(cr, NULL, 0, 0);
    double x = MUNDO_X(m, lo0), y = MUNDO_Y(m, la0);
    cairo_arc(cr, x, y, 6, 0, 2 * G_PI);
    cairo_set_source_rgb(cr, 0.98, 0.78, 0.20);
    cairo_fill_preserve(cr);
    cairo_set_source_rgb(cr, 0.1, 0.1, 0.1);
    cairo_stroke(cr);
}

static void escala(D *d, double x, double y, double w)
{
    const Color *c = MAPA[P.cual].color;
    int n = MAPA[P.cual].n_color;
    double v0 = c[0].v, v1 = c[n - 1].v;
    cairo_pattern_t *g = cairo_pattern_create_linear(x, 0, x + w, 0);
    for (int k = 0; k < n; k++) cairo_pattern_add_color_stop_rgb(g, (c[k].v - v0) / (v1 - v0), c[k].c[0] / 255.0, c[k].c[1] / 255.0, c[k].c[2] / 255.0);
    cairo_rectangle(d->cr, x, y, w, 9);
    cairo_set_source(d->cr, g);
    cairo_fill(d->cr);
    cairo_pattern_destroy(g);
    for (int k = 0; k < MAPA[P.cual].n_nivel; k++) {
        double xx = floor(x + (MAPA[P.cual].nivel[k] - v0) / (v1 - v0) * w) + 0.5;
        char b[16];
        g_snprintf(b, sizeof b, "%.0f", MAPA[P.cual].nivel[k]);
        color(d, 1, 1, 1);
        cairo_set_line_width(d->cr, 1);
        cairo_move_to(d->cr, xx, y); cairo_line_to(d->cr, xx, y + 9); cairo_stroke(d->cr);
        tinta(d, 0.75);
        texto(d, b, xx, y + 17, 10, 1, FALSE);
    }
    texto(d, MAPA[P.cual].unidad, x + w + 6, y + 5, 11, 0, FALSE);
}

static const char *titulo(int cual)
{
    static const char *const T[N_MAPAS] = { "", N_("MUF para un salto de 3000 km, ahora"), N_("MUF para un salto de 3000 km, pronóstico"), N_("Probabilidad de aurora"),
        N_("Absorción en la capa D: hasta qué frecuencia se pierde 1 dB o más, con rayos X y protones") };
    return _(T[cual]);
}

static const char *explica(int cual)
{
    static const char *const T[N_MAPAS] = { "",
        N_("El valor de cada punto vale para un salto que tenga ahí la mitad del camino. En la práctica se usa algo menos, hasta un 85 %."),
        N_("El valor de cada punto vale para un salto que tenga ahí la mitad del camino. En la práctica se usa algo menos, hasta un 85 %."),
        N_("Es la probabilidad de que haya aurora justo encima. Se puede ver más lejos, baja sobre el horizonte. En VHF, las señales rebotan en ella."),
        N_("Es para un viaje vertical de ida y vuelta: en un salto oblicuo es más.") };
    return _(T[cual]);
}

static void sin_mapa(D *d, double an, const char *por_que)
{
    tinta(d, 0.95);
    texto(d, titulo(P.cual), 14, 16, 12, 0, TRUE);
    tinta(d, 0.8);
    parrafo(d, por_que, 14, 34, MIN(an - 28, 640), 12);
}

int mapas_dibujar(D *d, double an, double al)
{
    P.marco.w = 0;
    if (P.cual == ABSORCION) return 0;
    if (!*servicio()) {
        sin_mapa(d, an, _("Este mapa lo calcula el servicio propagation-model, que todavía no está publicado. Si lo corrés en esta PC, apretá «Servicio…» y elegí su carpeta «publico»."));
        return 1;
    }
    if (P.aviso < 1 || !P.m.nlat) {
        sin_mapa(d, an, P.aviso < 0 ? _("El servicio avisa que no hay dato: la fuente está cortada.")
                 : es_url(servicio()) ? _("Todavía no hay un mapa guardado. Apretá «Actualizar».") : _("No encuentro ese mapa en la carpeta del servicio. Fijate en «Servicio…»."));
        return 1;
    }
    double m0 = 14, w = floor(an - 2 * m0), h = floor(w / 2), tope = al - 172;
    if (h > tope) { h = floor(MAX(tope, 180)); w = 2 * h; }
    tinta(d, 0.95);
    double x1 = m0 + texto(d, titulo(P.cual), m0, 16, 12, 0, TRUE) + 14;
    char b[64], *ha = clima_hace(P.m.dato);
    time_t t = (time_t)P.m.dato;
    struct tm q;
    gmtime_r(&t, &q);
    strftime(b, sizeof b, "%d/%m %H:%M UTC", &q);
    int pron = P.cual == MUF_PRON, vieja = !pron && (double)time(NULL) - P.m.dato > VENCE;
    double dentro = (P.m.dato - (double)time(NULL)) / 3600;
    char *s = vieja ? g_strdup_printf(_("%s, %s: ya no vale para ahora"), b, ha) : !pron && dentro > 0.03 ? g_strdup_printf(_("%s, dentro de %.0f min"), b, dentro * 60) : !pron ? g_strdup_printf("%s, %s", b, ha)
              : dentro > 0.5 ? g_strdup_printf(_("%s, dentro de %.0f h"), b, dentro) : dentro < -0.5 ? g_strdup_printf(_("%s, ya pasó"), b) : g_strdup_printf(_("%s, ahora"), b);
    if (vieja) color(d, 0.75, 0.15, 0.10); else tinta(d, 0.7);
    texto(d, s, x1, 16, 11, 0, vieja);
    g_free(s);
    g_free(ha);

    Marco m = P.marco = (Marco){ m0, 30, w, h };
    pintar((int)w, (int)h);
    gdk_cairo_set_source_pixbuf(d->cr, P.dibujo, m.x, m.y);
    cairo_paint(d->cr);
    cairo_save(d->cr);
    cairo_rectangle(d->cr, m.x, m.y, m.w, m.h);
    cairo_clip(d->cr);
    cairo_set_line_width(d->cr, 0.8);
    cairo_set_source_rgba(d->cr, 0.88, 0.90, 0.94, 0.8);
    mundo_costa(d->cr, m.x, m.y, m.w, m.h);
    borde_noche(d->cr, m, P.m.dato);
    const Estacion *e = ajustes_estacion(&P.a->aj);
    int hay = e && isfinite(e->lat) && isfinite(e->lon);
    numeros(d, m, hay ? MUNDO_X(m, e->lon) : NAN, hay ? MUNDO_Y(m, e->lat) : NAN);
    if (hay) {
        double ex = MUNDO_X(m, e->lon), ey = MUNDO_Y(m, e->lat);
        int izq = ex > m.x + m.w - 90;
        cairo_new_path(d->cr);
        cairo_arc(d->cr, ex, ey, 4, 0, 2 * G_PI);
        color(d, 1, 0.35, 0.25);
        cairo_fill_preserve(d->cr);
        color(d, 1, 1, 1);
        cairo_stroke(d->cr);
        texto(d, *e->indicativo ? e->indicativo : e->nombre, izq ? ex - 8 : ex + 8, ey, 11, izq ? 2 : 0, TRUE);
    }
    cairo_restore(d->cr);
    escala(d, m0, 30 + h + 8, MIN(w - 40, 520));

    double y = 30 + h + 36, v = hay ? malla_valor(&P.m, e->lat, e->lon) : NAN;
    GString *g = g_string_new(NULL);
    if (!hay) g_string_append(g, _("Poné las coordenadas de tu estación para verla ahí."));
    else if (!isfinite(v)) g_string_append(g, _("Sobre tu estación no hay dato."));
    else if (P.cual <= MUF_PRON) {
        double fo = malla_valor(&P.fof2, e->lat, e->lon);
        int k = malla_banda(v, 0.85);
        if (isfinite(fo)) g_string_append_printf(g, _("Sobre tu estación: MUF %.1f MHz, foF2 %.1f MHz."), v, fo); else g_string_append_printf(g, _("Sobre tu estación: MUF %.1f MHz."), v);
        if (k >= 0) { g_string_append_c(g, ' '); g_string_append_printf(g, _("Con un margen del 15 %%, la banda más alta es la de %s."), MALLA_BANDA[k].nombre); }
    } else if (P.cual == AURORA) g_string_append_printf(g, _("Sobre tu estación: %.0f %%."), v);
    else g_string_append_printf(g, _("Sobre tu estación: %.1f MHz."), v);
    tinta(d, 0.95);
    y += parrafo(d, g->str, m0, y, an - 2 * m0, 12) + 4;
    g_string_free(g, TRUE);
    tinta(d, 0.7);
    y += parrafo(d, explica(P.cual), m0, y, an - 2 * m0, 11) + 3;
    if (P.m.experimental) {
        color(d, 0.60, 0.33, 0.02);
        y += parrafo(d, _("Experimental: todavía se está midiendo si acierta más que lo típico del mes."), m0, y, an - 2 * m0, 11) + 3;
    }
    tinta(d, 0.6);
    s = g_strdup_printf(_("Datos: %s."), P.m.fuente);
    parrafo(d, s, m0, y, an - 2 * m0, 11);
    g_free(s);
    return 1;
}

/* ---- los controles ---- */

static void cambiar(void)
{
    gtk_widget_set_sensitive(P.hora, P.cual == MUF_PRON);
    leer(1);
    if (!P.m.nlat && P.aviso == 0 && P.a->aj.clima_solo && es_url(servicio())) pedir();
    redibujar();
}

static void al_mapa(GtkComboBox *c, gpointer nada)
{
    P.cual = MAX(gtk_combo_box_get_active(c), 0);
    if (P.cual == MUF_PRON) hora_de_ahora();
    if (P.cual == MUF_PRON) gtk_widget_show(P.hora); else gtk_widget_hide(P.hora);
    cambiar();
}

static void al_hora(GtkRange *r, gpointer nada)
{
    int k = (int)(gtk_range_get_value(r) + 0.5);
    if (P.sinc || k == P.plazo) return;
    P.plazo = k;
    cambiar();
}

static gboolean al_mover(GtkWidget *w, GdkEventMotion *e, gpointer nada)
{
    static int estaba;
    double x = e->x - P.marco.x, y = e->y - P.marco.y;
    int dentro = P.marco.w > 0 && P.m.nlat && x >= 0 && y >= 0 && x < P.marco.w && y < P.marco.h;
    if (dentro) {
        double lat = 90 - y / P.marco.h * 180, lon = x / P.marco.w * 360 - 180, v = malla_valor(&P.m, lat, lon);
        char b[32];
        if (isfinite(v)) g_snprintf(b, sizeof b, P.cual == AURORA ? "%.0f %s" : "%.1f %s", v, MAPA[P.cual].unidad); else g_strlcpy(b, _("sin dato"), sizeof b);
        app_estado(P.a, "%.1f° %s, %.1f° %s:  %s", fabs(lat), lat < 0 ? _("S") : _("N"), fabs(lon), lon < 0 ? _("O") : _("E"), b);
    } else if (estaba) app_estado(P.a, " ");
    estaba = dentro;
    return FALSE;
}

static void al_carpeta(GtkButton *b, gpointer entrada)
{
    GtkWidget *w = gtk_file_chooser_dialog_new(_("La carpeta «publico» del servicio"), GTK_WINDOW(gtk_widget_get_toplevel(GTK_WIDGET(b))), GTK_FILE_CHOOSER_ACTION_SELECT_FOLDER,
                                               GTK_STOCK_CANCEL, GTK_RESPONSE_CANCEL, GTK_STOCK_OPEN, GTK_RESPONSE_ACCEPT, NULL);
    if (gtk_dialog_run(GTK_DIALOG(w)) == GTK_RESPONSE_ACCEPT) {
        char *f = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(w));
        if (f) gtk_entry_set_text(GTK_ENTRY(entrada), f);
        g_free(f);
    }
    gtk_widget_destroy(w);
}

static void al_servicio(GtkButton *b, gpointer nada)
{
    GtkWidget *w = gtk_dialog_new_with_buttons(_("El servicio de los mapas"), GTK_WINDOW(P.a->win), GTK_DIALOG_MODAL, GTK_STOCK_CANCEL, GTK_RESPONSE_CANCEL, GTK_STOCK_OK, GTK_RESPONSE_OK, NULL);
    GtkWidget *v = gtk_vbox_new(FALSE, 8), *h = gtk_hbox_new(FALSE, 6), *en = gtk_entry_new(), *c = gtk_button_new_with_mnemonic(_("_Carpeta…"));
    GtkWidget *l = gtk_label_new(_("La dirección de propagation-model, o la carpeta «publico» que genera en esta PC. Se piden solo los mapas del mundo: ni tu ubicación ni tu indicativo."));
    gtk_container_set_border_width(GTK_CONTAINER(v), 12);
    gtk_label_set_line_wrap(GTK_LABEL(l), TRUE);
    gtk_widget_set_size_request(l, 460, -1);
    gtk_misc_set_alignment(GTK_MISC(l), 0, 0);
    gtk_entry_set_text(GTK_ENTRY(en), P.a->aj.servicio);
    gtk_entry_set_max_length(GTK_ENTRY(en), sizeof P.a->aj.servicio - 1);
    gtk_entry_set_activates_default(GTK_ENTRY(en), TRUE);
    gtk_dialog_set_default_response(GTK_DIALOG(w), GTK_RESPONSE_OK);
    g_signal_connect(c, "clicked", G_CALLBACK(al_carpeta), en);
    gtk_box_pack_start(GTK_BOX(h), en, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(h), c, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(v), l, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(v), h, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(gtk_dialog_get_content_area(GTK_DIALOG(w))), v, TRUE, TRUE, 0);
    gtk_widget_show_all(v);
    while (gtk_dialog_run(GTK_DIALOG(w)) == GTK_RESPONSE_OK) {
        char *s = g_strstrip(g_strdup(gtk_entry_get_text(GTK_ENTRY(en))));
        if (*s && !es_url(s) && !g_file_test(s, G_FILE_TEST_IS_DIR)) {
            GtkWidget *x = gtk_message_dialog_new(GTK_WINDOW(w), GTK_DIALOG_MODAL, GTK_MESSAGE_WARNING, GTK_BUTTONS_OK, "%s", _("Tiene que ser una dirección que empiece con https://, o una carpeta que exista."));
            gtk_dialog_run(GTK_DIALOG(x));
            gtk_widget_destroy(x);
            g_free(s);
            continue;
        }
        g_strlcpy(P.a->aj.servicio, s, sizeof P.a->aj.servicio);
        g_free(s);
        ajustes_guardar(&P.a->aj);
        if (P.cual == MUF_PRON) hora_de_ahora();
        cambiar();
        break;
    }
    gtk_widget_destroy(w);
}

void mapas_poner(App *a, GtkWidget *caja, GtkWidget *area)
{
    static const char *const T[N_MAPAS] = { N_("Absorción por los rayos X, ahora"), N_("MUF, ahora"), N_("MUF, pronóstico a 48 h"), N_("Aurora, ahora"), N_("Absorción con los protones, ahora") };
    P.a = a;
    P.area = area;
    P.inicio = NAN;
    P.m.plazo = P.fof2.plazo = -1;
    P.combo = gtk_combo_box_new_text();
    for (int k = 0; k < N_MAPAS; k++) gtk_combo_box_append_text(GTK_COMBO_BOX(P.combo), _(T[k]));
    gtk_combo_box_set_active(GTK_COMBO_BOX(P.combo), 0);
    gtk_widget_set_tooltip_text(P.combo, _("Qué muestra el mapa"));
    P.hora = gtk_hscale_new_with_range(0, N_HORAS - 1, 1);
    gtk_scale_set_draw_value(GTK_SCALE(P.hora), FALSE);
    gtk_widget_set_size_request(P.hora, 130, -1);
    gtk_widget_set_tooltip_text(P.hora, _("La hora del pronóstico, de a 3 horas"));
    GtkWidget *b = gtk_button_new_with_label(_("Servicio…"));
    gtk_widget_set_tooltip_text(b, _("De dónde salen los mapas"));
    g_signal_connect(P.combo, "changed", G_CALLBACK(al_mapa), NULL);
    g_signal_connect(P.hora, "value-changed", G_CALLBACK(al_hora), NULL);
    g_signal_connect(b, "clicked", G_CALLBACK(al_servicio), NULL);
    gtk_box_pack_start(GTK_BOX(caja), P.combo, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(caja), b, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(caja), P.hora, FALSE, FALSE, 0);
    gtk_widget_set_no_show_all(P.hora, TRUE);
    gtk_widget_add_events(area, GDK_POINTER_MOTION_MASK);
    g_signal_connect(area, "motion-notify-event", G_CALLBACK(al_mover), NULL);
}
