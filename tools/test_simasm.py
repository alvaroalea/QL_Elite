#!/usr/bin/env python3
"""Compara src/ql_sim.asm (ejecutado con tools/m68k_mini.py) con sim.c (tests/test_sim dump): sim_move_c (nave, planeta y sol),
sim_tidy_c y sim_norm16_c, byte a byte. Casos al azar (bases ortonormales con ruido, vectores sin normalizar, posiciones grandes y
junto a 2^23, contadores de giro 0, 127 y 255, velocidades, alabeo y cabeceo hasta +-127) y casos limite.
Uso: python3 tools/test_simasm.py [n]"""
import os, random, subprocess, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import m68k_mini

root = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
n = int(sys.argv[1]) if len(sys.argv) > 1 else 300
NI = 37
INWK, ALPHA, BETA, DELTA, VEC, STACK = 0x1C000, 0x1C100, 0x1C102, 0x1C104, 0x1C200, 0x1F000
src = open(os.path.join(root, 'src', 'ql_sim.asm')).read()
exe = os.path.join(root, 'tests', 'test_sim')
tmp = os.path.join(root, 'tests', 'tmp', 'simasm_cases.txt')
os.makedirs(os.path.dirname(tmp), exist_ok=True)
rnd = random.Random(7)

def sm(v, bits):                    # entero -> signo-magnitud de 'bits' bits de magnitud (little endian, signo en el ultimo byte)
    m = min(abs(v), (1 << bits) - 1)
    b = list(m.to_bytes((bits + 1 + 7) // 8, 'little'))
    if v < 0: b[-1] |= 0x80
    return b

def sbyte(v): return (abs(v) & 0x7F) | (0x80 if v < 0 else 0)

def unit():
    while True:
        v = [rnd.gauss(0, 1) for _ in range(3)]
        l = sum(x * x for x in v) ** 0.5
        if l > 0.1: return [x / l for x in v]

def basis(noise):
    n_ = unit(); t = unit()
    d = sum(a * b for a, b in zip(n_, t)); r = [a - d * b for a, b in zip(t, n_)]
    l = sum(x * x for x in r) ** 0.5; r = [x / l for x in r]
    s = [r[1] * n_[2] - r[2] * n_[1], r[2] * n_[0] - r[0] * n_[2], r[0] * n_[1] - r[1] * n_[0]]
    out = []
    for v in (n_, r, s):
        for x in v: out.append(int(round(x * 24576)) + rnd.randint(-noise, noise))
    return out

def vecs():
    k = rnd.randrange(6)
    if k == 0: return [rnd.randint(-32767, 32767) for _ in range(9)]          # sin normalizar
    if k == 1: return [rnd.choice((0, 0, 1, -1, 32767, -32767, 24576)) for _ in range(9)]
    return basis(rnd.choice((0, 30, 300, 2000)))

def coord():
    k = rnd.randrange(5)
    if k == 0: return rnd.choice((1, -1)) * rnd.randint(0x7F0000, 0x7FFFFF)
    if k == 1: return rnd.randint(-300, 300)
    if k == 2: return rnd.randint(-8000000, 8000000)
    return rnd.randint(-60000, 60000)

def inwk():
    b = []
    for _ in range(3): b += sm(coord(), 23)
    for v in vecs(): b += sm(v, 15)
    b += [rnd.randrange(64), rnd.randrange(256), rnd.choice((0, 0x7F, 0xFF, 0x80, 1, rnd.randrange(256))),
          rnd.choice((0, 0x7F, 0xFF, 0x81, rnd.randrange(256))), 0, 0]
    b += [rnd.randrange(256) for _ in range(NI - len(b))]
    return b

def ab():
    k = rnd.randrange(4)
    if k == 0: return sbyte(rnd.randint(-127, 127)), sbyte(rnd.randint(-127, 127))
    return sbyte(rnd.randint(-32, 32)), sbyte(rnd.randint(-8, 8))

cases = []
for i in range(n):
    a, b = ab()
    cases.append(('m', rnd.randrange(3), a, b, rnd.randrange(256), inwk()))
    cases.append(('t', inwk()))
    cases.append(('n', [rnd.choice((rnd.randint(-32767, 32767), rnd.randint(-40, 40), 0, 32767, -32767)) for _ in range(3)]))
    u = unit(); l = rnd.randint(990, 1060)                                     # junto al limite |v| = 1024
    cases.append(('n', [int(round(x * l)) for x in u]))
    w = inwk()                                                                 # TIDY con el techo casi paralelo al morro
    v = basis(0); v[3:6] = [x + rnd.randint(-900, 900) for x in v[0:3]]
    if rnd.randrange(2): v[3:6] = [-x for x in v[3:6]]
    w[9:27] = sum((sm(x, 15) for x in v), [])
    cases.append(('t', w))
    w = inwk()                                                                 # avance con productos junto a multiplos de 16384
    w[9:15] = sum((sm(rnd.choice((-16383, 16383, -1, 1, -16385, -5461, -32767, 0)), 15) for _ in range(3)), [])
    w[27] = rnd.choice((1, 3, 63))
    cases.append(('m', 0, a, b, rnd.randrange(256), w))
with open(tmp, 'w') as f:
    for c in cases:
        if c[0] == 'm': f.write('m %d %d %d %d %s\n' % (c[1], c[2], c[3], c[4], bytes(c[5]).hex()))
        elif c[0] == 't': f.write('t %s\n' % bytes(c[1]).hex())
        else: f.write('n %d %d %d\n' % tuple(c[1]))
out = subprocess.run([exe, 'dump', tmp], capture_output=True, text=True, check=True).stdout.strip('\n').split('\n')
assert len(out) == len(cases)

cpu = m68k_mini.CPU(src)
cpu.syms.update({'_inwk': INWK, '_alpha': ALPHA, '_beta': BETA, '_zDELTA': DELTA})
bad = 0
steps = {'m': [], 't': [], 'n': []}
for c, want in zip(cases, out):
    cpu.a[7] = STACK
    if c[0] == 'm':
        _, kind, a, b, d, w = c
        cpu.mem[INWK:INWK + NI] = bytes(w); cpu.mem[ALPHA] = a; cpu.mem[BETA] = b; cpu.mem[DELTA] = d
        cpu.a[7] -= 4; cpu.wr(cpu.a[7], 4, kind)
        steps['m'].append(cpu.run('_ql_sim_move'))
        got = bytes(cpu.mem[INWK:INWK + NI]).hex()
    elif c[0] == 't':
        cpu.mem[INWK:INWK + NI] = bytes(c[1])
        steps['t'].append(cpu.run('_ql_sim_tidy'))
        got = bytes(cpu.mem[INWK:INWK + NI]).hex()
    else:
        for i, v in enumerate(c[1]): cpu.wr(VEC + 2 * i, 2, v & 0xFFFF)
        cpu.a[7] -= 4; cpu.wr(cpu.a[7], 4, VEC)
        steps['n'].append(cpu.run('_ql_sim_norm'))
        r = [cpu.rd(VEC + 2 * i, 2) for i in range(3)]
        got = ' '.join(str(v - 0x10000 if v & 0x8000 else v) for v in r)
    if got != want:
        bad += 1
        if bad <= 5: print('FALLO %s\n  C   %s\n  asm %s' % (c, want, got))
print('%d casos (%d por tipo y extremos), %d fallos; instrucciones medias: move %d, tidy %d, norm %d' % (
    len(cases), n, bad, sum(steps['m']) // max(1, len(steps['m'])), sum(steps['t']) // max(1, len(steps['t'])),
    sum(steps['n']) // max(1, len(steps['n']))))
sys.exit(1 if bad else 0)
