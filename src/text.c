#include "text.h"
#include "qltext.h"
#include "qltext_fonts.h"

/* Texto del juego sobre qltext (submodulo QL_GamesAPI/qltext). Se conserva la API txt_* (32 x 32 celdas de 8 x 8 puntos del juego) y
   su comportamiento de cursor (ajuste a la fila de abajo, recorte con txt_nowrap, \n \r \b, '?' para lo que no es ASCII 32..127):
   el cursor lo lleva este modulo y qltext solo dibuja tramos de caracteres que caben en la fila (qt_puts_n).

   Modo 8: fuente qtf_elite8 (la misma de src/font.h, FIXED8), que va por la ruta rapida de celdas de qltext (qt_cells8; con QT_ASM en
   ensamblador). Modo 4: cada punto del juego son 2 puntos fisicos, asi que se usa una copia de qtf_elite8 con cada fila al doble de
   ancho (16 puntos, avance 16), creada en txt_init; va por la ruta general de qltext (en C: qt_rows4_a aun no esta verificado).
   Colores: en modo 8 los mismos; en modo 4 el juego (gfx_ccode) deja negro, rojo y verde y pasa todo lo demas a blanco, y qltext
   pasaria el azul a negro: se traduce antes con m4col. */

#define F8_BYTES 2132                       /* tamano de qtf_elite8 (include/qltext_fonts.h) */

static qt_font f8, f16;
static qt_ctx ctx;
static long font16l[(F8_BYTES + 3) / 4];     /* qtf_elite8 al doble de ancho (modo 4); long: los registros en direccion par */
#define font16 ((u8 *)font16l)
static const u8 m4col[8] = { C_BLACK, C_WHITE, C_RED, C_WHITE, C_GREEN, C_WHITE, C_WHITE, C_WHITE };

static u8 ink = C_WHITE;
static int paper = C_BLACK;
static int cx = 0, cy = 0;
static int nowrap = 0;          /* 1: el texto que se sale por la derecha se pierde en vez de seguir en la fila de abajo */
static int clipped = 0;         /* ya se llego a la ultima columna con nowrap: se ignora lo que siga (hasta el siguiente txt_at) */
static int cellw = 8;           /* ancho de una celda en puntos fisicos: 8 (modo 8) o 16 (modo 4) */

/* 8 bits (el de la izquierda arriba) -> 16 bits con cada punto repetido */
static unsigned dbl8(unsigned b)
{
    unsigned r = 0;
    int k;
    for (k = 7; k >= 0; k--) r = (r << 2) | (((b >> k) & 1) ? 3U : 0U);
    return r;
}

/* qtf_elite8: cabecera de 16 bytes, 96 desplazamientos y registros [avance, xoff, ancho, 0, 8 filas de 2 bytes] con la fila en el byte
   alto. La copia lleva avance y ancho 16, las filas dobladas y sin la marca FIXED8 (que exige avance 8) */
static void make_font16(void)
{
    int i, r, off;
    u8 *g;
    unsigned v;
    for (i = 0; i < F8_BYTES; i++) font16[i] = qtf_elite8[i];
    font16[4] = (u8)((font16[4] & ~QT_FF_FIXED8) | QT_FF_MODE4);
    for (i = 0; i < 96; i++) {
        off = (font16[16 + 2 * i] << 8) | font16[17 + 2 * i];
        if (!off) continue;
        g = font16 + off;
        g[0] = 16;
        if (g[2]) g[2] = 16;
        for (r = 0; r < 8; r++) {
            v = dbl8(g[4 + 2 * r]);
            g[4 + 2 * r] = (u8)(v >> 8);
            g[5 + 2 * r] = (u8)v;
        }
    }
}

static void set_colors(void)
{
    int i = ink, p = paper;
    if (gfx_m4) { i = m4col[i & 7]; if (p >= 0) p = m4col[p & 7]; }
    qt_set_colors(&ctx, i, p < 0 ? QT_TRANSPARENT : p);
}

/* al cambiar de modo (gfx_mode_hook) se abre otra vez la pantalla con el modo y la fuente que tocan */
static void reopen(void)
{
    qt_open(&ctx, screen, gfx_m4 ? QT_MODE4 : QT_MODE8);
    qt_set_font(&ctx, gfx_m4 ? &f16 : &f8);
    cellw = gfx_m4 ? 16 : 8;
#ifdef QT_ASM
    qt_use_asm = gfx_m4 ? 0 : 1;            /* modo 8: celdas en ensamblador (verificado en el sQLux); modo 4: la referencia en C */
#endif
    set_colors();
}

void txt_init(void)
{
    make_font16();
    qt_font_init(&f8, qtf_elite8);
    qt_font_init(&f16, font16);
    ink = C_WHITE; paper = C_BLACK; cx = cy = 0;
    reopen();
    gfx_mode_hook = reopen;
}

/* n caracteres imprimibles en la posicion del cursor (caben en la fila) */
static void draw_run(const char *s, int n)
{
    ctx.scr = screen;
    qt_puts_n(&ctx, cx * cellw, cy * 8, s, n);
}

void txt_color(u8 i, int p) { ink = (u8)(i & 7); paper = (p < 0) ? TXT_TRANSPARENT : (p & 7); set_colors(); }

void txt_at(int col, int row)
{
    clipped = 0;
    cx = col < 0 ? 0 : (col >= TXT_COLS ? TXT_COLS - 1 : col);
    cy = row < 0 ? 0 : (row >= TXT_ROWS ? TXT_ROWS - 1 : row);
}

int txt_col(void) { return cx; }
int txt_row(void) { return cy; }

static void advance(void)                         /* tras dibujar una celda: siguiente columna, con ajuste de linea o recorte */
{
    if (++cx >= TXT_COLS) {
        if (nowrap) { cx = TXT_COLS - 1; clipped = 1; }
        else { cx = 0; if (cy < TXT_ROWS - 1) cy++; }
    }
}

void txt_putc(int ch)
{
    char c;
    if (ch == '\n') { cx = 0; if (cy < TXT_ROWS - 1) cy++; return; }
    if (ch == '\r') { cx = 0; return; }
    if (ch == '\b') { if (cx > 0) cx--; return; }
    if (clipped) return;
    c = (char)((ch >= 32 && ch <= 127) ? ch : '?');
    draw_run(&c, 1);
    advance();
}

void txt_nowrap(int on) { nowrap = on ? 1 : 0; clipped = 0; }

/* las tiras de caracteres imprimibles que caben en la fila se dibujan de una vez; el resto (control, fuera de rango, texto recortado)
   va caracter a caracter por txt_putc */
void txt_puts(const char *s)
{
    int n;
    while (*s) {
        if (!clipped && (u8)*s >= 32 && (u8)*s <= 127) {
            for (n = 0; n < TXT_COLS - cx && (u8)s[n] >= 32 && (u8)s[n] <= 127; n++) { }
            draw_run(s, n);
            s += n; cx += n;
            if (cx >= TXT_COLS) { cx--; advance(); }      /* ultima columna dibujada: el mismo ajuste/recorte que un caracter suelto */
        } else
            txt_putc((u8)*s++);
    }
}

void txt_print_at(int col, int row, const char *s) { txt_at(col, row); txt_puts(s); }

void txt_clear_rows(int row0, int nrows, u8 color)
{
    if (row0 < 0) { nrows += row0; row0 = 0; }
    if (row0 + nrows > TXT_ROWS) nrows = TXT_ROWS - row0;
    if (nrows <= 0) return;
    gfx_fill_lines(row0 * 8, nrows * 8, color);          /* relleno rapido de lineas completas */
}
