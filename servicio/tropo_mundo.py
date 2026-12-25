#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
Del GRIB2 de seeing-model al pronóstico mundial de tropoducting.

    tropo_mundo.py gfs.t12z.0p25.f006.grib2 [otro.grib2 …]

Por cada archivo escribe en <IONO_SALIDA>/tropo/<corrida>/:

    tropo.fNNN.npz    los campos (índice, ducto, base, espesor, frecuencia…)
    tropo.fNNN.png    el mapa del índice
    tropo.json        qué hay, con qué método y que es experimental

EXPERIMENTAL: no está comparado con radiosondeos. No publicar antes de eso.
"""

from __future__ import annotations

import argparse
import io
import json
import sys

import numpy as np

import comun
import mapa
import tropo
import tropo_grib

METODO = "tropo-0.1"


def escribir(carpeta, campos, salida):
    """Los campos y el mapa de un plazo. Devuelve su renglón para el índice."""
    nombre = "tropo.f%03d" % campos.plazo_h
    memoria = io.BytesIO()
    np.savez_compressed(memoria, lat=campos.lats.astype(np.float32),
                        lon=campos.lons.astype(np.float32),
                        **{c: (v if v.dtype == bool else v.astype(np.float32))
                           for c, v in salida.items()})
    comun.escribir_bytes(carpeta / (nombre + ".npz"), memoria.getvalue())
    comun.escribir_bytes(carpeta / (nombre + ".png"), mapa.mapa_mundo(salida["indice"]))

    # Las fracciones, pesadas por el área de cada celda.
    peso = np.broadcast_to(np.clip(np.cos(np.radians(campos.lats)), 0, None)[:, None],
                           campos.t2.shape)
    hay = np.isfinite(salida["deficit"])
    renglon = {"plazo_h": campos.plazo_h,
               "con_ducto_pct": round(100.0 * float(peso[hay].sum() / peso.sum()), 2)}
    for banda, si in tropo.bandas_atrapadas(salida["frecuencia_mhz"]).items():
        renglon["atrapa_%d_mhz_pct" % banda] = round(
            100.0 * float(peso[si].sum() / peso.sum()), 2)
    return renglon


def principal(argv=None):
    lector = argparse.ArgumentParser(description="Pronóstico mundial de tropoducting.")
    lector.add_argument("grib", nargs="+")
    lector.add_argument("--paso", type=int, default=2,
                        help="un punto de cada tantos (2 = 0,5° con el GFS de 0,25°)")
    args = lector.parse_args(argv)
    fallos = 0
    for ruta in args.grib:
        try:
            campos = tropo_grib.leer(ruta, args.paso)
        except (OSError, ValueError) as e:
            comun.aviso("%s: %s" % (ruta, e))
            fallos += 1
            continue
        carpeta = comun.carpeta_salida() / "tropo" / campos.referencia
        renglon = escribir(carpeta, campos, tropo_grib.calcular(campos))
        ruta_indice = carpeta / "tropo.json"
        try:
            plazos = json.loads(ruta_indice.read_text(encoding="utf-8"))["plazos"]
        except (OSError, ValueError, KeyError):
            plazos = []
        plazos = [p for p in plazos if p["plazo_h"] != campos.plazo_h] + [renglon]
        comun.escribir_bytes(ruta_indice, (json.dumps({
            "metodo": METODO, "experimental": True, "corrida": campos.referencia,
            "generado_utc": comun.texto_utc(comun.ahora_utc()),
            "niveles_hpa": campos.niveles,
            "plazos": sorted(plazos, key=lambda p: p["plazo_h"]),
        }, indent=1, ensure_ascii=False) + "\n").encode("utf-8"))
        comun.aviso("tropo %s f%03d listo" % (campos.referencia, campos.plazo_h))
    return 1 if fallos else 0


if __name__ == "__main__":
    sys.exit(principal())
