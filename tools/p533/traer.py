#!/usr/bin/env python3
"""Trae el motor de P.533 y P.372 del Grupo de Estudio 3 de la UIT, y arma data/propagacion/coef.bin.

    python3 tools/p533/traer.py CARPETA_DEL_REPO_ITU-R-HF

Se corre a mano, una vez, cuando sale una versión nueva: Ionosphera se compila con lo que ya está en terceros/p533.
Cambios sobre el original, todos hechos acá:
  - el ruido (P.372) se enlaza junto, en lugar de cargarse como biblioteca aparte;
  - no se trae lo que lee archivos: los datos los pone core/propagacion.c;
  - Common.h, que son constantes, está escrito de nuevo.
"""
import os
import re
import struct
import sys

AQUI = os.path.dirname(os.path.abspath(__file__))
RAIZ = os.path.join(AQUI, "..", "..")
P533 = ("Between7000kmand9000km", "CalculateCPParameters", "CircuitReliability", "ELayerScreeningFrequency", "Geometry",
        "InitializePath", "MUFBasic", "MUFOperational", "MUFVariability", "Magfit", "MedianAvailableReceiverPower",
        "MedianSkywaveFieldStrengthLong", "MedianSkywaveFieldStrengthShort", "P533", "ValidatePath")
SECCIONES = (("if2", 10), ("xf2", 13 * 76 * 2), ("ifm3", 10), ("xfm3", 9 * 49 * 2), ("fakp", 29 * 16 * 6),
             ("fakabp", 12), ("dud", 300), ("fam", 168))


def leer(ruta):
    with open(ruta, "rb") as f:
        b = f.read().replace(b"\r\n", b"\n")
    try:
        return b.decode("utf-8")
    except UnicodeDecodeError:
        return b.decode("latin-1")


def escribir(nombre, t):
    with open(os.path.join(RAIZ, "terceros", "p533", nombre), "w", encoding="utf-8", newline="\n") as f:
        f.write(t)


def sin_dll(t):
    """Saca los bloques que cargan P372 como biblioteca, y llama a sus funciones directamente."""
    t = re.sub(r"[ \t]*#ifdef _WIN32\n(?:(?!#endif).)*?LoadLibrary.*?#endif[^\n]*\n", "", t, flags=re.S)
    t = re.sub(r"\bdll(P372Version|P372CompileTime|Noise|InitializeNoise)\b", r"\1", t)
    assert "dlopen" not in t and "dlsym" not in t
    return t


def cabecera(t):
    """DLLEXPORT vale para cualquier sistema, y no hace falta nada de Windows."""
    t = re.sub(r"#ifdef _WIN32\s*\n(?:(?!#endif).)*?\n\s*#endif[^\n]*\n", "", t, flags=re.S)
    t = re.sub(r"#(?:ifdef __linux__|ifdef __APPLE__)\s*\n\s*#define DLLEXPORT\s*\n\s*#endif[^\n]*\n", "", t)
    return re.sub(r"(#define (?:P533_H|NOISE_H)\n)", r"\1\n#define DLLEXPORT\n", t, count=1)


def secciones(ruta):
    s, k = {}, None
    for l in leer(ruta).split("\n"):
        m = re.match(r"\s*([a-z][a-z0-9]*)\(([\d,]+)\)\s*$", l)
        if m:
            k = m.group(1)
            s[k] = []
        elif k:
            s[k] += [float(x) for x in l.replace("\x1a", "").split()]
    return s


def coeficientes(datos):
    out = bytearray(b"IONOP533")
    for mes in range(1, 13):
        s = secciones(os.path.join(datos, "COEFF%02dW.txt" % mes))
        for nombre, n in SECCIONES:
            assert len(s[nombre]) == n, (mes, nombre, len(s[nombre]))
            out += struct.pack("<%df" % n, *s[nombre])
    # Los deciles de foF2 (P.1239-3): [decil][estación][manchas][latitud de 90 a 0][hora]
    filas = leer(os.path.join(datos, "P1239-3 Decile Factors.txt")).split("\n")[2:]
    v = []
    for tabla in range(18):
        for l in filas[tabla * 23 + 4:tabla * 23 + 23]:
            c = l.split()
            assert len(c) == 25, l
            v += [float(x) for x in c[1:]]
    assert len(v) == 18 * 19 * 24
    out += struct.pack("<%df" % len(v), *v)
    os.makedirs(os.path.join(RAIZ, "data", "propagacion"), exist_ok=True)
    with open(os.path.join(RAIZ, "data", "propagacion", "coef.bin"), "wb") as f:
        f.write(out)
    print("coef.bin: %d bytes" % len(out))


def principal(origen):
    a = os.path.join(origen, "P533", "Src", "P533")
    b = os.path.join(origen, "P372", "Src", "P372")
    for n in P533:
        escribir(n + ".c", sin_dll(leer(os.path.join(a, n + ".c"))))
    noise = leer(os.path.join(b, "Noise.c"))
    i = noise.index("int ReadFamDud(")
    j = noise.index("\n}\n", i) + 3
    escribir("Noise.c", noise[:i] + noise[j:])
    escribir("InitializeNoise.c", leer(os.path.join(b, "InitializeNoise.c")))
    escribir("P533.h", cabecera(leer(os.path.join(a, "P533.h"))))
    escribir("Noise.h", cabecera(leer(os.path.join(b, "Noise.h"))))
    coeficientes(os.path.join(origen, "ITURHFProp", "Data"))


if __name__ == "__main__":
    principal(sys.argv[1])
