/* Sonido del QL por IPC (comandos 10 = BEEP y 11 = BEEP OFF). C89.
   En el Apple II los sonidos son bucles que hacen "clic" en el altavoz y bloquean la CPU; en el QL el IPC genera
   el tono por su cuenta, asi que cada efecto se traduce a parametros BEEP calculados con los mismos tiempos del original.
   Avisos: (1) un BEEP nuevo cancela el anterior; por eso hay prioridades (ver snd_tick);
   (2) el manual avisa de no usar BEEP mientras se carga/descarga un job (puede colgar el QL): silenciar durante carga de ficheros;
   (3) tonos muy agudos dificultan la lectura del teclado por el IPC: el pitch minimo es SND_MIN_PITCH. */
#ifndef SOUND_H
#define SOUND_H
#include "platform.h"

#define SND_MIN_PITCH 2

#define SND_P_UI    1      /* beep, boop, campana */
#define SND_P_LASER 2
#define SND_P_BLIP  3      /* ECM, hiperespacio, siseos */
#define SND_P_BOMB  4
#define SND_P_EXPL  5
#define SND_P_DEATH 6

struct snd_params {
    u8 pitch1, pitch2;
    unsigned grad_x;       /* intervalo entre notas (pasos de 43,64 us del 8049) */
    unsigned duration;     /* 1..32767 (0 seria "infinito") */
    u8 grad_y, wrap, fuzz, rnd;   /* 4 bits cada uno */
};

/* Backend: envia un bloque MT.IPCOM de 'len' bytes. Devuelve 0 si va bien. */
int snd_ipc(const u8 *blk, int len);

void snd_init(void);
extern void (*snd_dornd_hook)(void);     /* un DORND del juego (lo pone ships_hooks): SOEXPL, SOHISS y SOBOMB del original llaman a
                                            DORND una vez por clic para el retardo, y eso cambia la secuencia de numeros al azar */
void snd_enable(int on);           /* equivale a DNOIZ del original; al desactivar silencia */
int  snd_enabled(void);
void snd_off(void);                /* BEEP sin parametros */
void snd_tick(long ms);            /* el bucle principal avisa del tiempo transcurrido */
void snd_send(const struct snd_params *p, int prio);

/* Efectos del original (mismos nombres y argumentos que las rutinas del Apple II) */
void snd_sobeep(int x, int y);     /* tono: periodo x, longitud y (clics) */
void snd_soblip(int x, int y);     /* ECM (y=20) e hiperespacio (y=90): el periodo baja = tono sube */
void snd_soexpl(int y);            /* explosion: y = 15, 40, 55 o 210 */
void snd_sohiss(int y);            /* siseo: y = 0 (256), 10, 50, 120 */
void snd_sobomb(void);
void snd_lasnoise(void);
void snd_beep(void);
void snd_boop(void);
void snd_bell(void);
void snd_exno(void);               /* golpe de laser a otra nave */
void snd_exno3(void);              /* colision, contenedor o misil explotando */
void snd_exno2(void);              /* nave destruida */
void snd_death(void);

/* PSG (AY-3-8910 de la QSound y compatibles, libreria qlsound de QL_GamesAPI). snd_init busca la placa; si la hay, los efectos son los
   del Elite de Atari ST (mismo chip; src/sfx_st.c, de tools/gen_st_sfx.py) en el canal C en vez del BEEP del IPC, y la musica es el
   Danubio azul del ST en los tres canales (mientras suena no hay efectos, como en el ST). Las funciones de arriba conservan los DORND
   del original con los dos backends. Backend: sound_psg.c en el QL; sound_host.c en el PC (sin PSG: snd_psg_init devuelve 0). */
int  snd_psg(void);                /* 1 si el sonido va por el PSG */
void snd_music(int on);            /* musica del ordenador de atraque (el Danubio azul): 1 = sonando, 0 = se apaga poco a poco */
void snd_laser_fire(u8 laser);     /* disparo nuestro (LASNOISE): con PSG, pulsos y mineria FX_MULTI_LASER; haz y militar, nada (suenan
                                      seguidos con snd_flight_cont) */
void snd_laser_hit_us(void);       /* nos alcanza un laser (LASNOISE en el original): con PSG, FX_SHIELDS */
void snd_ouch(void);               /* golpe que pasa los escudos o choque con la estacion (EXNO3): con PSG, FX_SHIELDS */
void snd_cargo(void);              /* propio con PSG (FX_CARGO): carga recogida; sin PSG, nada */
void snd_jump(void);               /* propio con PSG (FX_SPACEJUMP): salto J; sin PSG, nada */
void snd_flight_cont(int beam, int speed, int rcs);  /* cada fotograma de vuelo, sonidos continuos del ST (con PSG, si no suena un
                                      efecto): beam = 2 haz o 3 militar mantenido; speed = velocidad (1..40) si se esta acelerando o
                                      frenando, -1 si no (motor); rcs = 1 si se gira (propulsores) */
void snd_cont_stop(void);          /* calla los sonidos continuos (pausa, pantallas, fin del vuelo) */
int  snd_psg_init(void);           /* backend: 1 si hay PSG y queda listo (con el reloj de 50 Hz enganchado) */
void snd_psg_st(int id);           /* backend: lanza el efecto del ST id (SFX_ST_*) */
int  snd_psg_busy(void);           /* backend: 1 si suena un efecto (o un bucle) en el canal C */
void snd_psg_engine(long per, int attack);   /* backend: bucle del motor con periodo per (2 MHz) */
void snd_psg_off(void);            /* backend: calla el efecto */
unsigned long snd_psg_ticks(void); /* backend: reloj de 50 Hz (plat_ticks) */
void snd_psg_music(int on);        /* backend: 1 empieza el Danubio azul, 0 lo apaga poco a poco, -1 lo para */

/* Conversiones (expuestas para pruebas) */
long snd_pitch_from_cycles(long cycles);          /* ciclos del 6502 entre clics -> pitch QL */
long snd_units_from(long clicks, long cycles);    /* duracion en unidades QL */
#endif
