; ql_sim.asm - simulacion propia de las naves (as68): exactamente sim_move_c, sim_tidy_c y sim_norm16_c (sim.c); descripcion en
; docs/SIMULACION.md. Lee y escribe INWK (_inwk) en signo-magnitud como el original; por dentro todo son enteros con signo de 32 bits.
;   void ql_sim_move(long kind)   kind: 0 nave, 1 planeta, 2 sol (SIM_SHIP, SIM_PLAN, SIM_SUN); lee _alpha, _beta y _zDELTA
;   void ql_sim_tidy(void)
;   void ql_sim_norm(short *v)
; Productos: mulu de magnitudes (16 x 16 -> 32) y el signo aparte, para redondear hacia cero como sim.c. En ql_sim_move:
; a5 = INWK, a3 = alabeo con signo, a4 = cabeceo con signo, d5/d6/d7 = x/y/z (posicion) o X/Y/Z (vector), d3 = velocidad o sentido.
	.globl	_ql_sim_move
	.globl	_ql_sim_tidy
	.globl	_ql_sim_norm
	.text

; ---------------------------------------------------------------------------------------------------------- ql_sim_move
; Pila: V = 36 bytes con los 9 componentes de los vectores como largas (morro 0-8, techo 12-20, lado 24-32): se convierten de
; signo-magnitud una sola vez y se guardan al final; entre paso y paso se recortan a +-32767 como vec_put en sim.c. kind en 80(sp).
_ql_sim_move:
	movem.l	d2-d7/a2-a5,-(sp)
	lea	-36(sp),sp
	lea	_inwk,a5
	moveq	#0,d1
	move.b	_alpha,d1
	bsr	sbyte
	move.l	d0,a3
	moveq	#0,d1
	move.b	_beta,d1
	bsr	sbyte
	move.l	d0,a4
	moveq	#2,d0
	cmp.l	80(sp),d0
	beq	sm_pos			; el sol no usa los vectores
	lea	9(a5),a2
	move.l	sp,a0
	moveq	#8,d4
sm_ld:
	bsr	vget
	move.l	d0,(a0)+
	addq.l	#2,a2
	dbra	d4,sm_ld
sm_pos:
	lea	(a5),a2
	bsr	pget
	move.l	d0,d5
	lea	3(a5),a2
	bsr	pget
	move.l	d0,d6
	lea	6(a5),a2
	bsr	pget
	move.l	d0,d7
	tst.l	80(sp)
	bne	sm_rot
	moveq	#0,d3			; nave: avance por el morro, velocidad * morro / 16384
	move.b	27(a5),d3
	move.l	(sp),d0
	bsr	mulsp
	add.l	d0,d5
	move.l	4(sp),d0
	bsr	mulsp
	add.l	d0,d6
	move.l	8(sp),d0
	bsr	mulsp
	add.l	d0,d7
sm_rot:
	move.l	d5,d0			; y -= a x (K2)
	move.l	a3,d1
	bsr	mulsh8
	sub.l	d0,d6
	move.l	d6,d0			; z += b K2
	move.l	a4,d1
	bsr	mulsh8
	add.l	d0,d7
	move.l	d7,d0			; y = K2 - b z
	move.l	a4,d1
	bsr	mulsh8
	sub.l	d0,d6
	move.l	d6,d0			; x += a y
	move.l	a3,d1
	bsr	mulsh8
	add.l	d0,d5
	moveq	#0,d0			; z -= DELTA
	move.b	_zDELTA,d0
	sub.l	d0,d7
	move.l	d5,d0
	lea	(a5),a2
	bsr	pput
	move.l	d6,d0
	lea	3(a5),a2
	bsr	pput
	move.l	d7,d0
	lea	6(a5),a2
	bsr	pput
	moveq	#2,d0
	cmp.l	80(sp),d0
	beq	sm_end			; el sol no gira
	move.l	sp,a0
	bsr	rotvec
	lea	12(sp),a0
	bsr	rotvec
	lea	24(sp),a0
	bsr	rotvec
	lea	30(a5),a0		; cabeceo propio: (techo, morro)
	move.l	sp,a1
	lea	12(sp),a2
	bsr	ownspin
	lea	29(a5),a0		; alabeo propio: (techo, lado)
	lea	24(sp),a1
	lea	12(sp),a2
	bsr	ownspin
	lea	9(a5),a2		; guarda los vectores
	move.l	sp,a0
	moveq	#8,d4
sm_st:
	move.l	(a0)+,d0
	bsr	vput
	addq.l	#2,a2
	dbra	d4,sm_st
sm_end:
	lea	36(sp),sp
	movem.l	(sp)+,d2-d7/a2-a5
	rts

; d1 = byte signo-magnitud -> d0 con signo
sbyte:
	moveq	#127,d0
	and.l	d1,d0
	btst	#7,d1
	beq	sb_p
	neg.l	d0
sb_p:
	rts

; posicion (a2): lo, hi, signo (bits 16-22 en 0-6) -> d0; usa d1
pget:
	moveq	#0,d0
	move.b	2(a2),d0
	move.b	d0,d1
	and.b	#127,d0
	swap	d0
	move.b	1(a2),d0
	lsl.w	#8,d0
	move.b	(a2),d0
	tst.b	d1
	bpl	pg_p
	neg.l	d0
pg_p:
	rts

; d0 -> posicion (a2), magnitud como mucho $7FFFFF; usa d1
pput:
	moveq	#0,d1
	tst.l	d0
	bpl	pp_p
	neg.l	d0
	moveq	#-128,d1
pp_p:
	cmp.l	#$7FFFFF,d0
	bls	pp_c
	move.l	#$7FFFFF,d0
pp_c:
	move.b	d0,(a2)
	lsr.l	#8,d0
	move.b	d0,1(a2)
	lsr.l	#8,d0
	or.b	d1,d0
	move.b	d0,2(a2)
	rts

; componente de vector (a2): lo, hi con signo -> d0; usa d1
vget:
	moveq	#0,d0
	move.b	1(a2),d0
	move.b	d0,d1
	and.b	#127,d0
	lsl.w	#8,d0
	move.b	(a2),d0
	tst.b	d1
	bpl	vg_p
	neg.l	d0
vg_p:
	rts

; d0 -> componente (a2), magnitud como mucho 32767; usa d1
vput:
	moveq	#0,d1
	tst.l	d0
	bpl	vp_p
	neg.l	d0
	moveq	#-128,d1
vp_p:
	cmp.l	#32767,d0
	bls	vp_c
	move.l	#32767,d0
vp_c:
	move.b	d0,(a2)
	lsr.w	#8,d0
	or.b	d1,d0
	move.b	d0,1(a2)
	rts

; d0 = trunc(d0 * d1 / 256), |d0| < 2^25, |d1| <= 127; usa d2 y d4. Si d0 cabe en una palabra con signo, un muls y
; (p + 255) >> 8 para los negativos (= redondeo hacia cero); si no, |v| = H * 65536 + L: (H |d1|) * 256 + (L |d1|) / 256
mulsh8:
	move.w	d0,d2
	ext.l	d2
	cmp.l	d0,d2
	bne	m8_slow
	muls	d1,d2
	bpl	m8_f
	add.l	#255,d2
m8_f:
	asr.l	#8,d2
	move.l	d2,d0
	rts
m8_slow:
	moveq	#0,d2
	tst.l	d0
	bpl	m8_a
	neg.l	d0
	moveq	#1,d2
m8_a:
	tst.l	d1
	bpl	m8_b
	neg.l	d1
	eori.b	#1,d2
m8_b:
	move.l	d0,d4
	swap	d4
	mulu	d1,d4
	lsl.l	#8,d4
	mulu	d1,d0
	lsr.l	#8,d0
	add.l	d4,d0
	tst.b	d2
	beq	m8_c
	neg.l	d0
m8_c:
	rts

; d0 = trunc(d0 * d3 / 16384), |d0| <= 32767, d3 = velocidad (0-255)
mulsp:
	muls	d3,d0
	bpl	ms_a
	add.l	#16383,d0
ms_a:
	asr.l	#8,d0
	asr.l	#6,d0
	rts

; MVS4: vector de tres largas (a0) girado por el alabeo (a3) y el cabeceo (a4): Y -= aX; X += aY; Y -= bZ; Z += bY
rotvec:
	move.l	(a0),d5
	move.l	4(a0),d6
	move.l	8(a0),d7
	move.l	d5,d0
	move.l	a3,d1
	bsr	mulsh8
	sub.l	d0,d6
	move.l	d6,d0
	move.l	a3,d1
	bsr	mulsh8
	add.l	d0,d5
	move.l	d7,d0
	move.l	a4,d1
	bsr	mulsh8
	sub.l	d0,d6
	move.l	d6,d0
	move.l	a4,d1
	bsr	mulsh8
	add.l	d0,d7
	move.l	d5,d0
	bsr	clamp16
	move.l	d0,(a0)
	move.l	d6,d0
	bsr	clamp16
	move.l	d0,4(a0)
	move.l	d7,d0
	bsr	clamp16
	move.l	d0,8(a0)
	rts

; contador de giro propio (a0): 127 = sin fin, si no baja 1; MVS5 de (techo (a2), otro vector (a1)) en los tres ejes
ownspin:
	moveq	#0,d1
	move.b	(a0),d1
	moveq	#0,d3
	move.b	d1,d3
	and.b	#128,d3
	and.b	#127,d1
	beq	os_end
	cmp.b	#127,d1
	beq	os_keep
	subq.b	#1,d1
os_keep:
	or.b	d3,d1
	move.b	d1,(a0)
	moveq	#2,d7
os_loop:
	bsr	mvs5
	addq.l	#4,a1
	addq.l	#4,a2
	dbra	d7,os_loop
os_end:
	rts

; MVS5: X (a2), Y (a1), d3 = sentido: X' = X - X/512 + s Y/16; Y' = Y - Y/512 - s X/16 (con X e Y de antes; divisiones
; hacia cero: los negativos se desplazan tras sumar 2^n - 1)
mvs5:
	move.l	(a2),d5
	move.l	(a1),d6
	move.l	d6,d0
	bpl	mv_1
	moveq	#15,d1
	add.l	d1,d0
mv_1:
	asr.l	#4,d0
	tst.b	d3
	beq	mv_2
	neg.l	d0
mv_2:
	add.l	d5,d0
	move.l	d5,d1
	bpl	mv_3
	add.l	#511,d1
mv_3:
	asr.l	#8,d1
	asr.l	#1,d1
	sub.l	d1,d0
	bsr	clamp16
	move.l	d0,d4
	move.l	d5,d0
	bpl	mv_4
	moveq	#15,d1
	add.l	d1,d0
mv_4:
	asr.l	#4,d0
	tst.b	d3
	beq	mv_5
	neg.l	d0
mv_5:
	move.l	d6,d1
	sub.l	d0,d1
	move.l	d6,d0
	bpl	mv_6
	add.l	#511,d0
mv_6:
	asr.l	#8,d0
	asr.l	#1,d0
	sub.l	d0,d1
	move.l	d1,d0
	bsr	clamp16
	move.l	d0,(a1)
	move.l	d4,(a2)
	rts

; ---------------------------------------------------------------------------------------------------------- normalizar
_ql_sim_norm:
	movem.l	d2-d7/a2-a5,-(sp)
	move.l	44(sp),a0
	bsr	norm16
	movem.l	(sp)+,d2-d7/a2-a5
	rts

; tres palabras con signo (a0) = v * 24576 / |v| (|v| = raiz entera de la suma de cuadrados); con |v| < 1024 no cambia. Usa d0-d4, a1
norm16:
	moveq	#0,d3
	move.w	(a0),d0
	bpl	n_1
	neg.w	d0
n_1:
	mulu	d0,d0
	add.l	d0,d3
	move.w	2(a0),d0
	bpl	n_2
	neg.w	d0
n_2:
	mulu	d0,d0
	add.l	d0,d3
	move.w	4(a0),d0
	bpl	n_3
	neg.w	d0
n_3:
	mulu	d0,d0
	add.l	d0,d3
	moveq	#0,d4			; raiz: d4 = res, d2 = bit, d3 = resto
	move.l	#$40000000,d2
n_sq1:
	cmp.l	d3,d2
	bls	n_sq2
	lsr.l	#2,d2
	bne	n_sq1
	bra	n_sqd
n_sq2:
	move.l	d4,d0
	add.l	d2,d0
	cmp.l	d0,d3
	bcs	n_sq3
	sub.l	d0,d3
	lsr.l	#1,d4
	add.l	d2,d4
	bra	n_sq4
n_sq3:
	lsr.l	#1,d4
n_sq4:
	lsr.l	#2,d2
	bne	n_sq2
n_sqd:
	cmp.l	#1024,d4
	bcs	n_end
	move.l	a0,a1
	moveq	#2,d3
n_c:
	move.w	(a1),d0
	move.w	d0,d1
	bpl	n_c1
	neg.w	d0
n_c1:
	mulu	#24576,d0
	divu	d4,d0
	tst.w	d1
	bpl	n_c2
	neg.w	d0
n_c2:
	move.w	d0,(a1)+
	dbra	d3,n_c
n_end:
	rts

; d0 = trunc(d0 / 24576), |d0| < 24576 * 65536; usa d2
divone:
	moveq	#0,d2
	tst.l	d0
	bpl	do_a
	neg.l	d0
	moveq	#1,d2
do_a:
	divu	#24576,d0
	and.l	#$FFFF,d0
	tst.b	d2
	beq	do_b
	neg.l	d0
do_b:
	rts

; d0 entre -32767 y 32767
clamp16:
	cmp.l	#32767,d0
	ble	c_a
	move.l	#32767,d0
	rts
c_a:
	cmp.l	#-32767,d0
	bge	c_b
	move.l	#-32767,d0
c_b:
	rts

; ---------------------------------------------------------------------------------------------------------- ql_sim_tidy
; morro unitario; techo unitario y sin su componente sobre el morro (Gram-Schmidt); lado = techo x morro / 24576.
; a3 = 12 bytes en la pila: morro (0, 2, 4) y techo (6, 8, 10)
_ql_sim_tidy:
	movem.l	d2-d7/a2-a5,-(sp)
	lea	_inwk,a5
	lea	-12(sp),sp
	move.l	sp,a3
	lea	9(a5),a2
	bsr	vget
	move.w	d0,(a3)
	lea	11(a5),a2
	bsr	vget
	move.w	d0,2(a3)
	lea	13(a5),a2
	bsr	vget
	move.w	d0,4(a3)
	lea	15(a5),a2
	bsr	vget
	move.w	d0,6(a3)
	lea	17(a5),a2
	bsr	vget
	move.w	d0,8(a3)
	lea	19(a5),a2
	bsr	vget
	move.w	d0,10(a3)
	move.l	a3,a0
	bsr	norm16
	lea	6(a3),a0
	bsr	norm16
	move.w	(a3),d0			; k = (morro . techo) / 24576
	muls	6(a3),d0
	move.w	2(a3),d1
	muls	8(a3),d1
	add.l	d1,d0
	move.w	4(a3),d1
	muls	10(a3),d1
	add.l	d1,d0
	bsr	divone
	move.l	d0,d6
	moveq	#2,d7			; techo -= k * morro / 24576
	move.l	a3,a0
	lea	6(a3),a1
t_gs:
	move.w	(a0)+,d0
	muls	d6,d0
	bsr	divone
	move.w	(a1),d1
	ext.l	d1
	sub.l	d0,d1
	move.l	d1,d0
	bsr	clamp16
	move.w	d0,(a1)+
	dbra	d7,t_gs
	lea	6(a3),a0
	bsr	norm16
	moveq	#0,d7			; guarda morro y techo
t_st:
	move.w	0(a3,d7.w),d0
	ext.l	d0
	lea	9(a5,d7.w),a2
	bsr	vput
	move.w	6(a3,d7.w),d0
	ext.l	d0
	lea	15(a5,d7.w),a2
	bsr	vput
	addq.w	#2,d7
	cmp.w	#6,d7
	bne	t_st
	move.w	8(a3),d0		; lado x = techo y * morro z - techo z * morro y
	muls	4(a3),d0
	move.w	10(a3),d1
	muls	2(a3),d1
	sub.l	d1,d0
	bsr	divone
	lea	21(a5),a2
	bsr	vput
	move.w	10(a3),d0		; lado y = techo z * morro x - techo x * morro z
	muls	(a3),d0
	move.w	6(a3),d1
	muls	4(a3),d1
	sub.l	d1,d0
	bsr	divone
	lea	23(a5),a2
	bsr	vput
	move.w	6(a3),d0		; lado z = techo x * morro y - techo y * morro x
	muls	2(a3),d0
	move.w	8(a3),d1
	muls	(a3),d1
	sub.l	d1,d0
	bsr	divone
	lea	25(a5),a2
	bsr	vput
	lea	12(sp),sp
	movem.l	(sp)+,d2-d7/a2-a5
	rts
