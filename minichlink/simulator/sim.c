// Simulator to test minichlink with a real gdb, without hardware.
//
// It replaces libusb and contains, from top to bottom:
//   WCH-LinkE: USB commands to connect, disconnect, and to access the debug module
//   Debug module of the QingKe V2A, as far as minichlink uses it
//   RV32EC core, without interrupts
//   Flash controller of the CH32V003: page and mass erase, page programming
//
// Time only passes with the accesses of the programmer to the debug module.
//
// Environment:
//   SIM_PROGRAM        raw binary for the flash
//   SIM_LOG            print every resume
//   SIM_NO_CHIP        the LinkE does not find a chip
//   SIM_CONNECT_HALTS  the LinkE halts the chip when it connects

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "minichlink.h"
#include <libusb.h>
#include "chips.h"
typedef uint32_t u;
typedef int32_t s;
static uint8_t fl[16384], ram[2048], pbuf[64];
static u pbase = ~0u, fctl = 0x8080, faddr;
static u x[32], pc, dpc, dcsr = 3, mst, mtvec, mepc, mcause, csrx[4096];
static int halted = 0;
static u data[2], pb[8], aauto, cmderr, dmctl;
static unsigned long cyc;
static u per[0x10000];
static int err;
static int LOG;
static void flw( u a, u v )
{
	if ( a == 0x40022004 || a == 0x40022008 || a == 0x40022024 || a == 0x40022028 )
	{
		if ( v == 0xCDEF89AB )
			fctl &= ~0x8080;
		return;
	}
	if ( a == 0x40022014 )
	{
		faddr = v;
		return;
	}
	if ( a == 0x40022010 )
	{
		u st = v & 0x40;
		if ( v & 0x80000 )
		{
			memset( pbuf, 0xff, 64 );
			pbase = ~0u;
		}
		if ( st )
		{
			if ( v & 4 )
				memset( fl, 255, sizeof fl );
			else if ( v & 0x20000 )
				memset( fl + ( faddr & 0x3fc0 ), 255, 64 );
			else if ( v & 2 )
				memset( fl + ( faddr & 0x3c00 ), 255, 1024 );
			else if ( v & 0x10000 )
			{
				u b = faddr & 0x3fc0;
				for ( int i = 0; i < 64; i++ )
					fl[b + i] &= pbuf[i];
				memset( pbuf, 255, 64 );
			}
		}
		fctl = ( v & ~0x8080 & ~0x40 ) | ( v & 0x80 ? 0x8080 : 0 );
	}
}
static u rd( u a, int n )
{
	u v = 0;
	uint8_t *p = 0;
	if ( a < 16384 )
		p = fl + a;
	else if ( a >= 0x08000000 && a < 0x08004000 )
		p = fl + a - 0x08000000;
	else if ( a >= 0x20000000 && a < 0x20000800 )
		p = ram + a - 0x20000000;
	if ( p )
	{
		memcpy( &v, p, n );
		return v;
	}
	if ( a >= 0xe00000f4 && a < 0xe00000fc )
	{
		return data[( a - 0xe00000f4 ) / 4] >> ( ( a & 3 ) * 8 );
	}
	if ( ( a & ~3 ) == 0xe000f008 )
		return cyc;
	if ( ( a & ~3 ) == 0xe000f004 )
		return 1;
	if ( a >= 0x1ffff000 && a < 0x20000000 )
	{
		return ( a & ~3 ) == 0x1ffff7e0 ? 16 : 0xffffffff;
	}
	if ( ( a >> 16 ) == 0x4002 || ( a >> 16 ) == 0x4001 || ( a >> 16 ) == 0x4000 )
	{
		if ( ( a & ~3 ) == 0x40022010 )
			return fctl;
		if ( ( a & ~3 ) == 0x4002200c )
			return 0;
		u k = ( a & 0x3ffff ) >> 2;
		static u pp[0x10000];
		v = per[k & 0xffff];
		if ( ( a & ~3 ) == 0x40021000 )
			v |= 0x02020002;
		if ( ( a & ~3 ) == 0x40021004 )
			v = ( v & ~0xc ) | ( ( v & 3 ) << 2 );
		return v >> ( ( a & 3 ) * 8 );
	}
	if ( ( a >> 28 ) == 0xe )
		return 0;
	err = 1;
	return 0;
}
static void wr( u a, u v, int n )
{
	if ( a >= 0x20000000 && a < 0x20000800 )
	{
		memcpy( ram + a - 0x20000000, &v, n );
		return;
	}
	if ( a >= 0xe00000f4 && a < 0xe00000fc )
	{
		u i = ( a - 0xe00000f4 ) / 4, sh = ( a & 3 ) * 8, m = n == 4 ? ~0u : ( ( 1u << ( n * 8 ) ) - 1 ) << sh;
		data[i] = ( data[i] & ~m ) | ( ( v << sh ) & m );
		return;
	}
	if ( ( a >= 0x08000000 && a < 0x08004000 ) )
	{
		memcpy( pbuf + ( a & 63 & ~( n - 1 ) ), &v, n );
		return;
	}
	if ( ( a >> 8 ) == 0x400220 )
	{
		flw( a, v );
		return;
	}
	if ( ( a >> 18 ) == ( 0x40000000 >> 18 ) )
	{
		per[( ( a & 0x3ffff ) >> 2 ) & 0xffff] = v;
		return;
	}
	if ( ( a >> 28 ) == 0xe )
		return;
	err = 1;
}
static u csrr( u c )
{
	switch ( c )
	{
	case 0x300:
		return mst;
	case 0x305:
		return mtvec;
	case 0x341:
		return mepc;
	case 0x342:
		return mcause;
	case 0x7b0:
		return dcsr;
	case 0x7b1:
		return dpc;
	}
	return csrx[c];
}
static void csrw( u c, u v )
{
	switch ( c )
	{
	case 0x300:
		mst = v;
		break;
	case 0x305:
		mtvec = v;
		break;
	case 0x341:
		mepc = v;
		break;
	case 0x342:
		mcause = v;
		break;
	case 0x7b0:
		dcsr = ( dcsr & 0x1c0 ) | ( v & ~0x1c0 );
		break;
	case 0x7b1:
		dpc = v;
		break;
	default:
		csrx[c] = v;
	}
}
static s sx( u v, int b )
{
	return (s)( v << ( 32 - b ) ) >> ( 32 - b );
}
#define B( i, h, l ) ( ( ( i ) >> ( l ) ) & ( ( 1u << ( ( h ) - ( l ) + 1 ) ) - 1 ) )
static void trap( u c, u p )
{
	mcause = c;
	mepc = p;
	u b = mtvec & ~3;
	pc = ( mtvec & 3 ) == 3 ? rd( b + ( c & 31 ) * 4, 4 ) : ( mtvec & 1 ) ? b : b;
	if ( LOG++ < 5 )
		fprintf( stderr, "SIM: TRAP cause %u at %08x -> %08x\n", c, p, pc );
}
// Execute one instruction, from the program buffer if prog is set. Returns 1 for ebreak, 2 for an illegal instruction
// in the program buffer.
static int step( const u *prog, u *pi )
{
	u a = prog ? *pi : pc;
	u i;
	if ( prog )
	{
		memcpy( &i, (uint8_t *)prog + a, 4 );
	}
	else
		i = rd( a, 2 ) | ( rd( a + 2, 2 ) << 16 );
	u n = a + ( ( i & 3 ) == 3 ? 4 : 2 );
	u r1, r2, v;
	x[0] = 0;
	err = 0;
	if ( ( i & 3 ) != 3 )
	{
		i &= 0xffff;
		u f = B( i, 15, 13 ), rc = 8 + B( i, 4, 2 ), ra = 8 + B( i, 9, 7 ), d = B( i, 11, 7 ), q = B( i, 6, 2 );
		s im6 = sx( ( B( i, 12, 12 ) << 5 ) | q, 6 );
		switch ( ( i & 3 ) * 8 + f )
		{
		case 0:
		{
			if ( !i )
				goto ill;
			u m = ( B( i, 10, 7 ) << 6 ) | ( B( i, 12, 11 ) << 4 ) | ( B( i, 5, 5 ) << 3 ) | ( B( i, 6, 6 ) << 2 );
			x[rc] = x[2] + m;
			break;
		}
		case 2:
			x[rc] = rd( x[ra] + ( ( B( i, 12, 10 ) << 3 ) | ( B( i, 6, 6 ) << 2 ) | ( B( i, 5, 5 ) << 6 ) ), 4 );
			break;
		case 6:
			wr( x[ra] + ( ( B( i, 12, 10 ) << 3 ) | ( B( i, 6, 6 ) << 2 ) | ( B( i, 5, 5 ) << 6 ) ), x[rc], 4 );
			break;
		case 8:
			x[d] += im6;
			break;
		case 9:
		case 13:
		{
			s o = sx( ( B( i, 12, 12 ) << 11 ) | ( B( i, 11, 11 ) << 4 ) | ( B( i, 10, 9 ) << 8 ) |
						  ( B( i, 8, 8 ) << 10 ) | ( B( i, 7, 7 ) << 6 ) | ( B( i, 6, 6 ) << 7 ) |
						  ( B( i, 5, 3 ) << 1 ) | ( B( i, 2, 2 ) << 5 ),
					  12 );
			if ( f == 1 )
				x[1] = n;
			n = a + o;
			break;
		}
		case 10:
			x[d] = im6;
			break;
		case 11:
			if ( d == 2 )
				x[2] += sx( ( B( i, 12, 12 ) << 9 ) | ( B( i, 6, 6 ) << 4 ) | ( B( i, 5, 5 ) << 6 ) |
								( B( i, 4, 3 ) << 7 ) | ( B( i, 2, 2 ) << 5 ),
							10 );
			else
				x[d] = im6 << 12;
			break;
		case 12:
			switch ( B( i, 11, 10 ) )
			{
			case 0:
				x[ra] >>= q;
				break;
			case 1:
				x[ra] = (s)x[ra] >> q;
				break;
			case 2:
				x[ra] &= im6;
				break;
			case 3:
				if ( B( i, 12, 12 ) )
					goto ill;
				switch ( B( i, 6, 5 ) )
				{
				case 0:
					x[ra] -= x[rc];
					break;
				case 1:
					x[ra] ^= x[rc];
					break;
				case 2:
					x[ra] |= x[rc];
					break;
				case 3:
					x[ra] &= x[rc];
				}
			}
			break;
		case 14:
		case 15:
		{
			s o = sx( ( B( i, 12, 12 ) << 8 ) | ( B( i, 11, 10 ) << 3 ) | ( B( i, 6, 5 ) << 6 ) |
						  ( B( i, 4, 3 ) << 1 ) | ( B( i, 2, 2 ) << 5 ),
					  9 );
			if ( ( x[ra] == 0 ) == ( f == 6 ) )
				n = a + o;
			break;
		}
		case 16:
			x[d] <<= q;
			break;
		case 18:
			x[d] = rd( x[2] + ( ( B( i, 12, 12 ) << 5 ) | ( B( i, 6, 4 ) << 2 ) | ( B( i, 3, 2 ) << 6 ) ), 4 );
			break;
		case 20:
			if ( !B( i, 12, 12 ) )
			{
				if ( !q )
				{
					n = x[d];
				}
				else
					x[d] = x[q];
			}
			else
			{
				if ( !d && !q )
					return 1;
				if ( !q )
				{
					u t = x[d];
					x[1] = n;
					n = t;
				}
				else
					x[d] += x[q];
			}
			break;
		case 22:
			wr( x[2] + ( ( B( i, 12, 9 ) << 2 ) | ( B( i, 8, 7 ) << 6 ) ), x[q], 4 );
			break;
		default:
			goto ill;
		}
	}
	else
	{
		u op = i & 0x7f, f = B( i, 14, 12 ), d = B( i, 11, 7 );
		r1 = x[B( i, 19, 15 )];
		r2 = x[B( i, 24, 20 )];
		s I = (s)i >> 20, S = ( (s)i >> 25 << 5 ) | d;
		switch ( op )
		{
		case 0x37:
			x[d] = i & ~0xfffu;
			break;
		case 0x17:
			x[d] = a + ( i & ~0xfffu );
			break;
		case 0x6f:
		{
			s o = sx( ( B( i, 31, 31 ) << 20 ) | ( B( i, 19, 12 ) << 12 ) | ( B( i, 20, 20 ) << 11 ) |
						  ( B( i, 30, 21 ) << 1 ),
					  21 );
			x[d] = n;
			n = a + o;
			break;
		}
		case 0x67:
		{
			u t = ( r1 + I ) & ~1u;
			x[d] = n;
			n = t;
			break;
		}
		case 0x63:
		{
			s o = sx( ( B( i, 31, 31 ) << 12 ) | ( B( i, 7, 7 ) << 11 ) | ( B( i, 30, 25 ) << 5 ) |
						  ( B( i, 11, 8 ) << 1 ),
					  13 );
			int c = f == 0	 ? r1 == r2
					: f == 1 ? r1 != r2
					: f == 4 ? (s)r1 < (s)r2
					: f == 5 ? (s)r1 >= (s)r2
					: f == 6 ? r1 < r2
							 : r1 >= r2;
			if ( c )
				n = a + o;
			break;
		}
		case 3:
			v = rd( r1 + I, f == 0 || f == 4 ? 1 : f == 1 || f == 5 ? 2 : 4 );
			if ( f == 0 )
				v = sx( v, 8 );
			else if ( f == 1 )
				v = sx( v, 16 );
			else if ( f == 4 )
				v &= 255;
			else if ( f == 5 )
				v &= 65535;
			x[d] = v;
			break;
		case 0x23:
			wr( r1 + S, r2, 1 << f );
			break;
		case 0x13:
		case 0x33:
		{
			u b = op == 0x13 ? (u)I : r2;
			u sh = b & 31;
			switch ( f )
			{
			case 0:
				x[d] = ( op == 0x33 && i >> 30 ) ? r1 - b : r1 + b;
				break;
			case 1:
				x[d] = r1 << sh;
				break;
			case 2:
				x[d] = (s)r1 < (s)b;
				break;
			case 3:
				x[d] = r1 < b;
				break;
			case 4:
				x[d] = r1 ^ b;
				break;
			case 5:
				x[d] = ( i >> 30 ) & 1 ? (u)( (s)r1 >> sh ) : r1 >> sh;
				break;
			case 6:
				x[d] = r1 | b;
				break;
			case 7:
				x[d] = r1 & b;
			}
			break;
		}
		case 0x0f:
			break;
		case 0x73:
			if ( f == 0 )
			{
				if ( i == 0x00100073 )
					return 1;
				if ( i == 0x30200073 )
				{
					n = mepc;
					break;
				}
				if ( i == 0x10500073 )
					break;
				goto ill;
			}
			{
				u c = i >> 20, o = csrr( c ), w = f & 4 ? B( i, 19, 15 ) : r1;
				csrw( c, ( f & 3 ) == 1 ? w : ( f & 3 ) == 2 ? o | w : o & ~w );
				x[d] = o;
			}
			break;
		default:
			goto ill;
		}
	}
	x[0] = 0;
	if ( err && !prog )
	{
		trap( 5, a );
		return 0;
	}
	if ( prog )
		*pi = n;
	else
		pc = n;
	return 0;
ill:
	if ( prog )
		return 2;
	trap( 2, a );
	return 0;
}
static void halt( u cause )
{
	halted = 1;
	dpc = pc;
	dcsr = ( dcsr & ~0x1c0 ) | ( cause << 6 );
	fprintf( stderr, "SIM: halted cause %u pc %08x\n", cause, pc );
}
static void run( int n )
{
	while ( n-- && !halted )
	{
		cyc += 8;
		if ( step( 0, 0 ) == 1 )
		{
			if ( dcsr & 0x8000 )
				halt( 1 );
			else
				trap( 3, pc );
		}
	}
}
static void cmd( u c )
{
	if ( cmderr )
		return;
	if ( !halted )
	{
		cmderr = 4;
		return;
	}
	if ( c & 0x20000 )
	{
		u r = c & 0xffff;
		u *t = ( r >= 0x1000 ) ? &x[r - 0x1000] : 0;
		if ( c & 0x10000 )
		{
			if ( t )
			{
				if ( r != 0x1000 )
					*t = data[0];
			}
			else
				csrw( r, data[0] );
		}
		else
			data[0] = t ? *t : csrr( r );
	}
	if ( c & 0x40000 )
	{
		u p = 0;
		int k = 0, r;
		do
			r = step( pb, &p );
		while ( !r && !err && p < 32 && ++k < 1000 );
		if ( err )
			cmderr = 3;
	}
}
static u lastcmd;
static int W32( void *d, uint8_t r, u v )
{
	run( 300 );
	if ( r == DMDATA0 || r == DMDATA1 )
	{
		data[r - 4] = v;
		if ( ( aauto >> ( r - 4 ) ) & 1 )
			cmd( lastcmd );
	}
	else if ( r == DMCONTROL )
	{
		dmctl = v;
		if ( v & 2 )
		{
			memset( x, 0, sizeof x );
			pc = 0;
			mtvec = 0;
			mst = 0;
			dcsr = 3;
			halted = 0;
			fctl = 0x8080;
			fprintf( stderr, "SIM: ndmreset\n" );
			if ( v >> 31 )
				halt( 3 );
		}
		else if ( v >> 31 )
		{
			if ( !halted )
				halt( 3 );
		}
		else if ( ( v >> 30 & 1 ) && halted )
		{
			pc = dpc;
			halted = 0;
			if ( getenv( "SIM_LOG" ) )
				fprintf( stderr, "SIM: resume pc %08x sp %08x ra %08x dcsr %08x\n", pc, x[2], x[1], dcsr );
			if ( dcsr & 4 )
			{
				if ( step( 0, 0 ) == 1 )
				{
					halt( 1 );
				}
				else
					halt( 4 );
			}
		}
	}
	else if ( r == DMCOMMAND )
	{
		lastcmd = v;
		cmd( v );
	}
	else if ( r == DMABSTRACTAUTO )
		aauto = v;
	else if ( r == DMABSTRACTCS )
		cmderr &= ~( v >> 8 );
	else if ( r >= 0x20 && r < 0x28 )
		pb[r - 0x20] = v;
	return 0;
}
static int R32( void *d, uint8_t r, u *v )
{
	run( 300 );
	*v = 0;
	if ( r == DMDATA0 || r == DMDATA1 )
	{
		*v = data[r - 4];
		if ( ( aauto >> ( r - 4 ) ) & 1 )
			cmd( lastcmd );
	}
	else if ( r == DMSTATUS )
		*v = halted ? 0x300082 | 0x300 : 0xc00 | 0x82;
	else if ( r == DMHARTINFO )
		*v = 0x002120f4;
	else if ( r == DMABSTRACTCS )
		*v = 0x08000002 | ( cmderr << 8 );
	else if ( r == DMCONTROL )
		*v = dmctl;
	else if ( r == 0x7f )
		*v = 0x00300500;
	else if ( r == DMCPBR )
		*v = 0;
	return 0;
}

#include <signal.h>

// The program as it was before the session. Breakpoints that were left in the flash show up as a difference.
static uint8_t program[16384];

// SIGUSR1: print the state of the chip.
static void PrintState( int signo )
{
	(void)signo;
	fprintf( stderr, "SIM: state halted=%d pc=%08x mcause=%x flash=%s\n", halted, pc, mcause,
			 memcmp( fl, program, sizeof( fl ) ) ? "changed" : "original" );
}

static void StartChip()
{
	const char *name = getenv( "SIM_PROGRAM" );
	FILE *f = name ? fopen( name, "rb" ) : 0;
	memset( fl, 0xff, sizeof( fl ) );
	memset( pbuf, 0xff, sizeof( pbuf ) );
	if ( f )
	{
		if ( fread( fl, 1, sizeof( fl ), f ) == 0 )
			fprintf( stderr, "SIM: empty program\n" );
		fclose( f );
	}
	else
		fprintf( stderr, "SIM: no program, set SIM_PROGRAM\n" );
	memcpy( program, fl, sizeof( fl ) );
	signal( SIGUSR1, PrintState );
	run( 200000 ); // The program already runs when minichlink starts.
}

// WCH-LinkE on USB. DMI only reaches the chip while connected, otherwise zeros without an error.
static int conn;
static uint8_t rep[32];
static int replen;
int libusb_init( libusb_context **c )
{
	StartChip();
	return 0;
}
ssize_t libusb_get_device_list( libusb_context *c, libusb_device ***l )
{
	static libusb_device *x[2] = { (void *)1, 0 };
	*l = x;
	return 1;
}
int libusb_get_device_descriptor( libusb_device *d, struct libusb_device_descriptor *q )
{
	memset( q, 0, sizeof *q );
	q->idVendor = 0x1a86;
	q->idProduct = 0x8010;
	return 0;
}
int libusb_open( libusb_device *d, libusb_device_handle **h )
{
	*h = (void *)1;
	return 0;
}
int libusb_claim_interface( libusb_device_handle *h, int i )
{
	return 0;
}
int libusb_bulk_transfer( libusb_device_handle *h, unsigned char ep, unsigned char *b, int n, int *t, unsigned to )
{
	if ( ep == 0x81 )
	{
		memcpy( b, rep, replen );
		*t = replen;
		replen = 0;
		return 0;
	}
	*t = n;
	memset( rep, 0, 32 );
	rep[0] = 0x82;
	rep[1] = b[1];
	replen = 4;
	if ( b[1] == 0x08 )
	{
		u v = ( b[4] << 24 ) | ( b[5] << 16 ) | ( b[6] << 8 ) | b[7], r = 0;
		if ( conn )
		{
			if ( b[8] == 2 )
				W32( 0, b[3], v );
			else
				R32( 0, b[3], &r );
		}
		rep[2] = 6;
		rep[3] = b[3];
		rep[4] = r >> 24;
		rep[5] = r >> 16;
		rep[6] = r >> 8;
		rep[7] = r;
		replen = 9;
	}
	else
	{
		fprintf( stderr, "USB:" );
		for ( int i = 0; i < n; i++ )
			fprintf( stderr, " %02x", b[i] );
		fprintf( stderr, "\n" );
		if ( b[1] == 0x0d && b[3] == 0xff )
			conn = 0;
		if ( b[1] == 0x0d && b[3] == 1 )
		{
			static const uint8_t v[] = { 0x82, 0x0d, 4, 2, 18, 18, 0 };
			memcpy( rep, v, 7 );
			replen = 7;
		}
		if ( b[1] == 0x0d && b[3] == 2 )
		{
			if ( getenv( "SIM_NO_CHIP" ) )
			{
				rep[0] = 0x81;
				rep[1] = 0x55;
				rep[2] = 1;
				rep[3] = 1;
				replen = 4;
			}
			else
			{
				conn = 1;
				if ( getenv( "SIM_CONNECT_HALTS" ) && !halted )
					halt( 3 );
				static const uint8_t v[] = { 0x82, 0x0d, 5, 9, 0, 0x30, 5, 0 };
				memcpy( rep, v, 8 );
				replen = 8;
			}
		}
	}
	return 0;
}
