/* Planeta en la vista nativa: contorno, meridianos y crater como poligonales (tres como mucho), dibujadas en XOR, que se cambian
   segmento a segmento entre fotogramas. Calculo y dibujo en C (arcs.c, referencia) o en ensamblador (ql_arcs.asm, con ASM_ARCS).
   Ver docs/PLANETA.md. */
#ifndef ARCS_H
#define ARCS_H
#include "platform.h"

#define ARC_PTS 33                       /* puntos por poligonal como mucho (32 segmentos) */
/* Estado (palabras con signo): 0 n0, 1 n1, 2 n2 (puntos dibujados de cada poligonal: 0 y 1 meridianos o crater, 2 contorno), 3 pn0,
   4 pn1, 5 pn2 (puntos calculados para el fotograma nuevo), 6 color con que estan dibujadas, 7 libre; y seis tablas de ARC_PTS pares
   (x, y): viejas 0, 1 y 2, nuevas 0, 1 y 2 */
#define ARC_POLYS 3
#define AS_N(k)   (k)
#define AS_PN(k)  (3 + (k))
#define AS_COL    6
#define AS_OLD(k) (8 + 2 * ARC_PTS * (k))
#define AS_NEW(k) (8 + 2 * ARC_PTS * (ARC_POLYS + (k)))
#define AS_SIZE   (8 + 4 * ARC_PTS * ARC_POLYS)
extern short arcs_state[AS_SIZE];

void arcs_prep(u8 type, int cx, int cy, int rx, int ry);   /* calcula el contorno y las figuras nuevas (sin tocar la pantalla) */
void arcs_commit(u8 col);                /* cambia las figuras dibujadas por las nuevas, segmento a segmento */
void arcs_erase(void);                   /* borra las dibujadas */
int  arcs_drawn(void);                   /* 1 si el contorno esta dibujado */
void arcs_forget(void);                  /* tras borrar la vista: no hay nada dibujado */

extern const u8 arcs_attab[33];         /* tabla de ARCTAN (1/64 de vuelta por pendiente en 1/32) */

/* Versiones en C (referencia exacta del ensamblador). blk: 0 tipo, 1 cx, 2 cy, 3 rx, 4 ry, 5 zK+1, 6 &inwk, 7 &em_sne, 8 &arcs_state,
   9 &arcs_attab */
void arcs_prep_c(long *blk);
/* blk: 0 &arcs_state, 1 color, 2 pantalla */
void arcs_commit_c(long *blk);
#ifdef ASM_ARCS
void ql_arcs_prep(long *blk);
void ql_arcs_commit(long *blk);
#endif
#endif
