#!/usr/bin/env python3
"""Comprueba src/ql_copy.asm (gfx_copy, ejecutada con tools/m68k_mini.py) contra la copia de referencia: para tamanos y alineaciones
variadas (incluidos los del juego: 32768 y filas de 128 bytes), dst acaba igual a src en [0, n) y no se toca nada fuera, y los
registros que c68 pide conservar (d2-d7/a2-a6) y la pila vuelven como estaban. Uso: python3 tools/test_copyasm.py [n]"""
import os, random, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import m68k_mini

root = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
n = int(sys.argv[1]) if len(sys.argv) > 1 else 300
src = open(os.path.join(root, 'src', 'ql_copy.asm')).read()
rnd = random.Random(5)
SRC, DST, SP = 0x08000, 0x20000, 0x3F000
cases = [(0, 0, 32768), (0, 0, 128), (0, 0, 21 * 128), (0, 0, 0), (0, 0, 4), (0, 0, 47), (0, 0, 48), (0, 0, 49), (0, 0, 96),
         (1, 0, 100), (0, 1, 100), (1, 1, 333), (0, 0, -5)]
for i in range(n):
    sz = rnd.choice([rnd.randrange(0, 200), rnd.randrange(0, 5000), rnd.randrange(0, 3) * 128 * rnd.randrange(1, 60)])
    al = rnd.randrange(4)
    cases.append((al & 1, (al >> 1) & 1, sz))
bad = 0
for so, do, sz in cases:
    cpu = m68k_mini.CPU(src, mem_size=0x40000)
    data = bytes(rnd.randrange(256) for _ in range(max(sz, 0) + 64))
    cpu.mem[SRC:SRC + len(data)] = data
    cpu.mem[DST - 16:DST + max(sz, 0) + 64] = bytes([0xA5]) * (max(sz, 0) + 80)
    keep = [rnd.randrange(1 << 32) for _ in range(16)]
    for k in range(8): cpu.d[k] = keep[k]
    for k in range(7): cpu.a[k] = keep[8 + k]
    cpu.a[7] = SP
    for v in reversed([DST + do, SRC + so, sz & 0xFFFFFFFF]):
        cpu.a[7] -= 4; cpu.wr(cpu.a[7], 4, v)
    cpu.run('_gfx_copy', max_steps=5000000)
    cpu.a[7] += 12
    m = max(sz, 0)
    ok = bytes(cpu.mem[DST + do:DST + do + m]) == data[so:so + m]
    ok = ok and all(b == 0xA5 for b in cpu.mem[DST - 16:DST + do]) and all(b == 0xA5 for b in cpu.mem[DST + do + m:DST + m + 64])
    ok = ok and cpu.a[7] == SP and cpu.d[2:8] == keep[2:8] and cpu.a[2:7] == keep[10:15]
    if not ok:
        bad += 1
        if bad <= 5: print('DIFERENTE', so, do, sz)
print('%d casos, %d fallos' % (len(cases), bad))
sys.exit(1 if bad else 0)
