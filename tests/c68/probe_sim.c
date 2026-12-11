/* Sonda de c68: simulacion propia de las naves (sim.c): sim_move_c (nave, planeta y sol), sim_tidy_c, sim_norm16_c, sim_tas2 y
   sim_hitch sobre estados pseudoaleatorios encadenados; INWK, XX15 y los vectores se escriben en la pantalla (filas 100 en adelante)
   y se comparan con los del PC */
#include "platform.h"
#include "sim.h"
#include "state.h"
#include "emath.h"
#include "space.h"
#include "ship3d.h"
int main(void)
{
    unsigned long r = 2468;
    int i, k;
    u8 *p = screen + 100L * 128;
    static u8 bp[4];
    short v[3];
    plat_init();
    for (k = 0; k < NI; k++) { r = (r * 1103515245UL + 12345UL) & 0xFFFFFFFFUL; inwk[k] = (u8)(r >> 16); }
    for (i = 0; i < 3000; i++) {
        r = (r * 1103515245UL + 12345UL) & 0xFFFFFFFFUL;
        alpha = (u8)(((r >> 16) % 32) | ((r >> 8) & 0x80));
        r = (r * 1103515245UL + 12345UL) & 0xFFFFFFFFUL;
        beta = (u8)(((r >> 16) % 9) | ((r >> 8) & 0x80));
        zDELTA = (u8)((r >> 20) % 41);
        inwk[27] = (u8)((r >> 4) % 64);
        if (i % 97 == 0) { inwk[29] = (u8)(r >> 9); inwk[30] = (u8)(r >> 13); }
        sim_move_c((int)(i % 3));
        if (i % 16 == 0) sim_tidy_c();
        if (i % 50 == 0) {
            for (k = 0; k < 3; k++) { r = (r * 1103515245UL + 12345UL) & 0xFFFFFFFFUL; v[k] = (short)((long)(r >> 16) - 32768L); }
            if (v[0] == -32768) v[0] = -32767;
            sim_norm16_c(v);
            for (k = 0; k < 3; k++) { *p++ = (u8)((unsigned)v[k] >> 8); *p++ = (u8)v[k]; }
            for (k = 0; k < 9; k++) { r = (r * 1103515245UL + 12345UL) & 0xFFFFFFFFUL; zk3[k] = (u8)(r >> 16); }
            zk3[2] &= 0x80; zk3[5] &= 0x80; zk3[8] &= 0x80;
            sim_tas2();
            *p++ = zx15[0]; *p++ = zx15[1]; *p++ = zx15[2];
            bp[1] = (u8)(r >> 3); bp[2] = (u8)(r >> 11); zxx0 = bp; ztype = (u8)(i & 1 ? 5 : 129);
            *p++ = sim_hitch();
            for (k = 0; k < NI; k++) *p++ = inwk[k];
        }
    }
    for (k = 0; k < NI; k++) *p++ = inwk[k];
    plat_present();
    return 0;
}
