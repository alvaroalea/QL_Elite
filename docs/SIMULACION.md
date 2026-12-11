# Simulación de las naves: MVEIT, TIDY, TACTICS y HITCH (descripción funcional y versión propia)

Desde 2026-12-11 el juego mueve las naves con una versión propia, descrita por lo que hace y no transcrita del 6502: en C (`src/sim.c`) y en ensamblador (`src/ql_sim.asm`). Se activa con `SIM_NATIVE` (y el ensamblador con `ASM_SIM`); ambos van por defecto en `make elite` y `make host_game`. Sin `SIM_NATIVE` (`make elite SIM_NATIVE=`) vuelve la transcripción verificada (`move.c`, `ship_math.c`, `combat.c`), que siguen usando todas las pruebas que comparan con el 6502.

## 1. Por qué

Perfil con el perfilador de ciclos de sQLux (2026-12-11, 68008 a 7,5 MHz, compilación `DEBUG`; las rutinas de biblioteca cargadas a quien las llama). Vista trasera recién lanzado, sin nada en pantalla salvo el polvo (solo se simulan planeta, sol y estación):

| Módulo | % del tiempo |
|---|---|
| `move.c` (MVEIT, MV40, MV45, MVS4, MVS5, MVT1, MVT6 y `mltu2`) | 25,0 |
| `emath.c` (casi todo llamado desde MVEIT: `ADD`, `MULT1`, `MAD`, `LL5`, `TIS2`) | 20,1 |
| `get_slot`/`put_slot`/`state_slot` (copia de INWK, en `ships.c`/`state.c`) | 5,6 |
| TIDY (`sm_tidy` y su `NORM`) | ~4 |
| TACTICS | 0,05 |
| HITCH (y `combat_collide`) | < 0,6 |

Es decir, casi la mitad del fotograma se iba en mover tres objetos. Causas:

- La transcripción trabaja byte a byte con acarreos (`MLTU2` con 16 vueltas de `ROR`, `ADD` con signo-magnitud…), por variables globales de un byte.
- **c68 con `int` de 32 bits** convierte cada `(unsigned)a * b` en una llamada a `.Xulmul` (multiplicación de 32 bits por la pila) y cada `(long)n * NI` en `.Xlmul`. Con los operandos en `unsigned short` emite un `mulu` directo (`EM_MUL8` en `emath.h`, ver §6).
- Las copias de INWK eran bucles con índice `int` y `state_slot` multiplicaba con `long`.

TACTICS y HITCH no son cuellos de botella (ver §3.3 y §3.4).

## 2. Formatos (los mismos del original)

- **Posición** (`INWK+0..8`): por eje, 3 bytes en signo-magnitud: `lo`, `hi` y `signo` (bit 7 = signo; bits 0-6 = bits 16-22 de la magnitud). Unidad: la del original.
- **Vectores de orientación** `nosev` (morro, `INWK+9..14`), `roofv` (techo, `15..20`) y `sidev` (lado, `21..26`): por componente, 2 bytes (`lo`, `hi` con el signo en el bit 7). **1,0 = 96 × 256 = 24576** (`SIM_ONE`).
- `INWK+27` velocidad, `+28` aceleración, `+29` contador de alabeo propio, `+30` de cabeceo (bit 7 = sentido, bits 0-6 = cuenta; 127 = sin fin), `+31` estado (bit 5 explotando, bit 7 destruida, bit 4 en el radar, bits 0-2 misiles), `+32` IA (bit 7 = tiene IA).
- Nuestro giro: **α** = `ALPHA` (alabeo, signo-magnitud, |α| ≤ 32 según `space_controls`), **β** = `BETA` (cabeceo, |β| ≤ 8), en 1/256 de radián por fotograma; `DELTA` = nuestra velocidad.

## 3. Descripción funcional del original

### 3.1 MVEIT (por objeto y fotograma; partes 1 a 9)

1. **Cadencias:** si la nave no explota ni está destruida (`INWK+31 & $A0 = 0`): **TIDY** cuando `(MCNT xor ranura) & 15 = 0` (una vez cada 16 fotogramas, repartido entre ranuras); planeta y sol (`TYPE` bit 7) van a **MV40** y terminan; las naves con IA llaman a **TACTICS** cada 8 fotogramas (`(MCNT xor ranura) & 7 = 0`), los misiles en todos.
2. `SCAN`: borra la nave del radar (XOR).
3. **Avance por el morro:** `pos += morro × velocidad × 4 / 65536` (`FMLTU` con logaritmos sobre el byte alto del morro; aproximado).
4. **Velocidad:** `velocidad += aceleración` (8 bits; si pasa a negativa, 0; como mucho la del plano, byte 15); aceleración = 0.
5. **Nuestro alabeo y cabeceo giran la posición** (todo / 256; `MLTU2` de 16 × 8 bits; con las naves solo usa los 16 bits bajos de cada eje):
   `K2 = y − α·x`; `z = z + β·K2`; `y = K2 − β·z`; `x = x + α·y`.
   Es un giro por cizalladuras sucesivas (cada paso usa el valor ya girado), que conserva áreas y no hace crecer los vectores.
6. **MV45:** `z −= DELTA` (nos movemos hacia delante). El sol termina aquí.
7. **MVS4** sobre los tres vectores (solo con el **byte alto** de la componente que multiplica): `Y −= α·X`; `X += α·Y`; `Y −= β·Z`; `Z += β·Y`.
8. **Giros propios:** con el contador de cabeceo ≠ 0 (y < 127, baja 1), **MVS5** a los pares (techo, morro) de los tres ejes; con el de alabeo, a (techo, lado). MVS5 gira 1/16 de radián con un sentido (bit 7):
   `X' = X − X/512 + s·Y/16`; `Y' = Y − Y/512 − s·X/16` (con X e Y de antes).
9. **MV5:** si sigue viva, marca el bit 4 y la dibuja en el radar; si no, quita la marca.

**MV40** (planeta y sol) es el paso 5 con posiciones de 24 bits (`MULT3`) y luego MV45.

### 3.2 TIDY (cada 16 fotogramas)

Corrige la deriva de la matriz de orientación: (1) normaliza el morro (`NORM`: raíz con `LL5`, división con `TIS2`, **solo con los bytes altos**); (2) hace el techo perpendicular al morro **despejando una sola componente** del techo de `morro · techo = 0` (la x si |morro_x| ≥ 32/96, si no la y si |morro_y| ≥ 32/96, si no la z), y lo normaliza; (3) `lado = techo × morro` (`TIS1`); (4) pone a 0 los bytes bajos de los vectores (salvo el de `sidev_z`, por el límite del bucle `TIL1`).

### 3.3 TACTICS (IA; cada 8 fotogramas por nave con IA; misiles en todos)

Lógica de juego más que cálculo; el flujo (partes 1 a 7 y la cola TA151/TA15 en `dockit.c`):

- **Misil** (TA18): si suena un ECM, estalla. Si persigue a otra nave: `K3 = misil − blanco`; si está a menos de 256 en los tres ejes, destruye el blanco (salvo que ya explote; la estación no se destruye) y estalla; si no, con 1/16 de probabilidad el blanco usa su ECM. Si nos persigue a nosotros y estamos a menos de 256, nos da (`OOPS` 250). En otro caso, gira hacia el blanco.
- **Estación:** si está enfadada, lanza policías (≤ 4) con probabilidad 16/256; si no, lanzaderas o transportes con 3/256. **Roca ermitaño:** suelta una nave con 56/256.
- **Resto:** recarga 1 de energía; el Thargon sin nave nodriza se para; los comerciantes casi nunca hacen nada; los cazarrecompensas se enfadan si `FIST ≥ 40`; los no hostiles van a atracar o al planeta; los piratas cerca de la estación se calman.
- **Ataque** (TA19..TA4): `XX15` = vector unitario hacia nosotros (**TAS2**), `CNT = XX15 · morro` (**TAS3**, byte alto con signo). Anaconda: puede soltar un Worm o una Sidewinder. Alabeo al azar (6/256). Con poca energía: misil (al azar, si le quedan y no hay ECM), o la cápsula de escape si la lleva. Láser: si está cerca (`|x|,|y|,|z| < 8192`) y `CNT ≥ 160` (nos apunta) y tiene láser, dispara; con `CNT ≥ 163` nos da (`OOPS` con la potencia del láser). Luego, cerca o con poca agresividad, gira hacia nosotros; si no, se aleja.
- **Giro hacia el objetivo** (TA15): el cabeceo sigue el signo de `XX15 · techo` (rápido si pasa de `RAT2`), el alabeo el de `XX15 · lado` (si no está ya girando deprisa); acelera si `CNT ≥ CNT2` (apunta bien), frena si `|CNT| ≥ 18` y no apunta.

Su coste medido es del 0,05 % del fotograma; la aritmética que usa (TAS2, TAS3) se abarata sola con el `mulu` de §6.

### 3.4 HITCH (¿le da nuestro láser?)

Con la nave en los ejes de la vista (tras `PLUT`): le damos si está delante (`z ≥ 0` y `z < 65536`, byte de signo de z = 0), no es planeta ni sol, no explota, `|x| < 256`, `|y| < 256` y `x² + y² ≤` el área del plano (bytes 1 y 2) sin desbordar 16 bits. Ya era una descripción funcional: la versión propia es idéntica en el resultado.

## 4. Versión propia

### 4.1 Aritmética

- Todo con enteros con signo (posiciones de 32 bits, vectores de 16 bits ampliados a 32 durante los cálculos), convertidos desde y hacia signo-magnitud al leer y escribir INWK.
- Productos con **redondeo hacia cero** (como el signo-magnitud del original): `t(v·a/2^n) = signo · (|v|·|a| >> n)`.
- Al guardar, **saturación**: posiciones a ±(2²³ − 1) (el original desborda y cambia el signo) y componentes a ±32767.

### 4.2 Movimiento (`sim_move`, `ql_sim_move`)

1. Nave: `pos += t(morro · velocidad / 16384)` (el morro completo de 16 bits, sin logaritmos).
2. Giro de la posición por cizalladuras, igual que el original pero con el eje completo (24 bits también en las naves): `y −= t(α·x/256)`; `z += t(β·y/256)`; `y −= t(β·z/256)`; `x += t(α·y/256)`.
3. `z −= DELTA`. El sol termina.
4. MVS4 con la **componente completa** (no solo el byte alto): `Y −= t(α·X/256)`; `X += t(α·Y/256)`; `Y −= t(β·Z/256)`; `Z += t(β·Y/256)`.
5. Contadores y MVS5 como el original: `X' = X − t(X/512) + s·t(Y/16)`; `Y' = Y − t(Y/512) − s·t(X/16)`.
6. Cadencias de TIDY y TACTICS, radar, velocidad y MV5: idénticos (`sim_mveit`).

### 4.3 TIDY (`sim_tidy`, `ql_sim_tidy`)

`morro = norm(morro)`; `techo = norm(techo)`; **Gram-Schmidt:** `techo −= t(t(morro·techo / 24576) · morro / 24576)`; `techo = norm(techo)`; `lado = t(techo × morro / 24576)`. **Se conservan los bytes bajos** (16 bits de precisión en vez de 8). `norm(v) = v · 24576 / |v|` con `|v|` = raíz entera de la suma de cuadrados (32 bits, sin signo); si `|v| < 1024` (vector degenerado) no cambia.

### 4.4 HITCH (`sim_hitch`)

La descripción de §3.4, en C (con `EM_MUL8`). No se pasa a ensamblador: son dos productos y unas comparaciones; idéntico al original en 20.000 casos.

### 4.5 TACTICS: se queda la transcripción

- Coste despreciable (0,05 %) y es lógica de juego (probabilidades, umbrales), no cálculo.
- **Sus umbrales están ajustados al TAS2 del original, que se queda corto.** En `TIS2`, el `ASL A` pierde el bit que sale cuando el resto pasa de 127 (el `CMP Q` siguiente pisa el acarreo), y en TAS2 el divisor (la longitud de K3 reducido a 7 bits) llega a ~220, así que las componentes salen menores: en 100.000 direcciones al azar, `|XX15|` (1,0 = 96) va de 48 a 97 con media 90,9; una cuarta parte por debajo de 90. Con un TAS2 exacto, las naves dispararían y acertarían más a menudo (`CNT ≥ 160` / `≥ 163`), y el cono de atraque (`XX15_z ≥ 89`) sería más permisivo. Por eso **TACTICS, DOCKIT y el atraque siguen con el TAS2 del original**.
- El TAS2 propio (`sim_tas2`: K3 escalado a 15 bits, `norm` y redondeo al byte alto) solo se usa en **la brújula** (`sim_sps`, en `compas`), que se calcula en todos los fotogramas y es solo visual: ahora marca la dirección exacta.

## 5. Diferencias con el original (`make test_sim`)

| Prueba | Resultado |
|---|---|
| MVEIT de una nave (3.000 casos) y de un misil (1.000) | posición a ≤ 3 unidades; vectores a ≤ 36/24576 (0,15 %) |
| MV40 de planeta (2.000) y sol (500), posiciones hasta ±4·10⁶ | posición idéntica; vectores a ≤ 35/24576 |
| TIDY (3.000 bases con ruido de ~1,2 %) | ortonormal (error < 0,1 %); a ≤ 8/96 del original, que solo corrige una componente del techo (su resultado queda hasta un 1,4 % fuera de la perpendicular) |
| 6.000 fotogramas girando con TIDY cada 16 | error tras TIDY 13/1000 (original 59/1000); entre dos TIDY, 109/1000 en ambos (deriva propia de MVS5) |
| TAS2 de la brújula (5.000) | unitario ±2; el original se queda hasta 48/96 corto |
| HITCH (20.000) | idéntico |

Con posiciones junto a 2²³ el original desborda (cambia de signo) y la versión propia satura: no pasa en el juego.

## 6. Otros cambios del mismo paso

- **`EM_MUL8(a, b)`** (`emath.h`): producto de dos bytes con `unsigned short` para que c68 emita `mulu`. Aplicado en `em_multu`, `em_mu11`, `em_squa2`, `em_mult1`, `em_mults` (mismos resultados: lo comprueban todas las pruebas de `emath`) y en `state_slot`. **Regla para el código nuevo:** con `int` de 32 bits, `(unsigned)a * b` y `(long)a * b` son llamadas a `.Xulmul`/`.Xlmul`; para productos de 8 o 16 bits, operandos `unsigned short` o `short`.
- `get_slot`/`put_slot` (`ships.c`) y `load_slot`/`store_slot` (`space.c`) con `memcpy`.

## 7. Ensamblador (`src/ql_sim.asm`)

- `ql_sim_move(long kind)`: los 9 componentes de los vectores se convierten de signo-magnitud **una sola vez** a 9 largas en la pila y se guardan al final (recortando a ±32767 donde `sim.c` hace `vec_put`, para ser exacto también cuando satura). Registros: `a5` = INWK, `a3` = α, `a4` = β, `d5`/`d6`/`d7` = x/y/z o X/Y/Z.
- `mulsh8`: si el valor cabe en una palabra con signo, un `muls` y `(p + 255) >> 8` para los negativos (= hacia cero); si no (posiciones grandes), dos `mulu` de las magnitudes (`|v| = H·65536 + L`: `(H·|a|)·256 + (L·|a|)/256`). Velocidad: un `muls` y `>> 14`.
- MVS5 con desplazamientos inmediatos (`asr` tras sumar `2^n − 1` a los negativos).
- `ql_sim_norm`: raíz entera bit a bit (16 vueltas) y `divu`; `ql_sim_tidy`: `muls` y `divu #24576`.
- **Pruebas:** `make test_simasm` (`tools/test_simasm.py`) ejecuta el ensamblador con `tools/m68k_mini.py` (se le han añadido `mulu` y `swap`) contra `sim_move_c`, `sim_tidy_c` y `sim_norm16_c` byte a byte: 1.800 casos al azar y límite (posiciones junto a 2²³, vectores sin normalizar y de longitud junto a 1024, techo casi paralelo al morro, contadores 0/127/255, α y β hasta ±127, productos junto a múltiplos de 16384). Probado con 31 mutaciones: las únicas que no detecta son equivalentes (umbrales de saturación con el mismo valor final; forzar siempre el camino lento de `mulsh8`, que también es exacto) o tocan el recorte de Gram-Schmidt, que es inalcanzable (tras normalizar, `|techo − proyección| ≤ |techo|`; se deja como red de seguridad, igual en C y en ensamblador).
- Sonda c68: `tests/c68/probe_sim.c` (registrada en `tools/c68_check/run.sh`; en el PC funciona). **No se ha podido ejecutar `make c68_check`** aquí (falta c68 compilado y qemu-m68k): pendiente. `sim.c` calcula los signos antes de guardar los bytes (regla del fallo de `-O`).

## 8. Mediciones en sQLux

Misma secuencia en las dos compilaciones (nuevo comandante, lanzar, vista trasera con la estación delante alejándose, 10 s de perfil, `SHIFT-F`):

| | Original | Propia (C + ensamblador) |
|---|---|---|
| FPS al empezar / al terminar los 10 s | 6,1 / 8,1 | 7,4 / 10,0 (el tope) |
| MVEIT y su aritmética + copias de INWK (% del tiempo) | ~33 % (`move` 13,4 + `emath` 14,2 + `ships` 3,3 + `ship_math` 1,8 + `state` 0,7) | ~13 % (`ql_sim` 6,8 + `sim` 2,1 + `emath` 2,7 + `ships` 1,1 + `memcpy` 0,8), con más fotogramas en el mismo tiempo |

Con la escena del planeta delante (lo más caro: `sun.c`), de ~2,7 FPS a 3,3–3,7 FPS. Lo que más pesa ahora es el dibujo: `ql_line` ~18 %, `ql_clearcells` ~11 %, `ql_ll9` ~15 %, y con el planeta en pantalla `sun.c` (que también hace sus productos con `.Xulmul`).

## 9. Volver al original

`make elite SIM_NATIVE=` (o `make elite ASM_SIM=` para la versión propia en C). Las pruebas contra el 6502 (`test_move`, `test_tactics`, `test_laser`, `test_missions`…) se compilan sin `SIM_NATIVE` y siguen comprobando la transcripción.
