/* Pruebas del núcleo: sin GTK y sin red. Los planes de texto de acá son inventados para la prueba; los de data/bandas se
 * comparan con números leídos en cada fuente. */
#include "../core/antena.h"
#include "../core/bandas.h"
#include "../core/clima.h"
#include "../core/solar.h"
#include "../core/malla.h"
#include "../core/estacion.h"
#include "../core/contacto.h"
#include "../core/geo.h"
#include "../core/noticias.h"
#include "../core/emisoras.h"
#include "../core/escuchas.h"
#include "../core/eventos.h"
#include "../core/fm.h"
#include "../core/meteoros.h"
#include <time.h>
#include "../core/sas_compat.h"
#include "../core/propagacion.h"

#include <locale.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int hechas, malas;
#define VER(c) do { hechas++; if (!(c)) { malas++; printf("MAL  %s:%d  %s\n", __FILE__, __LINE__, #c); } } while (0)

#define CAB "tipo;desde_khz;hasta_khz;servicio;banda;estado;modos;ancho_hz;potencias;nota\n"
#define DAT "# nombre: Prueba\n# codigo: XX\n# capa: propia\n# fuente: inventado\n# categorias: Uno,Dos\n"

static void numeros(void)
{
    char b[32];
    VER(leer_khz("7000") == 7000000);
    VER(leer_khz("5351.5") == 5351500 && leer_khz("5351,5") == 5351500);
    VER(leer_khz("0.001") == 1 && leer_khz("7.1000") == 7100);
    VER(leer_khz("81500000") == 81500000000LL);              /* no entra en 32 bits */
    VER(leer_khz("") == -1 && leer_khz(".") == -1 && leer_khz("-7") == -1 && leer_khz("7e3") == -1);
    VER(leer_khz("7.0001") == -1 && leer_khz("7.1.2") == -1 && leer_khz("99999999999999999999") == -1);
    VER(!strcmp(escribir_khz(5351500, b, sizeof b), "5351.5") && !strcmp(escribir_khz(7000000, b, sizeof b), "7000"));
    VER(!strcmp(escribir_khz(1050, b, sizeof b), "1.05"));
}

static int falla(const char *texto, const char *que)
{
    Plan p;
    char err[400] = "";
    int r = plan_leer_texto(texto, &p, err, sizeof err);
    if (!r) plan_liberar(&p);
    else if (p.filas || p.n) return 0;                       /* quedó algo a medias */
    if (r && strstr(err, que)) return 1;
    printf("     dijo: «%s»\n", err);
    return 0;
}

static void errores(void)
{
    VER(falla("", "encabezado"));
    VER(falla(DAT "cualquier cosa\n", "línea 6"));
    VER(falla(DAT CAB, "ninguna fila"));
    VER(falla(CAB "banda;1;2;a;;;;;;\n", "obligatorios"));
    VER(falla("# nombre: a\n# codigo: XX\n# capa: propia\n" CAB "banda;1;2;a;;;;;;\n", "fuente"));
    VER(falla(DAT "# region: 4\n" CAB, "región"));
    VER(falla(DAT CAB "banda;1;2;a;;;;;\n", "línea 7: tiene 9 columnas"));
    VER(falla(DAT CAB "banda;1;2;a;;;;;;;\n", "tiene 11 columnas"));
    VER(falla(DAT CAB "banda;200;100;a;;;;;;\n", "no es menor"));
    VER(falla(DAT CAB "banda;100;100;a;;;;;;\n", "no es menor"));
    VER(falla(DAT CAB "banda;1;2;a;;;;;;\nbanda;x;2;a;;;;;;\n", "línea 8: «x»"));
    VER(falla(DAT CAB "cosa;1;2;a;;;;;;\n", "«cosa»"));
    VER(falla(DAT CAB "banda;1;2;;;;;;;\n", "servicio"));
    VER(falla(DAT CAB "banda;1;2;a;;tal vez;;;;\n", "«tal vez»"));
    VER(falla(DAT CAB "tramo;1;2;a;;;CW,XYZ;;;\n", "modo"));
    VER(falla(DAT CAB "tramo;1;2;a;;;;ancho;;\n", "ancho en Hz"));
    VER(falla(DAT CAB "banda;1;2;a;;;;;Tres=5;\n", "«Tres»"));
    VER(falla(DAT CAB "banda;1;2;a;;;;;Uno=mucho;\n", "«mucho»"));
    VER(falla(DAT CAB "banda;1;2;a;;;;;Uno=5 HP;\n", "PEP o PIRE"));
    VER(falla(DAT CAB "banda;1;2;a;;;;;Uno=5,uno=6;\n", "dos veces"));
    char largo[900];
    memset(largo, 'a', sizeof largo - 1);
    largo[sizeof largo - 1] = 0;
    char t[1400];
    snprintf(t, sizeof t, DAT CAB "banda;1;2;a;;;;;;%s\n", largo);
    VER(falla(t, "demasiado largo"));
}

static void consultas(void)
{
    Plan p;
    char err[400], m[100], av[1000];
    /* Con la marca del Bloc de notas, fin de línea de Windows, espacios, mayúsculas y sin salto al final. */
    VER(!plan_leer_texto("\xEF\xBB\xBF" "# nombre: Prueba\r\n# codigo: XX\r\n# capa: Propia\r\n# fuente: inventado: a mano\r\n"
        "# categorias: Uno, Dos\r\n# un comentario\r\n\r\n" CAB
        "BANDA; 100 ;200;aficionados;b1;Primario;;;uno=10 PEP;\r\n"
        "banda;200;300;aficionados;b2;secundario;;;;\r\n"
        "tramo;100;150;aficionados;b1;;cw, digi;500;;nota\r\n"
        "tramo;140;160;aficionados;b1;;SSB;;;\r\n"
        "tramo;170;200;aficionados;b1;;TODOS;;;", &p, err, sizeof err));
    VER(p.n == 5 && p.capa == CAPA_PROPIA && p.region == 0 && !strcmp(p.fuente, "inventado: a mano"));
    VER(plan_banda(&p, 100000) == &p.filas[0] && plan_banda(&p, 99999) == NULL);
    VER(plan_banda(&p, 200000) == &p.filas[1]);              /* el límite compartido es de la que empieza */
    VER(plan_banda(&p, 300000) == &p.filas[1] && plan_banda(&p, 300001) == NULL);
    VER(plan_tramo(&p, 145000) == &p.filas[3]);              /* de dos superpuestos, el más angosto */
    VER(plan_tramo(&p, 165000) == NULL);
    VER(p.filas[2].ancho_hz == 500 && !strcmp(nombre_modos(p.filas[2].modos, m, sizeof m), "CW, digital"));
    VER(!strcmp(nombre_modos(p.filas[2].modos, m, 4), "CW,"));       /* no se pasa del lugar */
    VER(plan_potencia(&p, 150000, "UNO").watts == 10 && !strcmp(plan_potencia(&p, 150000, "Uno").medida, "PEP"));
    VER(plan_potencia(&p, 150000, "Dos").watts == 0);        /* no está nombrada: no puede */
    VER(plan_potencia(&p, 250000, "Uno").watts == -1);       /* la banda no trae potencias */
    VER(plan_potencia(&p, 500000, "Uno").watts == 0 && plan_potencia(&p, 150000, "Tres").watts == -1);
    VER(plan_avisos(&p, av, sizeof av) == 2);
    VER(strstr(av, "tramos superpuestos de 140 a 150 kHz") && strstr(av, "hueco de 160 a 170 kHz"));
    VER(plan_avisos(&p, NULL, 0) == 2 && plan_avisos(&p, av, 10) == 2 && strlen(av) < 10);
    plan_liberar(&p);

    VER(!plan_leer_texto(DAT CAB "banda;1;5;a;;;;;;\nbanda;4;8;a;;;;;;\ntramo;7;9;a;;;;;;\n", &p, err, sizeof err));
    plan_avisos(&p, av, sizeof av);
    VER(strstr(av, "bandas superpuestas de 4 a 5 kHz") && strstr(av, "tramo fuera de su banda de 8 a 9 kHz"));
    plan_liberar(&p);
}

static void escribir(const char *ruta, const char *t)
{
    FILE *f = fopen(ruta, "wb");
    if (f) { fputs(t, f); fclose(f); }
}

static void carpetas(void)
{
    char dir[] = "/tmp/ionobandasXXXXXX", ruta[100], err[600];
    Plan p;
    if (!mkdtemp(dir)) { VER(!"mkdtemp"); return; }
    const char *dirs[] = { dir, "data/bandas", NULL };
    VER(plan_buscar(dirs, "UY", &p, err, sizeof err) == 1 && !strcmp(p.nombre, "Uruguay"));
    plan_liberar(&p);
    VER(plan_buscar(dirs, "ZZ", &p, err, sizeof err) == 0 && !p.filas);      /* sin plan no es un error */
    VER(plan_buscar(dirs, "../uy", &p, err, sizeof err) == -1 && plan_buscar(dirs, "", &p, err, sizeof err) == -1);
    snprintf(ruta, sizeof ruta, "%s/uy.csv", dir);
    escribir(ruta, "# nombre: El mío\n# codigo: uy\n# capa: propia\n# fuente: inventado\n" CAB "banda;1;2;a;;;;;;\n");
    VER(plan_buscar(dirs, "UY", &p, err, sizeof err) == 1 && !strcmp(p.nombre, "El mío"));  /* gana el del usuario */
    plan_liberar(&p);
    escribir(ruta, "roto");                                  /* roto se dice: no se usa el otro en silencio */
    VER(plan_buscar(dirs, "UY", &p, err, sizeof err) == -1 && strstr(err, "encabezado"));
    escribir(ruta, DAT CAB "banda;1;2;a;;;;;;\n");
    VER(plan_buscar(dirs, "UY", &p, err, sizeof err) == -1 && strstr(err, "«XX»"));
    unlink(ruta);
    rmdir(dir);
    VER(plan_leer("/no/existe", &p, err, sizeof err) == -1 && plan_leer("/tmp", &p, err, sizeof err) == -1);
}

static int limites(const Fila *f, double desde, double hasta)
{
    return f && f->desde == (Hz)(desde * 1000 + 0.5) && f->hasta == (Hz)(hasta * 1000 + 0.5);
}

static void datos(void)
{
    Plan p;
    char err[400], av[4000];
    VER(!plan_leer("data/bandas/uy.csv", &p, err, sizeof err));
    VER(p.capa == CAPA_PAIS && p.region == 2 && p.n_categorias == 3);
    VER(plan_avisos(&p, av, sizeof av) == 0);                /* los tramos cubren cada banda, sin huecos ni solapes */
    VER(limites(plan_banda(&p, 7150000), 7000, 7300) && plan_banda(&p, 7150000)->estado == ESTADO_PRIMARIO);
    VER(limites(plan_tramo(&p, 7030000), 7000, 7040) && plan_tramo(&p, 7030000)->modos == MODO_CW);
    VER(limites(plan_banda(&p, 5360000), 5351.5, 5366.5) && plan_banda(&p, 5360000)->estado == ESTADO_SECUNDARIO);
    VER(plan_potencia(&p, 7100000, "Inicial").watts == 100 && plan_potencia(&p, 14100000, "Inicial").watts == 0);
    VER(plan_potencia(&p, 14100000, "General").watts == 600 && plan_potencia(&p, 10120000, "Superior").watts == 200);
    VER(!strcmp(plan_potencia(&p, 5360000, "Superior").medida, "PIRE") && plan_potencia(&p, 5360000, "Superior").watts == 25);
    VER(limites(plan_banda(&p, 435000000), 430000, 440000) && plan_banda(&p, 425000000) == NULL);
    VER(plan_banda(&p, 77600000000LL)->estado == ESTADO_PRIMARIO && plan_banda(&p, 80000000000LL)->estado == ESTADO_SECUNDARIO);
    plan_liberar(&p);

    VER(!plan_leer("data/bandas/iaru-r2.csv", &p, err, sizeof err));
    /* Los del original: 2 superposiciones (3600-3625 y 144,000-144,025) y 3 huecos en 6 m. */
    VER(plan_avisos(&p, av, sizeof av) == 5);
    VER(strstr(av, "tramos superpuestos de 3600 a 3625") && strstr(av, "tramos superpuestos de 144000 a 144025"));
    VER(strstr(av, "hueco de 51480 a 51500") && strstr(av, "hueco de 51600 a 51620") && strstr(av, "hueco de 51980 a 52000"));
    VER(plan_tramo(&p, 14100000)->ancho_hz == 200 && plan_tramo(&p, 29515000)->modos == MODO_GUARDA);
    VER(limites(plan_banda(&p, 425000000), 420000, 450000));
    plan_liberar(&p);

    /* 7250 kHz: radiodifusión en las regiones 1 y 3, no en la 2. */
    for (int r = 1; r <= 3; r++) {
        char ruta[60];
        snprintf(ruta, sizeof ruta, "data/bandas/uit-r%d.csv", r);
        VER(!plan_leer(ruta, &p, err, sizeof err) && p.region == r && plan_avisos(&p, NULL, 0) == 0);
        VER((plan_banda(&p, 7250000) != NULL) == (r != 2));
        VER(limites(plan_banda(&p, 9500000), 9400, 9900));
        VER((plan_banda(&p, 200000) != NULL) == (r == 1) && (plan_banda(&p, 1700000) != NULL) == (r == 2));
        plan_liberar(&p);
    }
}

static void frecuencias(void)
{
    char b[40];
    VER(leer_frecuencia("7150") == 7150000 && leer_frecuencia(" 7150 kHz ") == 7150000);
    VER(leer_frecuencia("7.15 MHz") == 7150000 && leer_frecuencia("14,2M") == 14200000 && leer_frecuencia("10.368 GHz") == 10368000000LL);
    VER(leer_frecuencia("14.2") == 14200000 && leer_frecuencia("135.7") == 135700);
    VER(leer_frecuencia("") == -1 && leer_frecuencia("MHz") == -1 && leer_frecuencia("7 metros") == -1 && leer_frecuencia("7a") == -1);
    VER(leer_frecuencia("9999 GHz") == -1 && leer_frecuencia("7.1.2") == -1 && leer_frecuencia("-7") == -1);
    VER(!strcmp(texto_frecuencia(5351500, b, sizeof b), "5351.5 kHz") && !strcmp(texto_frecuencia(144200000, b, sizeof b), "144.2 MHz"));
    VER(!strcmp(texto_frecuencia(24050000000LL, b, sizeof b), "24.05 GHz") && !strcmp(texto_frecuencia(1240000000LL, b, sizeof b), "1240 MHz"));
}

static int cerca(double a, double b) { return fabs(a - b) < 1e-9; }

static void estacion(void)
{
    char l[12];
    double la, lo;
    /* Un ejemplo hecho a mano: 56,16 O y 34,9 S. (123,84 / 20 = 6, G; 3,84 / 2 = 1; 1,84 × 12 = 22, w…) */
    VER(!strcmp(coord_a_locator(-34.9, -56.16, 6, l, sizeof l), "GF15wc"));
    VER(!strcmp(coord_a_locator(-34.9, -56.16, 4, l, sizeof l), "GF15"));
    VER(!strcmp(coord_a_locator(0, 0, 6, l, sizeof l), "JJ00aa") && !strcmp(coord_a_locator(-90, -180, 6, l, sizeof l), "AA00aa"));
    VER(!strcmp(coord_a_locator(90, 179.9999, 6, l, sizeof l), "RR99xx") && !strcmp(coord_a_locator(0, 180, 4, l, sizeof l), "AJ00"));
    VER(!*coord_a_locator(NAN, 0, 6, l, sizeof l) && !*coord_a_locator(91, 0, 6, l, sizeof l) && !*coord_a_locator(0, 0, 6, l, 6));
    VER(locator_a_coord("gf15WC", &la, &lo) && fabs(la + 34.9) < 1.0 / 48 && fabs(lo + 56.16) < 1.0 / 24);
    VER(locator_a_coord("JJ", &la, &lo) && cerca(la, 5) && cerca(lo, 10));
    VER(!locator_a_coord("", &la, &lo) && !locator_a_coord("GF1", &la, &lo) && !locator_a_coord("SF15", &la, &lo) && !locator_a_coord("GF15yc", &la, &lo));
    int mal = 0;                                   /* ida y vuelta: el centro de un cuadro cae en ese cuadro */
    for (int i = 0; i < 18; i++) for (int j = 0; j < 18; j++) for (int k = 0; k < 10; k++) {
        char a[9] = { (char)('A' + i), (char)('A' + j), (char)('0' + k), (char)('9' - k), (char)('a' + 2 * k), (char)('x' - 2 * k), 0 };
        if (!locator_a_coord(a, &la, &lo) || strcmp(coord_a_locator(la, lo, 6, l, sizeof l), a)) mal++;
    }
    VER(mal == 0);

    VER(leer_coordenada("-34.9", 1, &la) && cerca(la, -34.9) && leer_coordenada("34,9 S", 1, &la) && cerca(la, -34.9));
    VER(leer_coordenada("34°54'S", 1, &la) && cerca(la, -34.9) && leer_coordenada("34 54 36 s", 1, &la) && cerca(la, -34.91));
    VER(leer_coordenada("56 W", 0, &lo) && lo == -56 && leer_coordenada("56 O", 0, &lo) && lo == -56 && leer_coordenada("+10 ", 0, &lo) && lo == 10);
    VER(!leer_coordenada("", 1, &la) && !leer_coordenada("S", 1, &la) && !leer_coordenada("91", 1, &la) && !leer_coordenada("181", 0, &lo));
    VER(!leer_coordenada("34 W", 1, &la) && !leer_coordenada("56 S", 0, &lo) && !leer_coordenada("-34 S", 1, &la));
    VER(!leer_coordenada("34 60 S", 1, &la) && !leer_coordenada("1 2 3 4", 1, &la) && !leer_coordenada("hola", 1, &la));

    VER(paises_n() == 245 && pais_buscar("uy") && pais_buscar("UY")->region == 2);
    VER(!pais_buscar("ZZ") && !pais_buscar("") && !pais_buscar(NULL) && !pais_buscar("URY"));
    for (int k = 0; k < paises_n(); k++) if (pais_buscar(paises_dato(k)->codigo) != paises_dato(k)) mal++;
    VER(mal == 0);                                 /* ordenada: la búsqueda los encuentra a todos */
    /* Los que nombra el Reglamento, y algunos de borde. */
    VER(pais_buscar("RU")->region == 1 && pais_buscar("MN")->region == 1 && pais_buscar("TR")->region == 1 && pais_buscar("IR")->region == 3);
    VER(pais_buscar("IQ")->region == 1 && pais_buscar("GL")->region == 2 && pais_buscar("IS")->region == 1 && pais_buscar("AU")->region == 3);
    VER(!strcmp(pais_nombre(pais_buscar("DE"), "es"), "Alemania") && !strcmp(pais_nombre(pais_buscar("DE"), "xx"), "Germany"));
}

static int a_menos(double a, double b, double e) { return fabs(a - b) <= e; }

static void geometria(void)
{
    double la, lo;
    /* Contra el elipsoide WGS 84 (GeographicLib): en la esfera, distancia al 0,6 % y rumbo a 0,3°. */
    static const double D[][6] = { { -34.9, -56.16, 40.4, -3.7, 9920.0, 37.30 }, { -34.9, -56.16, 35.7, 139.7, 18582.4, 278.07 }, { -34.9, -56.16, -33.9, 151.2, 11874.9, 203.41 } };
    for (int k = 0; k < 3; k++) {
        const double *d = D[k];
        VER(a_menos(geo_distancia(d[0], d[1], d[2], d[3]) / d[4], 1, 0.006) && a_menos(geo_rumbo(d[0], d[1], d[2], d[3]), d[5], 0.8));
        geo_destino(d[0], d[1], geo_rumbo(d[0], d[1], d[2], d[3]), geo_distancia(d[0], d[1], d[2], d[3]), &la, &lo);
        VER(a_menos(la, d[2], 1e-6) && a_menos(lo, d[3], 1e-6));             /* ida y vuelta */
    }
    VER(geo_distancia(10, 20, 10, 20) == 0 && a_menos(geo_distancia(0, 0, 0, 180), MEDIA_VUELTA, 1e-6));
    VER(a_menos(geo_rumbo(0, 0, 10, 0), 0, 1e-9) && a_menos(geo_rumbo(0, 0, 0, 10), 90, 1e-9) && a_menos(geo_rumbo(0, 170, 0, -170), 90, 1e-9));
    /* El Sol, contra astropy (de 2026 a 2035). */
    static const double S[][3] = { { 1798214400, -23.381, -59.968 }, { 1774008000, -0.046, 1.859 }, { 1813536000, 23.436, -179.584 }, { 2075178600, -4.687, 79.633 } };
    for (int k = 0; k < 4; k++) {
        geo_subsolar(S[k][0], &la, &lo);
        VER(a_menos(la, S[k][1], 0.02) && a_menos(lo, S[k][2], 0.02));
        VER(a_menos(geo_altura_sol(S[k][0], la, lo), 90, 1e-5) && a_menos(geo_altura_sol(S[k][0], -la, lo > 0 ? lo - 180 : lo + 180), -90, 1e-5));
    }
}

static int con_json(Clima *c, int (*f)(Clima *, const JVal *), const char *t)
{
    JVal *j = json_parse(t);
    int r = j ? f(c, j) : 0;
    if (j) json_free(j);
    return r;
}

/* Los números de acá son inventados para la prueba; los nombres de los campos y la forma de los textos son los de NOAA. */
static int json_solar(Solar *s, int (*leer)(Solar *, const JVal *), const char *t)
{
    JVal *j = json_parse(t);
    int r = j && leer(s, j);
    if (j) json_free(j);
    return r;
}

static int leer_malla(Malla *m, const char *t, const char *campo)
{
    JVal *j = json_parse(t);
    int r = j ? malla_leer(m, j, campo) : 0;
    if (j) json_free(j);
    return r;
}

static void malla(void)
{
    Malla m;
    memset(&m, 0, sizeof m);
    VER(isnan(malla_valor(&m, 0, 0)));
    VER(leer_malla(&m, "{\"estado\":\"ok\",\"dato_utc\":\"2026-01-01T06:00:00Z\",\"lats\":[-45,0,45],\"lons\":[-180,-90,0,90],\"corrida\":\"20260101T00Z\",\"plazo_h\":6,\"experimental\":true,\"fuente\":\"X\","
                       "\"muf3000\":[[1,2,3,4],[10,20,30,40],[5,null,7,8]]}", "muf3000") == 1);
    VER(m.nlat == 3 && m.nlon == 4 && m.plazo == 6 && m.experimental && !strcmp(m.corrida, "20260101T00Z") && m.dato == leer_hora("2026-01-01T06:00:00Z"));
    VER(malla_valor(&m, 0, 0) == 30 && fabs(malla_valor(&m, 0, 45) - 35) < 1e-6 && fabs(malla_valor(&m, -22.5, 0) - 16.5) < 1e-6);
    VER(fabs(malla_valor(&m, 0, 135) - 25) < 1e-6 && malla_valor(&m, 0, 180) == 10 && malla_valor(&m, 0, -180) == 10);           /* da la vuelta */
    VER(malla_valor(&m, 90, 0) == 7 && malla_valor(&m, -90, 0) == 3);
    VER(isnan(malla_valor(&m, 40, -80)) && isfinite(malla_valor(&m, 0, -80)) && malla_valor(&m, 45, 0) == 7);                       /* solo si el que falta pesa */
    VER(!leer_malla(&m, "{\"a\":1}", "muf3000") && !leer_malla(&m, "[]", "muf3000") && m.nlat == 3);
    VER(!leer_malla(&m, "{\"estado\":\"ok\",\"dato_utc\":\"2026-01-01T06:00:00Z\",\"lats\":[0,1],\"lons\":[0,1],\"x\":[[1,2],[3]]}", "x") && m.nlat == 3);
    VER(!leer_malla(&m, "{\"estado\":\"ok\",\"dato_utc\":\"2026-01-01T06:00:00Z\",\"lats\":[0,1,5],\"lons\":[0,1],\"x\":[[1,2],[3,4],[5,6]]}", "x"));
    VER(!leer_malla(&m, "{\"estado\":\"ok\",\"dato_utc\":\"2026-01-01T06:00:00Z\",\"lats\":[1,0],\"lons\":[0,1],\"x\":[[1,2],[3,4]]}", "x") && m.nlat == 3);
    VER(leer_malla(&m, "{\"estado\":\"sin_dato\"}", "muf3000") == -1 && m.nlat == 0 && !m.v);
    VER(!strcmp(MALLA_BANDA[malla_banda(28, 1)].nombre, "10 m") && !strcmp(MALLA_BANDA[malla_banda(20, 0.85)].nombre, "20 m") && malla_banda(1, 1) == -1 && malla_banda(NAN, 1) == -1);
    malla_liberar(&m);
}

static void solar(void)
{
    static const char GEO[] = ":Product: Geomagnetic Forecast\n:Issued: 2026 Dec 31 2205 UTC\n#\nNOAA Ap Index Forecast\nObserved Ap 30 Dec 004\nPredicted Ap 01 Jan-03 Jan 010-010-008\n\n"
        "NOAA Geomagnetic Activity Probabilities 01 Jan-03 Jan\nActive                25/40/25\nMinor storm           05/15/05\nModerate storm        01/02/01\nStrong-Extreme storm  01/01/00\n";
    static const char DIAS[] = ":Product: Daily Solar Data            DSD.txt\n:Issued: 1425 UT 25 Dec 2026\n#  Date     10.7cm Number  Hemis. Regions Field  Flux   C  M  X  S  1  2  3\n#-----\n"
        "2026 12 22   87     15       40      0    -999      *   0  0  0  0  0  0  0\n2026 12 23   -1     25       40      1    -999   A9.1   3  2  1  1  0  0  0\n";
    Solar s;
    solar_iniciar(&s);
    VER(json_solar(&s, solar_leer_protones, "[{\"time_tag\":\"2026-01-01T00:05:00Z\",\"flux\":12,\"energy\":\">=10 MeV\"},{\"time_tag\":\"2026-01-01T00:00:00Z\",\"flux\":0,\"energy\":\">=10 MeV\"},{\"time_tag\":\"2026-01-01T00:00:00Z\",\"flux\":3,\"energy\":\">=100 MeV\"},{\"time_tag\":\"2026-01-01T00:00:00Z\",\"flux\":99,\"energy\":\">=1 MeV\"}]"));
    VER(s.protones[0].n == 2 && isnan(s.protones[0].v[0].v) && s.protones[0].v[1].v == 12 && s.protones[1].n == 0 && s.protones[2].n == 1);
    VER(!json_solar(&s, solar_leer_protones, "[]") && !json_solar(&s, solar_leer_protones, "{\"a\":1}") && !json_solar(&s, solar_leer_electrones, "[{\"energy\":\"otra\"}]") && s.protones[0].n == 2);
    VER(json_solar(&s, solar_leer_rayos, "[{\"time_tag\":\"2026-01-01T00:00:00Z\",\"flux\":2e-6,\"energy\":\"0.1-0.8nm\"},{\"time_tag\":\"2026-01-01T00:00:00Z\",\"flux\":9,\"energy\":\"0.05-0.4nm\"}]") && s.rayos.n == 1);
    VER(json_solar(&s, solar_leer_fulguraciones, "[{\"max_time\":\"2026-01-02T00:00:00Z\",\"max_xrlong\":1.5e-5,\"max_class\":\"M1.5\"},{\"max_time\":\"2026-01-01T00:00:00Z\",\"max_xrlong\":2e-6},{\"max_time\":null,\"max_xrlong\":null}]") && s.n_ful == 2 && s.ful[1].flujo == 1.5e-5);
    VER(!json_solar(&s, solar_leer_fulguraciones, "[{\"otra\":1}]") && s.n_ful == 2 && json_solar(&s, solar_leer_fulguraciones, "[]") && s.n_ful == 0);
    VER(json_solar(&s, solar_leer_regiones, "[{\"observed_date\":\"2026-01-01\",\"region\":1000},{\"observed_date\":\"2026-01-02\",\"region\":1001,\"location\":\"N04W06\",\"area\":null,\"spot_class\":null,\"number_spots\":null,\"c_flare_probability\":1,\"m_flare_probability\":1,\"x_flare_probability\":1},"
                                                "{\"observed_date\":\"2026-01-02\",\"region\":1002,\"location\":\"S09E52\",\"area\":60,\"spot_class\":\"Hax\",\"number_spots\":4,\"mag_class\":\"A\",\"c_flare_probability\":10,\"m_flare_probability\":1,\"x_flare_probability\":0}]"));
    VER(s.n_reg == 2 && s.reg[0].numero == 1002 && s.reg[0].area == 60 && s.reg[0].pc == 10 && s.reg[0].px == 0 && !strcmp(s.reg[0].clase, "Hax") && s.reg[1].area == -1 && !*s.reg[1].clase);
    VER(!json_solar(&s, solar_leer_regiones, "[{\"observed_date\":\"\"}]") && s.n_reg == 2);
    VER(json_solar(&s, solar_leer_ciclo, "[{\"time-tag\":\"1749-01\",\"ssn\":96.7,\"smoothed_ssn\":-1.0,\"f10.7\":-1.0,\"smoothed_f10.7\":-1.0},{\"time-tag\":\"2026-01\",\"ssn\":0,\"smoothed_ssn\":80,\"f10.7\":120,\"smoothed_f10.7\":-1.0}]"));
    VER(s.manchas.n == 2 && s.manchas.v[0].t < 0 && s.manchas.v[1].v == 0 && s.manchas_suaves.n == 1 && s.flujo.n == 1 && s.flujo_suave.n == 0);
    VER(json_solar(&s, solar_leer_pronostico, "[{\"time-tag\":\"2027-01\",\"predicted_ssn\":60,\"predicted_f10.7\":100}]") && s.manchas_pron.n == 1 && s.flujo_pron.v[0].v == 100);
    VER(solar_leer_dias(&s, DIAS) && s.n_dia == 2 && s.dia[0].manchas == 15 && s.dia[0].flujo == 87 && isnan(s.dia[1].flujo) && s.dia[1].c == 3 && s.dia[1].m == 2 && s.dia[1].x == 1);
    VER(!solar_leer_dias(&s, "<html>\n</html>") && !solar_leer_dias(&s, "") && !solar_leer_dias(&s, NULL) && s.n_dia == 2);
    VER(solar_leer_geo(&s, GEO) && s.n_geo == 3 && s.geo[0].t == leer_hora("2027-01-01T00:00:00Z") && s.geo[1].activo == 40 && s.geo[1].g1 == 15 && s.geo[1].g2 == 2 && s.geo[2].g3 == 0);
    VER(!solar_leer_geo(&s, "nada") && !solar_leer_geo(&s, NULL) && s.n_geo == 3);
    VER(nivel_s(9.9) == 0 && nivel_s(10) == 1 && nivel_s(1000) == 3 && nivel_s(1e9) == 5 && nivel_s(NAN) == 0);
    solar_liberar(&s);
    VER(!s.rayos.v && !s.n_reg);
}

/* Los números de acá son inventados para la prueba; los nombres de los campos son los de NOAA. */
static void clima(void)
{
    Clima c;
    char b[16];
    VER(leer_hora("1970-01-01T00:00:00Z") == 0 && leer_hora("2026-12-25T16:00:00Z") == 1798214400);
    VER(leer_hora("2024-02-29 12:30:15.123") == 1709209815 && isnan(leer_hora("ayer")) && isnan(leer_hora(NULL)) && isnan(leer_hora("2026-13-01T00:00:00")));
    VER(!strcmp(clase_rayos(3.24e-6, b, sizeof b), "C3.2") && !strcmp(clase_rayos(1e-4, b, sizeof b), "X1.0") && !strcmp(clase_rayos(2.5e-3, b, sizeof b), "X25.0"));
    VER(!strcmp(clase_rayos(9.99e-7, b, sizeof b), "C1.0") && !strcmp(clase_rayos(5e-9, b, sizeof b), "A0.5") && !strcmp(clase_rayos(NAN, b, sizeof b), "—"));
    VER(nivel_r(9.9e-6) == 0 && nivel_r(1e-5) == 1 && nivel_r(5e-5) == 2 && nivel_r(1e-4) == 3 && nivel_r(1e-3) == 4 && nivel_r(2e-3) == 5 && nivel_r(NAN) == 0);
    /* La tabla que da NOAA en la documentación de D-RAP; su fórmula la ajusta a unos 2 MHz. */
    VER(a_menos(haf(1e-5, 90), 15, 1e-9) && a_menos(haf(1e-4, 90), 25, 1e-9) && a_menos(haf(5e-5, 90), 20, 2.1) && a_menos(haf(5e-4, 90), 30, 2.1));
    VER(haf(1e-4, 0) == 0 && haf(1e-4, -10) == 0 && a_menos(haf(1e-4, 30), 25 * pow(0.5, 0.75), 1e-9) && haf(1e-8, 90) == 0 && haf(NAN, 90) == 0);
    VER(a_menos(absorcion_db(20, 20), 1, 1e-12) && a_menos(absorcion_db(20, 5), 8, 1e-9) && absorcion_db(0, 5) == 0);

    clima_iniciar(&c);
    VER(con_json(&c, clima_leer_rayos, "[{\"time_tag\":\"2026-01-01T00:01:00Z\",\"flux\":2e-6,\"energy\":\"0.1-0.8nm\"},{\"time_tag\":\"2026-01-01T00:01:00Z\",\"flux\":9,\"energy\":\"0.05-0.4nm\"},"
                 "{\"time_tag\":\"2026-01-01T00:00:00Z\",\"flux\":0,\"energy\":\"0.1-0.8nm\"}]"));
    VER(c.n_rayos == 2 && isnan(c.rayos[0].v) && c.rayos[1].v == 2e-6 && c.rayos[1].t - c.rayos[0].t == 60);
    VER(!con_json(&c, clima_leer_rayos, "[]") && !con_json(&c, clima_leer_rayos, "{\"error\":1}") && !con_json(&c, clima_leer_rayos, "[{\"otra\":1}]") && c.n_rayos == 2);
    VER(con_json(&c, clima_leer_kp, "[{\"time_tag\":\"2026-01-01T03:00:00\",\"kp\":4.00,\"observed\":\"predicted\",\"noaa_scale\":null},{\"time_tag\":\"2026-01-01T00:00:00\",\"kp\":1.67,\"observed\":\"observed\",\"noaa_scale\":null},"
                 "{\"time_tag\":\"2026-01-01T06:00:00\",\"kp\":null}]"));
    VER(c.n_kp == 2 && c.kp[0].kp == 1.67 && !c.kp[0].pronostico && c.kp[1].pronostico);
    /* Los «estimated» de NOAA son del día que corre: no son medidas. */
    VER(con_json(&c, clima_leer_kp, "[{\"time_tag\":\"2026-01-01T00:00:00\",\"kp\":1.67,\"observed\":\"observed\"},{\"time_tag\":\"2026-01-01T03:00:00\",\"kp\":4.0,\"observed\":\"estimated\"}]") && !c.kp[0].pronostico && c.kp[1].pronostico);
    /* y además el tramo tiene que haber terminado */
    VER(kp_medido(&c.kp[0], c.kp[0].t + 10800) && !kp_medido(&c.kp[0], c.kp[0].t + 10799) && !kp_medido(&c.kp[0], c.kp[0].t - 1) && !kp_medido(&c.kp[1], c.kp[1].t + 1e6));
    VER(con_json(&c, clima_leer_velocidad, "[{\"proton_speed\": 400, \"time_tag\": \"2026-01-01T00:00:00Z\"}]") && c.velocidad.v == 400);
    VER(con_json(&c, clima_leer_campo, "[{\"bt\": 4, \"bz_gsm\": -3, \"time_tag\": \"2026-01-01T00:00:00Z\"}]") && c.bt.v == 4 && c.bz.v == -3);
    VER(!con_json(&c, clima_leer_campo, "[{\"bt\": 9, \"bz_gsm\": null, \"time_tag\": \"2026-01-01T00:00:00Z\"}]") && c.bt.v == 4);
#define RSG(r, m, s, g) "{\"DateStamp\":\"2026-01-01\",\"TimeStamp\":\"00:00:00\",\"R\":{\"Scale\":" r ",\"MinorProb\":" m ",\"MajorProb\":" m "},\"S\":{\"Scale\":" r ",\"Prob\":" s "},\"G\":{\"Scale\":" g "}}"
    VER(con_json(&c, clima_leer_escalas, "{\"0\":" RSG("\"2\"", "null", "null", "\"1\"") ",\"1\":" RSG("null", "\"35\"", "\"5\"", "\"3\"") "}"));
    VER(c.ahora.r == 2 && c.ahora.g == 1 && c.ahora.p_r12 == -1 && c.dia[0].r == -1 && c.dia[0].p_r12 == 35 && c.dia[0].p_s1 == 5 && c.dia[0].g == 3 && !c.dia[1].hay && !c.ayer.hay);
    VER(!con_json(&c, clima_leer_escalas, "[]") && !con_json(&c, clima_leer_escalas, "{\"0\":{}}") && c.ahora.r == 2);
    clima_liberar(&c);
}

/* Salida y puesta del Sol, contra astropy (altura del centro −0,833°). */
static void salidas(void)
{
    double s, p;
    geo_proximo_sol(1798156800, -34.9, -56.16, &s, &p);
    VER(a_menos(s, 1798187380, 30) && a_menos(p, 1798239580, 30));
    geo_proximo_sol(1781049600, 48.85, 2.35, &s, &p);
    VER(a_menos(s, 1781063240, 30) && a_menos(p, 1781121180, 30));
    geo_proximo_sol(1798156800, 70, 25, &s, &p);
    VER(isnan(s) && isnan(p));                       /* noche polar */
}

/* ---- las antenas ---- */

static void antenas(void)
{
    Antena a;
    double l = 299792458.0 / 14200000;
    /* Contra NEC-2 directo en puntos que no están en la tabla: onda/diámetro 3000 y 20000. */
    VER(antena_calcular(A_DIPOLO, 14200000, l, 1, &a) == 1 && a.n == 0);       /* diámetro en mm = l: relación 1000 */
    VER(a_menos(a.largo / l, 0.4781, 1e-4) && a_menos(a.ohms, 71.9, 0.1));
    static const struct { int t; double q, largo, r; } N[] = { { A_DIPOLO, 3000, 0.48220, 71.9 }, { A_DIPOLO, 20000, 0.48644, 72.1 }, { A_UVE120, 20000, 0.48944, 59.0 }, { A_PLANO0, 3000, 0.24871, 22.8 },
        { A_PLANO45, 20000, 0.24064, 50.6 }, { A_CUADRO, 3000, 1.06586, 126.5 }, { A_CUADRO, 300000, 1.03714, 122.2 }, { A_DELTA, 20000, 1.05793, 114.6 } };
    for (size_t k = 0; k < sizeof N / sizeof *N; k++)
        VER(antena_calcular(N[k].t, 14200000, l * 1000 / N[k].q, 1, &a) == 1 && a_menos(a.largo / l, N[k].largo, 0.001) && a_menos(a.ohms, N[k].r, 1));
    VER(antena_calcular(A_DIPOLO, 7100000, 2, 0.95, &a) == 1 && a.largo > 18 && a.largo < 20);
    VER(antena_calcular(A_YAGI3, 144300000, 5, 1, &a) == 1 && a.n == 3 && a.elemento[0] > a.elemento[1] && a.elemento[1] > a.elemento[2] && a.lugar[0] == 0 && a.dbi > 8 && a.dbi < 9);
    VER(antena_calcular(A_YAGI5, 144300000, 5, 1, &a) == 1 && a.n == 5 && a.largo == a.lugar[4] && a.dbi > 12 && a.dbi < 13);
    VER(antena_calcular(A_YAGI3, 144300000, 100, 1, &a) == -1 && antena_calcular(A_DIPOLO, 7000000, 0, 1, &a) == 0 && antena_calcular(A_DIPOLO, 0, 1, 1, &a) == 0 && antena_calcular(A_DIPOLO, 7000000, 1, 0.5, &a) == 0);
    VER(a_menos(roe(100, 4), 1.5, 1e-9) && roe(100, 0) == 1 && isinf(roe(5, 5)) && isnan(roe(5, 6)) && isnan(roe(0, 0)) && a_menos(perdida_retorno(100, 4), 13.979, 1e-3));
    VER(a_menos(linea_largo(14200000, 0.25, 0.66), l / 4 * 0.66, 1e-9) && isnan(linea_largo(14200000, 0.25, 0)) && a_menos(pire(100, 3, 3), 100, 1e-9) && a_menos(pire(10, 0, 10), 100, 1e-9));
}

/* ---- el registro de contactos ---- */

static void registro(void)
{
    Contacto c = { NULL, 0 };
    char f[9], h[7];
    int mal;
    contacto_poner(&c, "call", "CX0TEST");
    contacto_poner(&c, "QSO_DATE", "20261225");
    contacto_poner(&c, "TIME_ON", "1530");
    contacto_poner_frecuencia(&c, 14250500);
    VER(!strcmp(contacto_dar(&c, "CALL"), "CX0TEST") && !strcmp(contacto_dar(&c, "FREQ"), "14.2505") && !strcmp(contacto_dar(&c, "BAND"), "20m") && !*contacto_dar(&c, "NAME"));
    VER(contacto_frecuencia(&c) == 14250500 && contacto_hora(&c) == 1798212600);
    contacto_poner_frecuencia(&c, 14000000);
    VER(!strcmp(contacto_dar(&c, "FREQ"), "14.0") && contacto_frecuencia(&c) == 14000000);
    contacto_poner_frecuencia(&c, 9330000);
    VER(!*contacto_dar(&c, "BAND") && c.n == 4);
    contacto_poner(&c, "TIME_ON", "2561");
    VER(isnan(contacto_hora(&c)));
    contacto_poner(&c, "TIME_ON", "153000");
    contacto_poner(&c, "NAME", "José Peña");
    contacto_poner(&c, "NOTES", "una línea\ny <otra>");
    contacto_poner(&c, "APP_OTRO_COSA", "7");

    VER(adif_fecha("25/12/2026", f) && !strcmp(f, "20261225") && adif_fecha("2026-1-5", f) && !strcmp(f, "20260105") && adif_fecha("20240229", f));
    VER(!adif_fecha("29/02/2026", f) && !adif_fecha("25/12/26", f) && !adif_fecha("", f) && !adif_fecha("hoy", f) && !adif_fecha("31/11/2026", f) && !adif_fecha("1/2/3/2026", f));
    VER(adif_hora("21:05", h) && !strcmp(h, "2105") && adif_hora("9:05", h) && !strcmp(h, "0905") && adif_hora("0905", h) && adif_hora("21:05:30", h) && !strcmp(h, "210530"));
    VER(!adif_hora("24:00", h) && !adif_hora("9", h) && !adif_hora("21:5x", h) && !adif_hora("", h) && !adif_hora("21:0", h));

    /* Ida y vuelta: nada se pierde, ni los campos de otro programa. */
    Registro r = { NULL, 0 }, q = { NULL, 0 };
    const char *ruta = "/tmp/ionosphera-prueba.adi";
    registro_agregar(&r, contacto_copiar(&c));
    VER(registro_guardar(&r, ruta, "0", 0) && registro_leer(&q, ruta, &mal) == 1 && mal == 0 && q.n == 1 && contacto_igual(&q.v[0], &c));
    registro_liberar(&q);
    VER(registro_guardar(&r, ruta, "0", 1) && registro_leer(&q, ruta, &mal) == 1 && !strcmp(contacto_dar(&q.v[0], "NAME"), "Jose Pena"));
    registro_liberar(&q);
    remove(ruta);
    VER(registro_leer(&q, ruta, &mal) == 0 && registro_leer(&q, "/tmp", &mal) == -1);

    /* Lo que escriben otros: sin encabezado, minúsculas, con tipo, latin-1, y el largo en letras en vez de bytes. */
#define ADI(t) registro_leer_texto(&q, t, sizeof t - 1, &mal)
    VER(ADI("<call:6>WN4AZY<band:3>20M<mode:4>RTTY<qso_date:8:d>19960513<time_on:4>1305<eor>\r\n<call:5>N6MRQ<eor>") == 2 && mal == 0 && !strcmp(contacto_dar(&q.v[0], "MODE"), "RTTY") && contacto_hora(&q.v[0]) == 831992700);
    VER(ADI("hola <adif_ver:5>3.1.0 <eoh>\n<CALL:3>AAA <NAME:4>Jos\xE9 <EOR>") == 1 && !strcmp(contacto_dar(&q.v[2], "NAME"), "José"));
    VER(ADI("x<EOH><NAME:4>José <QTH:6>Buceo  <EOR>") == 1 && !strcmp(contacto_dar(&q.v[3], "NAME"), "José") && !strcmp(contacto_dar(&q.v[3], "QTH"), "Buceo"));
    VER(ADI("x<EOH><CALL:3>AAA<EOR><CALL:3>BBB<NAME:50>cortado") == 1 && mal == 1);
    VER(ADI("un texto cualquiera") == -1 && ADI("<html><body>no</body></html>") == -1 && ADI("solo encabezado<EOH>") == 0);
    VER(ADI("<CALL:-3>AAA<CALL:99999999999>B<CALL:0><EOR>") == 0);

    /* Unir no repite. */
    registro_agregar(&q, contacto_copiar(&c));
    int antes = q.n;
    Contacto d = contacto_copiar(&c);
    contacto_poner(&d, "TIME_ON", "1530");          /* el mismo minuto, sin los segundos */
    Registro o = { NULL, 0 };
    registro_agregar(&o, d);
    d = contacto_copiar(&c);
    contacto_poner_frecuencia(&d, 21000000);
    registro_agregar(&o, d);
    VER(registro_unir(&q, &o) == 1 && q.n == antes + 1 && o.n == 0);
    for (int k = 0; k < 200; k++) registro_agregar(&q, contacto_copiar(&c));
    for (int k = 0; k < 150; k++) registro_quitar(&q, k % 5);
    for (int k = 0; k < 100; k++) registro_agregar(&q, contacto_copiar(&c));
    VER(q.n == antes + 151);
    registro_liberar(&q);
    registro_liberar(&r);
    contacto_liberar(&c);
}

/* ---- los feeds de noticias ---- */

static void noticias(void)
{
    Feed f;
    char *t;
#define LEE(x) feed_leer_texto(x, sizeof x - 1, &f)
    VER(LEE("<?xml version=\"1.0\"?><rss version=\"2.0\"><channel><title>Un sitio</title><link>https://a.example/</link>"
            "<item><title>A &amp; B &#8211; &lt;b&gt;C&lt;/b&gt;</title><link> https://a.example/1?x=1&amp;y=2 </link><pubDate>Fri, 25 Dec 2026 17:12:26 +0000</pubDate>"
            "<description><![CDATA[<p>Uno <a href=\"x>y\">dos</a></p><p>tres</p><p>La entrada <a href=\"z\">A</a> se publicó primero en <a>Un sitio</a>.</p>]]></description>"
            "<enclosure url=\"https://a.example/a.mp3\" length=\"15717772\" type=\"audio/mpeg\"/></item>"
            "<item><title><![CDATA[Con </item> adentro]]></title><link>javascript:alert(1)</link></item></channel></rss>"));
    VER(!strcmp(f.nombre, "Un sitio") && f.n == 2 && !strcmp(f.v[0].titulo, "A & B – C") && !strcmp(f.v[0].enlace, "https://a.example/1?x=1&y=2"));
    VER(f.v[0].t == 1798218746 && !strcmp(f.v[0].resumen, "Uno dos tres") && a_menos(f.v[0].audio_mb, 15.717772, 1e-9) && !strcmp(f.v[0].audio, "https://a.example/a.mp3"));
    VER(!strcmp(f.v[1].titulo, "Con adentro") && !*f.v[1].enlace && isnan(f.v[1].t) && !*f.v[1].audio);
    feed_liberar(&f);
    VER(LEE("<feed xmlns=\"http://www.w3.org/2005/Atom\"><title>At</title><entry><title type=\"html\">Hola</title><link rel=\"self\" href=\"https://b.example/self\"/>"
            "<link rel='alternate' href='https://b.example/h'/><updated>2026-12-25T14:12:26-03:00</updated><summary>res</summary></entry></feed>"));
    VER(f.n == 1 && !strcmp(f.v[0].enlace, "https://b.example/h") && f.v[0].t == 1798218746 && !strcmp(f.v[0].resumen, "res"));
    feed_liberar(&f);
    VER(LEE("<rss><channel><item><title>t</title><description>Algo. The post t first appeared on X.</description></item></channel></rss>") && !strcmp(f.v[0].resumen, "Algo."));
    feed_liberar(&f);
    VER(!LEE("<html><body>404</body></html>") && !LEE("") && !LEE("<rss><channel><item><title>cortado"));
    VER(LEE("<rss><channel></channel></rss>") && f.n == 0);
    feed_liberar(&f);

    VER(leer_fecha_feed("Thu, 24 Dec 2026 08:17:00 -0600") == 1798121820 && leer_fecha_feed("24 Dec 2026 14:17 GMT") == 1798121820 && leer_fecha_feed("Thu, 24 Dec 26 09:17:00 EST") == 1798121820);
    VER(leer_fecha_feed("2026-12-24T14:17:00.250Z") == 1798121820 && isnan(leer_fecha_feed("ayer")) && isnan(leer_fecha_feed("")) && isnan(leer_fecha_feed("32 Foo 2026 10:00:00")));
    static const struct { const char *h, *r; } H[] = { { "a&nbsp;&nbsp;b", "a b" }, { "x<br>y", "x y" }, { "<script>malo()</script>bien", "bien" }, { "1 < 2 & 3", "1 < 2 & 3" }, { "&noexiste; &#x41;", "&noexiste; A" },
        { "Jos\xE9", "José" }, { "<b>ne</b>gro", "negro" }, { "roto <a href=", "roto" }, { "&#0;&#xD800;x", "x" } };
    for (size_t k = 0; k < sizeof H / sizeof *H; k++) { t = html_a_texto(H[k].h, strlen(H[k].h), 200); VER(!strcmp(t, H[k].r)); free(t); }
    t = html_a_texto("ñandú ñandú ñandú", strlen("ñandú ñandú ñandú"), 14);
    VER(strlen(t) <= 14 && strstr(t, "…"));
    free(t);
    VER(enlace_vale("https://a.example/x") && !enlace_vale("file:///etc/passwd") && !enlace_vale("-x http://a.b") && !enlace_vale("https://a.example/x y") && !enlace_vale("http://"));
}

/* ---- emisoras: todas INVENTADAS ---- */

static size_t pon(unsigned char *z, size_t p, unsigned v, int n) { while (n--) { z[p++] = (unsigned char)v; v >>= 8; } return p; }

/* Un zip sin comprimir, con tres archivos. */
static size_t hacer_zip(unsigned char *z, const char *const n[3], const char *const d[3])
{
    size_t p = 0, loc[3], c;
    for (int k = 0; k < 3; k++) {
        size_t ln = strlen(n[k]), ld = strlen(d[k]);
        loc[k] = p;
        p = pon(z, p, 0x04034b50, 4); p = pon(z, p, 0, 4); p = pon(z, p, 0, 4); p = pon(z, p, 0, 4); p = pon(z, p, 0, 2);
        p = pon(z, p, (unsigned)ld, 4); p = pon(z, p, (unsigned)ld, 4); p = pon(z, p, (unsigned)ln, 2); p = pon(z, p, 0, 2);
        memcpy(z + p, n[k], ln); p += ln;
        memcpy(z + p, d[k], ld); p += ld;
    }
    c = p;
    for (int k = 0; k < 3; k++) {
        size_t ln = strlen(n[k]), ld = strlen(d[k]);
        p = pon(z, p, 0x02014b50, 4); p = pon(z, p, 0, 4); p = pon(z, p, 0, 4); p = pon(z, p, 0, 4); p = pon(z, p, 0, 4);
        p = pon(z, p, (unsigned)ld, 4); p = pon(z, p, (unsigned)ld, 4); p = pon(z, p, (unsigned)ln, 2);
        p = pon(z, p, 0, 4); p = pon(z, p, 0, 4); p = pon(z, p, 0, 4); p = pon(z, p, (unsigned)loc[k], 4);
        memcpy(z + p, n[k], ln); p += ln;
    }
    size_t fin = p;
    p = pon(z, p, 0x06054b50, 4); p = pon(z, p, 0, 4); p = pon(z, p, 3, 2); p = pon(z, p, 3, 2);
    p = pon(z, p, (unsigned)(fin - c), 4); p = pon(z, p, (unsigned)c, 4);
    return pon(z, p, 0, 2);
}

static void emisoras(void)
{
    static char rd[60000], cs[4000];
    char *w = rd, t4[4];
    static const struct { double t; const char *r; } T[] = { { 1798243200, "b26" }, { 1799107200, "b26" }, { 1806191999, "b26" }, { 1806192000, "a27" }, { 1792886399, "a26" }, { 1792886400, "b26" } };
    for (size_t k = 0; k < sizeof T / sizeof *T; k++) { temporada(T[k].t, t4); VER(!strcmp(t4, T[k].r)); }
    w += sprintf(w, "D) Codes used.\r\n   I)   Language codes.\r\n\r\nD) Codes used.\r\n   I) Language codes.\r\n   -CW   Morse Station\r\n   E     English (300m)                          [eng]\r\n   M     Chino: Alguna parte (9m)                [cmn]\r\n");
    for (int k = 0; k < 100; k++) w += sprintf(w, "   X%c%c   Inventado %d: nada\r\n", 'A' + k / 26, 'A' + k % 26, k);
    w += sprintf(w, "   II) Country codes.\r\n   XXA  Inventolandia\r\n   XXB  Otro Lugar *\r\n");
    for (int k = 0; k < 100; k++) w += sprintf(w, "   Y%c%c  Pais %d\r\n", 'A' + k / 26, 'A' + k % 26, k);
    w += sprintf(w, "   III) Target-area codes.\r\n   Am  - America(s)\r\n   Eu  - Europe (often)\r\n");
    for (int k = 0; k < 20; k++) w += sprintf(w, "   Z%c  - Zona %d\r\n", 'a' + k, k);
    w += sprintf(w, "   IV) Transmitter site codes.\r\n   Texto que no es un sitio.\r\n   XXA: a-Uno 10S30-020W15\r\n        b-Dos 10N30'36\"-20E15'00\"\r\n        c-Varios: Cerca 10N00-20E00 y Lejos 30N00-40E00\r\n        d-Sin lugar\r\n"
                    "   XXB: Principal 01N00-02E00 except:\r\n        e-Otro -33S30-151E30\r\n");
    for (int k = 0; k < 300; k++) w += sprintf(w, "%s%c%c-Sitio %d 01N00-02E00\r\n", k ? "        " : "   YAA: ", 'a' + k / 26, 'a' + k % 26, k);
#define CAB_E "kHz:75;Time(UTC):93;Days:59;ITU:49;Station:201;Lng:49;Target:62;Remarks:135;P:35;Start:60;Stop:60;\r\n"
    sprintf(cs, CAB_E "9990;0000-0200;;XXA;Radio \"\xD1""and\xFA;E,M;SAm;a;1;;[1126]\r\n" "9991.5;2300-0100;Fr;XXB;Otra;E;Eu;/XXA-b;1;;3110[1019]\r\n" "9992;2500-0100;;XXA;Hora mala;E;Eu;;1;;\r\n" "9993;0000-0100\r\n"
            "9994;0000-2400;;XXA;Sin sitio;E;Q;;1;;\r\n" "9995;0000-2400;;XXB;Principal;-CW;XXA;;1;;\r\n" "9996;0000-2400;;XXA;Dos lugares;E;;c;1;;\r\n\r\n");
    Emisoras e;
    VER(emisoras_leer(&e, cs, strlen(cs), rd, strlen(rd)) && e.n == 5 && e.errores == 2);
    VER(!strcmp(e.v[0].emisora, "Radio \"Ñandú") && !strcmp(e.v[0].idioma_nombre, "English, Chino") && !strcmp(e.v[0].destino, "South America") && e.v[0].oida == 202611 && e.v[0].termina == 0);
    VER(fabs(e.v[0].lat + 10.5) < 1e-9 && fabs(e.v[0].lon + 20.25) < 1e-9 && !strcmp(e.v[0].tx_nombre, "Inventolandia"));
    VER(!strcmp(e.v[1].sitio, "Dos") && fabs(e.v[1].lat - 10.51) < 1e-9 && e.v[1].termina == 1031 && e.v[1].oida == 201910 && e.v[1].dias == 16);
    VER(isnan(e.v[2].lat) && !*e.v[2].tx_nombre && !*e.v[2].destino);
    VER(!strcmp(e.v[3].sitio, "Principal") && !strcmp(e.v[3].destino, "Inventolandia") && isnan(e.v[4].lat));

    /* el HFCC: completa la primera, agrega la que no está y no toca la de otro lugar */
    static const char *const ZN[3] = { "B26all00.TXT", "site.txt", "broadcas.txt" };
    static const char REGLA[] = ";----+----+----+------------------------------+---+----+-------+---+---+-------+------+------+-+-----+----------+---+---+---+-----+\r\n";
    static char hor[4000];
    char *q = hor;
    q += sprintf(q, "%s;FREQ STRT STOP CIRAF ZONES                    LOC POWR AZIMUTH SLW ANT DAYS    FDATE  TDATE MOD AFRQ LANGUAGE   ADM BRC FMO REQ#\r\n%s", REGLA, REGLA);
#define H(k, a, b, s, p, z, d, i) q += sprintf(q, "%5d %s %s %-30s %-3s %4d %-7s %3d %3s %-7s 251026 270327 D       %-10s XXA CAD FMO     1\r\n", k, a, b, "14", s, p, z, 0, "218", d, i)
    H(9990, "0000", "0200", "AAA", 100, "95", "1234567", "Eng");
    H(9995, "0000", "2400", "AAA", 50, "0", "1", "Eng");
    H(9500, "2200", "0100", "AAA", 250, "0", "1", "Zho");
    H(9501, "2200", "0190", "AAA", 250, "0", "1", "Zho");
    static char sit[200];
    sprintf(sit, ";x\r\n%-3s %-30s %-3s 10S30 020W15\r\n", "AAA", "Uno", "XXA");
    const char *const ZD[3] = { hor, sit, ";x\r\nCAD Cadena Inventada\r\n" };
    static unsigned char z[9000];
    size_t nz = hacer_zip(z, ZN, ZD);
    VER(!emisoras_sumar_hfcc(&e, z, nz - 30) && !emisoras_sumar_hfcc(&e, "PK", 2) && e.n == 5);
    VER(emisoras_sumar_hfcc(&e, z, nz) && e.con_potencia == 1 && e.de_hfcc == 1 && e.n == 6);
    VER(e.v[0].kw == 100 && e.v[0].acimut == 95 && e.v[3].kw == 0);
    VER(!strcmp(e.v[5].emisora, "Cadena Inventada") && !strcmp(e.v[5].idioma, "M") && e.v[5].kw == 250 && e.v[5].acimut == -1 && e.v[5].dias == 64 && e.v[5].solo_hfcc);
    for (size_t k = 0; k < nz; k += 7) { unsigned char c = z[k]; z[k] ^= 0xFF; Emisoras x; if (emisoras_leer(&x, cs, strlen(cs), rd, strlen(rd))) { emisoras_sumar_hfcc(&x, z, nz); emisoras_liberar(&x); } z[k] = c; }     /* roto: que no se caiga */
    emisoras_liberar(&e);
    VER(!emisoras_leer(&e, "<html>", 6, rd, strlen(rd)) && !emisoras_leer(&e, cs, strlen(cs), "nada", 4) && !e.v);

    /* el calendario. 1798156800: viernes 25-dic-2026, 0 UTC */
    static const struct { const char *h, *d, *p, *a, *b; double t; int r; } A[] = {
        { "0100-0200", "", "1", "", "", 3600, 1 }, { "0100-0200", "", "1", "", "", 7200, 0 }, { "0000-2400", "", "1", "", "", 86399, 1 },
        { "2300-0100", "Fr", "1", "", "", 88200, 1 }, { "2300-0100", "Fr", "1", "", "", 1800, 0 }, { "0000-2400", "irr", "1", "", "", 0, -1 },
        { "0000-2400", "USB", "1", "", "", 0, 1 }, { "0000-2400", "", "8", "", "", 0, 0 }, { "0000-2400", "", "5", "", "", 0, 0 }, { "0000-2400", "", "4", "", "", 0, 1 },
        { "0000-2400", "25Dec", "6", "2510", "2512", 0, 1 }, { "0000-2400", "", "6", "2510", "2412", 0, 0 }, { "0000-2400", "", "6", "2612", "", 0, 0 },
        { "0000-2400", "", "6", "", "0201", 0, 1 }, { "0000-2400", "", "1", "0107", "", 0, 1 }, { "0000-2400", "", "6", "0112", "3101", 0, 1 },
        { "0000-2400", "4.Sa", "1", "", "", 86400, 1 }, { "0000-2400", "1.Sa", "1", "", "", 86400, 0 }, { "0000-2400", "Last7", "1", "", "", 172800, 1 }, { "0000-2400", "156", "1", "", "", 0, 1 }, { "0000-2400", "We-Mo", "1", "", "", 0, 1 } };
    for (size_t k = 0; k < sizeof A / sizeof *A; k++) {
        sprintf(cs, CAB_E "9990;%s;%s;XXA;Una;E;Eu;;%s;%s;%s\r\n", A[k].h, A[k].d, A[k].p, A[k].a, A[k].b);
        int ok = emisoras_leer(&e, cs, strlen(cs), rd, strlen(rd)) && emisora_al_aire(&e.v[0], 1798156800 + A[k].t) == A[k].r;
        if (!ok) printf("emisoras, caso %d\n", (int)k);
        VER(ok);
        emisoras_liberar(&e);
    }
}

/* ---- P.533 ---- */

static void propagacion(void)
{
    /* Los resultados son del programa ITURHFProp de la UIT, con sus propios mapas de 11 MB, para lugares al azar: caminos
     * cortos (hasta 7000 km), largos (más de 9000) y los del medio. Ruido rural, 2500 Hz, antenas isótropas. */
    static const struct { double a, b, c, d, khz, kw; int mes, hora, manchas; double campo, sr, muf; } C[] = {
        { 20.977, 86.56, 43.375, 158.397, 19836, 0.1, 4, 3, 81, -7.50, -2.45, 32.85 },
        { 24.367, 143.522, -45.283, -11.073, 8144, 0.1, 4, 15, 140, -14.33, -13.28, 51.80 },
        { -58.295, -101.411, -23.667, 149.052, 20448, 5, 3, 3, 10, -15.71, -10.98, 19.65 },
        { -22.39, 165.209, 10.099, 63.663, 7153, 5, 5, 15, 81, 21.69, 12.60, 22.93 },
        { -57.196, -30.463, 61.653, -84.555, 10165, 0.1, 11, 3, 140, 1.81, 3.73, 20.85 },
        { 31.607, -158.594, 66.763, -170.814, 20070, 500, 9, 3, 10, 3.31, 8.43, 17.39 },
        { 6.674, -49.18, -40.735, -80.308, 18952, 0.1, 11, 3, 81, 9.43, 14.31, 35.27 },
        { -17.632, -81.021, -22.453, 0.125, 18265, 100, 5, 3, 81, -10.06, -5.22, 13.83 } };
    Propagacion *p = NULL;
    VER(!prop_abrir("data/propagacion/no-existe.bin", 1) && !prop_abrir("data/propagacion/coef.bin", 13) && !prop_abrir("README.md", 1));
    for (size_t k = 0; k < sizeof C / sizeof *C; k++) {
        PropPedido q = { C[k].a, C[k].b, C[k].c, C[k].d, C[k].khz, C[k].kw, C[k].hora, C[k].manchas, 2500, RUIDO_RURAL };
        PropSalida s;
        if (!p || prop_mes(p) != C[k].mes) { prop_cerrar(p); p = prop_abrir("data/propagacion/coef.bin", C[k].mes); }
        VER(p != NULL);
        if (!p) return;
        VER(prop_calcular(p, &q, &s) && fabs(s.campo - C[k].campo) < 0.02 && fabs(s.sr - C[k].sr) < 0.02 && fabs(s.muf - C[k].muf) < 0.02);
        if (k) continue;
        PropPedido x = q;
        double sr = s.sr;
        x.kw *= 10;
        VER(prop_calcular(p, &x, &s) && fabs(s.sr - sr - 10) < 1e-6);                 /* diez veces la potencia, 10 dB */
        x = q; x.ruido = RUIDO_CIUDAD;
        VER(prop_calcular(p, &x, &s) && s.sr < sr);
        x = q; x.khz = 1500;    VER(!prop_calcular(p, &x, &s));
        x = q; x.kw = 0;        VER(!prop_calcular(p, &x, &s));
        x = q; x.manchas = NAN; VER(!prop_calcular(p, &x, &s));
        x = q; x.tx_lat = NAN;  VER(!prop_calcular(p, &x, &s));
        x = q; x.rx_lat = x.tx_lat; x.rx_lon = x.tx_lon; prop_calcular(p, &x, &s);     /* al lado: que no se caiga */
        for (int h = 0; h < 24; h++) for (int l = -90; l <= 90; l += 15) { x = q; x.rx_lat = l; x.rx_lon = 180; x.hora = h; VER(prop_calcular(p, &x, &s) && isfinite(s.sr)); }
    }
    prop_cerrar(p);
    VER(prop_grado(-99, 5000) == 0 && prop_grado(50.9, 1) == 0 && prop_grado(51, 1) == 1 && prop_grado(63.9, 1) == 1 && prop_grado(64, 1) == 2 && prop_grado(75, 1) == 3);
    VER(prop_grado(14, 5000) == 0 && prop_grado(14.1, 5000) == 1 && prop_grado(14.1, 10000) == 1 && prop_grado(27.1, 5000) == 2 && prop_grado(38.1, 5000) == 3);
    const char *j = "[{\"time-tag\": \"2026-11\", \"predicted_ssn\": 1.5}, {\"time-tag\": \"2026-12\", \"predicted_ssn\": 2.5}]";       /* inventado */
    VER(clima_manchas(j, 2026, 12) == 2.5 && isnan(clima_manchas(j, 2027, 1)) && isnan(clima_manchas("<html>", 2026, 12)));
}

static void escuchas(void)
{
    /* Todo inventado. */
    Emisora m = { .khz = 9999.5, .desde = 120, .hasta = 180, .dias = 127, .nota = "", .emisora = "Radio Inventada", .idioma = "S", .idioma_nombre = "Español", .destino = "Allá", .sitio = "Uno",
                  .tx_nombre = "Inventolandia", .lat = -10.5, .lon = 20.25, .kw = 100, .acimut = -1 }, o = m;
    Contacto c = escucha_de(&m, "20261226");
    VER(escucha_es(&c, &m) && contacto_es_escucha(&c) && !strcmp(contacto_dar(&c, "MODE"), "AM") && escucha_estado(&c) == ESC_SIN_ANOTAR && escucha_vacia(&c));
    VER(escucha_numero(&c, ESC_LAT) == -10.5 && escucha_numero(&c, ESC_KW) == 100 && isnan(escucha_numero(&c, ESC_ACIMUT)) && isnan(escucha_numero(&c, ESC_SENAL)));
    o.khz = 9999;           VER(!escucha_es(&c, &o)); o = m;
    o.desde = 60;           VER(!escucha_es(&c, &o)); o = m;
    o.sitio = "Dos";        VER(!escucha_es(&c, &o)); o = m;
    o.kw = 0; o.lat = NAN;  VER(escucha_es(&c, &o)); o = m;           /* corregir la potencia no la hace otra */
    o.idioma = "-HF";       { Contacto x = escucha_de(&o, "20261226"); VER(!*contacto_dar(&x, "MODE")); contacto_liberar(&x); } o = m;
    strcpy(o.nota, "USB");  { Contacto x = escucha_de(&o, "20261226"); VER(!strcmp(contacto_dar(&x, "MODE"), "SSB") && !strcmp(contacto_dar(&x, "SUBMODE"), "USB")); contacto_liberar(&x); }
    /* el reporte */
    VER(sinpo_vale("45X33") && !sinpo_vale("4533") && !sinpo_vale("453333") && !sinpo_vale("60000") && !sinpo_vale("") && !sinpo_vale("x5555"));
    escucha_poner_estado(&c, ESC_OIDA);
    escucha_poner_sinpo(&c, 0, 4);
    escucha_poner_sinpo(&c, 4, 3);
    VER(!strcmp(contacto_dar(&c, "RST_SENT"), "4XXX3") && escucha_sinpo(&c, 0) == 4 && escucha_sinpo(&c, 1) == 0 && escucha_sinpo(&c, 4) == 3 && escucha_sinpo(&c, 5) == 0);
    escucha_poner_sinpo(&c, 0, 0);
    escucha_poner_sinpo(&c, 4, 0);
    VER(!*contacto_dar(&c, "RST_SENT"));
    /* la hora: ahora son las 01:30 UTC del 27 (1798335000) */
    VER(escucha_poner_hora(&c, "01:30", 1798335000) && contacto_hora(&c) == 1798335000);
    VER(escucha_poner_hora(&c, "23:50", 1798335000) && contacto_hora(&c) == 1798335000 - 6000 && !strcmp(contacto_dar(&c, "QSO_DATE"), "20261226"));
    VER(escucha_poner_hora(&c, "0010", 0) && !strcmp(contacto_dar(&c, "QSO_DATE"), "20261227"));                 /* ya tenía una: la más cercana */
    VER(!escucha_poner_hora(&c, "25:00", 0) && !strcmp(contacto_dar(&c, "TIME_ON"), "0010"));
    escucha_poner_numero(&c, ESC_SENAL, 27.25);
    escucha_poner_sinpo(&c, 0, 5);
    escucha_poner_estado(&c, ESC_NO_OIDA);
    VER(!*contacto_dar(&c, "RST_SENT") && *contacto_dar(&c, "TIME_ON") && escucha_numero(&c, ESC_SENAL) == 27.25 && !escucha_vacia(&c));
    escucha_poner_estado(&c, ESC_SIN_ANOTAR);
    VER(!*contacto_dar(&c, "TIME_ON") && isnan(escucha_numero(&c, ESC_SENAL)) && escucha_vacia(&c));
    VER(escucha_poner_hora(&c, "01:45", 1798335000) && contacto_hora(&c) == 1798335000 + 900 - 86400);            /* las 01:45 de hoy no llegaron */
    escucha_poner_estado(&c, ESC_SIN_ANOTAR);
    VER(escucha_poner_hora(&c, "01:40", 1798335000) && contacto_hora(&c) == 1798335000 + 600);
    escucha_poner_estado(&c, ESC_SIN_ANOTAR);
    contacto_poner(&c, "NOTES", "con ñ");
    VER(!escucha_vacia(&c));
    /* los días, y que el archivo guarde todo */
    Registro r = { NULL, 0 }, q = { NULL, 0 };
    DiaEscucha *d;
    registro_agregar(&r, contacto_copiar(&c));
    registro_agregar(&r, escucha_de(&m, "20261228"));
    escucha_poner_estado(&c, ESC_OIDA);
    registro_agregar(&r, contacto_copiar(&c));
    escucha_poner_estado(&c, ESC_NO_OIDA);
    registro_agregar(&r, c);
    VER(escuchas_dias(&r, &d) == 2 && !strcmp(d[0].dia, "20261228") && d[0].todas == 1 && d[1].todas == 3 && d[1].oidas == 1 && d[1].no_oidas == 1);
    free(d);
    int mal = 0;
    const char *ruta = "tests/escuchas.tmp.adi";
    VER(registro_guardar(&r, ruta, "0", 0) && registro_leer(&q, ruta, &mal) == 1 && !mal && q.n == r.n);
    for (int k = 0; k < q.n && k < r.n; k++) VER(contacto_igual(&q.v[k], &r.v[k]) && escucha_es(&q.v[k], &m));
    remove(ruta);
    registro_liberar(&q);
    VER(escuchas_dias(&q, &d) == 0);
    free(d);
    registro_liberar(&r);
}

static double utc(int a, int m, int d, int h, int mi)
{
    struct tm t = { .tm_year = a - 1900, .tm_mon = m - 1, .tm_mday = d, .tm_hour = h, .tm_min = mi };
    return (double)timegm(&t);
}

static const Evento *evento(const char *nombre)
{
    for (int k = 0; k < N_EVENTOS; k++) if (!strcmp(EVENTOS[k].nombre, nombre)) return &EVENTOS[k];
    return NULL;
}

static void eventos(void)
{
    /* Las fechas que publica cada organizador, vistas el 26-dic-2026. */
    static const struct { const char *n; int a, m0, d0, h0, m1, d1, h1; } F[] = {
        { "CQ WW, SSB", 2026, 10, 24, 0, 10, 25, 2359 }, { "CQ WW, SSB", 2027, 10, 30, 0, 10, 31, 2359 }, { "CQ WW, SSB", 2028, 10, 28, 0, 10, 29, 2359 }, { "CQ WW, SSB", 2029, 10, 27, 0, 10, 28, 2359 },
        { "CQ WW, CW", 2026, 11, 28, 0, 11, 29, 2359 }, { "CQ WW, CW", 2027, 11, 27, 0, 11, 28, 2359 }, { "CQ WW, CW", 2028, 11, 25, 0, 11, 26, 2359 }, { "CQ WW, CW", 2029, 11, 24, 0, 11, 25, 2359 },
        { "CQ WPX, SSB", 2026, 3, 28, 0, 3, 29, 2359 }, { "CQ WPX, SSB", 2028, 3, 25, 0, 3, 26, 2359 }, { "CQ WPX, CW", 2027, 5, 29, 0, 5, 30, 2359 }, { "CQ WPX, CW", 2029, 5, 26, 0, 5, 27, 2359 },
        { "CQ 160 m, CW", 2026, 1, 23, 2200, 1, 25, 2200 }, { "CQ 160 m, CW", 2027, 1, 29, 2200, 1, 31, 2200 }, { "CQ 160 m, CW", 2028, 1, 28, 2200, 1, 30, 2200 },
        { "CQ 160 m, SSB", 2026, 2, 20, 2200, 2, 22, 2200 }, { "CQ 160 m, SSB", 2027, 2, 26, 2200, 2, 28, 2200 }, { "CQ 160 m, SSB", 2028, 2, 25, 2200, 2, 27, 2200 },
        { "ARRL RTTY Roundup", 2027, 1, 2, 1800, 1, 3, 2359 }, { "ARRL International DX, CW", 2027, 2, 20, 0, 2, 21, 2359 }, { "ARRL International DX, SSB", 2027, 3, 6, 0, 3, 7, 2359 },
        { "IARU HF World Championship", 2027, 7, 10, 1200, 7, 11, 1159 }, { "ARRL 160 m", 2026, 12, 4, 2200, 12, 6, 1559 }, { "ARRL 10 m", 2026, 12, 12, 0, 12, 13, 2359 },
        { "Worked All Europe, CW", 2026, 8, 8, 0, 8, 9, 2359 }, { "Worked All Europe, SSB", 2026, 9, 12, 0, 9, 13, 2359 }, { "Worked All Europe, RTTY", 2026, 11, 14, 0, 11, 15, 2359 },
        { "Worked All Germany", 2026, 10, 17, 1500, 10, 18, 1459 }, { "CVA DX, CW", 2026, 8, 15, 1800, 8, 16, 2100 }, { "CVA DX, SSB", 2026, 8, 22, 1800, 8, 23, 2100 },
        { "GACW World Wide South America", 2026, 6, 13, 1500, 6, 14, 1500 }, { "Fin de semana de los faros (ILLW)", 2026, 8, 15, 1, 8, 16, 2400 }, { "Fin de semana de los faros (ILLW)", 2027, 8, 21, 1, 8, 22, 2400 },
        { "JOTA-JOTI, los scouts en el aire", 2026, 10, 16, 0, 10, 18, 2400 } };
    for (size_t k = 0; k < sizeof F / sizeof *F; k++) {
        const Evento *e = evento(F[k].n);
        VER(e != NULL);
        if (!e) continue;
        FechaEvento f = evento_en(e, F[k].a);
        VER(f.desde == utc(F[k].a, F[k].m0, F[k].d0, F[k].h0 / 100, F[k].h0 % 100) && f.hasta == utc(F[k].a, F[k].m1, F[k].d1, F[k].h1 / 100, F[k].h1 % 100) && !f.a_confirmar);
    }
    /* nunca el 1 de enero: en 2028 es sábado */
    VER(evento_en(evento("ARRL RTTY Roundup"), 2028).desde == utc(2028, 1, 8, 18, 0));
    /* agosto de 2027 empieza en domingo: el CVA no dice si ese cuenta; los faros sí */
    VER(evento_en(evento("CVA DX, CW"), 2027).a_confirmar && !evento_en(evento("Fin de semana de los faros (ILLW)"), 2027).a_confirmar);
    VER(evento_en(evento("Día Mundial del Radioaficionado"), 2027).desde == utc(2027, 4, 18, 0, 0) && evento_en(evento("Día Mundial del Radioaficionado"), 2027).hasta == utc(2027, 4, 19, 0, 0));
    /* la temporada, igual que en los horarios */
    for (int a = 2024; a < 2060; a++) {
        char x[4], y[4];
        double t = evento_en(evento("Onda corta: empieza la temporada A"), a).desde, u = evento_en(evento("Onda corta: empieza la temporada B"), a).desde;
        temporada(t - 1, x); temporada(t, y); VER(x[0] == 'b' && y[0] == 'a');
        temporada(u - 1, x); temporada(u, y); VER(x[0] == 'a' && y[0] == 'b');
    }
    FechaEvento v[200];
    double t = utc(2026, 12, 26, 14, 30);
    int n = eventos_proximos(t, 366, v, 200);
    VER(n >= N_EVENTOS && n <= N_EVENTOS + 2 && v[0].e == evento("ARRL Straight Key Night"));
    for (int k = 1; k < n; k++) VER(v[k].desde >= v[k - 1].desde && v[k].hasta > t);
    VER(eventos_proximos(utc(2027, 10, 31, 12, 0), 0, v, 200) == 2);              /* CQ WW en curso, y el cambio de temporada */
    VER(eventos_proximos(t, 366, v, 3) == 3);
}

static const Lluvia *lluvia(const char *c)
{
    for (int k = 0; k < N_LLUVIAS; k++) if (!strcmp(LLUVIAS[k].codigo, c)) return &LLUVIAS[k];
    return NULL;
}

static void meteoros(void)
{
    /* Las fechas de los máximos que da el calendario 2027 de la IMO, para su segunda mitad y la primera. */
    static const struct { const char *c; int f; } F[] = { { "QUA", 104 }, { "GUM", 118 }, { "ACE", 208 }, { "LYR", 423 }, { "PPU", 424 }, { "ETA", 506 }, { "ELY", 511 }, { "ARI", 608 }, { "JBO", 622 }, { "JPE", 710 }, { "GDR", 728 }, { "CAP", 731 }, { "SDA", 731 }, { "ERI", 808 }, { "PER", 813 }, { "KCG", 817 }, { "AUR", 901 }, { "SPE", 910 }, { "SLY", 913 }, { "DSX", 1001 }, { "OCT", 1006 }, { "DRA", 1009 }, { "EGE", 1019 }, { "ORI", 1022 }, { "LMI", 1025 }, { "STA", 1106 }, { "NTA", 1113 }, { "LEO", 1118 }, { "AMO", 1122 }, { "NOO", 1128 }, { "PHO", 1202 }, { "AND", 1206 }, { "PUP", 1207 }, { "MON", 1209 }, { "HYD", 1209 }, { "GEM", 1214 }, { "URS", 1223 }, { "COM", 1223 }, { "APS", 423 }, { "NOC", 506 }, { "OCE", 506 }, { "SMA", 508 }, { "ZPE", 610 }, { "BTA", 626 }, { "KLE", 926 } };
    for (int k = 0; k < N_LLUVIAS; k++) {
        const Lluvia *l = &LLUVIAS[k];
        double t = lluvia_maximo(l, utc(2027, 7, 1, 0, 0));
        VER(l->sol >= 0 && l->sol < 360 && l->ar >= 0 && l->ar < 360 && fabs(l->dec) <= 90 && lluvia_activa(l, t) && fabs(sol_longitud(t) - l->sol) < 1e-4);
        for (int j = 0; j < k; j++) VER(strcmp(l->codigo, LLUVIAS[j].codigo) && l->numero != LLUVIAS[j].numero);
    }
    for (size_t j = 0; j < sizeof F / sizeof *F; j++) {
        const Lluvia *l = lluvia(F[j].c);
        VER(l != NULL);
        if (!l) continue;
        time_t x = (time_t)lluvia_maximo(l, utc(2027, 7, 1, 0, 0));
        struct tm m;
        gmtime_r(&x, &m);
        VER((m.tm_mon + 1) * 100 + m.tm_mday == F[j].f);
    }
    /* el equinoccio de marzo de 2000, el 20 a las 7:35 UTC; y el Sol da la vuelta en el año */
    double s = sol_longitud(utc(2000, 3, 20, 7, 35));
    VER(fmin(s, 360 - s) < 0.02);
    VER(lluvia_activa(lluvia("QUA"), utc(2026, 12, 30, 0, 0)) && lluvia_activa(lluvia("QUA"), utc(2027, 1, 5, 0, 0)) && !lluvia_activa(lluvia("QUA"), utc(2027, 3, 1, 0, 0)));

    /* la deriva: posiciones de la tabla 6 del calendario, a las 0 UTC y lejos del máximo */
    static const struct { const char *c; int m, d; double ar, dec; } T6[] = { { "QUA", 1, 10, 234, 48 }, { "COM", 1, 30, 198, 16 }, { "ACE", 2, 20, 224, -62 }, { "ETA", 5, 25, 353, 7 },
        { "SDA", 8, 20, 356, -11 }, { "PER", 7, 15, 6, 50 }, { "STA", 9, 20, 18, 5 }, { "NTA", 11, 30, 74, 24 }, { "ORI", 10, 5, 85, 14 }, { "LEO", 11, 30, 159, 19 }, { "GEM", 12, 5, 103, 33 } };
    for (size_t j = 0; j < sizeof T6 / sizeof *T6; j++) {
        double ar, dec;
        lluvia_radiante(lluvia(T6[j].c), utc(2027, T6[j].m, T6[j].d, 0, 0), &ar, &dec);
        VER(fabs(remainder(ar - T6[j].ar, 360)) * cos(dec * M_PI / 180) < 4 && fabs(dec - T6[j].dec) < 3);
    }

    /* el tablero: cada lluvia una vez por año, con el máximo adentro, y sin que dos se pisen en un renglón */
    Periodo p[200];
    double d0 = utc(2026, 12, 1, 0, 0), d1 = utc(2027, 12, 1, 0, 0);
    int np = lluvias_periodos(d0, d1, p, 200), filas, juntas = 0, vista[200] = { 0 };
    for (int k = 0; k < np; k++) {
        const Lluvia *l = &LLUVIAS[p[k].cual];
        vista[p[k].cual]++;
        VER(p[k].hasta > d0 && p[k].desde < d1 && p[k].maximo >= p[k].desde && p[k].maximo < p[k].hasta && (!k || p[k - 1].desde <= p[k].desde));
        VER(lluvia_activa(l, p[k].desde) && lluvia_activa(l, p[k].hasta - 1) && !lluvia_activa(l, p[k].desde - 1) && !lluvia_activa(l, p[k].hasta));
        int a_la_vez = 0;
        for (int j = 0; j < np; j++) a_la_vez += p[j].desde <= p[k].desde && p[j].hasta > p[k].desde;
        if (a_la_vez > juntas) juntas = a_la_vez;
    }
    for (int k = 0; k < N_LLUVIAS; k++) VER(vista[k] >= 1 && vista[k] <= 2);
    filas = periodos_acomodar(p, np);
    VER(filas == juntas);                                     /* no se puede con menos: los renglones se vuelven a usar */
    for (int k = 0; k < np; k++) p[k].ocupa = p[k].desde + 40 * 86400 > p[k].hasta ? p[k].desde + 40 * 86400 : p[k].hasta;
    VER(periodos_acomodar(p, np) >= filas);
    for (int k = 0; k < np; k++) for (int j = 0; j < k; j++) VER(p[j].renglon != p[k].renglon || p[j].ocupa <= p[k].desde || p[k].ocupa <= p[j].desde);

    /* el Sol, como punto del cielo, tiene que dar lo mismo que geo.c */
    double t = utc(2026, 12, 21, 20, 50), al, az, la, lo;
    geo_subsolar(t, &la, &lo);
    for (int h = 0; h < 24; h += 5) {
        double y = utc(2026, 12, 21, h, 0);
        cielo_altura(270, -23.44, y, -34.9, -56.2, &al, &az);
        VER(fabs(al - geo_altura_sol(y, -34.9, -56.2)) < 1);
        geo_subsolar(y, &la, &lo);
        VER(fabs(remainder(az - geo_rumbo(-34.9, -56.2, la, lo), 360)) < 3);
    }

    /* la geometría: con el radiante en el cenit los rastros son verticales, y no hay a los costados quien refleje hacia el otro */
    Transmisor x = { 0, 9, 50, 1 };
    double gmst0 = 280.46061837 + 360.98564736629 * (utc(2026, 1, 1, 0, 0) / 86400 + 2440587.5 - 2451545.0), t0 = utc(2026, 1, 1, 0, 0);
    double ar = fmod(gmst0 + 4.5, 360);                                       /* pasa por el meridiano del punto medio */
    Reflejo cenit = meteoros_reflejo(&x, 0, 0, ar, 0, 40, t0), n = meteoros_reflejo(&x, 0, 0, ar, 45, 40, t0), su = meteoros_reflejo(&x, 0, 0, ar, -45, 40, t0);
    VER(n.indice > 3 * cenit.indice && fabs(n.indice / su.indice - 1) < 0.01);
    /* el transmisor al este y el radiante al norte: se refleja del lado contrario al radiante */
    VER(n.az > 90 && n.az < 180 && su.az < 90 && n.alt > 0);
    /* cambiar el transmisor por el receptor no cambia la cuenta */
    Transmisor y = { 0, 0, 50, 1 };
    VER(fabs(meteoros_reflejo(&y, 0, 9, ar, 45, 40, t0).indice / n.indice - 1) < 0.02);
    /* nada si el radiante está del otro lado de la Tierra, o si el transmisor está demasiado lejos */
    VER(meteoros_reflejo(&x, 0, 0, fmod(ar + 180, 360), 0, 40, t0).indice == 0);
    Transmisor lejos = { 0, 25, 50, 1 };
    VER(meteoros_reflejo(&lejos, 0, 0, ar, 45, 40, t0).indice == 0 && isnan(meteoros_reflejo(&lejos, 0, 0, ar, 45, 40, t0).az));
    /* más frecuencia, menos reflejos */
    Transmisor fm = { 0, 9, 100, 1 };
    VER(meteoros_reflejo(&fm, 0, 0, ar, 45, 40, t0).indice < n.indice / 2);
    VER(fabs(meteoros_altura(50) - 95.1) < 0.1);
    /* con radiantes repartidos por el cielo, lo más frecuente es que el reflejo salga a unos 100 km del camino (P.843-1) */
    double barra[12] = { 0 };
    for (int i = 0; i < 800; i++) {
        double d = asin(2 * fmod(i * 0.5698402910, 1) - 1) / M_PI * 180, h = meteoros_altura(50);
        Reflejo r = meteoros_reflejo(&x, 0, 0, 360 * fmod(i * 0.7548776662, 1), d, 40, t0);
        if (!(r.indice > 0)) continue;
        double a = r.alt * M_PI / 180, q = sqrt(pow(RADIO_TIERRA * sin(a), 2) + h * h + 2 * RADIO_TIERRA * h) - RADIO_TIERRA * sin(a);
        int k = (int)(fabs(atan2(q * cos(a), RADIO_TIERRA + q * sin(a)) * RADIO_TIERRA * cos(r.az * M_PI / 180)) / 50);
        if (k < 12) barra[k] += r.indice;
    }
    int pico = 0;
    for (int k = 1; k < 12; k++) if (barra[k] > barra[pico]) pico = k;
    VER(pico >= 1 && pico <= 2);

    /* el conteo */
    char b[200], texto[2000] = "";
    static const struct { int h, m; const char *q; } C[] = { { 23, 50, "inicio" }, { 23, 55, "corto" }, { 23, 56, "largo" }, { 23, 59, "fin" }, { 0, 0, "inicio" }, { 0, 30, "corto" }, { 0, 31, "corto" }, { 0, 32, "borrar" }, { 0, 33, "borrar" }, { 1, 15, "corto" }, { 1, 20, "fin" }, { 1, 25, "corto" }, { 3, 0, "inicio" }, { 3, 10, "largo" } };
    for (size_t k = 0; k < sizeof C / sizeof *C; k++) {
        meteoros_renglon(utc(2026, 12, C[k].h == 23 ? 26 : 27, C[k].h, C[k].m), C[k].q, "Una; FM", 98.7, b, sizeof b);
        strcat(texto, b);
    }
    VER(!strncmp(texto, "2026-12-26T23:50:00Z;inicio;Una FM;98.7\n", 40));
    strcat(texto, "basura\n2026-12-27T03:20:00Z;cor");                      /* el último renglón, cortado */
    DiaMeteoros *d;
    int nd = meteoros_dias(texto, utc(2026, 12, 27, 9, 0), 0, &d);
    VER(nd == 2 && !strcmp(d[0].dia, "20261227") && !strcmp(d[1].dia, "20261226") && !strcmp(d[0].transmisor, "Una FM"));
    VER(d[1].cortos[23] == 1 && d[1].largos[23] == 1 && d[1].segundos[23] == 540);
    VER(d[0].cortos[0] == 1 && d[0].cortos[1] == 1 && d[0].largos[3] == 1 && d[0].segundos[0] == 3600 && d[0].segundos[1] == 1200 && d[0].segundos[3] == 600);
    free(d);
    nd = meteoros_dias(texto, utc(2026, 12, 27, 4, 30), 1, &d);                 /* sigue abierto */
    VER(nd == 2 && d[0].segundos[3] == 3600 && d[0].segundos[4] == 1800);
    free(d);
    VER(meteoros_dias("", 0, 0, &d) == 0);
    free(d);
}

/* Las listas de FM: los renglones son inventados; las columnas, las de los archivos de Anatel y de la URSEC. */
static void emisoras_fm(void)
{
    static const char BR[] = "\xEF\xBB\xBF_id;Caráter PBFM;Serviço;UF PBFM;Município-UF;Canal PBFM;Frequência PBFM;Medida da Freq. PBFM;Classe PBFM;ERP PBFM;HCI PBFM;Categoria da Estação PBFM;Latitude Decimal;Longitude Decimal;Latitude GMS PBFM;Longitude GMS PBFM\r\n"
        "a;Primário;FM;XX;Uno - XX;1;100.1;MHz;E3;418.9;110;Principal;0;7;;\r\n"            /* 778 km; más que lo de su clase */
        "b;Primário;FM;XX;Dos - XX;1;100.1;MHz;A4;4.5;110;Complementar;0;9;;\n"
        "c;Primário;FM;XX;Tres - XX;1;101.5;MHz;A1;50;;;0;8;;\n"                             /* solo un canal del plan */
        "d;Primário;FM;XX;Cuatro - XX;1;102.3;MHz;A1;40;;Principal;0;8;;\n"
        "e;Primário;FM;XX;Cinco - XX;1;102.1;MHz;B1;3;;;0;0.5;;\n"                           /* a 56 km, a 200 kHz de la anterior */
        "f;Primário;FM;XX;Seis - XX;1;104.7;MHz;A1;;;Principal;0;30;;\n"                    /* demasiado lejos y sin potencia */
        "g;Primário;FM;XX;Siete - XX;1;;MHz;A1;1;;Principal;0;8;;\nroto;1;2";
    static const char UY[] = "Titular,Tipo de empresa,Tipo de medio,Modo,Distintivo,Frecuencia,Nombre fantasia,Departamento ,Localidad\n"
        "\"Uno, S.A.\",S.A.,Comercial,FM,CX1,99.1 MHz,UNA,Montevideo,MONTEVIDEO\nOtro,S.A.,Comercial,FM,CX1,99.1 MHz,UNA,Montevideo,MONTEVIDEO\n"
        "Dos,S.A.,Comercial,AM,CX2,810 kHz,DOS,Montevideo,MONTEVIDEO\nTres,S.A.,Comercial,FM,CX3,\"98,9 MHz.\",TRES,CERRO LARGO,MELO/Río Branco/NO EXISTE\n"
        "Cuatro,S.A.,Comercial,FM,CX4,S/D,CUATRO,SALTO,SALTO\nCinco,S.A.,Comercial,FM,CX5,106.5,\"CIN\"\"CO\",ROCHA,\n";
    ListaFm l = { NULL, 0, 0 };
    VER(fm_sumar_anatel(&l, BR, strlen(BR)) == 6 && l.n == 6);
    VER(l.v[0].kw == 60 && l.v[1].kw == 4.5 && l.v[0].emite && l.v[1].emite && !l.v[2].emite && l.v[5].kw == 0 && !strcmp(l.v[0].lugar, "Uno - XX") && !strcmp(l.v[0].pais, "BR"));
    FmLibre v[10];
    VER(fm_libres(&l, 0, 0, v, 10) == 1 && fabs(v[0].mhz - 100.1) < 1e-9 && v[0].cuantas == 2 && v[0].cual == 0);
    VER(fm_libres(&l, 0, -5, v, 10) == 2);                    /* 1334 km al oeste: ya no molesta la de 102,1, y sirven tres */
    VER(fm_libres(&l, 0, 7, v, 10) == 0 && fm_libres(&l, NAN, 0, v, 10) == 0 && fm_libres(&l, 60, 60, v, 10) == 0);
    fm_liberar(&l);
    VER(fm_sumar_ursec(&l, UY, strlen(UY)) == 4);              /* Montevideo una vez; Melo, que también es la capital; Río Branco; Rocha */
    VER(l.v[0].mhz == 99.1 && fabs(l.v[0].lat + 34.9) < 0.1 && fabs(l.v[1].mhz - 98.9) < 1e-9 && l.v[1].kw == 0 && l.v[1].emite && !strcmp(l.v[3].lugar, "ROCHA") && l.v[3].mhz == 106.5);
    VER(fabs(l.v[2].lon + 53.4) < 0.2);                        /* Río Branco, con acento */
    fm_liberar(&l);
    VER(fm_sumar_anatel(&l, UY, strlen(UY)) == 0 && fm_sumar_ursec(&l, BR, strlen(BR)) == 0 && fm_sumar_ursec(&l, "", 0) == 0 && fm_sumar_anatel(&l, "<html>", 6) == 0);
    fm_liberar(&l);
}

int main(void)
{
    /* Con coma decimal en el sistema, si está, tiene que dar lo mismo. */
    if (!setlocale(LC_ALL, "es_UY.UTF-8")) setlocale(LC_ALL, "");
    numeros();
    errores();
    consultas();
    carpetas();
    datos();
    frecuencias();
    estacion();
    setlocale(LC_NUMERIC, "C");      /* json.c lee con strtod: el programa también fija el punto, en i18n_init */
    geometria();
    clima();
    solar();
    malla();
    salidas();
    antenas();
    registro();
    noticias();
    emisoras();
    propagacion();
    escuchas();
    eventos();
    meteoros();
    emisoras_fm();
    printf("%d comprobaciones, %d mal\n", hechas, malas);
    return malas != 0;
}
