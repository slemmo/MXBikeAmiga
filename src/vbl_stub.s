| Vertical blank interrupt server for MX Bike. Exec wants the server to
| return with the Z flag set so the other servers on the chain still run.
| d0/d1/a0/a1/a5/a6 are free to use here; the C code saves the rest.

	.text
	.globl	_vbl_stub
_vbl_stub:
	jsr	_vbl_handler
	moveq	#0,d0
	rts
