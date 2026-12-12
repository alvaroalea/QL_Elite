# Optimización del vuelo (análisis y mediciones)

Estado a 2026-10-25. Pendiente de continuar. El análisis inicial se hizo leyendo el código; las mediciones son del usuario en el QL real con la compilación DEBUG (`make elite`).

## 1. Qué hace un fotograma de vuelo (`flight_loop`, `flight.c`)

1. `in_poll`: 4 lecturas `KEYROW` por IPC (`MT.IPCOM`), un `IO.FBYTE` (`plat_flush_input`) y espera al siguiente cuadro de 50 Hz (`plat_present`).
2. `ctl_read`, `space_controls`, `laser_fire`.
3. `space_step` → `ships_step`: por cada ranura `TACTICS`/`MVEIT`, `combat_collide`, `HITCH` (`combat_hit`), `ship_ll9` (proyección y líneas, ensamblador), radar (`space_scan`); luego `energy_tick`, `ships_part14`, `damage_checks`.
4. `bomb_frame`, `ecm_frame`, `laser_frame_end`, `stars_update` (12 partículas, `DV42`/`MLU1/2` transcritos), mensajes y ayuda.
5. `dash_update` (incremental) y `compas` (vector unitario con `sm_sps1/3`), `chart_sight_update` (mira; con la estación cerca, guía de atraque con `roll_sample`/`dock_guide`: tres productos 8×8).

El tope de 10 FPS (`FRAME_TICKS = 5`) solo actúa si el fotograma dura menos de 100 ms; en el QL real no influye.

## 2. Mediciones (SHIFT-F muestra FPS, SHIFT-D cicla lo que se salta)

`SHIFT-D` (8 estados): bit 0 = matemáticas de `LL9` (`ship_ll9`), bit 1 = dibujo de líneas de las naves (`default_loin`), bit 2 = pintado de las estrellas (se calculan pero no se pintan; `stars_dbg_nodraw`). Resolución de las cifras: 0,1 FPS en ventanas de 1 s; diferencias de menos de ~10 ms son ruido.

| Modo | Planeta FPS (ms) | Estación FPS (ms) |
|---|---|---|
| NONE | 2,7 (370) | 5,0 (200) |
| MATHS | 7,5 (133) | 5,8 (172) |
| DRAWING | 2,7 (370) | 6,1 (164) |
| MATHS+DRAWING | 7,4 (135) | 7,5 (133) |
| STARS | 2,8 (357) | 5,1 (196) |
| STARS+MATHS | 8,0 (125) | 5,8 (172) |
| STARS+DRAWING | 2,8 (357) | 5,8 (172) |
| ALL | 8,1 (123) | 6,6 (152) |

Anomalías (ruido o escena cambiante): en la estación `ALL` (6,6) sale peor que `MATHS+DRAWING` (7,5) y `STARS+DRAWING` peor que `DRAWING`.

## 3. Conclusiones

- **Mirando al planeta, el planeta cuesta ~235 ms de 370 (64 %).** `SKIP: MATHS` salta `ship_ll9` para todos los objetos, planeta incluido (en `ships.c` solo se repintan las naves, no los tipos con bit 7); `SKIP: DRAWING` no lo afecta porque el planeta se dibuja con elipses, no con `default_loin`. El coste está en el cálculo del planeta y en la elipse (`sun.c`, `ql_ellrows.asm`); los interruptores actuales no separan cálculo y elipse.
- **Las estrellas cuestan 4–13 ms (2–4 %)**: no merecen optimizarse (descartado).
- **Estación:** matemáticas de `LL9` ~28 ms, líneas de las naves ~36 ms, juntas ~67 ms. El `LL9` en ensamblador ya hecho no es el problema.
- **Suelo de ~125–150 ms (7–8 FPS) con todo saltado.** No es dibujo: con `SKIP: ALL` siguen ejecutándose `mveit`/`TACTICS` de cada objeto, `combat_collide`, `HITCH`, el radar, `energy_tick`, `damage_checks`, láser/ECM/bomba, `stars_update`, `dash_update`, `compas`, `chart_sight_update`, el teclado por IPC y el sonido. Prueba: con `ALL` mirando a la estación la mira pasaba de azul a verde, porque la guía de atraque (entonces `station_aligned`) lee `nosev`/`roofv` de la ranura 1 y `dash_comz`, que `mveit` y `compas` siguen actualizando. Sin reducir este suelo no se pasa de ~8 FPS aunque el dibujo fuera gratis (y ya está por encima del tope de 10 FPS).
- Con la escena de la estación el suelo es unos 30 ms mayor que mirando al planeta (más lógica de la estación y su entorno).

## 4. Candidatos y siguientes pasos

| # | Acción | Efecto esperado | Coste |
|---|---|---|---|
| 0 | **Ampliar `SHIFT-D`** con: (a) planeta/sol: saltar solo el cálculo o solo la elipse/relleno; (b) saltar `mveit`/`TACTICS`/colisiones/`HITCH` sin tocar el dibujo (cuidado: el mundo congelado no debe romper el XOR); (c) saltar `dash_update`/`compas`/mira; (d) teclado por IPC. | Reparte el suelo de ~125 ms y el coste del planeta | Bajo |
| 1 | **Planeta y sol:** pasar a ensamblador lo que siga en C de `sun.c` (relleno, `SUN`), o elipses más simples cuando es pequeño. | Alto con el planeta cerca (hasta 370 → ~135 ms) | Medio-alto |
| 2 | **Lógica de simulación** (`MVEIT`, `TACTICS`, `HITCH`, `ships_step`, `load_slot`/`store_slot`): pasar a ensamblador lo que salga en el perfil (verificar contra el 6502 cada rutina convertida); revisar el código de c68 `-O` (acarreos globales `em_carry`, funciones por byte). | Medio-alto sobre el suelo | Alto |
| 3 | **No repintar lo que no cambia:** reutilizar el montón de líneas de naves lejanas o quietas y borrar/pintar solo la diferencia (como `gfx_ell_update`). Respetar la regla del XOR. | Medio con varias naves | Medio |
| 4 | **Teclado:** menos filas por fotograma o `KEYROW` cada 2 fotogramas (ver `docs/PENDIENTES.md`, fila 22, prioridad A). | Pequeño pero constante | Bajo |
| 5 | **Modo 4:** comparar FPS con y sin él (las líneas largas llevan el doble de píxeles físicos). | Por medir | Bajo |
| 6 | **Opcional visual:** menos polvo (`NOST`) o no dibujar naves lejanas. | Medio | Bajo |
| — | Estrellas | 4–13 ms: descartado | — |

Mantener la fidelidad con el 6502: lo que se pase a ensamblador debe reproducir los mismos acarreos y estados (ver `CLAUDE.md`, sección 2.1).

## 5. Cambios aplicados

- **2026-12-10, `ql_line.asm` (modos 8 y 4):** idea tomada de `ref/eliteql-src/line.s` (EliteQL, reescritura en ensamblador de la versión de Electron). Cada punto es ahora un solo `eor.w` de la palabra con la máscara del punto ya coloreada (modo 8: `color & $C0C0` desplazada 2 bits por punto; modo 4: `color & $8080`, 1 bit), en lugar de dos `move.b`/`and.b`/`eor.b` (uno por byte). Un contador `d6` marca el paso a la palabra siguiente (la máscara coloreada no sirve para detectarlo con el acarreo). Con color 0 no se dibuja nada (el XOR no cambiaba nada). Además solo se guardan `d2-d7` (no se usan `a2-a6`). Estimado: ~25–30 % menos en el bucle de cada punto y ~150 ciclos menos por llamada; pendiente de medir en el QL. Mismos bytes en pantalla: `make test_lineasm test_mode4asm`.
- **2026-12-11, polvo estelar propio:** el polvo es solo estético, así que se sustituye la transcripción del 6502 (byte a byte con acarreos, `DV42`/`MLU`/`MULTS`, `DORND` del juego) por un algoritmo propio equivalente a la vista (`docs/ESTRELLAS.md`), en C (`stars.c`) y en ensamblador (`ql_dust.asm`, `ASM_DUST`). La transcripción sigue en `stars6502.c` para `test_stars`. Pendiente de medir en el QL (antes costaba 4–13 ms por fotograma). Efecto secundario: el polvo ya no consume `RAND`, así que la secuencia aleatoria del juego ya no depende de él.
- **2026-12-11, simulación de las naves propia (`docs/SIMULACION.md`):** el perfil de sQLux (perfilador de ciclos del 68008) mostró que MVEIT y su aritmética eran casi la mitad del fotograma sin nada que dibujar (`move.c` 25 %, `emath.c` 20 %, copias de INWK 5,6 %, TIDY ~4 %; TACTICS 0,05 % y HITCH < 0,6 %). MVEIT, MV40/MV45, MVS4, MVS5 y TIDY pasan a una versión propia descrita por lo que hacen (`sim.c`, `SIM_NATIVE`) y en ensamblador (`ql_sim.asm`, `ASM_SIM`); HITCH queda en C (`sim_hitch`, idéntico); TACTICS sigue con la transcripción (lógica de juego, umbrales ajustados al TAS2 del original). La brújula usa un TAS2 exacto. Además: **c68 con `int` de 32 bits hace `(unsigned)a * b` con una llamada a `.Xulmul`** (y `(long)a * b` con `.Xlmul`); `EM_MUL8` (operandos `unsigned short`) da un `mulu`: aplicado en `emath.c` y `state_slot`; copias de INWK con `memcpy`. Medido en sQLux (lanzarse y vista trasera, 10 s): de 6,1→8,1 FPS a 7,4→10,0 FPS (el tope); simulación de ~33 % a ~13 % del tiempo. Con el planeta delante, de ~2,7 a 3,3–3,7 FPS.
- **2026-12-11, planeta (`docs/PLANETA.md`):** con el planeta delante, ~60 % del tiempo eran los meridianos en C (`.Xlmul`/`.Xldiv` en cada punto); el contorno por filas costaba ~2.500 ciclos por fila al moverse y ~700.000 al cambiar el radio. Ahora contorno, meridianos y cráter son poligonales en ensamblador (`ql_arcs.asm`, `ASM_ARCS`) con una línea propia de modo 8. Por redibujado (rx ≈ 120): de ~1.170.000 ciclos a ~338.000 recto y 410.000–540.000 moviéndose; de ~3,8 a 7,4–10 FPS. No cabe en un fotograma de 50 Hz (150.000 ciclos) con planetas grandes: solo los ~3.000 puntos que hay que borrar y dibujar son ~250.000 (opciones en `docs/PLANETA.md`, §5).
- **2026-12-12, copia del buffer de trabajo en ensamblador (`src/ql_copy.asm`, `ASM_COPY`):** `gfx_copy` (los 32 KB del buffer a la pantalla en cada fotograma, más las filas de las naves que se guardan y se devuelven) pasa de C a ensamblador: bloques de 48 bytes con `movem.l (a0)+,d1-d7/a2-a6` / `movem.l ...,(a1)`, luego palabras largas y bytes. En el 68008 cada palabra larga son 8 accesos de bus en los dos casos, pero `movem` no gasta bytes de instrucción por palabra (el bucle de C, `move.l d(a0),d(a1)`, leía 6 bytes de código por cada 4 de datos): estimado ~1,5× más rápido, **sin medir en el QL**. Prueba: `make test_copyasm` (tamaños y alineaciones variadas, nada escrito fuera, registros conservados; falla al mutar el ensamblador).
- **Doble pantalla de Minerva (arrancar con F3/F4): no se usa.** Con ella la segunda pantalla (`$28000`) queda libre (las variables del sistema pasan a `$30000`) y se puede mostrar una u otra con el bit 7 de `MC.STAT` (`$18063`). El juego no la usa, así que arrancar con F3 no cambia nada (y quita 32 KB de RAM). Para aprovecharla habría que: copiar el buffer de trabajo a la pantalla oculta, pintar allí las naves y la capa final y cambiar de pantalla. Se ahorrarían el guardar y devolver las filas de las naves y la capa final (dos copias del tamaño de lo que tapan) y el parpadeo/desgarro, pero **no la copia de 32 KB**: el juego dibuja polvo, planeta, sol, explosiones y panel en XOR sobre un estado que persiste de un fotograma a otro, y con dos pantallas habría que llevar ese estado en las dos (borrar lo de hace dos fotogramas) o redibujarlo todo cada vez: un cambio grande en todo el código transcrito. Solo con Minerva (con la ROM JS no hay segunda pantalla libre).
- **Marcas de perfil:** `make elite PROF_MARKS=1` compila `PROF_MARK(n)` (`platform.h`), que escribe `n` en la dirección 4 de la ROM (un QL real lo ignora); sQLux las devuelve en `profile_dump` (`marks`) con su ciclo. Hay marcas en `circle_update` (1 entrada, 2 tras el cálculo, 3 al terminar).
- **Cómo medir con sQLux (MCP `sqlux`):** compilar con mapa (`qcc ... -ms -o elite`: escribe `elite.MAP` con los símbolos globales; los `static` se atribuyen al símbolo global anterior), montar la imagen como `flp1_` (en `~/src/sQLux-mcp/build`, `floppy.img`), `LRUN flp1_boot`; `profile_start` (con `lib_lo`/`lib_hi` = el tramo de `Xdiv`..`Xmul` del mapa más la base, para cargar `.Xulmul` y compañía a quien las llama), `profile_dump`; la base de carga se obtiene buscando en el ejecutable los bytes de la dirección más caliente (`read_memory`).
- **Siguiente idea (no hecha):** en las líneas de x mayor, acumular en un registro los puntos de la misma palabra y escribirlos con un solo `eor.w` al cambiar de palabra o de fila.
- **Siguientes candidatos (perfil de 2026-12-11):** el dibujo (`ql_line` ~18 %, `ql_clearcells` ~11 %, `ql_ll9` ~15 %) y, con el planeta en pantalla, `sun.c` (más de la mitad del tiempo, y hace sus productos con `.Xulmul`: `EM_MUL8` o `short` ahí es un cambio barato y sin riesgo).
- **Más adelante:** EliteQL genera el polvo (`dust_generated.s`) con un traductor automático 6502 → 68000 (A = `d0`, X = `d1`, Y = `d2`, C = `d3`, variables con `a2`). Exacto por construcción; candidato para bajar el suelo de la simulación (`MVEIT`, `TACTICS`) si se le añade una pasada que elimine los flags que nadie lee. La fuente de EliteQL no tiene licencia: solo como referencia.
