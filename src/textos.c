/* Ionosphera — los planes incluidos están en español; acá se traducen sus palabras repetidas. Lo que escribió otra
 * persona en su plan se muestra tal cual.
 * Copyright (C) 2026 Santiago Roland, Sculptor Astro Soft. GPL v3 o posterior. */
#include "app.h"
#include "i18n.h"

#include <string.h>

/* Para que xgettext las encuentre: son las que aparecen en data/bandas. */
static const char *const PALABRAS[] = {
    N_("aficionados"), N_("radiodifusión"), N_("onda larga"), N_("onda media"),
    N_("prioridad para contactos entre continentes"), N_("estaciones automáticas de datos"), N_("AM hasta 6 kHz"),
    N_("preferido en concursos"), N_("radiofaros"), N_("entradas de repetidoras"), N_("salidas de repetidoras"),
    N_("solo entradas de repetidoras"), N_("según el uso local"), N_("señales débiles"), N_("solo los radiofaros internacionales (IBP)"),
    N_("de 28199 a 28201 solo los internacionales (IBP)"), N_("digital hasta 200 Hz"), N_("CW lenta"), N_("QRP en SSB"), N_("imagen"),
    N_("emergencias"), N_("voz digital"), N_("preferido para AM"), N_("satélites"), N_("solo satélites"), N_("llamada en FM"),
    N_("llamada"), N_("admite radiocontrol"), N_("pasarelas de voz por Internet"), N_("rebote lunar"), N_("enlaces de repetidoras"),
    N_("uso mixto y enlaces de control"), N_("banda ancha y televisión"), N_("solo en la zona tropical"), N_("solo en parte de África"),
    N_("PIRE"), N_("hasta 1 kW PEP en rebote lunar"), N_("hasta 30 dBW PIRE en rebote lunar"),
};

static const char *palabra(const char *s)
{
    for (guint k = 0; k < G_N_ELEMENTS(PALABRAS); k++) if (!strcmp(s, PALABRAS[k])) return _(PALABRAS[k]);
    return s;
}

const char *texto_servicio(const char *s) { return palabra(s); }
const char *texto_banda(const char *s) { return palabra(s); }

char *texto_modos(unsigned m)
{
    static const struct { unsigned bit; const char *n; } M[] = {
        { MODO_CW, "CW" }, { MODO_DIGI, N_("digital") }, { MODO_SSB, "SSB" }, { MODO_AM, "AM" }, { MODO_FM, "FM" },
        { MODO_DV, N_("voz digital") }, { MODO_ATV, N_("televisión") }, { MODO_TODOS, N_("todos los modos") },
        { MODO_GUARDA, N_("guarda: no transmitir") } };
    GString *s = g_string_new(NULL);
    for (guint k = 0; k < G_N_ELEMENTS(M); k++)
        if (m & M[k].bit) g_string_append_printf(s, "%s%s", s->len ? ", " : "", _(M[k].n));
    return g_string_free(s, FALSE);
}

/* Las notas son una lista separada por comas, y cada parte puede ser «palabra: valor». */
char *texto_nota(const char *nota)
{
    char **p = g_strsplit(nota, ", ", -1);
    GString *s = g_string_new(NULL);
    for (int i = 0; p[i]; i++) {
        if (i) g_string_append(s, ", ");
        char *dos = strstr(p[i], ": ");
        if (dos) {
            *dos = 0;
            g_string_append_printf(s, "%s: %s", palabra(p[i]), palabra(dos + 2));
        } else g_string_append(s, palabra(p[i]));
    }
    g_strfreev(p);
    return g_string_free(s, FALSE);
}
