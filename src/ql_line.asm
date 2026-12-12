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
; Solo se usan d0-d7 y a0: se guardan d2-d7 (los argumentos quedan en 28(sp)..48(sp)).
	.globl	_ql_line
	.text
_ql_line:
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
