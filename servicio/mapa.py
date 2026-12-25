#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
Un mapa del mundo en PNG con numpy y la biblioteca estándar, sin matplotlib.

Proyección equirrectangular: cada punto de la malla es un cuadrado de `escala`
píxeles. La costa es Natural Earth 1:110m (dominio público), en `mundo.txt`.
"""

from __future__ import annotations

import struct
import zlib

import numpy as np

import comun

COSTA = comun.RAIZ / "datos_fijos" / "mundo.txt"

# De "aire normal" a "umbral de ducto". Un solo tono que se aclara: se entiende
# también en gris y no depende de distinguir el rojo del verde.
COLORES = ((0, (18, 24, 38)), (20, (24, 44, 74)), (40, (28, 84, 120)),
           (60, (44, 136, 150)), (80, (130, 192, 150)), (100, (250, 232, 140)))
SIN_DATO = (60, 60, 60)
COLOR_COSTA = (205, 210, 220)


def colorear(valores):
    """Un campo de 0 a 100 a RGB, interpolando entre los colores."""
    puntos = [p for p, _ in COLORES]
    limpio = np.nan_to_num(valores, nan=0.0)
    rgb = np.stack([np.interp(limpio, puntos, [c[k] for _, c in COLORES])
                    for k in range(3)], axis=-1)
    rgb[~np.isfinite(valores)] = SIN_DATO
    return np.round(rgb).astype(np.uint8)


def leer_costa(ruta=COSTA):
    """Los polígonos de tierra (líneas `L lon,lat lon,lat …`)."""
    lineas = []
    with open(ruta, encoding="ascii") as f:
        for linea in f:
            if linea.startswith("L "):
                lineas.append(np.array([[float(x) for x in par.split(",")]
                                        for par in linea[2:].split()]))
    return lineas


def dibujar_costa(imagen, lineas, color=COLOR_COSTA):
    """La costa, de un píxel, sobre una imagen que cubre el mundo entero."""
    alto, ancho = imagen.shape[:2]
    for linea in lineas:
        x = (linea[:, 0] + 180.0) / 360.0 * ancho
        y = (90.0 - linea[:, 1]) / 180.0 * alto
        for x0, y0, x1, y1 in zip(x[:-1], y[:-1], x[1:], y[1:]):
            n = int(max(abs(x1 - x0), abs(y1 - y0))) + 2
            xs = np.clip(np.linspace(x0, x1, n).astype(int), 0, ancho - 1)
            ys = np.clip(np.linspace(y0, y1, n).astype(int), 0, alto - 1)
            imagen[ys, xs] = color


def png(imagen):
    """Una imagen RGB de 8 bits, a los bytes de un PNG."""
    alto, ancho = imagen.shape[:2]

    def trozo(tipo, datos):
        return (struct.pack(">I", len(datos)) + tipo + datos
                + struct.pack(">I", zlib.crc32(tipo + datos) & 0xFFFFFFFF))

    filas = np.zeros((alto, 1 + ancho * 3), dtype=np.uint8)      # 0: fila sin filtro
    filas[:, 1:] = imagen.reshape(alto, -1)
    return (b"\x89PNG\r\n\x1a\n"
            + trozo(b"IHDR", struct.pack(">IIBBBBB", ancho, alto, 8, 2, 0, 0, 0))
            + trozo(b"IDAT", zlib.compress(filas.tobytes(), 9))
            + trozo(b"IEND", b""))


def mapa_mundo(valores, escala=2):
    """El PNG de un campo global (norte arriba, longitudes desde −180)."""
    imagen = np.repeat(np.repeat(colorear(valores), escala, axis=0), escala, axis=1)
    dibujar_costa(imagen, leer_costa())
    return png(imagen)
