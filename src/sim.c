/* Simulacion propia de las naves: descripcion funcional en docs/SIMULACION.md. Esta version en C es la referencia exacta de
   src/ql_sim.asm (tools/test_simasm.py compara las dos byte a byte); make test_sim la compara con la transcripcion del 6502. */
#include "sim.h"
#include "move.h"
#include "space.h"
#include "state.h"
#include "emath.h"
#include "ship3d.h"
#include "shipdata.h"
#include "ships.h"
#include "ship_math.h"

/* ---------------------------------------------------------------- formatos de INWK */

/* posicion: 3 bytes (lo, hi, signo con los bits 16-22 en los bits 0-6) -> entero con signo */
static long pos_get(const u8 *p)
{
    long v = ((long)(p[2] & 0x7F) << 16) | ((long)p[1] << 8) | (long)p[0];
    return (p[2] & 0x80) ? -v : v;
}

static void pos_put(u8 *p, long v)
{
    u8 s = 0;
    if (v < 0) { v = -v; s = 0x80; }
    if (v > 0x7FFFFFL) v = 0x7FFFFFL;
    p[0] = (u8)v; p[1] = (u8)(v >> 8); p[2] = (u8)((u8)(v >> 16) | s);
}

/* componente de un vector de orientacion: 2 bytes (lo, hi con el signo en el bit 7) */
static long vec_get(const u8 *p)
{
    long v = ((long)(p[1] & 0x7F) << 8) | (long)p[0];
    return (p[1] & 0x80) ? -v : v;
}

static void vec_put(u8 *p, long v)
{
    u8 s = 0;
    if (v < 0) { v = -v; s = 0x80; }
    if (v > 32767L) v = 32767L;
    p[0] = (u8)v; p[1] = (u8)((u8)(v >> 8) | s);
}

static long sbyte(u8 b) { return (b & 0x80) ? -(long)(b & 0x7F) : (long)(b & 0x7F); }

/* trunc(v * a / 2^sh): producto de magnitudes y signo aparte (redondeo hacia cero, como el signo-magnitud del original) */
static long mulsh(long v, long a, int sh)
{
    unsigned long m = (unsigned long)(v < 0 ? -v : v) * (unsigned long)(a < 0 ? -a : a);
    long r = (long)(m >> sh);
    return ((v < 0) != (a < 0)) ? -r : r;
}

/* trunc(v / 2^sh) */
static long tq(long v, int sh) { return v < 0 ? -((-v) >> sh) : (v >> sh); }

/* trunc(p / SIM_ONE) */
static long divone(long p)
{
    return p < 0 ? -(long)((unsigned long)(-p) / SIM_ONE) : (long)((unsigned long)p / SIM_ONE);
}

static long clamp16(long v) { return v > 32767L ? 32767L : (v < -32767L ? -32767L : v); }

/* ---------------------------------------------------------------- movimiento (MVEIT partes 2-9, MV40, MV45) */

/* MVS4: gira un vector de orientacion por nuestro alabeo (a) y cabeceo (b) */
static void rot_vec(u8 *p, long a, long b)
{
    long x = vec_get(p), y = vec_get(p + 2), z = vec_get(p + 4);
    y -= mulsh(x, a, 8);
    x += mulsh(y, a, 8);
    y -= mulsh(z, b, 8);
    z += mulsh(y, b, 8);
    vec_put(p, x); vec_put(p + 2, y); vec_put(p + 4, z);
}

/* MVS5: giro propio de 1/16 de radian del par (X, Y); rat = sentido */
static void mvs5n(u8 *px, u8 *py, u8 rat)
{
    long x = vec_get(px), y = vec_get(py), dx = tq(y, 4), dy = tq(x, 4);
    if (rat) { dx = -dx; dy = -dy; }
    vec_put(px, x - tq(x, 9) + dx);
    vec_put(py, y - tq(y, 9) - dy);
}

/* contador de giro propio (INWK+29 alabeo con sidev, INWK+30 cabeceo con nosev): 127 = sin fin; si no, baja 1 */
static void own_spin(int idx, int other)
{
    u8 c = inwk[idx], m = (u8)(c & 0x7F), r = (u8)(c & 0x80);
    int k;
    if (m == 0) return;
    if (m != 0x7F) m--;
    inwk[idx] = (u8)(m | r);
    for (k = 0; k < 6; k += 2) mvs5n(inwk + 15 + k, inwk + other + k, r);
}

void sim_move_c(int kind)
{
    long x, y, z, a = sbyte(alpha), b = sbyte(beta), s;
    x = pos_get(inwk); y = pos_get(inwk + 3); z = pos_get(inwk + 6);
    if (kind == SIM_SHIP) {                      /* avance por el morro: velocidad * morro / 16384 */
        s = inwk[27];
        x += mulsh(vec_get(inwk + 9), s, 14);
        y += mulsh(vec_get(inwk + 11), s, 14);
        z += mulsh(vec_get(inwk + 13), s, 14);
    }
    y -= mulsh(x, a, 8);                         /* nuestro alabeo y cabeceo giran la posicion (K2 = y - a x) */
    z += mulsh(y, b, 8);
    y -= mulsh(z, b, 8);
    x += mulsh(y, a, 8);
    z -= zDELTA;                                 /* nuestra velocidad */
    pos_put(inwk, x); pos_put(inwk + 3, y); pos_put(inwk + 6, z);
    if (kind == SIM_SUN) return;
    rot_vec(inwk + 9, a, b); rot_vec(inwk + 15, a, b); rot_vec(inwk + 21, a, b);
    own_spin(30, 9);
    own_spin(29, 21);
}

void sim_move(int kind)
{
#ifdef ASM_SIM
    ql_sim_move((long)kind);
#else
    sim_move_c(kind);
#endif
}

/* MV5: con la nave viva se marca y se dibuja en el radar (SCAN); si explota o ya no esta, se quita la marca */
static void mv5(void)
{
    if (inwk[31] & 0xA0) { inwk[31] = (u8)(inwk[31] & 0xEF); return; }
    inwk[31] = (u8)(inwk[31] | 0x10);
    space_scan(ztype);
}

void sim_mveit(void)
{
    u8 a, max;
    if (!(inwk[31] & 0xA0)) {
        if (((mcnt ^ move_xsav) & 15) == 0) sim_tidy();
        if (ztype & 0x80) {                      /* planeta y sol (MV40) */
            int kind = ((ztype & 0x81) == 0x81) ? SIM_SUN : SIM_PLAN;
            sim_move(kind);
            if (kind != SIM_SUN) mv5();
            return;
        }
        if ((inwk[32] & 0x80) && (ztype == SHIPT_MISSILE || ((mcnt ^ move_xsav) & 7) == 0))
            if (move_tactics_hook) move_tactics_hook();
    }
    space_scan(ztype);                           /* borra la nave del radar */
    sim_move(SIM_SHIP);
    a = (u8)(inwk[27] + inwk[28]);               /* velocidad += aceleracion, entre 0 y la maxima del plano */
    if (a & 0x80) a = 0;
    max = ship_bp_for(ztype)[15];
    if (a >= max) a = max;
    inwk[27] = a; inwk[28] = 0;
    mv5();
}

/* ---------------------------------------------------------------- normalizacion y TIDY */

unsigned long sim_isqrt(unsigned long n)
{
    unsigned long res = 0, bit = 0x40000000UL;
    while (bit > n) bit >>= 2;
    while (bit) {
        if (n >= res + bit) { n -= res + bit; res = (res >> 1) + bit; }
        else res >>= 1;
        bit >>= 2;
    }
    return res;
}

/* v = v * SIM_ONE / |v|; con |v| < 1024 (vector degenerado) no cambia */
void sim_norm16_c(short *v)
{
    unsigned long m[3], sq, len, q;
    int i;
    for (i = 0; i < 3; i++) m[i] = (unsigned long)(v[i] < 0 ? -(long)v[i] : (long)v[i]);
    sq = m[0] * m[0] + m[1] * m[1] + m[2] * m[2];
    len = sim_isqrt(sq);
    if (len < 1024) return;
    for (i = 0; i < 3; i++) {
        q = m[i] * SIM_ONE / len;
        v[i] = (short)(v[i] < 0 ? -(long)q : (long)q);
    }
}

void sim_norm16(short *v)
{
#ifdef ASM_SIM
    ql_sim_norm(v);
#else
    sim_norm16_c(v);
#endif
}

/* TIDY: morro unitario; techo unitario y perpendicular al morro (Gram-Schmidt); lado = techo x morro. Sin perder los bytes bajos */
void sim_tidy_c(void)
{
    short n[3], r[3];
    long d, k;
    int i;
    for (i = 0; i < 3; i++) { n[i] = (short)vec_get(inwk + 9 + 2 * i); r[i] = (short)vec_get(inwk + 15 + 2 * i); }
    sim_norm16_c(n);
    sim_norm16_c(r);
    d = (long)n[0] * r[0] + (long)n[1] * r[1] + (long)n[2] * r[2];
    k = divone(d);
    for (i = 0; i < 3; i++) r[i] = (short)clamp16((long)r[i] - divone(k * n[i]));
    sim_norm16_c(r);
    for (i = 0; i < 3; i++) { vec_put(inwk + 9 + 2 * i, n[i]); vec_put(inwk + 15 + 2 * i, r[i]); }
    vec_put(inwk + 21, divone((long)r[1] * n[2] - (long)r[2] * n[1]));
    vec_put(inwk + 23, divone((long)r[2] * n[0] - (long)r[0] * n[2]));
    vec_put(inwk + 25, divone((long)r[0] * n[1] - (long)r[1] * n[0]));
}

void sim_tidy(void)
{
#ifdef ASM_SIM
    ql_sim_tidy();
#else
    sim_tidy_c();
#endif
}

/* ---------------------------------------------------------------- TAS2 y HITCH */

/* TAS2: XX15 = vector unitario (96 = 1.0) hacia K3 (lo, hi, signo por eje; el byte de signo solo aporta el signo, como en TAS2) */
u8 sim_tas2(void)
{
    unsigned long m[3], mx = 0;
    short v[3];
    int i;
    for (i = 0; i < 3; i++) {
        m[i] = ((unsigned long)zk3[3 * i + 1] << 8) | zk3[3 * i];
        if (m[i] > mx) mx = m[i];
    }
    if (mx == 0) {
        for (i = 0; i < 3; i++) zx15[i] = (u8)(zk3[3 * i + 2] & 0x80);
        return zx15[2];
    }
    if (mx > 32767UL) { for (i = 0; i < 3; i++) m[i] >>= 1; mx >>= 1; }
    while (mx < 16384UL) { for (i = 0; i < 3; i++) m[i] <<= 1; mx <<= 1; }
    for (i = 0; i < 3; i++) v[i] = (short)((zk3[3 * i + 2] & 0x80) ? -(long)m[i] : (long)m[i]);
    sim_norm16(v);
    for (i = 0; i < 3; i++) {
        long a = v[i] < 0 ? -(long)v[i] : (long)v[i];
        zx15[i] = (u8)(((a + 128) >> 8) | (zk3[3 * i + 2] & 0x80));
    }
    return zx15[2];
}

/* SPS1 / SPS4 con el TAS2 propio. TACTICS, DOCKIT y el cono de atraque siguen con el TAS2 del original (ship_math.c): sus
   umbrales estan ajustados a lo que devuelve (ver docs/SIMULACION.md) */
void sim_sps(u8 station)
{
    int x;
    if (station) { for (x = 0; x < 9; x++) zk3[x] = ks[NI + x]; }
    else { for (x = 0; x < 9; x += 3) sm_sps3((u8)x); }
    sim_tas2();
}

/* HITCH: delante (z >= 0 y < 65536), no planeta ni sol, no explotando, |x| y |y| < 256 y x^2 + y^2 <= area del plano */
u8 sim_hitch(void)
{
    unsigned long d;
    if (inwk[8] || (ztype & 0x80) || (inwk[31] & 0x20) || inwk[1] || inwk[4]) return 0;
    d = (unsigned long)EM_MUL8(inwk[0], inwk[0]) + EM_MUL8(inwk[3], inwk[3]);
    return (u8)(d <= (((unsigned long)zxx0[2] << 8) | zxx0[1]));
}
