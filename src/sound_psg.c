/* Backend PSG del QL: QSound y placas compatibles con el AY-3-8910 (libreria qlsound del submodulo QL_GamesAPI). SIN PROBAR en hardware.
   - snd_psg_init: psg_search() (lecturas en las direcciones documentadas de QLiont/Next, PiStorm, QSound y QIMSI Gold); si hay placa,
     psg_init y el reloj de 50 Hz de la libreria (psg_irq_on: MT.LPOLL con pila propia) llama a psg_tick. plat_exit_hook lo desengancha
     antes de salir (si no, QDOS llamaria a codigo que ya no existe).
   - Efectos: cada uno se construye como un bloque PSG1 de un instrumento con una entrada por cuadro (tono, barrido o ruido) y se lanza
     con psg_sfx (canal C). Dos bufferes alternos: el efecto que suena sigue leyendo el suyo mientras se monta el siguiente.
   - Musica: el Danubio azul (src/danubio.c, generado por tools/gen_danubio.py) en los canales A y B, en bucle, mientras el ordenador de
     atraque esta al mando. Los efectos siguen sonando en el canal C.
   La libreria protege psg_tick con su propio cerrojo: las llamadas desde el juego no necesitan inhibir la interrupcion. */
#include "sound.h"
#include "psg.h"
#include "psg_irq.h"

extern const unsigned char snd_danubio[];

#define FX_MAX 80                                  /* cuadros (snd_fx_ticks no da mas) */
#define FX_BYTES (21 + 3 * FX_MAX + 8)
#define LAS_NOTE 47                                /* laser: nota final (si 4, ~494 Hz; nota 45 = la 440) */
#define LAS_SPAN (24 * PSG_RES)                    /* y empieza dos octavas por encima (~2 kHz): desplazamiento <= 127 */

static const psg_desc_t *dev = 0;
static int up = 0;
static long fxl[2][(FX_BYTES + 3) / 4];
static int fxi = 0;

static void psg_shutdown(void)
{
    if (!up) return;
    psg_sfx_stop();
    psg_stop();
    psg_irq_off();
    up = 0;
}

int snd_psg_init(void)
{
#ifdef NOSOUND
    return 0;
#else
    if (up) return 1;
    dev = psg_search();
    if (!dev || psg_init(dev) != 0) return 0;
    psg_irq_on(psg_tick);
    plat_exit_hook = psg_shutdown;
    up = 1;
    return 1;
#endif
}

/* Indice de la tabla de periodos (nota * PSG_RES + fraccion) mas cercano al tono del Apple II con 'cyc' ciclos entre clics:
   f = 1020500 / (2 cyc) Hz y periodo del AY = reloj / (16 f) = reloj * cyc / 8164000 (la tabla va de mayor a menor periodo) */
static int pitch_idx(long cyc)
{
    const psg_u16 *t = psg_period_table();
    long want = (long)(dev->clock / 1000UL) * cyc / 8164L;
    int lo = 0, hi = PSG_TABLE_LEN - 1, mid;
    if (want >= (long)t[lo]) return lo;
    if (want <= (long)t[hi]) return hi;
    while (hi - lo > 1) {
        mid = (lo + hi) / 2;
        if ((long)t[mid] > want) lo = mid; else hi = mid;
    }
    return ((long)t[lo] - want < want - (long)t[hi]) ? lo : hi;
}

void snd_psg_fx(int kind, long c0, long c1, long ticks)
{
    u8 *b, *d;
    int i0, i1, base, k, p, v, np, n, a, h;
    if (!up) return;
    b = (u8 *)fxl[fxi];
    fxi ^= 1;
    n = (int)(ticks < 1 ? 1 : (ticks > FX_MAX ? FX_MAX : ticks));
    i0 = pitch_idx(c0);
    i1 = pitch_idx(c1);
    base = (i0 < i1 ? i0 : i1) / PSG_RES;          /* nota; el resto va en el desplazamiento de cada cuadro (siempre >= 0) */
    if (kind == SND_FX_LASER) base = LAS_NOTE;

    b[0] = 'P'; b[1] = 'S'; b[2] = 'G'; b[3] = '1';
    b[4] = 1; b[5] = PSG_RES; b[6] = (u8)(kind == SND_FX_EXPL || kind == SND_FX_NOISE ? PSG_F_NOISE : 0); b[7] = 50;
    b[14] = 0; b[15] = 16;                         /* tabla de instrumentos: uno, en 18 */
    b[16] = 0; b[17] = 18;
    b[18] = (u8)(3 * n); b[19] = 0; b[20] = 0;     /* dlen, sin bucle */
    d = b + 21;
    for (k = 0; k < n; k++) {
        if (kind == SND_FX_EXPL) {                 /* chasquido (2 cuadros de ruido agudo), retumbo a todo volumen hasta 1/5 y cola que se
                                                      apaga (el volumen del AY es logaritmico: bajar un paso por igual es una caida
                                                      exponencial, la de un sonido que se extingue) mientras el ruido se hace grave */
            h = n / 5;
            if (k == 0) { v = 15; np = 1; }
            else if (k == 1) { v = 15; np = 4; }
            else {
                v = (k <= h) ? 15 : 15 - 14 * (k - h) / (n - h);
                np = 8 + 23 * k / n;
            }
            *d++ = (u8)(PSG_E_NOISE | PSG_E_EXT | v); *d++ = PSG_X_NOISE; *d++ = (u8)np;
        } else if (kind == SND_FX_LASER) {         /* "pew": de LAS_NOTE + 24 semitonos a LAS_NOTE; la caida en semitonos va como
                                                      (1 - t)^2 (deprisa al principio) y el volumen se apaga hacia el final */
            p = LAS_SPAN * (n - 1 - k) * (n - 1 - k) / ((n - 1) * (n - 1));
            v = 15 - 10 * k * k / ((n - 1) * (n - 1));
            *d++ = (u8)(PSG_E_TONE | PSG_E_EXT | v); *d++ = PSG_X_PITCH; *d++ = (u8)p;
        } else if (kind == SND_FX_NOISE) {         /* siseo (agudo) o bomba (grave); se apaga en el ultimo tercio */
            v = (3 * k < 2 * n) ? 12 : 12 - 3 * (3 * k - 2 * n) * 4 / n;
            if (v < 1) v = 1;
            np = c0 < 1500 ? 2 : 18;
            *d++ = (u8)(PSG_E_NOISE | PSG_E_EXT | v); *d++ = PSG_X_NOISE; *d++ = (u8)np;
        } else {                                   /* tono o barrido: el desplazamiento recorre de i0 a i1 */
            p = i0 + (n > 1 ? (i1 - i0) * k / (n - 1) : 0) - base * PSG_RES;
            if (p > 127) p = 127;
            v = (k == n - 1) ? 9 : 13;
            *d++ = (u8)(PSG_E_TONE | PSG_E_EXT | v); *d++ = PSG_X_PITCH; *d++ = (u8)p;
        }
    }
    a = (int)(d - b);                              /* flujo A: instrumento 0, duracion n + 1, la nota y STOP */
    b[8] = (u8)(a >> 8); b[9] = (u8)a;
    b[10] = b[12] = (u8)((a + 5) >> 8); b[11] = b[13] = (u8)(a + 5);    /* B y C: el STOP (en un efecto solo cuenta A) */
    *d++ = PSG_INS(0);
    *d++ = PSG_OP_DUR16; *d++ = (u8)((n + 1) >> 8); *d++ = (u8)(n + 1);
    *d++ = (u8)base;
    *d++ = PSG_OP_STOP;
    psg_sfx(b, 0);
}

void snd_psg_off(void) { if (up) psg_sfx_stop(); }

void snd_psg_music(int on)
{
    if (!up) return;
    if (on) psg_play(snd_danubio, 1);
    else psg_stop();
}
