#!/usr/bin/env python3
"""Genera src/sfx_st.c y src/sfx_st.h: los efectos de sonido de Elite para Atari ST (Rob Nicholson, Mr. Micro, 1988; driver en
src_atari/asm/sounds.m68 de elite-source-code-atarist) como bloques PSG1 de qlsound (QL_GamesAPI/qlsound/include/psg.h), para el
QL con QSound o compatible. El ST lleva el mismo chip (YM2149 = AY-3-8910) a 2 MHz.

Cada efecto del ST es una rutina de preparacion (FX_xxx, que fija tono, volumen, ruido y envolvente) y una de servicio (DO_xxx)
que corre en cada VBL (50 Hz). Aqui se emula esa rutina cuadro a cuadro sobre los registros de un canal (periodo de tono de 12 bits a
2 MHz, periodo de ruido R6, volumen o modo envolvente, forma y periodo de la envolvente) y cada cuadro pasa a una entrada de
instrumento de qlsound:
  - tono: el periodo del ST (2 MHz) se convierte en frecuencia y esta en el indice mas cercano de la tabla de qlsound (nota * RES +
    fraccion, 1/4 de semitono); la libreria pasa ese indice al periodo del reloj de la placa (750 kHz QSound, 2 MHz...).
    Periodo 0 (registro sin tocar; en el AY suena a 125 kHz): no se activa el tono.
  - ruido: R6 tal cual (0..31); la libreria lo escala desde 2 MHz al reloj de la placa.
  - envolvente hardware (volumen 16): qlsound fija el periodo de la envolvente como periodo_del_tono >> k. Se elige k = log2(tono /
    envolvente) redondeado; si no cabe (0..7), se imita con el volumen (nivel de la envolvente a mitad de cuadro).
Las entradas se agrupan en instrumentos de hasta 255 bytes (limite de qlsound), uno por nota del flujo A; cada nota tiene la
duracion exacta de su instrumento. El cuadro 0 es el resultado de la primera llamada a DO_xxx.

No se incluyen FX_HEXAGON y FX_DOORS (sin llamadas en el ST) ni el FX_SLAM (codigo Z80 sin portar dentro de "ifne 0"). Los
sonidos continuos del ST (haz mantenido, motor, propulsores) van como bloques en bucle (beam, military, rcs) o se montan en el juego
(el motor, cuyo tono depende de la velocidad: sound_psg.c).

Uso: python3 tools/gen_st_sfx.py [--dump]   (--dump: lista los registros de cada cuadro)
"""
import math
import os
import sys

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
RES = 4                                     # PSG_RES de qlsound
NOTE0 = 32.703                              # nota 0 de qlsound (do de 32,70 Hz)
ST_CLOCK = 2000000.0
E_ENV, E_TONE, E_NOISE, E_EXT = 0x10, 0x20, 0x40, 0x80
X_PITCH, X_NOISE, X_ENV = 1, 2, 4
OP_STOP, OP_JMP, OP_DUR16 = 0x67, 0x64, 0x6B
F_NOISE, F_ENV, F_LOOP = 1, 4, 8


class Ch:
    """registros de un canal del YM2149 tal como los deja el driver del ST"""
    def __init__(self):
        self.tone = 0          # periodo de 12 bits (0 = sin tocar)
        self.noise = 0         # R6
        self.noise_on = False
        self.tone_on = True    # RESET_AY8912 deja el mezclador en %11111000: tono activo en los tres canales
        self.vol = 0           # 0..15, 16 = envolvente
        self.env = None        # (forma, periodo)
        self.fire = False      # R13 escrito en este cuadro
        self.on = True

    def frame(self):
        return dict(tone=self.tone & 0xFFF, noise=self.noise & 31, noise_on=self.noise_on, tone_on=self.tone_on, vol=self.vol,
                    env=self.env, fire=self.fire, on=self.on)


class Rng:
    """sustituto de RANDOM del juego (solo se usan los 5 bits bajos para el ruido de la explosion)"""
    def __init__(self, seed=0x2545):
        self.s = seed

    def next(self):
        self.s = (self.s * 1103515245 + 12345) & 0x7FFFFFFF
        return (self.s >> 16) & 0xFFFF


def run(setup, service, max_frames=600):
    """setup(ch, st) prepara; service(ch, st) se llama por VBL y pone ch.on = False al acabar (SILENCE_EFFECT)"""
    ch, st = Ch(), {}
    setup(ch, st)
    first_fire = ch.env is not None
    frames = []
    while len(frames) < max_frames:
        ch.fire = False
        service(ch, st)
        if not ch.on:
            break
        f = ch.frame()
        if first_fire:
            f["fire"] = True
            first_fire = False
        frames.append(f)
    return frames


# ---------------------------------------------------------------- efectos (sounds.m68)
def env(ch, shape, period):
    ch.env = (shape, period)
    ch.vol = 16


def mark_time(ch, st):                      # MARK_TIME: cuenta atras y silencio
    st["dur"] -= 1
    if st["dur"] == 0:
        ch.on = False


def fx_keyclick():                          # tono 100, envolvente forma 1 (caida) de 200, 2 VBL
    def s(ch, st):
        ch.tone = 100; st["dur"] = 2; env(ch, 1, 200)
    return run(s, mark_time)


def fx_teletype():                          # tono 50, envolvente forma 1 de 100, 2 VBL
    def s(ch, st):
        ch.tone = 50; st["dur"] = 2; env(ch, 1, 100)
    return run(s, mark_time)


def fx_locked():                            # volumen 12, tono 50, 10 VBL
    def s(ch, st):
        ch.vol = 12; ch.tone = 50; st["dur"] = 10
    return run(s, mark_time)


def fx_explosion(seed):                     # ruido aleatorio en cada VBL; el volumen baja de 15 a 0 cada 20 VBL
    rng = Rng(seed)

    def s(ch, st):
        ch.noise_on = True; st["dur"] = 20; ch.vol = 15

    def d(ch, st):
        ch.noise = rng.next() & 31
        st["dur"] -= 1
        if st["dur"]:
            return
        st["dur"] = 20
        ch.vol -= 1
        if ch.vol == 0:
            ch.on = False
    return run(s, d)


def fx_multi_laser():                       # envolvente forma 8 (diente de sierra) de 16; tono 15 que sube 2 por VBL, 17 VBL
    def s(ch, st):
        env(ch, 8, 16); ch.tone = 15; st["dur"] = 17

    def d(ch, st):
        ch.tone += 2
        st["dur"] -= 1
        if st["dur"] == 0:
            ch.on = False
    return run(s, d)


def fx_shields():                           # ruido de 0 a 24, volumen 13
    def s(ch, st):
        ch.noise_on = True; ch.vol = 13; ch.tone = 0; st["t"] = 0

    def d(ch, st):
        ch.noise = st["t"]
        st["t"] += 1
        if st["t"] == 25:
            ch.on = False
    return run(s, d)


def fx_alert():                             # tono de 300 a 160 de 10 en 10, volumen 9
    def s(ch, st):
        ch.vol = 9; st["t"] = 300; ch.tone = 300

    def d(ch, st):
        ch.tone = st["t"]
        st["t"] -= 10
        if st["t"] < 150:
            ch.on = False
    return run(s, d)


def fx_error():                             # dos tonos: 512 y 768, 3 VBL cada uno, volumen 12
    def s(ch, st):
        ch.vol = 12; ch.tone = 512; st["dur"] = 3 + 32768

    def d(ch, st):
        old = st["dur"]
        st["dur"] = (st["dur"] - 1) & 0xFFFF
        if old == 0x8000:                   # DEC con desbordamiento (V): segundo tono
            st["dur"] = 3
            ch.tone = 768
            return
        if st["dur"] == 0:
            ch.on = False
    return run(s, d)


def fx_ecm():                               # tono que oscila de 100 a 200 (pasos de 50), 20 ciclos, volumen 12
    def s(ch, st):
        ch.vol = 12; st["t"] = 100; ch.tone = 100; st["cyc"] = 20; st["down"] = False

    def d(ch, st):
        ch.tone = st["t"]
        if not st["down"]:
            st["t"] += 50
            if st["t"] >= 200:
                st["cyc"] -= 1
                if st["cyc"] == 0:
                    ch.on = False
                    return
                st["down"] = True
        else:
            st["t"] -= 50
            if st["t"] < 100:
                st["down"] = False
    return run(s, d)


def fx_hit():                               # ruido que baja de 27 a 3 de 4 en 4, volumen 14
    def s(ch, st):
        ch.noise_on = True; ch.vol = 14; st["dur"] = 31

    def d(ch, st):
        st["dur"] -= 4
        if st["dur"] < 0:
            ch.on = False
            return
        ch.noise = st["dur"]
    return run(s, d)


def fx_spacejump():                         # "latigazo": 6 VBL de tono 110 subiendo el volumen y 160 de tono que baja con ruido
    def s(ch, st):
        st["t"] = 18; ch.tone = 18; st["dur"] = 6; st["dir"] = 10; st["cyc"] = 2; ch.vol = 0

    def d(ch, st):
        if st["cyc"] == 2:
            ch.vol += 2
            ch.tone = 110
        else:
            st["t"] += 1
            ch.noise = st["t"] & 31
            ch.noise_on = True
            ch.tone = st["t"]
        st["dir"] -= 1
        if st["dir"] == 0:
            st["dir"] = 14
            ch.vol -= 1
        st["dur"] -= 1
        if st["dur"]:
            return
        st["dur"] = 160
        st["cyc"] -= 1
        if st["cyc"] == 0:
            ch.on = False
    return run(s, d)


def fx_missile():                           # ruido de 30 a 1 y luego volumen de 15 a 1 cada 5 VBL con un tono muy grave que baja
    def s(ch, st):
        ch.vol = 15; st["dur"] = 30; st["cyc"] = 15; ch.noise_on = True; st["t"] = 0

    def d(ch, st):
        ch.noise = st["dur"]
        st["dur"] -= 1
        if st["dur"]:
            return
        st["dur"] = 5
        ch.vol = st["cyc"]
        st["t"] = (st["t"] - 1) & 0xFFFF
        ch.tone = st["t"]
        st["cyc"] -= 1
        if st["cyc"] == 0:
            ch.on = False
    return run(s, d)


def fx_warp():                              # hiperespacio: 250 VBL de rampas de tono con envolvente y 225 de ruido que se apaga
    def s(ch, st):
        env(ch, 8, 7); st["t"] = 170; ch.tone = 170; st["dur"] = 70; st["cyc"] = 26; st["ph"] = 1

    def d(ch, st):
        if st["ph"] == 1:
            st["t"] += 1
            ch.tone = st["t"]
            st["dur"] -= 1
            if st["dur"]:
                return
            st["dur"] = st["cyc"]
            st["t"] = 60
            ch.tone = 60
            st["cyc"] -= 2
            if st["cyc"]:
                return
            st["t"] = 255
            ch.tone = 255
            ch.noise_on = True
            st["dur"] = 15; st["cyc"] = 15; st["ph"] = 2
            return
        ch.noise = st["dur"]
        st["dur"] -= 1
        if st["dur"]:
            return
        st["dur"] = 15
        ch.vol = st["cyc"]
        st["t"] -= 1
        ch.tone = st["t"]
        st["cyc"] -= 1
        if st["cyc"] == 0:
            ch.on = False
    return run(s, d)


def fx_cargo():                             # dos tonos (80 y 120) que se apagan de 15 a 1, volumen 12 al empezar
    def s(ch, st):
        ch.vol = 12; ch.tone = 80; st["dur"] = 15; st["cyc"] = 2

    def d(ch, st):
        ch.vol = st["dur"]
        st["dur"] -= 1
        if st["dur"]:
            return
        ch.tone = 120
        st["dur"] = 15
        st["cyc"] -= 1
        if st["cyc"] == 0:
            ch.on = False
    return run(s, d)


def fx_bang():                              # bomba de energia: ruido 18 que sube de 0 a 15 (32 VBL) y luego ruido que se apaga (75)
    def s(ch, st):
        ch.vol = 0; st["v"] = 0; ch.noise_on = True; st["dur"] = 2; st["cyc"] = 16; st["ph"] = 1

    def d(ch, st):
        if st["ph"] == 1:
            ch.noise = 18
            st["dur"] -= 1
            if st["dur"]:
                return
            st["dur"] = 2
            ch.vol = st["v"]
            st["v"] += 1
            st["cyc"] -= 1
            if st["cyc"]:
                return
            st["dur"] = 5; st["cyc"] = 15; st["ph"] = 2
            return
        ch.noise = st["dur"]                # DO_BOMB
        st["dur"] -= 1
        if st["dur"]:
            return
        st["dur"] = 5
        ch.vol = st["cyc"]
        st["cyc"] -= 1
        if st["cyc"] == 0:
            ch.on = False
    return run(s, d)


LAUNCH_FLUTTER = [0, 1, 2, 1, 0, -1, -2, -1]


def fx_launch():                            # motor del hangar: 4,68 s, tono de 228 a ~112 con temblor y ruido que se aclara
    def s(ch, st):
        ch.vol = 0; ch.noise_on = True; ch.tone = 228; st["dur"] = 234; st["cyc"] = 0; st["t"] = 228 * 16

    def d(ch, st):
        st["dur"] -= 1
        if st["dur"] == 0:
            ch.on = False
            return
        st["cyc"] += 1
        st["t"] -= 8
        t = (st["t"] >> 4) + LAUNCH_FLUTTER[st["cyc"] & 7]
        ch.tone = t
        ch.noise = (t >> 3) & 31
        v = min(st["cyc"] >> 1, 14)
        if st["dur"] <= 64:
            v = (st["dur"] * 14) >> 6
        ch.vol = v
    return run(s, d)


BEAM_MOD = [0, 1, 2, 3, 4, 5, 6, 6, 6, 6, 5, 4, 3, 2, 1, 0, 0, -1, -2, -3, -4, -5, -6, -6, -6, -6, -5, -4, -3, -2, -1, 0]


def cont_beam(military):
    """UPDATE_BEAM_SOUND: volumen +2 por VBL hasta 12 y tono 316 (haz) o 176 (militar) con la modulacion de 32 pasos (la mitad en
    el militar). Devuelve (ataque, bucle)"""
    att, loop = [], []
    vol, cyc = 0, 0
    for k in range(6 + 32):
        vol = min(vol + 2, 12)
        cyc = (cyc + 1) & 31
        m = BEAM_MOD[cyc]
        t = (176 + (m >> 1)) if military else (316 + m)
        f = dict(tone=t, noise=0, noise_on=False, tone_on=True, vol=vol, env=None, fire=False, on=True)
        (att if k < 6 else loop).append(f)
    return att, loop


def cont_rcs():
    """UPDATE_RCS_SOUND: ruido 8 sin tono, volumen +1 por VBL hasta 5"""
    mk = lambda v: dict(tone=0, noise=8, noise_on=True, tone_on=False, vol=v, env=None, fire=False, on=True)
    return [mk(v) for v in range(1, 5)], [mk(5)]


# ---------------------------------------------------------------- codificacion PSG1
def pitch_index(period):
    f = ST_CLOCK / (16.0 * period)
    p = int(round(RES * 12 * math.log2(f / NOTE0)))
    return max(0, min(96 * RES - 1, p))


ENV_ONESHOT = {0, 1, 2, 3, 4, 5, 6, 7, 9, 15}


def env_level(shape, period, t):
    """nivel (0..15) de la envolvente del AY t segundos despues de dispararla"""
    step = 256.0 * period / ST_CLOCK / 16.0          # duracion de cada uno de los 16 pasos
    i = int(t / step)
    attack = shape in (4, 5, 6, 7, 13, 14, 15) or (shape >= 8 and shape in (12, 13, 14, 15))
    if shape in ENV_ONESHOT:
        if i >= 16:
            return 0
        return i if shape in (4, 5, 6, 7, 15) else 15 - i
    i %= 32
    if shape == 8:
        return 15 - (i % 16)
    if shape == 12:
        return i % 16
    return 15 - i if i < 16 else i - 16


def encode(frames, t0=0):
    """cuadros -> lista de entradas (bytes) y el indice de tono de cada una (None si no usa tono)"""
    out = []
    k_prev = None
    for n, f in enumerate(frames):
        use_tone = f["tone_on"] and f["tone"] != 0
        e, x, xb = 0, 0, []
        vol = f["vol"]
        envb = None
        pidx = pitch_index(f["tone"]) if f["tone"] else None
        if vol == 16:
            shape, per = f["env"]
            k = None
            if f["tone"]:
                r = math.log2(f["tone"] / per)
                if -0.5 <= r < 7.5:
                    k = max(0, int(round(r)))
            if k is not None:
                e |= E_ENV | 15
                if k != k_prev or f["fire"]:
                    envb = (shape & 15) | (k << 4) | (0x80 if f["fire"] else 0)
                    k_prev = k
            else:                                      # imitada con el volumen: nivel a mitad del cuadro
                vol = env_level(shape, per, (n + t0 + 0.5) / 50.0)
                e |= vol
        else:
            e |= vol & 15
        if use_tone:
            e |= E_TONE
        if f["noise_on"]:
            e |= E_NOISE
            x |= X_NOISE
            xb_noise = f["noise"] & 31
        if pidx is not None and (use_tone or (e & E_ENV)):
            x |= X_PITCH
        else:
            pidx = None
        if envb is not None:
            x |= X_ENV
        out.append((e, x, pidx, xb_noise if f["noise_on"] else None, envb))
    return out


def chunks(entries):
    """agrupa las entradas en instrumentos (<= 255 bytes de datos) con una nota base que deja los desplazamientos en -128..127"""
    res = []
    cur, lo, hi = [], None, None
    for ent in entries:
        p = ent[2]
        nlo, nhi = lo, hi
        if p is not None:
            nlo = p if lo is None else min(lo, p)
            nhi = p if hi is None else max(hi, p)
        size = sum(entry_len(z) for z in cur) + entry_len(ent)
        if cur and (size > 255 or (nlo is not None and nhi - nlo > 250)):
            res.append((cur, lo, hi))
            cur, lo, hi = [], None, None
            nlo = nhi = p
        cur.append(ent)
        lo, hi = nlo, nhi
    if cur:
        res.append((cur, lo, hi))
    return res


def entry_len(ent):
    e, x, p, nz, envb = ent
    return 1 + (1 if x else 0) + (1 if x & X_PITCH else 0) + (1 if x & X_NOISE else 0) + (1 if x & X_ENV else 0)


def entry_bytes(ent, base):
    e, x, p, nz, envb = ent
    b = [e | (E_EXT if x else 0)]
    if x:
        b.append(x)
    if x & X_PITCH:
        d = max(-128, min(127, p - base * RES))
        b.append(d & 255)
    if x & X_NOISE:
        b.append(nz)
    if x & X_ENV:
        b.append(envb)
    return b


def block(frames, loop_frames=None):
    """bloque PSG1: flujo A con una nota por instrumento (DUR16 = cuadros del instrumento). Con loop_frames, el ultimo instrumento
    es el bucle de sustain (nota larguisima) y el flujo acaba en JMP"""
    ents = encode(frames)
    groups = chunks(ents)
    loop_group = None
    if loop_frames:
        lents = encode(loop_frames, t0=len(frames))
        assert sum(entry_len(z) for z in lents) <= 255
        ps = [z[2] for z in lents if z[2] is not None]
        loop_group = (lents, min(ps) if ps else None, max(ps) if ps else None)
    allg = groups + ([loop_group] if loop_group else [])
    flags = 0
    for g in allg:
        for z in g[0]:
            if z[0] & E_NOISE:
                flags |= F_NOISE
            if z[0] & E_ENV:
                flags |= F_ENV
    if loop_group:
        flags |= F_LOOP
    ins = []
    stream = []
    for i, (g, lo, hi) in enumerate(allg):
        base = 0 if lo is None else max(0, min(95, (lo + hi) // 2 // RES))
        data = []
        for z in g:
            data += entry_bytes(z, base)
        is_loop = loop_group is not None and i == len(allg) - 1
        ins.append([len(data), 0, len(data) if is_loop else 0] + data)
        n = 0xFFFF if is_loop else len(g)
        stream += [0xC0 + i, OP_DUR16, n >> 8, n & 255, base]
    assert len(ins) <= 64
    head = 16
    tab = head
    ins_off = []
    p = tab + 2 * len(ins)
    for r in ins:
        ins_off.append(p)
        p += len(r)
    a_off = p
    if loop_group:
        jmp_target = a_off + 5 * (len(allg) - 1)
        stream += [OP_JMP, jmp_target >> 8, jmp_target & 255]
    else:
        stream += [OP_STOP]
    bc_off = a_off + len(stream)
    out = [ord('P'), ord('S'), ord('G'), ord('1'), 1, RES, flags, 50,
           a_off >> 8, a_off & 255, bc_off >> 8, bc_off & 255, bc_off >> 8, bc_off & 255, tab >> 8, tab & 255]
    for o in ins_off:
        out += [o >> 8, o & 255]
    for r in ins:
        out += r
    out += stream
    out += [OP_STOP]
    return out


EFFECTS = [                                  # nombre, funcion, comentario
    ("KEYCLICK", fx_keyclick, "FX_KEYCLICK: tecla (tono 100 con envolvente de caida)"),
    ("LOCKED", fx_locked, "FX_LOCKED: misil fijado (tono 50, 9 cuadros)"),
    ("EXPLOSION", lambda: fx_explosion(0x2545), "FX_EXPLOSION: ruido aleatorio, volumen de 15 a 1 cada 20 cuadros (6 s)"),
    ("EXPLOSION2", lambda: fx_explosion(0x1B3D), "FX_EXPLOSION con otra serie de ruido"),
    ("LASER", fx_multi_laser, "FX_MULTI_LASER: disparo (envolvente en diente de sierra, tono que baja)"),
    ("SHIELDS", fx_shields, "FX_SHIELDS: impacto en los escudos (ruido de 0 a 24)"),
    ("ALERT", fx_alert, "FX_ALERT: alerta (tono que sube de 300 a 160)"),
    ("ERROR", fx_error, "FX_ERROR: error (512 y 768)"),
    ("ECM", fx_ecm, "FX_ECM: ECM (tono que oscila entre 100 y 200, 20 veces)"),
    ("HIT", fx_hit, "FX_HIT: nuestro laser alcanza una nave (ruido de 27 a 3)"),
    ("SPACEJUMP", fx_spacejump, "FX_SPACEJUMP: salto J (latigazo de tono y ruido, 3,3 s)"),
    ("MISSILE", fx_missile, "FX_MISSILE: lanzamiento de misil (ruido con un retumbo grave, 2 s)"),
    ("HYPERSPACE", fx_warp, "FX_WARP: hiperespacio (rampas con envolvente 5 s y ruido que se apaga 4,5 s)"),
    ("CARGO", fx_cargo, "FX_CARGO: carga recogida (dos tonos que se apagan)"),
    ("BOMB", fx_bang, "FX_BANG + DO_BOMB: bomba de energia"),
    ("TELETYPE", fx_teletype, "FX_TELETYPE: teletipo (tono 50 con envolvente de caida)"),
    ("LAUNCH", fx_launch, "FX_LAUNCH: despegue (motor del hangar, 4,68 s)"),
]
CONT = [
    ("BEAM", lambda: cont_beam(False), "UPDATE_BEAM_SOUND: laser de haz mantenido (bucle)"),
    ("MILITARY", lambda: cont_beam(True), "UPDATE_BEAM_SOUND: laser militar mantenido (bucle)"),
    ("RCS", cont_rcs, "UPDATE_RCS_SOUND: propulsores al girar (bucle)"),
]


def main():
    dump = "--dump" in sys.argv
    L = ["/* GENERADO por tools/gen_st_sfx.py: efectos de sonido de Elite para Atari ST (sounds.m68, Rob Nicholson, 1988) como bloques",
         "   PSG1 de qlsound. No editar. */", '#include "sfx_st.h"', ""]
    H = ["/* GENERADO por tools/gen_st_sfx.py. Efectos del ST para qlsound (ver src/sfx_st.c) */", "#ifndef SFX_ST_H", "#define SFX_ST_H", ""]
    names = []
    frames_of = {}
    exp_lines = []
    for name, fn, comment in EFFECTS + CONT:
        r = fn()
        if isinstance(r, tuple):
            att, loop = r
            b = block(att, loop)
            frames = att + loop
            nfr = 0
        else:
            frames = r
            b = block(frames)
            nfr = len(frames)
        frames_of[name] = nfr
        cname = "sfx_st_" + name.lower()
        L.append("/* %s; %d cuadros%s, %d bytes */" % (comment, len(frames), " (+ bucle)" if nfr == 0 else "", len(b)))
        L.append("static const unsigned char %s[%d] = {" % (cname, len(b)))
        for i in range(0, len(b), 20):
            L.append("    " + ",".join(str(v) for v in b[i:i + 20]) + ",")
        L.append("};")
        names.append(cname)
        H.append("#define SFX_ST_%-11s %d    /* %s */" % (name, len(names) - 1, comment))
        for k, f in enumerate(frames):
            exp_lines.append("%s %d %d %d %d %d %d %s" % (name, k, f["tone"] if f["tone_on"] else 0, f["noise"] if f["noise_on"] else -1,
                                                       f["vol"], f["env"][0] if f["env"] else -1, f["env"][1] if f["env"] else 0,
                                                       "1" if f["fire"] else "0"))
        if dump:
            print(name, len(frames))
            for k, f in enumerate(frames):
                print("  %3d tono %4d ruido %s vol %s%s" % (k, f["tone"], f["noise"] if f["noise_on"] else "-", f["vol"],
                                                           " env %s" % (f["env"],) if f["vol"] == 16 else ""))
    H.append("#define SFX_ST_COUNT       %d" % len(names))
    H.append("")
    H.append("extern const unsigned char *const sfx_st[SFX_ST_COUNT];")
    H.append("extern const unsigned short sfx_st_frames[SFX_ST_COUNT];   /* cuadros de 20 ms de cada efecto (0 = en bucle) */")
    H.append("#endif")
    L.append("")
    L.append("const unsigned char *const sfx_st[SFX_ST_COUNT] = {")
    L.append("    " + ", ".join(names))
    L.append("};")
    L.append("")
    L.append("const unsigned short sfx_st_frames[SFX_ST_COUNT] = {")
    L.append("    " + ", ".join(str(frames_of[n]) for n, _, _ in EFFECTS + CONT))
    L.append("};")
    open(os.path.join(ROOT, "src", "sfx_st.c"), "w").write("\n".join(L) + "\n")
    open(os.path.join(ROOT, "src", "sfx_st.h"), "w").write("\n".join(H) + "\n")
    open(os.path.join(ROOT, "tests", "sfx_st_expect.txt"), "w").write("\n".join(exp_lines) + "\n")
    print("escrito src/sfx_st.c, src/sfx_st.h y tests/sfx_st_expect.txt:", ", ".join("%s %d" % (n, frames_of[n]) for n, _, _ in EFFECTS + CONT))


if __name__ == "__main__":
    main()
