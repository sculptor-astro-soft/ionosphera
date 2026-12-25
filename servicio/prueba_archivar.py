#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
Pruebas de comun.py y archivar.py: no usan la red. `python3 prueba_archivar.py`

TODOS los datos de acá son sintéticos: números elegidos para la prueba, que no
son mediciones de nadie.
"""

from __future__ import annotations

import gzip
import json
import tempfile
import unittest

from datetime import datetime, timezone
from pathlib import Path

import archivar
import comun

AHORA = datetime(2026, 1, 2, 3, 4, 5, tzinfo=timezone.utc)


def fuente(nombre):
    return next(f for f in archivar.FUENTES if f.nombre == nombre)


class ConCarpeta(unittest.TestCase):
    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.raiz = Path(self._tmp.name)

    def tearDown(self):
        self._tmp.cleanup()


class Comun(ConCarpeta):
    def test_horas(self):
        esperada = datetime(2026, 1, 2, 3, 4, tzinfo=timezone.utc)
        for texto in ("2026-01-02T03:04:00Z", "2026-01-02 03:04:00.557", "2026-01-02T03:04Z",
                      "2026-01-02T03:04:00"):
            self.assertEqual(comun.leer_utc(texto), esperada, texto)
        self.assertIsNone(comun.leer_utc("ayer"))
        self.assertIsNone(comun.leer_utc(None))

    def test_csv_ida_y_vuelta(self):
        filas = [{"a": "1", "b": "con, coma\r\ny salto"}, {"a": "2", "b": ""}]
        for nombre in ("x.csv", "x.csv.gz"):
            comun.escribir_csv(self.raiz / nombre, ["a", "b"], filas)
            self.assertEqual(comun.leer_csv(self.raiz / nombre), (["a", "b"], filas))
        self.assertEqual(list(self.raiz.glob("*.tmp")), [])

    def test_mismos_datos_mismos_bytes(self):
        self.assertEqual(comun.comprimir(b"hola"), comun.comprimir(b"hola"))


class Archivador(ConCarpeta):
    def test_nombres_unicos(self):
        nombres = [f.nombre for f in archivar.FUENTES]
        self.assertEqual(len(nombres), len(set(nombres)))

    def test_kioto_no_se_publica(self):
        self.assertFalse(fuente("dst_kioto").publicable)

    def test_serie_no_repite_y_corrige(self):
        f = fuente("kp_noaa")
        uno = [{"time_tag": "2026-01-31T21:00:00", "Kp": 1.0, "a_running": 4},
               {"time_tag": "2026-02-01T00:00:00", "Kp": 2.0, "a_running": 7}]
        self.assertEqual(archivar.guardar_serie(self.raiz, f, json.dumps(uno).encode()), 2)
        self.assertEqual(archivar.guardar_serie(self.raiz, f, json.dumps(uno).encode()), 0)
        # Una corrección, un campo que ahora falta y una columna que no existía.
        dos = [{"time_tag": "2026-02-01T00:00:00", "Kp": 2.33, "a_running": None, "nueva": "x"}]
        self.assertEqual(archivar.guardar_serie(self.raiz, f, json.dumps(dos).encode()), 0)
        columnas, filas = comun.leer_csv(self.raiz / "kp_noaa/2026/202602.csv.gz")
        self.assertEqual(columnas, ["time_tag", "Kp", "a_running", "nueva"])
        self.assertEqual(filas, [{"time_tag": "2026-02-01T00:00:00", "Kp": "2.33",
                                  "a_running": "7", "nueva": "x"}])
        self.assertTrue((self.raiz / "kp_noaa/2026/202601.csv.gz").exists())

    def test_serie_por_satelite(self):
        """Dos satélites en el mismo minuto son dos filas."""
        datos = [{"time_tag": "2026-01-01T00:00:00", "source": s, "active": s == "SOLAR1",
                  "bz_gsm": 1.5} for s in ("ACE", "SOLAR1")]
        n = archivar.guardar_serie(self.raiz, fuente("viento_magnetico"),
                                   json.dumps(datos).encode())
        self.assertEqual(n, 2)
        _, filas = comun.leer_csv(self.raiz / "viento_magnetico/2026/20260101.csv.gz")
        self.assertEqual([(x["source"], x["active"]) for x in filas],
                         [("ACE", "0"), ("SOLAR1", "1")])

    def test_lista_de_listas(self):
        filas = archivar.leer_filas("json", b'[["time_tag","Kp"],["2026-01-01 00:00:00","1"]]')
        self.assertEqual(filas, [{"time_tag": "2026-01-01 00:00:00", "Kp": "1"}])

    def test_formato_cambiado_avisa(self):
        with self.assertRaises(ValueError):
            archivar.guardar_serie(self.raiz, fuente("kp_noaa"), b'[{"fecha": "2026-01-01"}]')
        with self.assertRaises(ValueError):
            archivar.guardar_serie(self.raiz, fuente("kp_noaa"), b'{"error": 1}')

    def test_kp_gfz(self):
        texto = ("# encabezado\n"
                 "2026 01 01 00.0 01.50 34333.00000 34333.06250  1.333    5 0\n"
                 "2026 01 01 21.0 22.50 34333.87500 34333.93750 -1.000   -1 0\n")
        self.assertEqual(archivar.leer_kp_gfz(texto),
                         [{"time_tag": "2026-01-01T00:00:00", "kp": "1.333", "ap": "5",
                           "definitivo": "0"}])

    def test_foto_solo_si_cambia(self):
        f = fuente("escalas_noaa")
        self.assertEqual(archivar.guardar_foto(self.raiz, f, b'{"0": 1}', AHORA), 1)
        self.assertEqual(archivar.guardar_foto(self.raiz, f, b'{"0": 1}', AHORA), 0)
        ruta = self.raiz / "escalas_noaa/202601/20260102T030405Z.json.gz"
        self.assertEqual(gzip.decompress(ruta.read_bytes()), b'{"0": 1}')

    def test_pagina_en_vez_de_json(self):
        """Lo que hace DONKI en la dirección vieja: 200 con HTML."""
        with self.assertRaises(ValueError):
            archivar.guardar_foto(self.raiz, fuente("donki_cme"), b"<html></html>", AHORA)
        self.assertFalse((self.raiz / "donki_cme/ultima.sha256").exists())

    def test_una_que_falla_no_frena(self):
        def bajar(url):
            if "noaa-scales" in url:
                raise OSError("sin red")
            return b"[]"
        parte = archivar.archivar(self.raiz, [fuente("escalas_noaa"), fuente("flujo_solar")],
                                  AHORA, bajar)
        self.assertEqual([parte[n]["estado"] for n in ("escalas_noaa", "flujo_solar")],
                         ["error", "ok"])
        archivar.escribir_parte(self.raiz, parte, AHORA)
        guardado = json.loads((self.raiz / "parte.json").read_text(encoding="utf-8"))
        self.assertIsNone(guardado["fuentes"]["escalas_noaa"]["ultimo_exito_utc"])
        self.assertEqual(guardado["fuentes"]["flujo_solar"]["ultimo_exito_utc"],
                         "2026-01-02T03:04:05Z")

    def test_direccion_donki(self):
        self.assertTrue(archivar.direccion(fuente("donki_choques"), AHORA).endswith(
            "/DONKI-API/get/IPS?startDate=2025-12-03&endDate=2026-01-02"))


if __name__ == "__main__":
    unittest.main()
