// SPDX-License-Identifier: GPL-2.0-or-later
// openfakk2: the game. The engine, its client and the renderer live in
// fakkenginecl; this file only supplies the process entry point.

#include "../qcommon/q_shared.h"
#include "../qcommon/qcommon.h"
#include "sys_local.h"

int main( int argc, char **argv )
{
	return Sys_Main( argc, argv );
}
