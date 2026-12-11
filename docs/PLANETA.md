# Dibujo del planeta en la vista nativa (contorno, meridianos y cráter)

Estado a 2026-12-11. Medido con el perfilador de sQLux (68008 a 7,5 MHz) y marcas `PROF_MARK` alrededor de `circle_update` (`make elite PROF_MARKS=1`; ver `docs/OPTIMIZAR.md`). Un fotograma de televisión (50 Hz) son **150.000 ciclos**; el del juego, con el tope de 10 FPS, 750.000.

## 1. Qué se dibuja

En la vista nativa (256 × 160), el planeta es una elipse (semiejes `rx = K`, `ry = 1,2 K`, por el aspecto del monitor) con dos meridianos (tipo 128, semielipses de la cara visible) o un cráter (tipo 130, elipse desplazada). Todo en XOR: cada fotograma se borra lo viejo y se dibuja lo nuevo; lo que no cambia no se toca.

## 2. Dónde se iba el tiempo (antes)

Volando recto hacia un planeta grande (rx ≈ 120), **~1.170.000 ciclos por redibujado (156 ms, ~8 fotogramas de TV)**; con el planeta en pantalla el juego iba a ~3,8 FPS:

- **~60 % en C de las poligonales** (`planet_arcs_prepare`, `arc_poly`, `arc_commit`, recorte, `atan`): no por dibujar, sino porque **c68 hace con llamadas a la biblioteca** (`.Xlmul`, `.Xldiv`) cada `long * long` y cada `long / 4096` (ni siquiera cambia la división por una potencia de 2 por un desplazamiento), y había 4 productos y 2 divisiones por punto, más las del recorte y la preparación.
- ~14 % en las líneas (`ql_line` y la llamada extra por segmento para quitar el punto final).
- El contorno, ya en ensamblador por filas (`ql_ellrows`), < 1 % **con el planeta quieto**; pero **~2.500 ciclos por fila cuando el planeta se mueve** (unos 4 tramos por fila, con su recorte: ~350 ciclos por cada punto que cambia) y **~700.000 ciclos cada vez que cambiaba el radio** (`gfx_ell_spans`, el punto medio en C con `long`).

## 3. Qué se ha hecho

1. **`src/arcs.c` + `src/ql_arcs.asm` (`ASM_ARCS`, por defecto):** el cálculo de los puntos, la comparación con el fotograma anterior, el recorte (Cohen-Sutherland con `muls`/`divs`) y el dibujo, en ensamblador. El C es la referencia exacta (`make test_arcsasm`: 300 secuencias de fotogramas con giros, movimientos, cambios de radio y de color, borrados, recorte y modo 4, estado y pantalla byte a byte; probado con unas 35 mutaciones; las no detectadas eran equivalentes).
2. **Línea propia en modo 8 (`aline`):** argumentos en registros, máscara de color calculada una vez por fotograma, el punto final de cada segmento se excluye en el propio bucle (antes, otra llamada a `ql_line` de un punto). Dibuja de un extremo al otro sin reordenarlos; borrar repite la misma llamada. En modo 4 se sigue usando `ql_line4`.
3. **El contorno pasa a ser una poligonal** (32 lados con rx ≥ 64, 16 con rx ≥ 16, 8 si no) con la misma maquinaria: con 32 lados el error frente a la elipse es ≤ 0,6 puntos con rx = 120 (1,2 con rx = 255). Una línea cuesta ~100 ciclos por punto frente a los ~350 del cambio fila a fila, y desaparece el pico de la tabla de tramos. `gfx_ell_update`/`ql_ellrows` y `gfx_ell_spans` ya no los usa el planeta (los siguen probando `test_ellrows*`).
4. Camino rápido por segmento (los dos extremos dentro de la vista: sin recorte) y carga de los cuatro valores de un segmento con un solo `movem.w`.

## 4. Medidas (ciclos por redibujado, rx ≈ 120, dos meridianos)

| Caso | C (antes) | Ensamblador + contorno por filas | Ensamblador + contorno poligonal |
|---|---|---|---|
| Recto hacia el planeta | ~1.170.000 (picos al cambiar el radio) | ~318.000 de media, picos de ~1.000.000 | **~338.000 de media, máximo ~530.000** |
| Cabeceo (el planeta se desplaza) | > 1.500.000 | 550.000–790.000 | **410.000–540.000** |
| Planeta quieto en pantalla | — | ~60.000 | ~110.000 (solo cálculo) |

FPS mirando al planeta: de ~3,8 a 7,4–10 (el tope).

## 5. El límite: por qué no cabe en un fotograma de 50 Hz

Un planeta grande que se mueve obliga a borrar y dibujar del orden de **3.000 puntos** (contorno ~830 y meridianos ~700, dos veces). En el 68008 (bus de 8 bits: cada palabra de instrucción son 8 ciclos), un punto de línea en XOR cuesta ~70–100 ciclos (el `eor.w` a memoria más el paso de Bresenham), así que **solo los puntos son ~210.000–300.000 ciclos**, por encima de los 150.000 de un fotograma de televisión, antes de contar el cálculo (~110.000) y el coste por segmento. Con planetas pequeños o medianos sí cabe.

Para acercarse más habría que dibujar menos puntos por fotograma. Opciones (no hechas: cambian el aspecto o el comportamiento):

| Opción | Ahorro aproximado | Coste visual |
|---|---|---|
| Meridianos de 8 segmentos (paso 4) en vez de 16 | ~30.000 (cálculo y coste por segmento; los puntos son los mismos) | poligonales visibles en planetas grandes (2–4 puntos de error) |
| No redibujar un segmento si sus extremos se han movido ≤ 1 punto | casi todo al volar recto | el dibujo va hasta 1 punto por detrás |
| Agrupar en una palabra los puntos de las líneas horizontales | ~20–30 % de los puntos | ninguno |
| Tabla de senos de 64 palabras con signo y cálculo de puntos más corto | ~30.000–50.000 del cálculo | ninguno |
| Sin meridianos cuando el planeta es muy grande | ~40 % | menos detalle de cerca |

## 6. Pruebas

- `make test_arcsasm`: `ql_arcs.asm` (con `ql_line.asm`) en `tools/m68k_mini.py` contra `arcs.c` (`tests/arcs_dump`), estado y pantalla byte a byte. Al intérprete se le han añadido `divs` y `movem` desde memoria.
- `make test_arcs`, `test_nativeview`, `test_space`, `test_game`: comportamiento del planeta (dibujar y borrar deja la pantalla vacía, quieto no cambia, moverse no deja restos).
- `make c68_check` no se ha podido ejecutar aquí (falta c68 y qemu-m68k); `arcs.c` está en las listas de `run.sh`.
