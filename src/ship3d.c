#include "ship3d.h"
#include "lines.h"

u8 ztype;
const u8 *zxx0;
u8 *zxx19;
u8 *zinf;
u8 zxx4, zxx13, zxx17, zxx20, zcnt, zswap, zlsnum, zlsnum2;
u8 zxx18[9];
u8 xx3[258];
u8 ship_c_in;

/* Precision propia de LL9 (mejora, no esta en el original): FMLTU y LL28 del original multiplican y dividen con logaritmos y el resultado
   sale de alogh (256 escalones de 2^(1/32), ~2,2 %): hasta 6 unidades de error sobre 255, distinto en cada vertice, y la nave "tiembla
   como gelatina" al girar. Con ship_exact = 1 la matriz, LL51 y la proyeccion usan productos y cocientes exactos redondeados, y la
   proyeccion divide X e Y de 16 bits entre Z de 16 bits sin reducirlos antes a 8 bits (LL57). El ensamblador (ql_ll9.asm) lee la misma
   variable. Las pruebas contra el 6502 se compilan sin LL9_EXACT (ship_exact = 0). Ver docs/HALLAZGOS.md */
#ifdef LL9_EXACT
u8 ship_exact = 1;
#else
u8 ship_exact = 0;
#endif

/* FMLTU: A * Q / 256 */
static u8 ll_mul(u8 a)
{
    if (!ship_exact) return em_fmltu(a);
    return (u8)((EM_MUL8(a, zQ) + 128) >> 8);
}

/* LL28: R = 256 * A / Q (A >= Q: 255 y C = 1) */
static void ll_div(u8 a)
{
    unsigned long q;
    if (!ship_exact || a >= zQ) { em_ll28(a); return; }
    em_carry = 0;
    q = (((unsigned long)a << 8) + (zQ >> 1)) / zQ;
    zR = (u8)q;
}

/* matriz XX16 (LL28 con Q = 197, 8 veces por nave): tabla de 256 * a / 197 redondeado, para no llamar a .Xuldiv en el QL */
static u8 div197[197], div197_ok;
static void ll_div197(u8 a)
{
    if (!ship_exact || a >= 197) { zQ = 197; em_ll28(a); return; }
    if (!div197_ok) {
        int i;
        for (i = 0; i < 197; i++) div197[i] = (u8)((((unsigned long)i << 8) + 98) / 197);
        div197_ok = 1;
    }
    em_carry = 0;
    zR = div197[a];
}

/* proyeccion exacta: U:R = 256 * n / z redondeado; z = 0 o cociente >= $8000: U = R = 50 (como LL84 de LL61) */
static void ll_divx(unsigned n, unsigned z)
{
    unsigned long q;
    if (z == 0) { zR = 50; zU = 50; return; }
    q = (((unsigned long)n << 8) + (z >> 1)) / z;
    if (q >= 0x8000UL) { zR = 50; zU = 50; return; }
    zR = (u8)q; zU = (u8)(q >> 8);
}

u8 ship_dbg_skip = 0;                          /* DEBUG (SHIFT-D): bit 0 = sin matematicas de LL9, bit 1 = sin dibujo de lineas */
#ifdef DEBUG
static void default_loin(void) { if (!(ship_dbg_skip & 2)) loin_draw(zx15[0], zx15[1], zx15[2], zx15[3], C_WHITE); }
#else
static void default_loin(void) { loin_draw(zx15[0], zx15[1], zx15[2], zx15[3], C_WHITE); }
#endif

void (*ship_loin_hook)(void) = default_loin;
void (*ship_doexp_hook)(void) = 0;
void (*ship_planet_hook)(void) = 0;

#define LOIN()    do { if (ship_loin_hook) ship_loin_hook(); } while (0)

/* DEBUG: el coste de dibujo de un fotograma sin las matematicas: cada linea del monton se pinta dos veces (borrar y volver a dibujar),
   como LL9 cuando dibuja la nueva y borra la vieja; la pantalla no cambia */
void ship_redraw_heap(void)
{
    u8 y = 1, n = zxx19[0];
    if ((inwk[31] & 0x28) != 0x08) return;          /* sin lineas dibujadas, o explotando (el monton guarda la nube) */
    while (y < n) {
        zx15[0] = zxx19[y]; zx15[1] = zxx19[y + 1]; zx15[2] = zxx19[y + 2]; zx15[3] = zxx19[y + 3];
        LOIN(); LOIN();
        y = (u8)(y + 4);
    }
}

#define YC2M1     (clip_h - 1)              /* Y*2-1 = 135 (159 en la vista nativa) */

/* puntero + desplazamiento de 16 bits con signo (los planos comparten datos con desplazamientos negativos) */
static const u8 *bp_ptr(u8 lo, u8 hi)
{
    long off = (long)hi * 256L + lo;
    if (off >= 32768L) off -= 65536L;
    return zxx0 + off;
}

/* ---------- LL51: producto del vector XX15 por la matriz XX16 ---------- */
#ifdef ASM_LL9
extern void ql_ll51(void);
void ship_ll51(void) { ql_ll51(); }                /* ql_ll9.asm */
#else
void ship_ll51(void)
{
    u8 x = 0, y = 0, a;
    do {
        zQ = zx15[0]; zT = ll_mul(zxx16[x]);
        zS = (u8)(zx15[1] ^ zxx16[x + 1]);
        zQ = zx15[2]; a = ll_mul(zxx16[x + 2]); zQ = a; zR = zT;
        zT = em_ll38((u8)(zx15[3] ^ zxx16[x + 3]));
        zQ = zx15[4]; a = ll_mul(zxx16[x + 4]); zQ = a; zR = zT;
        a = em_ll38((u8)(zx15[5] ^ zxx16[x + 5]));
        zx12[y] = a; zx12[y + 1] = zS;
        y = (u8)(y + 2); x = (u8)(x + 6);
    } while (x < 17);
}
#endif

/* ---------- monton de lineas ---------- */
void ship_lsclr(void)
{
    u8 y = zlsnum;
    while (y < zlsnum2) {
        zx15[0] = zxx19[y++]; zx15[1] = zxx19[y++]; zx15[2] = zxx19[y++]; zx15[3] = zxx19[y++];
        LOIN();
    }
    zxx19[0] = zlsnum;
}

void ship_lsput(void)
{
    u8 y = zlsnum, noold = (u8)(y >= zlsnum2), x;
    for (x = 3; x < 4; x--) zx12[x] = zx15[x];
    LOIN();
    zx15[0] = zxx19[y]; zxx19[y] = zx12[0]; y++;
    zx15[1] = zxx19[y]; zxx19[y] = zx12[1]; y++;
    zx15[2] = zxx19[y]; zxx19[y] = zx12[2]; y++;
    zx15[3] = zxx19[y]; zxx19[y] = zx12[3]; y++;
    zlsnum = y;
    if (noold) return;
    LOIN();
}

/* ---------- LL129, LL120, LL123, LL118: pendiente de la linea y recorte contra los bordes ---------- */
static u8 xr, yr;                              /* (Y X) devuelto por LL120/LL123 */

static u8 ll129(void)
{
    u8 a, old;
    int d;
    zQ = zx12[2];
    a = zS;
    if (a & 0x80) {
        d = 0 - (int)zR; zR = (u8)d;
        old = zS;
        zS = (u8)((old ^ 0xFF) + (d >= 0 ? 1 : 0));
        a = old;
    }
    return (u8)(a ^ zx12[3]);
}

/* entry: 0 = LL120 (multiplicar), 1 = LL123 (dividir); salta de una a otra segun T como el original */
static void ll120_123(int entry)
{
    u8 a, x, y, c, pa;
    unsigned s;
    int d;
    if (entry == 0) {
        zR = zx15[0];
        pa = ll129();
        if (zT != 0) goto ll121;
    } else {
        pa = ll129();
        if (zT != 0) goto ll122;
        goto ll121;
    }
ll122:
    x = 0; y = 0;
    c = (u8)(zS & 1); zS >>= 1; { u8 r0 = (u8)(zR & 1); zR = (u8)((zR >> 1) | (c << 7)); c = r0; }
    c = (u8)(zQ >> 7); zQ = (u8)(zQ << 1);
    if (!c) goto ll126;
ll125:
    s = (unsigned)x + zR; x = (u8)s; c = (u8)(s >> 8);
    s = (unsigned)y + zS + c; y = (u8)s;
ll126:
    c = (u8)(zS & 1); zS >>= 1; { u8 r0 = (u8)(zR & 1); zR = (u8)((zR >> 1) | (c << 7)); c = r0; }
    c = (u8)(zQ >> 7); zQ = (u8)(zQ << 1);
    if (c) goto ll125;
    if (zQ != 0) goto ll126;
    if (!(pa & 0x80)) goto ll133;
    xr = x; yr = y; return;
ll121:
    y = 0xFF; x = 0xFE;
ll130:
    c = (u8)(zR >> 7); zR = (u8)(zR << 1);
    { u8 c2 = (u8)(zS >> 7); zS = (u8)((zS << 1) | c); c = c2; }
    a = zS;
    if (!c) { if (a < zQ) { c = 0; goto ll132; } }
    /* LL131 */
    d = (int)a - zQ; c = (u8)(d >= 0); zS = (u8)d;
    d = (int)zR - 0 - (1 - c); c = (u8)(d >= 0); zR = (u8)d;
    c = 1;
ll132:
    { u8 c2 = (u8)(x >> 7); x = (u8)((x << 1) | c); c = c2; }
    { u8 c2 = (u8)(y >> 7); y = (u8)((y << 1) | c); c = c2; }
    if (c) goto ll130;
    if (pa & 0x80) { xr = x; yr = y; return; }
ll133:
    s = (unsigned)(u8)(x ^ 0xFF) + 1; x = (u8)s; c = (u8)(s >> 8);
    s = (unsigned)(u8)(y ^ 0xFF) + c; y = (u8)s;
    xr = x; yr = y;
}

static void ll118(void)
{
    u8 a, x;
    unsigned s;
    a = zx15[1];
    if (a & 0x80) {                                    /* x1 negativo: llevarlo a x = 0 */
        zS = a; ll120_123(0);
        s = (unsigned)xr + zx15[2]; zx15[2] = (u8)s;
        s = (unsigned)yr + zx15[3] + (s >> 8); zx15[3] = (u8)s;
        zx15[0] = 0; zx15[1] = 0; a = 0;
    }
    if (a != 0) {                                      /* LL119: x1 > 255: llevarlo a x = 255 */
        zS = a; zS--; ll120_123(0);
        s = (unsigned)xr + zx15[2]; zx15[2] = (u8)s;
        s = (unsigned)yr + zx15[3] + (s >> 8); zx15[3] = (u8)s;
        zx15[0] = 255; zx15[1] = 0;
    }
    a = zx15[3];                                       /* LL134 */
    if (a & 0x80) {                                    /* y1 negativo: llevarlo a y = 0 */
        zS = a; zR = zx15[2]; ll120_123(1);
        s = (unsigned)xr + zx15[0]; zx15[0] = (u8)s;
        s = (unsigned)yr + zx15[1] + (s >> 8); zx15[1] = (u8)s;
        zx15[2] = 0; zx15[3] = 0;
    }
    {                                                  /* LL135 */
        int d = (int)zx15[2] - clip_h;
        int c = (d >= 0);
        int neg;
        zR = (u8)d;
        d = (int)zx15[3] - 0 - (1 - c);
        neg = (d < 0);                                 /* antes de guardar el byte: ver nota sobre c68 -O arriba */
        zS = (u8)d;
        if (neg) return;                               /* BCC LL136 */
        ll120_123(1);
        s = (unsigned)xr + zx15[0]; zx15[0] = (u8)s;
        s = (unsigned)yr + zx15[1] + (s >> 8); zx15[1] = (u8)s;
        zx15[2] = YC2M1; zx15[3] = 0;
    }
    (void)x;
}

/* ---------- CLIP / CLIP2 ---------- */
u8 ship_clip(void)
{
    zswap = 0;
    return ship_clip2(zx15[5]);
}

u8 ship_clip2(u8 a)
{
    u8 x, c, t;
    int d, cc;
    x = YC2M1;
    a |= zx12[1];
    if (a != 0) goto ll107;
    if (x < zx12[0]) goto ll107;
    x = 0;
ll107:
    zxx13 = x;
    a = (u8)(zx15[1] | zx15[3]);
    if (a != 0) goto ll83;
    if (YC2M1 < zx15[2]) goto ll83;
    if (zxx13 != 0) goto ll108;
ll146:
    zx15[1] = zx15[2]; zx15[2] = zx15[4]; zx15[3] = zx12[0];
    return 0;
ll109:
    return 1;
ll108:
    zxx13 >>= 1;
ll83:
    if (!(zxx13 & 0x80)) goto ll115;
    if ((zx15[1] & zx15[5]) & 0x80) goto ll109;
    if ((zx15[3] & zx12[1]) & 0x80) goto ll109;
    x = (u8)(zx15[1] - 1); a = x;
    x = (u8)(zx15[5] - 1); zx12[2] = x; a |= zx12[2];
    if (!(a & 0x80)) goto ll109;
    cc = (zx15[2] >= clip_h);
    a = (u8)(zx15[3] - (1 - cc)); zx12[2] = a;
    cc = (zx12[0] >= clip_h);
    a = (u8)(zx12[1] - (1 - cc)); a |= zx12[2];
    if (!(a & 0x80)) goto ll109;
ll115:
    /* TYA; PHA: Y no se usa en este puerto */
    d = (int)zx15[4] - zx15[0]; cc = (d >= 0); zx12[2] = (u8)d;
    d = (int)zx15[5] - zx15[1] - (1 - cc); zx12[3] = (u8)d;
    d = (int)zx12[0] - zx15[2]; cc = (d >= 0); zx12[4] = (u8)d;
    d = (int)zx12[1] - zx15[3] - (1 - cc); zx12[5] = (u8)d;
    zS = (u8)(zx12[5] ^ zx12[3]);
    if (zx12[5] & 0x80) {
        d = 0 - (int)zx12[4]; cc = (d >= 0); zx12[4] = (u8)d;
        d = 0 - (int)zx12[5] - (1 - cc); zx12[5] = (u8)d;
    }
    a = zx12[3];
    if (a & 0x80) {
        d = 0 - (int)zx12[2]; cc = (d >= 0); zx12[2] = (u8)d;
        d = 0 - (int)a - (1 - cc); a = (u8)d;
    }
ll111:
    x = a;
    if (x != 0) goto ll112;
    x = zx12[5];
    if (x == 0) goto ll113;
ll112:
    c = (u8)(a & 1); a >>= 1;
    t = (u8)(zx12[2] & 1); zx12[2] = (u8)((zx12[2] >> 1) | (c << 7));
    c = (u8)(zx12[5] & 1); zx12[5] >>= 1;
    t = (u8)(zx12[4] & 1); zx12[4] = (u8)((zx12[4] >> 1) | (c << 7));
    (void)t;
    goto ll111;
ll113:
    zT = x;
    if (zx12[2] >= zx12[4]) {                          /* CMP XX12+4: C si XX12+2 >= XX12+4 */
        zQ = zx12[2]; ll_div(zx12[4]);
    } else {
        zQ = zx12[4]; ll_div(zx12[2]);
        zT--;
    }
    /* LL116 */
    zx12[2] = zR; zx12[3] = zS;
    a = zxx13;
    if (a != 0 && !(a & 0x80)) goto llx117;            /* BEQ LL138; BPL LLX117 */
    ll118();                                           /* LL138 */
    if (!(zxx13 & 0x80)) goto ll124;
    if ((zx15[1] | zx15[3]) != 0) goto ll137;          /* LL117 */
    if (zx15[2] >= clip_h) goto ll137;
llx117:
    x = zx15[0]; zx15[0] = zx15[4]; zx15[4] = x;
    a = zx15[5]; x = zx15[1]; zx15[5] = x; zx15[1] = a;
    x = zx15[2]; zx15[2] = zx12[0]; zx12[0] = x;
    a = zx12[1]; x = zx15[3]; zx12[1] = x; zx15[3] = a;
    ll118();
    zswap--;
ll124:
    goto ll146;
ll137:
    return 1;
}

/* ---------- SHPPT: nave lejana, un punto ---------- */
static void shpt(u8 a)
{
    unsigned s;
    zx15[1] = a; zx15[3] = a;
    zx15[0] = zk3[0];
    s = (unsigned)zk3[0] + 3;
    zx15[2] = (s > 255) ? 255 : (u8)s;
    ship_lsput();
}

void ship_shppt(void)
{
    u8 a;
    sm_proj();
    a = (u8)(sm_a | zk3[1]);
    if (a == 0 && zk4[0] < clip_h - 2) {
        shpt(zk4[0]);
        shpt((u8)(zk4[0] + 1));
        inwk[31] |= 0x08;
    } else {
        inwk[31] &= 0xF7;
    }
    ship_lsclr();
}

/* NOTA c68 -O (verificado ejecutando el codigo de c68 bajo qemu, ver tools/c68_check): en `zx15[0] = (u8)d; cc = (d >= 0);`
   el optimizador usa los flags del move.b del byte para el sge, no los de la palabra d, y el resultado es erroneo cuando el
   byte sale positivo con d negativo. Por eso en todo el codigo cc se calcula ANTES de guardar el byte. */
/* ---------- LL9 ---------- */
static void ee51(void)
{
    if ((inwk[31] & 0x08) == 0) return;
    inwk[31] &= 0xF7;
    ship_lsclr();
}

/* LL86..LL88 (las caras visibles de la nave, en XX2): v = datos de las caras del plano. Version en C (referencia de ql_ll9_faces) */
void ship_ll9_faces_c(const u8 *v)
{
    u8 a, x, y;
    y = 0;
ll86:
    zx12[1] = v[y];
    if ((v[y] & 0x1F) >= zxx4) goto ll87;
    xx2[y >> 2] = 255;
    y = (u8)(y + 4);
    goto ll88;
ll87:
    zx12[3] = (u8)(zx12[1] << 1); zx12[5] = (u8)(zx12[3] << 1);
    y++; zx12[0] = v[y];
    y++; zx12[2] = v[y];
    y++; zx12[4] = v[y];
    x = zxx17;
    if (x < 4) goto ll92;
    zx15[0] = zxx18[0]; zx15[1] = zxx18[2]; zx15[2] = zxx18[3];
    zx15[3] = zxx18[5]; zx15[4] = zxx18[6]; zx15[5] = zxx18[8];
    goto ll89;
ovflw:
    zxx18[0] >>= 1; zxx18[6] >>= 1; zxx18[3] >>= 1;
    x = 1;
ll92:
    zx15[0] = zx12[0]; zx15[2] = zx12[2];
    a = zx12[4];
    {
        u8 n = x;
        while (n > 0) { zx15[0] >>= 1; zx15[2] >>= 1; a >>= 1; n--; }
    }
    zR = a; zS = zx12[5]; zQ = zxx18[6];
    a = em_ll38(zxx18[8]);
    if (em_carry) goto ovflw;
    zx15[4] = a; zx15[5] = zS;
    zR = zx15[0]; zS = zx12[1]; zQ = zxx18[0];
    a = em_ll38(zxx18[2]);
    if (em_carry) goto ovflw;
    zx15[0] = a; zx15[1] = zS;
    zR = zx15[2]; zS = zx12[3]; zQ = zxx18[3];
    a = em_ll38(zxx18[5]);
    if (em_carry) goto ovflw;
    zx15[2] = a; zx15[3] = zS;
ll89:
    zQ = zx12[0]; a = ll_mul(zx15[0]); zT = a;
    zS = (u8)(zx12[1] ^ zx15[1]);
    zQ = zx12[2]; a = ll_mul(zx15[2]); zQ = a; zR = zT;
    zT = em_ll38((u8)(zx12[3] ^ zx15[3]));
    zQ = zx12[4]; a = ll_mul(zx15[4]); zQ = a; zR = zT;
    a = em_ll38((u8)(zx15[5] ^ zx12[5]));
    x = (u8)(y >> 2);
    if (!(zS & 0x80)) a = 0;
    xx2[x] = a;
    y++;
ll88:
    if (y >= zxx20) return;
    goto ll86;
}

/* LL48..LL50 (proyeccion de los vertices visibles a XX3). Version en C (referencia de ql_ll9_verts) */
void ship_ll9_verts_c(void)
{
    u8 a, c, x, y, t;
    int d, cc;
    unsigned s, ex_y = 0, ex_z = 0;
    const u8 *v;
    v = zxx0 + 20;
    y = 0; zcnt = 0;
ll48:
    zxx17 = y;
    zx15[0] = v[y]; y++;
    zx15[2] = v[y]; y++;
    zx15[4] = v[y]; y++;
    t = v[y]; zT = t;
    if ((t & 0x1F) < zxx4) goto ll50;
    y++; a = v[y]; zP = a;
    if (xx2[a & 0x0F] != 0) goto ll49;
    if (xx2[a >> 4] != 0) goto ll49;
    y++; a = v[y]; zP = a;
    if (xx2[a & 0x0F] != 0) goto ll49;
    if (xx2[a >> 4] != 0) goto ll49;
    goto ll50;
ll49:
    zx15[1] = t; zx15[3] = (u8)(t << 1); zx15[5] = (u8)(zx15[3] << 1);
    ship_ll51();
    zx15[2] = inwk[2];
    if (((inwk[2] ^ zx12[1]) & 0x80)) goto ll52;
    s = (unsigned)zx12[0] + inwk[0]; zx15[0] = (u8)s;
    s = (unsigned)inwk[1] + (s >> 8); zx15[1] = (u8)s;
    goto ll53;
ll52:
    d = (int)inwk[0] - zx12[0]; cc = (d >= 0); zx15[0] = (u8)d;
    d = (int)inwk[1] - 0 - (1 - cc); cc = (d >= 0); zx15[1] = (u8)d;
    if (cc) goto ll53;
    zx15[1] = (u8)(zx15[1] ^ 0xFF);
    d = 1 - (int)zx15[0] - 1; cc = (d >= 0); zx15[0] = (u8)d;   /* LDA #1; SBC XX15 con C = 0 */
    if (cc) zx15[1]++;
    zx15[2] ^= 0x80;
ll53:
    zx15[5] = inwk[5];
    if (((inwk[5] ^ zx12[3]) & 0x80)) goto ll54;
    s = (unsigned)zx12[2] + inwk[3]; zx15[3] = (u8)s;
    s = (unsigned)inwk[4] + (s >> 8); zx15[4] = (u8)s;
    goto ll55;
ll54:
    d = (int)inwk[3] - zx12[2]; cc = (d >= 0); zx15[3] = (u8)d;
    d = (int)inwk[4] - 0 - (1 - cc); cc = (d >= 0); zx15[4] = (u8)d;
    if (cc) goto ll55;
    zx15[4] = (u8)(zx15[4] ^ 0xFF);
    s = (unsigned)(u8)(zx15[3] ^ 0xFF) + 1; zx15[3] = (u8)s; cc = (int)(s >> 8);
    zx15[5] ^= 0x80;
    if (cc) zx15[4]++;
ll55:
    if (zx12[5] & 0x80) goto ll56;
    s = (unsigned)zx12[4] + inwk[6]; zT = (u8)s;
    zU = (u8)((unsigned)inwk[7] + (s >> 8));
    goto ll57;
ll56:
    d = (int)inwk[6] - zx12[4]; cc = (d >= 0); zT = (u8)d;
    d = (int)inwk[7] - 0 - (1 - cc); cc = (d >= 0); zU = (u8)d;
    if (!cc) goto ll140;
    if (zU != 0) goto ll57;
    if (zT >= 4) goto ll57;
ll140:
    zU = 0; zT = 4;
ll57:
    if (ship_exact) {                                      /* proyeccion exacta con los 16 bits */
        ex_y = ((unsigned)zx15[4] << 8) | zx15[3];
        ex_z = ((unsigned)zU << 8) | zT;
        ll_divx(((unsigned)zx15[1] << 8) | zx15[0], ex_z);
        goto ll69b;
    }
    if ((zU | zx15[1] | zx15[4]) == 0) goto ll60;
    c = (u8)(zx15[1] & 1); zx15[1] >>= 1; zx15[0] = (u8)((zx15[0] >> 1) | (c << 7));
    c = (u8)(zx15[4] & 1); zx15[4] >>= 1; zx15[3] = (u8)((zx15[3] >> 1) | (c << 7));
    c = (u8)(zU & 1); zU >>= 1; zT = (u8)((zT >> 1) | (c << 7));
    goto ll57;
ll60:
    zQ = zT;
    if (zx15[0] < zQ) goto ll69;
    em_ll61(zx15[0]);
    goto ll69b;
ll69:
    em_ll28(zx15[0]);
ll69b:
    x = zcnt;
    if (zx15[2] & 0x80) goto ll62;
    s = (unsigned)zR + 128; xx3[x] = (u8)s; x++;
    xx3[x] = (u8)((unsigned)zU + (s >> 8));
    goto ll66;
ll62:
    d = 128 - (int)zR; cc = (d >= 0); xx3[x] = (u8)d; x++;
    xx3[x] = (u8)(0 - (int)zU - (1 - cc));
ll66:
    y = x;                                                 /* TXA; PHA */
    if (ship_exact) { ll_divx(ex_y, ex_z); goto ll68; }
    zU = 0; zQ = zT;
    if (zx15[3] < zQ) goto ll67;
    em_ll61(zx15[3]);
    goto ll68;
ll67:
    em_ll28(zx15[3]);
ll68:
    if (view_yscale) {                                     /* vista nativa: desplazamiento vertical x 6/5 */
        unsigned v = ((unsigned)zU << 8) | zR;
        v += v / 5;
        zR = (u8)v; zU = (u8)(v >> 8);
    }
    x = y; x++;
    if (zx15[5] & 0x80) goto ll70;
    d = VIEW_CY - (int)zR; cc = (d >= 0); xx3[x] = (u8)d; x++;
    xx3[x] = (u8)(0 - (int)zU - (1 - cc));
    goto ll50;
ll70:
    s = (unsigned)VIEW_CY + zR; xx3[x] = (u8)s; x++;
    xx3[x] = (u8)((unsigned)zU + (s >> 8));
ll50:
    s = (unsigned)zcnt + 4; zcnt = (u8)s;
    s = (unsigned)zxx17 + 6; y = (u8)s;
    if (s > 255) return;
    if (y >= zxx20) return;
    goto ll48;
}

/* LL75..LL81 (las aristas visibles: recorte y dibujo/borrado en el montón de líneas). Version en C (referencia de ql_ll9_edges) */
void ship_ll9_edges_c(const u8 *v)
{
    u8 a, x;
ll75:
    if (v[0] < zxx4) goto ll78;
    a = v[1]; zP = a;
    if (xx2[a & 0x0F] != 0) goto ll79;
    if (xx2[a >> 4] == 0) goto ll78;
ll79:
    x = v[2];
    zx15[0] = xx3[x]; zx15[1] = xx3[x + 1]; zx15[2] = xx3[x + 2]; zx15[3] = xx3[x + 3];
    x = v[3];
    zx15[4] = xx3[x]; zx12[0] = xx3[x + 2]; zx12[1] = xx3[x + 3]; zx15[5] = xx3[x + 1];
    if (ship_clip2(zx15[5])) goto ll78;
    ship_lsput();
ll78:
    if (zlsnum >= zcnt) return;
    v += 4;
    zxx17++;
    if (zxx17 < zxx20) goto ll75;
}

#ifdef ASM_LL9
extern void ql_ll9_faces(const u8 *v);
extern void ql_ll9_verts(long view_cy, long view_yscale);
#define ship_ll9_faces(v) ql_ll9_faces(v)
#define ship_ll9_verts()  ql_ll9_verts((long)view_cy, (long)view_yscale)
/* Bucle de aristas en ensamblador: acepta y dibuja solo las aristas que caen enteras en la vista (el caso normal); si una necesita
   recorte devuelve 1 con XX15/XX12 cargados y en ql_edge_v la arista en curso: se recorta y dibuja en C y se continua con cont = 1 */
extern long ql_ll9_edges(const u8 *v, long cont, long clip_h);
const u8 *ql_edge_v;
static void ship_ll9_edges(const u8 *v)
{
    long r = ql_ll9_edges(v, 0L, (long)clip_h);
    while (r) {
        if (!ship_clip2(zx15[5])) ship_lsput();
        r = ql_ll9_edges(ql_edge_v, 1L, (long)clip_h);
    }
}
#else
#define ship_ll9_faces(v) ship_ll9_faces_c(v)
#define ship_ll9_verts()  ship_ll9_verts_c()
#define ship_ll9_edges(v) ship_ll9_edges_c(v)
#endif

void ship_ll9(void)
{
    u8 a, c, x, y, t, c0;
    const u8 *v;

    if (ztype & 0x80) { if (ship_planet_hook) ship_planet_hook(); return; }      /* LL25 */
    zxx4 = 31; zlsnum = 1;
    zlsnum2 = (inwk[31] & 0x08) ? zxx19[0] : 0;
    a = inwk[36];
    if (a & 0x80) goto ee51_ret;
    if (inwk[31] & 0x20) goto ee28;
    if (!(inwk[31] & 0x80)) goto ee28;
    inwk[31] = (u8)((inwk[31] | 0x20) & 0x3F);
    zinf[28] = 0; zinf[30] = 0;
    c0 = (inwk[31] & 0x08) ? 1 : ship_c_in;              /* C al volver de EE51 (LSCLR deja C = 1) */
    ee51();
    zxx19[1] = 18;
    zxx19[2] = zxx0[7];
    em_rand_c = c0;
    zxx19[3] = em_dornd();
    for (y = 4; y <= 6; y++) { em_rand_c = 0; zxx19[y] = em_dornd(); }
ee28:
    a = inwk[8];
    if (a & 0x80) goto ll14;                              /* BPL LL10 no tomado */
    goto ll10;
ll14:
    if (!(inwk[31] & 0x20)) goto ee51_ret;
    inwk[31] &= 0xF7;
    if (ship_doexp_hook) ship_doexp_hook();
    return;
ee51_ret:
    ee51();
    return;
ll10:
    if (inwk[7] >= 192) goto ll14;
    if ((((unsigned)inwk[1] << 8) | inwk[0]) >= (((unsigned)inwk[7] << 8) | inwk[6])) goto ll14;
    if ((((unsigned)inwk[4] << 8) | inwk[3]) >= (((unsigned)inwk[7] << 8) | inwk[6])) goto ll14;
    x = zxx0[6];
    xx3[x] = 255; xx3[x + 1] = 255;
    t = inwk[6]; a = inwk[7];
    c = (u8)(a & 1); a >>= 1; t = (u8)((t >> 1) | (c << 7));
    c = (u8)(a & 1); a >>= 1; t = (u8)((t >> 1) | (c << 7));
    c = (u8)(a & 1); a >>= 1; t = (u8)((t >> 1) | (c << 7));
    c = (u8)(a & 1); a >>= 1;
    if (a != 0) goto ll13;
    a = (u8)((t >> 1) | (c << 7)); a >>= 3;
    zxx4 = a;
    goto ll17;
ll13:
    if (zxx0[13] >= inwk[7]) goto ll17;
    if (inwk[31] & 0x20) goto ll17;
    ship_shppt();
    return;
ll17:
    for (x = 0; x < 6; x++) {
        zxx16[x] = inwk[21 + x]; zxx16[6 + x] = inwk[15 + x]; zxx16[12 + x] = inwk[9 + x];
    }
    zQ = 197;
    for (y = 16; y < 128; y = (u8)(y - 2)) {
        c = (u8)(zxx16[y] >> 7);
        a = (u8)((zxx16[y + 1] << 1) | c);
        ll_div197(a);
        zxx16[y] = zR;
    }
    for (x = 0; x < 9; x++) zxx18[x] = inwk[x];
    zk3[15] = 255;                                         /* XX2+15 */
    if (!(inwk[31] & 0x20)) goto ee29;
    x = (u8)(zxx0[12] >> 2);
    for (;;) { xx2[x] = 255; if (x == 0) break; x--; }
    zxx4 = 0;                                              /* INX; STX XX4 (X pasa de $FF a 0) */
    goto ll42;
ee29:
    a = zxx0[12];
    if (a == 0) goto ll42;
    zxx20 = a;
    x = zxx0[18];
    a = zxx18[7];
    while (a != 0) {                                       /* LL90 */
        x++;
        c = (u8)(zxx18[4] & 1); zxx18[4] >>= 1; zxx18[3] = (u8)((zxx18[3] >> 1) | (c << 7));
        c = (u8)(zxx18[1] & 1); zxx18[1] >>= 1; zxx18[0] = (u8)((zxx18[0] >> 1) | (c << 7));
        c = (u8)(a & 1); a >>= 1; zxx18[6] = (u8)((zxx18[6] >> 1) | (c << 7));
    }
    zxx17 = x;                                             /* LL91 */
    zx15[5] = zxx18[8]; zx15[0] = zxx18[0]; zx15[1] = zxx18[2]; zx15[2] = zxx18[3];
    zx15[3] = zxx18[5]; zx15[4] = zxx18[6];
    ship_ll51();
    zxx18[0] = zx12[0]; zxx18[2] = zx12[1]; zxx18[3] = zx12[2];
    zxx18[5] = zx12[3]; zxx18[6] = zx12[4]; zxx18[8] = zx12[5];
    ship_ll9_faces(bp_ptr(zxx0[4], zxx0[17]));
ll42:
    t = zxx16[2]; x = zxx16[3]; zxx16[2] = zxx16[6]; zxx16[3] = zxx16[7]; zxx16[6] = t; zxx16[7] = x;
    t = zxx16[4]; x = zxx16[5]; zxx16[4] = zxx16[12]; zxx16[5] = zxx16[13]; zxx16[12] = t; zxx16[13] = x;
    t = zxx16[10]; x = zxx16[11]; zxx16[10] = zxx16[14]; zxx16[11] = zxx16[15]; zxx16[14] = t; zxx16[15] = x;
    zxx20 = zxx0[8];
    ship_ll9_verts();
    if (!(inwk[31] & 0x20)) goto ee31;
    inwk[31] |= 0x08;
    if (ship_doexp_hook) ship_doexp_hook();
    return;
ee31:
    zxx20 = zxx0[9];
    inwk[31] |= 0x08;
    y = 0; zxx17 = 0;
    if (!(inwk[31] & 0x40)) goto ll170;
    inwk[31] &= 0xBF;
    y = zxx0[6];
    x = xx3[y]; zx15[0] = x; x++;
    if (x == 0) goto ll170;
    x = xx3[y + 1]; zx15[1] = x; x++;
    if (x == 0) goto ll170;
    zx15[2] = xx3[y + 2]; zx15[3] = xx3[y + 3];
    zx15[4] = 0; zx15[5] = 0; zx12[1] = 0;
    zx12[0] = inwk[6];
    if (inwk[2] & 0x80) zx15[4]--;
    if (ship_clip()) goto ll170;
    ship_lsput();
ll170:
    v = bp_ptr(zxx0[3], zxx0[16]);
    zcnt = zxx0[5];
    ship_ll9_edges(v);
    ship_lsclr();
    (void)c0; (void)c;
}
