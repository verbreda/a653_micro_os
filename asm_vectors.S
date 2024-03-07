.org 0
.text

.globl _boot
.globl _vector_table

.globl FIQInterrupt
.globl IRQInterrupt
.globl SErrorInterrupt
.globl SynchronousInterrupt

.org 0

.section .vectors, "a"

_vector_table:

.set	VBAR, _vector_table

.org VBAR
	b	_boot

.org (VBAR + 0x80)
	b	IRQInterruptHandler

.org (VBAR + 0x100)
	b	FIQInterrupt

.org (VBAR + 0x180)
	b	SErrorInterrupt


.org (VBAR + 0x200)
	b	SWIInterruptHandler

.org (VBAR + 0x280)
	b	IRQInterruptHandler

.org (VBAR + 0x300)
	b	FIQInterrupt

.org (VBAR + 0x380)
	b	SErrorInterrupt

.org (VBAR + 0x400)
	b	.

.org (VBAR + 0x480)
	b	.

.org (VBAR + 0x500)
	b	.

.org (VBAR + 0x580)
	b	.

.org (VBAR + 0x600)
	b	.

.org (VBAR + 0x680)
	b	.

.org (VBAR + 0x700)
	b	.

.org (VBAR + 0x780)
	b	.

.end
