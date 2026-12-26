/* Las emisoras que se siguen en una sesión de escucha, y cómo se oyeron. Se guardan en ADIF, con el registro de contacto.h, en un
 * archivo aparte de los contactos: una emisora marcada que todavía no se oyó no es un contacto.
 * Copyright (C) 2026 Santiago Roland, Sculptor Astro Soft. GPL v3 o posterior.
 *
 * Lo que ADIF no tiene va en campos APP_IONOSPHERA_…, como prevé el formato. Sin GTK ni GLib. */
#ifndef IONO_ESCUCHAS_H
#define IONO_ESCUCHAS_H

#include "contacto.h"
#include "emisoras.h"

#define ESC_DIA     "APP_IONOSPHERA_DIA"        /* el de la sesión, AAAAMMDD, en hora local: una noche es un solo día */
#define ESC_ESTADO  "APP_IONOSPHERA_ESTADO"     /* SI o NO; vacío, sin anotar */
#define ESC_IDIOMA  "APP_IONOSPHERA_IDIOMA"
#define ESC_DESTINO "APP_IONOSPHERA_DESTINO"
#define ESC_DESDE   "APP_IONOSPHERA_DESDE"      /* minutos desde las 0 UTC */
#define ESC_HASTA   "APP_IONOSPHERA_HASTA"
#define ESC_KW      "APP_IONOSPHERA_KW"
#define ESC_ACIMUT  "APP_IONOSPHERA_ACIMUT"
#define ESC_LAT     "APP_IONOSPHERA_LAT"        /* del transmisor */
#define ESC_LON     "APP_IONOSPHERA_LON"
#define ESC_SENAL   "APP_IONOSPHERA_SENAL"      /* la estimada para la hora anotada, dB sobre el ruido en 5 kHz */

enum { ESC_SIN_ANOTAR, ESC_OIDA, ESC_NO_OIDA };

/* Una emisión del horario, como registro de la sesión de ese día. */
Contacto escucha_de(const Emisora *m, const char *dia);
/* La misma emisión: frecuencia, emisora, horario y transmisor. */
int      escucha_es(const Contacto *c, const Emisora *m);

int      escucha_estado(const Contacto *c);
/* Al volver a «sin anotar» se van la hora, el reporte y la señal; la nota queda. Al pasar a «no se oyó», el reporte. */
void     escucha_poner_estado(Contacto *c, int estado);
/* 1 si no se perdería nada que haya escrito la persona. */
int      escucha_vacia(const Contacto *c);

double   escucha_numero(const Contacto *c, const char *campo);                     /* NAN si no está */
void     escucha_poner_numero(Contacto *c, const char *campo, double v);           /* NAN lo saca */

/* La hora UTC, HHMM, sin decir el día: si ya tenía una, el momento más cercano a esa; si no, el último que no pase de `hasta`
 * (con 10 minutos de margen). 0 si la hora no vale. */
int      escucha_poner_hora(Contacto *c, const char *hhmm, double hasta);

/* El reporte SINPO de la Recomendación UIT-R SM.1135: cinco lugares, del 5 al 1, o X si no se evaluó. */
int      sinpo_vale(const char *s);
void     escucha_poner_sinpo(Contacto *c, int lugar, int valor);                   /* lugar 0 a 4; valor 0: sin evaluar */
int      escucha_sinpo(const Contacto *c, int lugar);                              /* 0 si no se evaluó */

typedef struct { char dia[9]; int todas, oidas, no_oidas; } DiaEscucha;
/* Los días que hay, del más nuevo al más viejo. Liberar con free. */
int      escuchas_dias(const Registro *r, DiaEscucha **v);

#endif
