# Servicio de Ionosphera

## Qué hace

**El archivador (`archivar.py`).** Guarda lo que publican NOAA, la NASA y el GFZ. Los JSON de NOAA cubren a lo sumo
unos 7 días y cada pronóstico pisa al anterior: sin un archivo propio no se puede medir cuánto acierta nadie.

- Las **series** (viento solar, rayos X, protones, fulguraciones, Kp, avisos) van a CSV comprimidos por día o por
  mes, sin repetir filas y con los nombres de columna de la fuente. Una columna nueva se agrega sola.
- Las **fotos** (escalas, pronósticos, mapas, DONKI) se guardan tal cual vinieron, solo cuando cambian.
- Si una fuente falla, las demás se guardan igual. `archivo/parte.json` dice el último éxito de cada una.

No guarda nada de quien consulta: no recibe consultas.

## Instalar

Python 3.9 o más nuevo. El archivador usa solo la biblioteca estándar.

```sh
python3 prueba_archivar.py          # las pruebas, sin red
python3 archivar.py --lista         # qué se baja, de quién y con qué licencia
IONO_SALIDA=/ruta/a/los/datos python3 archivar.py
```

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

## Estado

- Las pruebas usan datos sintéticos con los campos que se vieron en cada fuente el 25-dic-2026.
- **Falta correrlo contra las fuentes de verdad.** Las de texto y varias de las fotos no se probaron.
