/* Vista 3D con ql3d (submodulo QL_GamesAPI/ql3d). Solo tipos basicos de C: ql3d.h y platform.h definen los mismos nombres (u8...).

   Mientras esta activa (v3d_begin .. v3d_end) el juego dibuja en un buffer de trabajo de 32 KB con el formato de la pantalla (screen
   apunta a el): polvo, planeta, sol, explosiones, mira, panel y texto se dibujan alli como siempre (XOR incluido). Las naves no: se
   apuntan en una cola (v3d_ship, v3d_line, v3d_dot) y v3d_present, una vez por fotograma, guarda las filas que van a tapar, las pinta
   con ql3d (caras rellenas, orden de pintor), pinta la capa final (rayos del laser y mira), copia el buffer a la pantalla (gfx_copy:
   ensamblador en el QL), quita la capa final y devuelve las filas guardadas al buffer. Asi lo que se dibuja en XOR nunca se mezcla
   con las naves. */
#ifndef VIEW3D_H
#define VIEW3D_H

void v3d_begin(void);              /* screen pasa al buffer de trabajo (con una copia de lo que hay en pantalla) */
void v3d_end(void);                /* v3d_present y screen vuelve a la pantalla */
int  v3d_on(void);
void v3d_present(void);            /* pinta la cola sobre el buffer y lo copia a la pantalla (sin v3d_begin: solo vacia la cola) */
void v3d_discard(void);            /* vacia la cola sin pintarla */
void v3d_sync(void);               /* buffer = pantalla (tras dibujar algo directamente en la pantalla) */
void v3d_suspend(void);            /* screen vuelve a la pantalla (que conserva el ultimo fotograma, con las naves); el buffer se queda */
void v3d_resume(void);             /* tras v3d_suspend: screen vuelve al buffer tal como estaba (lo dibujado en pantalla entre medias se pierde
                                      en el siguiente v3d_present) */

/* cola del fotograma; posiciones en unidades de Elite (vista: x derecha, y arriba, z adelante), rot = matriz objeto -> vista en 2.14 */
void v3d_ship(const unsigned char *model, const short *rot, long x, long y, long z);
void v3d_line(int x1, int y1, int x2, int y2, int col);    /* coordenadas de la vista (0..255, 0..clip_h - 1) */
void v3d_dot(int x, int y, int col);                       /* punto de 2 x 2 */

/* Capa final, encima de las naves (orden: naves, lineas y puntos de la cola; cunas; v3d_sight_hook). Se pinta en el buffer de trabajo
   justo antes de copiarlo a la pantalla y se quita justo despues, asi que no forma parte de lo que el juego dibuja en XOR. */
void v3d_wedge(int ax, int ay, int bx0, int bx1, int by, int col);   /* triangulo solido: vertice (ax, ay), base bx0..bx1 en la fila by
                                                                         (los rayos del laser); solo este fotograma */
extern int (*v3d_sight_hook)(int draw, int *box);   /* la mira. draw = 0: devuelve 0 si no hay nada y si no, en box, la caja (x0, y0,
                                                       x1, y1) que puede tocar; draw = 1: la dibuja (solida). view3d guarda la caja
                                                       antes y la devuelve tras la copia */
#endif
