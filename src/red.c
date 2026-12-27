/* Ionosphera — bajar archivos (ver red.h). Es el modo de Observatorium, con la revisión antes de reemplazar.
 * Copyright (C) 2026 Santiago Roland, Sculptor Astro Soft. GPL v3 o posterior. */
#include "red.h"
#include "version.h"

#include <glib/gstdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include "../core/sas_compat.h"

#define AGENTE "Ionosphera/" IONO_VERSION " (+https://github.com/sculptor-astro-soft/ionosphera)"

typedef struct { char *url, *destino, *tmp; RedSirve sirve; RedFin fin; gpointer dato; } Pedido;
static GQueue cola = G_QUEUE_INIT;
static Pedido *actual;

static void seguir(void);

int red_ocupada(void) { return actual != NULL; }

int red_hay_programa(void)
{
    char *c = g_find_program_in_path("curl"), *w = c ? NULL : g_find_program_in_path("wget");
    int hay = c || w;
    g_free(c);
    g_free(w);
    return hay;
}

static void terminar(Pedido *p, int ok)
{
    struct stat st;
    ok = ok && stat(p->tmp, &st) == 0 && st.st_size > 0 && (!p->sirve || p->sirve(p->tmp, p->dato)) && rename(p->tmp, p->destino) == 0;
    if (!ok) unlink(p->tmp);
    actual = NULL;
    if (p->fin) p->fin(ok, p->dato);
    g_free(p->url); g_free(p->destino); g_free(p->tmp); g_free(p);
    seguir();
}

static void al_salir(GPid pid, gint estado, gpointer d)
{
    g_spawn_close_pid(pid);
    terminar(d, WIFEXITED(estado) && WEXITSTATUS(estado) == 0);
}

static gboolean no_arranco(gpointer d) { terminar(d, 0); return FALSE; }

static gboolean lanzar(char **argv, GPid *pid)
{
#ifdef _WIN32
    void *h = NULL;
    if (sas_spawn_bg(argv, 0, &h) != 0) return FALSE;
    *pid = h;
    return TRUE;
#else
    return g_spawn_async(NULL, argv, NULL, G_SPAWN_DO_NOT_REAP_CHILD | G_SPAWN_STDOUT_TO_DEV_NULL | G_SPAWN_STDERR_TO_DEV_NULL, NULL, NULL, pid, NULL);
#endif
}

/* No todo curl trae zlib, y con --compressed fallaría. */
static int con_gzip(const char *curl)
{
    static int si = -1;
#ifdef _WIN32
    si = 0;
#endif
    if (si < 0) {
        char *argv[] = { (char *)curl, "--version", NULL }, *t = NULL;
        si = g_spawn_sync(NULL, argv, NULL, G_SPAWN_STDERR_TO_DEV_NULL, NULL, NULL, &t, NULL, NULL, NULL) && t && strstr(t, "libz");
        g_free(t);
    }
    return si;
}

static void seguir(void)
{
    if (actual || !(actual = g_queue_pop_head(&cola))) return;
    Pedido *p = actual;
    char *curl = g_find_program_in_path("curl"), *wget = curl ? NULL : g_find_program_in_path("wget");
    const char *c[] = { curl, "-fsSL", "-A", AGENTE, "--connect-timeout", "15", "--max-time", "600", "--speed-limit", "200", "--speed-time", "30", "--max-filesize", "20000000", "-o", p->tmp, p->url,
                        curl && con_gzip(curl) ? "--compressed" : NULL, NULL };
    const char *w[] = { wget, "-q", "-U", AGENTE, "-T", "30", "-t", "1", "-O", p->tmp, p->url, NULL };
    GPid pid;
    if ((curl || wget) && lanzar((char **)(curl ? c : w), &pid)) g_child_watch_add(pid, al_salir, p);
    else g_idle_add(no_arranco, p);
    g_free(curl);
    g_free(wget);
}

void red_bajar(const char *url, const char *destino, RedSirve sirve, RedFin fin, gpointer dato)
{
    Pedido *p = g_new0(Pedido, 1);
    char *dir = g_path_get_dirname(destino);
    g_mkdir_with_parents(dir, 0755);
    g_free(dir);
    p->url = g_strdup(url);
    p->destino = g_strdup(destino);
    p->tmp = g_strdup_printf("%s.%d.parte", destino, (int)getpid());
    p->sirve = sirve;
    p->fin = fin;
    p->dato = dato;
    g_queue_push_tail(&cola, p);
    seguir();
}
