/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
===========================================================================
Open-F.A.K.K.2 - localized strings (chunk 6.4, audit A6.4).

openmohaa translates the interface's strings through a table
(global/localization.txt, sys/win_localization.cpp). FAKK2 has no such
table: a language is a pak of its own (the retail fakk/enu, fakk/deu and
others) whose files replace the English ones, plus localized.cfg, whose
cvars carry the few strings the engine shows. So every string the
interface asks about is already in the player's language, and these
return it unchanged.

This file is part of Open-F.A.K.K.2, under the GNU General Public License,
version 2 or later.
===========================================================================
*/
#include "../qcommon/localization.h"

void Sys_InitLocalization( void ) {}

void Sys_ShutLocalization( void ) {}

const char *Sys_LV_ConvertString( const char *var ) {
	return var;
}

const char *Sys_LV_CL_ConvertString( const char *var ) {
	return var;
}
