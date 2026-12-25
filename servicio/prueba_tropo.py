#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
Pruebas de tropo.py, tropo_grib.py, mapa.py y tropo_mundo.py: no usan la red. `python3 prueba_tropo.py`

TODOS los datos de acá son sintéticos: números elegidos para la prueba, que no
son mediciones de nadie.
"""

from __future__ import annotations

import json
import os
import tempfile
import unittest

from pathlib import Path

import numpy as np

import mapa
import tropo
import tropo_grib
import tropo_mundo

try:
    import eccodes
except (ImportError, RuntimeError):
    eccodes = None


class ConCarpeta(unittest.TestCase):
    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.raiz = Path(self._tmp.name)

    def tearDown(self):
        self._tmp.cleanup()


def columna(*valores):
    return np.array(valores, dtype=float)[:, None]


class Tropo(unittest.TestCase):
    def test_vapor(self):
        """A 0 °C y sin corrección de presión, la P.453 da 6,1121 hPa (su coeficiente a)."""
        e = tropo.presion_de_vapor(273.15, 100.0, 0.0)
        self.assertAlmostEqual(float(e), 6.1121 * (1 + 7.2e-4), places=6)
        self.assertAlmostEqual(float(tropo.presion_de_vapor(273.15, 50.0, 0.0)), float(e) / 2)

    def test_dos_formas_de_n(self):
        """La forma con P y la de P seca + vapor de la P.453 son la misma cuenta."""
        p, t, e = 1000.0, 290.0, 15.0
        seca = 77.6 * (p - e) / t + 72.0 * e / t + 3.75e5 * e / t ** 2
        self.assertAlmostEqual(float(tropo.refractividad(p, t, e)), seca, places=9)

    def test_gradiente_justo_de_ducto(self):
        """Con N bajando 157 por km, M no cambia con la altura."""
        h = np.array([0.0, 500.0, 1000.0])
        m = tropo.refractividad_modificada(300.0 - 0.157 * h, h)
        np.testing.assert_allclose(m, 300.0)

    def test_atmosfera_estandar(self):
        h = columna(2, 200, 500, 1000, 2000)
        n = 315.0 - 0.040 * h
        r = tropo.buscar_ductos(h, tropo.refractividad_modificada(n, h))
        self.assertTrue(np.isnan(r["deficit"][0]))
        self.assertAlmostEqual(tropo.gradiente_minimo(h, n)[0], -40.0)
        self.assertAlmostEqual(tropo.indice(tropo.gradiente_minimo(h, n))[0], 0.0)

    def test_ducto_de_suelo(self):
        """M baja 20 en 100 m desde el suelo. La frecuencia sale de la integral."""
        r = tropo.buscar_ductos(columna(0, 100, 1000), columna(330, 310, 420))
        self.assertTrue(r["de_suelo"][0])
        self.assertAlmostEqual(r["deficit"][0], 20.0)
        self.assertAlmostEqual(r["espesor_m"][0], 100.0)
        lambda_m = 8 / 3 * (2 / 3) * 100.0 * np.sqrt(2e-6 * 20.0)
        self.assertAlmostEqual(r["frecuencia_mhz"][0], 299.792458 / lambda_m, places=6)

    def test_ducto_elevado(self):
        """M: 300 → 400 a 800 m, baja a 380 a 1000 m y vuelve a subir."""
        r = tropo.buscar_ductos(columna(0, 800, 1000, 2000), columna(300, 400, 380, 500))
        self.assertFalse(r["de_suelo"][0])
        self.assertAlmostEqual(r["base_m"][0], 640.0)
        self.assertAlmostEqual(r["techo_m"][0], 1000.0)
        self.assertAlmostEqual(r["deficit"][0], 20.0)
        lambda_m = 4 * (2 / 3) * 360.0 * np.sqrt(2e-6 * 20.0)
        self.assertAlmostEqual(r["frecuencia_mhz"][0], 299.792458 / lambda_m, places=6)

    def test_integral_contra_numerica(self):
        """La integral por tramos contra una suma fina, con varios tramos."""
        z, m = columna(0, 50, 120, 200, 900), columna(330, 335, 322, 310, 420)
        fino = np.linspace(0, 200, 400001)
        f = np.sqrt(np.maximum(np.interp(fino, z[:, 0], m[:, 0]) - 310.0, 0) * 2e-6)
        fase = float(np.sum((f[1:] + f[:-1]) / 2 * np.diff(fino)))
        r = tropo.buscar_ductos(z, m)
        self.assertAlmostEqual(r["frecuencia_mhz"][0], 299.792458 / (8 / 3 * fase), delta=0.05)

    def test_gana_el_mas_intenso(self):
        r = tropo.buscar_ductos(columna(0, 100, 800, 1000, 2000),
                                columna(330, 325, 420, 390, 500))
        self.assertAlmostEqual(r["deficit"][0], 30.0)
        self.assertAlmostEqual(r["techo_m"][0], 1000.0)

    def test_techo(self):
        r = tropo.buscar_ductos(columna(0, 4000, 4200, 5000), columna(300, 900, 880, 1000))
        self.assertTrue(np.isnan(r["deficit"][0]))

    def test_puntos_independientes(self):
        """Muchos puntos juntos dan lo mismo que de a uno, con niveles que faltan."""
        azar = np.random.RandomState(1)
        h = np.sort(azar.uniform(2, 3500, (8, 300)), axis=0)
        t = 295 - 0.0065 * h + azar.normal(0, 3, h.shape)
        p = 1013 * np.exp(-h / 8400)
        hr = azar.uniform(5, 100, h.shape)
        h[azar.uniform(size=h.shape) < 0.15] = np.nan
        juntos = tropo.analizar(h, p, t, hr)
        self.assertGreater(np.isfinite(juntos["deficit"]).sum(), 20)
        for i in range(h.shape[1]):
            s = slice(i, i + 1)
            solo = tropo.analizar(h[:, s], p[:, s], t[:, s], hr[:, s])
            for campo in juntos:
                np.testing.assert_allclose(solo[campo], juntos[campo][s], rtol=1e-9)

    def test_ducto_implica_indice_100(self):
        """Si M baja en alguna capa, el índice tiene que marcar el máximo."""
        azar = np.random.RandomState(2)
        h = np.sort(azar.uniform(2, 2900, (9, 500)), axis=0)
        r = tropo.analizar(h, 1013 * np.exp(-h / 8400), 295 - 0.0065 * h,
                           azar.uniform(5, 100, h.shape))
        hay = np.isfinite(r["deficit"])
        self.assertTrue(hay.any())
        np.testing.assert_allclose(r["indice"][hay], 100.0)

    def test_bandas(self):
        b = tropo.bandas_atrapadas(np.array([100.0, 500.0, np.nan]))
        self.assertEqual(b[144.0].tolist(), [True, False, False])
        self.assertEqual(b[1296.0].tolist(), [True, True, False])


class Mapa(unittest.TestCase):
    def test_costa_y_png(self):
        imagen = np.zeros((180, 360, 3), dtype=np.uint8)
        lineas = mapa.leer_costa()
        self.assertGreater(len(lineas), 50)
        mapa.dibujar_costa(imagen, lineas)
        self.assertTrue(imagen.any())
        datos = mapa.png(imagen)
        self.assertTrue(datos.startswith(b"\x89PNG"))
        self.assertTrue(datos.endswith(b"IEND\xaeB`\x82"))

    def test_sin_dato(self):
        rgb = mapa.colorear(np.array([[np.nan, 0.0, 100.0]]))
        self.assertEqual([tuple(int(x) for x in c) for c in rgb[0]],
                         [mapa.SIN_DATO, mapa.COLORES[0][1], mapa.COLORES[-1][1]])


# La malla sintética: 5°, desde 0° de longitud como el GFS. Hay una inversión seca
# entre 950 y 925 hPa en una sola celda, para ver que no se corra de lugar.
CELDA = (-35.0, -55.0)


def escribir_grib(ruta, lon_primera=0.0, con_2r=True):
    lats = np.arange(90, -90.1, -5.0)
    lons = lon_primera + np.arange(0, 360, 5.0)
    la, lo = np.meshgrid(lats, lons, indexing="ij")
    celda = (la == CELDA[0]) & ((lo + 180) % 360 - 180 == CELDA[1])

    def mensaje(f, valores, **claves):
        gid = eccodes.codes_grib_new_from_samples("regular_ll_sfc_grib2")
        for clave, valor in (("Ni", lons.size), ("Nj", lats.size),
                             ("latitudeOfFirstGridPointInDegrees", 90.0),
                             ("latitudeOfLastGridPointInDegrees", -90.0),
                             ("longitudeOfFirstGridPointInDegrees", float(lons[0] % 360)),
                             ("longitudeOfLastGridPointInDegrees", float(lons[-1] % 360)),
                             ("iDirectionIncrementInDegrees", 5.0),
                             ("jDirectionIncrementInDegrees", 5.0),
                             ("dataDate", 20260102), ("dataTime", 1200), ("endStep", 6),
                             ("bitsPerValue", 24)):
            eccodes.codes_set(gid, clave, valor)
        for clave, valor in claves.items():
            eccodes.codes_set(gid, clave, valor)
        eccodes.codes_set_values(gid, valores.ravel())
        eccodes.codes_write(gid, f)
        eccodes.codes_release(gid)

    with open(ruta, "wb") as f:
        for nivel in (1000, 975, 950, 925, 900, 850):
            h = 8000.0 * np.log(1013.0 / nivel)
            seco = celda & (nivel <= 925)
            campos = {"t": np.full(la.shape, 293 - 0.0065 * h) + 8.0 * seco,
                      "r": np.where(seco, 10.0, 80.0), "gh": np.full(la.shape, h)}
            for nombre, v in campos.items():
                mensaje(f, v, typeOfLevel="isobaricInhPa", level=nivel, shortName=nombre)
        mensaje(f, np.full(la.shape, 293.0), shortName="2t")
        if con_2r:
            mensaje(f, np.full(la.shape, 80.0), shortName="2r")
        mensaje(f, np.full(la.shape, 101300.0), shortName="sp")
        mensaje(f, np.zeros(la.shape), shortName="orog")


@unittest.skipIf(eccodes is None, "no está eccodes")
class Grib(ConCarpeta):
    def test_ducto_en_su_lugar(self):
        """El ducto cae en su celda, empiece la malla en 0° (GFS) o en 180° (IFS)."""
        for primera in (0.0, 180.0):
            ruta = self.raiz / "x.grib2"
            escribir_grib(ruta, primera)
            campos = tropo_grib.leer(ruta, paso=1)
            self.assertEqual((campos.referencia, campos.plazo_h), ("2026010212", 6))
            self.assertEqual(campos.lons[0], -180.0)
            salida = tropo_grib.calcular(campos, filas_por_tanda=7)
            iy, ix = np.nonzero(np.isfinite(salida["deficit"]))
            self.assertEqual([(campos.lats[y], campos.lons[x]) for y, x in zip(iy, ix)], [CELDA])
            self.assertAlmostEqual(float(salida["techo_m"][iy[0], ix[0]]),
                                   8000 * np.log(1013 / 925), delta=0.5)

    def test_bajo_el_suelo(self):
        ruta = self.raiz / "x.grib2"
        escribir_grib(ruta)
        campos = tropo_grib.leer(ruta, paso=1)
        alto = campos._replace(orog=np.full_like(campos.orog, 600.0))
        altura = tropo_grib.perfiles(alto)[0]
        self.assertTrue(np.isnan(altura[1:4]).all())      # 1000, 975 y 950 hPa
        self.assertTrue(np.isfinite(altura[4:]).all())

    def test_incompleto(self):
        ruta = self.raiz / "x.grib2"
        escribir_grib(ruta, con_2r=False)
        with self.assertRaises(tropo_grib.GribIncompleto):
            tropo_grib.leer(ruta)

    def test_programa_entero(self):
        ruta = self.raiz / "x.grib2"
        escribir_grib(ruta)
        os.environ["IONO_SALIDA"] = str(self.raiz / "salida")
        os.environ["IONO_AHORA"] = "2026-01-02T18:00:00Z"
        try:
            self.assertEqual(tropo_mundo.principal([str(ruta), "--paso", "1"]), 0)
        finally:
            del os.environ["IONO_SALIDA"], os.environ["IONO_AHORA"]
        carpeta = self.raiz / "salida/tropo/2026010212"
        indice = json.loads((carpeta / "tropo.json").read_text(encoding="utf-8"))
        self.assertTrue(indice["experimental"])
        self.assertEqual([p["plazo_h"] for p in indice["plazos"]], [6])
        self.assertTrue((carpeta / "tropo.f006.png").exists())
        with np.load(carpeta / "tropo.f006.npz") as datos:
            self.assertEqual(datos["indice"].shape, (37, 72))


if __name__ == "__main__":
    unittest.main()
