// This file is loosely based on aappleby's GDBServer.

// Connect in with:
//   gdb-multiarch -ex "set osabi none" -ex "set debug remote 1" -ex "target extended-remote :3333" ./blink.elf 
//   gdb-multiarch -ex "set osabi none" -ex "target extended-remote :3333" ./blink.elf 
//
// "set osabi none": gdb-multiarch otherwise takes the ELF for a Linux program, and
// on RISC-V Linux it steps by setting a breakpoint on the next instruction (which
// here means rewriting a flash page per step). Bare-metal, it single-steps with
// the debug module.

#include "minichlink.h"
#include "chips.h"

#define MICROGDBSTUB_IMPLEMENTATION
#define MICROGDBSTUB_SOCKETS
#define MICROGDBSTUB_PORT 3333

#include "microgdbstub.h"

void SendReplyFull( const char * replyMessage );

///////////////////////////////////////////////////////////////////////////////
// Actual Chip Operations

// Several pieces from picorvd. https://github.com/aappleby/PicoRVD/
int shadow_running_state = 1;
int last_halt_reason = 5;
uint32_t backup_regs[33]; //0..15 + PC, or 0..32 + PC
int gdbasserting_break = 0;

// gdb controls the chip: from connecting until it detaches or the connection ends.
static int session_active = 0;

#define MAX_SOFTWARE_BREAKPOINTS 128
int num_software_breakpoints = 0;
uint8_t  software_breakpoint_type[MAX_SOFTWARE_BREAKPOINTS]; // 0 = not in use, 1 = 32-bit, 2 = 16-bit, 3 = erased, set again by RVFlashDone.
uint32_t software_breakpoint_addy[MAX_SOFTWARE_BREAKPOINTS];
uint32_t previous_word_at_breakpoint_address[MAX_SOFTWARE_BREAKPOINTS];

int IsGDBServerInShadowHaltState( void * dev ) { return !shadow_running_state; }

static int InternalClearFlashOfSoftwareBreakpoint( void * dev, int i );
static int InternalWriteBreakpointIntoAddress( void * v, int i );

#define MAX_MEMORY_REGIONS 8

struct MemoryRegion
{
	const char * type; // As in the memory map of gdb: "flash", "rom" or "ram"
	uint32_t start;
	uint32_t length;
};

static const struct RiscVChip_s * InternalGetChip( void * dev )
{
	struct InternalState * iss = (struct InternalState*)(((struct ProgrammerStructBase*)dev)->internal);
	if( iss->target_chip == NULL && MCF.DetermineChipType ) MCF.DetermineChipType( dev );
	return iss->target_chip;
}

// CH32 chips show the flash at 0x00000000, too. The flash controller needs the real address.
static uint32_t InternalRealFlashAddress( void * dev, uint32_t address )
{
	const struct RiscVChip_s * chip = InternalGetChip( dev );
	if( chip && chip->protocol == PROTOCOL_DEFAULT && ( address & 0xff000000 ) == 0 )
		address |= chip->flash_offset;
	return address;
}

static int InternalAddRegion( struct MemoryRegion * regions, int count, const char * type, uint32_t start, uint32_t length )
{
	if( length == 0 ) return count;
	regions[count].type = type;
	regions[count].start = start;
	regions[count].length = length;
	return count + 1;
}

// regions must have space for MAX_MEMORY_REGIONS entries. Returns the number of regions, 0 if the chip is unknown.
static int InternalGetMemoryRegions( void * dev, struct MemoryRegion * regions )
{
	struct InternalState * iss = (struct InternalState*)(((struct ProgrammerStructBase*)dev)->internal);
	const struct RiscVChip_s * chip = InternalGetChip( dev );
	int n = 0;

	if( !chip ) return 0;

	// The size from the chip info only covers the part of the flash that runs without wait states on some
	// chips (V20x, V30x), the size in the chip table is the whole flash.
	n = InternalAddRegion( regions, n, "flash", chip->flash_offset, chip->flash_size );

	if( chip->flash_offset != 0 )
	{
		// Alias of the flash, programs can be linked to this address, too.
		n = InternalAddRegion( regions, n, "flash", 0x00000000, iss->flash_size );
		// System memory: boot area, chip info (ID, flash size) and option bytes.
		n = InternalAddRegion( regions, n, "rom", chip->bootloader_offset,
			chip->options_offset + chip->options_size - chip->bootloader_offset );
	}
	else
	{
		n = InternalAddRegion( regions, n, "rom", chip->eeprom_offset, chip->eeprom_size );
		n = InternalAddRegion( regions, n, "rom", chip->bootloader_offset, chip->bootloader_size );
		n = InternalAddRegion( regions, n, "rom", chip->options_offset, chip->options_size );
	}

	n = InternalAddRegion( regions, n, "ram", iss->ram_base, iss->ram_size );
	n = InternalAddRegion( regions, n, "ram", 0x40000000, 0x20000000 ); // Peripherals
	n = InternalAddRegion( regions, n, "ram", 0xe0000000, 0x10000000 ); // Core peripherals
	return n;
}

int RVGetMemoryMap( void * dev, char * buffer, int size )
{
	struct InternalState * iss = (struct InternalState*)(((struct ProgrammerStructBase*)dev)->internal);
	struct MemoryRegion regions[MAX_MEMORY_REGIONS];
	int count = InternalGetMemoryRegions( dev, regions );
	int i;

	if( count == 0 )
	{
		fprintf( stderr, "Error: No memory map, the chip is unknown\n" );
		return -1;
	}

	int len = snprintf( buffer, size, "<?xml version=\"1.0\"?>"
		"<!DOCTYPE memory-map PUBLIC \"+//IDN gnu.org//DTD GDB Memory Map V1.0//EN\" \"http://sourceware.org/gdb/gdb-memory-map.dtd\">"
		"<memory-map>" );
	for( i = 0; i < count && len < size; i++ )
	{
		len += snprintf( buffer + len, size - len, "<memory type=\"%s\" start=\"0x%08x\" length=\"0x%x\">",
			regions[i].type, regions[i].start, regions[i].length );
		if( len < size && strcmp( regions[i].type, "flash" ) == 0 )
			len += snprintf( buffer + len, size - len, "<property name=\"blocksize\">0x%x</property>", iss->sector_size );
		if( len < size )
			len += snprintf( buffer + len, size - len, "</memory>" );
	}
	if( len < size )
		len += snprintf( buffer + len, size - len, "</memory-map>" );

	return ( len < size ) ? len : -1;
}

static int InternalIsReadOnly( void * dev, uint32_t address )
{
	struct MemoryRegion regions[MAX_MEMORY_REGIONS];
	int count = InternalGetMemoryRegions( dev, regions );
	int i;
	for( i = 0; i < count; i++ )
	{
		if( address - regions[i].start < regions[i].length )
			return strcmp( regions[i].type, "rom" ) == 0;
	}
	return 0;
}


void RVCommandPrologue( void * dev )
{
	if( !MCF.ReadCPURegister )
	{
		fprintf( stderr, "Error: Programmer does not support register reading\n" );
		exit( -5 );
	}

	MCF.WriteReg32( dev, DMABSTRACTAUTO, 0 );     // Disable autoexec.
	if( MCF.ReadAllCPURegisters( dev, backup_regs ) )
	{
		fprintf( stderr, "WARNING: failed to preserve registers\n" );
	}
	MCF.VoidHighLevelState( dev );
}

void RVCommandEpilogue( void * dev )
{
	MCF.WriteReg32( dev, DMABSTRACTAUTO, 0 );   // Disable autoexec.
	MCF.WriteAllCPURegisters( dev, backup_regs );
	MCF.VoidHighLevelState( dev );
	MCF.WriteReg32( dev, DMDATA0, 0 );
}

void RVCommandResetPart( void * dev , int mode)
{
	const int halt = mode == HALT_MODE_HALT_AND_RESET || mode == HALT_MODE_HALT_BUT_NO_RESET;
	// While gdb works with the halted chip, the registers of the program are only in the backup.
	const int registers_saved = session_active && !shadow_running_state;

	if( mode == HALT_MODE_RESUME && registers_saved )
		RVCommandEpilogue( dev );

	MCF.HaltMode( dev, mode );

	// The registers can only be accessed while the CPU is halted.
	if( !halt ) return;

	// A reset clears ebreakm in DCSR. Without it, ebreak raises an exception instead of halting the CPU.
	MCF.SetEnableBreakpoints( dev, 1, 0 );
	if( mode == HALT_MODE_HALT_AND_RESET || !registers_saved )
		RVCommandPrologue( dev );
}

// The number of CPU registers is only known for an identified chip. Without the setup of the interface, which
// resets the chip, it is not identified yet. The CPU must be halted.
static void InternalIdentifyChip( void * dev )
{
	struct InternalState * iss = (struct InternalState*)(((struct ProgrammerStructBase*)dev)->internal);
	uint32_t regs[8];
	int i;

	if( iss->target_chip != NULL || !MCF.DetermineChipType || !MCF.ReadCPURegister || !MCF.WriteCPURegister ) return;

	// Identifying the chip uses some of x8..x15, the program still needs them.
	for( i = 0; i < 8; i++ )
		if( MCF.ReadCPURegister( dev, 0x1008 + i, &regs[i] ) ) break;

	if( MCF.DetermineChipType( dev ) )
		fprintf( stderr, "Error: Could not identify the chip, debugging will not work\n" );

	while( --i >= 0 )
		MCF.WriteCPURegister( dev, 0x1008 + i, regs[i] );
}

void RVNetConnect( void * dev )
{
	// ??? Should we actually halt?
	MCF.HaltMode( dev, 5 );
	InternalIdentifyChip( dev );
	MCF.SetEnableBreakpoints( dev, 1, 0 );
	RVCommandPrologue( dev );
	shadow_running_state = 0;
	session_active = 1;
}

int RVSendGDBHaltReason( void * dev )
{ 
	char st[5];
	if( gdbasserting_break )
	{
		gdbasserting_break = 0;
		sprintf( st, "T%02x", 2 );
		SendReplyFull( st );
		return 0;
	}
	sprintf( st, "T%02x", last_halt_reason );
	SendReplyFull( st );
	return 0;
}

void RVNetPoll(void * dev )
{
	// After detaching, gdb can stay connected, but does not expect to hear about the chip.
	if( !session_active ) return;

	if( !MCF.ReadReg32 )
	{
		fprintf( stderr, "Error: Can't poll GDB because no ReadReg32 supported on this programmer\n" );
		return;
	}

	uint32_t status;
	if( MCF.ReadReg32( dev, DMSTATUS, &status ) )
	{
		fprintf( stderr, "Error: Could not get part status\n" );
		return;
	}
	int statusrunning = ((status & (1<<10)));
	
	static int laststatus;
	if( status != laststatus )
	{
		//printf( "DMSTATUS: %08x => %08x\n", laststatus, status );
		laststatus = status;
	}
	if( statusrunning != shadow_running_state )
	{
		// If was running but now is halted.
		if( statusrunning == 0 )
		{
			RVCommandPrologue( dev );
			last_halt_reason = 5;//((dscr>>6)&3)+5;
			RVSendGDBHaltReason( dev );
		}
		else
		{
			// this is the reply to 's' or 'c' packets.
			SendReplyFull( "OK" );
		}
		shadow_running_state = statusrunning;
	}
}

int RVGetNumRegisters( void * dev )
{
	struct InternalState * iss = (struct InternalState*)(((struct ProgrammerStructBase*)dev)->internal);
	return iss->nr_registers_for_debug;
}

int RVReadCPURegister( void * dev, int regno, uint32_t * regret )
{
	struct InternalState * iss = (struct InternalState*)(((struct ProgrammerStructBase*)dev)->internal);
	int nrregs = iss->nr_registers_for_debug;

	if( shadow_running_state )
	{
		MCF.HaltMode( dev, 5 );
		RVCommandPrologue( dev );
		shadow_running_state = 0;
	}

	if( nrregs == 16 )
	{
		if( regno == 32 ) regno = 16; // Hack - Make 32 also 16 for old GDBs.
		if( regno > 16 ) return 0; // Invalid register.
	}
	else
	{
		if( regno > nrregs ) return 0;
	}

	*regret = backup_regs[regno];
	return 0;
}


int RVWriteCPURegister( void * dev, int regno, uint32_t value )
{
	struct InternalState * iss = (struct InternalState*)(((struct ProgrammerStructBase*)dev)->internal);
	int nrregs = iss->nr_registers_for_debug;

	if( shadow_running_state )
	{
		MCF.HaltMode( dev, 5 );
		RVCommandPrologue( dev );
		shadow_running_state = 0;
	}

	if( nrregs == 16 )
	{
		if( regno == 32 ) regno = 16; // Hack - Make 32 also 16 for old GDBs.
		if( regno > 16 ) return 0; // Invalid register.
	}
	else
	{
		if( regno > nrregs ) return 0;
	}

	backup_regs[regno] = value;

	if( !MCF.WriteAllCPURegisters )
	{
		fprintf( stderr, "ERROR: MCF.WriteAllCPURegisters is not implemented on this platform\n" );
		return -99;
	}

	int r;
	if( ( r = MCF.WriteAllCPURegisters( dev, backup_regs ) ) )
	{
		fprintf( stderr, "Error: WriteAllCPURegisters failed (%d)\n", r );
		return r;
	}
	return 0;
}

int RVDebugExec( void * dev, enum HaltResetResumeType halt_reset_or_resume, int resume_from_other_address, uint32_t address )
{
	struct InternalState * iss = (struct InternalState*)(((struct ProgrammerStructBase*)dev)->internal);
	int nrregs = iss->nr_registers_for_debug;

	if( !MCF.HaltMode )
	{
		fprintf( stderr, "Error: Can't alter halt mode with this programmer.\n" );
		exit( -6 );
	}
	
	if( halt_reset_or_resume == HALT_TYPE_SINGLE_STEP )
	{
		MCF.SetEnableBreakpoints( dev, 1, 1 );
		RVCommandEpilogue( dev );
		MCF.HaltMode( dev, HALT_MODE_RESUME );
		MCF.HaltMode( dev, HALT_MODE_HALT_BUT_NO_RESET );
		RVCommandPrologue( dev );
		MCF.SetEnableBreakpoints( dev, 1, 0 );
		//printf( "STEP PC: %08x\n", backup_regs[iss->nr_registers_for_debug] );
		return 0;
	}

	// Special case halt_reset_or_resume = 4: Skip instruction and resume.
	if( halt_reset_or_resume == HALT_TYPE_CONTINUE_WITH_SIGNAL || halt_reset_or_resume == HALT_TYPE_CONTINUE )
	{
		// First see if we already know about this breakpoint
		int matchingbreakpoint = -1;
		// For this we want to advance PC.
		uint32_t exceptionptr = backup_regs[nrregs];
		uint32_t instruction = 0;

		int i;
		for( i = 0; i < MAX_SOFTWARE_BREAKPOINTS; i++ )
		{
			if( exceptionptr == software_breakpoint_addy[i] && software_breakpoint_type[i] )
			{
				matchingbreakpoint = i;
			}
		}

		if( matchingbreakpoint >= 0 )
		{
			// This is a known breakpoint.  Need to set it back.  Single Step.  Then continue.
			InternalClearFlashOfSoftwareBreakpoint( dev, matchingbreakpoint );
			MCF.SetEnableBreakpoints( dev, 1, 1 );
			InternalWriteBreakpointIntoAddress( dev, matchingbreakpoint );
		}
		else
		{
			// Unknown breakpoint (was originally in the firmware)
			// Just proceed past it.
			if( exceptionptr & 2 )
			{
				uint32_t part1, part2;
				MCF.ReadWord( dev, exceptionptr & ~3, &part1 );
				MCF.ReadWord( dev, (exceptionptr & ~3)+4, &part2 );
				instruction = (part1 >> 16) | (part2 << 16);
			}
			else
			{
				MCF.ReadWord( dev, exceptionptr, &instruction );
			}
			if( instruction == 0x00100073 )
				backup_regs[nrregs]+=4;
			else if( ( instruction & 0xffff ) == 0x9002 )
				backup_regs[nrregs]+=2;
			else
				; //No change, it is a normal instruction.

			if( halt_reset_or_resume == HALT_TYPE_CONTINUE_WITH_SIGNAL )
			{
				MCF.SetEnableBreakpoints( dev, 1, 1 );
			}
		}

		halt_reset_or_resume = HALT_MODE_RESUME;
	}

	if( shadow_running_state != ( halt_reset_or_resume >= HALT_TYPE_CONTINUE ) )
	{
		if( halt_reset_or_resume < HALT_TYPE_CONTINUE )
		{
			RVCommandPrologue( dev );
		}
		else
		{
			RVCommandEpilogue( dev );
		}

		MCF.HaltMode( dev, halt_reset_or_resume );
	}

	shadow_running_state = halt_reset_or_resume >= HALT_TYPE_CONTINUE;
	return 0;
}

int RVReadMem( void * dev, uint32_t memaddy, uint8_t * payload, int len )
{
	if( !MCF.ReadBinaryBlob )
	{
		fprintf( stderr, "Error: Can't alter halt mode with this programmer.\n" );
		exit( -6 );
	}
	int ret = MCF.ReadBinaryBlob( dev, memaddy, len, payload );
	//printf( "Read Mem: %08x %d\n", memaddy, len );
	//int i;
	//for( i = 0; i < len; i++ )
	//{
	//	printf( "%02x%c", payload[i], ((i&15)==15)?'\n':' ' );
	//}
	//printf( "\n" );
	if( ret < 0 )
	{
		fprintf( stderr, "Error reading binary blob at %08x\n", memaddy );
	}
	return ret;
}

static int InternalClearFlashOfSoftwareBreakpoint( void * dev, int i )
{
	int r;
	if( software_breakpoint_type[i] == 3 )
	{
		// Erased together with the program, there is nothing to restore.
		r = 0;
	}
	else if( software_breakpoint_type[i] == 1 )
	{
		//32-bit instruction
		r = MCF.WriteBinaryBlob( dev, software_breakpoint_addy[i], 4, (uint8_t*)&previous_word_at_breakpoint_address[i] );
	}
	else
	{
		//16-bit instruction
		r = MCF.WriteBinaryBlob( dev, software_breakpoint_addy[i], 2, (uint8_t*)&previous_word_at_breakpoint_address[i] );
	}

	return r;
}

static int InternalWriteBreakpointIntoAddress( void * dev, int i )
{
	int r;
	uint32_t address = software_breakpoint_addy[i];
	if( software_breakpoint_type[i] == 1 )
	{
		//32-bit instruction
		uint32_t ebreak = 0x00100073; // ebreak
		r = MCF.WriteBinaryBlob( dev, address, 4, (uint8_t*)&ebreak );
	}
	else
	{
		//16-bit instruction
		uint32_t ebreak = 0x9002; // c.ebreak
		r = MCF.WriteBinaryBlob( dev, address, 2, (uint8_t*)&ebreak );
	}
	return r;
}

static int InternalDisableBreakpoint( void * dev, int i )
{
	int r;
	r = InternalClearFlashOfSoftwareBreakpoint( dev, i );
	previous_word_at_breakpoint_address[i] = 0;
	software_breakpoint_type[i] = 0;
	software_breakpoint_addy[i] = 0;
	return r;
}

int RVHandleBreakpoint( void * dev, int set, uint32_t address )
{
	int i;
	int first_free = -1;
	for( i = 0; i < MAX_SOFTWARE_BREAKPOINTS; i++ )
	{
		if( software_breakpoint_type[i] && software_breakpoint_addy[i] == address )
			break;
		if( first_free < 0 && software_breakpoint_type[i] == 0 )
			first_free = i;
	}

	if( i != MAX_SOFTWARE_BREAKPOINTS )
	{
		// There is already a break slot here.
		if( !set )
		{
			InternalDisableBreakpoint( dev, i );
		}
		else
		{
			// Already set.
		}
	}
	else
	{
		if( first_free == -1 )
		{
			fprintf( stderr, "Error: Too many breakpoints\n" );
			return -1;
		}
		if( set )
		{
			if( InternalIsReadOnly( dev, address ) )
			{
				fprintf( stderr, "Error: No breakpoint possible at %08x, the memory is read-only\n", address );
				return -6;
			}
			i = first_free;
			uint32_t readval_at_addy;
			int r = MCF.ReadBinaryBlob( dev, address, 4, (uint8_t*)&readval_at_addy );
			if( r ) return -5;
			if( ( readval_at_addy & 3 ) == 3 ) // Check opcode LSB's.
			{
				// 32-bit instruction.
				software_breakpoint_type[i] = 1;
				software_breakpoint_addy[i] = address;
				previous_word_at_breakpoint_address[i] = readval_at_addy;
			}
			else
			{
				// 16-bit instructions
				software_breakpoint_type[i] = 2;
				software_breakpoint_addy[i] = address;
				previous_word_at_breakpoint_address[i] = readval_at_addy & 0xffff;
			}
			InternalWriteBreakpointIntoAddress( dev, i );
		}
		else
		{
			// Already unset.
		}
	}

	return 0;
}

int RVWriteRAM(void * dev, uint32_t memaddy, uint32_t length, uint8_t * payload )
{
	if( !MCF.WriteBinaryBlob )
	{
		fprintf( stderr, "Error: Can't alter halt mode with this programmer.\n" );
		exit( -6 );
	}

	if( !InternalGetChip( dev ) )
	{
		fprintf( stderr, "Error: Can't write to %08x, the chip is unknown\n", memaddy );
		return -1;
	}

	int r = MCF.WriteBinaryBlob( dev, memaddy, length, payload );

	return r;
}

int RVWriteFlash(void * dev, uint32_t memaddy, uint32_t length, uint8_t * payload )
{
	return RVWriteRAM( dev, InternalRealFlashAddress( dev, memaddy ), length, payload );
}

int RVErase( void * dev, uint32_t memaddy, uint32_t length )
{
	if( !MCF.Erase )
	{
		fprintf( stderr, "Error: Can't alter halt mode with this programmer.\n" );
		exit( -6 );
	}

	if( !InternalGetChip( dev ) )
	{
		fprintf( stderr, "Error: Can't erase %08x, the chip is unknown\n", memaddy );
		return -1;
	}

	memaddy = InternalRealFlashAddress( dev, memaddy );

	// The saved instructions of breakpoints in this area belong to the old program.
	int i;
	for( i = 0; i < MAX_SOFTWARE_BREAKPOINTS; i++ )
	{
		if( software_breakpoint_type[i] && InternalRealFlashAddress( dev, software_breakpoint_addy[i] ) - memaddy < length )
			software_breakpoint_type[i] = 3;
	}

	int r = MCF.Erase( dev, memaddy, length, 0 ); // 0 = not whole chip.
	return r;
}

int RVFlashDone( void * dev )
{
	// For gdb, breakpoints stay inserted while it loads a program. Set them again in the new program.
	int i;
	int ret = 0;
	for( i = 0; i < MAX_SOFTWARE_BREAKPOINTS; i++ )
	{
		if( software_breakpoint_type[i] == 3 )
		{
			software_breakpoint_type[i] = 0;
			if( RVHandleBreakpoint( dev, 1, software_breakpoint_addy[i] ) ) ret = -1;
		}
	}
	return ret;
}

// Remove everything the session left in the chip, then let it run.
// mode: HALT_MODE_RESUME to continue the program, HALT_MODE_REBOOT to start it again.
static void InternalEndSession( void * dev, int mode )
{
	// Detaching and closing the connection both end up here.
	if( !session_active ) return;
	session_active = 0;

	MCF.HaltMode( dev, 5 );
	// Removing breakpoints uses the registers of the CPU. If it was running until now, they are not saved yet.
	if( shadow_running_state )
	{
		RVCommandPrologue( dev );
	}
	MCF.SetEnableBreakpoints( dev, 0, 0 );

	int i;
	for( i = 0; i < MAX_SOFTWARE_BREAKPOINTS; i++ )
	{
		if( software_breakpoint_type[i]  )
		{
			InternalDisableBreakpoint( dev, i );
		}
	}

	RVCommandEpilogue( dev );
	MCF.HaltMode( dev, mode );
	shadow_running_state = 1;
}

void RVHandleDisconnect( void * dev )
{
	InternalEndSession( dev, HALT_MODE_RESUME );
}

void RVHandleGDBBreakRequest( void * dev )
{
	MCF.HaltMode( dev, 5 );
}

void RVHandleUnsolicitedGDBBreakRequest( void * dev )
{
	fprintf( stderr, "Invoke Unsolicited Break\n" );
	MCF.HaltMode( dev, 5 );
	gdbasserting_break = 1;
}

int PollGDBServer( void * dev )
{
	return MicroGDBPollServer( dev );
}

void ExitGDBServer( void * dev )
{
	MicroGDBExitServer( dev );
}


int SetupGDBServer( void * dev )
{
	return MicroGDBStubStartup( dev );
}

void RVHandleAttach( void * dev )
{
	if( !session_active ) RVNetConnect( dev );
}

void RVHandleKillRequest( void * dev )
{
	InternalEndSession( dev, HALT_MODE_REBOOT );
}


