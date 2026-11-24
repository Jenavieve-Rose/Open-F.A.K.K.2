/*
===========================================================================
Copyright (C) 1999-2005 Id Software, Inc.

This file is part of Open-F.A.K.K.2, under the GNU General Public License,
version 2 or later.
===========================================================================
*/
// tr_qcompat.c - the text and math helpers Quake3e's renderer takes from its
// own q_shared.c, which the engine's (openmohaa's) lacks or declares
// differently: the parser here takes const char ** and counts lines per
// parse session. tr_fakk.h maps the Quake3e names onto these.

#include "tr_local.h"

static char	r_token[MAX_TOKEN_CHARS];
static char	r_parseName[MAX_QPATH];
static int	r_parseLine;

void R_BeginParseSession( const char *name ) {
	r_parseLine = 1;
	Q_strncpyz( r_parseName, name, sizeof( r_parseName ) );
}

int R_GetCurrentParseLine( void ) {
	return r_parseLine;
}

// Skips white space and comments; *hasNewLines says whether a line ended.
static const char *R_SkipWhitespace( const char *data, qboolean *hasNewLines ) {
	int c;

	while ( ( c = *data ) <= ' ' ) {
		if ( !c ) {
			return NULL;
		}
		if ( c == '\n' ) {
			r_parseLine++;
			*hasNewLines = qtrue;
		}
		data++;
	}
	return data;
}

const char *R_ParseExt( const char **data_p, qboolean allowLineBreaks ) {
	int			c, len = 0;
	qboolean	hasNewLines = qfalse;
	const char	*data;

	data = *data_p;
	r_token[0] = '\0';

	if ( !data ) {
		*data_p = NULL;
		return r_token;
	}

	for ( ;; ) {
		data = R_SkipWhitespace( data, &hasNewLines );
		if ( !data ) {
			*data_p = NULL;
			return r_token;
		}
		if ( hasNewLines && !allowLineBreaks ) {
			*data_p = data;
			return r_token;
		}
		c = *data;
		if ( c == '/' && data[1] == '/' ) {
			data += 2;
			while ( *data && *data != '\n' ) {
				data++;
			}
		} else if ( c == '/' && data[1] == '*' ) {
			data += 2;
			while ( *data && ( *data != '*' || data[1] != '/' ) ) {
				if ( *data == '\n' ) {
					r_parseLine++;
				}
				data++;
			}
			if ( *data ) {
				data += 2;
			}
		} else {
			break;
		}
	}

	if ( c == '"' ) {
		data++;
		for ( ;; ) {
			c = *data++;
			if ( c == '"' || !c ) {
				r_token[len] = '\0';
				*data_p = c ? data : data - 1;
				return r_token;
			}
			if ( c == '\n' ) {
				r_parseLine++;
			}
			if ( len < MAX_TOKEN_CHARS - 1 ) {
				r_token[len++] = (char)c;
			}
		}
	}

	do {
		if ( len < MAX_TOKEN_CHARS - 1 ) {
			r_token[len++] = (char)c;
		}
		data++;
		c = *data;
	} while ( c > ' ' );

	r_token[len] = '\0';
	*data_p = data;
	return r_token;
}

const char *R_Parse( const char **data_p ) {
	return R_ParseExt( data_p, qtrue );
}

void R_SkipRestOfLine( const char **data ) {
	const char	*p = *data;
	int			c;

	if ( !p ) {
		return;
	}
	while ( ( c = *p ) != '\0' ) {
		p++;
		if ( c == '\n' ) {
			r_parseLine++;
			break;
		}
	}
	*data = p;
}

qboolean R_SkipBracedSection( const char **program, int depth ) {
	const char *token;

	do {
		token = R_ParseExt( program, qtrue );
		if ( token[1] == 0 ) {
			if ( token[0] == '{' ) {
				depth++;
			} else if ( token[0] == '}' ) {
				depth--;
			}
		}
	} while ( depth && *program );

	return depth == 0 ? qtrue : qfalse;
}

// Strips comments and runs of white space in place (Quake3e COM_Compress);
// returns the new length.
int R_Compress( char *data_p ) {
	const char	*in = data_p;
	char		*out = data_p;
	qboolean	newline = qfalse, whitespace = qfalse;
	int			c;

	while ( ( c = *in ) != 0 ) {
		if ( c == '/' && in[1] == '/' ) {
			while ( *in && *in != '\n' ) {
				in++;
			}
		} else if ( c == '/' && in[1] == '*' ) {
			while ( *in && ( *in != '*' || in[1] != '/' ) ) {
				in++;
			}
			if ( *in ) {
				in += 2;
			}
		} else if ( c == '\n' || c == '\r' ) {
			newline = qtrue;
			in++;
		} else if ( c == ' ' || c == '\t' ) {
			whitespace = qtrue;
			in++;
		} else {
			if ( newline ) {
				*out++ = '\n';
				newline = whitespace = qfalse;
			} else if ( whitespace ) {
				*out++ = ' ';
				whitespace = qfalse;
			}
			if ( c == '"' ) {
				*out++ = (char)c;
				in++;
				while ( *in && *in != '"' ) {
					*out++ = *in++;
				}
				if ( *in == '"' ) {
					*out++ = *in++;
				}
			} else {
				*out++ = (char)c;
				in++;
			}
		}
	}
	*out = '\0';
	return (int)( out - data_p );
}

// Splits in place at sep into at most count pieces; returns how many.
int R_Split( char *in, char **out, int count, int sep ) {
	int n = 0;

	out[n++] = in;
	while ( *in && n < count ) {
		if ( *in == sep ) {
			*in = '\0';
			out[n++] = in + 1;
		}
		in++;
	}
	while ( n < count ) {
		out[n++] = in; // the empty string at the end
	}
	return n;
}

float R_atof( const char *s ) {
	return (float)atof( s );
}

char *R_stradd( char *dst, const char *src ) {
	while ( *src ) {
		*dst++ = *src++;
	}
	*dst = '\0';
	return dst;
}

const char *R_stristr( const char *s, const char *find ) {
	const size_t n = strlen( find );

	if ( !n ) {
		return s;
	}
	for ( ; *s; s++ ) {
		if ( !Q_stricmpn( s, find, n ) ) {
			return s;
		}
	}
	return NULL;
}

unsigned long R_GenerateHashValue( const char *fname, unsigned int size ) {
	unsigned long hash = 0;
	int i = 0;

	while ( fname[i] != '\0' ) {
		const int letter = tolower( (unsigned char)fname[i] );
		if ( letter == '.' ) {
			break; // don't include extension
		}
		hash += (unsigned long)( letter == '\\' ? '/' : letter ) * (unsigned long)( i + 119 );
		i++;
	}
	hash = ( hash ^ ( hash >> 10 ) ^ ( hash >> 20 ) );
	hash &= ( size - 1 );
	return hash;
}

// The smallest power of two at least x (at least min).
int log2pad( int x, int min ) {
	int r = min > 0 ? min : 1;

	while ( r < x && r < ( 1 << 30 ) ) {
		r <<= 1;
	}
	return r;
}
