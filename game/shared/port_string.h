/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Open-F.A.K.K.2 - Visual C++ string functions the game code calls, with
 * the Microsoft C runtime's exact semantics on every system (chunk 3.2).
 *
 * _stricmp and _strnicmp fold ASCII letters to lower case before comparing,
 * unlike Q_stricmp, which folds to upper case. The difference shows in the
 * order of names with '_' and the other characters between 'Z' and 'a', and
 * the event system sorts and binary-searches its names with stricmp, so the
 * port keeps Microsoft's order instead of switching to Q_stricmp. */
#ifndef PORT_STRING_H
#define PORT_STRING_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

int Port_stricmp( const char *a, const char *b );
int Port_strnicmp( const char *a, const char *b, size_t n );

#ifdef __cplusplus
}
#endif

#endif
