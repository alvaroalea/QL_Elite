/* Simulacion propia de las naves (no es una transcripcion del 6502): MVEIT, MV40, MV45, MVS4, MVS5, TIDY, TAS2 y HITCH descritos
   por lo que hacen (docs/SIMULACION.md) y calculados con enteros de 16/32 bits con signo, sin acarreos ni tablas de logaritmos.
   Mismo formato de INWK que el original (signo-magnitud): solo cambia la aritmetica.
   El juego la usa con SIM_NATIVE (y el ensamblador src/ql_sim.asm con ASM_SIM); sin SIM_NATIVE, move.c, ship_math.c y combat.c
   siguen con la transcripcion verificada contra el 6502 (la usan las pruebas que comparan con el original). */
#ifndef SIM_H
#define SIM_H
#include "platform.h"

#define SIM_ONE   24576                  /* 1.0 de los vectores de orientacion (96 en el byte alto) */
#define SIM_SHIP  0                      /* clase de objeto de sim_move: nave (avanza por el morro) */
#define SIM_PLAN  1                      /* planeta: sin avance propio */
#define SIM_SUN   2                      /* sol: sin avance ni giro de los vectores (MV45 termina tras z -= DELTA) */

void sim_mveit(void);                    /* MVEIT completo sobre INWK (cadencias de TIDY y TACTICS, radar, velocidad) */
void sim_move(int kind);                 /* la aritmetica de MVEIT partes 2-9 / MV40 + MV45 (C o ql_sim_move) */
void sim_tidy(void);                     /* TIDY (C o ql_sim_tidy) */
void sim_norm16(short *v);               /* v (3 componentes) = v * SIM_ONE / |v| (C o ql_sim_norm) */
u8   sim_tas2(void);                     /* TAS2: XX15 = K3 / |K3| con 96 = 1.0; devuelve XX15+2 */
void sim_sps(u8 station);                /* SPS1 (planeta) o SPS4 (estacion) con sim_tas2: solo para la brujula (dash.c) */
u8   sim_hitch(void);                    /* HITCH */

/* Versiones en C (referencia exacta del ensamblador) */
void sim_move_c(int kind);
void sim_tidy_c(void);
void sim_norm16_c(short *v);
unsigned long sim_isqrt(unsigned long n);  /* raiz cuadrada entera (por defecto) */

#ifdef ASM_SIM
void ql_sim_move(long kind);
void ql_sim_tidy(void);
void ql_sim_norm(short *v);
#endif
#endif
