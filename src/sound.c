#include "sound.h"
#include "sfx_st.h"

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

/* ---- PSG: efectos del Atari ST ----
   El ST reparte sus efectos entre tres canales; aqui solo hay uno (el C: qlsound deja A y B a la musica), asi que cada efecto lleva una
   prioridad y unos cuadros en los que nada de menos prioridad lo corta (decision propia: luego cualquiera puede). Los que se piden
   muchas veces seguidas (ECM, hiperespacio, despegue) no vuelven a empezar mientras suenan. Mientras suena la musica (y mientras se
   apaga) no hay efectos, como en el ST. Los tiempos van por el reloj de 50 Hz (snd_psg_ticks). */
static int st_cur = -1, st_prio = 0, st_alt = 0;
static unsigned long st_until = 0, fade_end = 0;
static int fading = 0;
static int cont_cur = 0, cont_speed = 0;          /* sonido continuo que suena: 0, ST_BEAM, ST_MIL, ST_ENGINE o ST_RCS */
#define ST_BEAM 1
#define ST_MIL 2
#define ST_ENGINE 3
#define ST_RCS 4

static int music_quiet(void)                      /* 1 si la musica (o su fundido) no deja sonar efectos */
{
    if (music_on) return 0;
    if (fading && snd_psg_ticks() - fade_end < 0x80000000UL) { fading = 0; snd_psg_music(-1); }
    return !fading;
}

static void st_fx(int id, int prio, int protect, int once)
{
    unsigned long now;
    if (!enabled || !psg_on || !music_quiet()) return;
    now = snd_psg_ticks();
    if (once && st_cur == id && snd_psg_busy()) return;
    if (st_cur >= 0 && now - st_until >= 0x80000000UL && prio < st_prio && snd_psg_busy()) return;   /* now < st_until */
    if (id == SFX_ST_EXPLOSION) { id += st_alt; st_alt ^= 1; }                 /* dos series de ruido, alternas */
    st_cur = id; st_prio = prio; st_until = now + (unsigned long)protect;
    cont_cur = 0;
    snd_psg_st(id);
}

void snd_music(int on)
{
    on = (on && enabled && psg_on) ? 1 : 0;
    if (on == music_on) return;
    music_on = on;
    snd_cont_stop();
    if (on) { fading = 0; st_cur = -1; cont_cur = 0; snd_psg_music(1); return; }
    if (!enabled) { fading = 0; snd_psg_music(-1); return; }
    fading = 1; fade_end = snd_psg_ticks() + 8 * 15;  /* START_FADE: un paso de volumen cada 15 cuadros (8 pasos: la musica va a 8) */
    snd_psg_music(0);
}

void snd_laser_fire(u8 laser)
{
    if (psg_on) { if (!(laser & 0x80)) st_fx(SFX_ST_LASER, 2, 16, 0); return; }
    snd_lasnoise();
}

void snd_laser_hit_us(void) { if (psg_on) st_fx(SFX_ST_SHIELDS, 4, 24, 0); else snd_lasnoise(); }
void snd_cargo(void) { st_fx(SFX_ST_CARGO, 3, 29, 0); }
void snd_jump(void) { st_fx(SFX_ST_SPACEJUMP, 6, 165, 1); }

void snd_cont_stop(void)
{
    if (cont_cur && psg_on) snd_psg_off();
    cont_cur = 0;
}

/* UPDATE_BEAM_SOUND, UPDATE_ENGINE_SOUND y UPDATE_RCS_SOUND del ST: con prioridad (haz, motor, propulsores) y solo si no suena un
   efecto. El motor: periodo 1920 - 960 * velocidad / 40 (de 65 a 130 Hz) */
void snd_flight_cont(int beam, int speed, int rcs)
{
    int want;
    long per;
    if (!psg_on) return;
    if (!enabled || !music_quiet()) { cont_cur = 0; return; }
    if (!cont_cur && snd_psg_busy()) return;                        /* suena un efecto */
    want = beam == 3 ? ST_MIL : beam ? ST_BEAM : speed >= 0 ? ST_ENGINE : rcs ? ST_RCS : 0;
    if (!want) { snd_cont_stop(); return; }
    if (want == cont_cur && (want != ST_ENGINE || speed == cont_speed)) return;
    if (want == ST_ENGINE) {
        if (speed > 40) speed = 40;
        per = 1920L - 960L * speed / 40;
        snd_psg_engine(per, cont_cur != ST_ENGINE);                 /* si ya sonaba, sin volver a subir el volumen */
        cont_speed = speed;
    } else snd_psg_st(want == ST_BEAM ? SFX_ST_BEAM : want == ST_MIL ? SFX_ST_MILITARY : SFX_ST_RCS);
    st_cur = -1;
    cont_cur = want;
}

void snd_off(void)
{
    static u8 blk[8];
    blk[0] = 11; blk[1] = 0; blk[2] = 0; blk[3] = 0; blk[4] = 0; blk[5] = 0;
    blk[6] = 1;                                  /* respuesta %01 = ninguna (con 0 = %00, MT.IPCOM leia 4 bits que el 8049 no envia) */
    if (psg_on) snd_psg_off(); else snd_ipc(blk, 7);
    busy_until = 0; busy_prio = 0;
    st_cur = -1; cont_cur = 0;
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
    if (psg_on) { st_fx(SFX_ST_LOCKED, 1, 9, 0); return; }
    tone(snd_pitch_from_cycles(cyc), snd_units_from(y ? y : 256, cyc), SND_P_UI);
}

/* SOBLIP: el periodo baja un paso por clic (DEC): ciclos = 7*T + 14, de T = x-1 a x-y */
void snd_soblip(int x, int y)
{
    long t0 = x - 1, t1 = x - y, c0, c1;
    if (t0 < 1) t0 = 1;
    if (t1 < 1) t1 = 1;
    c0 = 7 * t0 + 14; c1 = 7 * t1 + 14;
    if (psg_on) {                                /* ECM (y = 20) o hiperespacio (y = 90, nueve seguidos) */
        if (y == 20) st_fx(SFX_ST_ECM, 3, 115, 1); else st_fx(SFX_ST_HYPERSPACE, 7, 474, 1);
        return;
    }
    sweep(snd_pitch_from_cycles(c0), snd_pitch_from_cycles(c1), snd_units_from(y, (c0 + c1) / 2), 0, SND_P_BLIP);
}

/* SOEXPL: T sube de 51 a 50+y (sin pasar de 256); ciclos ~ 9*T + 1010 (retardo aleatorio medio ~900) */
void snd_soexpl(int y)
{
    long t1 = 50 + y, c0, c1;
    if (t1 > 256) t1 = 256;
    c0 = 9 * 51L + 1010; c1 = 9 * t1 + 1010;
    if (psg_on) { if (y >= 200) st_fx(SFX_ST_EXPLOSION, 6, 299, 0); else st_fx(SFX_ST_EXPLOSION, 5, 50, 0); }
    else sweep(snd_pitch_from_cycles(c0), snd_pitch_from_cycles(c1), snd_units_from(y, (c0 + c1) / 2), 1,
          y >= 200 ? SND_P_DEATH : SND_P_EXPL);
    dornds(y ? y : 256);                         /* DEY; BNE BEEPL4 */
}

/* SOHISS: ~965 ciclos por clic (retardo aleatorio medio). y = 0 significa 256 clics */
void snd_sohiss(int y)
{
    long n = y ? y : 256;
    long p = snd_pitch_from_cycles(965);
    if (psg_on) {                                /* despegue (dos de 256 clics), misil lanzado (120), misil enemigo (50); los anillos
                                                    de los tuneles (10) no suenan: ya suena el despegue o el hiperespacio */
        if (y == 0) st_fx(SFX_ST_LAUNCH, 7, 233, 1);
        else if (y == 120) st_fx(SFX_ST_MISSILE, 4, 25, 0);
        else if (y == 50) st_fx(SFX_ST_ALERT, 4, 15, 0);
    }
    else noise(p - 3, p + 5, snd_units_from(n, 965), SND_P_BLIP);
    dornds(n);
}

/* SOBOMB: 25 clics con retardo de 7*(224..255) ciclos: ~1745 por clic */
void snd_sobomb(void)
{
    long p = snd_pitch_from_cycles(1745);
    if (psg_on) st_fx(SFX_ST_BOMB, 5, 106, 0);
    else noise(p - 3, p + 3, snd_units_from(25, 1745), SND_P_BOMB);
    dornds(25);
}

/* LASNOISE: 11 clics, T de 152 a 172 (+2 por clic), ciclos = 5*T + 21 */
void snd_lasnoise(void)
{
    long c0 = 5L * 152 + 21, c1 = 5L * 172 + 21;
    if (psg_on) { st_fx(SFX_ST_LASER, 2, 16, 0); return; }
    sweep(snd_pitch_from_cycles(c0), snd_pitch_from_cycles(c1), snd_units_from(11, (c0 + c1) / 2), 0, SND_P_LASER);
}

void snd_beep(void) { snd_sobeep(110, 30); }                     /* con PSG: FX_LOCKED */
void snd_boop(void) { if (psg_on) st_fx(SFX_ST_ERROR, 1, 6, 0); else snd_sobeep(255, 99); }
void snd_bell(void)
{
    if (psg_on) { st_fx(SFX_ST_KEYCLICK, 1, 1, 0); return; }      /* con PSG: FX_KEYCLICK */
    tone(SND_MIN_PITCH, 2292, SND_P_UI);
}      /* ~1 kHz durante ~100 ms (2292 pasos de 43,64 us) */
void snd_exno(void) { if (psg_on) { st_fx(SFX_ST_HIT, 3, 7, 0); dornds(15); } else snd_soexpl(15); }   /* con PSG: FX_HIT */
void snd_exno3(void) { snd_soexpl(40); }
void snd_ouch(void)                              /* EXNO3 (los mismos DORND); con PSG, FX_SHIELDS */
{
    if (!psg_on) { snd_exno3(); return; }
    st_fx(SFX_ST_SHIELDS, 4, 24, 0);
    dornds(40);
}
void snd_exno2(void) { snd_soexpl(55); }
void snd_death(void) { snd_soexpl(210); }
