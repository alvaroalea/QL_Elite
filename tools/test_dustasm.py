#!/usr/bin/env python3
"""Compara src/ql_dust.asm (ejecutado con tools/m68k_mini.py) con dust_step_c (stars.c, tests/test_starsnew dump): mismo estado de las
particulas, misma semilla y mismos bytes de pantalla tras cada paso. Casos al azar en las cuatro vistas (giros, velocidades, modo 8/4,
vista nativa, yoff, particulas junto a los bordes y dibujadas fuera de la pantalla), encadenando 4 pasos por caso.
Uso: python3 tools/test_dustasm.py [n]"""
import os, random, subprocess, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import m68k_mini

root = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
n = int(sys.argv[1]) if len(sys.argv) > 1 else 300
NOST, STEPS = 12, 4
SCR, BLK, PART, SEED, STACK = 0x20000, 0x1D000, 0x1D100, 0x1D200, 0x1F000
src = open(os.path.join(root, 'src', 'ql_dust.asm')).read()
exe = os.path.join(root, 'tests', 'test_starsnew')
tmp = os.path.join(root, 'tests', 'tmp', 'dustasm_cases.txt')
os.makedirs(os.path.dirname(tmp), exist_ok=True)
rnd = random.Random(11)

def coord():
    k = rnd.randrange(6)
    if k == 0: return rnd.choice((-1, 1)) * rnd.randrange(13500, 14500)    # junto a los bordes
    if k == 1: return rnd.randrange(-300, 300)                            # junto al centro
    return rnd.randrange(-14000, 14001)

def particle():
    x, y, z = coord(), coord(), rnd.randrange(1024, 32001) if rnd.randrange(4) else rnd.choice((1024, 2048, 2100, 20400, 32640))
    if rnd.randrange(3): sx, sy, zz = rnd.randrange(-3, 259), rnd.randrange(-3, 162), rnd.randrange(1, 257)
    else: sx, sy, zz = 0, 0, 0
    return [x, y, z, sx, sy, zz]

def params():
    native = rnd.randrange(2)
    return [rnd.randrange(4), rnd.choice((NOST, NOST, NOST, 2, 0, 5)), rnd.randrange(64) * 32,
            rnd.randrange(-31, 32), rnd.randrange(-8, 9), 80 if native else 68, 160 if native else 136,
            rnd.choice((0x80C0, 0xC0C0)), int(rnd.randrange(20) == 0), rnd.choice((0, 0, 24, -2, 250))]

def run_c(cases):
    with open(tmp, 'w') as f:
        for p, seed, parts in cases:
            f.write(' '.join(map(str, p + [seed])) + ' ' + ' '.join(' '.join(map(str, q)) for q in parts) + '\n')
    out = subprocess.run([exe, 'dump', tmp], capture_output=True, text=True, check=True).stdout.strip('\n').split('\n')
    res = []
    for line in out:
        a, b = line.split('|')
        v = list(map(int, a.split()))
        scr = {}
        for t in b.split():
            i, x = t.split(':'); scr[int(i)] = int(x)
        res.append((v[0], [v[1 + 6 * i:7 + 6 * i] for i in range(NOST)], scr))
    return res

def s16(v): return v - 0x10000 if v & 0x8000 else v

def run_asm(p, seed, parts):
    cpu = m68k_mini.CPU(src)
    cpu.a[7] = STACK
    blk = p[:7] + [SCR, p[7], p[8], PART, SEED, p[9]]
    for i, v in enumerate(blk): cpu.wr(BLK + 4 * i, 4, v & 0xFFFFFFFF)
    for i, q in enumerate(parts):
        for k, v in enumerate(q): cpu.wr(PART + 12 * i + 2 * k, 2, v & 0xFFFF)
    cpu.wr(SEED, 2, seed)
    cpu.a[7] -= 4; cpu.wr(cpu.a[7], 4, BLK)
    cpu.run('_ql_dust')
    out = [[s16(cpu.rd(PART + 12 * i + 2 * k, 2)) for k in range(6)] for i in range(NOST)]
    scr = {j: cpu.mem[SCR + j] for j in range(32768) if cpu.mem[SCR + j]}
    return cpu.rd(SEED, 2), out, scr

cases = [(params(), rnd.randrange(1, 65536), [particle() for _ in range(NOST)]) for _ in range(n)]
bad = total = 0
for step in range(STEPS):
    res = run_c(cases)
    nxt = []
    for (p, seed, parts), (cseed, cparts, cscr) in zip(cases, res):
        total += 1
        aseed, aparts, ascr = run_asm(p, seed, parts)
        if (aseed, aparts, ascr) != (cseed, cparts, cscr):
            bad += 1
            if bad <= 5:
                print('FALLO paso %d: params %s semilla %d' % (step, p, seed))
                if aseed != cseed: print('  semilla C %d asm %d' % (cseed, aseed))
                for i in range(NOST):
                    if aparts[i] != cparts[i]: print('  particula %d: entrada %s C %s asm %s' % (i, parts[i], cparts[i], aparts[i]))
                if ascr != cscr: print('  pantalla distinta (%d / %d bytes)' % (len(cscr), len(ascr)))
        nxt.append((params(), cseed, cparts))
    cases = nxt
print('%d pasos, %d fallos' % (total, bad))
sys.exit(1 if bad else 0)
