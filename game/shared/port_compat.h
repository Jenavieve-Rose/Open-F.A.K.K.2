/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Open-F.A.K.K.2 - compiler annotations for Ritual's game code (phase 3).
 *
 * PORT_PRINTF( fmt_index, first_arg ) marks a printf-style function so the
 * compiler checks its callers' format strings against their arguments,
 * which is where 64-bit size mismatches show. The indices count from 1,
 * and a member function's implicit this is 1. MinGW's headers name the
 * archetype that matches their printf.
 *
 * PORT_EXPORT marks the one entry point each module exports (GetGameAPI,
 * GetCGameAPI); everything else is hidden (cmake/Game.cmake). MSVC exports
 * through Ritual's game.def and cgame.def instead. */
#ifndef PORT_COMPAT_H
#define PORT_COMPAT_H

#if defined( __MINGW_PRINTF_FORMAT )
#define PORT_PRINTF( fmt_index, first_arg ) __attribute__( ( format( __MINGW_PRINTF_FORMAT, fmt_index, first_arg ) ) )
#elif defined( __GNUC__ ) || defined( __clang__ )
#define PORT_PRINTF( fmt_index, first_arg ) __attribute__( ( format( printf, fmt_index, first_arg ) ) )
#else
#define PORT_PRINTF( fmt_index, first_arg )
#endif

#if defined( __GNUC__ ) || defined( __clang__ )
#define PORT_EXPORT __attribute__( ( visibility( "default" ) ) )
#else
#define PORT_EXPORT
#endif

#endif
