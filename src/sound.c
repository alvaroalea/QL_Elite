#include "sound.h"

/* Apple II: CPU a 1.0205 MHz; cada clic invierte el altavoz, asi que frecuencia = 1.0205e6 / (2 * ciclos_por_clic).
   QL (8049 del IPC, 22.917 pasos por segundo; sQLux, que modela el protocolo real): medio periodo = (pitch - 1 + 10,6) pasos, es decir
   frecuencia = 22917 / (2 * (pitch + 9,6)) Hz  =>  pitch = 0.022457 * ciclos - 9.6.
   Duracion e intervalo en pasos de 1/22917 s = 43,64 us (no los 72 us del manual): clics * ciclos / 1.0205e6 * 22917 = clics * ciclos * 0.022457. */
#define SND_NOISE_FUZZ 12   /* ajustar de oido en el QL real */
#define SND_NOISE_RND  12

static int enabled = 1;
static int psg_on = 0;          /* hay PSG: los efectos van por el y no por el IPC */
static int music_on = 0;
void (*snd_dornd_hook)(void) = 0;

/* los DORND que gastan los sonidos con retardo aleatorio, solo si el sonido esta activo (BIT DNOIZ; BMI SOUR) */
static void dornds(long n) { if (enabled && snd_dornd_hook) while (n--) snd_dornd_hook(); }
static long clock_ms = 0;
static long busy_until = 0;
static int busy_prio = 0;

long snd_pitch_from_cycles(long cycles)
{
    long n = cycles * 22457L + 500000L - 9600000L;
    long p;
    if (n < 0) return SND_MIN_PITCH;
    p = n / 1000000L;
    if (p < SND_MIN_PITCH) p = SND_MIN_PITCH;
    if (p > 255) p = 255;
    return p;
}

long snd_units_from(long clicks, long cycles)
{
    long u = clicks * cycles * 2246L / 100000L;
    if (u < 1) u = 1;
    if (u > 32767L) u = 32767L;
    return u;
}

void snd_init(void) { enabled = 1; clock_ms = 0; busy_until = 0; busy_prio = 0; music_on = 0; psg_on = snd_psg_init(); }
int snd_enabled(void) { return enabled; }
int snd_psg(void) { return psg_on; }

void snd_music(int on)
{
    on = (on && enabled && psg_on) ? 1 : 0;
    if (on == music_on) return;
    music_on = on;
    snd_psg_music(on);
}

/* Duracion de un efecto en el PSG. Los del original duran lo que sus clics (muchos, menos de un cuadro de 20 ms): con un minimo de 2
   cuadros; las explosiones y el ruido, mas largos que en el Apple II (decision propia: el del original es un chasquido de pocos ms;
   una explosion con su cola suena mas real): 15 clics (impacto) 0,3 s, 55 (nave destruida) 0,7 s, 210 (muerte) 1,6 s. El laser, 160 ms */
long snd_fx_ticks(int kind, long cycles, long clicks)
{
    long t = (clicks * cycles / 1020L + 10) / 20;           /* ms a 1,0205 MHz -> cuadros */
    if (kind == SND_FX_EXPL) t = 8 + clicks / 2;
    else if (kind == SND_FX_LASER) t = 8;
    else if (kind == SND_FX_NOISE && t < 6) t = 6;
    if (t < 2) t = 2;
    if (t > 80) t = 80;
    return t;
}

/* Efecto por el PSG con las mismas prioridades que el BEEP */
static void psg_fx(int kind, long c0, long c1, long clicks, int prio)
{
    long t = snd_fx_ticks(kind, (c0 + c1) / 2, clicks);
    if (!enabled) return;
    if (clock_ms < busy_until && prio < busy_prio) return;
    busy_until = clock_ms + t * 20;
    busy_prio = prio;
    snd_psg_fx(kind, c0, c1, t);
}

void snd_off(void)
{
    static u8 blk[8];
    blk[0] = 11; blk[1] = 0; blk[2] = 0; blk[3] = 0; blk[4] = 0; blk[5] = 0;
    blk[6] = 1;                                  /* respuesta %01 = ninguna (con 0 = %00, MT.IPCOM leia 4 bits que el 8049 no envia) */
    if (psg_on) snd_psg_off(); else snd_ipc(blk, 7);
    busy_until = 0; busy_prio = 0;
}

void snd_enable(int on)
{
    enabled = on ? 1 : 0;
    if (!enabled) { snd_music(0); snd_off(); }
}

void snd_tick(long ms)
{
    clock_ms += ms;
    if (clock_ms >= busy_until) busy_prio = 0;
}

/* Bloque MT.IPCOM de BEEP (15 bytes), como lo espera el 8049 (64 bits de parametros; sQLux, ejemplo de ChibiAkumas): orden 10,
   8 bytes de parametros, especificador $0000AAAA (2 bits por byte: %10 = 8 bits), pitch 1, pitch 2, intervalo y duracion de 16 bits
   CON EL BYTE BAJO PRIMERO (el 8049 es little-endian; en big-endian una duracion de $00E6 llegaba como $E600: pitidos larguisimos),
   byte paso/vuelta (paso en el nibble alto), byte aleatorio/difuso (aleatorio en el alto) y la longitud de la respuesta: 1 = %01 =
   ninguna. Con 0 (%00 = 4 bits) MT.IPCOM leia 4 bits que el 8049 no manda y el enlace se desincronizaba: tras varios BEEP seguidos
   el QL se colgaba. */
void snd_send(const struct snd_params *p, int prio)
{
    static u8 blk[16];
    long dur_ms;
    if (!enabled) return;
    if (clock_ms < busy_until && prio < busy_prio) return;       /* no pisar un sonido mas importante */
    blk[0] = 10; blk[1] = 8;
    blk[2] = 0; blk[3] = 0; blk[4] = 0xAA; blk[5] = 0xAA;
    blk[6] = p->pitch1; blk[7] = p->pitch2;
    blk[8] = (u8)(p->grad_x & 255); blk[9] = (u8)((p->grad_x >> 8) & 0x7F);
    blk[10] = (u8)(p->duration & 255); blk[11] = (u8)((p->duration >> 8) & 0x7F);
    blk[12] = (u8)(((p->grad_y & 15) << 4) | (p->wrap & 15));
    blk[13] = (u8)(((p->rnd & 15) << 4) | (p->fuzz & 15));
    blk[14] = 1;
    snd_ipc(blk, 15);
    dur_ms = (long)p->duration * 4364L / 100000L;                /* 43,64 us por paso */
    busy_until = clock_ms + dur_ms;
    busy_prio = prio;
}

static void tone(long pitch, long units, int prio)
{
    struct snd_params p;
    p.pitch1 = (u8)pitch; p.pitch2 = 0; p.grad_x = 0; p.duration = (unsigned)units;
    p.grad_y = 0; p.wrap = 0; p.fuzz = 0; p.rnd = 0;
    snd_send(&p, prio);
}

/* Barrido de pitch_a (inicio) a pitch_b (final). Pitch menor = tono mas agudo.
   Tono que baja: pitch1=a, pitch2=b, paso positivo. Tono que sube: pitch1=b, pitch2=a, paso negativo (16-paso). */
static void sweep(long a, long b, long units, int noisy, int prio)
{
    struct snd_params p;
    long range, step, notes;
    if (a == b) { tone(a, units, prio); return; }
    range = a > b ? a - b : b - a;
    step = 1 + range / 16; if (step > 7) step = 7;
    notes = range / step + 1;
    p.grad_x = (unsigned)(units / notes); if (p.grad_x < 1) p.grad_x = 1;
    p.duration = (unsigned)units;
    if (b > a) { p.pitch1 = (u8)a; p.pitch2 = (u8)b; p.grad_y = (u8)step; }
    else       { p.pitch1 = (u8)b; p.pitch2 = (u8)a; p.grad_y = (u8)((16 - step) & 15); }
    p.wrap = 0;
    p.fuzz = noisy ? SND_NOISE_FUZZ : 0;
    p.rnd = noisy ? SND_NOISE_RND : 0;
    snd_send(&p, prio);
}

/* Ruido: muchas notas cortas aleatorias dentro de [lo, hi] */
static void noise(long lo, long hi, long units, int prio)
{
    struct snd_params p;
    p.pitch1 = (u8)lo; p.pitch2 = (u8)hi; p.grad_x = 20; p.duration = (unsigned)units;
    p.grad_y = 1; p.wrap = 0; p.fuzz = 15; p.rnd = 15;
    snd_send(&p, prio);
}

/* SOBEEP: por clic 4 + 3 + 5*(x-1) + 4 + 2 + 3 = 5x + 11 ciclos */
void snd_sobeep(int x, int y)
{
    long cyc = 5L * x + 11;
    if (psg_on) { psg_fx(SND_FX_TONE, cyc, cyc, y ? y : 256, SND_P_UI); return; }
    tone(snd_pitch_from_cycles(cyc), snd_units_from(y ? y : 256, cyc), SND_P_UI);
}

/* SOBLIP: el periodo baja un paso por clic (DEC): ciclos = 7*T + 14, de T = x-1 a x-y */
void snd_soblip(int x, int y)
{
    long t0 = x - 1, t1 = x - y, c0, c1;
    if (t0 < 1) t0 = 1;
    if (t1 < 1) t1 = 1;
    c0 = 7 * t0 + 14; c1 = 7 * t1 + 14;
    if (psg_on) { psg_fx(SND_FX_SWEEP, c0, c1, y, SND_P_BLIP); return; }
    sweep(snd_pitch_from_cycles(c0), snd_pitch_from_cycles(c1), snd_units_from(y, (c0 + c1) / 2), 0, SND_P_BLIP);
}

/* SOEXPL: T sube de 51 a 50+y (sin pasar de 256); ciclos ~ 9*T + 1010 (retardo aleatorio medio ~900). En el original es un
   chasquido de ruido de 15 a 200 ms; aqui (propio) dura mas y baja: por el IPC, un barrido con ruido (aleatorio y difuso al maximo)
   de pitch 16 (~900 Hz) a 60 + y / 2 (~165 Hz para la nave destruida, ~70 Hz la muerte) en 120 + 5 y ms (0,2 s el impacto, 0,4 s la
   nave destruida, 1,2 s la muerte). Por el PSG: ver sound_psg.c. Los DORND del retardo aleatorio son los del original */
void snd_soexpl(int y)
{
    long t1 = 50 + y, c0, c1, n = y ? y : 256, ms, hi;
    if (t1 > 256) t1 = 256;
    c0 = 9 * 51L + 1010; c1 = 9 * t1 + 1010;
    if (psg_on) psg_fx(SND_FX_EXPL, c0, c1, n, n >= 200 ? SND_P_DEATH : SND_P_EXPL);
    else {
        ms = 120 + 5 * n; if (ms > 1400) ms = 1400;
        hi = 60 + n / 2; if (hi > 200) hi = 200;
        sweep(16, hi, ms * 1000L / 44, 1, n >= 200 ? SND_P_DEATH : SND_P_EXPL);
    }
    dornds(n);                                   /* DEY; BNE BEEPL4 */
}

/* SOHISS: ~965 ciclos por clic (retardo aleatorio medio). y = 0 significa 256 clics */
void snd_sohiss(int y)
{
    long n = y ? y : 256;
    long p = snd_pitch_from_cycles(965);
    if (psg_on) psg_fx(SND_FX_NOISE, 965, 965, n, SND_P_BLIP);
    else noise(p - 3, p + 5, snd_units_from(n, 965), SND_P_BLIP);
    dornds(n);
}

/* SOBOMB: 25 clics con retardo de 7*(224..255) ciclos: ~1745 por clic */
void snd_sobomb(void)
{
    long p = snd_pitch_from_cycles(1745);
    if (psg_on) psg_fx(SND_FX_NOISE, 1745, 1745, 25, SND_P_BOMB);
    else noise(p - 3, p + 3, snd_units_from(25, 1745), SND_P_BOMB);
    dornds(25);
}

/* LASNOISE: en el original, 11 clics con T de 152 a 172 (+2 por clic, ciclos = 5*T + 21): un clic de ~9 ms a ~600 Hz. Propio: el
   "pew" de los blasters del cine, un tono que cae deprisa y luego mas despacio. Por el IPC, barrido lineal del periodo de pitch 2 (~985 Hz,
   el mas agudo que se permite) a 45 (~210 Hz) en 150 ms: la frecuencia, 1 / periodo, cae primero deprisa. Por el PSG (sound_psg.c),
   de ~2 kHz a ~500 Hz en 160 ms, apagandose */
void snd_lasnoise(void)
{
    if (psg_on) { psg_fx(SND_FX_LASER, 0, 0, 8, SND_P_LASER); return; }
    sweep(SND_MIN_PITCH, 45, 150L * 1000L / 44, 0, SND_P_LASER);
}

void snd_beep(void) { snd_sobeep(110, 30); }
void snd_boop(void) { snd_sobeep(255, 99); }
void snd_bell(void)
{
    if (psg_on) { psg_fx(SND_FX_TONE, 500, 500, 204, SND_P_UI); return; }      /* ~1 kHz durante ~100 ms */
    tone(SND_MIN_PITCH, 2292, SND_P_UI);
}      /* ~1 kHz durante ~100 ms (2292 pasos de 43,64 us) */
void snd_exno(void) { snd_soexpl(15); }
void snd_exno3(void) { snd_soexpl(40); }
void snd_exno2(void) { snd_soexpl(55); }
void snd_death(void) { snd_soexpl(210); }
