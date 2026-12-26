/* Cuánto se espera oír de una emisora: la predicción de la Recomendación UIT-R P.533, con el ruido de la P.372.
 * Copyright (C) 2026 Santiago Roland, Sculptor Astro Soft. GPL v3 o posterior.
 *
 * El cálculo es el programa del Grupo de Estudio 3 de la UIT, en terceros/p533. Acá están sus datos: los mapas de foF2 y
 * M(3000)F2 no se copian (son 11 MB por mes), sino que se arman con los coeficientes de la P.1239, de los que salieron.
 *
 * Lo que da es la MEDIANA DEL MES para esa hora: no sabe cómo está hoy la ionosfera. Sin GTK ni GLib. */
#ifndef IONO_PROPAGACION_H
#define IONO_PROPAGACION_H

typedef struct Propagacion Propagacion;

typedef enum { RUIDO_CIUDAD, RUIDO_RESIDENCIAL, RUIDO_RURAL, RUIDO_RURAL_TRANQUILO } Ruido;      /* categorías de la P.372 */

typedef struct {
    double tx_lat, tx_lon, rx_lat, rx_lon;      /* grados */
    double khz;
    double kw;                                  /* potencia; la antena, sin ganancia */
    int    hora;                                /* UTC, de 0 a 23 */
    double manchas;                             /* R12, el promedio de 12 meses */
    double ancho;                               /* del receptor, Hz */
    Ruido  ruido;
} PropPedido;

typedef struct {
    double campo;                               /* mediana del mes, dB(µV/m) */
    double sr;                                  /* señal sobre ruido, mediana del mes, dB; −99 si no hay camino */
    double muf;                                 /* la máxima frecuencia utilizable de la mitad de los días, MHz */
} PropSalida;

/* mes, de 1 a 12. NULL si falta el archivo o no es el que se espera. Arma los mapas: tarda una fracción de segundo. */
Propagacion *prop_abrir(const char *archivo, int mes);
int          prop_mes(const Propagacion *p);
void         prop_cerrar(Propagacion *p);

/* 0 si el pedido no se puede calcular: fuera de 2 a 30 MHz, sin manchas o sin potencia. */
int          prop_calcular(Propagacion *p, const PropPedido *q, PropSalida *s);

/* Qué tan bien se entendería: 0 no alcanza, 1 apenas utilizable, 2 aceptable, 3 buena. Son los tres grados de la Recomendación
 * UIT-R F.339-8 (2013), cuadro 1, para telefonía en doble banda lateral (A3E) con desvanecimiento y una sola antena: 51, 64 y 75 dB
 * de portadora sobre el ruido en 1 Hz. Es para servicios fijos y móviles, no para radiodifusión: acá se usa como guía. */
int          prop_grado(double sr, double ancho);

/* foF2 en MHz y M(3000)F2 en un punto de la grilla de 1,5°, para las pruebas. manchas: 0 o 1 (R12 de 0 o de 100). */
void         prop_mapa(const Propagacion *p, int hora, double lat, double lon, int manchas, double *fof2, double *m3000);

#endif
