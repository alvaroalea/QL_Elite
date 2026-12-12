; ql_copy.asm - gfx_copy en ensamblador (as68), con el mismo comportamiento que la version en C de gfx.c:
; void gfx_copy(u8 *dst, const u8 *src, long n)   copia n bytes de src a dst (sin solapes).
; Con las dos direcciones pares: bloques de 48 bytes con movem.l (12 registros: d1-d7/a2-a6), luego palabras largas y bytes sueltos.
; En el 68008 (bus de 8 bits) movem.l mueve una palabra larga en 8 accesos sin gastar bytes de codigo por cada una: unas 1,5 veces
; mas rapido que move.l (a0)+,(a1)+ y que el bucle de C (que ademas usaba desplazamientos). Con alguna direccion impar o mas de
; 48 * 65535 bytes (divu no cabe): byte a byte. Usado por view3d.c para pasar el buffer de trabajo a la pantalla (32 KB por fotograma).
	.globl	_gfx_copy
	.text
_gfx_copy:
	move.l	4(sp),a1
	move.l	8(sp),a0
	move.l	12(sp),d0
	ble	gc_ret
	move.l	a0,d1
	btst	#0,d1
	bne	gc_bytes
	move.l	a1,d1
	btst	#0,d1
	bne	gc_bytes
	cmp.l	#48,d0
	blt	gc_tail
	cmp.l	#3145679,d0		; 48 * 65535 - 1: el cociente de divu tiene que caber en 16 bits
	bhi	gc_bytes
	movem.l	d2-d7/a2-a6,-(sp)
	divu	#48,d0			; d0.w = bloques (>= 1), palabra alta = resto (< 48)
	subq.w	#1,d0
gc_blk:
	movem.l	(a0)+,d1-d7/a2-a6
	movem.l	d1-d7/a2-a6,(a1)
	lea	48(a1),a1
	dbra	d0,gc_blk		; dbra solo toca la palabra baja: el resto sigue en la alta
	movem.l	(sp)+,d2-d7/a2-a6
	clr.w	d0
	swap	d0
gc_tail:
	move.w	d0,d1			; aqui d0 < 48
	lsr.w	#2,d1
	beq	gc_tb
	subq.w	#1,d1
gc_tl:
	move.l	(a0)+,(a1)+
	dbra	d1,gc_tl
gc_tb:
	and.w	#3,d0
	beq	gc_ret
	subq.w	#1,d0
gc_tbl:
	move.b	(a0)+,(a1)+
	dbra	d0,gc_tbl
gc_ret:
	rts
gc_bytes:
	move.b	(a0)+,(a1)+
	subq.l	#1,d0
	bne	gc_bytes
	rts
