#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
Tropoducting: de la presión, la temperatura y la humedad a los ductos.

Funciones puras, con numpy. Todas trabajan sobre perfiles (niveles, puntos):
el primer eje es el nivel, de abajo hacia arriba, y el segundo el punto. Un nivel
que no existe en un punto (está bajo el suelo) va en NaN.

De dónde sale cada cosa:

  N, la refractividad     Rec. UIT-R P.453: N = 77,6 P/T − 5,6 e/T + 3,75e5 e/T²
  e, la presión de vapor  Rec. UIT-R P.453: humedad relativa sobre agua, con el
                          factor de corrección por la presión
  M, la modificada        M = N + 157 h, con h en km (P.453 y P.834)
  hay ducto               donde N baja más de 157 por km, o sea donde M disminuye
                          con la altura (P.834)
  frecuencia mínima       la integral de fase (aproximación WKB), el mismo camino
                          que usa la P.834, que solo la da en un gráfico

Las fórmulas se tomaron de la P.453-13 y la P.834-6; las vigentes son la P.453-14
y la P.834-9. Antes de publicar hay que cotejar los coeficientes con las vigentes.
"""

from __future__ import annotations

import numpy as np

# Gradientes de N, en unidades por km (P.834).
GRADIENTE_ESTANDAR = -40.0
GRADIENTE_DUCTO = -157.0

VELOCIDAD_LUZ = 299792458.0

# Hasta dónde se buscan ductos, en metros sobre el suelo.
TECHO_M = 3000.0

# Un ducto con menos déficit de M que esto no se cuenta: es ruido de redondeo de
# los campos del GRIB, no una capa.
DEFICIT_MINIMO = 0.1


def presion_de_vapor(temp_k, hr_pct, presion_hpa):
    """e, en hPa, con la humedad relativa sobre agua líquida (P.453, 8 y 9)."""
    t = np.asarray(temp_k, dtype=float) - 273.15
    p = np.asarray(presion_hpa, dtype=float)
    correccion = 1.0 + 1e-4 * (7.2 + p * (0.0320 + 5.9e-6 * t * t))
    saturacion = correccion * 6.1121 * np.exp((18.678 - t / 234.5) * t / (t + 257.14))
    return np.clip(np.asarray(hr_pct, dtype=float), 0.0, 100.0) / 100.0 * saturacion


def refractividad(presion_hpa, temp_k, vapor_hpa):
    """N, en unidades N (P.453, 6)."""
    t = np.asarray(temp_k, dtype=float)
    return (77.6 * presion_hpa / t - 5.6 * vapor_hpa / t
            + 3.75e5 * vapor_hpa / (t * t))


def refractividad_modificada(n, altura_m):
    """M. Donde M disminuye con la altura, la onda se curva más que la Tierra."""
    return n - GRADIENTE_DUCTO * np.asarray(altura_m, dtype=float) / 1000.0


def ordenar(altura_m, *campos):
    """Ordena cada columna por altura y deja los NaN arriba."""
    orden = np.argsort(np.where(np.isfinite(altura_m), altura_m, np.inf), axis=0,
                       kind="stable")
    return tuple(np.take_along_axis(c, orden, axis=0) for c in (altura_m,) + campos)


def gradiente_minimo(altura_m, n, techo_m=TECHO_M):
    """El gradiente de N más fuerte entre niveles seguidos, en N/km.

    Es el valor medio de cada capa del modelo, de cientos de metros: una capa fina
    y fuerte sale suavizada. Por eso el índice habla de condiciones favorables.
    """
    dh = np.diff(altura_m, axis=0) / 1000.0
    with np.errstate(invalid="ignore", divide="ignore"):
        g = np.diff(n, axis=0) / dh
        g = np.where((dh > 0) & (altura_m[:-1] < techo_m), g, np.inf)
    g = np.where(np.isfinite(g), g, np.inf)
    menor = g.min(axis=0)
    return np.where(np.isfinite(menor), menor, np.nan)


def indice(gradiente):
    """Índice de 0 a 100: qué parte del camino hay entre el aire normal y el ducto.

    0 es la atmósfera estándar (−40 N/km) y 100 el umbral de ducto (−157 N/km),
    en línea recta entre los dos. Es una escala propia de Ionosphera.
    """
    x = 100.0 * (GRADIENTE_ESTANDAR - gradiente) / (GRADIENTE_ESTANDAR - GRADIENTE_DUCTO)
    return np.clip(x, 0.0, 100.0)


def _integral_raiz(dz, f0, f1):
    """∫ √f dz con f lineal entre f0 y f1 (los dos ≥ 0)."""
    r0, r1 = np.sqrt(f0), np.sqrt(f1)
    suma = r0 + r1
    with np.errstate(invalid="ignore", divide="ignore"):
        valor = dz * (2.0 / 3.0) * (f0 + r0 * r1 + f1) / suma
    return np.where(suma > 0, valor, 0.0)


def buscar_ductos(altura_m, m, techo_m=TECHO_M):
    """El ducto más intenso de cada punto.

    El techo del ducto es un mínimo de M. La base está más abajo, donde M vuelve a
    valer lo mismo; si no lo hace antes del primer nivel, el ducto llega al suelo.

    Devuelve un diccionario de arreglos (un valor por punto, NaN donde no hay):
      deficit      cuánto baja M adentro del ducto, en unidades M
      base_m, techo_m, espesor_m
      de_suelo     True si llega al suelo. False también donde no hay ducto: mirar
                   antes que `deficit` no sea NaN
      frecuencia_mhz  la más baja que queda atrapada
    """
    altura_m = np.asarray(altura_m, dtype=float)
    m = np.asarray(m, dtype=float)
    niveles, puntos = m.shape
    mejor = {c: np.full(puntos, np.nan) for c in
             ("deficit", "base_m", "techo_m", "espesor_m", "frecuencia_mhz")}
    mejor["de_suelo"] = np.zeros(puntos, dtype=bool)
    ganador = np.full(puntos, DEFICIT_MINIMO)

    for k in range(1, niveles):
        # ¿Es el nivel k el techo de una capa donde M baja?
        with np.errstate(invalid="ignore"):
            es_techo = (m[k] < m[k - 1]) & (altura_m[k] <= techo_m)
            if k + 1 < niveles:
                es_techo &= ~(m[k + 1] < m[k])
        if not es_techo.any():
            continue
        zt, mt = altura_m[k], m[k]
        maximo = np.zeros(puntos)
        integral = np.zeros(puntos)
        base = np.full(puntos, np.nan)
        activo = es_techo.copy()
        for j in range(k - 1, -1, -1):        # se baja nivel por nivel
            z1, z0 = altura_m[j + 1], altura_m[j]
            f1, f0 = np.maximum(m[j + 1] - mt, 0.0), m[j] - mt
            cruza = activo & (f0 < 0)
            sigue = activo & (f0 >= 0)
            integral = np.where(sigue, integral + _integral_raiz(
                z1 - z0, np.maximum(f0, 0.0), f1), integral)
            maximo = np.where(sigue, np.maximum(maximo, f0), maximo)
            if cruza.any():
                with np.errstate(invalid="ignore", divide="ignore"):
                    zc = z1 - (z1 - z0) * f1 / (f1 - f0)
                integral = np.where(cruza, integral + _integral_raiz(z1 - zc, 0.0 * f1, f1),
                                    integral)
                base = np.where(cruza, zc, base)
            activo = sigue
        # Los que llegaron al primer nivel sin cruzar: ducto de suelo. Del primer
        # nivel hasta el suelo se supone M constante.
        suelo = activo
        z_primero = altura_m[0]
        integral = np.where(suelo, integral + z_primero * np.sqrt(np.maximum(m[0] - mt, 0.0)),
                            integral)
        base = np.where(suelo, 0.0, base)

        # WKB, con el índice en 1e-6: 2k∫√(2e-6 ΔM) dz = 2π(n − ¼) si rebota en el
        # suelo y 2π(n − ½) si las dos vueltas son en el aire. Con n = 1:
        fase = np.sqrt(2e-6) * integral
        lambda_max = np.where(suelo, 8.0 / 3.0, 4.0) * fase
        with np.errstate(invalid="ignore", divide="ignore"):
            frecuencia = VELOCIDAD_LUZ / lambda_max / 1e6
        gana = es_techo & (maximo > ganador)
        ganador = np.where(gana, maximo, ganador)
        for campo, valor in (("deficit", maximo), ("base_m", base), ("techo_m", zt),
                             ("espesor_m", zt - base), ("frecuencia_mhz", frecuencia)):
            mejor[campo] = np.where(gana, valor, mejor[campo])
        mejor["de_suelo"] = np.where(gana, suelo, mejor["de_suelo"])
    return mejor


def analizar(altura_m, presion_hpa, temp_k, hr_pct, techo_m=TECHO_M):
    """Todo junto: del perfil a los ductos, el gradiente y el índice."""
    n = refractividad(presion_hpa, temp_k, presion_de_vapor(temp_k, hr_pct, presion_hpa))
    falta = ~np.isfinite(altura_m) | ~np.isfinite(n)
    altura = np.where(falta, np.nan, altura_m)
    n = np.where(falta, np.nan, n)
    altura, n = ordenar(altura, n)
    m = refractividad_modificada(n, altura)
    salida = buscar_ductos(altura, m, techo_m)
    salida["gradiente"] = gradiente_minimo(altura, n, techo_m)
    salida["indice"] = indice(salida["gradiente"])
    return salida


BANDAS_MHZ = (144.0, 432.0, 1296.0)


def bandas_atrapadas(frecuencia_mhz):
    """Para cada banda, True donde el ducto la atrapa."""
    with np.errstate(invalid="ignore"):
        return {banda: np.asarray(frecuencia_mhz) <= banda for banda in BANDAS_MHZ}
