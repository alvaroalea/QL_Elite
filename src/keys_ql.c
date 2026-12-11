/* Backend QL: lee una fila del teclado con el comando IPC 9 y las pulsaciones de la cola de la consola de QDOS.
   Bloque de 8 bytes (formato verificado con ejemplos de la comunidad QL): 9,1,0,0,0,0,<fila>,2 ; respuesta en D1.B */
#include "keys.h"

extern long ql_ipc(char *blk);
extern char *_sys_var;                     /* c68: base de las variables del sistema de QDOS */
#define SV_CAPS 0x88                       /* distinto de 0 con el bloqueo de mayusculas puesto */
static long ipc_blk[2];                    /* long para alinear a direccion par */

int key_os_queue = 1;                      /* las pulsaciones salen de la cola de QDOS, no de los flancos de la matriz */

int ql_read_row(int row)
{
    char *b = (char *)ipc_blk;
    long r;
    b[0] = 9; b[1] = 1; b[2] = 0; b[3] = 0; b[4] = 0; b[5] = 0; b[6] = (char)row; b[7] = 2;
    r = ql_ipc(b);
    return (r < 0) ? 0 : (int)(r & 0xFF);
}

/* Siguiente caracter de la cola de la consola traducido al juego (el mismo que daria la matriz), o -1. ENTER (10) = 13,
   CTRL+Izq ($C2) = 8 (borrar); ALT+tecla (255 y el codigo), cursores, F1..F5 y CTRL+letra se descartan (los cursores se leen
   con KEYROW). Con el bloqueo de mayusculas QDOS da mayuscula aun con SHIFT: las letras pasan a minuscula (asi las teclas
   SHIFT de depuracion no se disparan con CAPS; los editores de nombres ya lo pasan todo a mayusculas). */
int ql_read_char(void)
{
    int c;
    for (;;) {
        c = plat_getc();
        if (c < 0) return -1;
        if (c == 255) { (void)plat_getc(); continue; }
        if (c == 10) return 13;
        if (c == 9 || c == 27) return c;
        if (c == 0xC2) return 8;
        if (c >= 32 && c < 127) {
            if (c >= 'A' && c <= 'Z' && _sys_var && _sys_var[SV_CAPS]) c = c - 'A' + 'a';
            return c;
        }
    }
}
