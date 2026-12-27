/* Ionosphera — lo que comparten los archivos de la ventana.
 * Copyright (C) 2026 Santiago Roland, Sculptor Astro Soft. GPL v3 o posterior. */
#ifndef IONO_APP_H
#define IONO_APP_H

#include <gtk/gtk.h>
#include "../core/bandas.h"
#include "../core/estacion.h"

#define IONO_LEMA "Radio propagation, space weather and tools for your station"

typedef struct {
    int       presentacion, clasico;
    int       ruido;           /* el del lugar, para estimar la señal: Ruido de core/propagacion.h */
    int       clima_solo;      /* bajar los datos de NOAA cada tanto, sin preguntar */
    char      servicio[512];   /* de dónde salen los mapas: una dirección o una carpeta; vacío, de ningún lado */
    GArray   *estaciones;      /* de Estacion */
    int       actual;          /* índice; -1 si no hay */
} Ajustes;

enum { PAG_ESCUCHAS, PAG_EMISORAS, PAG_BANDAS, PAG_CONTACTOS, PAG_DX, PAG_SOLAR, PAG_GEO, PAG_IONO, PAG_ANTENAS, PAG_NOTICIAS, PAG_EVENTOS, PAG_METEOROS, N_PAGINAS };

enum { CARRIL_UIT, CARRIL_IARU, CARRIL_PAIS, N_CARRILES };

typedef struct {
    int  hay;                  /* 1: hay plan; 0: no hay; -1: está pero no se pudo leer */
    int  propio;               /* lo cargó el usuario */
    Plan plan;
    char codigo[16];
    char err[400];
} Carril;

typedef struct {
    GtkWidget *win, *barra, *estado, *area, *entrada, *ficha, *resumen, *combo, *lista, *lista_caja, *fichas, *fuentes, *buscador, *tarjetas, *conteos, *paginas;
    GtkWidget *b_editar, *b_quitar;
    GtkTreeStore   *bandas;
    GtkActionGroup *acciones;
    GtkUIManager   *ui;
    GString  *rc;
    Ajustes   aj;
    Carril    carril[N_CARRILES];
    double    v0, v1;          /* lo que se ve: logaritmo de los Hz en cada borde */
    Hz        cursor, encima;  /* la frecuencia elegida, y la que está bajo el mouse; 0 si no hay */
    double    arrastre_x, arrastre_v0;
    int       arrastrando, movido, llenando;
} App;

/* ajustes.c: ~/.config/ionosphera/desktop.ini y las carpetas */
void  ajustes_leer(Ajustes *a);
int   ajustes_guardar(const Ajustes *a);              /* 1 si se pudo */
const Estacion *ajustes_estacion(const Ajustes *a);   /* la que está en uso, o NULL */
const char *dir_datos(void);                          /* los datos del programa */
const char *dir_planes(void);                         /* los planes del usuario */

/* app.c */
void app_estado(App *a, const char *fmt, ...) G_GNUC_PRINTF(2, 3);
void app_estacion_cambio(App *a);                     /* se eligió o editó una estación, o cambió un plan */
void app_elegir(App *a, Hz f);                        /* pone el cursor en una frecuencia */

/* vista.c: la regla de bandas */
GtkWidget *vista_crear(App *a);
void  vista_mostrar(App *a, Hz desde, Hz hasta);      /* con un margen a los lados */
void  vista_zoom(App *a, double factor, double x);    /* x: 0 a 1, el punto que queda quieto */
void  vista_correr(App *a, double parte);             /* fracción del ancho */
char *vista_ficha(App *a, Hz f);                      /* qué es la frecuencia, en Pango; liberar con g_free */
const char *carril_titulo(const App *a, int c);

/* dialogos.c */
int   dialogo_estacion(App *a, int cual);             /* -1: nueva. 1 si se aceptó */
void  dialogo_cargar_plan(App *a);
void  dialogo_copiar_plan(App *a);
void  dialogo_quitar_plan(App *a);
void  dialogo_preferencias(App *a);
void  dialogo_teclas(App *a);
void  dialogo_acerca(App *a);

/* textos.c: lo que los planes traen en español, en el idioma de la ventana */
const char *texto_servicio(const char *s);
const char *texto_banda(const char *s);
char *texto_modos(unsigned modos);                    /* g_free */
char *texto_nota(const char *nota);                   /* g_free */

/* iconos.c */
void iconos_registrar(void);

#endif
