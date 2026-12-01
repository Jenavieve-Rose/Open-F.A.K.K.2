// SPDX-License-Identifier: GPL-2.0-or-later
/*
===========================================================================
Open-F.A.K.K.2 - the engine side of the renderer interface (chunk 5.2).

Fills refimport_t (engine/renderer/tr_public.h) from the engine core and the
SDL 3 window (engine/sdl), and starts and stops the renderer:
CLR_Start opens the window and the chosen back end, CLR_Shutdown closes
them. fakkview uses it in phase 5; the client takes it over in phase 6.

This file is part of Open-F.A.K.K.2, under the GNU General Public License,
version 2 or later.
===========================================================================
*/
// No Vulkan or Metal header here (audit A5.1): SDL_vulkan.h declares the
// two Vulkan handles its calls take, and the renderer passes them as void *.
#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>
#if defined( __APPLE__ )
#include <SDL3/SDL_metal.h>
#include <mach-o/dyld.h>
#endif

#include "cl_renderer.h"
#include "../qcommon/qcommon.h"
#include "../sdl/sdl_window.h"

refexport_t *re;

static refimport_t ri_host;
static rbKind_t    clr_kind = RB_VULKAN;
static cvar_t     *r_width, *r_height, *r_fullscreen, *r_borderless;
#if defined( __APPLE__ )
static SDL_MetalView clr_metalView;
#endif

// --- printing ---------------------------------------------------------------

static void QDECL CLR_Printf( int printLevel, const char *fmt, ... ) Q_PRINTF_FUNC( 2, 3 );
static void QDECL CLR_Printf( int printLevel, const char *fmt, ... )
{
	char    msg[MAXPRINTMSG];
	va_list ap;

	va_start( ap, fmt );
	Q_vsnprintf( msg, sizeof( msg ), fmt, ap );
	va_end( ap );

	if ( printLevel == PRINT_DEVELOPER ) {
		Com_DPrintf( "%s", msg );
	} else if ( printLevel == PRINT_WARNING ) {
		Com_Printf( S_COLOR_YELLOW "%s", msg );
	} else {
		Com_Printf( "%s", msg );
	}
}

static Q_NO_RETURN void QDECL CLR_Error( int errorLevel, const char *fmt, ... ) Q_PRINTF_FUNC( 2, 3 );
static Q_NO_RETURN void QDECL CLR_Error( int errorLevel, const char *fmt, ... )
{
	char    msg[MAXPRINTMSG];
	va_list ap;

	va_start( ap, fmt );
	Q_vsnprintf( msg, sizeof( msg ), fmt, ap );
	va_end( ap );
	Com_Error( errorLevel, "%s", msg );
}

static int64_t CLR_Microseconds( void )
{
	return (int64_t)( SDL_GetTicksNS() / 1000 );
}

// --- memory -----------------------------------------------------------------

static void *CLR_HunkAlloc( int size, ha_pref pref )
{
	return Hunk_Alloc( size, pref );
}

static void *CLR_Malloc( int bytes )
{
	void *p = Z_TagMalloc( bytes > 0 ? bytes : 1, TAG_RENDERER ); // Quake3e asks for 0 bytes for empty lists
	Com_Memset( p, 0, bytes > 0 ? bytes : 1 );
	return p;
}

static void CLR_FreeAll( void )
{
	Z_FreeTags( TAG_RENDERER );
}

// --- cvars ------------------------------------------------------------------
// Quake3e's range checks take strings and a type; the engine's take floats.
// Its groups say whether any renderer cvar changed since the last reset.

static void CLR_CvarCheckRange( cvar_t *cv, const char *minVal, const char *maxVal, cvarValidator_t type )
{
	const float lo = minVal ? (float)atof( minVal ) : -1e30f;
	const float hi = maxVal ? (float)atof( maxVal ) : 1e30f;

	if ( type == CV_FLOAT || type == CV_INTEGER ) {
		Cvar_CheckRange( cv, lo, hi, type == CV_INTEGER ? qtrue : qfalse );
	}
}

#define CLR_MAX_GROUP 256
static cvar_t *clr_group[CVG_MAX][CLR_MAX_GROUP];
static int     clr_groupMods[CVG_MAX][CLR_MAX_GROUP];
static int     clr_groupCount[CVG_MAX];

static void CLR_CvarSetGroup( cvar_t *cv, cvarGroup_t group )
{
	int i;

	if ( !cv || group <= CVG_NONE || group >= CVG_MAX ) {
		return;
	}
	for ( i = 0; i < clr_groupCount[group]; i++ ) {
		if ( clr_group[group][i] == cv ) {
			return;
		}
	}
	if ( clr_groupCount[group] < CLR_MAX_GROUP ) {
		clr_group[group][clr_groupCount[group]]     = cv;
		clr_groupMods[group][clr_groupCount[group]] = cv->modificationCount;
		clr_groupCount[group]++;
	}
}

static int CLR_CvarCheckGroup( cvarGroup_t group )
{
	int i, changed = 0;

	if ( group <= CVG_NONE || group >= CVG_MAX ) {
		return 0;
	}
	for ( i = 0; i < clr_groupCount[group]; i++ ) {
		if ( clr_group[group][i]->modificationCount != clr_groupMods[group][i] ) {
			changed++;
		}
	}
	return changed;
}

static void CLR_CvarResetGroup( cvarGroup_t group, qboolean resetModifiedFlags )
{
	int i;

	if ( group <= CVG_NONE || group >= CVG_MAX ) {
		return;
	}
	for ( i = 0; i < clr_groupCount[group]; i++ ) {
		clr_groupMods[group][i] = clr_group[group][i]->modificationCount;
		if ( resetModifiedFlags ) {
			clr_group[group][i]->modified = qfalse;
		}
	}
}

static const char *CLR_CvarVariableString( const char *name )
{
	return Cvar_VariableString( name );
}

// --- commands and files -----------------------------------------------------

static void CLR_CmdAddCommand( const char *name, void ( *cmd )( void ) )
{
	Cmd_AddCommand( name, cmd );
}

static const char *CLR_CmdArgv( int i )
{
	return Cmd_Argv( i );
}

static int CLR_FSReadFile( const char *name, void **buf )
{
	return (int)FS_ReadFile( name, buf );
}

static char **CLR_FSListFiles( const char *name, const char *extension, int *numfilesfound )
{
	return FS_ListFiles( name, extension, qfalse, numfilesfound );
}

static void CLR_FSWriteFile( const char *qpath, const void *buffer, int size )
{
	FS_WriteFile( qpath, buffer, size );
}

static qboolean CLR_FSFileExists( const char *file )
{
	return FS_ReadFileEx( file, NULL, qtrue ) > 0 ? qtrue : qfalse;
}

// --- the window ---------------------------------------------------------------

// Where to find the Vulkan loader: r_vulkanLibrary if set; on macOS the app
// bundle's copy (chunk 9.3, which finds the bundle's MoltenVK through
// Contents/Resources/vulkan/icd.d), then Homebrew's for the bare program.
static void CLR_ChooseVulkanLibrary( void )
{
	const char *chosen = Cvar_VariableString( "r_vulkanLibrary" );

	if ( chosen && chosen[0] ) {
		SDL_SetHint( SDL_HINT_VULKAN_LIBRARY, chosen );
		return;
	}
#if defined( __APPLE__ )
	{
		static char bundled[MAX_OSPATH];
		const char *candidates[] = {
			bundled, "/opt/homebrew/lib/libvulkan.1.dylib", "/usr/local/lib/libvulkan.1.dylib",
		};
		char     exe[MAX_OSPATH], *slash;
		uint32_t exeSize = sizeof( exe );
		size_t   i;

		bundled[0] = '\0';
		if ( _NSGetExecutablePath( exe, &exeSize ) == 0 && ( slash = strrchr( exe, '/' ) ) != NULL ) {
			*slash = '\0';
			Com_sprintf( bundled, sizeof( bundled ), "%s/../Frameworks/libvulkan.1.dylib", exe );
		}
		for ( i = 0; i < ARRAY_LEN( candidates ); i++ ) {
			FILE *f = candidates[i][0] ? fopen( candidates[i], "rb" ) : NULL;
			if ( f ) {
				fclose( f );
				SDL_SetHint( SDL_HINT_VULKAN_LIBRARY, candidates[i] );
				if ( i == 0 ) {
					// The bundle's loader would also take every driver
					// installed on the machine (Homebrew's MoltenVK, Mesa's),
					// loading a second MoltenVK beside the bundle's; keep it
					// to the bundle's own unless the player chose drivers.
					char icd[MAX_OSPATH];
					Com_sprintf( icd, sizeof( icd ), "%s/../Resources/vulkan/icd.d/MoltenVK_icd.json", exe );
					if ( !SDL_getenv( "VK_ICD_FILENAMES" ) ) {
						SDL_setenv_unsafe( "VK_DRIVER_FILES", icd, 0 );
					}
				}
				return;
			}
		}
	}
#endif
}

// r_validation (chunk 5.10): the Khronos validation layer through the Vulkan
// loader, or Metal's API validation. On by default in Debug builds. Both are
// switched on through the environment, before the loader or Metal starts;
// their messages go to standard output.
static void CLR_EnableValidation( rbKind_t kind )
{
	if ( !Cvar_VariableIntegerValue( "r_validation" ) ) {
		return;
	}
	if ( kind == RB_METAL ) {
		SDL_setenv_unsafe( "MTL_DEBUG_LAYER", "1", 0 );
		return;
	}
	SDL_setenv_unsafe( "VK_INSTANCE_LAYERS", "VK_LAYER_KHRONOS_validation", 0 );
#if defined( __APPLE__ )
	if ( !SDL_getenv( "VK_LAYER_PATH" ) ) {
		// Homebrew's vulkan-validationlayers. Its manifest names the library
		// without a path, which dyld finds only through variables read at
		// launch, so a copy of the manifest naming it in full is written to
		// the temporary folder, and the loader is pointed there.
		static const char *const prefixes[] = { "/opt/homebrew", "/usr/local" };
		size_t i;
		for ( i = 0; i < ARRAY_LEN( prefixes ); i++ ) {
			char  manifest[MAX_OSPATH], library[MAX_OSPATH], dir[MAX_OSPATH], *text;
			FILE *f;
			long  len;
			Com_sprintf( manifest, sizeof( manifest ), "%s/opt/vulkan-validationlayers/share/vulkan/explicit_layer.d/VkLayer_khronos_validation.json", prefixes[i] );
			Com_sprintf( library, sizeof( library ), "%s/opt/vulkan-validationlayers/lib/libVkLayer_khronos_validation.dylib", prefixes[i] );
			f = fopen( manifest, "rb" );
			if ( !f ) {
				continue;
			}
			fseek( f, 0, SEEK_END );
			len = ftell( f );
			fseek( f, 0, SEEK_SET );
			text = Z_Malloc( (int)len + 1 );
			len = (long)fread( text, 1, (size_t)len, f );
			text[len] = 0;
			fclose( f );
			Com_sprintf( dir, sizeof( dir ), "%s/open-fakk2-vk-layer", SDL_getenv( "TMPDIR" ) ? SDL_getenv( "TMPDIR" ) : "/tmp" );
			Sys_Mkdir( dir );
			Com_sprintf( manifest, sizeof( manifest ), "%s/VkLayer_khronos_validation.json", dir );
			f = fopen( manifest, "wb" );
			if ( f ) {
				const char *name = "\"libVkLayer_khronos_validation.dylib\"";
				char       *at   = strstr( text, name );
				if ( at ) {
					fwrite( text, 1, (size_t)( at - text ), f );
					fprintf( f, "\"%s\"", library );
					fputs( at + strlen( name ), f );
				} else {
					fputs( text, f );
				}
				fclose( f );
				SDL_setenv_unsafe( "VK_LAYER_PATH", dir, 0 );
			}
			Z_Free( text );
			break;
		}
	}
#endif
	Com_Printf( "r_validation: the Vulkan validation layer is requested\n" );
}

static qboolean CLR_WindowInit( glconfig_t *config, rbKind_t kind )
{
	SDL_Window *window;
	int         width, height;
	float       density;

	CLR_EnableValidation( kind );
	if ( kind == RB_VULKAN ) {
		CLR_ChooseVulkanLibrary();
	}
	if ( !SDLW_Init() ) {
		return qfalse;
	}
	window = SDLW_Window();
	if ( !window ) {
		// full screen is borderless at the desktop's mode unless the menu
		// picked a resolution (r_borderless 0): then the display switches to it
		const sdlwFullscreen_t fullscreen = !r_fullscreen->integer ? SDLW_WINDOWED
			: r_borderless->integer ? SDLW_FULLSCREEN_DESKTOP : SDLW_FULLSCREEN_EXCLUSIVE;
		window = SDLW_CreateWindow( "Open-F.A.K.K.2", r_width->integer, r_height->integer, fullscreen,
			kind == RB_METAL ? SDLW_SURFACE_METAL : SDLW_SURFACE_VULKAN );
		if ( !window ) {
			return qfalse;
		}
	}
	// The renderer works in pixels: the drawable size, which is the window
	// size in points times the display's pixel density.
	SDLW_GetPixelSize( &width, &height );
	density = SDLW_GetPixelDensity();

	config->vidWidth          = width;
	config->vidHeight         = height;
	config->windowAspect      = height > 0 ? (float)width / (float)height : 1.0f;
	config->colorBits         = 32;
	config->depthBits         = 24;
	config->stencilBits       = 8;
	config->driverType        = GLDRV_ICD;
	config->hardwareType      = GLHW_GENERIC;
	config->deviceSupportsGamma = qfalse;
	config->isFullscreen      = r_fullscreen->integer ? qtrue : qfalse;
	{
		const SDL_DisplayMode *mode = SDL_GetCurrentDisplayMode( SDL_GetDisplayForWindow( window ) );
		config->displayFrequency = mode ? (int)( mode->refresh_rate + 0.5f ) : 60;
	}
	Com_Printf( "window: %dx%d pixels (pixel density %.2f), %d Hz\n", width, height, (double)density,
		config->displayFrequency );
	return qtrue;
}

static void CLR_WindowShutdown( qboolean destroyWindow )
{
#if defined( __APPLE__ )
	// Open-F.A.K.K.2: the Metal view and its layer live as long as the
	// window. A level load restarts the renderer keeping the window; making
	// the layer again each time left the Metal performance HUD
	// (MTL_HUD_ENABLED) reading the freed one, which crashed the game.
	if ( clr_metalView && destroyWindow ) {
		SDL_Metal_DestroyView( clr_metalView );
		clr_metalView = NULL;
	}
#endif
	if ( destroyWindow ) {
		SDLW_DestroyWindow();
	}
}

static void CLR_WindowDrawableSize( int *width, int *height )
{
	SDLW_GetPixelSize( width, height );
}

static qboolean CLR_WindowIsMinimized( void )
{
	SDL_Window *window = SDLW_Window();

	if ( !window ) {
		return qtrue;
	}
	return ( SDL_GetWindowFlags( window ) & ( SDL_WINDOW_MINIMIZED | SDL_WINDOW_HIDDEN ) ) ? qtrue : qfalse;
}

static const char *const *CLR_VKInstanceExtensions( uint32_t *count )
{
	Uint32             n   = 0;
	const char *const *ext = SDL_Vulkan_GetInstanceExtensions( &n );

	*count = n;
	return ext;
}

static void *CLR_VKGetInstanceProcAddr( void *instance, const char *name )
{
	// vkGetInstanceProcAddr's signature, without the Vulkan headers
	typedef void ( *clrVkFunction_t )( void );
	typedef clrVkFunction_t ( *clrGetInstanceProcAddr_t )( VkInstance instance, const char *name );
	clrGetInstanceProcAddr_t gipa = (clrGetInstanceProcAddr_t)SDL_Vulkan_GetVkGetInstanceProcAddr();

	if ( !gipa ) {
		return NULL;
	}
	return (void *)gipa( (VkInstance)instance, name );
}

static qboolean CLR_VKCreateSurface( void *instance, void *surface )
{
	SDL_Window *window = SDLW_Window();

	if ( !window ) {
		return qfalse;
	}
	if ( !SDL_Vulkan_CreateSurface( window, (VkInstance)instance, NULL, (VkSurfaceKHR *)surface ) ) {
		Com_Printf( "SDL_Vulkan_CreateSurface failed: %s\n", SDL_GetError() );
		return qfalse;
	}
	return qtrue;
}

static void *CLR_MTLGetLayer( void )
{
#if defined( __APPLE__ )
	SDL_Window *window = SDLW_Window();

	if ( !window ) {
		return NULL;
	}
	if ( !clr_metalView ) {
		clr_metalView = SDL_Metal_CreateView( window );
		if ( !clr_metalView ) {
			Com_Printf( "SDL_Metal_CreateView failed: %s\n", SDL_GetError() );
			return NULL;
		}
	}
	return SDL_Metal_GetLayer( clr_metalView );
#else
	return NULL;
#endif
}

// --- start and stop -------------------------------------------------------------

static void CLR_FillImports( refimport_t *ri )
{
	Com_Memset( ri, 0, sizeof( *ri ) );
	ri->Printf                    = CLR_Printf;
	ri->Error                     = CLR_Error;
	ri->Milliseconds              = Sys_Milliseconds;
	ri->Microseconds              = CLR_Microseconds;
	ri->Hunk_Alloc                = CLR_HunkAlloc;
	ri->Hunk_AllocateTempMemory   = Hunk_AllocateTempMemory;
	ri->Hunk_FreeTempMemory       = Hunk_FreeTempMemory;
	ri->Malloc                    = CLR_Malloc;
	ri->Free                      = Z_Free;
	ri->FreeAll                   = CLR_FreeAll;
	ri->Cvar_Get                  = Cvar_Get;
	ri->Cvar_Set                  = Cvar_Set;
	ri->Cvar_SetValue             = Cvar_SetValue;
	ri->Cvar_CheckRange           = CLR_CvarCheckRange;
	ri->Cvar_SetDescription       = Cvar_SetDescription;
	ri->Cvar_SetGroup             = CLR_CvarSetGroup;
	ri->Cvar_CheckGroup           = CLR_CvarCheckGroup;
	ri->Cvar_ResetGroup           = CLR_CvarResetGroup;
	ri->Cvar_VariableStringBuffer = Cvar_VariableStringBuffer;
	ri->Cvar_VariableString       = CLR_CvarVariableString;
	ri->Cvar_VariableIntegerValue = Cvar_VariableIntegerValue;
	ri->Cmd_AddCommand            = CLR_CmdAddCommand;
	ri->Cmd_RemoveCommand         = Cmd_RemoveCommand;
	ri->Cmd_Argc                  = Cmd_Argc;
	ri->Cmd_Argv                  = CLR_CmdArgv;
	ri->FS_ReadFile               = CLR_FSReadFile;
	ri->FS_FreeFile               = FS_FreeFile;
	ri->FS_ListFiles              = CLR_FSListFiles;
	ri->FS_FreeFileList           = FS_FreeFileList;
	ri->FS_WriteFile              = CLR_FSWriteFile;
	ri->FS_FileExists             = CLR_FSFileExists;
	ri->CM_ClusterPVS             = CM_ClusterPVS;
	ri->Com_RealTime              = Com_RealTime;
	ri->Window_Init               = CLR_WindowInit;
	ri->Window_Shutdown           = CLR_WindowShutdown;
	ri->Window_DrawableSize       = CLR_WindowDrawableSize;
	ri->Window_IsMinimized        = CLR_WindowIsMinimized;
	ri->VK_InstanceExtensions     = CLR_VKInstanceExtensions;
	ri->VK_GetInstanceProcAddr    = CLR_VKGetInstanceProcAddr;
	ri->VK_CreateSurface          = CLR_VKCreateSurface;
	ri->MTL_GetLayer              = CLR_MTLGetLayer;
}

qboolean CLR_Start( rbKind_t kind )
{
	glconfig_t config;

	r_width      = Cvar_Get( "r_width", "1280", CVAR_ARCHIVE | CVAR_LATCH );
	r_height     = Cvar_Get( "r_height", "720", CVAR_ARCHIVE | CVAR_LATCH );
	r_fullscreen = Cvar_Get( "r_fullscreen", "0", CVAR_ARCHIVE | CVAR_LATCH );
	r_borderless = Cvar_Get( "r_borderless", "1", CVAR_ARCHIVE | CVAR_LATCH );
	// vertical sync, on by default; both back ends follow a change at the
	// next frame
	Cvar_Get( "r_swapInterval", "1", CVAR_ARCHIVE );
	Cvar_Get( "r_vulkanLibrary", "", CVAR_ARCHIVE | CVAR_LATCH );
#ifdef NDEBUG
	Cvar_Get( "r_validation", "0", CVAR_LATCH );
#else
	Cvar_Get( "r_validation", "1", CVAR_LATCH );
#endif

	CLR_FillImports( &ri_host );
	re = GetRefAPI( REF_API_VERSION, &ri_host, kind );
	if ( !re ) {
		Com_Printf( "renderer: no %s back end in this build\n", kind == RB_METAL ? "Metal" : "Vulkan" );
		return qfalse;
	}
	clr_kind = kind;
	Com_Memset( &config, 0, sizeof( config ) );
	re->BeginRegistration( &config );
	return qtrue;
}

void CLR_Shutdown( refShutdownCode_t code )
{
	if ( re ) {
		re->Shutdown( code );
		if ( code == REF_DESTROY_WINDOW || code == REF_UNLOAD_DLL ) {
			re = NULL;
		}
	}
}

rbKind_t CLR_BackEnd( void )
{
	return clr_kind;
}

/*
============
CLR_KindForName

Open-F.A.K.K.2 (audit A2.6): the back end r_renderer names; Metal exists
on macOS only.
============
*/
rbKind_t CLR_KindForName( const char *name )
{
#ifdef __APPLE__
	if ( name && !Q_stricmp( name, "metal" ) ) {
		return RB_METAL;
	}
#else
	(void)name;
#endif
	return RB_VULKAN;
}
