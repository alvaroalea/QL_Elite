/* Polvo estelar propio (solo estetico; algoritmo en docs/ESTRELLAS.md). Con ASM_DUST el paso de cada fotograma va en ensamblador
   (ql_dust.asm), que hace exactamente lo mismo que dust_step_c (tools/test_dustasm.py lo comprueba byte a byte).
   Unidades: x, y, z en 1/128 de punto (FX = 7). Desplazamientos a la derecha de valores con signo: aritmeticos (gcc y c68). */
#include "stars.h"
#include "space.h"
#include "state.h"

#define FX 7
#define PX(v) ((long)(v) << FX)
#define ABSL(v) ((v) < 0 ? -(v) : (v))

u8 stars_nostm = NOST;
struct dust_p dust_p[NOST];
unsigned short dust_seed = 0xACE1;
#ifdef DEBUG
u8 stars_dbg_nodraw = 0;                 /* DEBUG (SHIFT-D): 1 = las estrellas se mueven pero no se pintan */
#endif
static u8 speed;                         /* DELTA */

/* xorshift de 16 bits (7, 9, 8): periodo 65535; devuelve el byte bajo */
static long rnd(void)
{
    unsigned s = dust_seed;
    s ^= (s << 7) & 0xFFFFU;
    s ^= s >> 9;
    s ^= (s << 8) & 0xFFFFU;
    dust_seed = (unsigned short)s;
    return (long)(s & 255U);
}

/* byte signo-magnitud (bit 7 = signo) -> valor con signo */
static long sm(long r) { long m = r & 127; return (r & 128) ? -m : m; }

/* XOR de una particula: columna sx, fila row de la vista (+ yoff), tamano segun la distancia zz como gfx_dust: zz < 80 2 x 3,
   zz < 128 1 x 2, si no 1 punto; esquina inferior izquierda en (sx, row); se recorta cada punto a la pantalla (0..255) */
static void plot(const long *blk, long sx, long row, long zz)
{
    long w = 1, h = 1, i, j, py;
    unsigned m;
    u8 *p;
    if (zz < 80) { w = 2; h = 3; }
    else if (zz < 128) h = 2;
    row += blk[DB_YOFF];
    for (i = 0; i < w; i++, sx++) {
        if (sx < 0 || sx > 255) continue;
        m = (unsigned)blk[DB_MASK] >> (2 * (sx & 3));
        for (j = 0, py = row; j < h; j++, py--) {
            if (py < 0 || py > 255) continue;
            p = screen + py * 128L + (sx >> 2) * 2;
            p[0] ^= (u8)(m >> 8);
            p[1] ^= (u8)m;
        }
    }
}

/* Dibuja la particula en su posicion si cae en la vista y apunta donde (zz = 0 si no se dibuja) */
static void place(const long *blk, struct dust_p *p)
{
    long sx = 128 + ((long)p->x >> FX), row = blk[DB_CY] - ((long)p->y >> FX), zz = (long)p->z >> FX;
    p->zz = 0;
    if (blk[DB_NODRAW] || row < 1 || row >= blk[DB_CH]) return;
    p->sx = (short)sx; p->sy = (short)row; p->zz = (short)(zz + 1);
    plot(blk, sx, row, zz);
}

void dust_step_c(const long *blk)
{
    long view = blk[DB_VIEW], n = blk[DB_N], dz = blk[DB_DZ], sa = blk[DB_SA], sb = blk[DB_SB], i;
    for (i = 0; i < n; i++) {
        struct dust_p *p = &dust_p[i];
        long x = p->x, y = p->y, z = p->z, zd, f, r;
        if (p->zz) { plot(blk, p->sx, p->sy, p->zz - 1); p->zz = 0; }       /* borra la vieja */
        zd = z < 1024 ? 1024 : z;
        if (view == 0) {                                       /* delante: se alejan del centro y se acercan */
            f = (dz << 8) / zd;
            z -= dz;
            x += (x * f) >> 8;
            y += (y * f) >> 8;
            if (ABSL(x) >= PX(120) || ABSL(y) >= PX(120)) goto kill_front;
            y -= (sa * x) >> 8;                                /* alabeo: giro alrededor del centro */
            x += (sa * y) >> 8;
            y -= sb << FX;                                     /* cabeceo: desplazamiento vertical */
            if (ABSL(x) >= PX(120) || ABSL(y) >= PX(120) || z < PX(16)) goto kill_front;
        } else if (view == 1) {                                /* detras: hacia el centro y se alejan */
            f = (dz << 8) / zd;
            x -= (x * f) >> 8;
            y -= (y * f) >> 8;
            z += dz;
            y += (sa * x) >> 8;
            x -= (sa * y) >> 8;
            y += sb << FX;
            if (ABSL(y) >= PX(110) || ABSL(x) >= PX(127) || z >= PX(160)) {
                z = PX((rnd() & 127) + 10);                    /* renace cerca, en un borde */
                r = rnd();
                if (r & 1) { x = PX(sm(rnd())); y = PX((r & 128) ? -115 : 115); }
                else { x = PX((r & 128) ? -126 : 126); y = PX(sm(rnd())); }
            }
        } else {                                               /* lados: de lado a lado, sin cambiar z */
            long m = (dz << 12) / zd, sa2 = (view == 3) ? -sa : sa;
            if (view == 3) x += m; else x -= m;
            x += (sb * y) >> 8;                                /* cabeceo: giro */
            y -= (sb * x) >> 8;
            y += sa2 << FX;                                    /* alabeo: desplazamiento vertical */
            if (ABSL(x) + m >= PX(127)) {                      /* sale por un lado: entra por el otro */
                y = PX(sm(rnd()));
                x = PX((view == 3) ? -115 : 115);
                z = PX(rnd() | 8);
            } else if (ABSL(y) >= PX(116)) {                   /* sale por arriba o abajo: entra por el otro */
                x = PX(sm(rnd()));
                y = PX((sa2 < 0) ? 110 : -110);
                z = PX(rnd() | 8);
            }
        }
        goto store;
kill_front:                                                    /* renace lejos, en cualquier sitio */
        x = PX(sm(rnd() | 8));
        y = PX(sm(rnd() | 4));
        z = PX(rnd() | 144);
store:
        p->x = (short)x; p->y = (short)y; p->z = (short)z;
        place(blk, p);
    }
}

static long sgn7(u8 v) { long m = v & 0x7F; return (v & 0x80) ? -m : m; }

void dust_params(long *blk, u8 view)
{
    long d = speed > 63 ? 63 : speed;
    u8 cc = gfx_ccode(C_WHITE);
    blk[DB_VIEW] = view;
    blk[DB_N] = stars_nostm > NOST ? NOST : stars_nostm;
    blk[DB_DZ] = d * 32;
    blk[DB_SA] = sgn7(alpha);
    blk[DB_SB] = sgn7(beta);
    blk[DB_CY] = view_native ? 80 : 68;
    blk[DB_CH] = clip_h;
    blk[DB_SCR] = (long)screen;
    blk[DB_MASK] = ((long)(GFX_GM(cc) & 0xC0) << 8) | (GFX_RM(cc) & 0xC0);
#ifdef DEBUG
    blk[DB_NODRAW] = stars_dbg_nodraw;
#else
    blk[DB_NODRAW] = 0;
#endif
    blk[DB_PART] = (long)dust_p;
    blk[DB_SEED] = (long)&dust_seed;
    blk[DB_YOFF] = gfx_yoff_get();
}

void stars_set_speed(u8 delta) { speed = delta; }

#ifdef ASM_DUST
extern void ql_dust(long *blk);          /* ql_dust.asm */
#endif

void stars_update(u8 view)
{
    long blk[DB_SIZE];
    dust_params(blk, view);
#ifdef ASM_DUST
    ql_dust(blk);
#else
    dust_step_c(blk);
#endif
}

void stars_new(void)
{
    long blk[DB_SIZE], i;
    dust_params(blk, 0);
    for (i = 0; i < blk[DB_N]; i++) {
        struct dust_p *p = &dust_p[i];
        p->z = (short)PX(rnd() | 8);
        p->x = (short)PX(sm(rnd()));
        p->y = (short)PX(sm(rnd()));
        place(blk, p);
    }
}

void stars_flip(void)
{
    long blk[DB_SIZE], i;
    short t;
    dust_params(blk, 0);
    for (i = 0; i < blk[DB_N]; i++) {
        struct dust_p *p = &dust_p[i];
        t = p->x; p->x = p->y; p->y = t;
        place(blk, p);
    }
}

void stars_draw_all(void)
{
    long blk[DB_SIZE], i;
    dust_params(blk, 0);
    for (i = 0; i < blk[DB_N]; i++)
        if (dust_p[i].zz) plot(blk, dust_p[i].sx, dust_p[i].sy, dust_p[i].zz - 1);
}
