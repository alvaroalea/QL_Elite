/* Polvo estelar propio (stars.c): comportamiento en las cuatro vistas, XOR coherente (redibujar todo en negro = la pantalla),
   FLIP dos veces = identidad, sin salirse de la vista. Con "dump fichero": ejecuta dust_step_c sobre los casos del fichero
   (tools/test_dustasm.py los genera y compara con ql_dust.asm) y escribe el estado final y los bytes de pantalla. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "platform.h"
#include "stars.h"

u8 *screen;
u8 alpha, beta;                          /* los define space.c en el juego */
int view_native, clip_h = 136;           /* state.c */
static u8 buf[32768];
static int fails, total;
static void check(int ok, const char *m) { total++; if (!ok) { fails++; printf("FALLO: %s\n", m); } }
static long labs_(long v) { return v < 0 ? -v : v; }

static int dump(const char *fn)
{
    FILE *f = fopen(fn, "r");
    long blk[DB_SIZE], v[8];
    int i, k;
    unsigned seed;
    if (!f) return 2;
    for (;;) {
        for (i = 0; i < 7; i++) if (fscanf(f, "%ld", &blk[i]) != 1) { fclose(f); return 0; }
        if (fscanf(f, "%ld %ld %ld %u", &blk[DB_MASK], &blk[DB_NODRAW], &blk[DB_YOFF], &seed) != 4) return 3;
        dust_seed = (unsigned short)seed;
        for (i = 0; i < NOST; i++) {
            for (k = 0; k < 6; k++) if (fscanf(f, "%ld", &v[k]) != 1) return 3;
            dust_p[i].x = (short)v[0]; dust_p[i].y = (short)v[1]; dust_p[i].z = (short)v[2];
            dust_p[i].sx = (short)v[3]; dust_p[i].sy = (short)v[4]; dust_p[i].zz = (short)v[5];
        }
        memset(buf, 0, sizeof buf);
        dust_step_c(blk);
        printf("%u", (unsigned)dust_seed);
        for (i = 0; i < NOST; i++)
            printf(" %d %d %d %d %d %d", dust_p[i].x, dust_p[i].y, dust_p[i].z, dust_p[i].sx, dust_p[i].sy, dust_p[i].zz);
        printf(" |");
        for (i = 0; i < 32768; i++) if (buf[i]) printf(" %d:%d", i, buf[i]);
        printf("\n");
    }
}

int main(int argc, char **argv)
{
    int i, t, v;
    screen = buf;
    if (argc > 2 && !strcmp(argv[1], "dump")) return dump(argv[2]);

    /* delante, sin giros: se alejan del centro (o renacen lejos) y se acercan */
    for (v = 0; v < 4; v++) {
        int okdir = 1;
        memset(buf, 0, sizeof buf); alpha = 0; beta = 0; stars_nostm = NOST;
        stars_new(); stars_set_speed(20);
        for (t = 0; t < 40; t++) {
            struct dust_p old[NOST];
            memcpy(old, dust_p, sizeof old);
            stars_update((u8)v);
            for (i = 0; i < NOST; i++) {
                long ox = old[i].x, oy = old[i].y, nx = dust_p[i].x, ny = dust_p[i].y;
                int reborn;
                if (v == 0) {
                    reborn = dust_p[i].z != old[i].z - 640 || labs_(ox) >= 14000 || labs_(oy) >= 14000;   /* DELTA 20 = 640 por fotograma; junto al borde puede renacer con esa z */
                    if (!reborn && (labs_(nx) < labs_(ox) || labs_(ny) < labs_(oy))) okdir = 0;
                } else if (v == 1) {
                    reborn = dust_p[i].z != old[i].z + 640;
                    if (!reborn && (labs_(nx) > labs_(ox) || labs_(ny) > labs_(oy))) okdir = 0;
                } else {
                    reborn = ((v == 2) ? nx > ox : nx < ox) || dust_p[i].z != old[i].z;   /* en los lados solo cambia z al renacer */
                    if (!reborn && ny != oy) okdir = 0;
                }
            }
        }
        check(okdir, v == 0 ? "delante: hacia los bordes" : v == 1 ? "detras: hacia el centro" : v == 2 ? "izquierda: hacia la izquierda" : "derecha: hacia la derecha");
    }

    /* XOR coherente con giros, vistas y velocidades al azar; nada fuera de la vista */
    {
        static u8 snap[32768];
        int bad = 0, y, x, out = 0;
        srand(5);
        memset(buf, 0, sizeof buf); stars_nostm = NOST; stars_new();
        for (t = 0; t < 2000; t++) {
            alpha = (u8)((rand() % 32) | (rand() & 0x80));
            beta = (u8)((rand() % 9) | (rand() & 0x80));
            stars_set_speed((u8)(rand() % 41));
            stars_update((u8)(t / 200 % 4));
        }
        memcpy(snap, buf, sizeof snap);
        for (y = 0; y < 256; y++) for (x = 0; x < 256; x++) if (gfx_get(x, y) && (y < 0 || y >= clip_h)) out = 1;
        memset(buf, 0, sizeof buf);
        stars_draw_all();
        for (i = 0; i < 32768; i++) if (snap[i] != buf[i]) bad = 1;
        check(!bad, "la pantalla es exactamente el dibujo de las particulas vivas");
        check(!out, "nada fuera de la vista");
        stars_draw_all();
        for (i = 0; i < 32768 && buf[i] == 0; i++) ;
        check(i == 32768, "redibujar borra");
    }

    /* FLIP dos veces devuelve las particulas a su sitio */
    {
        struct dust_p old[NOST];
        memset(buf, 0, sizeof buf); stars_new();
        memcpy(old, dust_p, sizeof old);
        memset(buf, 0, sizeof buf); stars_flip(); memset(buf, 0, sizeof buf); stars_flip();
        for (i = 0, v = 1; i < NOST; i++) if (old[i].x != dust_p[i].x || old[i].y != dust_p[i].y || old[i].z != dust_p[i].z) v = 0;
        check(v, "FLIP dos veces");
    }

    /* espacio de las brujas: solo stars_nostm particulas (las demas no se tocan ni se dibujan) */
    {
        int ok = 1, any = 0, r, lit;
        struct dust_p old[NOST];
        stars_nostm = 2;
        for (r = 0; r < 50; r++) {
            memset(buf, 0, sizeof buf); memcpy(old, dust_p, sizeof old);
            stars_new(); stars_set_speed(10); stars_update(0);
            for (i = 0, lit = 0; i < 32768; i++) if (buf[i]) lit++;
            if (lit > 2 * 12 || memcmp(old + 2, dust_p + 2, sizeof(struct dust_p) * (NOST - 2))) ok = 0;
            if (lit) any = 1;
        }
        check(ok && any, "NOSTM = 2: dos particulas como mucho");
        stars_nostm = NOST;
    }
    printf("%d comprobaciones, %d fallos\n", total, fails);
    return fails != 0;
}
