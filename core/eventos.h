/* Los concursos y actividades de radio que se repiten todos los años, con la fecha calculada desde la regla de cada organizador.
 * Copyright (C) 2026 Santiago Roland, Sculptor Astro Soft. GPL v3 o posterior.
 *
 * Solo están los que publican su regla en su propia página; de cada uno se guarda la dirección, y nada de su texto.
 * Sin GTK ni GLib. Los tiempos, en segundos Unix. */
#ifndef IONO_EVENTOS_H
#define IONO_EVENTOS_H

typedef enum { EV_CONCURSO, EV_ACTIVIDAD, EV_DIA, EV_TEMPORADA } TipoEvento;
typedef enum {
    REGLA_COMPLETO,        /* el n-ésimo fin de semana completo del mes: sábado y domingo caen en él. n = −1: el último */
    REGLA_FIN_DE_SEMANA,   /* el organizador no dice «completo»: si el mes empieza en domingo, no se sabe cuál cuenta */
    REGLA_DIA,             /* siempre el día n */
    REGLA_DOMINGO          /* el n-ésimo domingo; −1, el último */
} ReglaEvento;

typedef struct {
    const char *nombre, *organiza, *modos, *bandas;      /* modos y bandas: vacío si no se comprobó */
    const char *nota;                                    /* con quién se contacta, si no es con todos */
    const char *url;                                     /* donde está la regla */
    TipoEvento  tipo;
    ReglaEvento regla;
    int mes, n;
    int no_el_1;                                         /* si cae el 1 del mes, pasa al siguiente */
    int d0, h0, d1, h1;                                  /* comienzo y fin: días desde el sábado (o el día de la regla) y HHMM, en UTC */
    int con_hora;                                        /* 0: el organizador no fija hora, o no se comprobó */
} Evento;

typedef struct {
    const Evento *e;
    double desde, hasta;                                 /* sin hora: de las 0 UTC del primer día a las 0 del siguiente al último */
    int    a_confirmar;
} FechaEvento;

extern const Evento EVENTOS[];
extern const int    N_EVENTOS;

/* La de ese año. */
FechaEvento evento_en(const Evento *e, int anio);
/* Los que no terminaron en t y empiezan dentro de esos días, por fecha. Escribe hasta max; devuelve cuántos. */
int eventos_proximos(double t, int dias, FechaEvento *v, int max);

#endif
