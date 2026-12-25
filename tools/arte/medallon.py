#!/usr/bin/env python3
"""El medallón de Ionosphera: la onda que rebota en la ionosfera y una tormenta solar.

    medallon.py RUTA/uranographia/tools      escribe art/splash/ionosphera.svg

Usa splash_art.py, el estilo común de la familia, que está en Uranographia.
"""
import math, os, random, sys
AQUI = os.path.dirname(os.path.abspath(__file__))
_args = sys.argv; sys.argv = [_args[0], '.', os.path.join(AQUI, '..', '..', 'art', 'splash')]
sys.path.insert(0, _args[1])
import splash_art as sa
from splash_art import C, RI, GOLD, GOLD2, CREAM, NIGHT, D, polyline, star_shape, save, soft_star
AZUL = '#8fa6d6'

DEFS = f'''<radialGradient id="sol" cx="50%" cy="50%" r="50%"><stop offset="0" stop-color="#fbf0cc"/>
<stop offset="0.7" stop-color="#ecca78"/><stop offset="1" stop-color="#c0903c"/></radialGradient>
<linearGradient id="tierra" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#f1e6c8"/>
<stop offset="0.35" stop-color="#d9b96e"/><stop offset="1" stop-color="#8a6a30"/></linearGradient>'''


def estrellas(n, semilla, evitar):
    rnd, s = random.Random(semilla), []
    while len(s) < n:
        x, y = rnd.uniform(40, 296), rnd.uniform(40, 200)
        if math.hypot(x - C, y - C) < RI - 6 and not evitar(x, y):
            s.append(f'<circle cx="{x:.1f}" cy="{y:.1f}" r="{rnd.uniform(0.5, 1.2):.2f}" fill="{CREAM}" opacity="0.8"/>')
    return '\n'.join(s)


class Globo:
    """La Tierra como un arco: ang en grados desde la vertical, alt en px sobre el suelo."""
    def __init__(s, r, ytop): s.r, s.cy = r, ytop + r
    def p(s, ang, alt=0):
        a = ang * D
        return C + (s.r + alt) * math.sin(a), s.cy - (s.r + alt) * math.cos(a)
    def arco(s, alt, col, w, dash=None, opacity=1.0, lim=80):
        return polyline([s.p(a / 2, alt) for a in range(-2 * lim, 2 * lim + 1)], col, w, dash=dash, opacity=opacity)
    def suelo(s):
        o = [f'<circle cx="{C}" cy="{s.cy}" r="{s.r}" fill="url(#tierra)" stroke="{GOLD}" stroke-width="1.6"/>']
        for m in range(-60, 61, 12):          # meridianos y paralelos de grabado
            o.append(polyline([(C + s.r * math.sin(m * D) * math.cos(t * D), s.cy - s.r * math.sin(t * D)) for t in range(0, 91, 3)],
                              '#7a5420', 0.7, opacity=0.55))
        for t in range(10, 90, 10):
            y = s.cy - s.r * math.sin(t * D); w = s.r * math.cos(t * D)
            o.append(polyline([(C + w * math.sin(k * D), y + 6 * math.cos(k * D)) for k in range(-90, 91, 5)], '#7a5420', 0.7, opacity=0.55))
        return '\n'.join(o)


def torre(g, ang, h, b, esc=1.0, col=CREAM):
    """Mástil de celosía sobre el globo, con la punta donde nacen las ondas."""
    def q(u, v):                               # u: a lo ancho; v: altura 0..1
        x, y = g.p(ang, v * h); a = ang * D
        return x + u * math.cos(a), y + u * math.sin(a)
    n, o = 6, []
    an = lambda v: b * (1 - v) + 0.9 * esc
    for s in (-1, 1): o.append(polyline([q(s * an(k / n), k / n) for k in range(n + 1)], col, 1.9 * esc))
    for k in range(n):
        v0, v1 = k / n, (k + 1) / n
        o.append(polyline([q(-an(v0), v0), q(an(v1), v1)], col, 1.0 * esc)); o.append(polyline([q(an(v0), v0), q(-an(v1), v1)], col, 1.0 * esc))
    x, y = q(0, 1); o.append(polyline([(x, y), g.p(ang, h * 1.13)], col, 1.9 * esc))
    x, y = g.p(ang, h * 1.13); o.append(f'<circle cx="{x:.1f}" cy="{y:.1f}" r="{2.8*esc}" fill="{CREAM}"/>')
    return '\n'.join(o), (x, y)


def sol_activo(x, y, r, dir_cme=40):
    """El Sol con un grupo de manchas, una protuberancia y una eyección de masa coronal (dir_cme: grados, hacia abajo)."""
    P = lambda a, d: (x + d * math.cos(a * D), y + d * math.sin(a * D))
    ROJO, CLARO = '#e8743a', '#f3b26a'
    o = []
    for k in range(24):                            # rayos, salvo donde hay actividad
        a = k * 15
        if abs((a - dir_cme + 180) % 360 - 180) < 38 or a in (195, 210): continue
        l = 9 if k % 2 == 0 else 5
        o.append(polyline([P(a, r + 5), P(a, r + 5 + l)], GOLD, 1.3))
    ca, sa_ = math.cos(dir_cme * D), math.sin(dir_cme * D)
    def lazo(L, W, p):                             # una gota con la punta en el Sol
        q = []
        for t in range(0, 361, 6):
            u = r * 0.72 + L * (1 - math.cos(t * D)) / 2; v = W * math.sin(t * D) * abs(math.sin(t * D / 2)) ** p
            q.append((x + u * ca - v * sa_, y + u * sa_ + v * ca))
        return q
    def relleno(q, color, opacidad):
        return '<path d="M' + ' L'.join(f'{a:.1f},{b:.1f}' for a, b in q) + f' Z" fill="{color}" opacity="{opacidad}"/>'
    # Las tres partes de una eyección en un coronógrafo: el frente brillante, la cavidad oscura y el núcleo.
    frente, nucleo = lazo(62, 31, .45), lazo(36, 10, .8)
    o += [relleno(frente, CLARO, .16), polyline(frente, CLARO, 4.2, opacity=.45), polyline(frente, CLARO, 1.8)]
    o.append(relleno(lazo(52, 22, .45), '#0e1628', .95))
    o += [relleno(nucleo, ROJO, .85), polyline(nucleo, ROJO, 1.6)]
    for h, w in ((12, 11), (7, 6)):                # la protuberancia: arcos sobre el borde
        o.append(polyline([P(202 + w * math.cos(t * D), r - 1 + h * math.sin(t * D)) for t in range(0, 181, 10)], ROJO, 1.8))
    o.append(f'<circle cx="{x}" cy="{y}" r="{r}" fill="url(#sol)" stroke="{GOLD}" stroke-width="1.2"/>')
    for dx, dy, m in ((4.5, 7.5, 2.6), (9.6, 5.2, 1.5), (0.2, 9.6, 1.1)):
        o.append(f'<ellipse cx="{x+dx}" cy="{y+dy}" rx="{m*1.5}" ry="{m*1.15}" fill="#b9772f" opacity="0.8"/>')
        o.append(f'<ellipse cx="{x+dx}" cy="{y+dy}" rx="{m*.75}" ry="{m*.58}" fill="#3a2410"/>')
    return '\n'.join(o)


def medallon():
    g = Globo(300, 232); H = 70                    # la capa, baja y fina
    o = [estrellas(30, 4, lambda x, y: math.hypot(x - 150, y - 86) < 48 or math.hypot(x - 192, y - 120) < 44 or y > 146)]
    o.append(sol_activo(150, 86, 24))
    o.append(polyline([g.p(a / 2, H + 1) for a in range(-80, 81)], AZUL, 6, opacity=0.22))
    o.append(g.arco(H + 1, AZUL, 2.0))
    o.append(g.suelo())
    # La onda viaja recta y rebota: antena, ionosfera, suelo, ionosfera, antena (una W invertida).
    ht = 21; A, h0 = 18.0, ht * 1.13
    B = A * (H + 1) / (2 * (H + 1) - h0)          # rebote con el ángulo de salida igual al de llegada
    pts = [g.p(-A, h0), g.p(-B, H + 1), g.p(0, 1), g.p(B, H + 1), g.p(A, h0)]
    o.append(polyline(pts, GOLD, 7, opacity=0.20))
    o.append(polyline(pts, GOLD, 2.8))
    for x, y in pts[1:4]:                          # donde rebota
        o.append(f'<circle cx="{x:.1f}" cy="{y:.1f}" r="7" fill="{GOLD}" opacity="0.28"/>')
        o.append(f'<circle cx="{x:.1f}" cy="{y:.1f}" r="3.2" fill="{CREAM}"/>')
    for s in (-1, 1): o.append(torre(g, s * A, ht, 5.6, 1.0)[0])
    save('ionosphera', '\n'.join(o), DEFS)


medallon()
