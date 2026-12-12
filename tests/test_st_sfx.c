/* Efectos del Atari ST (src/sfx_st.c, de tools/gen_st_sfx.py) reproducidos con el player de qlsound (psg_play.c) en el PC, con un
   reloj de 2 MHz como el del ST: cada cuadro, los registros del canal C deben ser los que deja el driver del ST (emulado en el
   generador, tests/sfx_st_expect.txt): tono con el error de la tabla de 1/4 de semitono (< 1,5 %), ruido igual, volumen igual,
   envolvente con su forma y un periodo a menos de media octava (qlsound la deriva del tono: tono >> k), y el mezclador.
   Despues, la musica (src/danubio.c, de tools/gen_danubio.py) dos vueltas: en cada cuadro los tres canales con el periodo de la nota del
   ST (tests/danubio_expect.txt, de PLAY de sounds.m68) y su volumen (8, 8 y 7), o callados en los silencios. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "psg.h"
#include "sfx_st.h"

extern const unsigned char snd_danubio[];

static int reg[16], wrote13;
static void w(const psg_desc_t *d, int r, int v) { (void)d; reg[r & 15] = v & 255; if ((r & 15) == 13) wrote13 = 1; }

static const char *names[SFX_ST_COUNT] = { "KEYCLICK", "LOCKED", "EXPLOSION", "EXPLOSION2", "LASER", "SHIELDS", "ALERT", "ERROR", "ECM",
    "HIT", "SPACEJUMP", "MISSILE", "HYPERSPACE", "CARGO", "BOMB", "TELETYPE", "LAUNCH", "BEAM", "MILITARY", "RCS" };

int main(void)
{
    psg_desc_t d;
    FILE *f = fopen("tests/sfx_st_expect.txt", "r");
    char nm[32], line[200];
    int fails = 0, checks = 0, cur = -1, k, t, nz, vol, es, ep, fire, i, frame = 0, ended = 0, shown = 0;
    if (!f) { printf("falta tests/sfx_st_expect.txt (python3 tools/gen_st_sfx.py)\n"); return 1; }
    psg_desc_make(&d, PSG_ID_USER, 2000000UL, 0);
    d.write = w;
    if (psg_init(&d) != 0) { printf("psg_init\n"); return 1; }
    while (fgets(line, sizeof line, f)) {
        int idx = -1, per, mix, ok = 1, sv;
        if (sscanf(line, "%31s %d %d %d %d %d %d %d", nm, &k, &t, &nz, &vol, &es, &ep, &fire) != 8) continue;
        for (i = 0; i < SFX_ST_COUNT; i++) if (!strcmp(nm, names[i])) idx = i;
        if (idx < 0) { printf("efecto desconocido %s\n", nm); return 1; }
        if (idx != cur) {
            if (cur >= 0 && sfx_st_frames[cur]) {                  /* el anterior ya acabo: un tick mas y el canal C calla */
                psg_tick();
                checks++;
                if (psg_sfx_playing() || reg[10] != 0) { fails++; printf("%s no se calla al acabar\n", names[cur]); }
            }
            psg_sfx_stop();
            cur = idx; frame = 0; ended = 0;
            wrote13 = 0;
            psg_sfx(sfx_st[idx], sfx_st_frames[idx] == 0);
        }
        (void)ended;
        psg_tick();
        frame++;
        checks++;
        per = reg[4] | ((reg[5] & 15) << 8);
        mix = reg[7];
        sv = reg[10];
        if (t) {
            long e = labs((long)per - t) * 1000L / t;
            if (mix & 4) ok = 0;                                     /* tono C activo (bit a 0) */
            if (e > 15 && !(t > 3800 && per >= 3800)) ok = 0;        /* (por debajo de la nota 0 se queda en la nota 0) */
        } else if (!(mix & 4) && vol != 16) ok = 0;
        if (nz >= 0) { if ((mix & 32) || reg[6] != nz) ok = 0; }
        else if (!(mix & 32)) ok = 0;
        if (vol == 16) {
            if (sv == 16) {
                int ept = reg[11] | (reg[12] << 8);
                if (ept * 3 < ep * 2 || ept * 2 > ep * 3) ok = 0;   /* dentro de media octava */
                if (fire && (!wrote13 || reg[13] != es)) ok = 0;
            } else if (sv > 15) ok = 0;                              /* imitada con el volumen */
        } else if (sv != vol) ok = 0;
        if (!ok) {
            fails++;
            if (shown++ < 12)
                printf("%s cuadro %d: esperado tono %d ruido %d vol %d env %d/%d; qlsound periodo %d mezcla %02X R6 %d vol %d env %d R13 %d\n",
                       nm, k, t, nz, vol, es, ep, per, mix, reg[6], sv, reg[11] | (reg[12] << 8), reg[13]);
        }
        wrote13 = 0;
    }
    fclose(f);
    psg_sfx_stop();
    psg_tick();

    /* musica: dos vueltas */
    {
        static long exp_[6000][3];
        int n = 0, lap, c;
        static const int vols[3] = { 8, 8, 7 };
        f = fopen("tests/danubio_expect.txt", "r");
        if (!f) {                                /* lo escribe tools/gen_danubio.py, que necesita la fuente del ST */
            printf("sin tests/danubio_expect.txt (python3 tools/gen_danubio.py con la fuente del ST): la musica no se comprueba\n");
            printf("%d comprobaciones, %d fallos\n", checks, fails);
            return fails != 0;
        }
        while (n < 6000 && fscanf(f, "%ld %ld %ld", &exp_[n][0], &exp_[n][1], &exp_[n][2]) == 3) n++;
        fclose(f);
        psg_play(snd_danubio, 1);
        for (lap = 0; lap < 2; lap++)
            for (k = 0; k < n; k++) {
                int ok = 1;
                psg_tick();
                for (c = 0; c < 3; c++) {
                    long per = reg[2 * c] | ((reg[2 * c + 1] & 15) << 8), e = exp_[k][c];
                    checks++;
                    if (e) {
                        if ((reg[7] & (1 << c)) || reg[8 + c] != vols[c] || labs(per - e) * 1000L / e > 15) ok = 0;
                    } else if (reg[8 + c] != 0 && !(reg[7] & (1 << c))) ok = 0;
                }
                if (!ok) {
                    fails++;
                    if (shown++ < 24)
                        printf("musica vuelta %d cuadro %d: esperado %ld %ld %ld; qlsound %d/%d %d/%d %d/%d mezcla %02X\n", lap, k,
                               exp_[k][0], exp_[k][1], exp_[k][2], reg[0] | (reg[1] << 8), reg[8], reg[2] | (reg[3] << 8), reg[9],
                               reg[4] | (reg[5] << 8), reg[10], reg[7]);
                }
            }
        psg_stop();
    }
    printf("%d comprobaciones, %d fallos\n", checks, fails);
    return fails != 0;
}
