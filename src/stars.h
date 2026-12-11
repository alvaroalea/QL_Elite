/* Polvo estelar. Es solo estetico: el juego usa un algoritmo propio (stars.c en C, ql_dust.asm en ensamblador con ASM_DUST), descrito
   en docs/ESTRELLAS.md. Particulas en coordenadas de la vista centradas en el centro (x a la derecha, y hacia arriba) y distancia z,
   todo en 1/128 de punto; se dibujan y se borran con XOR (mismo dibujo que gfx_dust) y tienen su propio generador aleatorio (no
   tocan RAND del juego). Usa ALPHA y BETA (space.c) para los giros y DELTA para la velocidad.
   La transcripcion del original (STARS, STARS1, STARS6, STARS2, FLIP, nWq, PIXEL2) sigue en stars6502.c con sx..szl y delt4: solo la
   enlaza test_stars, que la compara con el 6502. */
#ifndef STARS_H
#define STARS_H
#include "platform.h"

#define NOST 12                          /* particulas de polvo en el espacio normal */

extern u8 stars_nostm;                   /* NOSTM: particulas en uso (NOST normalmente; menos en el espacio de las brujas) */

/* Polvo propio (stars.c / ql_dust.asm). 12 bytes por particula: el ensamblador usa estos desplazamientos */
struct dust_p {
    short x, y, z;                       /* 0, 2, 4: posicion en 1/128 de punto (x, y respecto al centro de la vista; z > 0) */
    short sx, sy;                        /* 6, 8: columna y fila (de la vista, sin yoff) donde se dibujo */
    short zz;                            /* 10: distancia en puntos con que se dibujo + 1; 0 = no esta dibujada */
};
extern struct dust_p dust_p[NOST];       /* particulas 0..stars_nostm-1 */
extern unsigned short dust_seed;         /* generador xorshift de 16 bits (nunca 0) */
/* Bloque de parametros de un paso (palabras largas): lo prepara stars_update y lo leen dust_step_c y ql_dust */
#define DB_VIEW 0                        /* 0 delante, 1 atras, 2 izquierda, 3 derecha */
#define DB_N 1                           /* particulas */
#define DB_DZ 2                          /* avance por fotograma en 1/128 de punto (DELTA * 32) */
#define DB_SA 3                          /* alabeo con signo (-31..31) */
#define DB_SB 4                          /* cabeceo con signo (-8..8) */
#define DB_CY 5                          /* fila del centro de la vista (68 o 80) */
#define DB_CH 6                          /* altura de recorte: se dibuja en las filas 1..CH-1 */
#define DB_SCR 7                         /* direccion de la pantalla (solo ensamblador) */
#define DB_MASK 8                        /* palabra del punto blanco en la posicion 0 ($80C0 modo 8, $C0C0 modo 4) */
#define DB_NODRAW 9                      /* 1 = se mueven pero no se dibujan (DEBUG) */
#define DB_PART 10                       /* direccion de dust_p (solo ensamblador) */
#define DB_SEED 11                       /* direccion de dust_seed (solo ensamblador) */
#define DB_YOFF 12                       /* desplazamiento vertical de lo dibujado en XOR (gfx_yoff_set) */
#define DB_SIZE 13
void dust_step_c(const long *blk);       /* un paso de todas las particulas en C (borrar, mover, renacer, dibujar) */
void dust_params(long *blk, u8 view);    /* rellena el bloque con el estado actual del juego */

/* Transcripcion del original (stars6502.c, solo test_stars) */
extern u8 sx[NOST + 1], sy[NOST + 1], sz[NOST + 1];       /* indices 1..NOSTM */
extern u8 sxl[NOST + 1], syl[NOST + 1], szl[NOST + 1];
extern u8 delt4[2];                      /* DELT4 (16 bits, byte bajo primero) = velocidad * 64 */
extern void (*stars_pixel_hook)(u8 x, u8 y, u8 zz);

#ifdef DEBUG
extern u8 stars_dbg_nodraw;
#endif
void stars_set_speed(u8 delta);          /* DELTA de este fotograma (bucle principal, MA68) */
void stars_update(u8 view);              /* mueve, borra y dibuja el polvo segun la vista (0 delante, 1 atras, 2 izq., 3 der.) */
void stars_new(void);                    /* nube aleatoria nueva dibujada en la pantalla (sin borrar la anterior) */
void stars_flip(void);                   /* cambio de vista: x <-> y y se dibuja (la vista ya se ha borrado) */
void stars_draw_all(void);               /* ayuda de pruebas: redibuja (XOR) todas las particulas donde se dibujaron */
#endif
