/* Precision de LL9 (ship_exact, mejora propia): gira varias naves en dos ejes y compara la posicion en pantalla de cada vertice (XX3)
   con la proyeccion ideal en coma flotante (vertice por la matriz lado/techo/morro, por 192/197 como hace la matriz XX16 del original,
   mas la posicion, entre z). Con la aritmetica del original (logaritmos de FMLTU/LL28) el error es de 2 a 9 px y cambia de un vertice
   a otro al girar ("gelatina"); con ship_exact debe quedarse en el redondeo a pixel. uso: tests/test_ll9prec */
#include <stdio.h>
#include <math.h>
#include <string.h>
#include "ship3d.h"

static void nop(void) {}
static void put(int o, double v)
{
    long m = (long)floor(fabs(v) * 0x6000 + 0.5);
    inwk[o] = (u8)m; inwk[o + 1] = (u8)((m >> 8) | (v < 0 ? 0x80 : 0));
}

/* devuelve el error medio; *mx = error maximo */
static double measure(int bp, int z, int exact, double *mx)
{
    static u8 heap[256];
    double se = 0; long n = 0;
    int t, i, nv;
    ship_exact = (u8)exact; memset(heap, 0, sizeof heap); *mx = 0;
    for (t = 0; t < 720; t++) {
        double a = t * 3.14159265358979 / 360.0, b = t * 3.14159265358979 / 500.0;
        double nx = sin(a) * cos(b), ny = sin(b), nz = cos(a) * cos(b);
        double rx = -sin(a) * sin(b), ry = cos(b), rz = -cos(a) * sin(b);
        double sx = ry * nz - rz * ny, sy = rz * nx - rx * nz, sz = rx * ny - ry * nx;
        memset(inwk, 0, NI);
        put(9, nx); put(11, ny); put(13, nz); put(15, rx); put(17, ry); put(19, rz); put(21, sx); put(23, sy); put(25, sz);
        inwk[6] = (u8)z; inwk[7] = (u8)(z >> 8); inwk[31] = (u8)(t ? 0x08 : 0);
        ztype = (u8)bp; zxx0 = SHIP_BP(bp); zxx19 = heap; zinf = ks; ship_loin_hook = nop;
        memset(xx3, 0xEE, sizeof xx3);
        ship_ll9();
        nv = zxx0[8] / 6;
        for (i = 0; i < nv; i++) {
            const u8 *v = zxx0 + 20 + 6 * i;
            double vx = v[0] * (v[3] & 0x80 ? -1 : 1), vy = v[1] * (v[3] & 0x40 ? -1 : 1), vz = v[2] * (v[3] & 0x20 ? -1 : 1);
            double k = 192.0 / 197.0;
            double X = k * (vx * sx + vy * rx + vz * nx), Y = k * (vx * sy + vy * ry + vz * ny), Z = k * (vx * sz + vy * rz + vz * nz) + z;
            double px, py, gx, gy, e;
            if (xx3[4 * i] == 0xEE && xx3[4 * i + 1] == 0xEE) continue;          /* vertice oculto */
            px = 128 + 256 * X / Z; py = view_cy - 256 * Y / Z * (view_yscale ? 1.2 : 1.0);
            gx = (short)(xx3[4 * i] | (xx3[4 * i + 1] << 8)); gy = (short)(xx3[4 * i + 2] | (xx3[4 * i + 3] << 8));
            if (fabs(px - 128) > 300 || fabs(py - 96) > 300 || fabs(gx - 128) > 300 || fabs(gy - 96) > 300) continue;
            e = sqrt((gx - px) * (gx - px) + (gy - py) * (gy - py));
            se += e; n++; if (e > *mx) *mx = e;
        }
    }
    return n ? se / n : 0;
}

int main(void)
{
    static const int ships[4] = { 2, 11, 13, 20 }, zs[3] = { 0x300, 0x600, 0xC00 };
    int si, zi, fails = 0, total = 0;
    for (si = 0; si < 4; si++)
        for (zi = 0; zi < 3; zi++) {
            double m0, m1, e0 = measure(ships[si], zs[zi], 0, &m0), e1 = measure(ships[si], zs[zi], 1, &m1);
            int bad = !(e1 < 0.7 && m1 <= 2.5 && e1 < e0);
            total++;
            if (bad) fails++;
            printf("%s nave %2d z=%4d: original medio %.2f max %.1f px; exacta medio %.2f max %.1f px\n", bad ? "FALLO" : "     ",
                   ships[si], zs[zi], e0, m0, e1, m1);
        }
    printf("%d casos, %d fallos\n", total, fails);
    return fails != 0;
}
