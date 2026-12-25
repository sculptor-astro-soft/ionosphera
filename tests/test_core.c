/* Pruebas del núcleo: sin GTK y sin red. Los planes de texto de acá son inventados para la prueba; los de data/bandas se
 * comparan con números leídos en cada fuente. */
#include "../core/bandas.h"

#include <locale.h>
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

int main(void)
{
    /* Con coma decimal en el sistema, si está, tiene que dar lo mismo. */
    if (!setlocale(LC_ALL, "es_UY.UTF-8")) setlocale(LC_ALL, "");
    numeros();
    errores();
    consultas();
    carpetas();
    datos();
    printf("%d comprobaciones, %d mal\n", hechas, malas);
    return malas != 0;
}
