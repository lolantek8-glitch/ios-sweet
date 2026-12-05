/*
 * sweet boot shim entry: arm64 Linux Image header so Qualcomm ABL treats
 * us like a kernel. ABL enters at EL1, MMU/D-cache off, x0 = DTB pointer.
 */
/*
 * merlin: if the MediaTek ATF entered us at EL2, drop to EL1 the way Linux
 * does: AArch64 EL1, timers and GIC sysregs open to EL1, no traps.
 */
.macro drop_el2 target
	mrs	x1, currentel
	cmp	x1, #(2 << 2)
	b.ne	\target
	mov	x1, #(1 << 31)		/* HCR_EL2.RW: EL1 is AArch64 */
	msr	hcr_el2, x1
	mov	x1, #3			/* CNTHCTL_EL2: EL1PCTEN | EL1PCEN */
	msr	cnthctl_el2, x1
	msr	cntvoff_el2, xzr
	/* like Linux el2_setup: no FP/SIMD, sysreg or debug traps to EL2 */
	mov	x1, #0x33ff		/* CPTR_EL2: RES1 bits, TFP=0, TCPAC=0 */
	msr	cptr_el2, x1
	msr	hstr_el2, xzr
	mrs	x1, pmcr_el0		/* MDCR_EL2.HPMN = all counters to EL1 */
	ubfx	x1, x1, #11, #5
	msr	mdcr_el2, x1
	mrs	x1, midr_el1		/* EL1 reads of MIDR/MPIDR see these */
	msr	vpidr_el2, x1
	mrs	x1, mpidr_el1
	msr	vmpidr_el2, x1
	mrs	x1, icc_sre_el2
	orr	x1, x1, #0xf		/* SRE | DFB | DIB | Enable (EL1 may use SRE) */
	msr	icc_sre_el2, x1
	isb
	msr	vttbr_el2, xzr
	mov	x1, #0x0800		/* SCTLR_EL1 RES1 bits off, MMU off */
	movk	x1, #0x30d0, lsl #16
	msr	sctlr_el1, x1
	mov	x1, #0x3c5		/* EL1h, DAIF masked */
	msr	spsr_el2, x1
	adr	x1, \target
	msr	elr_el2, x1
	eret
.endm

	.section .text.head, "ax"
	.globl _head
_head:
	b	_start			/* code0 */
	.long	0			/* code1 */
	.quad	0x80000			/* text_offset: MTK LK loads at base + text_offset, jumps to 0x40080000 */
	.quad	_end			/* image_size (linked at 0) */
	.quad	0xa			/* flags: LE, 4K pages, place anywhere */
	.quad	0			/* res2 */
	.quad	0			/* res3 */
	.quad	0			/* res4 */
	.ascii	"ARM\x64"		/* magic */
	.long	0			/* res5 (PE offset) */

	.text
	.globl _start
_start:
	msr	daifset, #0xf
	mov	x19, x0			/* DTB pointer from LK */
#ifdef PROBE_RESET
	/* bisect: do we get control at all? PSCI SYSTEM_RESET touches no memory */
	mov	x0, #0x0009
	movk	x0, #0x8400, lsl #16
	smc	#0
	/* no PSCI reset? TOPRGU software reset (WDT_SWRST = 0x1209) */
	mov	x1, #0x7014
	movk	x1, #0x1000, lsl #16
	mov	w2, #0x1209
	str	w2, [x1]
	dsb	sy
#endif
	/* first sign of life: paint LK's 3 framebuffers white (0x7cdb0000 + 3 x 0x9d4000) */
	mov	x1, #0x0000
	movk	x1, #0x7cdb, lsl #16
	mov	x2, #0xc000
	movk	x2, #0x7eb2, lsl #16
	mov	x3, #-1
9:	str	x3, [x1], #8
	cmp	x1, x2
	b.lo	9b
	dsb	sy
	mrs	x1, currentel
	lsr	x1, x1, #2
	adr	x2, el_entry
	str	x1, [x2]
	drop_el2 1f
1:
	msr	spsel, #1
	adr	x1, _stack_top
	mov	sp, x1
	adr	x1, vectors
	msr	vbar_el1, x1
	isb
	/* zero .bss */
	adr	x1, _bss_start
	adr	x2, _bss_end
1:	cmp	x1, x2
	b.hs	2f
	str	xzr, [x1], #8
	b	1b
2:	mov	x0, x19
	bl	shim_main
3:	wfe
	b	3b

	.data
	.balign	8
	.globl el_entry
el_entry:
	.quad	0
	.text

/* PSCI CPU_ON target. x0 = context id = cpu index (1..7). */
	.globl secondary_entry
secondary_entry:
	msr	daifset, #0xf
	mov	x19, x0
	drop_el2 5f
5:	mov	x0, x19
	msr	spsel, #1
	adr	x1, _sec_stacks
	add	x1, x1, x0, lsl #12
	add	x1, x1, #0x1000
	mov	sp, x1
	adr	x1, vectors
	msr	vbar_el1, x1
	isb
	bl	secondary_main
4:	wfe
	b	4b

/*
 * Exception vectors. Each slot stashes x29/x30, loads its slot number
 * and jumps to the common path, which saves x0-x28 and calls
 * exc_handler(slot, regs). IRQs return; everything else ends in the
 * on-screen panic.
 */
.macro vent slot
	.balign	0x80
	stp	x29, x30, [sp, #-16]!
	mov	x29, #\slot
	b	exc_common
.endm

	.balign	0x800
	.globl vectors
vectors:
	vent 0
	vent 1
	vent 2
	vent 3
	vent 4
	vent 5
	vent 6
	vent 7
	vent 8
	vent 9
	vent 10
	vent 11
	vent 12
	vent 13
	vent 14
	vent 15

exc_common:
	sub	sp, sp, #(30 * 8)
	stp	x0, x1, [sp, #0]
	stp	x2, x3, [sp, #16]
	stp	x4, x5, [sp, #32]
	stp	x6, x7, [sp, #48]
	stp	x8, x9, [sp, #64]
	stp	x10, x11, [sp, #80]
	stp	x12, x13, [sp, #96]
	stp	x14, x15, [sp, #112]
	stp	x16, x17, [sp, #128]
	stp	x18, x19, [sp, #144]
	stp	x20, x21, [sp, #160]
	stp	x22, x23, [sp, #176]
	stp	x24, x25, [sp, #192]
	stp	x26, x27, [sp, #208]
	str	x28, [sp, #224]
	mov	x0, x29
	mov	x1, sp
	bl	exc_handler
	ldp	x0, x1, [sp, #0]
	ldp	x2, x3, [sp, #16]
	ldp	x4, x5, [sp, #32]
	ldp	x6, x7, [sp, #48]
	ldp	x8, x9, [sp, #64]
	ldp	x10, x11, [sp, #80]
	ldp	x12, x13, [sp, #96]
	ldp	x14, x15, [sp, #112]
	ldp	x16, x17, [sp, #128]
	ldp	x18, x19, [sp, #144]
	ldp	x20, x21, [sp, #160]
	ldp	x22, x23, [sp, #176]
	ldp	x24, x25, [sp, #192]
	ldp	x26, x27, [sp, #208]
	ldr	x28, [sp, #224]
	add	sp, sp, #(30 * 8)
	ldp	x29, x30, [sp], #16
	eret
