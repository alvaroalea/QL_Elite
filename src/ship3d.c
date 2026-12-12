#include "ship3d.h"
#include "view3d.h"
#include "ships_ql3d.h"

/* Naves con ql3d (caras rellenas). LL9 del original (la transcripcion en C y ql_ll9.asm, con su monton de lineas en XOR) se ha quitado:
   ship_draw conserva lo que LL9 decide y lo que deja en INWK (explosion, nave fuera de la vista, punto lejano, rayo laser de la nave,
   bit 3 de INWK+31 = "dibujada" y los vertices de pantalla XX3 que usa DOEXP), pero la nave no se dibuja en XOR: se pone en la cola
   de view3d.c, que la pinta con ql3d al final del fotograma. Aqui siguen ademas LL118..CLIP2 (recorte de lineas), que usa el sol. */

u8 ztype;
const u8 *zxx0;
u8 *zxx19;
u8 *zinf;
u8 zxx13, zswap;
u8 xx3[258];
u8 ship_c_in;
u8 ship_dbg_skip = 0;                          /* DEBUG (SHIFT-D): bit 0 = sin ship_draw, bit 1 = sin dibujo de naves */

void (*ship_doexp_hook)(void) = 0;
void (*ship_planet_hook)(void) = 0;

/* LL28: R = 256 * A / Q (A >= Q: 255 y C = 1); con LL9_EXACT el cociente exacto redondeado (mejora propia) */
static void ll_div(u8 a)
{
#ifdef LL9_EXACT
    unsigned long q;
    if (a < zQ) {
        em_carry = 0;
        q = (((unsigned long)a << 8) + (zQ >> 1)) / zQ;
        zR = (u8)q;
        return;
    }
#endif
    em_ll28(a);
}

#define YC2M1     (clip_h - 1)              /* Y*2-1 = 135 (159 en la vista nativa) */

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


/* ---------- ship_draw (antes LL9) ---------- */

/* componente de un vector de orientacion (signo-magnitud de 16 bits, $6000 = 1) */
static long ovec(const u8 *p) { long v = ((long)(p[1] & 0x7F) << 8) | p[0]; return (p[1] & 0x80) ? -v : v; }
static long ocoord(const u8 *p) { long v = ((long)p[1] << 8) | p[0]; return (p[2] & 0x80) ? -v : v; }

/* vertice i del plano en pantalla (coordenadas de la vista, 16 bits como XX3); 0 si queda detras */
static int proj_vert(int i, long *sx, long *sy)
{
    const u8 *v = zxx0 + 20 + 6 * i;
    long bx = v[0], by = v[1], bz = v[2], X, Y, Z, k;
    if (v[3] & 0x80) bx = -bx;
    if (v[3] & 0x40) by = -by;
    if (v[3] & 0x20) bz = -bz;
    /* vista = posicion + bx * sidev + by * roofv + bz * nosev (vectores en unidades de $6000) */
    X = ocoord(inwk + 0) + (bx * ovec(inwk + 21) + by * ovec(inwk + 15) + bz * ovec(inwk + 9)) / 24576L;
    Y = ocoord(inwk + 3) + (bx * ovec(inwk + 23) + by * ovec(inwk + 17) + bz * ovec(inwk + 11)) / 24576L;
    Z = ocoord(inwk + 6) + (bx * ovec(inwk + 25) + by * ovec(inwk + 19) + bz * ovec(inwk + 13)) / 24576L;
    if (Z < 1) return 0;
    *sx = VIEW_CX + X * 256L / Z;
    k = Y * 256L / Z;
    if (view_yscale) k += k / 5;
    *sy = VIEW_CY - k;
    if (*sx < -32000L) *sx = -32000L; else if (*sx > 32000L) *sx = 32000L;
    if (*sy < -32000L) *sy = -32000L; else if (*sy > 32000L) *sy = 32000L;
    return 1;
}

/* XX3: los n primeros vertices en pantalla (x lo, x hi, y lo, y hi), como LL9 antes de DOEXP */
static void xx3_fill(int n)
{
    long sx, sy;
    int i;
    for (i = 0; i < n && i < 64; i++) {
        if (!proj_vert(i, &sx, &sy)) { sx = 0x7FFF; sy = 0x7FFF; }
        xx3[4 * i] = (u8)sx; xx3[4 * i + 1] = (u8)(sx >> 8);
        xx3[4 * i + 2] = (u8)sy; xx3[4 * i + 3] = (u8)(sy >> 8);
    }
}

/* SHPPT: nave lejana: un punto de 2 x 2 */
static void shppt(void)
{
    u8 a;
    sm_proj();
    a = (u8)(sm_a | zk3[1]);
    if (a == 0 && zk4[0] < clip_h - 2) {
        v3d_dot(zk3[0], zk4[0], C_WHITE);
        inwk[31] |= 0x08;
    } else inwk[31] &= 0xF7;
}

/* EE51: la nave deja de estar dibujada (sus lineas ya no hay que borrarlas: se pinta de nuevo en cada fotograma) */
static void ee51(void) { inwk[31] &= 0xF7; }

/* la nave en la cola de ql3d: matriz objeto -> vista con las columnas sidev, roofv y nosev (2.14: $6000 -> $4000) */
static void queue_ship(void)
{
    short rot[9];
    int r;
    const u8 *m = ship_q3[(zxx0 == SHIP_BP(SHIPT_DODO)) ? SHIPT_DODO : (ztype & 0x3F)];
    if (!m || (ztype & 0x3F) > SHIPT_DODO) return;
#ifdef DEBUG
    if (ship_dbg_skip & 2) return;
#endif
    for (r = 0; r < 3; r++) {
        rot[3 * r]     = (short)(ovec(inwk + 21 + 2 * r) * 2 / 3);
        rot[3 * r + 1] = (short)(ovec(inwk + 15 + 2 * r) * 2 / 3);
        rot[3 * r + 2] = (short)(ovec(inwk + 9 + 2 * r) * 2 / 3);
    }
    v3d_ship(m, rot, ocoord(inwk + 0), ocoord(inwk + 3), ocoord(inwk + 6));
}

void ship_draw(void)
{
    u8 c0, y, a;
    long gx, gy;
    if (ztype & 0x80) { if (ship_planet_hook) ship_planet_hook(); return; }      /* LL25 */
    if (inwk[36] & 0x80) { ee51(); return; }
    if (!(inwk[31] & 0x20) && (inwk[31] & 0x80)) {        /* empieza la explosion: nube nueva en el monton (como LL9) */
        inwk[31] = (u8)((inwk[31] | 0x20) & 0x3F);
        zinf[28] = 0; zinf[30] = 0;
        c0 = (inwk[31] & 0x08) ? 1 : ship_c_in;          /* C al volver de EE51 (LSCLR dejaba C = 1) */
        ee51();
        zxx19[1] = 18;
        zxx19[2] = zxx0[7];
        em_rand_c = c0;
        zxx19[3] = em_dornd();
        for (y = 4; y <= 6; y++) { em_rand_c = 0; zxx19[y] = em_dornd(); }
    }
    /* detras, demasiado lejos o fuera del campo de vision: LL14 */
    if ((inwk[8] & 0x80) || inwk[7] >= 192 ||
        ((((unsigned)inwk[1] << 8) | inwk[0]) >= (((unsigned)inwk[7] << 8) | inwk[6])) ||
        ((((unsigned)inwk[4] << 8) | inwk[3]) >= (((unsigned)inwk[7] << 8) | inwk[6]))) {
        if (!(inwk[31] & 0x20)) { ee51(); return; }
        inwk[31] &= 0xF7;
        if (ship_doexp_hook) ship_doexp_hook();
        return;
    }
    /* lejos (z / 16 >= 256 y mas que la distancia de visibilidad del plano): un punto */
    a = (u8)(((((unsigned)inwk[7] << 8) | inwk[6]) >> 4) >> 8);
    if (a != 0 && zxx0[13] < inwk[7] && !(inwk[31] & 0x20)) { shppt(); return; }
    if (inwk[31] & 0x20) {                                /* explotando: la nube sale de los vertices en pantalla */
        xx3_fill((zxx0[7] - 6) / 4);
        inwk[31] |= 0x08;
        if (ship_doexp_hook) ship_doexp_hook();
        return;
    }
    inwk[31] |= 0x08;
    if (inwk[31] & 0x40) {                                /* la nave dispara: rayo del canon a un borde de la vista */
        inwk[31] &= 0xBF;
        if (proj_vert(zxx0[6] / 4, &gx, &gy))
            v3d_line((int)gx, (int)gy, (inwk[2] & 0x80) ? 255 : 0, inwk[6], C_WHITE);
    }
    queue_ship();
}
