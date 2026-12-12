#!/usr/bin/env python3
"""Genera src/danubio.c: "El Danubio azul" (J. Strauss hijo, 1867) con el arreglo de Elite para Atari ST (src_atari/asm/music.m68
de elite-source-code-atarist, Mr. Micro, 1988) como cancion PSG1 de qlsound (QL_GamesAPI/qlsound/include/psg.h).

Formato del ST (reproductor PLAY de sounds.m68):
  - blue_danube: 3 canales (melodia, armonia y bajo de vals) con volumen fijo 8, 8 y 7 y sin envolvente.
  - cada canal es una lista de secciones (section_0x, 1x, 2x, 3x, 2x y delay); cada seccion, pares (nota, duracion) hasta end_sect.
  - nota: indice en tone_periods (c1 = 0 = periodo 1911 a 2 MHz = 65,4 Hz, es decir el do 2 = nota 12 de qlsound); rest = silencio.
  - duracion L: la nota dura 2 L cuadros de 50 Hz (L = 8: una parte del compas de 3/4, 0,32 s). L + 128 ("break"): la nota dura
    2 L - 1 cuadros y le sigue un cuadro de silencio (para separar notas repetidas).
  - al acabar los tres canales (delay = 254 cuadros de silencio), el ST vuelve a empezar: aqui, JMP al principio de cada flujo
    (psg_play(cancion, 1)); los flujos mas cortos se completan con silencio para que vuelvan a la vez.
Cada canal usa un instrumento de un solo dato en bucle: tono con el volumen del ST (8, 8 y 7). Usa los tres canales: como en el ST,
mientras suena la musica no hay efectos (sound_psg.c).

Uso: python3 tools/gen_danubio.py   (fuente: $ELITE_ST_SRC o ~/src/elite-source-code-atarist/src_atari/asm; escribe src/danubio.c)
"""
import os
import re
import sys

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
ST = os.environ.get("ELITE_ST_SRC", os.path.expanduser("~/src/elite-source-code-atarist/src_atari/asm"))
RES = 4
OP_REST, OP_JMP, OP_DUR16 = 0x60, 0x64, 0x6B
E_TONE = 0x20
NOTE_OFFSET = 12                           # c1 del ST (65,4 Hz) = nota 12 de qlsound (nota 0 = 32,70 Hz)


def equs(text):
    return {m.group(1): int(m.group(2)) for m in re.finditer(r"^(\w+):\s*equ\s+(\d+)", text, re.M)}


def strip(line):
    return line.split(";")[0].split("*")[0] if line.lstrip().startswith("*") else line.split(";")[0]


def parse_music(text, names):
    """-> (canales [(lista de secciones, volumen)], secciones {nombre: [(nota, duracion)]})"""
    lines = [strip(l).rstrip() for l in text.split("\n")]
    sections, cur = {}, None
    themes = {}
    header = []
    for l in lines:
        m = re.match(r"^(\w+):\s*$", l)
        if m:
            cur = m.group(1)
            continue
        m = re.match(r"^\s+dc\.(\w)\s+(.*)$", l)
        if not m:
            continue
        size, args = m.group(1), [a.strip() for a in m.group(2).split(",") if a.strip()]
        if cur is None or cur == "blue_danube":
            header.append((size, args))
        elif cur.startswith("theme_"):
            themes[cur] = [a for a in args if a != "0"]
        else:
            vals = [eval(a, {}, names) for a in args]
            sections.setdefault(cur, []).extend(vals)
    # cabecera: dc.w 3, y por canal dc.l theme_N, dc.w volumen
    hv = [a for _, args in header for a in args]
    n = int(hv[0])
    chans = []
    for i in range(n):
        chans.append((themes[hv[1 + 2 * i]], int(hv[2 + 2 * i])))
    return chans, sections


def channel_events(secs, sections, rest, end_sect):
    """-> [(nota de qlsound o None, cuadros)] como los reproduce PLAY"""
    ev = []
    for s in secs:
        data = sections[s]
        i = 0
        while i < len(data):
            note = data[i]
            if note == end_sect:
                break
            length = data[i + 1]
            i += 2
            q = None if note == rest else note + NOTE_OFFSET
            if length & 128:
                ev.append((q, 2 * (length & 127) - 1))
                ev.append((None, 1))
            else:
                ev.append((q, 2 * length))
    return ev


def stream(ins, events, total, off):
    out = [0xC0 + ins]
    dur = None
    t = 0
    for q, n in events + ([(None, total - sum(n for _, n in events))] if total > sum(n for _, n in events) else []):
        if n != dur:
            out += [OP_DUR16, n >> 8, n & 255]
            dur = n
        out.append(OP_REST if q is None else q)
        t += n
    out += [OP_JMP, off >> 8, off & 255]
    return out


def main():
    music = open(os.path.join(ST, "music.m68")).read()
    names = equs(open(os.path.join(ST, "notes.m68")).read())
    chans, sections = parse_music(music, names)
    evs = [channel_events(secs, sections, names["rest"], names["end_sect"]) for secs, _ in chans]
    total = max(sum(n for _, n in e) for e in evs)
    for e in evs:
        for q, _ in e:
            assert q is None or 0 <= q < 96
    ins = [[1, 0, 1, E_TONE | vol] for _, vol in chans]
    tab = 16
    p = tab + 2 * len(ins)
    ins_off = []
    for r in ins:
        ins_off.append(p)
        p += len(r)
    streams, offs = [], []
    for i, e in enumerate(evs):
        offs.append(p)
        s = stream(i, e, total, p)
        streams.append(s)
        p += len(s)
    while len(offs) < 3:
        offs.append(p)
        streams.append([0x67])
        p += 1
    song = [ord('P'), ord('S'), ord('G'), ord('1'), 1, RES, 8, 50]
    for o in offs[:3]:
        song += [o >> 8, o & 255]
    song += [tab >> 8, tab & 255]
    for o in ins_off:
        song += [o >> 8, o & 255]
    for r in ins:
        song += r
    for s in streams:
        song += s
    assert len(song) < 65536
    out = os.path.join(ROOT, "src", "danubio.c")
    rows = ["    " + ",".join(str(b) for b in song[i:i + 20]) + "," for i in range(0, len(song), 20)]
    with open(out, "w") as f:
        f.write("/* Generado por tools/gen_danubio.py: \"El Danubio azul\" (J. Strauss hijo) con el arreglo de Elite para Atari ST (music.m68,\n"
                "   Mr. Micro, 1988): melodia, armonia y bajo en A, B y C, volumen 8, 8 y 7, en bucle. Cancion PSG1 de qlsound.\n"
                "   %d bytes, %d cuadros por vuelta (%.1f s). */\n" % (len(song), total, total / 50.0))
        f.write("const unsigned char snd_danubio[%d] = {\n%s\n};\n" % (len(song), "\n".join(rows)))
    # lo que suena en cada cuadro segun PLAY del ST (periodo de tone_periods a 2 MHz, 0 = silencio), para tests/test_st_sfx.c
    sounds = open(os.path.join(ST, "sounds.m68")).read()
    tp = sounds[sounds.index("tone_periods:"):]
    periods = []
    for l in tp.split("\n")[1:]:
        l = l.split(";")[0]
        if not l.strip():
            continue
        if "dc.w" not in l:
            break
        periods += [int(v) for v in re.findall(r"\d+", l.split("dc.w")[1])]
    assert len(periods) == 73 and periods[0] == 1911
    rows_e = []
    for e in evs:
        r = []
        for q, n in e:
            r += [0 if q is None else periods[q - NOTE_OFFSET]] * n
        r += [0] * (total - len(r))
        rows_e.append(r)
    with open(os.path.join(ROOT, "tests", "danubio_expect.txt"), "w") as f:
        for t in range(total):
            f.write("%d %d %d\n" % (rows_e[0][t], rows_e[1][t], rows_e[2][t]))
    print("%s: %d bytes, %d canales, vuelta de %d cuadros (%.1f s); notas por canal %s" %
          (out, len(song), len(chans), total, total / 50.0, [len(e) for e in evs]))


if __name__ == "__main__":
    main()
