/* Meteoros por radio: las lluvias, dónde está su radiante y qué parte de sus meteoros puede reflejar entre un transmisor y la estación.
 * Copyright (C) 2026 Santiago Roland, Sculptor Astro Soft. GPL v3 o posterior.
 *
 * Las lluvias son las del calendario 2027 de la International Meteor Organization: la lista visual y la de lluvias diurnas para radio.
 * Sin GTK ni GLib. Grados, km y segundos Unix. */
#ifndef IONO_METEOROS_H
#define IONO_METEOROS_H

typedef struct {
    int         numero;                  /* de la Unión Astronómica Internacional */
    const char *codigo, *nombre;         /* el nombre, en español */
    int         desde, hasta;            /* actividad: mes × 100 + día */
    double      sol;                     /* longitud del Sol en el máximo, J2000 */
    double      ar, dec, d_ar, d_dec;    /* radiante en el máximo, J2000, y su deriva por grado de longitud del Sol; 0 si no la tenemos */
    double      kms;                     /* NAN si la lista no la da */
    double      thz;                     /* tasa horaria cenital; 0: variable; NAN: la lista no la da */
    int         diurna;                  /* con el radiante cerca del Sol: solo por radio */
} Lluvia;
extern const Lluvia LLUVIAS[];
extern const int    N_LLUVIAS;

double sol_longitud(double t);                                   /* J2000, mejor que 0,02° */
/* El máximo más cercano a t. */
double lluvia_maximo(const Lluvia *l, double t);
int    lluvia_activa(const Lluvia *l, double t);
void   lluvia_radiante(const Lluvia *l, double t, double *ar, double *dec);

/* Un período de actividad, para el tablero. */
typedef struct {
    int    cual;                         /* en LLUVIAS */
    double desde, hasta, maximo;         /* de las 0 UTC del primer día a las 0 del siguiente al último */
    double ocupa;                        /* hasta dónde no se puede poner otra al lado: `hasta`, o más si el nombre no entra */
    int    renglon;
} Periodo;
/* Los que tocan el tramo [t0, t1), por fecha de comienzo. Escribe hasta max; devuelve cuántos. */
int lluvias_periodos(double t0, double t1, Periodo *v, int max);
/* A cada uno, el primer renglón que ya se desocupó. Devuelve cuántos renglones hacen falta. */
int periodos_acomodar(Periodo *v, int n);

/* Altura y acimut de un punto del cielo. */
void   cielo_altura(double ar, double dec, double t, double lat, double lon, double *alt, double *az);

typedef struct { double lat, lon, mhz, kw; } Transmisor;
typedef struct {
    double indice;                       /* cuántos meteoros se detectarían, en unidades arbitrarias: solo sirve para comparar */
    double az, alt;                      /* desde la estación, hacia dónde se refleja la mayor parte; NAN si nada */
} Reflejo;
/* La geometría: el rastro tiene que ser tangente a un elipsoide con focos en el transmisor y el receptor. La potencia: Recomendación
 * UIT-R P.843-1, rastros subdensos, con antenas isótropas. Los meteoros con más de q electrones por metro van como 1/q,
 * y la q de cada uno, como el seno de la altura del radiante (Ceplecha y otros, 1998, Space Science Reviews 84, 327).
 * kms: NAN toma 40. */
Reflejo  meteoros_reflejo(const Transmisor *x, double lat, double lon, double ar, double dec, double kms, double t);
double   meteoros_altura(double mhz);    /* la altura típica del rastro, km (P.843-1, ecuación 15) */

/* ---- el conteo a mano ---- */
/* Un renglón por hecho, siempre al final: «AAAA-MM-DDThh:mm:ssZ;que;transmisor;MHz». que: inicio, corto, largo, borrar o fin. */
typedef struct {
    char   dia[9];                       /* UTC, AAAAMMDD */
    int    cortos[24], largos[24];
    double segundos[24];                 /* escuchando */
    char   transmisor[80];               /* el último usado ese día */
} DiaMeteoros;
/* `ahora` cierra una escucha que sigue abierta. Una que quedó sin fin, por un corte, vale hasta su último ping. Devuelve los días, del más nuevo al
 * más viejo; liberar con free. */
int  meteoros_dias(const char *texto, double ahora, int abierta, DiaMeteoros **v);
void meteoros_renglon(double t, const char *que, const char *transmisor, double mhz, char *b, int n);

#endif
