# Polvo estelar (STARS): algoritmo del original y versión propia

El polvo es solo estético. Desde 2026-12-11 el juego usa una versión propia, más sencilla, en C (`src/stars.c`) y en ensamblador (`src/ql_dust.asm`, con `ASM_DUST`, activado por defecto). La transcripción fiel del 6502 sigue en `src/stars6502.c`, verificada con `make test_stars`; solo la enlaza esa prueba.

## 1. Qué hace el original (STARS, STARS1, STARS6, STARS2, nWq, FLIP, PIXEL2)

Cada partícula tiene `x`, `y` (signo-magnitud, en puntos respecto al centro de la vista; `y` hacia arriba) y una distancia `z`, todas con 8 bits de fracción (`SXL`, `SYL`, `SZL`). Por fotograma y partícula: borra el punto viejo en XOR, lo mueve, renace si se sale y lo dibuja (`PIXEL2`: columna `128 + x`, fila `68 − y`, solo si `|y| < 68`; el tamaño depende de `z`).

Notación: `δ` = velocidad (`DELTA`), `α` = alabeo con signo (`ALP1` y su signo, como mucho 31), `β` = cabeceo con signo (`BET1`, como mucho 8).

| Vista | Movimiento | Renace si | Dónde renace |
|---|---|---|---|
| Delante (`STARS1`) | `z −= δ/4`; `x += x·δ/(4z)`, `y += y·δ/(4z)` (perspectiva: se alejan del centro); alabeo `y −= α·x/256`, `x += α·y/256` (giro); cabeceo `y −= β` (y un término de segundo orden en `x`) | `\|x\| ≥ 120`, `\|y\| ≥ 120` o `z < 16` | lejos (`z ≥ 144`), en cualquier punto |
| Detrás (`STARS6`) | lo contrario: `x −= x·δ/(4z)`, `y −= …`, `z += δ/4`; giro al revés; `y += β` | `\|y\| ≥ 110` o `z ≥ 160` | cerca (`z` de 10 a 137), en un borde (`x = ±126` o `y = ±115`) |
| Lados (`STARS2`) | `z` no cambia; `x ∓= 8δ/z` (de lado a lado); cabeceo como giro (`x += β·y/256`, `y −= β·x/256`); alabeo como desplazamiento vertical `y ±= α` (con el signo cambiado en la vista derecha); términos de segundo orden con `α·x·y` | se sale por el lado o `\|y\| ≥ 116` | por el lado contrario (`x = ±115`) o por arriba/abajo (`y = ±110`) |

`nWq` crea una nube nueva al azar (`z ≥ 8`); `FLIP` intercambia `x` e `y` al cambiar de vista y redibuja. El original gasta `DORND` del juego, con lo que el polvo cambia la secuencia aleatoria de todo lo demás.

## 2. Versión propia

Es el mismo modelo sin la aritmética del 6502: enteros de 16/32 bits, sin acarreos ni signo-magnitud, sin los términos de segundo orden y con generador propio.

- **Unidades:** `x`, `y`, `z` en 1/128 de punto (`short`). `dz = δ·32` (`δ/4` por fotograma; `δ` se limita a 63).
- **Generador:** xorshift de 16 bits (7, 9, 8) en `dust_seed`; no toca `RAND`.
- **Delante:** `f = dz·256/z`; `z −= dz`; `x += x·f/256`; `y += y·f/256`; si `|x|` o `|y| ≥ 120` renace; si no, `y −= α·x/256`, `x += α·y/256`, `y −= β·128`; renace si `|x|`, `|y| ≥ 120` o `z < 16` → `x = ±(r|8)`, `y = ±(r|4)`, `z = r|144`.
- **Detrás:** `f` igual; `x −= x·f/256`, `y −= y·f/256`, `z += dz`; `y += α·x/256`, `x −= α·y/256`, `y += β·128`; renace si `|y| ≥ 110`, `|x| ≥ 127` o `z ≥ 160` → `z = (r & 127) + 10` y un borde al azar (`y = ±115` con `x` al azar, o `x = ±126` con `y` al azar).
- **Lados (2 izquierda, 3 derecha):** `m = dz·4096/z` (= 8δ/z puntos); `x −= m` (izquierda) o `x += m` (derecha); `x += β·y/256`; `y −= β·x/256`; `y += α'·128` (`α' = −α` en la derecha); si `|x| + m ≥ 127` → `y` al azar, `x = ±115` (lado contrario), `z = r|8`; si `|y| ≥ 116` → `x` al azar, `y = −110` si `α' ≥ 0` o `+110` si no, `z = r|8`.
- **Para dividir,** `z` es como mínimo 1024 (8 puntos).
- **Dibujo:** columna `128 + x`, fila `cy − y` (`cy` = 68, o 80 en la vista nativa de 160 líneas), solo si la fila está entre 1 y `clip_h − 1`. Mismo tamaño que `gfx_dust`: `z < 80` 2×3, `z < 128` 1×2, si no 1 punto. Se guardan columna, fila y `z` de lo dibujado (`sx`, `sy`, `zz + 1`) para borrar exactamente lo mismo; `zz = 0` = no dibujada (fuera de la vista o `SHIFT-D`).
- En la vista nativa la escala vertical no se corrige (6/5): es estético.

**Límites (que caben en `muls.w`):** como mucho `α = 31`, `β = 8` y `δ = 63`. Los valores que se multiplican están por debajo de 32768. Una partícula viva tiene `|x|, |y| < 16256`. Delante, después de crecer, se comprueba el borde antes de girar; detrás, el factor `|1 − f/256|` es ≤ 1; en los lados, `|x| ≤ 16256 + 8064 + 508`. Las sumas y comparaciones son de 32 bits.

## 3. Ensamblador y pruebas

- `ql_dust(long *blk)`: el bloque lo rellena `dust_params` (ver `DB_*` en `stars.h`). El punto se pinta con un solo `eor.w` de la máscara blanca (`$80C0` en modo 8, `$C0C0` en modo 4), sin llamadas a C.
- `make test_starsnew`: comportamiento (dirección en cada vista, XOR coherente, nada fuera de la vista, `FLIP` dos veces, `NOSTM = 2`).
- `make test_dustasm`: `ql_dust.asm` en `tools/m68k_mini.py` contra `dust_step_c`, byte a byte (partículas, semilla y pantalla), 300 casos × 4 pasos encadenados. Probado con mutaciones.
- Sonda c68: `tests/c68/probe_stars.c`.
