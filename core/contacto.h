/* El registro de contactos y escuchas, en ADIF (.adi), el formato que intercambian los programas de radio.
 * Copyright (C) 2026 Santiago Roland, Sculptor Astro Soft. GPL v3 o posterior.
 *
 * El registro ES el archivo .adi: no hay otra base de datos. Cada contacto guarda todos sus campos tal como vinieron,
 * también los que este programa no usa, para no perder nada de otro.
 *
 * ADIF 3.1.6 (https://adif.org) pide solo ASCII en los .adi. El registro propio guarda las tildes en UTF-8, con los largos
 * en bytes; para darle el archivo a otro programa se escribe sin tildes (solo_ascii).
 *
 * Sin GTK ni GLib. Las funciones no dependen del idioma del sistema. */
#ifndef IONO_CONTACTO_H
#define IONO_CONTACTO_H

#include <stddef.h>
#include "bandas.h"

typedef struct { char *nombre, *valor; } CampoAdi;      /* el nombre, en mayúsculas */
typedef struct { CampoAdi *c; int n; } Contacto;
typedef struct { Contacto *v; int n; } Registro;

const char *contacto_dar(const Contacto *c, const char *campo);                    /* "" si no está */
void        contacto_poner(Contacto *c, const char *campo, const char *valor);     /* vacío o NULL: lo saca */
Contacto    contacto_copiar(const Contacto *c);
int         contacto_igual(const Contacto *a, const Contacto *b);                  /* sin mirar el orden */
void        contacto_liberar(Contacto *c);

double contacto_hora(const Contacto *c);                /* el comienzo, en segundos desde 1970 (UTC); NAN si no vale */
Hz     contacto_frecuencia(const Contacto *c);          /* 0 si no está */
int    contacto_es_escucha(const Contacto *c);
void   contacto_poner_frecuencia(Contacto *c, Hz f);    /* también la banda */
const char *banda_adif(Hz f);                           /* "40m"; "" fuera de las bandas de aficionados */

/* Fecha y hora como las escribe una persona, a como las guarda ADIF: "25/12/2026", "2026-12-25" → "20261225";
 * "21:05", "2105", "21:05:30" → "2105" o "210530". 1 si valen. */
int adif_fecha(const char *s, char out[9]);
int adif_hora(const char *s, char out[7]);

void registro_agregar(Registro *r, Contacto c);         /* se queda con c */
void registro_quitar(Registro *r, int k);
void registro_liberar(Registro *r);

/* Agrega a r lo que hay en el texto. Devuelve cuántos contactos leyó, o -1 si no es ADIF; en `mal`, cuántos estaban
 * cortados o rotos. */
int registro_leer_texto(Registro *r, const char *t, size_t n, int *mal);
/* 1: leído; 0: el archivo no existe; -1: no se pudo leer o no es ADIF. */
int registro_leer(Registro *r, const char *ruta, int *mal);
/* Escribe en un temporal y lo renombra. 1 si se pudo. */
int registro_guardar(const Registro *r, const char *ruta, const char *version, int solo_ascii);
/* Pasa a dst lo que tiene src y dst no: el mismo indicativo, minuto, banda y modo es el mismo contacto. Vacía src y
 * devuelve cuántos agregó. */
int registro_unir(Registro *dst, Registro *src);

#endif
