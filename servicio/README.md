# Servicio de Ionosphera

## Qué hace

**El archivador (`archivar.py`).** Guarda lo que publican NOAA, la NASA y el GFZ. Los JSON de NOAA cubren a lo sumo
unos 7 días y cada pronóstico pisa al anterior: sin un archivo propio no se puede medir cuánto acierta nadie.

- Las **series** (viento solar, rayos X, protones, fulguraciones, Kp, avisos) van a CSV comprimidos por día o por
  mes, sin repetir filas y con los nombres de columna de la fuente. Una columna nueva se agrega sola.
- Las **fotos** (escalas, pronósticos, mapas, DONKI) se guardan tal cual vinieron, solo cuando cambian.
- Si una fuente falla, las demás se guardan igual. `archivo/parte.json` dice el último éxito de cada una.

**Tropoducting (`tropo_mundo.py`). Experimental, sin publicar.** Lee un GRIB2 del GFS y calcula, en todo el mundo, dónde
el aire curva la VHF y la UHF más que la Tierra. Usa los archivos que ya bajó
[seeing-model](https://github.com/sculptor-astro-soft/seeing-model): no pide nada nuevo.

No guarda nada de quien consulta: no recibe consultas.

**Datos para validar (`bajar_validacion.py`).** Baja, para la región del Río de la Plata, los radiosondeos (IGRA, de NOAA),
el pronóstico del GFS para esas mismas horas y los contactos de WSPR agrupados por hora, banda y localizador, sin
indicativos. No calcula nada: es la materia prima para medir cuánto aciertan los modelos. El servicio de
[wspr.live](https://wspr.live/) prohíbe el uso comercial.

## Cómo se calcula el tropoducting

1. **La refractividad N**, con la presión, la temperatura y la humedad de cada nivel (Rec. UIT-R P.453).
2. **La refractividad modificada M** = N + 157 h, con h en kilómetros. Donde M baja con la altura hay ducto.
3. **La frecuencia más baja que queda atrapada**, con la integral de fase entre la base y el techo del ducto
   (aproximación WKB, un modo). La Rec. UIT-R P.834 usa ese camino pero lo da en un gráfico: la cuenta es nuestra.
4. **El índice de 0 a 100**, una escala propia: 0 es el aire normal (−40 N/km) y 100 el umbral de ducto (−157 N/km).

**El límite.** Los niveles del GFS están a unos 200 m o más entre sí. Un ducto más fino sale suavizado o no sale, y la
capa de evaporación sobre el mar no se ve. Por eso se habla de *condiciones favorables* y no de *hay ducto*.

## Instalar

Python 3.9 o más nuevo. El archivador usa solo la biblioteca estándar; el tropo pide `numpy` y `eccodes`
(`pip install numpy eccodes`).

```sh
python3 prueba_archivar.py          # las pruebas, sin red
python3 prueba_tropo.py
python3 prueba_validacion.py
python3 archivar.py --lista         # qué se baja, de quién y con qué licencia
IONO_SALIDA=/ruta/a/los/datos python3 archivar.py
IONO_SALIDA=/ruta/a/los/datos python3 tropo_mundo.py gfs.t12z.0p25.f006.grib2
```

El tropo deja en `tropo/<corrida>/` un `.npz` con los campos, un mapa `.png` y `tropo.json`.

En el cron, una vez por hora (con `flock`, para que no se pisen dos corridas):

```
7 * * * *  IONO_SALIDA=/ruta/a/los/datos flock -n /tmp/iono-archivo.lock python3 /ruta/a/servicio/archivar.py 2>>/ruta/al/archivar.log
```

| Variable | Para qué |
|---|---|
| `IONO_SALIDA` | la carpeta de los datos; si falta, `servicio/datos/` |
| `IONO_AHORA` | fuerza la hora (`AAAA-MM-DDTHH:MM:SSZ`), para las pruebas |

## Fuentes y créditos

| Fuente | Licencia | Qué se guarda |
|---|---|---|
| **NOAA SWPC** | dominio público | viento solar en L1, GOES, Kp, avisos, escalas, pronósticos, D-RAP, ENLIL |
| **GFZ Potsdam** | CC BY 4.0; citar Matzka y otros (2021), doi:10.1029/2020SW002641 | Kp y ap |
| **NASA CCMC, DONKI** | sin licencia explícita; se da crédito | eyecciones, choques y tormentas |
| **WDC Kioto, Dst** | **solo no comercial** | para medir nuestros errores: **no se publica** |

El GFS es de NOAA (dominio público). La costa del mapa es Natural Earth 1:110m (dominio público).

## Estado

- Las pruebas usan datos sintéticos con los campos que se vieron en cada fuente el 25-dic-2026.
- **Falta correrlo contra las fuentes de verdad.**
- **Tropo:** probado con perfiles y GRIB2 sintéticos. Faltan un GRIB real, cotejar los coeficientes con las
  recomendaciones vigentes (P.453-14 y P.834-9; se usaron la P.453-13 y la P.834-6) y **compararlo con radiosondeos,
  que es la condición para publicarlo**.
