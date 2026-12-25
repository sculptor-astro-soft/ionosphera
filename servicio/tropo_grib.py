#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
Lee de un GRIB2 lo que necesita tropo.py: altura, temperatura y humedad por nivel.

Usa los archivos que seeing-model ya bajó: no pide nada nuevo a NOAA. Sirve el
GRIB global de 0,25° con estos campos, por sus nombres de eccodes:

    isobaricInhPa        t, r, gh
    heightAboveGround 2  2t, 2r (o 2d)
    surface              sp, orog

Los mensajes se leen de a uno y se submuestrean enseguida, para no tener el globo
entero de todos los niveles en memoria.
"""

from __future__ import annotations

from collections import namedtuple

import numpy as np

import tropo

# Los niveles entre el suelo y unos 3 km. Más arriba no se buscan ductos.
NIVELES_HPA = (1000, 975, 950, 925, 900, 850, 800, 750, 700)

# Un nivel a menos de esto del de 2 m se saltea: con tan poca altura, el redondeo
# de los campos da gradientes enormes que no existen.
SEPARACION_MINIMA_M = 20.0

Campos = namedtuple("Campos", "lats lons niveles t r gh t2 r2 sp orog referencia plazo_h")


class GribIncompleto(ValueError):
    """Al archivo le faltan campos que el cálculo necesita."""


def _malla(ec, gid, paso):
    """Los valores del mensaje, con el norte arriba y las longitudes de −180 a 180."""
    ni, nj = ec.codes_get(gid, "Ni"), ec.codes_get(gid, "Nj")
    ec.codes_set(gid, "missingValue", 1e30)
    v = ec.codes_get_values(gid).reshape(nj, ni)
    v = np.where(v > 9e29, np.nan, v).astype(np.float32)
    lat1 = ec.codes_get(gid, "latitudeOfFirstGridPointInDegrees")
    lat2 = ec.codes_get(gid, "latitudeOfLastGridPointInDegrees")
    lon1 = ec.codes_get(gid, "longitudeOfFirstGridPointInDegrees")
    dlon = ec.codes_get(gid, "iDirectionIncrementInDegrees")
    lats = np.linspace(lat1, lat2, nj)
    lons = (lon1 + dlon * np.arange(ni) + 180.0) % 360.0 - 180.0
    if lats[0] < lats[-1]:
        lats, v = lats[::-1], v[::-1]
    corrimiento = int(np.argmin(lons))
    lons, v = np.roll(lons, -corrimiento), np.roll(v, -corrimiento, axis=1)
    return lats[::paso], lons[::paso], v[::paso, ::paso]


def leer(ruta, paso=2):
    """Los campos de un GRIB2, tomando un punto de cada `paso` (2 = 0,5°)."""
    import eccodes as ec                       # acá, para probar el resto sin eccodes
    por_nivel = {"t": {}, "r": {}, "gh": {}}
    sueltos = {}
    lats = lons = None
    referencia, plazo = None, None
    with open(ruta, "rb") as f:
        while True:
            gid = ec.codes_grib_new_from_file(f)
            if gid is None:
                break
            try:
                nombre = ec.codes_get(gid, "shortName")
                tipo = ec.codes_get(gid, "typeOfLevel")
                nivel = ec.codes_get(gid, "level")
                if tipo == "isobaricInhPa" and nombre in por_nivel and nivel in NIVELES_HPA:
                    lats, lons, por_nivel[nombre][nivel] = _malla(ec, gid, paso)
                elif nombre in ("2t", "2r", "2d", "sp", "orog"):
                    lats, lons, sueltos[nombre] = _malla(ec, gid, paso)
                else:
                    continue
                if referencia is None:
                    referencia = "%08d%02d" % (ec.codes_get(gid, "dataDate"),
                                               ec.codes_get(gid, "dataTime") // 100)
                    plazo = int(ec.codes_get(gid, "endStep"))
            finally:
                ec.codes_release(gid)
    niveles = [n for n in NIVELES_HPA if all(n in por_nivel[c] for c in por_nivel)]
    faltan = [c for c in ("2t", "sp", "orog") if c not in sueltos]
    if "2r" not in sueltos and "2d" not in sueltos:
        faltan.append("2r o 2d")
    if len(niveles) < 4:
        faltan.append("niveles de presión (hay %d)" % len(niveles))
    if faltan:
        raise GribIncompleto("%s: falta %s" % (ruta, ", ".join(faltan)))
    if "2r" not in sueltos:
        e = tropo.presion_de_vapor(sueltos["2d"], 100.0, sueltos["sp"] / 100.0)
        es = tropo.presion_de_vapor(sueltos["2t"], 100.0, sueltos["sp"] / 100.0)
        sueltos["2r"] = 100.0 * e / es
    return Campos(lats, lons, niveles,
                  *(np.stack([por_nivel[c][n] for n in niveles]) for c in ("t", "r", "gh")),
                  sueltos["2t"], sueltos["2r"], sueltos["sp"] / 100.0, sueltos["orog"],
                  referencia, plazo)


def perfiles(campos):
    """(altura sobre el suelo, presión, temperatura, humedad), de (niveles, puntos).

    El primer nivel es el de 2 m. Los de presión que quedan bajo el suelo o pegados
    a él van en NaN.
    """
    puntos = campos.t2.size
    altura = campos.gh - campos.orog[None]
    presion = np.broadcast_to(np.asarray(campos.niveles, float)[:, None, None], campos.t.shape)
    vale = altura > 2.0 + SEPARACION_MINIMA_M
    arriba = [np.where(vale, c, np.nan).reshape(len(campos.niveles), puntos)
              for c in (altura, presion, campos.t, campos.r)]
    suelo = (np.full(puntos, 2.0), campos.sp.ravel(), campos.t2.ravel(), campos.r2.ravel())
    return tuple(np.vstack([s[None], a]) for s, a in zip(suelo, arriba))


def calcular(campos, filas_por_tanda=60):
    """Los ductos y el índice en toda la malla, por tandas de latitudes."""
    ny, nx = campos.t2.shape
    salida = {}
    for desde in range(0, ny, filas_por_tanda):
        s = slice(desde, desde + filas_por_tanda)
        tanda = campos._replace(t=campos.t[:, s], r=campos.r[:, s], gh=campos.gh[:, s],
                                t2=campos.t2[s], r2=campos.r2[s], sp=campos.sp[s],
                                orog=campos.orog[s])
        for nombre, v in tropo.analizar(*perfiles(tanda)).items():
            salida.setdefault(nombre, []).append(v.reshape(-1, nx))
    return {nombre: np.concatenate(v) for nombre, v in salida.items()}
