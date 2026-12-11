#!/usr/bin/env python3
"""Compara src/ql_arcs.asm (con src/ql_line.asm, ejecutados con tools/m68k_mini.py) con arcs.c (tests/arcs_dump): secuencias de
fotogramas de meridianos (tipo 128) y crater (130) con orientaciones al azar que giran, centros que se mueven (tambien fuera de la
vista: recorte), radios que cambian (cambia el numero de segmentos), cambios de color, borrados, en modo 8 y en modo 4. Tras cada
fotograma: el estado (arcs_state) y la pantalla, byte a byte.
Uso: python3 tools/test_arcsasm.py [secuencias] [semilla]"""
import math, os, random, re, subprocess, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import m68k_mini

root = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
n = int(sys.argv[1]) if len(sys.argv) > 1 else 60
rnd = random.Random(int(sys.argv[2]) if len(sys.argv) > 2 else 5)
SCR, BLK, INWK, SNE, ATT, STATE, STACK, M4 = 0x20000, 0x1C000, 0x1C100, 0x1C200, 0x1C240, 0x1C300, 0x1F000, 0x1C080
AS_SIZE = 8 + 12 * 33
src_a = open(os.path.join(root, 'src', 'ql_arcs.asm')).read()
src_l = open(os.path.join(root, 'src', 'ql_line.asm')).read()
lab = lambda s: set(re.findall(r'^([A-Za-z_][A-Za-z0-9_]*):', s, re.M))
dup = lab(src_a) & lab(src_l)
assert not dup, 'etiquetas repetidas: %s' % dup
sne = [int(x, 16) for x in re.findall(r'0x([0-9A-Fa-f]{2})', open(os.path.join(root, 'src', 'sne_table.h')).read())][:32]
att = [int(x) for x in re.search(r'arcs_attab\[33\] = \{([^}]*)\}', open(os.path.join(root, 'src', 'arcs.c')).read()).group(1).split(',')]
exe = os.path.join(root, 'tests', 'arcs_dump')
tmp = os.path.join(root, 'tests', 'tmp', 'arcsasm_cases.txt')
os.makedirs(os.path.dirname(tmp), exist_ok=True)

def sm16(v):
    m = min(abs(int(round(v))), 32767)
    return [m & 255, (m >> 8) | (0x80 if v < 0 else 0)]

def rot(v, ax, ang):
    c, s = math.cos(ang), math.sin(ang); x, y, z = v
    if ax == 0: return [x, y * c - z * s, y * s + z * c]
    if ax == 1: return [x * c + z * s, y, -x * s + z * c]
    return [x * c - y * s, x * s + y * c, z]

def basis():
    b = [[0, 0, 1], [0, 1, 0], [1, 0, 0]]
    for _ in range(3):
        ax, ang = rnd.randrange(3), rnd.uniform(0, 2 * math.pi)
        b = [rot(v, ax, ang) for v in b]
    return b

def inwk(b):
    w = [rnd.randrange(256) for _ in range(9)]
    for v in b:
        for x in v: w += sm16(x * 24576 * rnd.uniform(0.995, 1.0))
    w += [rnd.randrange(256) for _ in range(37 - len(w))]
    return w

seqs = []
for s in range(n):
    m4 = int(rnd.randrange(4) == 0)
    typ = rnd.choice((128, 128, 130))
    b = basis()
    k = rnd.choice((rnd.randint(1, 40), rnd.randint(30, 140), rnd.randint(100, 255)))
    cx = rnd.choice((128 + rnd.randint(-30, 30), rnd.randint(-150, 400)))
    cy = rnd.choice((80 + rnd.randint(-20, 20), rnd.randint(-150, 300)))
    col = rnd.randint(1, 7)
    frames = []
    for f in range(rnd.randint(2, 4)):
        kind = rnd.randrange(6)
        if f and kind == 0: frames.append(('e',)); continue
        if f:
            if kind == 1: b = [rot(v, rnd.randrange(3), rnd.uniform(-0.15, 0.15)) for v in b]
            elif kind == 2: cx += rnd.randint(-3, 3); cy += rnd.randint(-3, 3)
            elif kind == 3: k = max(1, min(255, k + rnd.randint(-3, 3)))
            elif kind == 4: col = rnd.randint(1, 7)
        zk1 = int(rnd.randrange(12) == 0)
        frames.append(('f', typ, cx, cy, k, (6 * k + 2) // 5, zk1, col, inwk(b)))
    seqs.append((m4, frames))

with open(tmp, 'w') as fo:
    for m4, frames in seqs:
        fo.write('r %d\n' % m4)
        for fr in frames:
            if fr[0] == 'e': fo.write('e\n')
            else: fo.write('f %d %d %d %d %d %d %d %s\n' % (fr[1:8] + (bytes(fr[8]).hex(),)))
out = subprocess.run([exe, tmp], capture_output=True, text=True, check=True).stdout.strip('\n').split('\n')

def parse(line):
    a, b = line.split('|')
    scr = {}
    for t in b.split():
        i, x = t.split(':'); scr[int(i)] = int(x)
    return list(map(int, a.split())), scr

bad = total = steps = 0
oi = 0
for si, (m4, frames) in enumerate(seqs):
    cpu = m68k_mini.CPU(src_a + '\n' + src_l)
    cpu.syms.update({'_gfx_m4': M4})
    cpu.mem[M4] = m4
    cpu.mem[SNE:SNE + 32] = bytes(sne); cpu.mem[ATT:ATT + 33] = bytes(att)
    for fr in frames:
        if fr[0] == 'f':
            _, typ, cx, cy, k, kv, zk1, col, w = fr
            cpu.mem[INWK:INWK + 37] = bytes(w)
            for i, v in enumerate((typ, cx, cy, k, kv, zk1, INWK, SNE, STATE, ATT)): cpu.wr(BLK + 4 * i, 4, v & 0xFFFFFFFF)
            cpu.a[7] = STACK; cpu.a[7] -= 4; cpu.wr(cpu.a[7], 4, BLK)
            steps += cpu.run('_ql_arcs_prep', max_steps=20000000)
        else:
            cpu.wr(STATE + 6, 2, 0); cpu.wr(STATE + 8, 2, 0); cpu.wr(STATE + 10, 2, 0)
            col = cpu.rd(STATE + 12, 2)
        for i, v in enumerate((STATE, col, SCR)): cpu.wr(BLK + 0x40 + 4 * i, 4, v & 0xFFFFFFFF)
        cpu.a[7] = STACK; cpu.a[7] -= 4; cpu.wr(cpu.a[7], 4, BLK + 0x40)
        steps += cpu.run('_ql_arcs_commit', max_steps=50000000)
        st = [cpu.rd(STATE + 2 * i, 2) for i in range(AS_SIZE)]
        st = [v - 0x10000 if v & 0x8000 else v for v in st]
        scr = {j: cpu.mem[SCR + j] for j in range(32768) if cpu.mem[SCR + j]}
        cst, cscr = parse(out[oi]); oi += 1
        total += 1
        if st != cst or scr != cscr:
            bad += 1
            if bad <= 5:
                print('FALLO secuencia %d (m4 %d) fotograma %s' % (si, m4, fr[:8]))
                if st != cst: print('  estado C %s\n  asm     %s' % (cst[:8], st[:8]), [i for i in range(AS_SIZE) if st[i] != cst[i]][:10])
                if scr != cscr: print('  pantalla distinta (%d / %d bytes)' % (len(cscr), len(scr)))
print('%d secuencias, %d fotogramas, %d fallos (%d instrucciones)' % (n, total, bad, steps))
