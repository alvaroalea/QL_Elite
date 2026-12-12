/* Vista 3D con ql3d: ver view3d.h. Solo incluye ql3d.h (sus tipos u8, i16... chocarian con los de platform.h): lo que necesita del
   juego se declara aqui con tipos basicos. */
#include "ql3d.h"
#include "view3d.h"
#include "ships_ql3d.h"

extern unsigned char *screen;                 /* platform.h */
extern int clip_h, view_cy, view_yscale;      /* state.h: alto de la vista, centro vertical y aspecto 6/5 */
extern void gfx_copy(unsigned char *dst, const unsigned char *src, long n);

#define SCR_BYTES 32768L
#define ROWB 128L
#define MAXROWS 168                           /* la vista mas alta: la del titulo (164 lineas) */
#define MAXQ 32
#define MAXL 16
#define MAXD 24
#define ZNEAR 16                              /* plano cercano de ql3d (unidades de la vista = Elite / 2) */

static long workl[SCR_BYTES / 4];             /* long: direccion par */
static long savel[MAXROWS * ROWB / 4];
#define WORK ((unsigned char *)workl)
#define SAVE ((unsigned char *)savel)

static unsigned char *real = 0;
static int on = 0;

static struct { const unsigned char *m; i16 rot[9]; i16 x, y, z; } q[MAXQ];
static struct { i16 x1, y1, x2, y2, c; } ln[MAXL];
static struct { i16 x, y, c; } dt[MAXD];
#define MAXW 4
static struct { i16 ax, ay, bx0, bx1, by, c; } wd[MAXW];
static int nq = 0, nl = 0, nd = 0, nw = 0;
int (*v3d_sight_hook)(int draw, int *box) = 0;

/* Capa final: lo que tapa la cola (los rayos del laser) se guarda por tramos de fila antes de pintarlo y se devuelve tras la copia */
#define OVB 6144
#define OVN (MAXW * MAXROWS)
static unsigned char ovb[OVB];
static struct { long off; i16 len; } ovs[OVN];
static int novs = 0;
static long ovused = 0;
static int cur_h = -1, cur_cy = -1, cur_ys = -1;

void v3d_ship(const unsigned char *model, const short *rot, long x, long y, long z)
{
    int k;
    if (nq >= MAXQ) return;
    q[nq].m = model;
    for (k = 0; k < 9; k++) q[nq].rot[k] = (i16)rot[k];
    q[nq].x = (i16)(x / SHIP_Q3_VIEW_DIV);
    q[nq].y = (i16)(y / SHIP_Q3_VIEW_DIV);
    q[nq].z = (i16)(z / SHIP_Q3_VIEW_DIV);
    nq++;
}

void v3d_line(int x1, int y1, int x2, int y2, int col)
{
    if (nl >= MAXL) return;
    ln[nl].x1 = (i16)x1; ln[nl].y1 = (i16)y1; ln[nl].x2 = (i16)x2; ln[nl].y2 = (i16)y2; ln[nl].c = (i16)col;
    nl++;
}

void v3d_dot(int x, int y, int col)
{
    if (nd >= MAXD) return;
    dt[nd].x = (i16)x; dt[nd].y = (i16)y; dt[nd].c = (i16)col;
    nd++;
}

void v3d_wedge(int ax, int ay, int bx0, int bx1, int by, int col)
{
    if (nw >= MAXW) return;
    wd[nw].ax = (i16)ax; wd[nw].ay = (i16)ay; wd[nw].bx0 = (i16)bx0; wd[nw].bx1 = (i16)bx1; wd[nw].by = (i16)by; wd[nw].c = (i16)col;
    nw++;
}

void v3d_discard(void) { nq = nl = nd = nw = 0; }
int v3d_on(void) { return on; }

static int suspended = 0;

void v3d_begin(void)
{
    suspended = 0;
    if (on) return;
    real = screen;
    gfx_copy(WORK, real, SCR_BYTES);
    screen = WORK;
    on = 1;
    v3d_discard();
}

void v3d_end(void)
{
    if (suspended) { suspended = 0; screen = real; return; }
    if (!on) return;
    v3d_present();
    screen = real;
    on = 0;
}

void v3d_sync(void) { if (on) gfx_copy(WORK, real, SCR_BYTES); }

void v3d_suspend(void) { if (!on) return; v3d_discard(); screen = real; on = 0; suspended = 1; }
void v3d_resume(void) { if (!suspended) return; suspended = 0; screen = WORK; on = 1; }

/* ventana de ql3d = la vista actual (256 x clip_h, centro (128, view_cy)) y la proyeccion del juego: x = 128 + 256 x / z,
   y = cy - 256 y / z (x 6/5 en la vista nativa) */
static void setup(void)
{
    int k;
    if (clip_h == cur_h && view_cy == cur_cy && view_yscale == cur_ys) return;
    ql3d_init(WORK, (u8 *)0, 0, 0, 256, (i16)(clip_h > MAXROWS ? MAXROWS : clip_h));
    for (k = 0; k < 40; k++) ql3d_pat_set((i16)k, ship_q3_pat[k][0], ship_q3_pat[k][1]);
    ql3d_s.cy = (i16)view_cy;
    if (view_yscale) ql3d_set_projection(307, 214); else ql3d_set_projection(256, 256);
    ql3d_set_znear(ZNEAR);
    cur_h = clip_h; cur_cy = view_cy; cur_ys = view_yscale;
}

#ifdef QL3D_HOST
/* en el PC ql3d escribe palabras con el orden de bytes de la maquina: las filas se dan la vuelta antes y despues */
static void swap_rows(int r0, int r1)
{
    unsigned char *p = WORK + (long)r0 * ROWB, *e = WORK + (long)(r1 + 1) * ROWB, t;
    for (; p < e; p += 2) { t = p[0]; p[0] = p[1]; p[1] = t; }
}
#endif

static void rows_of(long cy, long ry, int *r0, int *r1)
{
    long a = cy - ry - 2, b = cy + ry + 2;
    if (a < *r0) *r0 = (int)(a < 0 ? 0 : a);
    if (b > *r1) *r1 = (int)(b > 32000 ? 32000 : b);
}

/* guarda los bytes (palabras de 4 puntos) que cubren los puntos x0..x1 de la fila y; 0 si no caben */
static int ov_save(int y, int h, int x0, int x1)
{
    int b0, n;
    long off;
    if (y < 0 || y >= h) return 1;
    if (x0 < 0) x0 = 0;
    if (x1 > 255) x1 = 255;
    if (x0 > x1) return 1;
    b0 = (x0 >> 2) * 2;
    n = (x1 >> 2) * 2 + 2 - b0;
    if (novs >= OVN || ovused + n > OVB) return 0;
    off = (long)y * ROWB + b0;
    gfx_copy(ovb + ovused, WORK + off, (long)n);
    ovs[novs].off = off; ovs[novs].len = (i16)n;
    novs++; ovused += n;
    return 1;
}

static void ov_restore(void)
{
    while (novs > 0) {
        novs--;
        ovused -= ovs[novs].len;
        gfx_copy(WORK + ovs[novs].off, ovb + ovused, (long)ovs[novs].len);
    }
}

/* cuna: triangulo de vertice (ax, ay) y base horizontal bx0..bx1 en la fila by (by > ay). Guarda las filas que va a pintar (los bordes
   se recorren en 16.16 con un punto de margen) y la pinta solida con ql3d_tri; si no cabe en ovb no la pinta */
static void wedge_draw(int k, int h)
{
    long xl, xr, sl, sr;
    int y, ay = wd[k].ay, by = wd[k].by, dy, mark = novs;
    long used = ovused;
    i16 p[6];
    u32 pat;
    u16 w;
    dy = by - ay;
    if (dy <= 0) return;
    xl = (long)wd[k].ax << 16; xr = xl;
    sl = (((long)wd[k].bx0 - wd[k].ax) << 16) / (dy + 1);   /* como ql3d: la base va en by + 1 (la ultima fila no se pinta) */
    sr = (((long)wd[k].bx1 - wd[k].ax) << 16) / (dy + 1);
    for (y = ay; y <= by; y++) {
        if (!ov_save(y, h, (int)(xl >> 16) - 1, (int)(xr >> 16) + 1)) {
            novs = mark; ovused = used;                       /* aun no se ha pintado nada: basta con olvidar lo guardado */
            return;
        }
        xl += sl; xr += sr;
    }
    p[0] = wd[k].ax; p[1] = (i16)ay; p[2] = wd[k].bx0; p[3] = (i16)(by + 1); p[4] = wd[k].bx1; p[5] = (i16)(by + 1);
    w = ql3d_pixels(wd[k].c, wd[k].c, wd[k].c, wd[k].c);
    pat = ((u32)w << 16) | w;
    ql3d_tri(p, p + 2, p + 4, pat, pat, 1);
}

/* la mira: se guarda lo que hay en su caja y se pinta solida encima de todo (de color fijo aunque haya una nave debajo); tras la copia,
   ov_restore devuelve lo guardado. Si no cabe en ovb, este fotograma va sin mira */
static void sight_draw(int h)
{
    int box[4], y, mark = novs;
    long used = ovused;
    if (!v3d_sight_hook(0, box)) return;
    for (y = box[1]; y <= box[3]; y++)
        if (!ov_save(y, h, box[0], box[2])) { novs = mark; ovused = used; return; }
    v3d_sight_hook(1, box);
}

void v3d_present(void)
{
    int i, r0 = 32000, r1 = -1, h;
    long fy, z, r, cy, ry;
    if (!on) { v3d_discard(); return; }
    setup();
    h = cur_h > MAXROWS ? MAXROWS : cur_h;
    fy = view_yscale ? 307L : 256L;
    /* filas que pueden tocar las naves (esfera envolvente proyectada), los rayos y los puntos */
    for (i = 0; i < nq; i++) {
        z = q[i].z;
        r = ((long)q[i].m[2] << 8) | q[i].m[3];
        if (z - r < ZNEAR) continue;                         /* ql3d la descarta (cruza el plano cercano) */
        cy = view_cy - (long)q[i].y * fy / z;
        ry = r * fy / (z - r) + 1;
        rows_of(cy, ry, &r0, &r1);
    }
    for (i = 0; i < nl; i++) {
        rows_of(ln[i].y1, 0, &r0, &r1);
        rows_of(ln[i].y2, 0, &r0, &r1);
    }
    for (i = 0; i < nd; i++) rows_of(dt[i].y, 1, &r0, &r1);
#ifdef QL3D_HOST
    if (nw) { r0 = 0; r1 = h - 1; }       /* en el PC las filas de ql3d se dan la vuelta: las cunas, dentro de las filas guardadas */
#endif
    if (r1 > h - 1) r1 = h - 1;
    if (r0 <= r1)
        gfx_copy(SAVE, WORK + (long)r0 * ROWB, (long)(r1 - r0 + 1) * ROWB);
    if (r0 <= r1 || nw) {
#ifdef QL3D_HOST
        if (r0 <= r1) swap_rows(r0, r1);
#endif
        ql3d_s.dirty[0][0] = 1; ql3d_s.dirty[0][1] = 0;     /* que ql3d_begin no borre nada: el fondo es lo que hay en el buffer */
        ql3d_begin(0);
        ql3d_scene_reset();
        for (i = 0; i < nq; i++) ql3d_scene_add(q[i].m, q[i].rot, q[i].x, q[i].y, q[i].z);
        ql3d_scene_draw();
        for (i = 0; i < nl; i++) ql3d_line(ln[i].x1, ln[i].y1, ln[i].x2, ln[i].y2, ln[i].c);
        for (i = 0; i < nd; i++) {
            ql3d_plot(dt[i].x, dt[i].y, dt[i].c);
            ql3d_plot((i16)(dt[i].x + 1), dt[i].y, dt[i].c);
            ql3d_plot(dt[i].x, (i16)(dt[i].y + 1), dt[i].c);
            ql3d_plot((i16)(dt[i].x + 1), (i16)(dt[i].y + 1), dt[i].c);
        }
        for (i = 0; i < nw; i++) wedge_draw(i, h);           /* encima de las naves: los rayos del laser */
        ql3d_end();
#ifdef QL3D_HOST
        if (r0 <= r1) swap_rows(r0, r1);
#endif
    }
    if (v3d_sight_hook) sight_draw(h);                       /* encima de todo: la mira */
    gfx_copy(real, WORK, SCR_BYTES);
    ov_restore();
    if (r0 <= r1) gfx_copy(WORK + (long)r0 * ROWB, SAVE, (long)(r1 - r0 + 1) * ROWB);
    v3d_discard();
}
