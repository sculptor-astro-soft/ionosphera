/* Qué es una frecuencia según cada plan, en la terminal. Sirve para probar los planes mientras no está la ventana.
 * Copyright (C) 2026 Santiago Roland, Sculptor Astro Soft. GPL v3 o posterior.
 *
 *   ionosphera-bandas [--pais UY] [--region 2] [--categoria General] 7150      (kHz)
 *   ionosphera-bandas --revisar mi-plan.csv
 *
 * Busca primero en ~/.config/ionosphera/bandas y después en DATADIR/bandas (o en $IONO_DATOS/bandas). */
#include "../core/bandas.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef DATADIR
#define DATADIR "data"
#endif

static int revisar(const char *ruta)
{
    Plan p;
    char err[400], avisos[8000];
    if (plan_leer(ruta, &p, err, sizeof err)) { fprintf(stderr, "%s\n", err); return 1; }
    int n = plan_avisos(&p, avisos, sizeof avisos);
    printf("%s (%s): %d filas, sin errores", p.nombre, p.codigo, p.n);
    if (n) printf(", %d avisos:\n%s", n, avisos);
    else printf(".\n");
    plan_liberar(&p);
    return 0;
}

static void mostrar(const char *const *dirs, const char *codigo, const char *titulo, Hz f, const char *categoria, const char *propio)
{
    Plan p;
    char err[400], a[32], b[32], m[120];
    int r = plan_buscar(dirs, codigo, &p, err, sizeof err);
    if (r < 0) { printf("%s: %s\n", titulo, err); return; }
    if (!r) { printf("%s: no hay plan de %s. Podés cargar uno en %s/\n", titulo, codigo, propio); return; }
    printf("%s: %s\n", titulo, p.nombre);
    const Fila *ba = plan_banda(&p, f), *tr = plan_tramo(&p, f);
    if (!ba) printf("  fuera de sus bandas\n");
    else {
        printf("  %s, %s, de %s a %s kHz%s", ba->servicio, ba->banda, escribir_khz(ba->desde, a, sizeof a), escribir_khz(ba->hasta, b, sizeof b),
               ba->estado == ESTADO_PRIMARIO ? ", primario" : ba->estado == ESTADO_SECUNDARIO ? ", secundario" : "");
        printf("%s%s\n", *ba->nota ? ". " : "", ba->nota);
    }
    if (tr) {
        printf("  de %s a %s kHz: %s", escribir_khz(tr->desde, a, sizeof a), escribir_khz(tr->hasta, b, sizeof b),
               tr->modos ? nombre_modos(tr->modos, m, sizeof m) : "sin modo fijado");
        if (tr->ancho_hz) printf(", hasta %d Hz", tr->ancho_hz);
        printf("%s%s\n", *tr->nota ? ". " : "", tr->nota);
    }
    if (ba && categoria) {
        Potencia w = plan_potencia(&p, f, categoria);
        if (w.watts > 0) printf("  %s: hasta %g W %s\n", categoria, w.watts, w.medida);
        else if (w.watts == 0) printf("  %s: no puede transmitir acá\n", categoria);
        else if (p.capa == CAPA_PAIS) printf("  el plan no dice nada de la categoría %s\n", categoria);
    }
    printf("  fuente: %s\n", p.fuente);
    plan_liberar(&p);
}

int main(int argc, char **argv)
{
    const char *pais = NULL, *region = "2", *categoria = NULL, *frec = NULL;
    for (int k = 1; k < argc; k++) {
        const char *o = argv[k];
        if (!strncmp(o, "--", 2) && k + 1 < argc) {
            const char *v = argv[++k];
            if (!strcmp(o, "--revisar")) return revisar(v);
            else if (!strcmp(o, "--pais")) pais = v;
            else if (!strcmp(o, "--region")) region = v;
            else if (!strcmp(o, "--categoria")) categoria = v;
            else frec = NULL, k = argc;
        } else frec = o;
    }
    Hz f = frec ? leer_khz(frec) : -1;
    if (f < 0 || strlen(region) != 1 || !strchr("123", *region)) {
        fprintf(stderr, "uso: ionosphera-bandas [--pais UY] [--region 1|2|3] [--categoria General] kHz\n"
                        "     ionosphera-bandas --revisar archivo.csv\n");
        return 2;
    }
    char propio[1000], comun[1000], cod[16];
    const char *xdg = getenv("XDG_CONFIG_HOME"), *casa = getenv("HOME"), *datos = getenv("IONO_DATOS");
    if (xdg && *xdg) snprintf(propio, sizeof propio, "%s/ionosphera/bandas", xdg);
    else snprintf(propio, sizeof propio, "%s/.config/ionosphera/bandas", casa ? casa : ".");
    snprintf(comun, sizeof comun, "%s/bandas", datos && *datos ? datos : DATADIR);
    const char *dirs[] = { propio, comun, NULL };

    snprintf(cod, sizeof cod, "UIT-R%s", region);
    mostrar(dirs, cod, "Radiodifusión", f, NULL, propio);
    snprintf(cod, sizeof cod, "IARU-R%s", region);
    mostrar(dirs, cod, "Recomendado", f, NULL, propio);
    if (pais) mostrar(dirs, pais, "Permitido", f, categoria, propio);
    printf("Orientativo. Antes de transmitir, consultá la norma de tu país.\n");
    return 0;
}
