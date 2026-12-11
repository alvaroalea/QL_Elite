; ql_arcs.asm - meridianos y crater del planeta (as68): exactamente arcs_prep_c y arcs_commit_c (arcs.c); ver docs/PLANETA.md.
;   void ql_arcs_prep(long *blk)    0 tipo, 4 cx, 8 cy, 12 rx, 16 ry, 20 zK+1, 24 &inwk, 28 &em_sne, 32 &arcs_state, 36 &arcs_attab
;   void ql_arcs_commit(long *blk)  0 &arcs_state, 4 color, 8 pantalla
; Estado (palabras, arcs.h): 0 n0, 2 n1, 4 n2, 6 pn0, 8 pn1, 10 pn2, 12 color; pares (x, y): viejas k en 16 + 132 k, nuevas k en
; 412 + 132 k (k = 0, 1 meridianos o crater, 2 contorno). En modo 8 los segmentos se dibujan con aline (abajo: argumentos en registros, mascara de
; color calculada una vez, el punto final se excluye en el propio bucle); en modo 4, con _ql_line (conserva d2-d7 y a1-a6) y otra llamada
; de un punto para quitar el final.
	.globl	_ql_arcs_prep
	.globl	_ql_arcs_commit
	.text

; ---------------------------------------------------------------------------------------------------------- ql_arcs_prep
; a5 = bloque, a4 = INWK, a3 = senos, a2 = estado, a1 = locales (0 ux, 2 uy, 4 wx, 6 wy, 8 cx, 12 cy, 16 paso), d7 = paso
_ql_arcs_prep:
	movem.l	d2-d7/a2-a5,-(sp)
	move.l	44(sp),a5
	move.l	24(a5),a4
	move.l	28(a5),a3
	move.l	32(a5),a2
	clr.w	6(a2)
	clr.w	8(a2)
	lea	-20(sp),sp
	move.l	sp,a1
	move.l	4(a5),8(a1)
	move.l	8(a5),12(a1)
	move.l	12(a5),d0		; contorno: paso 8, 4 (rx >= 16) o 2 (rx >= 64); u = (16 rx, 0), w = (0, 16 ry)
	moveq	#8,d7
	cmp.l	#16,d0
	blt	pr_ostp
	moveq	#4,d7
	cmp.l	#64,d0
	blt	pr_ostp
	moveq	#2,d7
pr_ostp:
	move.w	d7,16(a1)
	lsl.l	#4,d0
	move.w	d0,(a1)
	clr.w	2(a1)
	clr.w	4(a1)
	move.l	16(a5),d0
	lsl.l	#4,d0
	move.w	d0,6(a1)
	moveq	#0,d6
	moveq	#64,d5
	divu	d7,d5
	and.l	#$FFFF,d5
	lea	676(a2),a0
	bsr	poly
	move.w	d0,10(a2)
	tst.l	20(a5)
	bne	pr_out
	move.l	12(a5),d0		; meridianos y crater: paso 8, 4 (rx >= 32) o 2 (rx >= 64)
	moveq	#8,d7
	cmp.l	#32,d0
	blt	pr_stp
	moveq	#4,d7
	cmp.l	#64,d0
	blt	pr_stp
	moveq	#2,d7
pr_stp:
	move.w	d7,16(a1)
	move.l	(a5),d0
	cmp.l	#128,d0
	bne	pr_crater
	move.l	12(a5),d0
	cmp.l	#6,d0
	blt	pr_out
	moveq	#9,d0			; u = morro * radio / 1536
	move.l	12(a5),d1
	move.w	#1536,d2
	bsr	scomp
	move.w	d0,(a1)
	moveq	#11,d0
	move.l	16(a5),d1
	move.w	#1536,d2
	bsr	scomp
	move.w	d0,2(a1)
	moveq	#15,d0			; w = techo * radio / 1536
	move.l	12(a5),d1
	move.w	#1536,d2
	bsr	scomp
	move.w	d0,4(a1)
	moveq	#17,d0
	move.l	16(a5),d1
	move.w	#1536,d2
	bsr	scomp
	move.w	d0,6(a1)
	moveq	#13,d0			; t0 = angulo(morro z, techo z) - 16
	bsr	comp
	move.l	d0,d4
	moveq	#19,d0
	bsr	comp
	move.l	d0,d1
	move.l	d4,d0
	bsr	atan
	sub.w	#16,d0
	and.w	#63,d0
	move.w	d0,d6
	moveq	#32,d5
	divu	d7,d5
	and.l	#$FFFF,d5
	lea	412(a2),a0
	bsr	poly
	move.w	d0,6(a2)
	moveq	#21,d0			; segundo meridiano: w = lado * radio / 1536
	move.l	12(a5),d1
	move.w	#1536,d2
	bsr	scomp
	move.w	d0,4(a1)
	moveq	#23,d0
	move.l	16(a5),d1
	move.w	#1536,d2
	bsr	scomp
	move.w	d0,6(a1)
	moveq	#13,d0
	bsr	comp
	move.l	d0,d4
	moveq	#25,d0
	bsr	comp
	move.l	d0,d1
	move.l	d4,d0
	bsr	atan
	sub.w	#16,d0
	and.w	#63,d0
	move.w	d0,d6
	moveq	#32,d5
	divu	d7,d5
	and.l	#$FFFF,d5
	lea	544(a2),a0
	bsr	poly
	move.w	d0,8(a2)
	bra	pr_out
pr_crater:
	btst	#7,20(a4)		; en la cara oculta
	bne	pr_out
	moveq	#15,d0			; centro desplazado por el techo
	move.l	12(a5),d1
	bsr	scrat
	add.l	d0,8(a1)
	moveq	#17,d0
	move.l	16(a5),d1
	bsr	scrat
	sub.l	d0,12(a1)
	moveq	#9,d0			; u = morro / 2, w = lado / 2
	move.l	12(a5),d1
	move.w	#3072,d2
	bsr	scomp
	move.w	d0,(a1)
	moveq	#11,d0
	move.l	16(a5),d1
	move.w	#3072,d2
	bsr	scomp
	move.w	d0,2(a1)
	moveq	#21,d0
	move.l	12(a5),d1
	move.w	#3072,d2
	bsr	scomp
	move.w	d0,4(a1)
	moveq	#23,d0
	move.l	16(a5),d1
	move.w	#3072,d2
	bsr	scomp
	move.w	d0,6(a1)
	moveq	#0,d6
	moveq	#64,d5
	divu	d7,d5
	and.l	#$FFFF,d5
	lea	412(a2),a0
	bsr	poly
	move.w	d0,6(a2)
pr_out:
	lea	20(sp),sp
pr_end:
	movem.l	(sp)+,d2-d7/a2-a5
	rts

; d0 = componente de INWK en el desplazamiento d0 (lo, hi con signo) con signo; usa d1 y a0
comp:
	lea	0(a4,d0.w),a0
	moveq	#0,d0
	move.b	1(a0),d0
	move.b	d0,d1
	and.b	#127,d0
	lsl.w	#8,d0
	move.b	(a0),d0
	tst.b	d1
	bpl	co_p
	neg.l	d0
co_p:
	rts

; d0 = trunc(componente(d0) * d1 / d2.w); usa d1, d3 y a0
scomp:
	move.l	d1,d3
	bsr	comp
	tst.l	d0
	bpl	sc_p
	neg.l	d0
	mulu	d3,d0
	divu	d2,d0
	and.l	#$FFFF,d0
	neg.l	d0
	rts
sc_p:
	mulu	d3,d0
	divu	d2,d0
	and.l	#$FFFF,d0
	rts

; d0 = trunc(componente(d0) * d1 * 222 / 6291456) = trunc(trunc(|c| d1 222 / 2^21) / 3) con el signo; usa d1, d3, d4 y a0
scrat:
	move.l	d1,d3
	bsr	comp
	moveq	#0,d4
	tst.l	d0
	bpl	sr_p
	neg.l	d0
	moveq	#1,d4
sr_p:
	mulu	d3,d0
	move.l	d0,d1
	swap	d1
	mulu	#222,d1
	swap	d1
	mulu	#222,d0
	add.l	d1,d0
	lsr.l	#8,d0
	lsr.l	#8,d0
	lsr.l	#5,d0
	divu	#3,d0
	and.l	#$FFFF,d0
	tst.b	d4
	beq	sr_e
	neg.l	d0
sr_e:
	rts

; d0 = angulo (1/64 de vuelta) del vector (a = d0, b = d1); tabla en 36(a5); usa d1-d5 y a0
atan:
	move.l	d0,d2
	move.l	d1,d3
	move.l	d2,d4
	bpl	at_1
	neg.l	d4
at_1:
	move.l	d3,d5
	bpl	at_2
	neg.l	d5
at_2:
	move.l	d4,d0
	or.l	d5,d0
	beq	at_0
	move.l	36(a5),a0
	cmp.l	d4,d5
	bhi	at_big
	move.l	d5,d0
	lsl.l	#5,d0
	move.l	d4,d1
	lsr.l	#1,d1
	add.l	d1,d0
	divu	d4,d0
	and.l	#$FFFF,d0
	moveq	#0,d1
	move.b	0(a0,d0.w),d1
	move.l	d1,d0
	bra	at_q
at_big:
	move.l	d4,d0
	lsl.l	#5,d0
	move.l	d5,d1
	lsr.l	#1,d1
	add.l	d1,d0
	divu	d5,d0
	and.l	#$FFFF,d0
	moveq	#0,d1
	move.b	0(a0,d0.w),d1
	moveq	#16,d0
	sub.l	d1,d0
at_q:
	tst.l	d2
	bmi	at_an
	tst.l	d3
	bpl	at_r
	neg.l	d0
	add.l	#64,d0
	and.l	#63,d0
	rts
at_an:
	tst.l	d3
	bmi	at_bn
	neg.l	d0
	add.l	#32,d0
	rts
at_bn:
	add.l	#32,d0
at_r:
	rts
at_0:
	moveq	#0,d0
	rts

; d0 = sin(d0 / 64 vueltas) * 256 (tabla de 32 en a3)
sn:
	and.w	#63,d0
	cmp.w	#32,d0
	bcc	sn_n
	move.b	0(a3,d0.w),d0
	and.l	#$FF,d0
	rts
sn_n:
	move.b	-32(a3,d0.w),d0
	and.l	#$FF,d0
	neg.l	d0
	rts

; poligonal en a0 (pares x, y): d5 + 1 puntos desde el angulo d6, paso 16(a1); x = cx + floor((ux cos + wx sin + 2048) / 4096),
; y = cy - floor((uy cos + wy sin + 2048) / 4096). Devuelve d0 = d5 + 1; usa d0-d4 y d6
poly:
	move.w	d5,d4
pl_loop:
	move.w	d6,d0
	bsr	sn
	move.l	d0,d1
	move.w	d6,d0
	add.w	#16,d0
	bsr	sn
	move.l	d0,d2
	move.w	(a1),d3
	muls	d2,d3
	move.w	4(a1),d0
	muls	d1,d0
	add.l	d0,d3
	add.l	#2048,d3
	asr.l	#8,d3
	asr.l	#4,d3
	add.l	8(a1),d3
	move.w	d3,(a0)+
	move.w	2(a1),d3
	muls	d2,d3
	move.w	6(a1),d0
	muls	d1,d0
	add.l	d0,d3
	add.l	#2048,d3
	asr.l	#8,d3
	asr.l	#4,d3
	move.l	12(a1),d0
	sub.l	d3,d0
	move.w	d0,(a0)+
	add.w	16(a1),d6
	dbra	d4,pl_loop
	move.l	d5,d0
	addq.l	#1,d0
	rts

; ---------------------------------------------------------------------------------------------------------- ql_arcs_commit
; a5 = estado, a4 = color con que se dibuja, a6 = su mascara (modo 8, punto 0 de la palabra), a3 = pantalla
_ql_arcs_commit:
	movem.l	d2-d7/a2-a6,-(sp)
	move.l	48(sp),a0
	move.l	(a0),a5
	move.l	4(a0),d7
	move.l	8(a0),a3
	move.w	(a5),d0
	or.w	2(a5),d0
	or.w	4(a5),d0
	beq	cm_col
	move.w	12(a5),d0
	ext.l	d0
	cmp.l	d7,d0
	beq	cm_col
	move.l	d0,a4			; otro color: se borran con el suyo
	bsr	cmask
	move.l	d0,a6
	moveq	#0,d0
	bsr	perase
	moveq	#1,d0
	bsr	perase
	moveq	#2,d0
	bsr	perase
cm_col:
	move.w	d7,12(a5)
	move.l	d7,a4
	move.l	d7,d0
	bsr	cmask
	move.l	d0,a6
	moveq	#2,d0			; el contorno y luego meridianos o crater
	bsr	cpoly
	moveq	#0,d0
	bsr	cpoly
	moveq	#1,d0
	bsr	cpoly
	movem.l	(sp)+,d2-d7/a2-a6
	rts

; d0 = mascara coloreada del punto 0 de una palabra del modo 8 para el color d0 (como _ql_line: verde $AA00, rojo $AA, azul $55, y
; $C0C0); usa d1
cmask:
	moveq	#0,d1
	btst	#2,d0
	beq	cmk1
	move.w	#$AA00,d1
cmk1:
	btst	#1,d0
	beq	cmk2
	or.w	#$AA,d1
cmk2:
	btst	#0,d0
	beq	cmk3
	or.w	#$55,d1
cmk3:
	and.w	#$C0C0,d1
	move.l	d1,d0
	rts

; borra la poligonal vieja d0 (sus n - 1 segmentos) y deja n = 0; usa d0-d3, d6 y a2
perase:
	move.w	d0,d1
	add.w	d1,d1
	move.w	0(a5,d1.w),d6
	clr.w	0(a5,d1.w)
	mulu	#132,d0
	lea	16(a5),a2
	adda.l	d0,a2
	subq.w	#2,d6
	bmi	pe_end
pe_loop:
	movem.w	(a2),d0-d3
	bsr	seg
	addq.l	#4,a2
	dbra	d6,pe_loop
pe_end:
	rts

; cambia la poligonal d0 vieja por la nueva: con el mismo numero de puntos, solo los segmentos que cambian (borrar el viejo y dibujar
; el nuevo); si no, borra toda la vieja y dibuja toda la nueva. Copia la nueva en la vieja. Usa d0-d7, a1 y a2
cpoly:
	move.l	d0,d7
	move.w	d0,d1
	add.w	d1,d1
	move.w	6(a5,d1.w),d4
	subq.w	#1,d4			; n = puntos nuevos - 1
	bmi	perase
	moveq	#0,d5
	move.w	0(a5,d1.w),d6
	subq.w	#1,d6
	cmp.w	d4,d6
	bne	cp_nsame
	moveq	#1,d5
	bra	cp_ptrs
cp_nsame:
	move.l	d7,d0
	bsr	perase
cp_ptrs:
	move.l	d7,d0
	mulu	#132,d0
	lea	16(a5),a2
	adda.l	d0,a2
	lea	412(a5),a1
	adda.l	d0,a1
	move.w	d4,d6
	subq.w	#1,d6
	bmi	cp_copy
cp_loop:
	tst.b	d5
	beq	cp_draw
	move.l	(a1),d0
	cmp.l	(a2),d0
	bne	cp_diff
	move.l	4(a1),d0
	cmp.l	4(a2),d0
	beq	cp_next
cp_diff:
	movem.w	(a2),d0-d3		; el viejo (movem.w extiende el signo)
	bsr	seg
cp_draw:
	movem.w	(a1),d0-d3		; el nuevo
	bsr	seg
cp_next:
	addq.l	#4,a1
	addq.l	#4,a2
	dbra	d6,cp_loop
cp_copy:
	move.l	d7,d0
	mulu	#132,d0
	lea	16(a5),a2
	adda.l	d0,a2
	lea	412(a5),a1
	adda.l	d0,a1
	move.w	d4,d6
cp_cl:
	move.l	(a1)+,(a2)+
	dbra	d6,cp_cl
	move.w	d7,d1
	add.w	d1,d1
	move.w	d4,d0
	addq.w	#1,d0
	move.w	d0,0(a5,d1.w)
	rts

; segmento (d0, d1) - (d2, d3) en XOR sin su punto final, recortado a 0..255 x 0..159 (Cohen-Sutherland, divisiones hacia cero como
; en C). Conserva d4-d7, a1 y a2. Con el segmento visible: _ql_line y, si el final no se recorto, _ql_line del punto final (lo quita)
seg:
	movem.l	d4-d7/a1-a2,-(sp)
	cmp.l	#255,d0			; camino rapido (modo 8, los dos extremos dentro): aline sin el punto final
	bhi	sg_slow
	cmp.l	#255,d2
	bhi	sg_slow
	cmp.l	#159,d1
	bhi	sg_slow
	cmp.l	#159,d3
	bhi	sg_slow
	tst.b	_gfx_m4
	bne	sg_slow
	moveq	#0,d7
	bsr	aline
	movem.l	(sp)+,d4-d7/a1-a2
	rts
sg_slow:
	move.w	d3,-(sp)
	move.w	d2,-(sp)		; (sp) = x final, 2(sp) = y final
	move.l	d0,d6
	move.l	d1,d7
	bsr	code
	move.l	d6,d4
	move.l	d2,d6
	move.l	d3,d7
	bsr	code
	move.l	d6,d5
cl_loop:
	move.l	d4,d6
	or.l	d5,d6
	beq	cl_vis
	move.l	d4,d6
	and.l	d5,d6
	bne	cl_out
	move.l	d4,d6
	bne	cl_c
	move.l	d5,d6
cl_c:
	move.l	d6,a2
	btst	#0,d6
	beq	cl_2
	move.l	d3,d7			; x = 0: y = y1 + (y2 - y1) (0 - x1) / (x2 - x1)
	sub.l	d1,d7
	move.l	d0,d6
	neg.l	d6
	muls	d6,d7
	move.l	d2,d6
	sub.l	d0,d6
	divs	d6,d7
	ext.l	d7
	add.l	d1,d7
	moveq	#0,d6
	bra	cl_set
cl_2:
	btst	#1,d6
	beq	cl_4
	move.l	d3,d7			; x = 255
	sub.l	d1,d7
	move.l	#255,d6
	sub.l	d0,d6
	muls	d6,d7
	move.l	d2,d6
	sub.l	d0,d6
	divs	d6,d7
	ext.l	d7
	add.l	d1,d7
	move.l	#255,d6
	bra	cl_set
cl_4:
	btst	#2,d6
	beq	cl_8
	move.l	d2,d6			; y = 0: x = x1 + (x2 - x1) (0 - y1) / (y2 - y1)
	sub.l	d0,d6
	move.l	d1,d7
	neg.l	d7
	muls	d7,d6
	move.l	d3,d7
	sub.l	d1,d7
	divs	d7,d6
	ext.l	d6
	add.l	d0,d6
	moveq	#0,d7
	bra	cl_set
cl_8:
	move.l	d2,d6			; y = 159
	sub.l	d0,d6
	move.l	#159,d7
	sub.l	d1,d7
	muls	d7,d6
	move.l	d3,d7
	sub.l	d1,d7
	divs	d7,d6
	ext.l	d6
	add.l	d0,d6
	move.l	#159,d7
cl_set:
	cmp.l	a2,d4
	bne	cl_s2
	move.l	d6,d0
	move.l	d7,d1
	bsr	code
	move.l	d6,d4
	bra	cl_loop
cl_s2:
	move.l	d6,d2
	move.l	d7,d3
	bsr	code
	move.l	d6,d5
	bra	cl_loop
cl_vis:
	tst.b	_gfx_m4
	bne	cl_m4
	moveq	#1,d7			; modo 8: aline, con el punto final solo si se recorto
	cmp.w	(sp),d2
	bne	cl_al
	cmp.w	2(sp),d3
	bne	cl_al
	moveq	#0,d7
cl_al:
	bsr	aline
	bra	cl_out
cl_m4:
	move.l	a3,-(sp)
	move.l	a4,-(sp)
	move.l	d3,-(sp)
	move.l	d2,-(sp)
	move.l	d1,-(sp)
	move.l	d0,-(sp)
	jsr	_ql_line
	lea	24(sp),sp
	cmp.w	(sp),d2
	bne	cl_out
	cmp.w	2(sp),d3
	bne	cl_out
	move.l	a3,-(sp)
	move.l	a4,-(sp)
	move.l	d3,-(sp)
	move.l	d2,-(sp)
	move.l	d3,-(sp)
	move.l	d2,-(sp)
	jsr	_ql_line
	lea	24(sp),sp
cl_out:
	addq.l	#4,sp
	movem.l	(sp)+,d4-d7/a1-a2
	rts

; d6 = codigo de Cohen-Sutherland del punto (d6, d7): 1 x < 0, 2 x > 255, 4 y < 0, 8 y > 159
code:
	tst.l	d6
	bmi	cd_l
	cmp.l	#255,d6
	bgt	cd_r
	moveq	#0,d6
	bra	cd_y
cd_l:
	moveq	#1,d6
	bra	cd_y
cd_r:
	moveq	#2,d6
cd_y:
	tst.l	d7
	bmi	cd_u
	cmp.l	#159,d7
	bgt	cd_d
	rts
cd_u:
	addq.l	#4,d6
	rts
cd_d:
	addq.l	#8,d6
	rts

; aline (modo 8): linea en XOR de (d0, d1) hacia (d2, d3) sin reordenar, un punto por paso del eje mayor (empate: x), error inicial =
; mitad del eje mayor; max(|dx|, |dy|) puntos mas el final si d7 = 1 (= aline8 en arcs.c). Mascara del punto 0 en a6, pantalla en a3.
; Registros: a0 = palabra, a1 = +-128 (fila), d6 = mascara del punto, d5 = la del punto al cambiar de palabra, d0 = puntos que quedan en
; la palabra, d1 = error, d2/d3 = |dx|/|dy|, d4 = dx (su signo), d7 = contador. Usa d0-d7, a0 y a1
aline:
	move.l	d3,d5
	sub.l	d1,d5
	move.l	d2,d4
	sub.l	d0,d4
	lsl.l	#7,d1
	move.l	a3,a0
	adda.l	d1,a0
	move.l	d0,d1
	lsr.l	#2,d1
	add.l	d1,d1
	adda.l	d1,a0
	and.w	#3,d0
	move.w	a6,d6
	move.w	d0,d1
	add.w	d1,d1
	lsr.w	d1,d6
	move.l	#128,a1
	move.l	d5,d3
	bpl	al_1
	neg.l	d3
	move.l	#-128,a1
al_1:
	move.l	d4,d2
	bpl	al_2
	neg.l	d2
al_2:
	tst.l	d4
	bmi	al_3
	moveq	#4,d1
	sub.w	d0,d1
	move.w	d1,d0
	move.w	a6,d5
	bra	al_4
al_3:
	addq.w	#1,d0
	move.w	a6,d5
	lsr.w	#6,d5
al_4:
	cmp.l	d3,d2
	bcs	al_y
	move.l	d2,d1
	lsr.l	#1,d1
	add.w	d2,d7
	subq.w	#1,d7
	bmi	al_end
	tst.l	d4
	bmi	al_xm
al_xp:
	eor.w	d6,(a0)
	sub.w	d3,d1
	bpl	al_xp1
	add.w	d2,d1
	adda.l	a1,a0
al_xp1:
	lsr.w	#2,d6
	subq.w	#1,d0
	bne	al_xp2
	move.w	d5,d6
	moveq	#4,d0
	addq.l	#2,a0
al_xp2:
	dbra	d7,al_xp
	rts
al_xm:
	eor.w	d6,(a0)
	sub.w	d3,d1
	bpl	al_xm1
	add.w	d2,d1
	adda.l	a1,a0
al_xm1:
	lsl.w	#2,d6
	subq.w	#1,d0
	bne	al_xm2
	move.w	d5,d6
	moveq	#4,d0
	subq.l	#2,a0
al_xm2:
	dbra	d7,al_xm
	rts
al_y:
	move.l	d3,d1
	lsr.l	#1,d1
	add.w	d3,d7
	subq.w	#1,d7
	bmi	al_end
	tst.l	d4
	bmi	al_ym
al_yp:
	eor.w	d6,(a0)
	sub.w	d2,d1
	bpl	al_yp1
	add.w	d3,d1
	lsr.w	#2,d6
	subq.w	#1,d0
	bne	al_yp1
	move.w	d5,d6
	moveq	#4,d0
	addq.l	#2,a0
al_yp1:
	adda.l	a1,a0
	dbra	d7,al_yp
	rts
al_ym:
	eor.w	d6,(a0)
	sub.w	d2,d1
	bpl	al_ym1
	add.w	d3,d1
	lsl.w	#2,d6
	subq.w	#1,d0
	bne	al_ym1
	move.w	d5,d6
	moveq	#4,d0
	subq.l	#2,a0
al_ym1:
	adda.l	a1,a0
	dbra	d7,al_ym
al_end:
	rts
