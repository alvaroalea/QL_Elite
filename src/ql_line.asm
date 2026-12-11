; ql_line.asm - linea de Bresenham en XOR escrita directamente en la pantalla del QL (modo 8), sintaxis de as68 (XTC68).
; void ql_line(long x1, long y1, long x2, long y2, long c, long scr)   (todo como palabras largas, como ql_trap3)
; Equivale a loin_bres_c (lines.c): ordena los extremos (x menor primero; con la misma x, y menor primero), un punto por cada x si
; dx >= dy y por cada y si no, error inicial = mitad, los dos extremos incluidos. Coordenadas 0..255 (la pantalla tiene 256 lineas:
; no hace falta recortar); c = color 0..7 (bit 2 verde, bit 1 rojo, bit 0 azul); scr = direccion de la pantalla.
; Cada palabra son 4 puntos: byte par = verde (bit alto de cada pareja), byte impar = rojo (alto) y azul (bajo). Un punto es un solo
; eor.w de la palabra con la mascara del punto ya coloreada (color & $C0C0 desplazado 2 bits por punto: el desplazamiento no cruza
; de un byte a otro dentro de la palabra); al pasar del cuarto punto se recarga la mascara y se avanza a la palabra siguiente.
; Registros: a0 = palabra actual, d4 = mascara coloreada del punto, d5 = la del primer punto de una palabra, d6 = puntos que quedan en
; la palabra (1..4), d7 = error, d2/d3 = dx/dy y contador, d1 = copia del paso grande. Color 0 (negro): el XOR no cambia nada, no se dibuja.
; Modo 4 (_gfx_m4 != 0): la linea va a los 512 puntos fisicos (x fisica = 2 x del juego): ver ql_line4 al final. Los colores de entrada son
; los del juego (0..7): negro, rojo (2) y verde (4) son ellos; todo lo demas, blanco.
; Solo se usan d0-d7 y a0: se guardan d2-d7 (los argumentos quedan en 28(sp)..48(sp)).
	.globl	_ql_line
	.text
_ql_line:
	tst.b	_gfx_m4
	bne	_ql_line4
	movem.l	d2-d7,-(sp)
	move.l	28(sp),d1
	move.l	32(sp),d0
	move.l	36(sp),d2
	move.l	40(sp),d3
	cmp.l	d1,d2
	bhi	ordered
	bcs	xchg
	cmp.l	d0,d3
	bcc	ordered
xchg:
	exg	d1,d2
	exg	d0,d3
ordered:
	move.l	d0,d4
	lsl.l	#7,d4
	move.l	d1,d5
	lsr.l	#2,d5
	add.l	d5,d5
	add.l	d5,d4
	move.l	48(sp),a0
	adda.l	d4,a0
	sub.l	d1,d2
	sub.l	d0,d3
	move.l	44(sp),d0
	moveq	#0,d5
	btst	#2,d0
	beq	nog
	move.w	#$AA00,d5
nog:
	btst	#1,d0
	beq	nor
	or.w	#$AA,d5
nor:
	btst	#0,d0
	beq	nob
	or.w	#$55,d5
nob:
	and.w	#$C0C0,d5
	beq	done
	and.w	#3,d1
	moveq	#4,d6
	sub.w	d1,d6
	add.w	d1,d1
	move.w	d5,d4
	lsr.w	d1,d4
	tst.l	d3
	bmi	goup
	cmp.l	d3,d2
	bcs	ymajd
	move.l	d2,d1
	move.l	d2,d7
	lsr.l	#1,d7
xd1:
	eor.w	d4,(a0)
	sub.w	d3,d7
	bpl	xd2
	add.w	d1,d7
	lea	128(a0),a0
xd2:
	lsr.w	#2,d4
	subq.b	#1,d6
	bne	xd3
	move.w	d5,d4
	moveq	#4,d6
	addq.l	#2,a0
xd3:
	dbra	d2,xd1
	bra	done
ymajd:
	move.l	d3,d1
	move.l	d3,d7
	lsr.l	#1,d7
ymajd1:
	eor.w	d4,(a0)
	sub.w	d2,d7
	bpl	ymajd2
	add.w	d1,d7
	lsr.w	#2,d4
	subq.b	#1,d6
	bne	ymajd2
	move.w	d5,d4
	moveq	#4,d6
	addq.l	#2,a0
ymajd2:
	lea	128(a0),a0
	dbra	d3,ymajd1
	bra	done
goup:
	neg.l	d3
	cmp.l	d3,d2
	bcs	ymaju
	move.l	d2,d1
	move.l	d2,d7
	lsr.l	#1,d7
xu1:
	eor.w	d4,(a0)
	sub.w	d3,d7
	bpl	xu2
	add.w	d1,d7
	lea	-128(a0),a0
xu2:
	lsr.w	#2,d4
	subq.b	#1,d6
	bne	xu3
	move.w	d5,d4
	moveq	#4,d6
	addq.l	#2,a0
xu3:
	dbra	d2,xu1
	bra	done
ymaju:
	move.l	d3,d1
	move.l	d3,d7
	lsr.l	#1,d7
ymaju1:
	eor.w	d4,(a0)
	sub.w	d2,d7
	bpl	ymaju2
	add.w	d1,d7
	lsr.w	#2,d4
	subq.b	#1,d6
	bne	ymaju2
	move.w	d5,d4
	moveq	#4,d6
	addq.l	#2,a0
ymaju2:
	lea	-128(a0),a0
	dbra	d3,ymaju1
done:
	movem.l	(sp)+,d2-d7
	rts

; ---------------------------------------------------------------------------------------------------------------------------------
; void ql_line4(long x1, long y1, long x2, long y2, long c, long scr)    modo 4, mismos argumentos que ql_line (x1, x2 del juego, 0..255)
; Los extremos se ordenan igual que en ql_line (con las x del juego) y luego x = 2 x: Bresenham sobre los 512 puntos (loin_bres_c con
; gfx_m4). Palabra = 8 puntos: byte par = verde, byte impar = rojo, bit 7 = el punto de la izquierda. Registros como en ql_line, con
; d4 = mascara coloreada del punto (color & $8080 desplazado 1 bit por punto), d5 = la del primer punto, d6 = puntos que quedan (1..8).
	.globl	_ql_line4
_ql_line4:
	movem.l	d2-d7,-(sp)
	move.l	28(sp),d1
	move.l	32(sp),d0
	move.l	36(sp),d2
	move.l	40(sp),d3
	cmp.l	d1,d2
	bhi	h_ordered
	bcs	h_xchg
	cmp.l	d0,d3
	bcc	h_ordered
h_xchg:
	exg	d1,d2
	exg	d0,d3
h_ordered:
	add.l	d1,d1
	add.l	d2,d2
	move.l	d0,d4
	lsl.l	#7,d4
	move.l	d1,d5
	lsr.l	#3,d5
	add.l	d5,d5
	add.l	d5,d4
	move.l	48(sp),a0
	adda.l	d4,a0
	sub.l	d1,d2
	sub.l	d0,d3
	move.l	44(sp),d0
	tst.l	d0
	beq	h_done
	move.w	#$8080,d5
	cmp.l	#2,d0
	bne	h_nored
	move.w	#$0080,d5
	bra	h_cdone
h_nored:
	cmp.l	#4,d0
	bne	h_cdone
	move.w	#$8000,d5
h_cdone:
	and.w	#7,d1
	moveq	#8,d6
	sub.w	d1,d6
	move.w	d5,d4
	lsr.w	d1,d4
	tst.l	d3
	bmi	h_goup
	cmp.l	d3,d2
	bcs	h_ymajd
	move.l	d2,d1
	move.l	d2,d7
	lsr.l	#1,d7
h_xd1:
	eor.w	d4,(a0)
	sub.w	d3,d7
	bpl	h_xd2
	add.w	d1,d7
	lea	128(a0),a0
h_xd2:
	lsr.w	#1,d4
	subq.b	#1,d6
	bne	h_xd3
	move.w	d5,d4
	moveq	#8,d6
	addq.l	#2,a0
h_xd3:
	dbra	d2,h_xd1
	bra	h_done
h_ymajd:
	move.l	d3,d1
	move.l	d3,d7
	lsr.l	#1,d7
h_ymajd1:
	eor.w	d4,(a0)
	sub.w	d2,d7
	bpl	h_ymajd2
	add.w	d1,d7
	lsr.w	#1,d4
	subq.b	#1,d6
	bne	h_ymajd2
	move.w	d5,d4
	moveq	#8,d6
	addq.l	#2,a0
h_ymajd2:
	lea	128(a0),a0
	dbra	d3,h_ymajd1
	bra	h_done
h_goup:
	neg.l	d3
	cmp.l	d3,d2
	bcs	h_ymaju
	move.l	d2,d1
	move.l	d2,d7
	lsr.l	#1,d7
h_xu1:
	eor.w	d4,(a0)
	sub.w	d3,d7
	bpl	h_xu2
	add.w	d1,d7
	lea	-128(a0),a0
h_xu2:
	lsr.w	#1,d4
	subq.b	#1,d6
	bne	h_xu3
	move.w	d5,d4
	moveq	#8,d6
	addq.l	#2,a0
h_xu3:
	dbra	d2,h_xu1
	bra	h_done
h_ymaju:
	move.l	d3,d1
	move.l	d3,d7
	lsr.l	#1,d7
h_ymaju1:
	eor.w	d4,(a0)
	sub.w	d2,d7
	bpl	h_ymaju2
	add.w	d1,d7
	lsr.w	#1,d4
	subq.b	#1,d6
	bne	h_ymaju2
	move.w	d5,d4
	moveq	#8,d6
	addq.l	#2,a0
h_ymaju2:
	lea	-128(a0),a0
	dbra	d3,h_ymaju1
h_done:
	movem.l	(sp)+,d2-d7
	rts
