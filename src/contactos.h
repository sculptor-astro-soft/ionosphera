/* Ionosphera — la pestaña «Contactos» (ver contactos.c).
 * Copyright (C) 2026 Santiago Roland, Sculptor Astro Soft. GPL v3 o posterior. */
#ifndef IONO_CONTACTOS_H
#define IONO_CONTACTOS_H
#include "app.h"
#include "../core/contacto.h"
GtkWidget *contactos_lista(App *a);         /* las fichas, para la barra izquierda; primero esta */
GtkWidget *contactos_pagina(App *a);
int  contactos_nuevo(App *a);               /* 0 si el usuario se arrepintió por algo sin guardar */
/* Una ficha nueva de una escucha en AM, con lo que se sabe de la emisora. No la guarda. */
void contactos_escucha(App *a, const char *emisora, Hz f, const char *lugar, const char *pais);
void contactos_guardar(void);
void contactos_importar(App *a);
void contactos_exportar(App *a);
void contactos_estacion_cambio(void);
int  contactos_puede_salir(void);           /* 0 si el usuario se arrepintió por algo sin guardar */
const Registro *contactos_registro(void);
#endif
