/* Contorno del planeta: elipse de semiejes rx, ry = 1,2 rx como poligonal de 32 lados (16 con rx < 64, 8 con rx < 16), P(t) = c + (rx cos t,
   ry sin t); antes se dibujaba fila a fila con la tabla de tramos (gfx_ell_update), que cuando el planeta se mueve costaba ~2.500 ciclos por
   fila (unos 4 tramos por fila: ~350 ciclos por punto que cambia); una linea cuesta ~100 por punto. Ver docs/PLANETA.md.
   Meridianos y crater del planeta (PL9 partes 2 y 3, PLS1..PLS5 y PLS22 de Elite-A; el Apple II solo tiene el circulo). Con el planeta
   entero en pantalla (K < 256) y radio >= 6, el tipo 128 lleva dos semielipses (meridianos a 90 grados entre si, la mitad que da la
   cara) y el tipo 130 un crater (elipse completa desplazada, solo si roofv_z >= 0). Cada figura es un centro y dos vectores de pantalla
   u, w: P(t) = c + u cos t + w sin t (t en 1/64 de vuelta, y invertida). Son poligonales de 64/STP segmentos (STP = 2, 4 u 8 segun el
   radio) que se dibujan en XOR con recorte; el borrado repite exactamente los mismos segmentos. Al cambiar de fotograma se sustituye
   segmento a segmento (los iguales no se tocan), asi no desaparece la figura entera. Cada segmento no incluye su punto final (lo pone
   el siguiente; en XOR el vertice compartido se borraria): se dibuja la linea entera y se vuelve a pintar el punto final.
   Esta version en C es la referencia exacta de ql_arcs.asm (tools/test_arcsasm.py las compara byte a byte). Ver docs/PLANETA.md. */
#include "arcs.h"
#include "lines.h"
#include "emath.h"
#include "sne_table.h"
#include "state.h"

#define NAT_BOT 159                              /* ultima linea de la vista nativa */

short arcs_state[AS_SIZE];

/* ---------------------------------------------------------------- calculo */

static long comp(const u8 *w, int off)          /* componente de INWK (signo y modulo) de -24576 a 24576 */
{
    long v = ((long)(w[off + 1] & 0x7F) << 8) | w[off];
    return (w[off + 1] & 0x80) ? -v : v;
}

static long sn(const u8 *sne, int i)            /* sin(i / 64 vueltas) * 256 (maximo 255) */
{
    i &= 63;
    return i < 32 ? (long)sne[i] : -(long)sne[i - 32];
}

static long floor4096(long a) { return a >= 0 ? a / 4096 : -((-a + 4095) / 4096); }

const u8 arcs_attab[33] = { 0,0,1,1,1,2,2,2,2,3,3,3,4,4,4,4,5,5,5,5,6,6,6,6,7,7,7,7,7,7,8,8,8 };

static int atan64(const u8 *tab, long a, long b)  /* angulo (1/64 de vuelta) del vector (a, b) = ARCTAN + los cuadrantes de PLS4 */
{
    long ax = a < 0 ? -a : a, ay = b < 0 ? -b : b;
    int t;
    if (ax == 0 && ay == 0) return 0;
    if (ay <= ax) t = tab[(ay * 32 + ax / 2) / ax];
    else t = 16 - tab[(ax * 32 + ay / 2) / ay];
    if (a >= 0) return b >= 0 ? t : (64 - t) & 63;
    return b >= 0 ? 32 - t : 32 + t;
}

/* poligonal en p (pares x, y) de t0 con n segmentos de paso stp; vectores en 1/16 de punto; devuelve los puntos */
static int poly(short *p, const u8 *sne, long cx, long cy, long ux, long uy, long wx, long wy, int t0, int n, int stp)
{
    int i;
    for (i = 0; i <= n; i++) {
        long s = sn(sne, t0 + i * stp), c = sn(sne, t0 + i * stp + 16);
        p[2 * i] = (short)(cx + floor4096(ux * c + wx * s + 2048));
        p[2 * i + 1] = (short)(cy - floor4096(uy * c + wy * s + 2048));
    }
    return n + 1;
}

void arcs_prep_c(long *blk)
{
    int type = (int)blk[0], rx = (int)blk[3], stp, t0;
    long cx = blk[1], cy = blk[2], k = blk[3], kv = blk[4];
    const u8 *w = (const u8 *)blk[6], *sne = (const u8 *)blk[7], *tab = (const u8 *)blk[9];
    short *st = (short *)blk[8];
    long nx, ny, rxv, ryv, sx, sy;
    st[AS_PN(0)] = st[AS_PN(1)] = 0;
    stp = rx >= 64 ? 2 : (rx >= 16 ? 4 : 8);                                     /* contorno */
    st[AS_PN(2)] = (short)poly(st + AS_NEW(2), sne, cx, cy, k * 16, 0, 0, kv * 16, 0, 64 / stp, stp);
    stp = rx >= 64 ? 2 : (rx >= 32 ? 4 : 8);
    if (blk[5] != 0) return;
    if (type == 128) {
        if (rx < 6) return;
        nx = comp(w, 9) * k / 1536; ny = comp(w, 11) * kv / 1536;               /* nosev */
        rxv = comp(w, 15) * k / 1536; ryv = comp(w, 17) * kv / 1536;            /* roofv */
        sx = comp(w, 21) * k / 1536; sy = comp(w, 23) * kv / 1536;              /* sidev */
        t0 = (atan64(tab, comp(w, 13), comp(w, 19)) - 16) & 63;                       /* z de nosev cos t + roofv sin t >= 0 */
        st[AS_PN(0)] = (short)poly(st + AS_NEW(0), sne, cx, cy, nx, ny, rxv, ryv, t0, 32 / stp, stp);
        t0 = (atan64(tab, comp(w, 13), comp(w, 25)) - 16) & 63;
        st[AS_PN(1)] = (short)poly(st + AS_NEW(1), sne, cx, cy, nx, ny, sx, sy, t0, 32 / stp, stp);
    } else {
        if (w[20] & 0x80) return;                                               /* crater en la cara oculta */
        cx += comp(w, 15) * k * 222 / 6291456L;
        cy -= comp(w, 17) * kv * 222 / 6291456L;
        nx = comp(w, 9) * k / 3072; ny = comp(w, 11) * kv / 3072;               /* nosev / 2 */
        sx = comp(w, 21) * k / 3072; sy = comp(w, 23) * kv / 3072;              /* sidev / 2 */
        st[AS_PN(0)] = (short)poly(st + AS_NEW(0), sne, cx, cy, nx, ny, sx, sy, 0, 64 / stp, stp);
    }
}

/* ---------------------------------------------------------------- dibujo */

static short *S;
static u8 colr;

static int clip(int *x1, int *y1, int *x2, int *y2)    /* Cohen-Sutherland a 0..255 x 0..NAT_BOT; 0 si no se ve nada */
{
    int c1, c2, c, x = 0, y = 0;
#define ARC_CODE(px, py) (((px) < 0) | (((px) > 255) << 1) | (((py) < 0) << 2) | (((py) > NAT_BOT) << 3))
    c1 = ARC_CODE(*x1, *y1); c2 = ARC_CODE(*x2, *y2);
    for (;;) {
        if (!(c1 | c2)) return 1;
        if (c1 & c2) return 0;
        c = c1 ? c1 : c2;
        if (c & 1)      { y = *y1 + (int)((long)(*y2 - *y1) * (0 - *x1) / (*x2 - *x1)); x = 0; }
        else if (c & 2) { y = *y1 + (int)((long)(*y2 - *y1) * (255 - *x1) / (*x2 - *x1)); x = 255; }
        else if (c & 4) { x = *x1 + (int)((long)(*x2 - *x1) * (0 - *y1) / (*y2 - *y1)); y = 0; }
        else            { x = *x1 + (int)((long)(*x2 - *x1) * (NAT_BOT - *y1) / (*y2 - *y1)); y = NAT_BOT; }
        if (c == c1) { *x1 = x; *y1 = y; c1 = ARC_CODE(x, y); }
        else         { *x2 = x; *y2 = y; c2 = ARC_CODE(x, y); }
    }
}

/* Linea propia del modo 8 (aline en ql_arcs.asm): de (x1, y1) hacia (x2, y2) sin reordenar los extremos, un punto por cada paso del eje
   mayor (con empate, el x), error inicial = mitad del eje mayor; dibuja max(|dx|, |dy|) puntos, mas el final si last = 1. Borrar = repetir
   la misma llamada (mismos extremos, mismo orden) */
static void aline8(int x1, int y1, int x2, int y2, int last, u8 c)
{
    int dx = x2 - x1, dy = y2 - y1, sx = dx < 0 ? -1 : 1, sy = dy < 0 ? -1 : 1, adx = dx < 0 ? -dx : dx, ady = dy < 0 ? -dy : dy, n, e;
    if (adx >= ady) {
        n = adx + last; e = adx / 2;
        while (n-- > 0) { gfx_xor_pixel(x1, y1, c); e -= ady; if (e < 0) { e += adx; y1 += sy; } x1 += sx; }
    } else {
        n = ady + last; e = ady / 2;
        while (n-- > 0) { gfx_xor_pixel(x1, y1, c); e -= adx; if (e < 0) { e += ady; x1 += sx; } y1 += sy; }
    }
}

static void seg(int x1, int y1, int x2, int y2)        /* un segmento en XOR sin su punto final (con el, si se recorto) */
{
    int ex = x2, ey = y2;
    if (clip(&x1, &y1, &x2, &y2)) {
        if (!gfx_m4) { aline8(x1, y1, x2, y2, !(x2 == ex && y2 == ey), colr); return; }
        loin_draw((u8)x1, (u8)y1, (u8)x2, (u8)y2, colr);                       /* modo 4: ql_line a los 512 puntos */
        if (x2 == ex && y2 == ey) loin_draw((u8)x2, (u8)y2, (u8)x2, (u8)y2, colr);   /* y se quita el final si no se recorto */
    }
}

static void poly_erase(int k)
{
    short *p = S + AS_OLD(k);
    int i, n = S[AS_N(k)];
    for (i = 0; i + 1 < n; i++) seg(p[2 * i], p[2 * i + 1], p[2 * i + 2], p[2 * i + 3]);
    S[AS_N(k)] = 0;
}

static void commit_poly(int k)
{
    short *o = S + AS_OLD(k), *q = S + AS_NEW(k);
    int n = S[AS_PN(k)] - 1, i, same;
    if (n < 0) { poly_erase(k); return; }
    same = (S[AS_N(k)] == n + 1);
    if (!same) poly_erase(k);
    for (i = 0; i < n; i++) {
        if (same && q[2 * i] == o[2 * i] && q[2 * i + 1] == o[2 * i + 1] && q[2 * i + 2] == o[2 * i + 2] && q[2 * i + 3] == o[2 * i + 3])
            continue;
        if (same) seg(o[2 * i], o[2 * i + 1], o[2 * i + 2], o[2 * i + 3]);    /* borra el viejo */
        seg(q[2 * i], q[2 * i + 1], q[2 * i + 2], q[2 * i + 3]);              /* y dibuja el nuevo */
    }
    for (i = 0; i <= n; i++) { o[2 * i] = q[2 * i]; o[2 * i + 1] = q[2 * i + 1]; }
    S[AS_N(k)] = (short)(n + 1);
}

void arcs_commit_c(long *blk)
{
    u8 col = (u8)blk[1];
    S = (short *)blk[0];
    if ((S[0] | S[1] | S[2]) && S[AS_COL] != col) {      /* otro color: se borran con el suyo */
        colr = (u8)S[AS_COL]; poly_erase(0); poly_erase(1); poly_erase(2);
    }
    S[AS_COL] = col;
    colr = col;
    commit_poly(2);                                      /* el contorno y luego meridianos o crater */
    commit_poly(0);
    commit_poly(1);
}

/* ---------------------------------------------------------------- entradas */

void arcs_prep(u8 type, int cx, int cy, int rx, int ry)
{
    static long blk[10];
    blk[0] = type; blk[1] = cx; blk[2] = cy; blk[3] = rx; blk[4] = ry; blk[5] = zK[1];
    blk[6] = (long)inwk; blk[7] = (long)em_sne; blk[8] = (long)arcs_state; blk[9] = (long)arcs_attab;
#ifdef ASM_ARCS
    ql_arcs_prep(blk);
#else
    arcs_prep_c(blk);
#endif
}

void arcs_commit(u8 col)
{
    static long blk[3];
    blk[0] = (long)arcs_state; blk[1] = col; blk[2] = (long)screen;
#ifdef ASM_ARCS
    ql_arcs_commit(blk);
#else
    arcs_commit_c(blk);
#endif
}

void arcs_erase(void)
{
    arcs_state[AS_PN(0)] = arcs_state[AS_PN(1)] = arcs_state[AS_PN(2)] = 0;
    arcs_commit((u8)arcs_state[AS_COL]);
}

void arcs_forget(void) { arcs_state[0] = arcs_state[1] = arcs_state[2] = 0; }

int arcs_drawn(void) { return arcs_state[AS_N(2)] != 0; }
