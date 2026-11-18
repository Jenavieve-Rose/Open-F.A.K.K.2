/*
===========================================================================
Copyright (C) 2015 the OpenMoHAA team

This file is part of OpenMoHAA source code.

OpenMoHAA source code is free software; you can redistribute it
and/or modify it under the terms of the GNU General Public License as
published by the Free Software Foundation; either version 2 of the License,
or (at your option) any later version.

OpenMoHAA source code is distributed in the hope that it will be
useful, but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with OpenMoHAA source code; if not, write to the Free Software
Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301  USA
===========================================================================
*/

// memory.c: Memory manager

#include "q_shared.h"
#include "qcommon.h"

#ifndef DEDICATED
#  include "../client/client.h"
#endif

#define	ZONEID			0x7331
#define ZONEID_CONST	0xC057

void Z_CheckHeap(void);

typedef struct zonedebug_s {
	const char *label;
	const char *file;
	int line;
	int allocSize;
} zonedebug_t;

// Every block is one malloc: header, user data, then a ZONEID trailer right
// after the data, so even a one-byte overrun is caught. The header is padded
// to 16 bytes so user pointers keep malloc's 16-byte alignment.
typedef struct memblock_s {
	size_t	size;			// whole block: header, data, trailer and padding
	struct memblock_s		*next, *prev;
	unsigned short id;		// should be ZONEID
	unsigned short tag;		// memtag_t the block is linked on
	int     dataSize;		// bytes the caller asked for
#ifdef ZONE_DEBUG
	zonedebug_t d;
#endif
} __attribute__((aligned(16))) memblock_t;

_Static_assert( sizeof( memblock_t ) % 16 == 0, "zone header must keep 16-byte alignment" );

// largest single request; keeps header + trailer + padding inside int range
#define ZONE_MAX_REQUEST	( 0x7fffffff - ( int )sizeof( memblock_t ) - 32 )
// stride for paging memory in; 4 KB covers every page size we run on
#define ZONE_TOUCH_STRIDE	4096

typedef struct memconstant_s {
	memblock_t b;
	unsigned char mem[ 2 ];
} memconstant_t;

memconstant_t emptystring = { { sizeof( memconstant_t ), NULL, NULL, ZONEID_CONST }, { 0, 0 } };
memconstant_t numberstring[] =
{
	{ {sizeof( memconstant_t ), NULL, NULL, ZONEID_CONST}, {'0', 0} },
	{ {sizeof( memconstant_t ), NULL, NULL, ZONEID_CONST}, {'1', 0} },
	{ {sizeof( memconstant_t ), NULL, NULL, ZONEID_CONST}, {'2', 0} },
	{ {sizeof( memconstant_t ), NULL, NULL, ZONEID_CONST}, {'3', 0} },
	{ {sizeof( memconstant_t ), NULL, NULL, ZONEID_CONST}, {'4', 0} },
	{ {sizeof( memconstant_t ), NULL, NULL, ZONEID_CONST}, {'5', 0} },
	{ {sizeof( memconstant_t ), NULL, NULL, ZONEID_CONST}, {'6', 0} },
	{ {sizeof( memconstant_t ), NULL, NULL, ZONEID_CONST}, {'7', 0} },
	{ {sizeof( memconstant_t ), NULL, NULL, ZONEID_CONST}, {'8', 0} },
	{ {sizeof( memconstant_t ), NULL, NULL, ZONEID_CONST}, {'9', 0} },
};

static memblock_t mem_blocks[ TAG_NUM_TOTAL_TAGS ];
static size_t mem_tagBytes[ TAG_NUM_TOTAL_TAGS ];
static size_t mem_tagBlocks[ TAG_NUM_TOTAL_TAGS ];

static cvar_t *com_hunkmegs;
static size_t hunk_budget;		// 0 until Com_InitHunkMemory: unlimited

static int Z_ReadTrailer( const memblock_t *block ) {
	int marker;
	memcpy( &marker, ( const byte * )block + sizeof( memblock_t ) + block->dataSize, sizeof( marker ) );
	return marker;
}

static void Z_WriteTrailer( memblock_t *block ) {
	int marker = ZONEID;
	memcpy( ( byte * )block + sizeof( memblock_t ) + block->dataSize, &marker, sizeof( marker ) );
}

/*
========================
Z_IsIntact

qfalse if ptr is not a zone allocation or something wrote past its end.
========================
*/
qboolean Z_IsIntact( const void *ptr ) {
	const memblock_t *block;

	if ( !ptr ) {
		return qfalse;
	}
	block = ( const memblock_t * )( ( const byte * )ptr - sizeof( memblock_t ) );
	if ( block->id == ZONEID_CONST ) {
		return qtrue;
	}
	return block->id == ZONEID && Z_ReadTrailer( block ) == ZONEID;
}

/*
========================
Z_TagBytes / Z_TagBlocks

Running totals per tag, in size_t so they hold past 2 GB.
========================
*/
size_t Z_TagBytes( int tag ) {
	if ( tag < 0 || tag >= TAG_NUM_TOTAL_TAGS ) {
		return 0;
	}
	return mem_tagBytes[ tag ];
}

size_t Z_TagBlocks( int tag ) {
	if ( tag < 0 || tag >= TAG_NUM_TOTAL_TAGS ) {
		return 0;
	}
	return mem_tagBlocks[ tag ];
}

/*
========================
Z_EmptyStringPointer
========================
*/
const char *Z_EmptyStringPointer( void )
{
	return ( const char * )emptystring.mem;
}

/*
========================
Z_NumberStringPointer
========================
*/
const char *Z_NumberStringPointer( int iNum )
{
	return ( const char * )numberstring[ iNum - '0' ].mem;
}

/*
========================
Z_Free
========================
*/
void Z_Free( void *ptr )
{
	memblock_t *block = ( memblock_t * )( ( byte * )ptr - sizeof( memblock_t ) );

	// don't free constant memory
	if( block->id == ZONEID_CONST ) {
		return;
	}

	if( block->id != ZONEID ) {
		Com_Error( ERR_FATAL, "Z_Free: freed a pointer without ZONEID" );
	}

	// check the memory trash tester
	if( Z_ReadTrailer( block ) != ZONEID ) {
		Com_Error( ERR_FATAL, "Z_Free: memory block wrote past end" );
	}

	mem_tagBytes[ block->tag ] -= block->size;
	mem_tagBlocks[ block->tag ]--;

	block->next->prev = block->prev;
	block->prev->next = block->next;
	block->prev = block;
	block->next = block;

	// free the block
	free( block );
}

/*
========================
Z_FreeTags
========================
*/
void Z_FreeTags( int tag )
{
	memblock_t *block;
	memblock_t *next;

	for( block = mem_blocks[ tag ].next; block != &mem_blocks[ tag ]; block = next )
	{
		next = block->next;
		Z_Free( ( ( byte * )block + sizeof( memblock_t ) ) );
	}

	mem_blocks[ tag ].prev = &mem_blocks[ tag ];
	mem_blocks[ tag ].next = &mem_blocks[ tag ];
}

/*
========================
Z_TagMalloc
========================
*/
#ifdef ZONE_DEBUG
void *Z_TagMallocDebug( int size, int tag, const char *label, const char *file, int line ) {
	int		allocSize;
#else
void *Z_TagMalloc( int size, int tag ) {
#endif
	memblock_t *block;
	size_t blockSize;

	if( size <= 0 )
	{
		Com_DPrintf( "Z_TagMalloc, Negative or zero size %d tag %i\n", size, tag );
		return NULL;
	}

	if( tag <= TAG_FREE || tag >= TAG_NUM_TOTAL_TAGS ) {
		Com_Error( ERR_FATAL, "Z_TagMalloc: bad tag %i", tag );
	}

	if( size > ZONE_MAX_REQUEST ) {
		Com_Error( ERR_FATAL, "Z_TagMalloc: %i bytes is too large", size );
	}

#ifdef ZONE_DEBUG
	allocSize = size;
#endif

	// header, data, trailer, rounded so the next header stays 16-byte aligned
	blockSize = PAD( sizeof( memblock_t ) + ( size_t )size + sizeof( int ), ( size_t )16 );

	block = ( memblock_t * )malloc( blockSize );
	if( !block ) {
		Com_Error( ERR_FATAL, "Z_TagMalloc: failed on allocation of %zu bytes", blockSize );
	}
	block->id = ZONEID;
	block->tag = ( unsigned short )tag;
	block->dataSize = size;
	block->size = blockSize;
	mem_tagBytes[ tag ] += blockSize;
	mem_tagBlocks[ tag ]++;
	block->next = &mem_blocks[ tag ];
	block->prev = mem_blocks[ tag ].prev;
	block->prev->next = block;
	mem_blocks[ tag ].prev = block;

#ifdef ZONE_DEBUG
	block->d.label = label;
	block->d.file = file;
	block->d.line = line;
	block->d.allocSize = allocSize;
#endif

	// marker for memory trash testing
	Z_WriteTrailer( block );

	return ( void * )( ( byte * )block + sizeof( memblock_t ) );
}

/*
========================
Z_CheckHeap
========================
*/
void Z_CheckHeap( void )
{
	int k;
	memblock_t *block;

	for( k = 0; k < TAG_NUM_TOTAL_TAGS; k++ )
	{
		for( block = mem_blocks[ k ].next; block != &mem_blocks[ k ]; block = block->next )
		{
			if( Z_ReadTrailer( block ) != ZONEID ) {
				Com_Error( ERR_FATAL, "Z_CheckHeap: memory block wrote past end" );
			}
		}
	}
}

/*
========================
Z_TouchMemory

Touch all known used data to make sure it is paged in
========================
*/
void Z_TouchMemory( void )
{
	size_t i;
	int k;
	volatile int sum;	// keeps the page-touch loop from being optimised away
	int start, end;
	memblock_t *block;

	Z_CheckHeap();
	start = Sys_Milliseconds();

	sum = 0;

	for( k = 0; k < TAG_NUM_TOTAL_TAGS; k++ )
	{
		for( block = mem_blocks[ k ].next; block != &mem_blocks[ k ]; block = block->next )
		{
			for( i = 0; i < block->size; i += ZONE_TOUCH_STRIDE ) {	// only need to touch each page
				sum += ( ( volatile byte * )block )[ i ];
			}
		}
	}

	end = Sys_Milliseconds();

	Com_Printf( "Z_TouchMemory: %i msec\n", end - start );
}

/*
========================
Z_Meminfo_f
========================
*/
void Z_Meminfo_f( void )
{
	int k;
	size_t totalBlocks;
	size_t totalBytes;
	size_t numBlocks;
	size_t numBytes;
	memblock_t *block;

	totalBlocks = 0;
	totalBytes = 0;

	Com_Printf( "-------------------------------------------\n" );

	for( k = TAG_CONST + 1; k < TAG_NUM_TOTAL_TAGS; k++ )
	{
		numBlocks = 0;
		numBytes = 0;

		for( block = mem_blocks[ k ].next; block != &mem_blocks[ k ]; block = block->next )
		{
			numBlocks++;
			numBytes += block->size;

			if( Cmd_Argc() != 1 ) {
				//Com_Printf( "block: %p size: %i\n", block, block->size );
			}
		}

		Com_Printf( "%zu bytes in %zu blocks in ", numBytes, numBlocks );

		switch( k )
		{
		case TAG_GENERAL:
			Com_Printf( "general memory pool.\n" );
			break;

		case TAG_RENDERER:
			Com_Printf( "renderer memory pool.\n" );
			break;
		case TAG_CGAME:
			Com_Printf( "cgame memory pool.\n" );
			break;
		case TAG_GAME:
			Com_Printf( "game memory pool.\n" );
			break;
		case TAG_CLIENT:
			Com_Printf( "client memory pool.\n" );
			break;
		case TAG_TIKI:
			Com_Printf( "tiki memory pool.\n" );
			break;
		case TAG_STRINGS_AND_COMMANDS:
			Com_Printf( "strings and commands memory pool.\n" );
			break;
		case TAG_SOUND:
			Com_Printf( "sound memory pool.\n" );
			break;
		case TAG_STATIC:
			Com_Printf( "static memory pool.\n" );
			break;
		case TAG_STATIC_RENDERER:
			Com_Printf( "static renderer memory pool.\n" );
			break;
		case TAG_SKEL:
			Com_Printf( "skeletor memory pool.\n" );
			break;
		case TAG_TEMP:
			Com_Printf( "temporary memory pool.\n" );
			break;
		case TAG_EXE:
			Com_Printf( "exe memory pool.\n" );
			break;
		default:
			Com_Error( ERR_FATAL, "Z_MemInfo: unknown memory pool\n" );
			break;
		}

		totalBlocks += numBlocks;
		totalBytes += numBytes;
	}

	Com_Printf( "\n%.2f Kbytes in %zu blocks in all memory pools\n", ( float )totalBytes / 1024.0f, totalBlocks );

#ifndef DEDICATED
	if (re.CountTextureMemory) {
		Com_Printf( "\n%.2f megabytes in texture memory\n", ( float )re.CountTextureMemory() / 1024.0f );
		Com_Printf( "\n%.1f megabytes in total allocations\n", ( float )re.CountTextureMemory() + totalBytes - 1 / 1024.0f );
	}
#endif
}

/*
========================
Z_InitMemory
========================
*/
void Z_InitMemory( void ) {
	int k;

	memset( &mem_blocks, 0, sizeof( mem_blocks ) );
	memset( mem_tagBytes, 0, sizeof( mem_tagBytes ) );
	memset( mem_tagBlocks, 0, sizeof( mem_tagBlocks ) );

	for( k = 0; k < TAG_NUM_TOTAL_TAGS; k++ )
	{
		mem_blocks[ k ].prev = &mem_blocks[ k ];
		mem_blocks[ k ].next = &mem_blocks[ k ];
	}

	Cmd_AddCommand( "meminfo", Z_Meminfo_f );
}

/*
========================
Z_Shutdown
========================
*/
void Z_Shutdown( void ) {
	int k;

	Z_CheckHeap();

	for( k = 0; k < TAG_NUM_TOTAL_TAGS; k++ ) {
		Z_FreeTags( k );
	}
}

/*
=================
Hunk_Alloc

Allocate permanent (until the hunk is cleared) memory
=================
*/
#ifdef HUNK_DEBUG
void *Hunk_AllocDebug( int size, ha_pref preference, const char *label, const char *file, int line ) {
#else
void *Hunk_Alloc( int size, ha_pref preference ) {
#endif
	void *ptr;

	if( hunk_budget && size > 0 && mem_tagBytes[ TAG_STATIC ] + ( size_t )size > hunk_budget ) {
		Com_Error( ERR_DROP, "Hunk_Alloc failed on %i: %zu of %zu bytes in use (raise com_hunkmegs)",
			size, mem_tagBytes[ TAG_STATIC ], hunk_budget );
	}

	ptr = Z_TagMalloc( size, TAG_STATIC );
	if( ptr ) {
		memset( ptr, 0, size );
	}

	return ptr;
}

/*
=================
Hunk_Clear

The server calls this before shutting down or loading a new map
=================
*/
void Hunk_Clear( void ) {
	Z_FreeTags( TAG_STATIC );
}

/*
=================
Hunk_AllocateTempMemory

This is used by the file loading system.
Multiple files can be loaded in temporary memory.
When the files-in-use count reaches zero, all temp memory will be deleted
=================
*/
void *Hunk_AllocateTempMemory(int size ) {
	return Z_TagMalloc( size, TAG_TEMP );
}

/*
========================
Hunk_FreeTempMemory
========================
*/
void Hunk_FreeTempMemory( void *ptr ) {
	Z_Free( ptr );
}

/*
=================
Hunk_ClearTempMemory

The temp space is no longer needed.  If we have left more
touched but unused memory on this side, have future
permanent allocs use this side.
=================
*/
void Hunk_ClearTempMemory( void ) {
	Z_FreeTags( TAG_TEMP );
}

/*
===================
Hunk_SetMark

The server calls this after the level and game VM have been loaded
===================
*/
void Hunk_SetMark( void ) {

}

/*
===============
Com_TouchMemory

Touch all known used data to make sure it is paged in
===============
*/
void Com_TouchMemory( void ) {
	Z_TouchMemory();
}

/*
=================
Hunk_MemoryRemaining / Hunk_BytesUsed

The hunk is the TAG_STATIC pool, capped at com_hunkmegs.
=================
*/
size_t Hunk_BytesUsed( void ) {
	return mem_tagBytes[ TAG_STATIC ];
}

int Hunk_MemoryRemaining( void ) {
	size_t left;

	if( !hunk_budget ) {
		return 0x7fffffff;
	}
	left = hunk_budget > mem_tagBytes[ TAG_STATIC ] ? hunk_budget - mem_tagBytes[ TAG_STATIC ] : 0;
	return left > 0x7fffffff ? 0x7fffffff : ( int )left;
}

/*
=================
Com_InitHunkMemory

Sets the hunk budget from com_hunkmegs (default 256 MB, minimum 64 MB).
=================
*/
void Com_InitHunkMemory( void ) {
	int megs;

	com_hunkmegs = Cvar_Get( "com_hunkmegs", XSTRING( DEF_COMHUNKMEGS ), CVAR_LATCH | CVAR_ARCHIVE );
	megs = com_hunkmegs->integer;
	if( megs < MIN_COMHUNKMEGS ) {
		Com_Printf( "com_hunkmegs %i is below the minimum; using %i\n", megs, MIN_COMHUNKMEGS );
		megs = MIN_COMHUNKMEGS;
	}
	hunk_budget = ( size_t )megs * 1024 * 1024;
}

/*
========================
Z_Malloc
========================
*/
#ifdef ZONE_DEBUG
void *Z_MallocDebug( int size, const char *label, const char *file, int line ) {
#else
void *Z_Malloc( int size ) {
#endif
	void	*buf;
	
  //Z_CheckHeap ();	// DEBUG

#ifdef ZONE_DEBUG
	buf = Z_TagMallocDebug( size, TAG_GENERAL, label, file, line );
#else
	buf = Z_TagMalloc( size, TAG_GENERAL );
#endif
	Com_Memset( buf, 0, size );

	return buf;
}
