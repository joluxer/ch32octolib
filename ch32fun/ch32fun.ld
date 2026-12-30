ENTRY( InterruptVector )

/*
 * CH32: The flash is linked at its own address, 0x08000000. After reset, the code starts in the
 * alias of the flash at 0x0 and leaves it with reset_trampoline (ch32fun.c).
 * CH5xx: The address of the flash is 0x0, there is no alias.
 *
 * The RAM of the chip (RAM_ORIGIN, RAM_LENGTH) is divided into regions, from bottom to top:
 * - RAM: the vector table with FUNCONF_ISR_IN_RAM, then data and BSS
 * - STACK: _stack_size bytes, the stack starts at the end of this region and grows down
 * - NOINIT: _noinit_size bytes at the end of the RAM, the startup code does not touch them
 */
MEMORY
{
#if TARGET_MCU_LD == 0 /* v00x */
	FLASH (rx) : ORIGIN = 0x08000000, LENGTH = 16K
	#define RAM_ORIGIN 0x20000000
	#define RAM_LENGTH 2K
#elif TARGET_MCU_LD == 1 /* v10x */
	#if MCU_PACKAGE == 1
		FLASH (rx) : ORIGIN = 0x08000000, LENGTH = 64K
		#define RAM_ORIGIN 0x20000000
		#define RAM_LENGTH 20K
	#elif MCU_PACKAGE == 2
		FLASH (rx) : ORIGIN = 0x08000000, LENGTH = 32K
		#define RAM_ORIGIN 0x20000000
		#define RAM_LENGTH 10K
	#else
		#error "Unknown MCU package"
	#endif
#elif TARGET_MCU_LD == 2 /* v20x */
	#if MCU_PACKAGE == 1
		FLASH (rx) : ORIGIN = 0x08000000, LENGTH = 64K
		EXT (rx) : ORIGIN = 0x08010000, LENGTH = 160K
		#define RAM_ORIGIN 0x20000000
		#define RAM_LENGTH 20K
	#elif MCU_PACKAGE == 2
		FLASH (rx) : ORIGIN = 0x08000000, LENGTH = 32K
		EXT (rx) : ORIGIN = 0x08008000, LENGTH = 192K
		#define RAM_ORIGIN 0x20000000
		#define RAM_LENGTH 10K
	#elif MCU_PACKAGE == 3
		FLASH (rx) : ORIGIN = 0x08000000, LENGTH = 128K
		EXT (rx) : ORIGIN = 0x08020000, LENGTH = 352K
		#define RAM_ORIGIN 0x20000000
		#define RAM_LENGTH 64K
	#elif MCU_PACKAGE == 4
		FLASH (rx) : ORIGIN = 0x08000000, LENGTH = 128K
		EXT (rx) : ORIGIN = 0x08020000, LENGTH = 96K
		#define RAM_ORIGIN 0x20000000
		#define RAM_LENGTH 64K
	#else
		#error "Unknown MCU package"
	#endif
#elif TARGET_MCU_LD == 3 /* v30x */
	#if MCU_PACKAGE == 1
		#if TARGET_MCU_MEMORY_SPLIT == 1
			FLASH (rx) : ORIGIN = 0x08000000, LENGTH = 224K
			#define RAM_ORIGIN 0x20000000
			#define RAM_LENGTH 96K
		#elif TARGET_MCU_MEMORY_SPLIT == 2
			FLASH (rx) : ORIGIN = 0x08000000, LENGTH = 256K
			#define RAM_ORIGIN 0x20000000
			#define RAM_LENGTH 64K
		#elif TARGET_MCU_MEMORY_SPLIT == 3
			FLASH (rx) : ORIGIN = 0x08000000, LENGTH = 288K
			#define RAM_ORIGIN 0x20000000
			#define RAM_LENGTH 32K
		#else
			FLASH (rx) : ORIGIN = 0x08000000, LENGTH = 192K
			#define RAM_ORIGIN 0x20000000
			#define RAM_LENGTH 128K
		#endif
	#elif MCU_PACKAGE == 2
		FLASH (rx) : ORIGIN = 0x08000000, LENGTH = 128K
		#define RAM_ORIGIN 0x20000000
		#define RAM_LENGTH 32K
	#else
		#error "Unknown MCU package"
	#endif
#elif TARGET_MCU_LD == 4 /* x03x */
	#if MCU_PACKAGE == 1
		FLASH (rx) : ORIGIN = 0x08000000, LENGTH = 62K
		#define RAM_ORIGIN 0x20000000
		#define RAM_LENGTH 20K
	#else
		#error "Unknown MCU package"
	#endif
#elif TARGET_MCU_LD == 5
	/* CH32V002 */
	FLASH (rx) : ORIGIN = 0x08000000, LENGTH = 16K
	#define RAM_ORIGIN 0x20000000
	#define RAM_LENGTH 4K
#elif TARGET_MCU_LD == 6
	/* CH32V005, CH32V004 */
	FLASH (rx) : ORIGIN = 0x08000000, LENGTH = 32K
	#define RAM_ORIGIN 0x20000000
	#define RAM_LENGTH 6K
#elif TARGET_MCU_LD == 7
	/* CH32V006, CH32V007 */
	FLASH (rx) : ORIGIN = 0x08000000, LENGTH = 62K
	#define RAM_ORIGIN 0x20000000
	#define RAM_LENGTH 8K
#elif TARGET_MCU_LD == 8
	/* CH582/3/4/5 */
	#if MCU_PACKAGE == 2 || MCU_PACKAGE == 3
		FLASH (rx) : ORIGIN = 0x00000000, LENGTH = 448K
		#define RAM_ORIGIN 0x20000000
		#define RAM_LENGTH 32K
	#elif MCU_PACKAGE == 4
		FLASH (rx) : ORIGIN = 0x00000000, LENGTH = 448K
		#define RAM_ORIGIN 0x20000000
		#define RAM_LENGTH 96K
	#elif MCU_PACKAGE == 5
		FLASH (rx) : ORIGIN = 0x00000000, LENGTH = 448K
		#define RAM_ORIGIN 0x20000000
		#define RAM_LENGTH 128K
	#else
		#error "Unknown MCU package"
	#endif
#elif TARGET_MCU_LD == 9
	/* CH591/2 */
	#if MCU_PACKAGE == 1
		FLASH (rx) : ORIGIN = 0x00000000, LENGTH = 192K
		#define RAM_ORIGIN 0x20000000
		#define RAM_LENGTH 26K
	#elif MCU_PACKAGE == 2
		FLASH (rx) : ORIGIN = 0x00000000, LENGTH = 448K
		#define RAM_ORIGIN 0x20000000
		#define RAM_LENGTH 26K
	#else
		#error "Unknown MCU package"
	#endif
#elif TARGET_MCU_LD == 10
	/* CH57x */
	#if MCU_PACKAGE == 0 || MCU_PACKAGE == 2
		FLASH (rx) : ORIGIN = 0x00000000, LENGTH = 240K
		#define RAM_ORIGIN 0x20000000
		#define RAM_LENGTH 12K
	#elif MCU_PACKAGE == 1
		FLASH (rx) : ORIGIN = 0x00000000, LENGTH = 192K
		#define RAM_ORIGIN 0x20003800
		#define RAM_LENGTH 18K
	#elif MCU_PACKAGE == 3
		FLASH (rx) : ORIGIN = 0x00000000, LENGTH = 448K
		#define RAM_ORIGIN 0x20003800
		#define RAM_LENGTH 18K
	#else
		#error "Unknown MCU package"
	#endif
#elif TARGET_MCU_LD == 11
	/* CH32H41x */
	#if MCU_PACKAGE == 1 || MCU_PACKAGE == 3
		/* Flash */
		FLASH (rx) : ORIGIN = 0x08000000, LENGTH = 960K
		/* ITCM V5F only */
		ITCM (xrw) : ORIGIN = 0x200A0000, LENGTH = 128K
		/* DTCM V5F only, used for V5F stack  */
		DTCM (xrw) : ORIGIN = 0x200C0000, LENGTH = 256K
		/* Shared RAM, end used for V3F Stack*/
		#define RAM_ORIGIN 0x20100000
		#define RAM_LENGTH 512K
	#elif MCU_PACKAGE == 2
		/* Flash */
		FLASH (rx) : ORIGIN = 0x08000000, LENGTH = 480K
		/* ITCM V5F only */
		ITCM (xrw) : ORIGIN = 0x200A0000, LENGTH = 128K
		/* DTCM V5F only, used for V5F stack */
		DTCM (xrw) : ORIGIN = 0x200C0000, LENGTH = 256K
		/* Shared RAM, end used for V3F Stack*/
		#define RAM_ORIGIN 0x20100000
		#define RAM_LENGTH 512K
	#else
		#error "Unknown MCU package"
	#endif
#else
	#error "Unknown MCU target"
#endif

	RAM (xrw)   : ORIGIN = RAM_ORIGIN, LENGTH = RAM_LENGTH - _noinit_size - _stack_size
	STACK (rw)  : ORIGIN = RAM_ORIGIN + RAM_LENGTH - _noinit_size - _stack_size, LENGTH = _stack_size
	NOINIT (rw) : ORIGIN = RAM_ORIGIN + RAM_LENGTH - _noinit_size, LENGTH = _noinit_size
}

/*
 * Bytes reserved for the stack. Set it in your project with -Wl,--defsym=_stack_size=<bytes>.
 * Default: 1/8 of the RAM, at least 128 and at most 2048 bytes.
 */
_stack_size = DEFINED( _stack_size ) ? _stack_size : MAX( 128, MIN( 2048, RAM_LENGTH / 8 ) );

/*
 * Bytes reserved for the section .noinit. Set it in your project with -Wl,--defsym=_noinit_size=<bytes>.
 * Default: 0. The size is rounded up to 16 bytes, the alignment of the stack below.
 */
_noinit_size = DEFINED( _noinit_size ) ? ALIGN( _noinit_size, 16 ) : 0;

SECTIONS
{
		.init :
		{ 
			_sinit = .;
			. = ALIGN(4);
			KEEP(*(SORT_NONE(.init)))
			. = ALIGN(4);
			/* The reset code directly follows the vector table. */
			*(.text.reset_trampoline)
			*(.text.handle_reset)
			. = ALIGN(4);
			_einit = .;
		} >FLASH AT>FLASH

		/*
		 * Vector table with FUNCONF_ISR_IN_RAM, otherwise empty. mtvec needs an alignment of 1 KB. The
		 * table has to stay the first section in RAM: the start of the RAM is aligned, no gap is needed.
		 */
		.ram_vector_table :
		{
			_vector_table_vma_start = .;
			KEEP(*(.ram_vector_table))
			. = ALIGN(4);
			_vector_table_vma_end = .;
		} >RAM AT>FLASH
		_vector_table_lma = LOADADDR( .ram_vector_table );
		ASSERT( ( _vector_table_vma_start & 0x3ff ) == 0, "The vector table in RAM is not aligned to 1 KB" )

#if TARGET_MCU_LD == 8 || TARGET_MCU_LD == 9 || TARGET_MCU_LD == 10
		.highcodelalign : 
		{       
			. = ALIGN(4);
			PROVIDE(_highcode_lma = .); 
		} >FLASH AT>FLASH 
		
		.highcode :
		{
			. = ALIGN(4);
			PROVIDE(_highcode_vma_start = .);
			*(.highcode*)
			. = ALIGN(4);
			PROVIDE(_highcode_vma_end = .);
		} >RAM AT>FLASH
#endif

#if TARGET_MCU_LD == 11
		.itcmalign :
		{
			. = ALIGN(4);
			PROVIDE(_itcm_lma = .);
		} >FLASH AT>FLASH

		.itcm :
		{
			. = ALIGN(4);
			PROVIDE(_itcm_vma_start = .);
			*(.itcm*)
			. = ALIGN(4);
			PROVIDE(_itcm_vma_end = .);
		} >ITCM AT>FLASH

		.dtcmalign :
		{
			. = ALIGN(4);
			PROVIDE(_dtcm_lma = .);
		} >FLASH AT>FLASH

		.dtcm :
		{
			. = ALIGN(4);
			PROVIDE(_dtcm_vma_start = .);
			*(.dtcm*)
			. = ALIGN(4);
			PROVIDE(_dtcm_vma_end = .);
		} >DTCM AT>FLASH
#endif
		.text :
		{
			. = ALIGN(4);
			*(.text)
			*(.text.*)
			*(.rodata)
			*(.rodata*)
			*(.gnu.linkonce.t.*)
			. = ALIGN(4);
		} >FLASH AT>FLASH 

		.fini :
		{
			KEEP(*(SORT_NONE(.fini)))
			. = ALIGN(4);
		} >FLASH AT>FLASH

		PROVIDE( _etext = . );
		PROVIDE( _eitcm = . );  

		.preinit_array :
		{
			PROVIDE_HIDDEN (__preinit_array_start = .);
			KEEP (*(.preinit_array))
			PROVIDE_HIDDEN (__preinit_array_end = .);
		} >FLASH AT>FLASH 
	
		.init_array :
		{
			PROVIDE_HIDDEN (__init_array_start = .);
			KEEP (*(SORT_BY_INIT_PRIORITY(.init_array.*) SORT_BY_INIT_PRIORITY(.ctors.*)))
			KEEP (*(.init_array EXCLUDE_FILE (*crtbegin.o *crtbegin?.o *crtend.o *crtend?.o ) .ctors))
			PROVIDE_HIDDEN (__init_array_end = .);
		} >FLASH AT>FLASH 
	
		.fini_array :
		{
			PROVIDE_HIDDEN (__fini_array_start = .);
			KEEP (*(SORT_BY_INIT_PRIORITY(.fini_array.*) SORT_BY_INIT_PRIORITY(.dtors.*)))
			KEEP (*(.fini_array EXCLUDE_FILE (*crtbegin.o *crtbegin?.o *crtend.o *crtend?.o ) .dtors))
			PROVIDE_HIDDEN (__fini_array_end = .);
		} >FLASH AT>FLASH 
	
		.ctors :
		{
			/* gcc uses crtbegin.o to find the start of
				 the constructors, so we make sure it is
				 first.  Because this is a wildcard, it
				 doesn't matter if the user does not
				 actually link against crtbegin.o; the
				 linker won't look for a file to match a
				 wildcard.  The wildcard also means that it
				 doesn't matter which directory crtbegin.o
				 is in.  */
			KEEP (*crtbegin.o(.ctors))
			KEEP (*crtbegin?.o(.ctors))
			/* We don't want to include the .ctor section from
				 the crtend.o file until after the sorted ctors.
				 The .ctor section from the crtend file contains the
				 end of ctors marker and it must be last */
			KEEP (*(EXCLUDE_FILE (*crtend.o *crtend?.o ) .ctors))
			KEEP (*(SORT(.ctors.*)))
			KEEP (*(.ctors))
		} >FLASH AT>FLASH 
	
		.dtors :
		{
			KEEP (*crtbegin.o(.dtors))
			KEEP (*crtbegin?.o(.dtors))
			KEEP (*(EXCLUDE_FILE (*crtend.o *crtend?.o ) .dtors))
			KEEP (*(SORT(.dtors.*)))
			KEEP (*(.dtors))
		} >FLASH AT>FLASH 

		.dalign :
		{
			. = ALIGN(4);
			PROVIDE(_data_vma = .);
		} >RAM AT>FLASH  

		.dlalign :
		{
			. = ALIGN(4); 
			PROVIDE(_data_lma = .);
		} >FLASH AT>FLASH

		.data :
		{
			. = ALIGN(4);
			__global_pointer$ = . + 0x3fc; /* This gets set in the startup code.  This allows -mrelax'd code to be smaller by acting as a sort of quick reference in the gp register. */
			*(.gnu.linkonce.r.*)
			*(.data .data.*)
			*(.gnu.linkonce.d.*)
			. = ALIGN(8);
			*(.sdata .sdata.*)
			*(.sdata2*)
			*(.gnu.linkonce.s.*)
			. = ALIGN(8);
			*(.srodata.cst16)
			*(.srodata.cst8)
			*(.srodata.cst4)
			*(.srodata.cst2)
			*(.srodata .srodata.*)
			. = ALIGN(4);
			PROVIDE( _edata = .);
		} >RAM AT>FLASH

		.bss :
		{
			. = ALIGN(4);
			PROVIDE( _sbss = .);
			*(.sbss*)
			*(.gnu.linkonce.sb.*)
			*(.bss*)
			*(.gnu.linkonce.b.*)    
			*(COMMON*)
			. = ALIGN(4);
			PROVIDE( _ebss = .);
		} >RAM

#if TARGET_MCU_LD == 10 && (MCU_PACKAGE == 1 || MCU_PACKAGE == 3)
	/* CH571/CH573 DMA quirk
	 	DMA peripherals on the CH571/3 only use the low 14 bits of the address
		The high 18 bits are assumed to be 0x20004000,
		yet RAM spans 0x20003800 - 0x20007FFF (18 kB)
		Thus the lower 2K of RAM are not accessible to the DMA peripherals
		Here we create a special .dma_safe segment guaranteed to be above 0x20004000.
		To avoid unnecessary padding, this should be the last segment.
	*/

	/* Force this to be the higher of 0x20004000 and end of previous */
	/* Mark it NOLOAD so it doesn't occupy any flash space */
		.dma_safe MAX(ORIGIN(RAM) + 0x800, .) (NOLOAD) :
		{
			. = ALIGN(4);
			PROVIDE( _sdma_safe = .);
			*(.dma_safe*)
			. = ALIGN(4);
			PROVIDE( _edma_safe = .);
		} >RAM

		PROVIDE( _end = _edma_safe);
#else 
		PROVIDE( _end = _ebss);
#endif

		PROVIDE( end = . );

		.stack (NOLOAD) :
		{
			_stack_bottom = .;
			. += LENGTH(STACK);
			_stack_top = .;
		} >STACK

		.noinit (NOLOAD) :
		{
			*(.noinit .noinit.*)
		} >NOINIT

#if TARGET_MCU_LD == 11
		PROVIDE( _v3f_stack = _stack_top );
		PROVIDE( _v5f_stack = ORIGIN(DTCM) + LENGTH(DTCM));
#else
		PROVIDE( _eusrstack = _stack_top );
#endif

#if TARGET_MCU_LD == 2 /* v20x */
		.storage :
		{
			. = ALIGN(4);
			*(.storage)
			*(.storage.*)
			*(.external)
			*(.external.*)
			. = ALIGN(4);
		} >EXT AT>EXT
#endif


		/DISCARD/ : {
			*(.note .note.*)
			*(.eh_frame .eh_frame.*)
			*(.comment .comment.*)
			*(.ARM.extab* .gnu.linkonce.armextab.*)
			*(.ARM.exidx*)
		}
}
