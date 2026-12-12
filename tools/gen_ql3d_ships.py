#!/usr/bin/env python3
"""Genera src/ships_ql3d.c: los modelos de ql3d (caras rellenas) de las 32 naves de Elite y la paleta.

- Naves que estan en la demo de ql3d (QL_GamesAPI/ql3d/examples/ships.h): se usan su geometria y sus colores. Como la demo usa
  otros ejes y otra escala, cada modelo se ajusta a su plano de Elite (src/shipdata.c): de las 48 combinaciones de ejes y signos se
  queda la que mejor encaja la caja envolvente (minimos y maximos por eje) con un factor de escala por minimos cuadrados. Si la
  transformacion es un espejo (determinante -1) se invierte el orden de los vertices de cada cara (siguen mirando hacia fuera).
- Las demas (capsula, placa, contenedor, rocas, Anaconda, ermitano, Thargon, Constrictor, Dodo): desde el plano de Elite. Cada cara
  es el poligono convexo de los vertices de sus aristas (ordenados por angulo en el plano de la cara, girando hacia fuera segun la
  normal del plano); las aristas con las dos caras iguales (marcas) van como lineas dependientes de su cara. Colores de la paleta de
  la demo, con un tono por familia (metal, roca, Thargoide) y el tramado segun la orientacion de la cara (luz fija en el modelo).
- Unidades: las de la vista de ql3d son las de Elite / VIEW_DIV (las posiciones del juego llegan a 49152 y ql3d trabaja en 16 bits).
  El shift de cada modelo deja los vertices en -127..127.
- Convenio de caras de ql3d (tools/qlmodel.py): (p1 - p0) x (p2 - p0) apunta hacia fuera.

Uso: python3 tools/gen_ql3d_ships.py   (lee src/shipdata.c y el submodulo; escribe src/ships_ql3d.c)
"""
import itertools
import math
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, "..")
sys.path.insert(0, os.path.join(ROOT, "QL_GamesAPI", "ql3d", "tools"))
from qlmodel import Model  # noqa: E402

VIEW_DIV = 2

NAMES = ["", "MISSILE", "CORIOLIS", "ESCAPE_POD", "PLATE", "CANISTER", "BOULDER", "ASTEROID", "SPLINTER", "SHUTTLE",
         "TRANSPORTER", "COBRA_MK_3", "PYTHON", "BOA", "ANACONDA", "ROCK_HERMIT", "VIPER", "SIDEWINDER", "MAMBA", "KRAIT",
         "ADDER", "GECKO", "COBRA_MK_1", "WORM", "COBRA_MK_3_P", "ASP_MK_2", "PYTHON_P", "FER_DE_LANCE", "MORAY",
         "THARGOID", "THARGON", "CONSTRICTOR", "DODO"]

# tipo de Elite -> modelo de la demo
DEMO = {1: "ship_missile", 2: "ship_coriolis_space_station", 9: "ship_orbital_shuttle", 10: "ship_transporter",
        11: "ship_cobra_mkiii", 12: "ship_python", 13: "ship_boa", 16: "ship_viper", 17: "ship_sidewinder",
        18: "ship_mamba_mk1", 19: "ship_krait", 20: "ship_adder", 21: "ship_gecko", 22: "ship_cobra_mki", 23: "ship_worm",
        24: "ship_cobra_mkiii", 25: "ship_asp", 26: "ship_python", 27: "ship_fer_de_lance", 28: "ship_moray_starboat",
        29: "ship_thargoid_invasion_ship"}

# familias de color de las naves que salen del plano (colores QL: G=4 R=2 B=1)
FAMILY = {3: "metal", 4: "metal", 5: "metal", 6: "rock", 7: "rock", 8: "rock", 14: "metal", 15: "rock", 30: "alien",
          31: "metal", 32: "metal"}
FAMILY_COLOURS = {"metal": {0, 1, 5, 7}, "rock": {0, 2, 6}, "alien": {0, 4, 5}}
LINE_COLOUR = {"metal": 2, "rock": 0, "alien": 7}
LIGHT = (0.35, 0.75, -0.55)


def c_bytes(text, name):
    m = re.search(r"%s\s*\[[^\]]*\]\s*=\s*\{(.*?)\};" % re.escape(name), text, re.S)
    if not m:
        raise SystemExit("no encuentro %s" % name)
    body = re.sub(r"/\*.*?\*/", "", m.group(1), flags=re.S)
    return [int(t, 0) for t in re.findall(r"0x[0-9A-Fa-f]+|\d+", body)]


# ---------------------------------------------------------------- planos de Elite
def blueprints():
    t = open(os.path.join(ROOT, "src", "shipdata.c")).read()
    blob = c_bytes(t, "ship_blob")
    off = c_bytes(t, "ship_off")
    bps = {}
    for typ in range(1, 33):
        b = off[typ]
        h = blob[b:b + 20]

        def rel(lo, hi):
            v = (hi << 8) | lo
            if v >= 32768:
                v -= 65536
            return b + v
        nv = h[8] // 6
        verts = []
        for i in range(nv):
            p = b + 20 + 6 * i
            x, y, z, s = blob[p], blob[p + 1], blob[p + 2], blob[p + 3]
            verts.append((-x if s & 0x80 else x, -y if s & 0x40 else y, -z if s & 0x20 else z))
        ep = rel(h[3], h[16])
        edges = []
        for i in range(h[9]):
            p = ep + 4 * i
            fc = blob[p + 1]
            edges.append((fc & 15, fc >> 4, blob[p + 2] // 4, blob[p + 3] // 4))
        fp = rel(h[4], h[17])
        faces = []
        for i in range(h[12] // 4):
            p = fp + 4 * i
            s = blob[p]
            n = (blob[p + 1], blob[p + 2], blob[p + 3])
            faces.append((-n[0] if s & 0x80 else n[0], -n[1] if s & 0x40 else n[1], -n[2] if s & 0x20 else n[2]))
        bps[typ] = (verts, edges, faces)
    return bps


# ---------------------------------------------------------------- demo de ql3d
def demo_models():
    t = open(os.path.join(ROOT, "QL_GamesAPI", "ql3d", "examples", "ships.h")).read()
    models = {}
    for m in re.finditer(r"const unsigned char (ship_\w+)\[\d+\]", t):
        name = m.group(1)
        d = c_bytes(t, name)
        nv, shift = d[0], d[1]
        sc = 1 << shift
        verts = []
        for i in range(nv):
            v = d[6 + 3 * i:9 + 3 * i]
            verts.append(tuple((c - 256 if c > 127 else c) * sc for c in v))
        faces = []
        p = 6 + 3 * nv
        while d[p] != 0:
            fl = d[p]
            n = fl & 15
            col = d[p + 1]
            p += 2
            alt = None
            if fl & 0x40:
                alt = d[p]
                p += 1
            faces.append((list(d[p:p + n]), col, bool(fl & 0x10), bool(fl & 0x20), alt))
            p += n
        models[name] = (verts, faces)
    pat = re.search(r"ship_pat\[40\]\[2\]\s*=\s*\{(.*?)\};", t, re.S).group(1)
    words = [int(w, 16) for w in re.findall(r"0x[0-9a-fA-F]+", pat)]
    return models, [(words[2 * i], words[2 * i + 1]) for i in range(40)]


def pattern_colours(even, odd):
    out = []
    for w in (even, odd):
        hi, lo = w >> 8, w & 255
        for p in range(4):
            g = (hi >> (7 - 2 * p)) & 1
            r = (lo >> (7 - 2 * p)) & 1
            bl = (lo >> (6 - 2 * p)) & 1
            out.append(4 * g + 2 * r + bl)
    return out


def lum(c):
    return 0.55 * ((c >> 2) & 1) + 0.3 * ((c >> 1) & 1) + 0.15 * (c & 1)


# ---------------------------------------------------------------- ajuste demo -> Elite
def det3(m):
    return (m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) - m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0]) +
            m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]))


def chamfer(a, b):
    def one(p, q):
        return sum(min(sum((x - y) ** 2 for x, y in zip(u, v)) for v in q) ** 0.5 for u in p) / len(p)
    return one(a, b) + one(b, a)


def fit(demo_v, elite_v):
    """escala por minimos cuadrados sobre la caja envolvente y, de las 48 transformaciones, la de menor distancia de chamfer
    (la caja sola no distingue el morro de la cola en las naves simetricas)"""
    emin = [min(v[i] for v in elite_v) for i in range(3)]
    emax = [max(v[i] for v in elite_v) for i in range(3)]
    best = None
    cands = []
    for perm in itertools.permutations(range(3)):
        for sg in itertools.product((1, -1), repeat=3):
            dv = [tuple(sg[i] * v[perm[i]] for i in range(3)) for v in demo_v]
            dmin = [min(v[i] for v in dv) for i in range(3)]
            dmax = [max(v[i] for v in dv) for i in range(3)]
            a = dmin + dmax
            e = emin + emax
            s = sum(x * y for x, y in zip(a, e)) / max(1e-9, sum(x * x for x in a))
            if s <= 0:
                continue
            box = sum((y - s * x) ** 2 for x, y in zip(a, e))
            m = [[0] * 3 for _ in range(3)]
            for i in range(3):
                m[i][perm[i]] = sg[i]
            cands.append((box, s, perm, sg, det3(m), dv))
    lim = min(c[0] for c in cands) * 1.5 + 50                       # solo las que encajan la caja casi tan bien como la mejor
    for box, s, perm, sg, det, dv in cands:
        if box > lim:
            continue
        err = chamfer([tuple(s * c for c in v) for v in dv], elite_v)
        if best is None or err < best[0]:
            best = (err, s, perm, sg, det)
    return best


def choose_shift(vs):
    r = max(abs(c) for v in vs for c in v)
    s = 0
    while r / (1 << s) > 127:
        s += 1
    return s


def quant(vs, s):
    return [tuple(int(round(c / (1 << s))) for c in v) for v in vs]


def build_demo(typ, demo, elite_v):
    dv, faces = demo
    err, s, perm, sg, det = fit(dv, elite_v)
    # con los ejes ya elegidos, cada eje se escala y se desplaza para que la caja del modelo sea exactamente la del plano de Elite:
    # el origen de los planos no es el centro de la caja (p. ej. la Viper va de z -24 a 72) y sin desplazar las naves se veian
    # corridas respecto a donde el juego las tiene (laser, HITCH, nube de la explosion, punto lejano). Afin: las caras siguen planas
    # y convexas y, con escalas positivas, la orientacion no cambia
    av = [tuple(sg[i] * v[perm[i]] for i in range(3)) for v in dv]
    sc, tr = [], []
    for i in range(3):
        dmin, dmax = min(v[i] for v in av), max(v[i] for v in av)
        emin, emax = min(v[i] for v in elite_v), max(v[i] for v in elite_v)
        k = (emax - emin) / (dmax - dmin) if dmax > dmin else s
        sc.append(k)
        tr.append((emin + emax) / 2 - k * (dmin + dmax) / 2)
    vs = [tuple((sc[i] * v[i] + tr[i]) / VIEW_DIV for i in range(3)) for v in av]
    sh = choose_shift(vs)
    m = Model(shift=sh)
    for v in quant(vs, sh):
        m.vert(*v)
    for idx, col, two, dep, alt in faces:
        if det < 0 and len(idx) >= 3:
            idx = idx[::-1]
        m.face(idx, col, two_sided=two, dependent=dep, alt=alt)
    return m, "demo, ejes %s signos %s escala %.2f %.2f %.2f, desplazamiento %.0f %.0f %.0f" % ((perm, sg) + tuple(sc) + tuple(tr))


def build_bp(typ, bp, ramp):
    verts, edges, normals = bp
    fam = FAMILY[typ]
    vs = [tuple(c / VIEW_DIV for c in v) for v in verts]
    sh = choose_shift(vs)
    q = quant(vs, sh)
    m = Model(shift=sh)
    for v in q:
        m.vert(*v)
    nf = len(normals)
    cen = [sum(v[k] for v in verts) / len(verts) for k in range(3)]
    polys = []
    for f in range(nf):
        own = [e for e in edges if f in (e[0], e[1]) and e[0] != e[1]]
        if len({e[2] for e in own} | {e[3] for e in own}) < 3:
            own = [e for e in edges if f in (e[0], e[1]) or e[0] == 15]   # placa: aristas de "cualquier cara" (15)
        ids = sorted({e[2] for e in own} | {e[3] for e in own})
        if len(ids) < 3:
            continue
        nx, ny, nz = normals[f]
        if (nx, ny, nz) == (0, 0, 0):                               # sin normal (placa): la de los tres primeros vertices
            p0, p1, p2 = (verts[i] for i in ids[:3])
            a1 = [p1[k] - p0[k] for k in range(3)]
            b1 = [p2[k] - p0[k] for k in range(3)]
            nx, ny, nz = (a1[1] * b1[2] - a1[2] * b1[1], a1[2] * b1[0] - a1[0] * b1[2], a1[0] * b1[1] - a1[1] * b1[0])
        ln = math.sqrt(nx * nx + ny * ny + nz * nz) or 1.0
        n = (nx / ln, ny / ln, nz / ln)
        c = [sum(verts[i][k] for i in ids) / len(ids) for k in range(3)]
        a = (1.0, 0.0, 0.0) if abs(n[0]) < 0.9 else (0.0, 1.0, 0.0)
        u = (n[1] * a[2] - n[2] * a[1], n[2] * a[0] - n[0] * a[2], n[0] * a[1] - n[1] * a[0])
        w = (n[1] * u[2] - n[2] * u[1], n[2] * u[0] - n[0] * u[2], n[0] * u[1] - n[1] * u[0])

        def ang(i):
            d = [verts[i][k] - c[k] for k in range(3)]
            return math.atan2(sum(d[k] * w[k] for k in range(3)), sum(d[k] * u[k] for k in range(3)))
        ids.sort(key=ang)
        p = [q[i] for i in ids[:3]]
        aa = [p[1][k] - p[0][k] for k in range(3)]
        bb = [p[2][k] - p[0][k] for k in range(3)]
        cr = (aa[1] * bb[2] - aa[2] * bb[1], aa[2] * bb[0] - aa[0] * bb[2], aa[0] * bb[1] - aa[1] * bb[0])
        out = [c[k] - cen[k] for k in range(3)]                    # convexas: hacia fuera = del centro del modelo a la cara
        if sum(out[k] * out[k] for k in range(3)) < 1e-6:
            out = n                                                 # cara que pasa por el centro (placa): la normal del plano
        if sum(cr[k] * out[k] for k in range(3)) < 0:
            ids.reverse()
        bright = sum(n[k] * LIGHT[k] for k in range(3)) / math.sqrt(sum(x * x for x in LIGHT))
        col = ramp[fam][min(len(ramp[fam]) - 1, max(0, int((bright + 1) / 2 * len(ramp[fam]))))]
        polys.append((f, ids, col))
    two = len(polys) < 4                                   # placas y similares: sin volumen
    for f, ids, col in polys:
        m.face(ids[:15], col, two_sided=two)
        for e in edges:                                    # marcas de la cara: lineas que dependen de ella
            if e[0] == e[1] == f and len(polys) >= 4:
                m.face([e[2], e[3]], LINE_COLOUR[fam], dependent=True)
    return m, "plano de Elite, %d caras" % len(polys)


def main():
    out = os.path.join(ROOT, "src", "ships_ql3d.c")
    bps = blueprints()
    demos, pal = demo_models()
    ramp = {}
    for fam, allowed in FAMILY_COLOURS.items():
        cands = []
        for i, (e, o) in enumerate(pal):
            cs = pattern_colours(e, o)
            if set(cs) <= allowed and any(cs):
                cands.append((sum(lum(c) for c in cs) / len(cs), i))
        cands.sort()
        ramp[fam] = [i for _, i in cands]
    L = ["/* GENERADO por tools/gen_ql3d_ships.py (src/shipdata.c y QL_GamesAPI/ql3d/examples/ships.h). No editar. */",
         '#include "ships_ql3d.h"', ""]
    names = []
    for typ in range(1, 33):
        if typ in DEMO:
            m, how = build_demo(typ, demos[DEMO[typ]], bps[typ][0])
        else:
            m, how = build_bp(typ, bps[typ], ramp)
        bad = m.check_outward()
        cname = "q3_" + NAMES[typ].lower()
        L.append("/* %d %s: %s; %d vertices, %d caras, shift %d%s */" %
                 (typ, NAMES[typ], how, len(m.v), len(m.f), m.shift, (", caras hacia dentro: %s" % bad) if bad else ""))
        L.append(m.to_c(cname).replace("const unsigned char", "static const unsigned char"))
        names.append(cname)
        print("%2d %-13s %-60s v=%2d f=%2d shift=%d radio=%d%s" % (typ, NAMES[typ], how, len(m.v), len(m.f), m.shift,
                                                                  m.radius(), "  DENTRO %s" % bad if bad else ""))
    L.append("const unsigned char *const ship_q3[33] = { 0,")
    for n in names:
        L.append("    %s," % n)
    L.append("};")
    L.append("")
    L.append("/* paleta de la demo de ql3d: 40 colores, (palabra par, palabra impar) */")
    L.append("const unsigned short ship_q3_pat[40][2] = {")
    for e, o in pal:
        L.append("    { 0x%04x, 0x%04x }," % (e, o))
    L.append("};")
    open(out, "w").write("\n".join(L) + "\n")
    print("escrito", out, "rampas:", ramp)


if __name__ == "__main__":
    main()
