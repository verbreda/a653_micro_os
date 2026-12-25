.global _prestart
.global _boot

.global __el3_stack
.global __el2_stack
.global __el1_stack
.global __el0_stack
.global _vector_table

.set EL3_stack,		__el3_stack
.set EL2_stack,		__el2_stack
.set EL1_stack,		__el1_stack
.set EL0_stack,		__el0_stack
.set vector_base,	_vector_table

.section .boot,"ax"

_prestart:
_boot:
    //Read the multiprocessor afinity register
    mrs      x0, MPIDR_EL1
    //Mask off all cores except the first
    and      x0, x0, #0xFF
    //Only continue if it is core 0
    cbz      x0, Core0Continue

NotCore0Forever:
    wfi
    b        NotCore0Forever

Core0Continue:
    //Check if we are in EL 1
    mrs	x0, currentEL
    cmp	x0, #0b1000

    beq InEl2
    blo InEl1

InEl3:
    /* Enter non-secure EL2h, then drop to EL1 in InEl2. */
    mov     x0, #(1 << 0)            // SCR_EL3.NS = 1
    orr     x0, x0, #(1 << 10)       // SCR_EL3.RW = 1 (EL2 is AArch64)
    msr     scr_el3, x0
    adr     x0, InEl2
    msr     elr_el3, x0
    mov     x0, #0x3C9               // EL2h, interrupts masked
    msr     spsr_el3, x0
    eret

InEl2:
    mov     x0, #(1 << 31)           // HCR_EL2.RW = 1 (EL1 is AArch64)
    msr     hcr_el2, x0
    msr     cptr_el2, xzr            // Allow EL1 FPU/SIMD instructions
    mov     x0, #3                   // CNTHCTL_EL2: EL1PCTEN=1, EL1PCEN=1
    msr     cnthctl_el2, x0
    msr     cntvoff_el2, xzr         // Virtual counter offset = 0
    adr     x0, InEl1
    msr     elr_el2, x0
    mov     x0, #0x3C5               // EL1h, interrupts masked
    msr     spsr_el2, x0
    eret

InEl1:
    b	InitEL1

InitEL1:

    /*Set vector table base address*/
    ldr	x1, =vector_base
    msr	VBAR_EL1,x1

    //Do not trap instructions that try to access SIMD or floating point registers
    //from EL0 or EL1
    mrs    x1, CPACR_EL1
    mov    x0, #(3 << 20)
    orr    x0, x1, x0
    msr    CPACR_EL1, x0

    //Enable debug exceptions
    msr     DAIFClr, #9

    isb

    /* Define handler stack (SP_EL1) and initial task stack (SP_EL0). */
    ldr  x2, =EL1_stack
    mov  sp, x2
    ldr  x2, =EL0_stack
    msr  sp_el0, x2

    /* Disable MMU first */
    mov	x1,#0x0
    msr     SCTLR_EL1, x1
    isb

    TLBI    VMALLE1

    ic      IALLU                  	//; Invalidate I cache to PoU
    bl 	invalidate_dcaches
    dsb	 sy
    isb

    bl 	 _startup		//jump to start

error: 	b	error


invalidate_dcaches:

    dmb     ISH
    mrs     x0, CLIDR_EL1          //; x0 = CLIDR
    ubfx    w2, w0, #24, #3        //; w2 = CLIDR.LoC
    cmp     w2, #0                 //; LoC is 0?
    b.eq    invalidateCaches_end   //; No cleaning required and enable MMU
    mov     w1, #0                 //; w1 = level iterator

invalidateCaches_flush_level:
    add     w3, w1, w1, lsl #1     //; w3 = w1 * 3 (right-shift for cache type)
    lsr     w3, w0, w3             //; w3 = w0 >> w3
    ubfx    w3, w3, #0, #3         //; w3 = cache type of this level
    cmp     w3, #2                 //; No cache at this level?
    b.lt    invalidateCaches_next_level

    lsl     w4, w1, #1
    msr     CSSELR_EL1, x4         //; Select current cache level in CSSELR
    isb                            //; ISB required to reflect new CSIDR
    mrs     x4, CCSIDR_EL1         //; w4 = CSIDR

    ubfx    w3, w4, #0, #3
    add    	w3, w3, #2             //; w3 = log2(line size)
    ubfx    w5, w4, #13, #15
    ubfx    w4, w4, #3, #10        //; w4 = Way number
    clz     w6, w4                 //; w6 = 32 - log2(number of ways)

invalidateCaches_flush_set:
    mov     w8, w4                 //; w8 = Way number
invalidateCaches_flush_way:
    lsl     w7, w1, #1             //; Fill level field
    lsl     w9, w5, w3
    orr     w7, w7, w9             //; Fill index field
    lsl     w9, w8, w6
    orr     w7, w7, w9             //; Fill way field
    dc      CISW, x7               //; Invalidate by set/way to point of coherency
    subs    w8, w8, #1             //; Decrement way
    b.ge    invalidateCaches_flush_way
    subs    w5, w5, #1             //; Descrement set
    b.ge    invalidateCaches_flush_set

invalidateCaches_next_level:
    add     w1, w1, #1             //; Next level
    cmp     w2, w1
    b.gt    invalidateCaches_flush_level

invalidateCaches_end:
    ret

.end
