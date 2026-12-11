/* Sonda de c68: polvo estelar propio (stars.c, dust_step_c) en las cuatro vistas con giros y velocidades; la pantalla final y el
   estado de las particulas (escrito en la fila 250) se comparan con los del PC */
#include "platform.h"
#include "stars.h"
u8 alpha, beta;                          /* space.c y state.c no se enlazan */
int view_native, clip_h = 136;
int main(void)
{
    unsigned long r = 4321;
    int i, k;
    plat_init();
    gfx_clear(C_BLACK);
    stars_nostm = NOST;
    stars_new();
    for (i = 0; i < 4000; i++) {
        r = (r * 1103515245UL + 12345UL) & 0xFFFFFFFFUL;
        alpha = (u8)(((r >> 16) % 32) | ((r >> 8) & 0x80));
        r = (r * 1103515245UL + 12345UL) & 0xFFFFFFFFUL;
        beta = (u8)(((r >> 16) % 9) | ((r >> 8) & 0x80));
        stars_set_speed((u8)((r >> 20) % 41));
        if (i % 500 == 499) { gfx_clear(C_BLACK); stars_flip(); }
        stars_update((u8)((i / 250) % 4));
    }
    for (k = 0; k < NOST; k++) {                       /* estado: 12 bytes por particula en la fila 250 */
        u8 *p = screen + 250L * 128 + k * 10;
        p[0] = (u8)(dust_p[k].x >> 8); p[1] = (u8)dust_p[k].x; p[2] = (u8)(dust_p[k].y >> 8); p[3] = (u8)dust_p[k].y;
        p[4] = (u8)(dust_p[k].z >> 8); p[5] = (u8)dust_p[k].z; p[6] = (u8)dust_p[k].sx; p[7] = (u8)dust_p[k].sy;
        p[8] = (u8)(dust_p[k].zz >> 8); p[9] = (u8)dust_p[k].zz;
    }
    plat_present();
    return 0;
}
