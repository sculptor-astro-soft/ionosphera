#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
Baja lo que hace falta para comparar los modelos con lo medido, en la región.

    bajar_validacion.py              en <IONO_SALIDA>/validacion/

  sondeos/   radiosondeos de los últimos 45 días (IGRA, de NOAA NCEI). Contra
             esto se mide el tropoducting.
  gfs/       el pronóstico del GFS a 24 y 48 h para las mismas horas de los
             últimos sondeos, recortado a la región (NOMADS).
  wspr/      cuántos contactos de WSPR hubo por hora, banda y par de
             localizadores de cuatro letras, con la región en una punta. Contra
             esto se miden VOACAP y P.533. No se piden indicativos.
  sol/       el número de manchas que esos modelos piden como entrada (NOAA).

No calcula nada. Solo biblioteca estándar. Si una fuente falla, sigue con las demás.
"""

from __future__ import annotations

import io
import re
import sys
import time
import urllib.parse
import zipfile

from collections import namedtuple
from datetime import datetime, timedelta, timezone

import comun

# El Río de la Plata, con sus vecinos: lat sur, lat norte, lon oeste, lon este.
CAJA = (-50.0, -15.0, -75.0, -40.0)
DIAS_SONDEOS = 45
DIAS_NOMADS = 8            # guarda unos 10; con el plazo de 48 h quedan 8
MAX_HORAS = 8
PLAZOS_H = (24, 48)
PAUSA_S = 3.0

IGRA = "https://www.ncei.noaa.gov/data/integrated-global-radiosonde-archive"
NOMADS = "https://nomads.ncep.noaa.gov/cgi-bin/filter_gfs_0p25.pl"
# https://wspr.live: gratis, prohibido el uso comercial, 20 consultas por minuto.
WSPR = "https://db1.wspr.live/"
# Días por banda: en las bajas hay pocos contactos (en 80 m, 4 filas en 14 días).
WSPR_DIAS = {1: 90, 3: 90, 7: 45, 10: 30, 14: 14, 21: 30, 28: 14}
CAMPO_LOCALIZADOR = "GF"   # Uruguay, el Río de la Plata y el sur de Brasil
SOL = "https://services.swpc.noaa.gov/json/solar-cycle/"

# Los niveles y las variables que lee tropo_grib.py.
NIVELES_HPA = (1000, 975, 950, 925, 900, 850, 800, 750, 700)
VARIABLES = ("TMP", "RH", "HGT", "PRES")

Estacion = namedtuple("Estacion", "id lat lon alt nombre desde hasta")


# ------------------------------------------------------------
# SONDEOS
# ------------------------------------------------------------

def leer_estaciones(texto):
    """La lista de estaciones de IGRA, que viene en columnas fijas."""
    salida = []
    for r in texto.splitlines():
        try:
            salida.append(Estacion(r[0:11], float(r[12:20]), float(r[21:30]), float(r[31:37]),
                                   r[41:71].strip(), int(r[72:76]), int(r[77:81])))
        except ValueError:
            continue
    return salida


def en_caja(e, caja=CAJA):
    return caja[0] <= e.lat <= caja[1] and caja[2] <= e.lon <= caja[3]


def archivos_de(listado, ids):
    """{estación: nombre del .zip} a partir de la página del directorio."""
    nombres = set(re.findall(r'href="([A-Z0-9]{11}[^"/]*\.zip)"', listado))
    return {n[:11]: n for n in sorted(nombres) if n[:11] in ids}


def recortar(texto, desde):
    """Los sondeos desde un día, y sus horas nominales. Cada uno empieza con «#»."""
    lineas, horas, vale = [], [], False
    for r in texto.splitlines():
        if r.startswith("#"):
            try:
                dia = datetime(int(r[13:17]), int(r[18:20]), int(r[21:23]), tzinfo=timezone.utc)
                hora = int(r[24:26])
            except ValueError:
                vale = False
                continue
            vale = dia >= desde
            if vale and hora < 24:                   # 99: no dice la hora
                horas.append(dia + timedelta(hours=hora))
        if vale:
            lineas.append(r)
    return "\n".join(lineas) + ("\n" if lineas else ""), horas


def bajar_sondeos(carpeta, ahora):
    estaciones = leer_estaciones(comun.bajar(IGRA + "/doc/igra2-station-list.txt").decode("latin-1"))
    activas = [e for e in estaciones if en_caja(e) and e.hasta >= ahora.year]
    comun.escribir_csv(carpeta / "estaciones.csv", list(Estacion._fields),
                       [dict(zip(Estacion._fields, e)) for e in activas])
    listado = comun.bajar(IGRA + "/access/data-y2d/", timeout=180).decode("latin-1")
    archivos = archivos_de(listado, {e.id for e in activas})
    comun.aviso("sondeos: %d estaciones activas en la región, %d con archivo" % (len(activas), len(archivos)))
    todas = {}
    for e in activas:
        if e.id not in archivos:
            continue
        time.sleep(1.0)
        try:
            crudo = comun.bajar(IGRA + "/access/data-y2d/" + archivos[e.id], timeout=180)
            with zipfile.ZipFile(io.BytesIO(crudo)) as z:
                texto = z.read(z.namelist()[0]).decode("latin-1")
        except (OSError, zipfile.BadZipFile, IndexError) as error:
            comun.aviso("  %s: %s" % (e.id, error))
            continue
        corto, horas = recortar(texto, ahora - timedelta(days=DIAS_SONDEOS))
        if horas:
            comun.escribir_bytes(carpeta / (e.id + ".txt.gz"), comun.comprimir(corto.encode("latin-1")))
            for h in horas:
                todas[h] = todas.get(h, 0) + 1
        comun.aviso("  %s %-24s %4d sondeos, el último %s" % (
            e.id, e.nombre[:24], len(horas), max(horas).strftime("%Y-%m-%d %HZ") if horas else "—"))
    return todas


# ------------------------------------------------------------
# GFS
# ------------------------------------------------------------

def elegir_horas(horas, ahora, dias=DIAS_NOMADS, maximo=MAX_HORAS):
    """Las 00 y 12 UTC más nuevas con sondeo que todavía están en NOMADS."""
    vale = [h for h in horas if h.hour in (0, 12) and ahora - timedelta(days=dias) <= h <= ahora]
    return sorted(vale)[-maximo:]


def url_gfs(valida, plazo_h, caja=CAJA):
    corrida = valida - timedelta(hours=plazo_h)
    partes = ["dir=%2Fgfs." + corrida.strftime("%Y%m%d") + "%2F" + corrida.strftime("%H") + "%2Fatmos",
              "file=gfs.t%sz.pgrb2.0p25.f%03d" % (corrida.strftime("%H"), plazo_h)]
    partes += ["var_%s=on" % v for v in VARIABLES]
    partes += ["lev_%d_mb=on" % n for n in NIVELES_HPA] + ["lev_2_m_above_ground=on", "lev_surface=on"]
    partes += ["subregion=", "bottomlat=%g" % caja[0], "toplat=%g" % caja[1],
               "leftlon=%g" % caja[2], "rightlon=%g" % caja[3]]
    return NOMADS + "?" + "&".join(partes)


def bajar_gfs(carpeta, horas):
    for h in horas:
        for plazo in PLAZOS_H:
            nombre = "gfs.%s.f%03d.grib2" % ((h - timedelta(hours=plazo)).strftime("%Y%m%d%H"), plazo)
            time.sleep(PAUSA_S)
            try:
                datos = comun.bajar(url_gfs(h, plazo), timeout=180)
                if not datos.startswith(b"GRIB"):
                    raise OSError("la respuesta no es un GRIB2 (%d bytes)" % len(datos))
                comun.escribir_bytes(carpeta / nombre, datos)
                comun.aviso("  %s  %d bytes" % (nombre, len(datos)))
            except OSError as error:
                comun.aviso("  %s: %s" % (nombre, error))


# ------------------------------------------------------------
# WSPR
# ------------------------------------------------------------

def consulta_wspr(banda, dias, campo=CAMPO_LOCALIZADOR):
    """Agrupado en el servidor: no se bajan indicativos ni contactos sueltos."""
    return ("SELECT toStartOfHour(time) AS hora, band, substring(tx_loc,1,4) AS tx, substring(rx_loc,1,4) AS rx, "
            "count() AS n, round(avg(snr),1) AS snr, round(avg(power),1) AS dbm, round(avg(distance)) AS km "
            "FROM wspr.rx WHERE time >= now() - INTERVAL %d DAY AND band = %d "
            "AND (startsWith(tx_loc,'%s') OR startsWith(rx_loc,'%s')) "
            "GROUP BY hora, band, tx, rx ORDER BY hora, tx, rx LIMIT 400000 FORMAT CSVWithNames"
            % (dias, banda, campo, campo))


def bajar_wspr(carpeta):
    for banda, dias in WSPR_DIAS.items():
        time.sleep(PAUSA_S)
        try:
            datos = comun.bajar(WSPR + "?query=" + urllib.parse.quote(consulta_wspr(banda, dias)), timeout=180)
            if not datos.startswith(b'"hora"'):
                raise OSError("respuesta inesperada: %r" % datos[:120])
            comun.escribir_bytes(carpeta / ("banda_%02d.csv.gz" % banda), comun.comprimir(datos))
            comun.aviso("  WSPR banda %d: %d filas" % (banda, datos.count(b"\n") - 1))
        except OSError as error:
            comun.aviso("  WSPR banda %d: %s" % (banda, error))


def bajar_sol(carpeta):
    for nombre in ("predicted-solar-cycle.json", "observed-solar-cycle-indices.json"):
        try:
            datos = comun.bajar(SOL + nombre)
            comun.escribir_bytes(carpeta / (nombre + ".gz"), comun.comprimir(datos))
            comun.aviso("  %s: %d bytes" % (nombre, len(datos)))
        except OSError as error:
            comun.aviso("  %s: %s" % (nombre, error))


def principal():
    base, ahora = comun.carpeta_salida() / "validacion", comun.ahora_utc()
    try:
        horas = bajar_sondeos(base / "sondeos", ahora)
    except OSError as error:
        comun.aviso("sondeos: %s" % error)
        horas = {}
    elegidas = elegir_horas(horas, ahora)
    comun.aviso("GFS: %d horas con sondeo en los últimos %d días" % (len(elegidas), DIAS_NOMADS))
    bajar_gfs(base / "gfs", elegidas)
    bajar_wspr(base / "wspr")
    bajar_sol(base / "sol")
    return 0


if __name__ == "__main__":
    sys.exit(principal())
