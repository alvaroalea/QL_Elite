#include "text.h"
#include "qltext.h"
#include "qltext_fonts.h"

/* Texto del juego sobre qltext (submodulo QL_GamesAPI/qltext). Se conserva la API txt_* (32 x 32 celdas de 8 x 8) y su comportamiento
   de cursor (ajuste a la fila de abajo, recorte con txt_nowrap, \n \r \b, '?' para lo que no es ASCII 32..127): el cursor lo lleva este
   modulo y qltext solo dibuja tramos de caracteres que caben en la fila (qt_puts_n). Fuente qtf_elite8 (la misma de src/font.h, FIXED8),
   que va por la ruta rapida de celdas de qltext (qt_cells8; con QT_ASM en ensamblador). */

static qt_font f8;
static qt_ctx ctx;

static u8 ink = C_WHITE;
static int paper = C_BLACK;
static int cx = 0, cy = 0;
static int nowrap = 0;          /* 1: el texto que se sale por la derecha se pierde en vez de seguir en la fila de abajo */
static int clipped = 0;         /* ya se llego a la ultima columna con nowrap: se ignora lo que siga (hasta el siguiente txt_at) */

void txt_init(void)
{
    qt_font_init(&f8, qtf_elite8);
    qt_open(&ctx, screen, QT_MODE8);
    qt_set_font(&ctx, &f8);
#ifdef QT_ASM
    qt_use_asm = 1;                         /* celdas en ensamblador (verificado en el sQLux) */
#endif
    ink = C_WHITE; paper = C_BLACK; cx = cy = 0;
    qt_set_colors(&ctx, ink, paper);
}

/* n caracteres imprimibles en la posicion del cursor (caben en la fila) */
static void draw_run(const char *s, int n)
{
    ctx.scr = screen;
    qt_puts_n(&ctx, cx * 8, cy * 8, s, n);
}

void txt_color(u8 i, int p)
{
    ink = (u8)(i & 7);
    paper = (p < 0) ? TXT_TRANSPARENT : (p & 7);
    qt_set_colors(&ctx, ink, paper < 0 ? QT_TRANSPARENT : paper);
}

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
