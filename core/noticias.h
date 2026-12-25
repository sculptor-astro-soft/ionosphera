/* Lee feeds de noticias, RSS 2.0, RSS 1.0 y Atom: título, enlace, fecha y un resumen en texto común.
 * Copyright (C) 2026 Santiago Roland, Sculptor Astro Soft. GPL v3 o posterior.
 *
 * Lo que llega es de afuera y puede venir mal: se saca todo el HTML, se cortan los textos largos y solo valen los enlaces
 * http y https. Sin GTK ni GLib. */
#ifndef IONO_NOTICIAS_H
#define IONO_NOTICIAS_H

#include <stddef.h>

typedef struct {
    char  *titulo, *enlace, *resumen;      /* en UTF-8; "" si no está */
    char  *audio;                          /* el enlace de un audio adjunto, o "" */
    double audio_mb;                       /* 0 si no lo dice */
    double t;                              /* segundos desde 1970; NAN si no hay fecha */
} Noticia;

typedef struct { char *nombre; Noticia *v; int n; } Feed;

#define NOTICIAS_MAX 200                   /* por feed */
#define RESUMEN_MAX  1500                  /* bytes */

int  feed_leer_texto(const char *t, size_t n, Feed *f);       /* 1 si es un feed, aunque esté vacío */
int  feed_leer(const char *ruta, Feed *f);
void feed_liberar(Feed *f);

double leer_fecha_feed(const char *s);     /* "Fri, 25 Dec 2026 17:12:26 +0000" o "2026-12-25T17:12:26Z"; NAN si no */
/* HTML a texto común, sin etiquetas y con las entidades resueltas. Hay que liberarlo. */
char *html_a_texto(const char *s, size_t n, size_t max);
int  enlace_vale(const char *s);           /* http:// o https://, sin espacios ni controles */

#endif
