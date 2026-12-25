#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Pruebas de bajar_validacion.py, sin red y con datos inventados."""

from __future__ import annotations

import unittest

from datetime import datetime, timedelta, timezone

import bajar_validacion as v


def utc(*a):
    return datetime(*a, tzinfo=timezone.utc)


class Validacion(unittest.TestCase):
    def test_estaciones(self):
        r = "%-11s %8.4f %9.4f %6.1f %2s %-30s %4d %4d %6d" % ("ZZM00099999", -34.5, -58.5, 20.0, "", "INVENTADA", 1950, 2026, 123)
        e = v.leer_estaciones(r + "\nrota\n")
        self.assertEqual(len(e), 1)
        self.assertEqual((e[0].id, e[0].lat, e[0].lon, e[0].alt, e[0].nombre, e[0].desde, e[0].hasta),
                         ("ZZM00099999", -34.5, -58.5, 20.0, "INVENTADA", 1950, 2026))
        self.assertTrue(v.en_caja(e[0]))
        self.assertFalse(v.en_caja(e[0]._replace(lat=40.0)))

    def test_listado(self):
        html = '<a href="ZZM00099999-data-beg2025.txt.zip">x</a> <a href="ZZM00088888-data-beg2025.txt.zip">y</a> <a href="../">z</a>'
        self.assertEqual(v.archivos_de(html, {"ZZM00099999"}), {"ZZM00099999": "ZZM00099999-data-beg2025.txt.zip"})

    def test_recortar(self):
        texto = ("#ZZM00099999 2026 11 01 12 1130    1\nviejo\n"
                 "#ZZM00099999 2026 12 20 00 2330    1\nnuevo\n#ZZM00099999 2026 12 21 99 1130    1\nsin hora\n")
        corto, horas = v.recortar(texto, utc(2026, 12, 1))
        self.assertNotIn("viejo", corto)
        self.assertIn("nuevo", corto)
        self.assertIn("sin hora", corto)
        self.assertEqual(horas, [utc(2026, 12, 20)])

    def test_horas(self):
        ahora = utc(2026, 12, 25, 18)
        horas = [ahora - timedelta(hours=h) for h in (6, 18, 9, 24 * 20)]
        self.assertEqual(v.elegir_horas(horas, ahora), [utc(2026, 12, 25, 0), utc(2026, 12, 25, 12)])
        self.assertEqual(v.elegir_horas(horas, ahora, maximo=1), [utc(2026, 12, 25, 12)])

    def test_urls(self):
        u = v.url_gfs(utc(2026, 12, 25, 0), 24)
        self.assertIn("dir=%2Fgfs.20261224%2F00%2Fatmos", u)
        self.assertIn("file=gfs.t00z.pgrb2.0p25.f024", u)
        q = v.consulta_wspr(14, 30)
        self.assertNotIn("sign", q)
        self.assertIn("band = 14", q)
        self.assertIn("INTERVAL 30 DAY", q)


if __name__ == "__main__":
    unittest.main()
