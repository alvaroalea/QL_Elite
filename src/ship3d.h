/* Naves: ship_draw (antes LL9) decide como se ve la nave de INWK y la pone en la cola de ql3d (view3d.h); DOEXP sigue usando XX3 y el
   monton de la nave (zxx19) para la nube de la explosion. Recorte de lineas LL118..CLIP2 (lo usa el sol). */
#ifndef SHIP3D_H
#define SHIP3D_H
#include "state.h"
#include "emath.h"
#include "ship_math.h"
#include "shipdata.h"

extern u8 ztype;                    /* TYPE: tipo de la nave actual (bit 7 = planeta/sol) */
extern const u8 *zxx0;              /* XX0: plano de la nave (ver SHIP_BP) */
extern u8 *zxx19;                   /* XX19: monton de la nave (nube de la explosion; byte HEAP_SCAN: color del radar) */
extern u8 *zinf;                    /* INF: bloque de la nave en K% (se ponen a 0 sus bytes 28 y 30 al explotar) */
extern u8 zxx13, zswap;             /* los deja CLIP2 */
extern u8 xx3[258];                 /* XX3: coordenadas de pantalla de los vertices (4 bytes cada uno) para DOEXP */
extern u8 ship_c_in;                /* acarreo con que se entra (lo usa el primer DORND al explotar) */

extern void (*ship_doexp_hook)(void);
extern void (*ship_planet_hook)(void);

void ship_draw(void);               /* la nave de INWK: a la cola de ql3d, punto lejano, explosion o planeta/sol */
u8   ship_clip(void);               /* recorta XX15/XX12; devuelve 1 si la linea queda fuera */
u8   ship_clip2(u8 a);              /* entrada CLIP2 (a = XX15+5) */
extern u8 ship_dbg_skip;           /* DEBUG (SHIFT-D): bit 0 = sin ship_draw, bit 1 = sin dibujo de naves */
#endif
