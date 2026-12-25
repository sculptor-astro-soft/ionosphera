#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
Lo que comparten los pasos del servicio: rutas, horas, escritura atómica, CSV y
pedidos por la red.

Los nombres son los de seeing-model (`write_atomic`, `escribir_csv`,
`texto_utc`…), para que quien conoce uno se ubique en el otro. No importa nada
de aquel repo: los dos servicios se instalan y se actualizan por separado.
"""

from __future__ import annotations

import csv
import gzip
import io
import os
import sys
import time
import urllib.error
import urllib.request

from datetime import datetime, timezone
from pathlib import Path

VERSION = "0.1"

# NOAA y GFZ no piden identificarse, pero así pueden ver qué programa consulta.
AGENTE = "ionosphera-servicio/%s (+https://github.com/sculptor-astro-soft/ionosphera)" % VERSION

RAIZ = Path(__file__).resolve().parent


def carpeta_salida():
    """Dónde quedan los datos: IONO_SALIDA o `datos/`, al lado del código."""
    return Path(os.environ.get("IONO_SALIDA") or RAIZ / "datos")


def aviso(texto):
    """Al log (stderr), con la hora UTC. La salida estándar queda para datos."""
    print("%s  %s" % (ahora_utc().strftime("%Y-%m-%d %H:%M:%SZ"), texto),
          file=sys.stderr, flush=True)


# ------------------------------------------------------------
# HORAS
# ------------------------------------------------------------

def ahora_utc():
    """La hora UTC, o la de IONO_AHORA (AAAA-MM-DDTHH:MM:SSZ) en las pruebas."""
    fijada = os.environ.get("IONO_AHORA")
    if fijada:
        return leer_utc(fijada)
    return datetime.now(timezone.utc)


def leer_utc(texto):
    """Una hora de las que mandan las fuentes, a datetime UTC. None si no se entiende.

    NOAA mezcla formas: con T o con espacio, con Z o sin ella y con milésimas o
    sin ellas. Todas son UTC.
    """
    if not texto:
        return None
    limpio = str(texto).strip().replace(" ", "T").rstrip("Z")[:19]
    for forma in ("%Y-%m-%dT%H:%M:%S", "%Y-%m-%dT%H:%M", "%Y-%m-%d"):
        try:
            return datetime.strptime(limpio, forma).replace(tzinfo=timezone.utc)
        except ValueError:
            continue
    return None


def texto_utc(momento):
    return momento.strftime("%Y-%m-%dT%H:%M:%SZ")


# ------------------------------------------------------------
# ESCRITURA
# ------------------------------------------------------------

def escribir_bytes(path, datos):
    """Escribe a un temporal y renombra: nunca queda un archivo a medias."""
    path = Path(path)
    path.parent.mkdir(parents=True, exist_ok=True)
    tmp = path.with_name(path.name + ".tmp")
    try:
        with tmp.open("wb") as f:
            f.write(datos)
            f.flush()
            os.fsync(f.fileno())
        tmp.replace(path)
    except BaseException:
        if tmp.exists():
            tmp.unlink()
        raise


def comprimir(datos):
    """gzip sin fecha adentro: los mismos datos dan siempre los mismos bytes."""
    return gzip.compress(datos, compresslevel=6, mtime=0)


def escribir_csv(path, columnas, filas):
    """Un CSV con encabezado, atómico. Comprimido si el nombre termina en .gz."""
    texto = io.StringIO(newline="")
    escritor = csv.DictWriter(texto, fieldnames=list(columnas), extrasaction="ignore",
                              lineterminator="\n")
    escritor.writeheader()
    for fila in filas:
        escritor.writerow(fila)
    datos = texto.getvalue().encode("utf-8")
    escribir_bytes(path, comprimir(datos) if str(path).endswith(".gz") else datos)


def leer_csv(path):
    """(columnas, filas) de un CSV, comprimido o no. Vacío si no existe."""
    path = Path(path)
    if not path.exists():
        return [], []
    datos = path.read_bytes()
    if path.suffix == ".gz":
        datos = gzip.decompress(datos)
    lector = csv.DictReader(io.StringIO(datos.decode("utf-8"), newline=""))
    filas = list(lector)
    return list(lector.fieldnames or []), filas


# ------------------------------------------------------------
# RED
# ------------------------------------------------------------

REINTENTOS = 3
ESPERA_REINTENTO_S = 5.0


def bajar(url, timeout=60, reintentos=REINTENTOS, esperar=time.sleep):
    """El contenido de una dirección, en bytes y ya descomprimido.

    Un 4xx no se reintenta (salvo el 429): si la dirección no existe, insistir no
    ayuda. Lo demás se reintenta, con la espera duplicándose.
    """
    pedido = urllib.request.Request(
        url, headers={"User-Agent": AGENTE, "Accept-Encoding": "gzip"})
    for intento in range(reintentos):
        try:
            with urllib.request.urlopen(pedido, timeout=timeout) as respuesta:
                datos = respuesta.read()
                if respuesta.headers.get("Content-Encoding") == "gzip":
                    datos = gzip.decompress(datos)
                return datos
        except urllib.error.HTTPError as e:
            if (400 <= e.code < 500 and e.code != 429) or intento == reintentos - 1:
                raise
        except (OSError, EOFError):
            if intento == reintentos - 1:
                raise
        esperar(ESPERA_REINTENTO_S * 2 ** intento)
    raise OSError("no se pudo bajar " + url)
