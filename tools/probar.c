/* Lee con el núcleo de Ionosphera los archivos que se bajaron, para ver si los formatos reales son los que espera.
 * Lo usa tools/probar.sh.   probar clima CARPETA  |  probar feed ARCHIVO…
 * Copyright (C) 2026 Santiago Roland, Sculptor Astro Soft. GPL v3 o posterior. */
#include "../core/clima.h"
#include "../core/noticias.h"

#include <math.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "../core/sas_compat.h"

static const char *hora(double t)
{
    static char b[32];
    time_t x = (time_t)t;
    struct tm m;
    if (!isfinite(t)) return "sin fecha";
    gmtime_r(&x, &m);
    strftime(b, sizeof b, "%Y-%m-%d %H:%M UTC", &m);
    return b;
}

static int clima(const char *dir)
{
    static const struct { const char *n; int (*leer)(Clima *, const JVal *); } F[] = { { "escalas", clima_leer_escalas }, { "rayos", clima_leer_rayos }, { "kp", clima_leer_kp },
        { "velocidad", clima_leer_velocidad }, { "campo", clima_leer_campo }, { "flujo", clima_leer_flujo } };
    Clima c;
    int mal = 0;
    clima_iniciar(&c);
    for (size_t k = 0; k < sizeof F / sizeof *F; k++) {
        char r[1200];
        snprintf(r, sizeof r, "%s/%s.json", dir, F[k].n);
        JVal *j = json_load(r);
        int ok = j && F[k].leer(&c, j);
        printf("  %-10s %s\n", F[k].n, ok ? "bien" : j ? "MAL: el formato no es el esperado" : "MAL: falta o no es JSON");
        mal += !ok;
        if (j) json_free(j);
    }
    char b[16];
    if (c.n_rayos) {
        int k = c.n_rayos - 1, sin = 0;
        for (int i = 0; i < c.n_rayos; i++) sin += isnan(c.rayos[i].v);
        while (k > 0 && isnan(c.rayos[k].v)) k--;
        printf("  rayos X: %d medidas (%d sin dato), la última %s, %s; 1 dB con el Sol en el cenit: %.1f MHz\n", c.n_rayos, sin, clase_rayos(c.rayos[k].v, b, sizeof b), hora(c.rayos[k].t), haf(c.rayos[k].v, 90));
    }
    if (c.n_kp) {
        int med = 0, ult = -1;
        double ahora = (double)time(NULL);
        for (int i = 0; i < c.n_kp; i++) if (kp_medido(&c.kp[i], ahora)) { med++; ult = i; }
        printf("  Kp: %d medidos y %d en curso o pronosticados", med, c.n_kp - med);
        if (ult >= 0) printf("; el último medido, %.2f, %s", c.kp[ult].kp, hora(c.kp[ult].t));
        printf("\n");
    }
    printf("  escalas: R%d S%d G%d, %s\n", c.ahora.r, c.ahora.s, c.ahora.g, c.ahora.hay ? hora(c.ahora.t) : "sin dato");
    for (int i = 0; i < 3; i++) printf("    día %d: R1-R2 %d %%, R3+ %d %%, S1+ %d %%, G%d, %s\n", i + 1, c.dia[i].p_r12, c.dia[i].p_r3, c.dia[i].p_s1, c.dia[i].g, c.dia[i].hay ? hora(c.dia[i].t) : "sin dato");
    printf("  viento %.0f km/s, %s\n", c.velocidad.v, hora(c.velocidad.t));
    printf("  Bz %.1f y Bt %.1f nT, %s\n", c.bz.v, c.bt.v, hora(c.bz.t));
    printf("  flujo de 10,7 cm %.0f, %s\n", c.flujo.v, hora(c.flujo.t));
    clima_liberar(&c);
    return mal;
}

static int feed(const char *ruta)
{
    Feed f;
    if (!feed_leer(ruta, &f)) { printf("  MAL: no es un feed\n"); return 1; }
    int sin_fecha = 0, sin_enlace = 0, sin_resumen = 0, audio = 0;
    for (int k = 0; k < f.n; k++) { sin_fecha += isnan(f.v[k].t); sin_enlace += !*f.v[k].enlace; sin_resumen += !*f.v[k].resumen; audio += *f.v[k].audio != 0; }
    printf("  «%s»: %d noticias; sin fecha %d, sin enlace %d, sin resumen %d, con audio %d\n", f.nombre, f.n, sin_fecha, sin_enlace, sin_resumen, audio);
    for (int k = 0; k < f.n && k < 2; k++) printf("    %s  %s\n      [%.110s]\n", hora(f.v[k].t), f.v[k].titulo, f.v[k].resumen);
    int mal = !f.n || sin_fecha == f.n || sin_enlace == f.n;
    feed_liberar(&f);
    return mal;
}

int main(int argc, char **argv)
{
    int mal = 0;
    if (argc == 3 && !strcmp(argv[1], "clima")) return clima(argv[2]) != 0;
    if (argc >= 3 && !strcmp(argv[1], "feed")) { for (int k = 2; k < argc; k++) mal += feed(argv[k]); return mal != 0; }
    fprintf(stderr, "uso: probar clima CARPETA | probar feed ARCHIVO…\n");
    return 2;
}
