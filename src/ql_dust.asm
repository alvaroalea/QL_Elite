; ql_dust.asm - polvo estelar propio en ensamblador (as68): exactamente dust_step_c (stars.c); algoritmo en docs/ESTRELLAS.md.
; void ql_dust(long *blk)   bloque de palabras largas (stars.h, DB_*):
;   0 vista  4 particulas  8 dz  12 alabeo (sa)  16 cabeceo (sb)  20 fila del centro  24 altura de recorte  28 pantalla
;   32 mascara del punto blanco (palabra)  36 no dibujar  40 dust_p  44 &dust_seed  48 yoff
; Particula (12 bytes): 0 x, 2 y, 4 z (1/128 de punto), 6 columna, 8 fila, 10 zz + 1 con que se dibujo (0 = no dibujada).
; Registros: a5 = bloque, a2 = particula, a3 = semilla, a4 = pantalla, d7 = contador; en el paso d3 = x, d4 = y, d2 = z (largas),
; d5 = dz o m, d6 = z para dividir (>= 1024) o alabeo de los lados. Los productos son muls.w (16 x 16 -> 32) y asr.l #8: los valores
; que se multiplican caben en 16 bits (ver los limites en docs/ESTRELLAS.md); las sumas y comparaciones son de 32 bits.
	.globl	_ql_dust
	.text
_ql_dust:
	movem.l	d2-d7/a2-a5,-(sp)
	move.l	44(sp),a5
	move.l	40(a5),a2
	move.l	44(a5),a3
	move.l	28(a5),a4
	move.l	4(a5),d7
	subq.w	#1,d7
	bmi	qd_end
qd_loop:
	move.w	10(a2),d2		; borra la vieja
	beq	qd_noerase
	subq.w	#1,d2
	ext.l	d2
	move.w	6(a2),d0
	ext.l	d0
	move.w	8(a2),d1
	ext.l	d1
	bsr	plot
	clr.w	10(a2)
qd_noerase:
	move.w	(a2),d3
	ext.l	d3
	move.w	2(a2),d4
	ext.l	d4
	move.w	4(a2),d2
	ext.l	d2
	move.l	d2,d6
	cmp.l	#1024,d6
	bge	qd_zd
	move.l	#1024,d6
qd_zd:
	move.l	(a5),d0
	beq	front
	subq.l	#1,d0
	beq	rear
	bra	side

; ---------------------------------------------------------------------------------------------------------- delante
front:
	move.l	8(a5),d5
	move.l	d5,d0
	lsl.l	#8,d0
	divu	d6,d0
	and.l	#$FFFF,d0		; f = dz * 256 / zd
	sub.l	d5,d2			; z -= dz
	move.w	d3,d1
	muls	d0,d1
	asr.l	#8,d1
	add.l	d1,d3			; x += x * f / 256
	move.w	d4,d1
	muls	d0,d1
	asr.l	#8,d1
	add.l	d1,d4			; y += y * f / 256
	move.l	d3,d1
	bpl	f_a1
	neg.l	d1
f_a1:
	cmp.l	#15360,d1
	bge	kill_front
	move.l	d4,d1
	bpl	f_a2
	neg.l	d1
f_a2:
	cmp.l	#15360,d1
	bge	kill_front
	move.l	12(a5),d0
	move.w	d3,d1
	muls	d0,d1
	asr.l	#8,d1
	sub.l	d1,d4			; y -= sa * x / 256
	move.w	d4,d1
	muls	d0,d1
	asr.l	#8,d1
	add.l	d1,d3			; x += sa * y / 256
	move.l	16(a5),d0
	lsl.l	#7,d0
	sub.l	d0,d4			; y -= sb * 128
	move.l	d3,d1
	bpl	f_a3
	neg.l	d1
f_a3:
	cmp.l	#15360,d1
	bge	kill_front
	move.l	d4,d1
	bpl	f_a4
	neg.l	d1
f_a4:
	cmp.l	#15360,d1
	bge	kill_front
	cmp.l	#2048,d2
	bge	store
kill_front:
	bsr	rnd
	or.b	#8,d0
	bsr	sm
	lsl.l	#7,d0
	move.l	d0,d3
	bsr	rnd
	or.b	#4,d0
	bsr	sm
	lsl.l	#7,d0
	move.l	d0,d4
	bsr	rnd
	or.b	#144,d0
	lsl.l	#7,d0
	move.l	d0,d2
	bra	store

; ---------------------------------------------------------------------------------------------------------- detras
rear:
	move.l	8(a5),d5
	move.l	d5,d0
	lsl.l	#8,d0
	divu	d6,d0
	and.l	#$FFFF,d0
	move.w	d3,d1
	muls	d0,d1
	asr.l	#8,d1
	sub.l	d1,d3			; x -= x * f / 256
	move.w	d4,d1
	muls	d0,d1
	asr.l	#8,d1
	sub.l	d1,d4			; y -= y * f / 256
	add.l	d5,d2			; z += dz
	move.l	12(a5),d0
	move.w	d3,d1
	muls	d0,d1
	asr.l	#8,d1
	add.l	d1,d4			; y += sa * x / 256
	move.w	d4,d1
	muls	d0,d1
	asr.l	#8,d1
	sub.l	d1,d3			; x -= sa * y / 256
	move.l	16(a5),d0
	lsl.l	#7,d0
	add.l	d0,d4			; y += sb * 128
	move.l	d4,d1
	bpl	r_a1
	neg.l	d1
r_a1:
	cmp.l	#14080,d1
	bge	kill_rear
	move.l	d3,d1
	bpl	r_a2
	neg.l	d1
r_a2:
	cmp.l	#16256,d1
	bge	kill_rear
	cmp.l	#20480,d2
	blt	store
kill_rear:
	bsr	rnd
	and.l	#127,d0
	add.l	#10,d0
	lsl.l	#7,d0
	move.l	d0,d2
	bsr	rnd
	move.l	d0,d6
	btst	#0,d6
	beq	r_lr
	bsr	rnd
	bsr	sm
	lsl.l	#7,d0
	move.l	d0,d3
	move.l	#14720,d4
	btst	#7,d6
	beq	store
	neg.l	d4
	bra	store
r_lr:
	move.l	#16128,d3
	btst	#7,d6
	beq	r_lr2
	neg.l	d3
r_lr2:
	bsr	rnd
	bsr	sm
	lsl.l	#7,d0
	move.l	d0,d4
	bra	store

; ---------------------------------------------------------------------------------------------------------- lados
side:
	move.l	8(a5),d0
	lsl.l	#8,d0
	lsl.l	#4,d0
	divu	d6,d0
	and.l	#$FFFF,d0
	move.l	d0,d5			; m = dz * 4096 / zd
	move.l	12(a5),d6		; alabeo: con signo contrario en la vista derecha
	cmp.l	#3,(a5)
	bne	s_left
	add.l	d5,d3
	neg.l	d6
	bra	s_pitch
s_left:
	sub.l	d5,d3
s_pitch:
	move.l	16(a5),d0
	move.w	d4,d1
	muls	d0,d1
	asr.l	#8,d1
	add.l	d1,d3			; x += sb * y / 256
	move.w	d3,d1
	muls	d0,d1
	asr.l	#8,d1
	sub.l	d1,d4			; y -= sb * x / 256
	move.l	d6,d0
	lsl.l	#7,d0
	add.l	d0,d4			; y += sa2 * 128
	move.l	d3,d1
	bpl	s_a1
	neg.l	d1
s_a1:
	add.l	d5,d1
	cmp.l	#16256,d1
	bge	kill_side_x
	move.l	d4,d1
	bpl	s_a2
	neg.l	d1
s_a2:
	cmp.l	#14848,d1
	blt	store
	bsr	rnd			; sale por arriba o abajo
	bsr	sm
	lsl.l	#7,d0
	move.l	d0,d3
	move.l	#-14080,d4
	tst.l	d6
	bpl	s_z
	neg.l	d4
	bra	s_z
kill_side_x:
	bsr	rnd			; sale por un lado
	bsr	sm
	lsl.l	#7,d0
	move.l	d0,d4
	move.l	#14720,d3
	cmp.l	#3,(a5)
	bne	s_z
	neg.l	d3
s_z:
	bsr	rnd
	or.b	#8,d0
	lsl.l	#7,d0
	move.l	d0,d2

; ---------------------------------------------------------------------------------------------------------- guardar y dibujar
store:
	move.w	d3,(a2)
	move.w	d4,2(a2)
	move.w	d2,4(a2)
	tst.l	36(a5)
	bne	qd_next
	move.l	d4,d1
	asr.l	#7,d1
	neg.l	d1
	add.l	20(a5),d1		; fila = centro - y
	cmp.l	#1,d1
	blt	qd_next
	cmp.l	24(a5),d1
	bge	qd_next
	move.l	d3,d0
	asr.l	#7,d0
	add.l	#128,d0			; columna = 128 + x
	asr.l	#7,d2			; zz
	move.w	d0,6(a2)
	move.w	d1,8(a2)
	move.w	d2,10(a2)
	addq.w	#1,10(a2)
	bsr	plot
qd_next:
	lea	12(a2),a2
	dbra	d7,qd_loop
qd_end:
	movem.l	(sp)+,d2-d7/a2-a5
	rts

; rnd: xorshift de 16 bits (7, 9, 8) en (a3) -> d0 = byte bajo (0..255, palabra larga); destruye d1
rnd:
	move.w	(a3),d0
	move.w	d0,d1
	lsl.w	#7,d1
	eor.w	d1,d0
	move.w	d0,d1
	lsr.w	#8,d1
	lsr.w	#1,d1
	eor.w	d1,d0
	move.w	d0,d1
	lsl.w	#8,d1
	eor.w	d1,d0
	move.w	d0,(a3)
	and.l	#255,d0
	rts

; sm: d0 = byte signo-magnitud (0..255) -> valor con signo (palabra larga); destruye d1
sm:
	move.l	d0,d1
	and.l	#127,d0
	btst	#7,d1
	beq	sm_p
	neg.l	d0
sm_p:
	rts

; plot: XOR de una particula como gfx_dust: d0 = columna, d1 = fila de la vista, d2 = zz (largas). zz < 80: 2 x 3; < 128: 1 x 2; si no,
; 1 punto; esquina inferior izquierda en (d0, d1 + yoff); cada punto se recorta a 0..255. Destruye d0 y d2.
plot:
	movem.l	d1/d3-d7,-(sp)
	moveq	#1,d3
	moveq	#1,d4
	cmp.l	#80,d2
	bge	p_far
	moveq	#2,d3
	moveq	#3,d4
	bra	p_go
p_far:
	cmp.l	#128,d2
	bge	p_go
	moveq	#2,d4
p_go:
	add.l	48(a5),d1		; fila absoluta
	subq.w	#1,d3
	subq.w	#1,d4
p_col:
	cmp.l	#255,d0
	bhi	p_ncol			; < 0 o > 255 (sin signo)
	move.l	d0,d5
	lsr.w	#2,d5
	add.w	d5,d5
	lea	0(a4,d5.w),a0		; columna de palabras
	move.l	d0,d6
	and.w	#3,d6
	add.w	d6,d6
	move.l	32(a5),d5
	lsr.w	d6,d5			; mascara del punto
	move.l	d1,d2
	move.w	d4,d6
p_row:
	cmp.l	#255,d2
	bhi	p_nrow
	move.l	d2,d7
	lsl.l	#7,d7
	eor.w	d5,0(a0,d7.l)
p_nrow:
	subq.l	#1,d2
	dbra	d6,p_row
p_ncol:
	addq.l	#1,d0
	dbra	d3,p_col
	movem.l	(sp)+,d1/d3-d7
	rts
