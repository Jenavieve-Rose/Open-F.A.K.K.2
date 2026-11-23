/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Open-F.A.K.K.2 - PORT_PRINTF( fmt_index, first_arg ) marks a printf-style
 * function so the compiler checks its callers' format strings against their
 * arguments, which is where 64-bit size mismatches show (chunk 3.3). The
 * indices count from 1, and a member function's implicit this is 1.
 * MinGW's headers name the archetype that matches their printf. */
#ifndef PORT_PRINTF_H
#define PORT_PRINTF_H

#if defined( __MINGW_PRINTF_FORMAT )
#define PORT_PRINTF( fmt_index, first_arg ) __attribute__( ( format( __MINGW_PRINTF_FORMAT, fmt_index, first_arg ) ) )
#elif defined( __GNUC__ ) || defined( __clang__ )
#define PORT_PRINTF( fmt_index, first_arg ) __attribute__( ( format( printf, fmt_index, first_arg ) ) )
#else
#define PORT_PRINTF( fmt_index, first_arg )
#endif

#endif
