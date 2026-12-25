#!/usr/bin/env python3
"""Calcula con NEC-2 (nec2c) las tablas de core/antena_tabla.h.

Uso: python3 tools/nec/tablas.py > core/antena_tabla.h        (necesita nec2c y numpy; tarda unos minutos)

Todo en el vacío, con conductor perfecto y lambda = 1 m. Cada fila es una relación lambda/diámetro del conductor. Las
medidas están en longitudes de onda y son las que dan reactancia cero en el punto de alimentación.
"""
import math, os, re, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor
import numpy as np

F = 299.792458                      # MHz: lambda = 1 m
RELACION = [100, 200, 500, 1000, 2000, 5000, 10000, 30000, 100000, 1000000]
YAGI = [100, 150, 200, 300, 500, 700, 1000, 1500, 2000]
DIR = tempfile.mkdtemp()


def nec(alambres, alim, patron=False):
    """alambres: [(segmentos, x1,y1,z1, x2,y2,z2, radio)]; alim: (alambre, segmento), desde 1. Devuelve Z, y la ganancia
    (dBi) adelante (+x) y atrás si se pide."""
    t = ["CM", "CE"]
    for k, w in enumerate(alambres, 1):
        t.append("GW %d %d %s" % (k, w[0], " ".join("%.8f" % v for v in w[1:7])) + " %.9f" % w[7])
    t += ["GE 0", "EK", "FR 0 1 0 0 %.6f 0" % F, "EX 0 %d %d 0 1 0" % alim]
    t.append("RP 0 1 2 1000 90 0 0 180" if patron else "XQ")
    t.append("EN")
    base = tempfile.mktemp(dir=DIR)
    open(base + ".nec", "w").write("\n".join(t) + "\n")
    subprocess.run(["nec2c", "-i", base + ".nec", "-o", base + ".out"], check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    o = open(base + ".out").read()
    os.unlink(base + ".nec"); os.unlink(base + ".out")
    fila = o[o.index("ANTENNA INPUT PARAMETERS"):].split("\n")
    fila = next(x for x in fila if re.match(r"^\s*\d+\s+\d+\s", x)).split()
    z = complex(float(fila[6]), float(fila[7]))
    if not patron:
        return z
    g = [x.split() for x in o[o.index("RADIATION PATTERNS"):].split("\n") if re.match(r"^\s*90\.00\s", x)]
    return z, float(g[0][4]), float(g[1][4])


def segs(largo, r, impar=True, por_onda=60):
    """Unos 60 por onda, sin que un segmento sea más corto que 4 radios (el límite de NEC con el núcleo extendido es 2)."""
    n = max(3, int(min(largo * por_onda, largo / (4 * r))))
    return n | 1 if impar else n


def dipolo(l, r):
    return [(segs(l, r), 0, -l / 2, 0, 0, l / 2, 0, r)], (1, (segs(l, r) + 1) // 2)


def uve(angulo):
    def f(l, r):
        a = math.radians(angulo / 2); h = 0.02 * 1                      # un puente corto en el vértice, donde va la fuente
        x, z = l / 2, 0
        p = (h / 2, 0, 0); b = (l - h) / 2
        q = (h / 2 + b * math.sin(a), 0, -b * math.cos(a))
        n = segs(b, r, False)
        return [(1 if r > .002 else 1, -h / 2, 0, 0, h / 2, 0, 0, r), (n, h / 2, 0, 0, *q, r), (n, -h / 2, 0, 0, -q[0], 0, q[2], r)], (1, 1)
    return f


def plano(caida):
    def f(l, r):
        c = math.radians(caida); n = segs(l, r, False)
        w = [(n, 0, 0, 0, 0, 0, l, r)]
        for k in range(4):
            a = k * math.pi / 2
            w.append((n, 0, 0, 0, l * math.cos(c) * math.cos(a), l * math.cos(c) * math.sin(a), -l * math.sin(c), r))
        return w, (1, 1)
    return f


def lazo(lados):
    def f(p, r):
        n = segs(p / lados, r); w = []
        v = [(p / lados / (2 * math.sin(math.pi / lados)) * math.sin(math.pi / lados * (2 * k + 1)), -p / lados / (2 * math.sin(math.pi / lados)) * math.cos(math.pi / lados * (2 * k + 1))) for k in range(lados)]
        for k in range(lados):                       # el último lado es el de abajo
            a, b = v[k], v[(k + 1) % lados]
            w.append((n, 0, a[0], a[1], 0, b[0], b[1], r))
        return w, (lados, (n + 1) // 2)
    return f


def resonar(f, r, a, b):
    """El largo con X = 0, por bisección y secante. El número de segmentos se deja fijo cerca de la raíz para que no salte."""
    fa = nec(*f(a, r)).imag
    for _ in range(40):
        m = (a + b) / 2
        z = nec(*f(m, r))
        if (z.imag > 0) == (fa > 0):
            a, fa = m, z.imag
        else:
            b = m
        if b - a < 2e-6:
            break
    return m, z.real


def yagi(l, d, r):
    w = [(segs(x, r), p, -x / 2, 0, p, x / 2, 0, r) for x, p in zip(l, d)]
    return w, (2, (segs(l[1], r) + 1) // 2)


def optimizar(l, d, r, mover_d, iters):
    """Ganancia hacia adelante, con al menos 20 dB adelante/atrás, X = 0 y R de 20 ohm o más. Nelder y Mead."""
    n = len(l)

    def costo(v):
        ll = v[:n]; dd = [0] + list(np.cumsum(np.abs(v[n:]))) if mover_d else d
        if min(ll) < .3 or max(ll) > .6:
            return 1e3
        z, g, b = nec(*yagi(ll, dd, r), patron=True)
        return -g + .15 * max(0, 20 - (g - b)) ** 1.5 * .3 + .02 * abs(z.imag) + .05 * max(0, 22 - z.real)
    v0 = np.array(list(l) + (list(np.diff(d)) if mover_d else []))
    s = [v0] + [v0 + e for e in np.diag([.006] * n + [.03] * (len(v0) - n))]
    c = [costo(v) for v in s]
    for _ in range(iters):
        o = np.argsort(c); s = [s[k] for k in o]; c = [c[k] for k in o]
        if c[-1] - c[0] < 1e-6:
            break
        m = np.mean(s[:-1], axis=0); x = m + (m - s[-1]); cx = costo(x)
        if cx < c[0]:
            y = m + 2 * (m - s[-1]); cy = costo(y)
            s[-1], c[-1] = (y, cy) if cy < cx else (x, cx)
        elif cx < c[-2]:
            s[-1], c[-1] = x, cx
        else:
            y = m + .5 * (s[-1] - m); cy = costo(y)
            if cy < c[-1]:
                s[-1], c[-1] = y, cy
            else:
                s = [s[0]] + [(q + s[0]) / 2 for q in s[1:]]; c = [c[0]] + [costo(q) for q in s[1:]]
    v = s[int(np.argmin(c))]
    return list(v[:n]), ([0] + list(np.cumsum(np.abs(v[n:]))) if mover_d else list(d))


def hacer_yagi(l, d):
    """Las posiciones se eligen una vez, con lambda/diámetro = 500; después, para cada grosor, solo los largos."""
    r0 = 1 / 500 / 2
    for _ in range(3):
        l, d = optimizar(l, d, r0, True, 260)
    d = [round(x, 3) for x in d]
    l, d = optimizar(l, d, r0, False, 200)
    med = YAGI.index(500); filas = {}
    for orden in (range(med, -1, -1), range(med, len(YAGI))):
        x = l
        for k in orden:
            for _ in range(2):
                x, _d = optimizar(x, d, 1 / YAGI[k] / 2, False, 200)
            z, g, b = nec(*yagi(x, d, 1 / YAGI[k] / 2), patron=True)
            filas[k] = (YAGI[k], x, z.real, g, g - b)
            print(YAGI[k], [round(q, 4) for q in x], z, g, g - b, file=sys.stderr)
    return d, [filas[k] for k in sorted(filas)]


def main():
    FORMAS = [("DIPOLO", dipolo, .44, .5), ("UVE_120", uve(120), .44, .52), ("UVE_90", uve(90), .44, .52), ("PLANO_0", plano(0), .2, .26), ("PLANO_45", plano(45), .2, .26),
              ("CUADRO", lazo(4), 1.0, 1.35), ("DELTA", lazo(3), 1.0, 1.35)]
    print("/* Generado por tools/nec/tablas.py con NEC-2 (nec2c). No se corrige a mano.\n * En el vacío, conductor perfecto. Medidas en longitudes de onda. */")
    print("#define N_RELACION %d\nstatic const double RELACION[N_RELACION] = { %s };" % (len(RELACION), ", ".join(map(str, RELACION))))
    print("/* { largo total, resistencia en ohm } */")
    with ThreadPoolExecutor(2) as ex:
        for n, f, a, b in FORMAS:
            v = list(ex.map(lambda q: resonar(f, 1 / q / 2, a, b), RELACION))
            print(n, v, file=sys.stderr)
            print("static const double %s[N_RELACION][2] = { %s };" % (n, ", ".join("{ %.5f, %.1f }" % x for x in v)))
    print("#define N_YAGI %d\nstatic const double RELACION_YAGI[N_YAGI] = { %s };" % (len(YAGI), ", ".join(map(str, YAGI))))
    for l, d in (([.495, .475, .45], [0, .2, .4]), ([.495, .475, .45, .445, .435], [0, .18, .35, .6, .85])):
        d, filas = hacer_yagi(l, d)
        n = len(d)
        print("static const double YAGI%d_LUGAR[%d] = { %s };" % (n, n, ", ".join("%.3f" % x for x in d)))
        print("/* { largo de cada elemento desde el reflector, resistencia, ganancia en dBi, relación adelante/atrás en dB } */")
        print("static const double YAGI%d[N_YAGI][%d] = {" % (n, n + 3))
        for q, x, rr, g, fb in filas:
            print("    { %s, %.1f, %.2f, %.1f }," % (", ".join("%.5f" % y for y in x), rr, g, fb))
        print("};")


if __name__ == "__main__":
    main()
