/* Los horarios de las emisoras de onda corta: lee los de EiBi, les suma lo del HFCC y dice qué está al aire.
 * Copyright (C) 2026 Santiago Roland, Sculptor Astro Soft. GPL v3 o posterior.
 *
 * EiBi (Eike Bierwirth, eibispace.de) da la emisora, el idioma, el destino y el sitio; los códigos están en su README. El HFCC
 * (hfcc.org) da la potencia y el acimut. Hace lo mismo que emisoras.py de propagation-model: si se corrige uno, corregir el otro.
 *
 * Lo que las fuentes no dicen queda vacío. Sin GTK ni GLib. */
#ifndef IONO_EMISORAS_H
#define IONO_EMISORAS_H

#include <stddef.h>

typedef struct {
    double      khz;
    int         desde, hasta;           /* minutos desde las 0 UTC; hasta 1440 */
    unsigned    dias;                   /* bit 0, lunes; 0 si no son días fijos: ver nota */
    char        nota[12];               /* «irr», «25Dec», «USB»… */
    const char *emisora, *idioma, *idioma_nombre, *destino, *sitio, *tx_nombre;      /* UTF-8; "" si no se sabe */
    char        pais[4], tx_pais[4];    /* de la emisora y del transmisor, códigos de la UIT */
    double      lat, lon;               /* del transmisor; NAN si no se sabe */
    int         persistencia;           /* de EiBi: 8, inactiva; 4, solo en la temporada B; 5, solo en la A; 6, entre fechas */
    int         empieza, termina;       /* mes × 100 + día; 0 si no hay */
    int         oida;                   /* año × 100 + mes de la última escucha anotada en EiBi */
    double      kw;                     /* 0 si no se sabe */
    int         acimut;                 /* −1 si no se sabe */
    int         solo_hfcc;
} Emisora;

typedef struct { const char *codigo, *nombre, *iso; } Codigo;
typedef struct { char pais[4], codigo[4]; const char *nombre; double lat, lon; } SitioTx;

typedef struct {
    Emisora *v;
    int      n, errores;                /* las líneas que no se entendieron */
    Codigo  *idiomas, *paises, *destinos;
    int      n_idiomas, n_paises, n_destinos;
    SitioTx *sitios;
    int      n_sitios;
    int      con_potencia, de_hfcc;     /* cuántas completó el HFCC, y cuántas agregó */
    void    *textos;                    /* la memoria de los textos */
} Emisoras;

/* "a26" o "b26". Cambia el último domingo de marzo y el de octubre. */
void temporada(double t, char out[4]);

/* 1 si se leyeron los dos. Si no, 0 y todo vacío. */
int  emisoras_leer(Emisoras *e, const char *csv, size_t ncsv, const char *readme, size_t nreadme);
int  eibi_codigos_vale(const char *readme, size_t n);
/* El zip del HFCC: completa lo que coincide y agrega lo que EiBi no tiene. 0 si no se entiende; en ese caso no cambia nada.
 * No lee fmorg.txt, que trae contactos de personas. */
int  emisoras_sumar_hfcc(Emisoras *e, const void *zip, size_t n);
void emisoras_liberar(Emisoras *e);
/* Un archivo de adentro de un zip, descomprimido y con un 0 al final; hasta 8 MB. `sirve` recibe el nombre en minúsculas y dice si
 * es el que se busca; en `cual`, si no es NULL, queda ese nombre (64 letras). NULL si no está. Se libera con free. */
char *zip_sacar(const unsigned char *z, size_t n, int (*sirve)(const char *nombre), char *cual, size_t *largo);

/* 1: sí, según el horario; 0: no; −1: puede ser (irregular, a prueba). Si el horario cruza la medianoche, vale el día en que
 * empieza: el README de EiBi no lo aclara. */
int  emisora_al_aire(const Emisora *m, double t);
int  emisora_ese_dia(const Emisora *m, double t);

#endif
