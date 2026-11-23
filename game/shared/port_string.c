/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Open-F.A.K.K.2 - see port_string.h. */
#include "port_string.h"

static int Port_Lower( unsigned char c )
{
	return ( c >= 'A' && c <= 'Z' ) ? c + ( 'a' - 'A' ) : c;
}

int Port_strnicmp( const char *a, const char *b, size_t n )
{
	size_t i;

	for ( i = 0; i < n; i++ )
	{
		const int ca = Port_Lower( ( unsigned char )a[ i ] );
		const int cb = Port_Lower( ( unsigned char )b[ i ] );

		if ( ca != cb )
			return ca - cb;
		if ( !ca )
			return 0;
	}
	return 0;
}

int Port_stricmp( const char *a, const char *b )
{
	return Port_strnicmp( a, b, ( size_t )-1 );
}
