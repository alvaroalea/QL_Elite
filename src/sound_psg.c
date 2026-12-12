/* Backend PSG del QL: QSound y placas compatibles con el AY-3-8910 (libreria qlsound del submodulo QL_GamesAPI). SIN PROBAR en hardware.
   - snd_psg_init: psg_search() (lecturas en las direcciones documentadas de QLiont/Next, PiStorm, QSound y QIMSI Gold); si hay placa,
     psg_init y el reloj de 50 Hz de la libreria (psg_irq_on: MT.LPOLL con pila propia) llama a psg_tick. plat_exit_hook lo desengancha
     antes de salir (si no, QDOS llamaria a codigo que ya no existe).
   - Efectos: los del Elite de Atari ST (mismo chip), ya convertidos a bloques PSG1 por tools/gen_st_sfx.py (src/sfx_st.c); suenan en el
     canal C con psg_sfx. La libreria pasa los tonos al reloj de la placa y escala el ruido.
   - Motor: bucle montado aqui (su tono depende de la velocidad), como UPDATE_ENGINE_SOUND del ST.
   - Musica: el Danubio azul con el arreglo del ST (src/danubio.c, de tools/gen_danubio.py) en los tres canales, en bucle; al pararla
     se apaga poco a poco como START_FADE del ST.
   La libreria protege psg_tick con su propio cerrojo: las llamadas desde el juego no necesitan inhibir la interrupcion. */
#include "sound.h"
#include "psg.h"
#include "psg_irq.h"
#include "sfx_st.h"

extern const unsigned char snd_danubio[];

static const psg_desc_t *dev = 0;
static int up = 0;
static long engl[2][16];                           /* bloques del motor (dos: el que suena sigue leyendo el suyo) */
static int engi = 0;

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

void snd_psg_st(int id)
{
    if (!up || id < 0 || id >= SFX_ST_COUNT) return;
    psg_sfx(sfx_st[id], sfx_st_frames[id] == 0);
}

int snd_psg_busy(void) { return up && psg_sfx_playing(); }

/* indice de la tabla de qlsound (nota * PSG_RES + fraccion) mas cercano a un periodo del ST (2 MHz): en el reloj de la placa el
   periodo es per * reloj / 2 MHz (la tabla va de mayor a menor periodo) */
static int st_idx(long per)
{
    const psg_u16 *t = psg_period_table();
    long want = per * (long)(dev->clock / 1000UL) / 2000L;
    int lo = 0, hi = PSG_TABLE_LEN - 1, mid;
    if (want >= (long)t[lo]) return lo;
    if (want <= (long)t[hi]) return hi;
    while (hi - lo > 1) {
        mid = (lo + hi) / 2;
        if ((long)t[mid] > want) lo = mid; else hi = mid;
    }
    return ((long)t[lo] - want < want - (long)t[hi]) ? lo : hi;
}

/* UPDATE_ENGINE_SOUND: tono puro (sin ruido) de periodo per (2 MHz) a volumen 12; con attack, sube de 3 en 3 desde 3 (un cuadro cada
   paso). Un instrumento con el volumen final en bucle y la nota larguisima: suena hasta snd_psg_off u otro efecto */
void snd_psg_engine(long per, int attack)
{
    u8 *b, *d;
    int idx, a, i, n;
    if (!up) return;
    b = (u8 *)engl[engi];
    engi ^= 1;
    idx = st_idx(per);
    n = attack ? 4 : 1;
    b[0] = 'P'; b[1] = 'S'; b[2] = 'G'; b[3] = '1';
    b[4] = 1; b[5] = PSG_RES; b[6] = PSG_F_LOOP; b[7] = 50;
    b[14] = 0; b[15] = 16;                         /* tabla de instrumentos: uno, en 18 */
    b[16] = 0; b[17] = 18;
    b[18] = (u8)(3 * n); b[19] = (u8)(3 * (n - 1)); b[20] = (u8)(3 * n);   /* bucle de sustain: el ultimo dato */
    d = b + 21;
    for (i = 0; i < n; i++) {
        *d++ = (u8)(PSG_E_TONE | PSG_E_EXT | (attack ? 3 * (i + 1) : 12));
        *d++ = PSG_X_PITCH;
        *d++ = (u8)(idx % PSG_RES);
    }
    a = (int)(d - b);                              /* flujo A: instrumento 0, duracion maxima, la nota y JMP al principio */
    b[8] = (u8)(a >> 8); b[9] = (u8)a;
    b[10] = b[12] = (u8)((a + 8) >> 8); b[11] = b[13] = (u8)(a + 8);   /* B y C: el STOP final (en un efecto solo cuenta A) */
    *d++ = PSG_INS(0);
    *d++ = PSG_OP_DUR16; *d++ = 0xFF; *d++ = 0xFF;
    *d++ = (u8)(idx / PSG_RES);
    *d++ = PSG_OP_JMP; *d++ = (u8)(a >> 8); *d++ = (u8)a;
    *d++ = PSG_OP_STOP;
    psg_sfx(b, 1);
}

void snd_psg_off(void) { if (up) psg_sfx_stop(); }

unsigned long snd_psg_ticks(void) { return plat_ticks(); }

/* 1: empieza el Danubio; 0: START_FADE (un paso de volumen cada 15 cuadros); -1: para del todo */
void snd_psg_music(int on)
{
    if (!up) return;
    if (on > 0) { psg_sfx_stop(); psg_play(snd_danubio, 1); }
    else if (on == 0) psg_fade(15);
    else psg_stop();
}
