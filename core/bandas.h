/* Planes de banda: qué es cada frecuencia, según la UIT, la IARU, el país o el propio usuario.
 * Copyright (C) 2026 Santiago Roland, Sculptor Astro Soft. GPL v3 o posterior.
 *
 * Un plan es un archivo de texto (UTF-8) que se corrige con cualquier editor. Primero van sus datos y después las filas:
 *
 *   # nombre: Uruguay
 *   # codigo: UY                       país (ISO 3166, dos letras), IARU-R2 o UIT-R2
 *   # capa: pais                       uit, iaru, pais o propia
 *   # region: 2                        de la UIT: 1, 2 o 3
 *   # fuente: …                        de dónde salió. Obligatoria
 *   # norma: 2023-03-01                desde cuándo rige (opcional)
 *   # revisado: 2026-12-25             cuándo se comparó con la fuente (opcional)
 *   # categorias: Inicial,General,Superior      (opcional)
 *   tipo;desde_khz;hasta_khz;servicio;banda;estado;modos;ancho_hz;potencias;nota
 *   banda;7000;7300;aficionados;40 m;primario;;;Inicial=100 PEP,General=600 PEP,Superior=1500 PEP;
 *   tramo;7000;7040;aficionados;40 m;;CW;;;
 *
 * «banda» es lo atribuido, con su estado y sus potencias; «tramo», cómo se usa una parte. Los tramos se pueden superponer
 * (el plan de la IARU lo hace) y puede haber huecos. Lo que no se sabe va vacío. Las líneas que empiezan con # y no son
 * un dato son comentarios.
 *
 * Los límites se guardan en Hz enteros: 5351,5 kHz es exacto y 81,5 GHz entra. El decimal puede ser punto o coma.
 *
 * Sin GTK ni GLib. Las funciones no dependen del idioma del sistema (strtod sí).
 */
#ifndef IONO_BANDAS_H
#define IONO_BANDAS_H

#include <stddef.h>

typedef long long Hz;

typedef enum { CAPA_UIT, CAPA_IARU, CAPA_PAIS, CAPA_PROPIA } Capa;
typedef enum { ESTADO_NO_DICE, ESTADO_PRIMARIO, ESTADO_SECUNDARIO } Estado;

/* Modos de un tramo. 0: el plan no lo dice. */
enum {
    MODO_CW = 1, MODO_DIGI = 2, MODO_SSB = 4, MODO_AM = 8, MODO_FM = 16, MODO_DV = 32 /* voz digital */,
    MODO_ATV = 64 /* televisión */, MODO_TODOS = 128, MODO_GUARDA = 256 /* banda de guarda: no se transmite */
};

#define MAX_CATEGORIAS 8

typedef struct {
    double watts;             /* 0: esa categoría no puede usar la banda; -1: el plan no lo dice */
    char   medida[8];         /* "PEP" o "PIRE" */
} Potencia;

typedef struct {
    int      es_tramo;
    Hz       desde, hasta;    /* incluye «desde»; «hasta» es del siguiente, salvo que no haya otro */
    char     servicio[32];
    char     banda[24];
    Estado   estado;
    unsigned modos;
    int      ancho_hz;        /* 0: no lo dice */
    Potencia potencia[MAX_CATEGORIAS];
    char     nota[200];
    int      linea;           /* del archivo, para los avisos */
} Fila;

typedef struct {
    char nombre[80], codigo[16], fuente[300], norma[12], revisado[12];
    Capa capa;
    int  region;              /* 0: no lo dice */
    int  n_categorias;
    char categorias[MAX_CATEGORIAS][24];
    int  n;
    Fila *filas;              /* en el orden del archivo */
} Plan;

/* Lee un plan. Devuelve 0 y el plan, o -1 y en err qué está mal y en qué línea; en ese caso no queda nada a medias.
 * El plan se libera con plan_liberar. */
int  plan_leer_texto(const char *texto, Plan *p, char *err, size_t nerr);
int  plan_leer(const char *ruta, Plan *p, char *err, size_t nerr);
void plan_liberar(Plan *p);

/* Lo que no impide usarlo pero conviene mirar: tramos superpuestos, huecos, o un tramo fuera de su banda. Escribe un
 * renglón por aviso en `out` (puede ser NULL) y devuelve cuántos hay. */
int  plan_avisos(const Plan *p, char *out, size_t nout);

/* La banda o el tramo de una frecuencia, o NULL. En un límite compartido, la que empieza ahí. Si hay varios
 * superpuestos, el más angosto. */
const Fila *plan_banda(const Plan *p, Hz f);
const Fila *plan_tramo(const Plan *p, Hz f);

/* Cuánto puede transmitir una categoría (sin distinguir mayúsculas) en una frecuencia. watts -1 si el plan no lo dice, y
 * 0 si no puede o si la frecuencia no está en ninguna banda de un plan que sí trae potencias. */
Potencia plan_potencia(const Plan *p, Hz f, const char *categoria);

/* Busca el plan de un código («UY») en las carpetas, en orden: la del usuario va primero y gana. 1 si lo encontró, 0 si
 * no hay (no es un error: esa capa queda vacía) y -1 si está pero no se pudo leer. */
int  plan_buscar(const char *const *carpetas, const char *codigo, Plan *p, char *err, size_t nerr);

/* "5351,5", "5351.5": de kHz a Hz. -1 si no es un número, es negativo o tiene fracciones de Hz. */
Hz   leer_khz(const char *s);
/* Lo que escribe una persona: "7150", "7150 kHz", "7.15 MHz", "14,2M", "10 GHz". Sin unidad son kHz, salvo que sea menos
 * de 100: ahí se entiende MHz, porque «14.2» es siempre 14,2 MHz. -1 si no se entiende. */
Hz   leer_frecuencia(const char *s);
/* Para mostrar: en kHz hasta 30 MHz, después en MHz y desde 10 GHz en GHz. */
const char *texto_frecuencia(Hz f, char *buf, size_t n);
/* Al revés, sin ceros de más: "5351.5". */
const char *escribir_khz(Hz f, char *buf, size_t n);
/* "CW, digital"; "" si no dice. */
const char *nombre_modos(unsigned modos, char *buf, size_t n);

#endif
