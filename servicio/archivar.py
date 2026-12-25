#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
El archivador: guarda lo que publican NOAA, la NASA y el GFZ, para poder validar.

Los JSON de NOAA cubren a lo sumo unos 7 días y los pronósticos se pisan con el
siguiente. Lo que no se guarda hoy no se puede comparar mañana.

Hay dos clases de fuentes:

  serie   medidas con su hora (viento solar, rayos X, Kp). Se juntan en un CSV
          por día o por mes, sin repetir filas:
              <salida>/archivo/<fuente>/AAAA/AAAAMMDD.csv.gz
              <salida>/archivo/<fuente>/AAAA/AAAAMM.csv.gz
  foto    lo que cambia entero cada vez (pronósticos, avisos, mapas). Se guarda
          tal cual vino, comprimido, solo si cambió desde la última:
              <salida>/archivo/<fuente>/AAAAMM/AAAAMMDDTHHMMSSZ.<ext>.gz

Las columnas de las series son las que mande la fuente, con sus nombres. Si NOAA
agrega un campo, aparece una columna más y no hay que tocar nada.

    archivar.py                     todas las fuentes
    archivar.py --solo kp_noaa,avisos
    archivar.py --lista             qué se baja, de quién y con qué licencia

Variables: IONO_SALIDA (dónde se guarda). Pensado para correr cada hora.
Sale con 1 si falló alguna fuente: las demás se guardan igual.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import sys

from collections import namedtuple
from datetime import timedelta

import comun

SWPC = "https://services.swpc.noaa.gov/"
DONKI = "https://ccmc.gsfc.nasa.gov/DONKI-API/get/"
GFZ = "https://kp.gfz.de/app/files/"

NOAA = "NOAA SWPC, dominio público"
NASA = "NASA CCMC DONKI, con crédito"
KP_GFZ = "GFZ Potsdam, CC BY 4.0 (Matzka y otros, 2021, doi:10.1029/2020SW002641)"

# clase: serie | foto.  claves: las columnas que identifican una fila.
# hora: la columna con la fecha.  corte: dia | mes.  formato: json | kp_gfz | texto.
# publicable: False es para uso interno; nada de lo que salga de ahí se publica.
Fuente = namedtuple("Fuente", "nombre url clase licencia claves hora corte formato publicable")


def _serie(nombre, ruta, claves, corte="mes", hora="time_tag", licencia=NOAA,
           formato="json", base=SWPC, publicable=True):
    return Fuente(nombre, base + ruta, "serie", licencia, tuple(claves), hora,
                  corte, formato, publicable)


def _foto(nombre, ruta, licencia=NOAA, formato="json", base=SWPC, publicable=True):
    return Fuente(nombre, base + ruta, "foto", licencia, (), "", "", formato, publicable)


FUENTES = (
    # Viento solar en L1. `source` dice el satélite (SOLAR1, ACE, IMAP) y `active`
    # cuál usa NOAA: se guardan todos, para poder mirar los cambios de satélite.
    _serie("viento_magnetico", "json/rtsw/rtsw_mag_1m.json", ("time_tag", "source"), "dia"),
    _serie("viento_plasma", "json/rtsw/rtsw_wind_1m.json", ("time_tag", "source"), "dia"),
    # GOES: rayos X para la absorción en la capa D y protones para la polar.
    _serie("rayos_x", "json/goes/primary/xrays-1-day.json", ("time_tag", "energy"), "dia"),
    _serie("protones", "json/goes/primary/integral-protons-1-day.json",
           ("time_tag", "energy"), "dia"),
    _serie("fulguraciones", "json/goes/primary/xray-flares-7-day.json",
           ("begin_time", "satellite"), hora="begin_time"),
    _serie("kp_noaa", "products/noaa-planetary-k-index.json", ("time_tag",)),
    _serie("kp_gfz", "Kp_ap_nowcast.txt", ("time_tag",), licencia=KP_GFZ,
           formato="kp_gfz", base=GFZ),
    _serie("avisos_noaa", "products/alerts.json", ("product_id", "issue_datetime"),
           hora="issue_datetime"),
    # El Dst de Kioto es solo para uso no comercial y piden contacto antes de
    # publicarlo: se guarda para medir nuestros errores y no sale de acá.
    _serie("dst_kioto", "products/kyoto-dst.json", ("time_tag",), publicable=False,
           licencia="WDC Kioto, solo no comercial: uso interno"),

    _foto("escalas_noaa", "products/noaa-scales.json"),
    _foto("kp_pronostico_noaa", "products/noaa-planetary-k-index-forecast.json"),
    _foto("pronostico_3_dias", "text/3-day-forecast.txt", formato="texto"),
    _foto("pronostico_45_dias", "json/45-day-forecast.json"),
    _foto("manchas_solares", "json/solar_regions.json"),
    _foto("flujo_solar", "json/f107_cm_flux.json"),
    _foto("drap_noaa", "text/drap_global_frequencies.txt", formato="texto"),
    _foto("aurora_potencia", "text/aurora-nowcast-hemi-power.txt", formato="texto"),
    _foto("enlil_noaa", "json/enlil_time_series.json"),

    # DONKI cambió de casa el 30-sep-2026. La dirección vieja (kauai…/WS/get)
    # contesta una página en vez de JSON, y por eso acá se exige JSON.
    _foto("donki_cme", "CME?startDate={desde}&endDate={hasta}", NASA, base=DONKI),
    _foto("donki_cme_analisis", "CMEAnalysis?startDate={desde}&endDate={hasta}", NASA, base=DONKI),
    _foto("donki_choques", "IPS?startDate={desde}&endDate={hasta}", NASA, base=DONKI),
    _foto("donki_tormentas", "GST?startDate={desde}&endDate={hasta}", NASA, base=DONKI),
)

# DONKI corrige y enlaza los eventos días después: se pide siempre el último mes.
DIAS_DONKI = 30


# ------------------------------------------------------------
# LECTURA (funciones puras)
# ------------------------------------------------------------

def leer_kp_gfz(texto):
    """El archivo de Kp del GFZ, a filas. Los −1 del final son horas sin dato."""
    filas = []
    for linea in texto.splitlines():
        if not linea.strip() or linea.startswith("#"):
            continue
        p = linea.split()
        if len(p) < 10:
            raise ValueError("línea de Kp con %d columnas: %r" % (len(p), linea))
        if float(p[7]) < 0:
            continue
        filas.append({"time_tag": "%s-%s-%sT%02d:00:00" % (p[0], p[1], p[2], int(float(p[3]))),
                      "kp": p[7], "ap": p[8], "definitivo": p[9]})
    return filas


def leer_filas(formato, datos):
    """Los bytes de una serie, a una lista de diccionarios con texto."""
    if formato == "kp_gfz":
        return leer_kp_gfz(datos.decode("ascii"))
    lista = json.loads(datos.decode("utf-8"))
    if not isinstance(lista, list):
        raise ValueError("se esperaba una lista")
    # Algunos productos de NOAA fueron listas de listas, con los nombres en la
    # primera. Se aceptan las dos formas, por si vuelven atrás.
    if lista and isinstance(lista[0], list):
        lista = [dict(zip(lista[0], fila)) for fila in lista[1:]]
    if any(not isinstance(f, dict) for f in lista):
        raise ValueError("se esperaba una lista de objetos")
    return [{k: a_texto(v) for k, v in fila.items()} for fila in lista]


def a_texto(valor):
    """Un valor de JSON como va al CSV: null es vacío y el número no se redondea."""
    if valor is None:
        return ""
    if isinstance(valor, bool):
        return "1" if valor else "0"
    if isinstance(valor, float):
        return repr(valor)
    return valor if isinstance(valor, str) else json.dumps(valor, ensure_ascii=False)


def juntar(viejas, nuevas, claves):
    """Une dos tandas de filas sin repetir. Para la misma clave vale la nueva.

    Una fila nueva no borra lo que ya se sabía: si un campo viene vacío y antes
    tenía dato, queda el dato. Devuelve (filas ordenadas, cuántas son nuevas).
    """
    juntas = {tuple(f.get(c, "") for c in claves): dict(f) for f in viejas}
    agregadas = 0
    for fila in nuevas:
        clave = tuple(fila.get(c, "") for c in claves)
        if clave not in juntas:
            agregadas += 1
            juntas[clave] = dict(fila)
        else:
            juntas[clave].update({k: v for k, v in fila.items() if v != ""})
    return [juntas[c] for c in sorted(juntas)], agregadas


def repartir_por_fecha(filas, hora, corte):
    """{'2026/20261225': filas} o {'2026/202612': filas}, según el corte."""
    forma = "%Y/%Y%m%d" if corte == "dia" else "%Y/%Y%m"
    trozos = {}
    for fila in filas:
        momento = comun.leer_utc(fila.get(hora))
        if momento is None:
            raise ValueError("fila sin fecha en %r: %r" % (hora, fila))
        trozos.setdefault(momento.strftime(forma), []).append(fila)
    return trozos


# ------------------------------------------------------------
# GUARDADO
# ------------------------------------------------------------

def guardar_serie(raiz, fuente, datos):
    """Agrega las filas nuevas. Devuelve cuántas entraron."""
    filas = leer_filas(fuente.formato, datos)
    for fila in filas:
        faltan = [c for c in fuente.claves if c not in fila]
        if faltan:
            raise ValueError("faltan las columnas %s: ¿cambió el formato?" % ", ".join(faltan))
    total = 0
    for trozo, suyas in repartir_por_fecha(filas, fuente.hora, fuente.corte).items():
        ruta = raiz / fuente.nombre / (trozo + ".csv.gz")
        columnas, viejas = comun.leer_csv(ruta)
        juntas, nuevas = juntar(viejas, suyas, fuente.claves)
        for fila in suyas:
            columnas += [c for c in fila if c not in columnas]
        if nuevas or juntas != viejas:
            comun.escribir_csv(ruta, columnas, juntas)
        total += nuevas
    return total


def guardar_foto(raiz, fuente, datos, momento):
    """Guarda la foto si cambió. Devuelve 1 si la guardó y 0 si era la misma."""
    if not datos.strip():
        raise ValueError("vino vacía")
    if fuente.formato == "json":
        json.loads(datos.decode("utf-8"))     # que sea JSON y no una página de error
    huella = hashlib.sha256(datos).hexdigest()
    marca = raiz / fuente.nombre / "ultima.sha256"
    if marca.exists() and marca.read_text(encoding="ascii").strip() == huella:
        return 0
    extension = "json" if fuente.formato == "json" else "txt"
    ruta = (raiz / fuente.nombre / momento.strftime("%Y%m")
            / (momento.strftime("%Y%m%dT%H%M%SZ") + "." + extension + ".gz"))
    comun.escribir_bytes(ruta, comun.comprimir(datos))
    comun.escribir_bytes(marca, (huella + "\n").encode("ascii"))
    return 1


def direccion(fuente, momento):
    desde = momento - timedelta(days=DIAS_DONKI)
    return fuente.url.replace("{desde}", desde.strftime("%Y-%m-%d")).replace(
        "{hasta}", momento.strftime("%Y-%m-%d"))


def archivar(raiz, fuentes, momento, bajar=comun.bajar):
    """Baja y guarda cada fuente. Una que falla no frena a las otras.

    Devuelve el parte: {fuente: {estado, nuevas, motivo}}.
    """
    parte = {}
    for fuente in fuentes:
        try:
            datos = bajar(direccion(fuente, momento))
            if fuente.clase == "serie":
                nuevas = guardar_serie(raiz, fuente, datos)
            else:
                nuevas = guardar_foto(raiz, fuente, datos, momento)
            parte[fuente.nombre] = {"estado": "ok", "nuevas": nuevas, "motivo": ""}
        except (OSError, ValueError, EOFError) as e:
            parte[fuente.nombre] = {"estado": "error", "nuevas": 0,
                                    "motivo": "%s: %s" % (type(e).__name__, e)}
        p = parte[fuente.nombre]
        comun.aviso("%-20s %-5s %6d  %s" % (fuente.nombre, p["estado"], p["nuevas"], p["motivo"]))
    return parte


def escribir_parte(raiz, parte, momento):
    """El resultado de la corrida, con el último éxito de cada fuente."""
    ruta = raiz / "parte.json"
    try:
        antes = json.loads(ruta.read_text(encoding="utf-8")).get("fuentes", {})
    except (OSError, ValueError):
        antes = {}
    hora = comun.texto_utc(momento)
    for nombre, p in parte.items():
        p["ultimo_exito_utc"] = (hora if p["estado"] == "ok"
                                 else antes.get(nombre, {}).get("ultimo_exito_utc"))
    todo = {"generado_utc": hora, "fuentes": dict(antes, **parte)}
    comun.escribir_bytes(ruta, (json.dumps(todo, indent=1, ensure_ascii=False,
                                           sort_keys=True) + "\n").encode("utf-8"))


def principal(argv=None):
    lector = argparse.ArgumentParser(description="Guarda las fuentes de clima espacial.")
    lector.add_argument("--solo", help="fuentes separadas por comas")
    lector.add_argument("--lista", action="store_true", help="muestra las fuentes y sale")
    args = lector.parse_args(argv)

    fuentes = FUENTES
    if args.solo:
        pedidas = [n.strip() for n in args.solo.split(",") if n.strip()]
        conocidas = {f.nombre: f for f in FUENTES}
        malas = [n for n in pedidas if n not in conocidas]
        if malas:
            lector.error("no conozco %s" % ", ".join(malas))
        fuentes = [conocidas[n] for n in pedidas]
    if args.lista:
        for f in fuentes:
            print("%-20s %-5s %s\n%27s%s%s" % (f.nombre, f.clase, f.url, "", f.licencia,
                                              "" if f.publicable else "  [no se publica]"))
        return 0

    raiz = comun.carpeta_salida() / "archivo"
    momento = comun.ahora_utc()
    parte = archivar(raiz, fuentes, momento)
    escribir_parte(raiz, parte, momento)
    return 1 if any(p["estado"] != "ok" for p in parte.values()) else 0


if __name__ == "__main__":
    sys.exit(principal())
