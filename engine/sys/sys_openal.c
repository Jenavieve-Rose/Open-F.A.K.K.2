/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * Open-F.A.K.K.2 - where each platform keeps OpenAL Soft (phase 7). The
 * sound system loads the library at run time (engine/sound/snd_openal.cpp)
 * and tries these names in order, after $FAKK2_OPENAL_LIBRARY.
 */
#include <stddef.h>

const char *const *Sys_OpenALLibraryNames( void )
{
	static const char *const names[] = {
#if defined( _WIN32 )
		"soft_oal.dll", "OpenAL32.dll",
#elif defined( __APPLE__ )
		/* the app bundle's copy (phase 9), one beside the program, then
		   Homebrew's; never Apple's OpenAL.framework, which is not OpenAL Soft */
		"@executable_path/../Frameworks/libopenal.1.dylib", "@executable_path/libopenal.1.dylib",
		"/opt/homebrew/opt/openal-soft/lib/libopenal.1.dylib", "/usr/local/opt/openal-soft/lib/libopenal.1.dylib",
#else
		"libopenal.so.1", "libopenal.so",
#endif
		NULL,
	};
	return names;
}
