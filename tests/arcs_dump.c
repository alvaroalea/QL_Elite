/* Volcado para tools/test_arcsasm.py: ejecuta secuencias de fotogramas de meridianos y crater con la version en C (arcs_prep_c y
   arcs_commit_c, arcs.c) y escribe, tras cada fotograma, el estado (arcs_state) y los bytes de pantalla distintos de 0 ("indice:valor").
   Entrada (fichero): lineas "r m4" (vista borrada, nada dibujado, modo 4 si m4 = 1), "f tipo cx cy rx ry zk1 color inwk_hex"
   (un fotograma) y "e" (borrar). uso: arcs_dump fichero */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "platform.h"
#include "arcs.h"
#include "sne_table.h"

static int hexb(const char *s) { unsigned v; sscanf(s, "%2x", &v); return (int)v; }

static void out(void)
{
    int i;
    for (i = 0; i < AS_SIZE; i++) printf("%d ", arcs_state[i]);
    printf("|");
    for (i = 0; i < 32768; i++) if (screen[i]) printf(" %d:%d", i, screen[i]);
    printf("\n");
}

int main(int argc, char **argv)
{
    static char line[512];
    static u8 w[37];
    static long pb[10], cb[3];
    FILE *f = fopen(argv[1], "r");
    plat_init();
    if (!f) return 2;
    while (fgets(line, sizeof line, f)) {
        if (line[0] == 'r') {
            int m4 = 0;
            sscanf(line + 2, "%d", &m4);
            gfx_m4 = (u8)m4;
            memset(screen, 0, 32768);
            memset(arcs_state, 0, sizeof arcs_state);
        } else if (line[0] == 'f') {
            long t, cx, cy, rx, ry, zk, col;
            char hx[200];
            int i;
            sscanf(line + 2, "%ld %ld %ld %ld %ld %ld %ld %199s", &t, &cx, &cy, &rx, &ry, &zk, &col, hx);
            for (i = 0; i < 37; i++) w[i] = (u8)hexb(hx + 2 * i);
            pb[0] = t; pb[1] = cx; pb[2] = cy; pb[3] = rx; pb[4] = ry; pb[5] = zk; pb[6] = (long)w; pb[7] = (long)em_sne;
            pb[8] = (long)arcs_state; pb[9] = (long)arcs_attab;
            arcs_prep_c(pb);
            cb[0] = (long)arcs_state; cb[1] = col; cb[2] = (long)screen;
            arcs_commit_c(cb);
            out();
        } else if (line[0] == 'e') {
            arcs_state[AS_PN(0)] = arcs_state[AS_PN(1)] = arcs_state[AS_PN(2)] = 0;
            cb[0] = (long)arcs_state; cb[1] = arcs_state[AS_COL]; cb[2] = (long)screen;
            arcs_commit_c(cb);
            out();
        }
    }
    return 0;
}
