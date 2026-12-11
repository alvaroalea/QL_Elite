/* Backend de pruebas: la matriz se simula escribiendo en host_matrix[]. Por defecto los caracteres salen de los flancos de la matriz;
   con key_os_queue = 1 salen de host_chars[] (simula la cola de la consola de QDOS, como en el QL). */
#include "keys.h"
u8 host_matrix[8];
int host_reads;
int key_os_queue = 0;
int host_chars[16];
int host_nchars;
int ql_read_row(int row) { host_reads++; return host_matrix[row & 7]; }
int ql_read_char(void)
{
    int c, i;
    if (host_nchars <= 0) return -1;
    c = host_chars[0];
    for (i = 1; i < host_nchars; i++) host_chars[i - 1] = host_chars[i];
    host_nchars--;
    return c;
}
