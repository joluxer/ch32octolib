/*
 * Startup code for CH32V003 / CH32X03x / CH32V00x with flash linked at its physical
 * address (0x08000000), see ch32v003_flash08.ld.
 *
 * Requires FUNCONF_OVERRIDE_STARTUP = 1, which removes InterruptVector and handle_reset
 * from ch32fun.c. Both are provided here.
 *
 * After reset the CPU fetches from 0x0, an alias of the flash. Slot 0 of the vector table
 * jumps PC-relative to handle_reset, which is therefore reached inside the alias. The
 * first instructions of handle_reset (trampoline) jump to the absolute link address of
 * the following code. From there on PC equals the link address, so PC-relative
 * addressing (la/auipc) and linker relaxation are valid.
 *
 * handle_reset is declared naked in ch32fun.h and consists of a single basic asm
 * statement, so the trampoline is the first code executed in handle_reset.
 */

#include "ch32fun.h"

#if !FUNCONF_OVERRIDE_STARTUP
#error "startup_ch32v003.c requires FUNCONF_OVERRIDE_STARTUP = 1"
#endif

#if !( defined( CH32V003 ) || defined( CH32X03x ) || defined( CH32V00x ) )
#error "startup_ch32v003.c supports CH32V003, CH32X03x and CH32V00x only"
#endif

#ifdef CPLUSPLUS
void __libc_init_array( void );
#endif

void handle_reset( void ) __attribute__((section(".text.handle_reset")));

#if FUNCONF_ISR_IN_RAM
	void Init()         __attribute__((naked)) __attribute((section(".init"))) __attribute((weak,alias("InitDefault"))) __attribute((naked));
	void InitDefault()  __attribute__((naked)) __attribute((section(".init"))) __attribute((naked));

#if !defined(FUNCONF_TINYVECTOR) || !FUNCONF_TINYVECTOR
	void InitDefault( void )
	{
		asm volatile( "\n\
		.align  2\n\
		.option   push;\n\
		.option   norvc;\n\
			j handle_reset\n\
		.option   pop;\n" );
	}
#else
	void InitDefault()   __attribute__((naked)) __attribute((section(".init"))) __attribute((weak,alias("handle_reset")));
#endif

	void InterruptVector()         __attribute__((naked)) __attribute((section(VECTOR_HANDLER_SECTION))) __attribute((weak,alias("InterruptVectorDefault"))) __attribute((naked));
	void InterruptVectorDefault()  __attribute__((naked)) __attribute((section(VECTOR_HANDLER_SECTION))) __attribute((naked));
	void InterruptVectorDefault( void )
	{
		asm volatile( DEFAULT_INTERRUPT_VECTOR_CONTENTS );
	}
#else
	void InterruptVector()         __attribute__((naked)) __attribute((section(".init"))) __attribute((weak,alias("InterruptVectorDefault"))) __attribute((naked));
	void InterruptVectorDefault()  __attribute__((naked)) __attribute((section(".init"))) __attribute((naked));

	void InterruptVectorDefault( void )
	{
		#if !defined(FUNCONF_TINYVECTOR) || !FUNCONF_TINYVECTOR
			asm volatile( DEFAULT_INTERRUPT_VECTOR_CONTENTS );
		#else
			asm volatile( "\n\
			.align  2\n\
			.option   push;\n\
			.option   norvc;\n\
			j handle_reset\n\
			.option   pop;\n" );
		#endif
	}
#endif

// The SysTick address in handle_reset is a literal, see there.
_Static_assert( SysTick_BASE == 0xE000F000, "SysTick_BASE does not match the literal in handle_reset" );

void handle_reset( void )
{
	// handle_reset is naked (ch32fun.h). GCC supports only basic asm in naked functions,
	// so the complete function body is one basic asm statement: no C code, no operands.
	asm volatile( "\n\
.option push\n\
.option norelax\n"
	// Trampoline: executed in the flash alias at 0x0. lui/jalr form the absolute link
	// address of label 1; norelax keeps the linker from turning them into a PC-relative
	// jal. The linker script asserts that these 8 bytes lie within the alias window.
"	lui t0, %hi(1f)\n\
	jalr zero, %lo(1f)(t0)\n\
1:\n\
	la gp, __global_pointer$\n\
.option pop\n\
	la sp, _eusrstack\n"
#if __GNUC__ > 10
".option arch, +zicsr\n"
#endif
	// Setup the interrupt vector, processor status and INTSYSCR.

#if FUNCONF_ENABLE_HPE	// Enabled nested and hardware (HPE) stack, since it's really good on the x035.
"	li a3, 0x1888\n\
	csrs mstatus, a3\n"
"	li a3, 0x0b\n\
	csrw 0x804, a3\n"
#else
"	li a0, 0x1880\n\
	csrw mstatus, a0\n"
#endif
#if !defined(FUNCONF_TINYVECTOR) || !FUNCONF_TINYVECTOR
"	la a3, InterruptVector\n\
	ori a3, a3, 3\n\
	csrw mtvec, a3\n"
#endif

	// Careful: Use registers to prevent overwriting of self-data.
	// This clears out BSS.
"	la a0, _sbss\n\
	la a1, _ebss\n\
	li a2, 0\n\
	bge a0, a1, 2f\n\
1:	sw a2, 0(a0)\n\
	addi a0, a0, 4\n\
	blt a0, a1, 1b\n\
2:"
	// This loads DATA from FLASH to RAM.
"	la a0, _data_lma\n\
	la a1, _data_vma\n\
	la a2, _edata\n\
1:	beq a1, a2, 2f\n\
	lw a3, 0(a0)\n\
	sw a3, 0(a1)\n\
	addi a0, a0, 4\n\
	addi a1, a1, 4\n\
	bne a1, a2, 1b\n\
2:\n"
#ifdef CPLUSPLUS
	// Call __libc_init_array function
"	call __libc_init_array\n"
#endif

	// SysTick->CTLR = 5 with FUNCONF_SYSTICK_USE_HCLK, otherwise 1.
	// 0xE000F000 is SysTick_BASE. In C, SysTick_BASE carries a cast and cannot be used in
	// the asm string; the _Static_assert above handle_reset checks the literal against it.
"	li a5, 0xE000F000\n"
#if defined( FUNCONF_SYSTICK_USE_HCLK ) && FUNCONF_SYSTICK_USE_HCLK
"	li a4, 5\n"
#else
"	li a4, 1\n"
#endif
"	sw a4, 0(a5)\n"

	// set mepc to be main as the root app.
"	la a5, main\n\
	csrw mepc, a5\n\
	mret\n" );
}
