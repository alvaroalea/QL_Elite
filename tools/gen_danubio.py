#!/usr/bin/env python3
"""Genera src/danubio.c: el vals "El Danubio azul" (J. Strauss hijo, 1867, dominio publico) como cancion PSG1 de qlsound
(QL_GamesAPI/qlsound/include/psg.h, formato al final), para la musica del ordenador de atraque con QSound o compatible.

Arreglo propio y simplificado (re mayor, 3/4): melodia en el canal A (instrumento de pulsacion que se apaga) y bajo de vals
"um-pa-pa" en el B. El canal C queda libre para los efectos (psg_sfx). Bucle: la introduccion (un compas) suena una vez y el
cuerpo se repite con JMP (psg_play(cancion, 1)).

Uso: python3 tools/gen_danubio.py [salida.c]   (por omision src/danubio.c)
"""
import os
import sys

RES = 4                 # PSG_RES de la libreria (pasos por semitono)
BEAT = 15               # cuadros de 20 ms por negra (unos 67 compases por minuto)

NAMES = {"C": 0, "C#": 1, "D": 2, "D#": 3, "E": 4, "F": 5, "F#": 6, "G": 7, "G#": 8, "A": 9, "A#": 10, "B": 11}


def note(n):
    """'F#4' -> nota de qlsound (0 = do de 32,70 Hz = C1; la 440 Hz = A4 = 45)"""
    name, octave = n[:-1], int(n[-1])
    v = (octave - 1) * 12 + NAMES[name]
    assert 0 <= v < 96, n
    return v


def parse(text):
    """'D4 1 F#4 1 r 2 ...' -> [(nota o None, tiempos)]"""
    t = text.split()
    out = []
    for i in range(0, len(t), 2):
        out.append((None if t[i] == "r" else note(t[i]), int(t[i + 1])))
    return out


# ---- melodia (canal A) -------------------------------------------------------------------------------------------------
INTRO_M = "r 2 D4 1"
BODY_M = " ".join([
    # frase 1 (re): re-fa#-la y los dos "ping" agudos
    "D4 1 F#4 1 A4 1  A4 3  r 1 A5 1 A5 1  r 1 F#5 1 F#5 1  r 2 D4 1",
    # frase 2
    "D4 1 F#4 1 A4 1  A4 3  r 1 A5 1 A5 1  r 1 G5 1 G5 1  r 2 C#4 1",
    # frase 3 (la7)
    "C#4 1 E4 1 B4 1  B4 3  r 1 B5 1 B5 1  r 1 G5 1 G5 1  r 2 C#4 1",
    # frase 4
    "C#4 1 E4 1 B4 1  B4 3  r 1 B5 1 B5 1  r 1 F#5 1 F#5 1  r 2 D4 1",
    # frase 5 (sube a re agudo)
    "D4 1 F#4 1 A4 1  D5 3  r 1 D5 1 D5 1  r 1 A4 1 A4 1  r 2 D4 1",
    # frase 6
    "D4 1 F#4 1 A4 1  D5 3  r 1 D5 1 D5 1  r 1 B4 1 B4 1  r 2 E4 1",
    # cierre
    "E4 1 G4 1 B4 1  B4 3  G#4 1 A4 2  F#5 3  D5 2 F#4 1  F#4 2 E4 1  B4 2 A4 1  D4 3  r 2 D4 1",
])

# ---- bajo (canal B): un acorde por compas -------------------------------------------------------------------------------
CHORDS = {
    "D": "D3 1 F#3 1 A3 1",
    "A": "A2 1 E3 1 G3 1",
    "G": "G2 1 B2 1 D3 1",
    "Em": "E3 1 G3 1 B3 1",
}
INTRO_B = "r 3"
BODY_B_CHORDS = (["D"] * 5 +                       # frase 1
                 ["D", "D", "A", "A", "A"] +       # frase 2
                 ["A"] * 5 +                       # frase 3
                 ["A", "A", "A", "D", "D"] +       # frase 4
                 ["D"] * 5 +                       # frase 5
                 ["D", "D", "D", "G", "A"] +       # frase 6
                 ["Em", "Em", "A", "D", "D", "A", "A", "D", "D"])   # cierre
BODY_B = " ".join(CHORDS[c] for c in BODY_B_CHORDS)

# ---- instrumentos: [dlen][ls][le] + una entrada por cuadro (volumen | tono) ----------------------------------------------
TONE = 0x20
INS_MELODY = ([14, 13, 12, 11, 10, 10, 9, 9, 8, 8, 7], 10, 11)   # pulsacion; se mantiene en 7 mientras dura la nota
INS_BASS = ([11, 10, 8, 6, 5, 4, 3, 2, 1], 0, 0)                  # golpe corto, sin bucle


def ins_bytes(ins):
    vols, ls, le = ins
    return bytes([len(vols), ls, le] + [TONE | v for v in vols])


OP_REST, OP_JMP, OP_STOP, OP_DUR16 = 0x60, 0x64, 0x67, 0x6B


def dur_op(n):
    return bytes([0x80 + n - 1]) if 1 <= n <= 64 else bytes([OP_DUR16, n >> 8, n & 255])


def stream(ins, intro, body, base):
    """flujo con su instrumento, la introduccion y el cuerpo en bucle; base = desplazamiento del flujo en la cancion"""
    out = bytearray([0xC0 + ins])

    def emit(events, cur):
        for n, beats in events:
            t = beats * BEAT
            if t != cur:
                out.extend(dur_op(t))
                cur = t
            out.append(OP_REST if n is None else n)
        return cur

    emit(parse(intro), None)
    loop = base + len(out)
    emit(parse(body), None)                         # la duracion se vuelve a fijar al principio del bucle
    out.extend([OP_JMP, loop >> 8, loop & 255])
    return bytes(out)


def ticks(text):
    return sum(b for _, b in parse(text)) * BEAT


def build():
    assert ticks(INTRO_M) == ticks(INTRO_B), "introduccion de distinta longitud"
    assert ticks(BODY_M) == ticks(BODY_B), "cuerpo de distinta longitud: %d / %d" % (ticks(BODY_M), ticks(BODY_B))
    assert ticks(BODY_M) % (3 * BEAT) == 0
    i0, i1 = ins_bytes(INS_MELODY), ins_bytes(INS_BASS)
    off_tab = 16
    off_i0 = off_tab + 4
    off_i1 = off_i0 + len(i0)
    off_a = off_i1 + len(i1)
    sa = stream(0, INTRO_M, BODY_M, off_a)
    off_b = off_a + len(sa)
    sb = stream(1, INTRO_B, BODY_B, off_b)
    off_c = off_b + len(sb)
    sc = bytes([OP_STOP])
    hdr = b"PSG1" + bytes([1, RES, 8, 50]) + bytes([off_a >> 8, off_a & 255, off_b >> 8, off_b & 255,
                                                     off_c >> 8, off_c & 255, off_tab >> 8, off_tab & 255])
    tab = bytes([off_i0 >> 8, off_i0 & 255, off_i1 >> 8, off_i1 & 255])
    song = hdr + tab + i0 + i1 + sa + sb + sc
    assert len(song) < 65536
    return song


def main():
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(__file__), "..", "src", "danubio.c")
    song = build()
    rows = []
    for i in range(0, len(song), 20):
        rows.append("    " + ",".join("%d" % b for b in song[i:i + 20]) + ",")
    with open(out, "w") as f:
        f.write("/* Generado por tools/gen_danubio.py: \"El Danubio azul\" (J. Strauss hijo, dominio publico), arreglo propio, cancion PSG1\n"
                "   de qlsound (melodia en A, bajo en B, C libre para los efectos; en bucle). %d bytes, %d cuadros por vuelta. */\n"
                % (len(song), ticks(BODY_M)))
        f.write("const unsigned char snd_danubio[%d] = {\n%s\n};\n" % (len(song), "\n".join(rows)))
    print("%s: %d bytes, vuelta de %d cuadros (%.1f s)" % (out, len(song), ticks(BODY_M), ticks(BODY_M) / 50.0))


if __name__ == "__main__":
    main()
