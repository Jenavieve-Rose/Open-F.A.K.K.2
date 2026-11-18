/*
===========================================================================
Copyright (C) 1999-2005 Id Software, Inc.

This file is part of Quake III Arena source code.

Quake III Arena source code is free software; you can redistribute it
and/or modify it under the terms of the GNU General Public License as
published by the Free Software Foundation; either version 2 of the License,
or (at your option) any later version.

Quake III Arena source code is distributed in the hope that it will be
useful, but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with Quake III Arena source code; if not, write to the Free Software
Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301  USA
===========================================================================
*/
#include "q_shared.h"
#include "qcommon.h"

huffman_t msgHuff;

qboolean msgInit = qfalse;

int oldsize = 0;

// Changed in 2.0
//  Network message profiling has been enabled starting Spearhead 2.0
#define NET_MESSAGE_PROFILING 1

#if NET_MESSAGE_PROFILING
//===================
// Statistics for changes reporting
//===================
int strstats[256];
int huffstats[256];
#endif

// Scrambled string conversion (write)
const uint8_t StrCharToNetByte[256] =
{
	254, 120, 89, 13, 27, 73, 103, 78, 74, 102, 21, 117, 76, 86, 238, 96, 88, 62, 59, 60,
	40, 84, 52, 119, 251, 51, 75, 121, 192, 85, 44, 54, 114, 87, 25, 53, 35, 224, 67, 31,
	82, 41, 45, 99, 233, 112, 255, 11, 46, 115, 8, 32, 19, 100, 110, 95, 116, 48, 58, 107,
	70, 91, 104, 81, 118, 109, 36, 24, 17, 39, 43, 65, 49, 83, 56, 57, 33, 64, 80, 28,
	184, 160, 18, 105, 42, 20, 194, 38, 29, 26, 61, 50, 9, 90, 37, 128, 79, 2, 108, 34,
	4, 0, 47, 12, 101, 10, 92, 15, 5, 7, 22, 55, 23, 14, 3, 1, 66, 16, 63, 30,
	6, 97, 111, 248, 72, 197, 191, 122, 176, 245, 250, 68, 195, 77, 232, 106, 228, 93, 240, 98,
	208, 69, 164, 144, 186, 222, 94, 246, 148, 170, 244, 190, 205, 234, 252, 202, 230, 239, 174, 225,
	226, 209, 236, 216, 237, 151, 149, 231, 129, 188, 200, 172, 204, 154, 168, 71, 133, 217, 196, 223,
	134, 253, 173, 177, 219, 235, 214, 182, 132, 227, 183, 175, 137, 152, 158, 221, 243, 150, 210, 136,
	167, 211, 179, 193, 218, 124, 140, 178, 213, 249, 185, 113, 127, 220, 180, 145, 138, 198, 123, 162,
	189, 203, 166, 126, 159, 156, 212, 207, 146, 181, 247, 139, 142, 169, 242, 241, 171, 187, 153, 135,
	201, 155, 161, 125, 163, 130, 229, 206, 165, 157, 141, 147, 143, 199, 215, 131
};

// Scrambled string conversion (read)
const uint8_t NetByteToStrChar[256] =
{
	101, 115, 97, 114, 100, 108, 120, 109, 50, 92, 105, 47, 103, 3, 113, 107, 117, 68, 82, 52,
	85, 10, 110, 112, 67, 34, 89, 4, 79, 88, 119, 39, 51, 76, 99, 36, 66, 94, 87, 69,
	20, 41, 84, 70, 30, 42, 48, 102, 57, 72, 91, 25, 22, 35, 31, 111, 74, 75, 58, 18,
	19, 90, 17, 118, 77, 71, 116, 38, 131, 141, 60, 175, 124, 5, 8, 26, 12, 133, 7, 96,
	78, 63, 40, 73, 21, 29, 13, 33, 16, 2, 93, 61, 106, 137, 146, 55, 15, 121, 139, 43,
	53, 104, 9, 6, 62, 83, 135, 59, 98, 65, 54, 122, 45, 211, 32, 49, 56, 11, 64, 23,
	1, 27, 127, 218, 205, 243, 223, 212, 95, 168, 245, 255, 188, 176, 180, 239, 199, 192, 216, 231,
	206, 250, 232, 252, 143, 215, 228, 251, 148, 166, 197, 165, 193, 238, 173, 241, 225, 249, 194, 224,
	81, 242, 219, 244, 142, 248, 222, 200, 174, 233, 149, 236, 171, 182, 158, 191, 128, 183, 207, 202,
	214, 229, 187, 190, 80, 210, 144, 237, 169, 220, 151, 126, 28, 203, 86, 132, 178, 125, 217, 253,
	170, 240, 155, 221, 172, 152, 247, 227, 140, 161, 198, 201, 226, 208, 186, 254, 163, 177, 204, 184,
	213, 195, 145, 179, 37, 159, 160, 189, 136, 246, 156, 167, 134, 44, 153, 185, 162, 164, 14, 157,
	138, 235, 234, 196, 150, 129, 147, 230, 123, 209, 130, 24, 154, 181, 0, 46
};

/*
==============================================================================

			MESSAGE IO FUNCTIONS

Handles byte ordering and avoids alignment errors
==============================================================================
*/

void MSG_initHuffman( void );

void MSG_Init( msg_t *buf, byte *data, size_t length ) {
	if (!msgInit) {
		MSG_initHuffman();
	}
	Com_Memset (buf, 0, sizeof(*buf));
	buf->data = data;
	buf->maxsize = length;
}

void MSG_InitOOB( msg_t *buf, byte *data, size_t length ) {
	if (!msgInit) {
		MSG_initHuffman();
	}
	Com_Memset (buf, 0, sizeof(*buf));
	buf->data = data;
	buf->maxsize = length;
	buf->oob = qtrue;
}

void MSG_Clear( msg_t *buf ) {
	buf->cursize = 0;
	buf->overflowed = qfalse;
	buf->bit = 0;					//<- in bits
}

void MSG_Bitstream( msg_t *buf ) {
	buf->oob = qfalse;
}

void MSG_BeginReading( msg_t *msg ) {
	msg->readcount = 0;
	msg->bit = 0;
	msg->oob = qfalse;
}

void MSG_BeginReadingOOB( msg_t *msg ) {
	msg->readcount = 0;
	msg->bit = 0;
	msg->oob = qtrue;
}

void MSG_Copy(msg_t *buf, byte *data, int length, msg_t *src)
{
	if (length<src->cursize) {
		Com_Error( ERR_DROP, "MSG_Copy: can't copy into a smaller msg_t buffer");
	}
	Com_Memcpy(buf, src, sizeof(msg_t));
	buf->data = data;
	Com_Memcpy(buf->data, src->data, src->cursize);
}

qboolean MSG_IsProtocolVersion15()
{
	return com_protocol->integer >= protocol_e::PROTOCOL_MOHTA_MIN;
}

/*
=============================================================================

bit functions
  
=============================================================================
*/

int	overflows;

int MSG_WriteNegateValue_ver_15(int value, int bits)
{
	if (value >= 0) {
		value <<= 1;
	}
	else {
		value = (~value << 1) | 1;
	}

	return value;
}

int MSG_ReadNegateValue_ver_15(int value, int bits)
{
	if (value & 1) {
		value = ~(value >> 1);
	}
	else {
		value >>= 1;
	}

	return value;
}

int MSG_WriteNegateValue_ver_6(int value, int bits)
{
	return value;
}

int MSG_ReadNegateValue_ver_6(int value, int bits)
{
	if (value & (1 << (bits - 1))) {
		value |= -1 ^ ((1 << bits) - 1);
	}

	return value;
}

int MSG_WriteNegateValue(int value, int bits)
{
    if (MSG_IsProtocolVersion15())
    {
        return MSG_WriteNegateValue_ver_15(value, bits);
    }
    else
    {
        return MSG_WriteNegateValue_ver_6(value, bits);
    }
}

int MSG_ReadNegateValue(int value, int bits)
{
	if (MSG_IsProtocolVersion15())
	{
		return MSG_ReadNegateValue_ver_15(value, bits);
	}
	else
    {
        return MSG_ReadNegateValue_ver_6(value, bits);
	}
}

// negative bit values include signs
void MSG_WriteBits( msg_t *msg, int value, int bits ) {
	int	i;

	oldsize += bits;

	if ( msg->overflowed ) {
		return;
	}

	if ( bits == 0 || bits < -31 || bits > 32 ) {
		Com_Error( ERR_DROP, "MSG_WriteBits: bad bits %i", bits );
	}

	// check for overflows
	if ( bits != 32 ) {
		if ( bits > 0 ) {
			if ( value > ( ( 1 << bits ) - 1 ) || value < 0 ) {
				overflows++;
			}
		} else {
			int	r;

			r = 1 << (bits-1);

			if ( value >  r - 1 || value < -r ) {
				overflows++;
			}
		}
	}
	if ( bits < 0 ) {
		bits = -bits;
		value = MSG_WriteNegateValue(value, bits);
	}

	if (msg->oob) {
		if (msg->cursize + (bits >> 3) > msg->maxsize) {
			msg->overflowed = qtrue;
			return;
		}

		if (bits == 8) {
			msg->data[msg->cursize] = value;
			msg->cursize += 1;
			msg->bit += 8;
		}
		else if (bits == 16) {
			short temp = value;

			CopyLittleShort(&msg->data[msg->cursize], &temp);
			msg->cursize += 2;
			msg->bit += 16;
		}
		else if (bits == 32) {
			CopyLittleLong(&msg->data[msg->cursize], &value);
			msg->cursize += 4;
			msg->bit += 32;
		}
		else {
			Com_Error(ERR_DROP, "can't write %d bits", bits);
		}
	} else {
		value &= (0xffffffff>>(32-bits));
		if (bits&7) {
			int nbits;
			nbits = bits&7;
			if ( msg->bit + nbits >= msg->maxsize << 3 ) {
				msg->overflowed = qtrue;
				return;
			}
			for(i=0;i<nbits;i++) {
				Huff_putBit((value&1), msg->data, &msg->bit);
				value = (value>>1);
			}
			bits = bits - nbits;
		}
		if (bits) {
			for(i=0;i<bits;i+=8) {
#if NET_MESSAGE_PROFILING
				huffstats[value % ARRAY_LEN(huffstats)]++;
#endif
				Huff_offsetTransmit( &msgHuff.compressor, (value & 0xff), msg->data, &msg->bit, (int)(msg->maxsize << 3) );
				value = (value>>8);

				if ( msg->bit >= msg->maxsize << 3 ) {
					msg->overflowed = qtrue;
					return;
				}
			}
		}
		msg->cursize = (msg->bit>>3)+1;
	}
}

int MSG_ReadBits( msg_t *msg, int bits ) {
	int			value;
	int			get;
	qboolean	sgn;
	int			i, nbits;

	if ( msg->readcount > msg->cursize ) {
		return 0;
	}

	value = 0;

	if ( bits < 0 ) {
		bits = -bits;
		sgn = qtrue;
	} else {
		sgn = qfalse;
	}

	if (msg->oob) {
		if (msg->readcount + (bits >> 3) > msg->cursize) {
			msg->readcount = (int)(msg->cursize + 1);
			return 0;
		}

		if (bits == 8)
		{
			value = msg->data[msg->readcount];
			msg->readcount += 1;
			msg->bit += 8;
		}
		else if (bits == 16)
		{
			short temp;

			CopyLittleShort(&temp, &msg->data[msg->readcount]);
			value = temp;
			msg->readcount += 2;
			msg->bit += 16;
		}
		else if (bits == 32)
		{
			CopyLittleLong(&value, &msg->data[msg->readcount]);
			msg->readcount += 4;
			msg->bit += 32;
		}
		else
			Com_Error(ERR_DROP, "can't read %d bits", bits);
	} else {
		nbits = 0;
		if (bits&7) {
			nbits = bits&7;
			if (msg->bit + nbits > msg->cursize << 3) {
				msg->readcount = (int)(msg->cursize + 1);
				return 0;
			}
			for(i=0;i<nbits;i++) {
				value |= (Huff_getBit(msg->data, &msg->bit)<<i);
			}
			bits = bits - nbits;
		}
		if (bits) {
			for(i=0;i<bits;i+=8) {
				Huff_offsetReceive (msgHuff.decompressor.tree, &get, msg->data, &msg->bit, (int)(msg->cursize<<3));
				value |= (get<<(i+nbits));

				if (msg->bit > msg->cursize<<3) {
					msg->readcount = (int)(msg->cursize + 1);
					return 0;
				}
			}
		}
		msg->readcount = (msg->bit>>3)+1;
	}

	if (sgn) {
		value = MSG_ReadNegateValue(value, bits);
	}

	return value;
}



//================================================================================

//
// writing functions
//

void MSG_WriteChar( msg_t *sb, int c ) {
#ifdef PARANOID
	if (c < -128 || c > 127)
		Com_Error (ERR_FATAL, "MSG_WriteChar: range error");
#endif

	MSG_WriteBits( sb, c, 8 );
}

void MSG_WriteByte( msg_t *sb, int c ) {
#ifdef PARANOID
	if (c < 0 || c > 255)
		Com_Error (ERR_FATAL, "MSG_WriteByte: range error");
#endif

	MSG_WriteBits( sb, c, 8 );
}

void MSG_WriteData( msg_t *buf, const void *data, size_t length ) {
	int i;
	for(i=0;i<length;i++) {
		MSG_WriteByte(buf, ((byte *)data)[i]);
	}
}

void MSG_WriteShort( msg_t *sb, int c ) {
#ifdef PARANOID
	if (c < ((short)0x8000) || c > (short)0x7fff)
		Com_Error (ERR_FATAL, "MSG_WriteShort: range error");
#endif

	MSG_WriteBits( sb, c, 16 );
}

void MSG_WriteSVC( msg_t *sb, int c ) {
	MSG_WriteBits( sb, c, 8 );
}

void MSG_WriteLong( msg_t *sb, int c ) {
	MSG_WriteBits( sb, c, 32 );
}

void MSG_WriteFloat( msg_t *sb, float f ) {
	union {
		float	f;
		int	l;
	} dat;
	
	dat.f = f;
	MSG_WriteBits( sb, dat.l, 32 );
}

void MSG_WriteString( msg_t *sb, const char *s ) {
	if (!s) {
		MSG_WriteByte(sb, 0);
	} else {
		size_t	l;
		int		i;
		char	string[MAX_STRING_CHARS];

		l = strlen( s );
		if ( l >= MAX_STRING_CHARS ) {
			Com_Printf("MSG_WriteString: MAX_STRING_CHARS");
			MSG_WriteByte(sb, 0);
			return;
		}
		Q_strncpyz( string, s, sizeof( string ) );

		for ( i = 0 ; i <= l ; i++ ) {
			MSG_WriteByte(sb, (signed char)string[i]);
		}
	}
}

void MSG_WriteBigString( msg_t *sb, const char *s ) {
	if ( !s ) {
		MSG_WriteByte(sb, 0);
	} else {
		size_t	l;
		int		i;
		char	string[BIG_INFO_STRING];

		l = strlen( s );
		if ( l >= BIG_INFO_STRING ) {
			Com_Printf("MSG_WriteString: BIG_INFO_STRING");
			MSG_WriteByte(sb, 0);
			return;
		}
		Q_strncpyz( string, s, sizeof( string ) );

		for ( i = 0 ; i <= l ; i++ ) {
			MSG_WriteByte(sb, (signed char)string[i]);
		}
	}
}

void MSG_WriteScrambledString_ver_15(msg_t* sb, const char* s) {
	if (!s) {
#if NET_MESSAGE_PROFILING
		strstats[0]++;
#endif
		MSG_WriteByte(sb, StrCharToNetByte[0]);
	}
	else {
		size_t	l;
		int		i;
		char	string[MAX_STRING_CHARS];

		l = strlen(s);
		if (l >= MAX_STRING_CHARS) {
#if NET_MESSAGE_PROFILING
			strstats[0]++;
#endif
			Com_Printf("MSG_WriteString: MAX_STRING_CHARS");
			MSG_WriteByte(sb, StrCharToNetByte[0]);
			return;
		}
		Q_strncpyz(string, s, sizeof(string));

		for (i = 0; i <= l; i++) {
			unsigned char c = string[i];
#if NET_MESSAGE_PROFILING
			strstats[c]++;
#endif
			MSG_WriteByte(sb, StrCharToNetByte[c]);
		}
	}
}

void MSG_WriteScrambledBigString_ver_15(msg_t* sb, const char* s) {
	if (!s) {
#if NET_MESSAGE_PROFILING
		strstats[0]++;
#endif
		MSG_WriteByte(sb, StrCharToNetByte[0]);
	}
	else {
		size_t	l;
		int		i;
		char	string[BIG_INFO_STRING];

		l = strlen(s);
		if (l >= BIG_INFO_STRING) {
#if NET_MESSAGE_PROFILING
			strstats[0]++;
#endif
			Com_Printf("MSG_WriteString: BIG_INFO_STRING");
			MSG_WriteByte(sb, StrCharToNetByte[0]);
			return;
		}
		Q_strncpyz(string, s, sizeof(string));

		for (i = 0; i <= l; i++) {
			unsigned char c = string[i];
#if NET_MESSAGE_PROFILING
			strstats[c]++;
#endif
			MSG_WriteByte(sb, StrCharToNetByte[c]);
		}
	}
}

void MSG_WriteScrambledString_ver_6(msg_t* sb, const char* s) {
	return MSG_WriteString(sb, s);
}

void MSG_WriteScrambledBigString_ver_6(msg_t* sb, const char* s) {
	return MSG_WriteBigString(sb, s);
}

void MSG_WriteScrambledString(msg_t* sb, const char* s) {
	if (MSG_IsProtocolVersion15()) {
		return MSG_WriteScrambledString_ver_15(sb, s);
	} else {
        return MSG_WriteScrambledString_ver_6(sb, s);
	}
}

void MSG_WriteScrambledBigString(msg_t* sb, const char* s) {
	if (MSG_IsProtocolVersion15()) {
		return MSG_WriteScrambledBigString_ver_15(sb, s);
	} else {
        return MSG_WriteScrambledBigString_ver_6(sb, s);
	}
}

void MSG_WriteAngle( msg_t *sb, float f ) {
	MSG_WriteByte (sb, (int)(f*256/360) & 255);
}

void MSG_WriteAngle16( msg_t *sb, float f ) {
	MSG_WriteShort (sb, ANGLE2SHORT(f));
}


//============================================================

//
// reading functions
//

// returns -1 if no more characters are available
int MSG_ReadChar (msg_t *msg ) {
	int	c;
	
	c = (signed char)MSG_ReadBits( msg, 8 );
	if ( msg->readcount > msg->cursize ) {
		c = -1;
	}	
	
	return c;
}

int MSG_ReadByte( msg_t *msg ) {
	int	c;
	
	c = (unsigned char)MSG_ReadBits( msg, 8 );
	if ( msg->readcount > msg->cursize ) {
		c = -1;
	}	
	return c;
}

int MSG_ReadSVC( msg_t *msg ) {
	int	c;
	
	c = (unsigned char)MSG_ReadBits( msg, 8 );
	if ( msg->readcount > msg->cursize ) {
		c = -1;
	}	
	return c;
}

int MSG_ReadShort( msg_t *msg ) {
	int	c;
	
	c = (short)MSG_ReadBits( msg, 16 );
	if ( msg->readcount > msg->cursize ) {
		c = -1;
	}	

	return c;
}

int MSG_ReadLong( msg_t *msg ) {
	int	c;
	
	c = MSG_ReadBits( msg, 32 );
	if ( msg->readcount > msg->cursize ) {
		c = -1;
	}	
	
	return c;
}

void MSG_ReadDir( msg_t *msg, vec3_t dir ) {
	int b;

	b = MSG_ReadByte(msg);
	ByteToDir( b, dir );
}

float MSG_ReadCoord( msg_t *msg ) {
	float	sign = 1.0f;
	int		read;
	float	rtn;

	read = MSG_ReadBits( msg, 19 );
	if ( read & 262144 )	// the 19th bit is the sign
		sign = -1.0f;
	read &= ~262144; //  uint=4294705151
	rtn =  sign * read /16.0f;
	
	return rtn;	
}

float MSG_ReadFloat( msg_t *msg ) {
	union {
		byte	b[4];
		float	f;
		int	l;
	} dat;
	
	dat.l = MSG_ReadBits( msg, 32 );
	if ( msg->readcount > msg->cursize ) {
		dat.f = -1;
	}	
	
	return dat.f;	
}

char* MSG_ReadScrambledString_ver_15(msg_t* msg) {
	static char	string[MAX_STRING_CHARS];
	int l;
	int c;

	l = 0;
	do {
		c = MSG_ReadByte(msg);		// use ReadByte so -1 is out of bounds
		if (c == -1) {
			break;
		}

		c = NetByteToStrChar[c];
		if (!c) {
			break;
		}
		// translate all fmt spec to avoid crash bugs
		if (c == '%') {
			c = '.';
		}

		string[l] = (char)c;
		l++;
	} while (l < sizeof(string) - 1);

	string[l] = 0;

	return string;
}

char* MSG_ReadScrambledBigString_ver_15(msg_t* msg) {
	static char	string[BIG_INFO_STRING];
    int l;
    int c;

	l = 0;
	do {
		c = MSG_ReadByte(msg);		// use ReadByte so -1 is out of bounds
		if (c == -1) {
			break;
		}

		c = NetByteToStrChar[c];
		if (!c) {
			break;
		}
		// translate all fmt spec to avoid crash bugs
		if (c == '%') {
			c = '.';
		}

		string[l] = (char)c;
		l++;
	} while (l < sizeof(string) - 1);

	string[l] = 0;

	return string;
}

char* MSG_ReadScrambledString_ver_6(msg_t* msg) {
	return MSG_ReadString(msg);
}

char* MSG_ReadScrambledBigString_ver_6(msg_t* msg) {
	return MSG_ReadBigString(msg);
}

char* MSG_ReadScrambledString(msg_t* msg) {
	if (MSG_IsProtocolVersion15()) {
		return MSG_ReadScrambledString_ver_15(msg);
    } else {
        return MSG_ReadScrambledString_ver_6(msg);
	}
}

char* MSG_ReadScrambledBigString(msg_t* msg) {
	if (MSG_IsProtocolVersion15()) {
		return MSG_ReadScrambledBigString_ver_15(msg);
    } else {
        return MSG_ReadScrambledBigString_ver_6(msg);
	}
}

char *MSG_ReadString( msg_t *msg ) {
	static char	string[MAX_STRING_CHARS];
	int l;
	int c;
	
	l = 0;
	do {
		c = MSG_ReadByte(msg);		// use ReadByte so -1 is out of bounds
		if ( c == -1 || c == 0 ) {
			break;
		}
		// translate all fmt spec to avoid crash bugs
		if ( c == '%' ) {
			c = '.';
		}

		string[l] = (char)c;
		l++;
	} while (l < sizeof(string)-1);
	
	string[l] = 0;
	
	return string;
}

char *MSG_ReadBigString( msg_t *msg ) {
	static char	string[BIG_INFO_STRING];
	int l;
	int c;
	
	l = 0;
	do {
		c = MSG_ReadByte(msg);		// use ReadByte so -1 is out of bounds
		if ( c == -1 || c == 0 ) {
			break;
		}
		// translate all fmt spec to avoid crash bugs
		if ( c == '%' ) {
			c = '.';
		}

		string[l] = (char)c;
		l++;
	} while (l < sizeof(string)-1);
	
	string[l] = 0;
	
	return string;
}

char *MSG_ReadStringLine( msg_t *msg ) {
	static char	string[MAX_STRING_CHARS];
	int		l,c;

	l = 0;
	do {
		c = MSG_ReadByte(msg);		// use ReadByte so -1 is out of bounds
		if (c == -1 || c == 0 || c == '\n') {
			break;
		}
		// translate all fmt spec to avoid crash bugs
		if ( c == '%' ) {
			c = '.';
		}

		string[l] = c;
		l++;
	} while (l < sizeof(string)-1);
	
	string[l] = 0;
	
	return string;
}

void MSG_GetNullEntityState(entityState_t *nullState) {

	Com_Memset( nullState, 0, sizeof(entityState_t) );
	nullState->alpha = 1.0f;
	nullState->scale = 1.0f;
	nullState->parent = ENTITYNUM_NONE;
	nullState->constantLight = 0xffffff;
	nullState->renderfx = 16;
	nullState->bone_tag[4] = -1;
	nullState->bone_tag[3] = -1;
	nullState->bone_tag[2] = -1;
	nullState->bone_tag[1] = -1;
	nullState->bone_tag[0] = -1;
}

float MSG_ReadAngle8( msg_t *msg ) {
	return BYTE2ANGLE(MSG_ReadShort(msg));
}

float MSG_ReadAngle16( msg_t *msg ) {
	return SHORT2ANGLE(MSG_ReadShort(msg));
}

void MSG_ReadData( msg_t *msg, void *data, int len ) {
	int		i;

	for (i=0 ; i<len ; i++) {
		((byte *)data)[i] = MSG_ReadByte (msg);
	}
}

// a string hasher which gives the same hash value even if the
// string is later modified via the legacy MSG read/write code
int MSG_HashKey(const char *string, int maxlen) {
	int hash, i;

	hash = 0;
	for (i = 0; i < maxlen && string[i] != '\0'; i++) {
		hash += (signed char)string[i] * (119 + i);
	}
	hash = (hash ^ (hash >> 10) ^ (hash >> 20));
	return hash;
}

/*
=============================================================================

delta functions
  
=============================================================================
*/

extern "C" cvar_t *cl_shownet;

#define	LOG(x) if( cl_shownet->integer == 4 ) { Com_Printf("%s ", x ); };

void MSG_WriteDelta( msg_t *msg, int oldV, int newV, int bits ) {
	if ( oldV == newV ) {
		MSG_WriteBits( msg, 0, 1 );
		return;
	}
	MSG_WriteBits( msg, 1, 1 );
	MSG_WriteBits( msg, newV, bits );
}

int	MSG_ReadDelta( msg_t *msg, int oldV, int bits ) {
	if ( MSG_ReadBits( msg, 1 ) ) {
		return MSG_ReadBits( msg, bits );
	}
	return oldV;
}

void MSG_WriteDeltaFloat( msg_t *msg, float oldV, float newV ) {
	if ( oldV == newV ) {
		MSG_WriteBits( msg, 0, 1 );
		return;
	}
	MSG_WriteBits( msg, 1, 1 );
	MSG_WriteBits( msg, *(int *)&newV, 32 );
}

float MSG_ReadDeltaFloat( msg_t *msg, float oldV ) {
	if ( MSG_ReadBits( msg, 1 ) ) {
		float	newV;

		*(int *)&newV = MSG_ReadBits( msg, 32 );
		return newV;
	}
	return oldV;
}

/*
=============================================================================

delta functions with keys
  
=============================================================================
*/

unsigned int kbitmask[32] = {
	0x00000001, 0x00000003, 0x00000007, 0x0000000F,
	0x0000001F,	0x0000003F,	0x0000007F,	0x000000FF,
	0x000001FF,	0x000003FF,	0x000007FF,	0x00000FFF,
	0x00001FFF,	0x00003FFF,	0x00007FFF,	0x0000FFFF,
	0x0001FFFF,	0x0003FFFF,	0x0007FFFF,	0x000FFFFF,
	0x001FFFFf,	0x003FFFFF,	0x007FFFFF,	0x00FFFFFF,
	0x01FFFFFF,	0x03FFFFFF,	0x07FFFFFF,	0x0FFFFFFF,
	0x1FFFFFFF,	0x3FFFFFFF,	0x7FFFFFFF,	0xFFFFFFFF,
};

void MSG_WriteDeltaKey( msg_t *msg, int key, int oldV, int newV, int bits ) {
	if ( oldV == newV ) {
		MSG_WriteBits( msg, 0, 1 );
		return;
	}
	MSG_WriteBits( msg, 1, 1 );
	MSG_WriteBits( msg, newV ^ key, bits );
}

int	MSG_ReadDeltaKey( msg_t *msg, int key, int oldV, int bits ) {
	if ( MSG_ReadBits( msg, 1 ) ) {
		return MSG_ReadBits( msg, bits ) ^ (key & kbitmask[bits]);
	}
	return oldV;
}

void MSG_WriteDeltaKeyFloat( msg_t *msg, int key, float oldV, float newV ) {
	if ( oldV == newV ) {
		MSG_WriteBits( msg, 0, 1 );
		return;
	}
	MSG_WriteBits( msg, 1, 1 );
	MSG_WriteBits( msg, (*(int *)&newV) ^ key, 32 );
}

float MSG_ReadDeltaKeyFloat( msg_t *msg, int key, float oldV ) {
	if ( MSG_ReadBits( msg, 1 ) ) {
		float	newV;

		*(int *)&newV = MSG_ReadBits( msg, 32 ) ^ key;
		return newV;
	}
	return oldV;
}


/*
============================================================================

usercmd_t communication

FAKK2's usercmd_t (Ritual q_shared.h) carries 8 button bits and a weapon byte.

============================================================================
*/

/*
=====================
MSG_WriteDeltaUsercmd
=====================
*/
void MSG_WriteDeltaUsercmd( msg_t *msg, usercmd_t *from, usercmd_t *to ) {
	if ( to->serverTime - from->serverTime < 256 ) {
		MSG_WriteBits( msg, 1, 1 );
		MSG_WriteBits( msg, to->serverTime - from->serverTime, 8 );
	} else {
		MSG_WriteBits( msg, 0, 1 );
		MSG_WriteBits( msg, to->serverTime, 32 );
	}

	MSG_WriteDelta( msg, from->msec, to->msec, 8 );
	MSG_WriteDelta( msg, from->angles[0], to->angles[0], 16 );
	MSG_WriteDelta( msg, from->angles[1], to->angles[1], 16 );
	MSG_WriteDelta( msg, from->angles[2], to->angles[2], 16 );
	MSG_WriteDelta( msg, from->forwardmove, to->forwardmove, 8 );
	MSG_WriteDelta( msg, from->rightmove, to->rightmove, 8 );
	MSG_WriteDelta( msg, from->upmove, to->upmove, 8 );
	MSG_WriteDelta( msg, from->buttons, to->buttons, 8 );
	MSG_WriteDelta( msg, from->weapon, to->weapon, 8 );
}

/*
=====================
MSG_ReadDeltaUsercmd
=====================
*/
void MSG_ReadDeltaUsercmd( msg_t *msg, usercmd_t *from, usercmd_t *to ) {
	if ( MSG_ReadBits( msg, 1 ) ) {
		to->serverTime = from->serverTime + MSG_ReadBits( msg, 8 );
	} else {
		to->serverTime = MSG_ReadBits( msg, 32 );
	}
	to->msec = (byte)MSG_ReadDelta( msg, from->msec, 8 );
	to->angles[0] = (short)MSG_ReadDelta( msg, from->angles[0], 16 );
	to->angles[1] = (short)MSG_ReadDelta( msg, from->angles[1], 16 );
	to->angles[2] = (short)MSG_ReadDelta( msg, from->angles[2], 16 );
	to->forwardmove = (signed char)MSG_ReadDelta( msg, from->forwardmove, 8 );
	to->rightmove = (signed char)MSG_ReadDelta( msg, from->rightmove, 8 );
	to->upmove = (signed char)MSG_ReadDelta( msg, from->upmove, 8 );
	to->buttons = (byte)MSG_ReadDelta( msg, from->buttons, 8 );
	to->weapon = (byte)MSG_ReadDelta( msg, from->weapon, 8 );
}

/*
=====================
MSG_WriteDeltaUsercmdKey
=====================
*/
void MSG_WriteDeltaUsercmdKey( msg_t *msg, int key, usercmd_t *from, usercmd_t *to ) {
	if ( to->serverTime - from->serverTime < 256 ) {
		MSG_WriteBits( msg, 1, 1 );
		MSG_WriteBits( msg, to->serverTime - from->serverTime, 8 );
	} else {
		MSG_WriteBits( msg, 0, 1 );
		MSG_WriteBits( msg, to->serverTime, 32 );
	}
	if ( from->msec == to->msec &&
		from->angles[0] == to->angles[0] &&
		from->angles[1] == to->angles[1] &&
		from->angles[2] == to->angles[2] &&
		from->forwardmove == to->forwardmove &&
		from->rightmove == to->rightmove &&
		from->upmove == to->upmove &&
		from->buttons == to->buttons &&
		from->weapon == to->weapon )
	{
		// no change
		MSG_WriteBits( msg, 0, 1 );
		oldsize += 7;
		return;
	}

	key ^= to->serverTime;
	MSG_WriteBits( msg, 1, 1 );
	MSG_WriteDeltaKey( msg, key, from->msec, to->msec, 8 );
	MSG_WriteDeltaKey( msg, key, from->angles[0], to->angles[0], 16 );
	MSG_WriteDeltaKey( msg, key, from->angles[1], to->angles[1], 16 );
	MSG_WriteDeltaKey( msg, key, from->angles[2], to->angles[2], 16 );
	MSG_WriteDeltaKey( msg, key, from->forwardmove, to->forwardmove, 8 );
	MSG_WriteDeltaKey( msg, key, from->rightmove, to->rightmove, 8 );
	MSG_WriteDeltaKey( msg, key, from->upmove, to->upmove, 8 );
	MSG_WriteDeltaKey( msg, key, from->buttons, to->buttons, 8 );
	MSG_WriteDeltaKey( msg, key, from->weapon, to->weapon, 8 );
}

/*
=====================
MSG_ReadDeltaUsercmdKey
=====================
*/
void MSG_ReadDeltaUsercmdKey( msg_t *msg, int key, usercmd_t *from, usercmd_t *to ) {
	if ( MSG_ReadBits( msg, 1 ) ) {
		to->serverTime = from->serverTime + MSG_ReadBits( msg, 8 );
	} else {
		to->serverTime = MSG_ReadBits( msg, 32 );
	}
	if ( MSG_ReadBits( msg, 1 ) ) {
		key ^= to->serverTime;
		to->msec = (byte)MSG_ReadDeltaKey( msg, key, from->msec, 8 );
		to->angles[0] = (short)MSG_ReadDeltaKey( msg, key, from->angles[0], 16 );
		to->angles[1] = (short)MSG_ReadDeltaKey( msg, key, from->angles[1], 16 );
		to->angles[2] = (short)MSG_ReadDeltaKey( msg, key, from->angles[2], 16 );
		to->forwardmove = (signed char)MSG_ReadDeltaKey( msg, key, from->forwardmove, 8 );
		to->rightmove = (signed char)MSG_ReadDeltaKey( msg, key, from->rightmove, 8 );
		to->upmove = (signed char)MSG_ReadDeltaKey( msg, key, from->upmove, 8 );
		to->buttons = (byte)MSG_ReadDeltaKey( msg, key, from->buttons, 8 );
		to->weapon = (byte)MSG_ReadDeltaKey( msg, key, from->weapon, 8 );
	} else {
		to->msec = from->msec;
		to->angles[0] = from->angles[0];
		to->angles[1] = from->angles[1];
		to->angles[2] = from->angles[2];
		to->forwardmove = from->forwardmove;
		to->rightmove = from->rightmove;
		to->upmove = from->upmove;
		to->buttons = from->buttons;
		to->weapon = from->weapon;
	}
}

void MSG_WriteDeltaEyeInfo(msg_t* msg, usereyes_t* from, usereyes_t* to) {

	if (to->angles[0] != from->angles[0] || to->angles[1] != from->angles[1] || to->ofs[0] != from->ofs[0] || to->ofs[1] != from->ofs[1] || to->ofs[2] != from->ofs[2]) {
		MSG_WriteBits(msg, 1, 1);
		MSG_WriteDelta(msg, from->ofs[0], to->ofs[0], 8);
		MSG_WriteDelta(msg, from->ofs[1], to->ofs[1], 8);
		MSG_WriteDelta(msg, from->ofs[2], to->ofs[2], 8);

		MSG_WriteDeltaFloat(msg, from->angles[0], to->angles[0]);
		MSG_WriteDeltaFloat(msg, from->angles[1], to->angles[1]);
	}
	else {
		MSG_WriteBits(msg, 0, 1);
		oldsize += 7;
	}
}

void MSG_ReadDeltaEyeInfo(msg_t* msg, usereyes_t* from, usereyes_t* to) {

	if (MSG_ReadBits(msg, 1)) {
		to->ofs[0] = MSG_ReadDelta(msg, from->ofs[0], 8);
		to->ofs[1] = MSG_ReadDelta(msg, from->ofs[1], 8);
		to->ofs[2] = MSG_ReadDelta(msg, from->ofs[2], 8);

		to->angles[0] = MSG_ReadDeltaFloat(msg, from->angles[0]);
		to->angles[1] = MSG_ReadDeltaFloat(msg, from->angles[1]);
	}
	else {
		to->angles[0] = from->angles[0];
		to->angles[1] = from->angles[1];

		to->ofs[0] = from->ofs[0];
		to->ofs[1] = from->ofs[1];
		to->ofs[2] = from->ofs[2];
	}

}

/*
=============================================================================

FAKK2 delta compression for entityState_t and playerState_t

The field tables below are generated from the FAKK2 structures in
q_shared.h (Ritual's game API v4 layout). Every field listed round-trips
exactly:

  - 1-byte fields are sent as 8 bits;
  - integer fields are sent as all 32 bits, so any value survives;
  - float fields are sent as a 13-bit integer when they hold a small whole
    number (and are not negative zero), otherwise as their raw 32 bits.

Fields the FAKK2 header marks "not sent over" (bone_quat, bindparent, quat,
mat, ping) and the groundTrace entity pointer are not in the tables. A read
starts from the "from" state, so they keep its values.

Change detection compares field bytes, so -0.0 against 0.0 and NaN payloads
are deltas like any other change.

=============================================================================
*/

typedef enum {
	NF_BYTE,	// 1 byte, sent as 8 bits
	NF_INT,		// 4-byte integer, sent as 32 bits
	NF_FLOAT	// 4-byte float, small-integer or raw 32 bits
} netFieldType_t;

typedef struct {
	const char		*name;
	size_t			offset;
	netFieldType_t	type;
} netField_t;

#define	FLOAT_INT_BITS	13
#define	FLOAT_INT_BIAS	(1<<(FLOAT_INT_BITS-1))

static size_t MSG_FieldSize( netFieldType_t type ) {
	return type == NF_BYTE ? 1 : 4;
}

static qboolean MSG_FieldChanged( const netField_t *field, const void *from, const void *to ) {
	const byte *fromF = (const byte *)from + field->offset;
	const byte *toF = (const byte *)to + field->offset;

	return memcmp( fromF, toF, MSG_FieldSize( field->type ) ) ? qtrue : qfalse;
}

static void MSG_WriteField( msg_t *msg, const netField_t *field, const void *to ) {
	const byte *toF = (const byte *)to + field->offset;

	switch ( field->type ) {
	case NF_BYTE:
		MSG_WriteBits( msg, *toF, 8 );
		break;
	case NF_INT: {
		int value;
		memcpy( &value, toF, sizeof( value ) );
		MSG_WriteBits( msg, value, 32 );
		break;
	}
	case NF_FLOAT: {
		float	fullFloat;
		int		raw;

		memcpy( &fullFloat, toF, sizeof( fullFloat ) );
		// the range test is false for NaN, so NaN goes out raw
		if ( fullFloat >= -FLOAT_INT_BIAS && fullFloat < FLOAT_INT_BIAS ) {
			int trunc = (int)fullFloat;
			if ( (float)trunc == fullFloat && !( trunc == 0 && signbit( fullFloat ) ) ) {
				MSG_WriteBits( msg, 0, 1 );
				MSG_WriteBits( msg, trunc + FLOAT_INT_BIAS, FLOAT_INT_BITS );
				break;
			}
		}
		memcpy( &raw, toF, sizeof( raw ) );
		MSG_WriteBits( msg, 1, 1 );
		MSG_WriteBits( msg, raw, 32 );
		break;
	}
	}
}

static void MSG_ReadField( msg_t *msg, const netField_t *field, void *to ) {
	byte *toF = (byte *)to + field->offset;

	switch ( field->type ) {
	case NF_BYTE:
		*toF = (byte)MSG_ReadBits( msg, 8 );
		break;
	case NF_INT: {
		int value = MSG_ReadBits( msg, 32 );
		memcpy( toF, &value, sizeof( value ) );
		break;
	}
	case NF_FLOAT:
		if ( MSG_ReadBits( msg, 1 ) == 0 ) {
			float value = (float)( MSG_ReadBits( msg, FLOAT_INT_BITS ) - FLOAT_INT_BIAS );
			memcpy( toF, &value, sizeof( value ) );
		} else {
			int raw = MSG_ReadBits( msg, 32 );
			memcpy( toF, &raw, sizeof( raw ) );
		}
		break;
	}
}

// Returns one past the index of the last field that differs, or 0 when the
// two states are identical over the table.
static int MSG_LastChangedField( const netField_t *fields, int numFields, const void *from, const void *to ) {
	int i, lc = 0;

	for ( i = 0; i < numFields; i++ ) {
		if ( MSG_FieldChanged( &fields[i], from, to ) ) {
			lc = i + 1;
		}
	}
	return lc;
}

static void MSG_WriteFieldList( msg_t *msg, const netField_t *fields, int lc, const void *from, const void *to ) {
	int i;

	MSG_WriteByte( msg, lc );
	for ( i = 0; i < lc; i++ ) {
		if ( !MSG_FieldChanged( &fields[i], from, to ) ) {
			MSG_WriteBits( msg, 0, 1 );
			continue;
		}
		MSG_WriteBits( msg, 1, 1 );
		MSG_WriteField( msg, &fields[i], to );
	}
}

static void MSG_ReadFieldList( msg_t *msg, const netField_t *fields, int numFields, void *to, const char *what ) {
	int i, lc;

	lc = MSG_ReadByte( msg );
	if ( lc > numFields ) {
		Com_Error( ERR_DROP, "%s: %i changed fields, more than the %i in the table", what, lc, numFields );
	}
	for ( i = 0; i < lc; i++ ) {
		if ( MSG_ReadBits( msg, 1 ) ) {
			MSG_ReadField( msg, &fields[i], to );
		}
	}
}

/*
=============================================================================

entityState_t communication

=============================================================================
*/

#define	NETF(x, t) #x, offsetof(entityState_t, x), t
#define NETF_VEC3(x) { NETF(x[0], NF_FLOAT) }, { NETF(x[1], NF_FLOAT) }, { NETF(x[2], NF_FLOAT) }
#define NETF_TR(x) \
	{ NETF(x.trType, NF_INT) }, { NETF(x.trTime, NF_INT) }, { NETF(x.trDuration, NF_INT) }, \
	NETF_VEC3(x.trBase), NETF_VEC3(x.trDelta)
#define NETF_BONE(n) { NETF(bone_tag[n], NF_INT) }, NETF_VEC3(bone_angles[n])
#define NETF_SURF4(n) \
	{ NETF(surfaces[n], NF_BYTE) }, { NETF(surfaces[n + 1], NF_BYTE) }, \
	{ NETF(surfaces[n + 2], NF_BYTE) }, { NETF(surfaces[n + 3], NF_BYTE) }

// "number" is not in the table: it is sent ahead of every delta.
// Ordered roughly by how often a field changes, so the change count stays low.
static const netField_t entityStateFields[] =
{
	NETF_VEC3(netorigin),
	NETF_VEC3(origin),
	NETF_VEC3(netangles),
	NETF_VEC3(angles),
	{ NETF(frame, NF_INT) },
	{ NETF(anim, NF_INT) },
	{ NETF(torso_frame, NF_INT) },
	{ NETF(torso_anim, NF_INT) },
	{ NETF(crossblend_time, NF_INT) },
	{ NETF(torso_crossblend_time, NF_INT) },
	NETF_TR(pos),
	NETF_TR(apos),
	{ NETF(eType, NF_INT) },
	{ NETF(eFlags, NF_INT) },
	{ NETF(modelindex, NF_INT) },
	{ NETF(skinNum, NF_INT) },
	{ NETF(solid, NF_INT) },
	{ NETF(groundEntityNum, NF_INT) },
	{ NETF(clientNum, NF_INT) },
	{ NETF(renderfx, NF_INT) },
	{ NETF(scale, NF_FLOAT) },
	{ NETF(alpha, NF_FLOAT) },
	{ NETF(constantLight, NF_INT) },
	{ NETF(loopSound, NF_INT) },
	{ NETF(loopSoundVolume, NF_FLOAT) },
	{ NETF(loopSoundMinDist, NF_FLOAT) },
	{ NETF(parent, NF_INT) },
	{ NETF(tag_num, NF_INT) },
	{ NETF(attach_use_angles, NF_INT) },
	NETF_VEC3(attach_offset),
	NETF_VEC3(origin2),
	NETF_BONE(0),
	NETF_BONE(1),
	NETF_BONE(2),
	NETF_BONE(3),
	NETF_BONE(4),
	NETF_SURF4(0),
	NETF_SURF4(4),
	NETF_SURF4(8),
	NETF_SURF4(12),
	NETF_SURF4(16),
	NETF_SURF4(20),
	NETF_SURF4(24),
	NETF_SURF4(28),
};

static const int numEntityStateFields = ARRAY_LEN( entityStateFields );

static_assert( ARRAY_LEN( entityStateFields ) < 256, "change count must fit in a byte" );
static_assert( MAX_MODEL_SURFACES == 32, "the surfaces rows assume 32 surfaces" );
static_assert( NUM_BONE_CONTROLLERS == 5, "the bone rows assume 5 controllers" );

void MSG_WriteEntityNum( msg_t *sb, short number ) {
	MSG_WriteBits( sb, number, GENTITYNUM_BITS );
}

unsigned short MSG_ReadEntityNum( msg_t *sb ) {
	return (unsigned short)MSG_ReadBits( sb, GENTITYNUM_BITS );
}

/*
==================
MSG_WriteDeltaEntity

Writes part of a packetentities message, including the entity number.
Can delta from either a baseline or a previous packet_entity
If to is NULL, a remove entity update will be sent
If force is not set, then nothing at all will be generated if the entity is
identical, under the assumption that the in-order delta code will catch it.
==================
*/
void MSG_WriteDeltaEntity( msg_t *msg, entityState_t *from, entityState_t *to, qboolean force ) {
	int lc;

	// a NULL to is a delta remove message
	if ( to == NULL ) {
		if ( from == NULL ) {
			return;
		}
		MSG_WriteEntityNum( msg, (short)from->number );
		MSG_WriteBits( msg, 1, 1 );
		return;
	}

	if ( to->number < 0 || to->number >= MAX_GENTITIES ) {
		Com_Error( ERR_FATAL, "MSG_WriteDeltaEntity: Bad entity number: %i", to->number );
	}

	lc = MSG_LastChangedField( entityStateFields, numEntityStateFields, from, to );
	if ( lc == 0 ) {
		// nothing at all changed
		if ( !force ) {
			return;		// nothing at all
		}
		// write two bits for no change
		MSG_WriteEntityNum( msg, (short)to->number );
		MSG_WriteBits( msg, 0, 1 );		// not removed
		MSG_WriteBits( msg, 0, 1 );		// no delta
		return;
	}

	MSG_WriteEntityNum( msg, (short)to->number );
	MSG_WriteBits( msg, 0, 1 );			// not removed
	MSG_WriteBits( msg, 1, 1 );			// we have a delta
	MSG_WriteFieldList( msg, entityStateFields, lc, from, to );
}

/*
==================
MSG_ReadDeltaEntity

The entity number has already been read from the message, which
is how the from state is identified.

If the delta removes the entity, entityState_t->number will be set to MAX_GENTITIES-1

Can go from either a baseline or a previous packet_entity
==================
*/
void MSG_ReadDeltaEntity( msg_t *msg, entityState_t *from, entityState_t *to, int number ) {
	if ( number < 0 || number >= MAX_GENTITIES ) {
		Com_Error( ERR_DROP, "Bad delta entity number: %i", number );
	}

	// check for a remove
	if ( MSG_ReadBits( msg, 1 ) == 1 ) {
		Com_Memset( to, 0, sizeof( *to ) );
		to->number = MAX_GENTITIES - 1;
		return;
	}

	*to = *from;
	to->number = number;

	// check for no delta
	if ( MSG_ReadBits( msg, 1 ) == 0 ) {
		return;
	}

	MSG_ReadFieldList( msg, entityStateFields, numEntityStateFields, to, "MSG_ReadDeltaEntity" );
}

/*
=============================================================================

playerState_t communication

=============================================================================
*/

#define	PSF(x, t) #x, offsetof(playerState_t, x), t
#define PSF_VEC3(x) { PSF(x[0], NF_FLOAT) }, { PSF(x[1], NF_FLOAT) }, { PSF(x[2], NF_FLOAT) }

static const netField_t playerStateFields[] =
{
	{ PSF(commandTime, NF_INT) },
	PSF_VEC3(origin),
	PSF_VEC3(velocity),
	PSF_VEC3(viewangles),
	{ PSF(bobCycle, NF_INT) },
	{ PSF(pm_runtime, NF_INT) },
	{ PSF(pm_flags, NF_INT) },
	{ PSF(pm_time, NF_INT) },
	{ PSF(pm_type, NF_INT) },
	{ PSF(groundEntityNum, NF_INT) },
	{ PSF(walking, NF_INT) },
	{ PSF(groundPlane, NF_INT) },
	{ PSF(feetfalling, NF_INT) },
	PSF_VEC3(falldir),
	{ PSF(groundTrace.allsolid, NF_INT) },
	{ PSF(groundTrace.startsolid, NF_INT) },
	{ PSF(groundTrace.fraction, NF_FLOAT) },
	PSF_VEC3(groundTrace.endpos),
	PSF_VEC3(groundTrace.plane.normal),
	{ PSF(groundTrace.plane.dist, NF_FLOAT) },
	{ PSF(groundTrace.plane.type, NF_BYTE) },
	{ PSF(groundTrace.plane.signbits, NF_BYTE) },
	{ PSF(groundTrace.plane.pad[0], NF_BYTE) },
	{ PSF(groundTrace.plane.pad[1], NF_BYTE) },
	{ PSF(groundTrace.surfaceFlags, NF_INT) },
	{ PSF(groundTrace.contents, NF_INT) },
	{ PSF(groundTrace.entityNum, NF_INT) },
	{ PSF(gravity, NF_INT) },
	{ PSF(speed, NF_INT) },
	{ PSF(delta_angles[0], NF_INT) },
	{ PSF(delta_angles[1], NF_INT) },
	{ PSF(delta_angles[2], NF_INT) },
	{ PSF(viewheight, NF_INT) },
	{ PSF(clientNum, NF_INT) },
	{ PSF(fov, NF_FLOAT) },
	{ PSF(blend[0], NF_FLOAT) },
	{ PSF(blend[1], NF_FLOAT) },
	{ PSF(blend[2], NF_FLOAT) },
	{ PSF(blend[3], NF_FLOAT) },
	PSF_VEC3(damage_angles),
	PSF_VEC3(camera_origin),
	PSF_VEC3(camera_angles),
	{ PSF(camera_time, NF_FLOAT) },
	PSF_VEC3(camera_offset),
	{ PSF(camera_flags, NF_INT) },
	{ PSF(current_music_mood, NF_INT) },
	{ PSF(fallback_music_mood, NF_INT) },
	{ PSF(music_volume, NF_FLOAT) },
	{ PSF(music_volume_fade_time, NF_FLOAT) },
	{ PSF(reverb_type, NF_INT) },
	{ PSF(reverb_level, NF_FLOAT) },
};

static const int numPlayerStateFields = ARRAY_LEN( playerStateFields );

static_assert( ARRAY_LEN( playerStateFields ) < 256, "change count must fit in a byte" );

// The integer arrays at the end of playerState_t are sent as a change mask
// followed by the changed elements.
typedef struct {
	const char	*name;
	size_t		offset;
	int			count;
} netArray_t;

#define PSA(x) { #x, offsetof(playerState_t, x), (int)ARRAY_LEN(((playerState_t *)0)->x) }

static const netArray_t playerStateArrays[] =
{
	PSA(stats),
	PSA(activeItems),
	PSA(inventory_name_index),
	PSA(ammo_name_index),
	PSA(ammo_amount),
	PSA(max_ammo_amount),
};

static_assert( MAX_STATS <= 32 && MAX_ACTIVE_ITEMS <= 32 && MAX_INVENTORY <= 32
	&& MAX_AMMO <= 32 && MAX_AMMOCOUNT <= 32, "array change masks are 32 bits" );

static void MSG_WriteDeltaArrays( msg_t *msg, const playerState_t *from, const playerState_t *to ) {
	size_t a;

	for ( a = 0; a < ARRAY_LEN( playerStateArrays ); a++ ) {
		const netArray_t *arr = &playerStateArrays[a];
		const int *fromA = (const int *)( (const byte *)from + arr->offset );
		const int *toA = (const int *)( (const byte *)to + arr->offset );
		unsigned int mask = 0;
		int i;

		for ( i = 0; i < arr->count; i++ ) {
			if ( fromA[i] != toA[i] ) {
				mask |= 1u << i;
			}
		}
		if ( !mask ) {
			MSG_WriteBits( msg, 0, 1 );
			continue;
		}
		MSG_WriteBits( msg, 1, 1 );
		MSG_WriteBits( msg, (int)mask, arr->count );
		for ( i = 0; i < arr->count; i++ ) {
			if ( mask & ( 1u << i ) ) {
				MSG_WriteBits( msg, toA[i], 32 );
			}
		}
	}
}

static void MSG_ReadDeltaArrays( msg_t *msg, playerState_t *to ) {
	size_t a;

	for ( a = 0; a < ARRAY_LEN( playerStateArrays ); a++ ) {
		const netArray_t *arr = &playerStateArrays[a];
		int *toA = (int *)( (byte *)to + arr->offset );
		unsigned int mask;
		int i;

		if ( !MSG_ReadBits( msg, 1 ) ) {
			continue;
		}
		mask = (unsigned int)MSG_ReadBits( msg, arr->count );
		for ( i = 0; i < arr->count; i++ ) {
			if ( mask & ( 1u << i ) ) {
				toA[i] = MSG_ReadBits( msg, 32 );
			}
		}
	}
}

/*
=============
MSG_WriteDeltaPlayerstate

A NULL from delta-compresses against an all-zero state.
=============
*/
void MSG_WriteDeltaPlayerstate( msg_t *msg, playerState_t *from, playerState_t *to ) {
	playerState_t	dummy;

	if ( !from ) {
		from = &dummy;
		Com_Memset( &dummy, 0, sizeof( dummy ) );
	}

	MSG_WriteFieldList( msg, playerStateFields,
		MSG_LastChangedField( playerStateFields, numPlayerStateFields, from, to ), from, to );
	MSG_WriteDeltaArrays( msg, from, to );
}

/*
===================
MSG_ReadDeltaPlayerstate
===================
*/
void MSG_ReadDeltaPlayerstate( msg_t *msg, playerState_t *from, playerState_t *to ) {
	playerState_t	dummy;

	if ( !from ) {
		from = &dummy;
		Com_Memset( &dummy, 0, sizeof( dummy ) );
	}
	*to = *from;

	MSG_ReadFieldList( msg, playerStateFields, numPlayerStateFields, to, "MSG_ReadDeltaPlayerstate" );
	MSG_ReadDeltaArrays( msg, to );
}

/*
=================
MSG_ReportChangeVectors_f

Prints the Huffman symbol counts gathered since startup, for tuning msg_hData.
=================
*/
void MSG_ReportChangeVectors_f( void ) {
#if NET_MESSAGE_PROFILING
	int i;

	for ( i = 0; i < 256; i++ ) {
		if ( huffstats[i] ) {
			Com_Printf( "%3i: %i\n", i, huffstats[i] );
		}
	}
#else
	Com_Printf( "Network message profiling is not built in.\n" );
#endif
}

/*
==================
MSG_ReadSounds

read the sounds from the snapshot...
1:1 translated from assembly code
==================
*/
void MSG_ReadSounds(msg_t* msg, server_sound_t* sounds, int* snapshot_number_of_sounds) {

	int		fubar;
	int		i;

	if (MSG_ReadBits(msg, 1)) {
		fubar = MSG_ReadBits(msg, 7);

		if (fubar <= 64) {
			*snapshot_number_of_sounds = fubar;
			for (i = 0; i < fubar; i++) {
				if (MSG_ReadBits(msg, 1) == 1) {
					sounds[i].entity_number = MSG_ReadBits(msg, 10);
					sounds[i].channel = MSG_ReadBits(msg, 7);
					sounds[i].stop_flag = qtrue; // su44 was here
				}
				else {
					sounds[i].stop_flag = qfalse;
					sounds[i].streamed = (qboolean)MSG_ReadBits(msg, 1);
					if (MSG_ReadBits(msg, 1) == 1) {
						sounds[i].origin[0] = MSG_ReadFloat(msg);
						sounds[i].origin[1] = MSG_ReadFloat(msg);
						sounds[i].origin[2] = MSG_ReadFloat(msg);
					}
					else {
						sounds[i].origin[0] = 0;
						sounds[i].origin[1] = 0;
						sounds[i].origin[2] = 0;
					}
					sounds[i].entity_number = MSG_ReadBits(msg, 11);
					sounds[i].channel = MSG_ReadBits(msg, 7);
					sounds[i].sound_index = MSG_ReadBits(msg, 9);

					if (MSG_ReadBits(msg, 1) == 1) {
						sounds[i].volume = MSG_ReadFloat(msg);
					}
					else {
						sounds[i].volume = -1.0f;
					}

					if (MSG_ReadBits(msg, 1) == 1) {
						sounds[i].min_dist = MSG_ReadFloat(msg);
					}
					else {
						sounds[i].min_dist = -1.0f;
					}

					if (MSG_ReadBits(msg, 1) == 1) {
						sounds[i].pitch = MSG_ReadFloat(msg);
					}
					else {
						sounds[i].pitch = 1.0f; // su44 was here
					}

					sounds[i].maxDist = MSG_ReadFloat(msg);
				}
			}

		}
	}
}

/*
==================
MSG_WriteSounds

write the sounds to the snapshot...
1:1 translated from assembly code
==================
*/
void MSG_WriteSounds(msg_t* msg, server_sound_t* sounds, int snapshot_number_of_sounds) {

	int		i;

	if (!snapshot_number_of_sounds) {
		MSG_WriteBits(msg, 0, 1);
	}
	else {
		MSG_WriteBits(msg, 1, 1);
		MSG_WriteBits(msg, snapshot_number_of_sounds, 7);

		for (i = 0; i < snapshot_number_of_sounds; i++) {
			if (!sounds[i].stop_flag) {
				MSG_WriteBits(msg, 0, 1);
				MSG_WriteBits(msg, sounds[i].streamed, 1);

				if (sounds[i].origin[0] == 0.0f && sounds[i].origin[1] == 0.0f && sounds[i].origin[2] == 0.0f)
					MSG_WriteBits(msg, 0, 1);
				else {
					MSG_WriteBits(msg, 1, 1);
					MSG_WriteFloat(msg, sounds[i].origin[0]);
					MSG_WriteFloat(msg, sounds[i].origin[1]);
					MSG_WriteFloat(msg, sounds[i].origin[2]);
				}
				MSG_WriteBits(msg, sounds[i].entity_number, 11);
				MSG_WriteBits(msg, sounds[i].channel, 7);
				MSG_WriteBits(msg, sounds[i].sound_index, 9);

				if (sounds[i].volume != -1.0f) {
					MSG_WriteBits(msg, 1, 1);
					MSG_WriteFloat(msg, sounds[i].volume);
				}
				else {
					MSG_WriteBits(msg, 0, 1);
				}

				if (sounds[i].min_dist != -1.0f) {
					MSG_WriteBits(msg, 1, 1);
					MSG_WriteFloat(msg, sounds[i].min_dist);
				}
				else {
					MSG_WriteBits(msg, 0, 1);
				}

				if (sounds[i].pitch != -1.0f) {
					MSG_WriteBits(msg, 1, 1);
					MSG_WriteFloat(msg, sounds[i].pitch);
				}
				else {
					MSG_WriteBits(msg, 0, 1);
				}

				MSG_WriteFloat(msg, sounds[i].maxDist);
			}
			else {
				MSG_WriteBits(msg, 1, 1);
				MSG_WriteBits(msg, sounds[i].entity_number, 10);
				MSG_WriteBits(msg, sounds[i].channel, 7);
			}
		}
	}
}

float MSG_ReadServerFrameTime_ver_15(msg_t* msg) {
    return MSG_ReadFloat(msg);
}

float MSG_ReadServerFrameTime_ver_6(msg_t* msg, gameState_t* gameState) {
    return 1.f / atof(Info_ValueForKey(gameState->stringData + gameState->stringOffsets[CS_SERVERINFO], "sv_fps"));
}

float MSG_ReadServerFrameTime(msg_t* msg, gameState_t* gameState) {
    if (MSG_IsProtocolVersion15()) {
        return MSG_ReadServerFrameTime_ver_15(msg);
    } else {
        // smaller below version 15
        return MSG_ReadServerFrameTime_ver_6(msg, gameState);
    }
}

void MSG_WriteServerFrameTime_ver_15(msg_t* msg, float value) {
    MSG_WriteFloat(msg, value);
}

void MSG_WriteServerFrameTime_ver_6(msg_t* msg, float value) {
    // Nothing to write
}

void MSG_WriteServerFrameTime(msg_t* msg, float value) {
    if (MSG_IsProtocolVersion15()) {
        MSG_WriteServerFrameTime_ver_15(msg, value);
    }
    else {
        MSG_WriteServerFrameTime_ver_6(msg, value);
    }
}

int msg_hData[256] = {
250315,			// 0
41193,			// 1
6292,			// 2
7106,			// 3
3730,			// 4
3750,			// 5
6110,			// 6
23283,			// 7
33317,			// 8
6950,			// 9
7838,			// 10
9714,			// 11
9257,			// 12
17259,			// 13
3949,			// 14
1778,			// 15
8288,			// 16
1604,			// 17
1590,			// 18
1663,			// 19
1100,			// 20
1213,			// 21
1238,			// 22
1134,			// 23
1749,			// 24
1059,			// 25
1246,			// 26
1149,			// 27
1273,			// 28
4486,			// 29
2805,			// 30
3472,			// 31
21819,			// 32
1159,			// 33
1670,			// 34
1066,			// 35
1043,			// 36
1012,			// 37
1053,			// 38
1070,			// 39
1726,			// 40
888,			// 41
1180,			// 42
850,			// 43
960,			// 44
780,			// 45
1752,			// 46
3296,			// 47
10630,			// 48
4514,			// 49
5881,			// 50
2685,			// 51
4650,			// 52
3837,			// 53
2093,			// 54
1867,			// 55
2584,			// 56
1949,			// 57
1972,			// 58
940,			// 59
1134,			// 60
1788,			// 61
1670,			// 62
1206,			// 63
5719,			// 64
6128,			// 65
7222,			// 66
6654,			// 67
3710,			// 68
3795,			// 69
1492,			// 70
1524,			// 71
2215,			// 72
1140,			// 73
1355,			// 74
971,			// 75
2180,			// 76
1248,			// 77
1328,			// 78
1195,			// 79
1770,			// 80
1078,			// 81
1264,			// 82
1266,			// 83
1168,			// 84
965,			// 85
1155,			// 86
1186,			// 87
1347,			// 88
1228,			// 89
1529,			// 90
1600,			// 91
2617,			// 92
2048,			// 93
2546,			// 94
3275,			// 95
2410,			// 96
3585,			// 97
2504,			// 98
2800,			// 99
2675,			// 100
6146,			// 101
3663,			// 102
2840,			// 103
14253,			// 104
3164,			// 105
2221,			// 106
1687,			// 107
3208,			// 108
2739,			// 109
3512,			// 110
4796,			// 111
4091,			// 112
3515,			// 113
5288,			// 114
4016,			// 115
7937,			// 116
6031,			// 117
5360,			// 118
3924,			// 119
4892,			// 120
3743,			// 121
4566,			// 122
4807,			// 123
5852,			// 124
6400,			// 125
6225,			// 126
8291,			// 127
23243,			// 128
7838,			// 129
7073,			// 130
8935,			// 131
5437,			// 132
4483,			// 133
3641,			// 134
5256,			// 135
5312,			// 136
5328,			// 137
5370,			// 138
3492,			// 139
2458,			// 140
1694,			// 141
1821,			// 142
2121,			// 143
1916,			// 144
1149,			// 145
1516,			// 146
1367,			// 147
1236,			// 148
1029,			// 149
1258,			// 150
1104,			// 151
1245,			// 152
1006,			// 153
1149,			// 154
1025,			// 155
1241,			// 156
952,			// 157
1287,			// 158
997,			// 159
1713,			// 160
1009,			// 161
1187,			// 162
879,			// 163
1099,			// 164
929,			// 165
1078,			// 166
951,			// 167
1656,			// 168
930,			// 169
1153,			// 170
1030,			// 171
1262,			// 172
1062,			// 173
1214,			// 174
1060,			// 175
1621,			// 176
930,			// 177
1106,			// 178
912,			// 179
1034,			// 180
892,			// 181
1158,			// 182
990,			// 183
1175,			// 184
850,			// 185
1121,			// 186
903,			// 187
1087,			// 188
920,			// 189
1144,			// 190
1056,			// 191
3462,			// 192
2240,			// 193
4397,			// 194
12136,			// 195
7758,			// 196
1345,			// 197
1307,			// 198
3278,			// 199
1950,			// 200
886,			// 201
1023,			// 202
1112,			// 203
1077,			// 204
1042,			// 205
1061,			// 206
1071,			// 207
1484,			// 208
1001,			// 209
1096,			// 210
915,			// 211
1052,			// 212
995,			// 213
1070,			// 214
876,			// 215
1111,			// 216
851,			// 217
1059,			// 218
805,			// 219
1112,			// 220
923,			// 221
1103,			// 222
817,			// 223
1899,			// 224
1872,			// 225
976,			// 226
841,			// 227
1127,			// 228
956,			// 229
1159,			// 230
950,			// 231
7791,			// 232
954,			// 233
1289,			// 234
933,			// 235
1127,			// 236
3207,			// 237
1020,			// 238
927,			// 239
1355,			// 240
768,			// 241
1040,			// 242
745,			// 243
952,			// 244
805,			// 245
1073,			// 246
740,			// 247
1013,			// 248
805,			// 249
1008,			// 250
796,			// 251
996,			// 252
1057,			// 253
11457,			// 254
13504,			// 255
};

void MSG_initHuffman( void ) {
	int i,j;

	msgInit = qtrue;
	Huff_Init(&msgHuff);
	for(i=0;i<256;i++) {
		for (j=0;j<msg_hData[i];j++) {
			Huff_addRef(&msgHuff.compressor,	(byte)i);			// Do update
			Huff_addRef(&msgHuff.decompressor,	(byte)i);			// Do update
		}
	}
}
