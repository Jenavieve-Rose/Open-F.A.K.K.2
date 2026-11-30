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

#include <SDL3/SDL.h>

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>

#include "sdl_client.h"
#include "../sys/sys_local.h"

static cvar_t *in_keyboardDebug     = NULL;

static SDL_Gamepad *gamepad = NULL;
static SDL_Joystick *stick = NULL;

static qboolean mouseAvailable = qfalse;
static qboolean mouseActive = qfalse;

static cvar_t *in_mouse             = NULL;
static cvar_t *in_nograb;
static cvar_t *in_grabkeyboard;

static cvar_t *in_joystick          = NULL;
static cvar_t *in_joystickThreshold = NULL;
static cvar_t *in_joystickNo        = NULL;
static cvar_t *in_joystickUseAnalog = NULL;

static int vidRestartTime = 0;

static int in_eventTime = 0;

static SDL_Window *SDL_window = NULL;

#define CTRL(a) ((a)-'a'+1)

/*
===============
IN_PrintKey
===============
*/
static void IN_PrintKey( const SDL_KeyboardEvent *keysym, keyNum_t key, qboolean down )
{
	if( down )
		Com_Printf( "+ " );
	else
		Com_Printf( "  " );

	Com_Printf( "Scancode: 0x%02x(%s) Sym: 0x%02x(%s)",
			keysym->scancode, SDL_GetScancodeName( keysym->scancode ),
			keysym->key, SDL_GetKeyName( keysym->key ) );

	if( keysym->mod & SDL_KMOD_LSHIFT )   Com_Printf( " SDL_KMOD_LSHIFT" );
	if( keysym->mod & SDL_KMOD_RSHIFT )   Com_Printf( " SDL_KMOD_RSHIFT" );
	if( keysym->mod & SDL_KMOD_LCTRL )    Com_Printf( " SDL_KMOD_LCTRL" );
	if( keysym->mod & SDL_KMOD_RCTRL )    Com_Printf( " SDL_KMOD_RCTRL" );
	if( keysym->mod & SDL_KMOD_LALT )     Com_Printf( " SDL_KMOD_LALT" );
	if( keysym->mod & SDL_KMOD_RALT )     Com_Printf( " SDL_KMOD_RALT" );
	if( keysym->mod & SDL_KMOD_LGUI )     Com_Printf( " SDL_KMOD_LGUI" );
	if( keysym->mod & SDL_KMOD_RGUI )     Com_Printf( " SDL_KMOD_RGUI" );
	if( keysym->mod & SDL_KMOD_NUM )      Com_Printf( " SDL_KMOD_NUM" );
	if( keysym->mod & SDL_KMOD_CAPS )     Com_Printf( " SDL_KMOD_CAPS" );
	if( keysym->mod & SDL_KMOD_MODE )     Com_Printf( " SDL_KMOD_MODE" );
	if( keysym->mod & SDL_KMOD_SCROLL )   Com_Printf( " SDL_KMOD_SCROLL" );

	Com_Printf( " Q:0x%02x(%s)\n", key, Key_KeynumToString( key ) );
}

#define MAX_CONSOLE_KEYS 16

/*
===============
IN_IsConsoleKey

TODO: If the SDL_Scancode situation improves, use it instead of
      both of these methods
===============
*/
static qboolean IN_IsConsoleKey( keyNum_t key, int character )
{
	typedef struct consoleKey_s
	{
		enum
		{
			QUAKE_KEY,
			CHARACTER
		} type;

		union
		{
			keyNum_t key;
			int character;
		} u;
	} consoleKey_t;

	static consoleKey_t consoleKeys[ MAX_CONSOLE_KEYS ];
	static int numConsoleKeys = 0;
	int i;

	// Only parse the variable when it changes
	if( cl_consoleKeys->modified )
	{
		char *text_p;
		const char *token;

		cl_consoleKeys->modified = qfalse;
		text_p = cl_consoleKeys->string;
		numConsoleKeys = 0;

		while( numConsoleKeys < MAX_CONSOLE_KEYS )
		{
			consoleKey_t *c = &consoleKeys[ numConsoleKeys ];
			int charCode = 0;

			token = COM_Parse( &text_p );
			if( !token[ 0 ] )
				break;

			charCode = Com_HexStrToInt( token );

			if( charCode > 0 )
			{
				c->type = CHARACTER;
				c->u.character = charCode;
			}
			else
			{
				c->type = QUAKE_KEY;
				c->u.key = Key_StringToKeynum( token );

				// 0 isn't a key
				if( c->u.key <= 0 )
					continue;
			}

			numConsoleKeys++;
		}
	}

	// If the character is the same as the key, prefer the character
	if( key == character )
		key = 0;

	for( i = 0; i < numConsoleKeys; i++ )
	{
		consoleKey_t *c = &consoleKeys[ i ];

		switch( c->type )
		{
			case QUAKE_KEY:
				if( key && c->u.key == key )
					return qtrue;
				break;

			case CHARACTER:
				if( c->u.character == character )
					return qtrue;
				break;
		}
	}

	return qfalse;
}

/*
===============
IN_TranslateSDLToQ3Key
===============
*/
/*
===============
IN_ScancodeToUSKey

Open-F.A.K.K.2 (chunk 6.3, audit A6.3): binds follow the key's place on the
keyboard, not the letter the layout prints on it, so default.cfg's "w" moves
forward from the same key on QWERTY, AZERTY or Dvorak. The names are those
of a US keyboard, which is what FAKK2's binds were written for; typed text
still comes from SDL's text events in the user's layout.
===============
*/
static int IN_ScancodeToUSKey( SDL_Scancode scancode )
{
	if( scancode >= SDL_SCANCODE_A && scancode <= SDL_SCANCODE_Z )
		return 'a' + ( scancode - SDL_SCANCODE_A );

	switch( scancode )
	{
		case SDL_SCANCODE_SPACE:        return ' ';
		case SDL_SCANCODE_MINUS:        return '-';
		case SDL_SCANCODE_EQUALS:       return '=';
		case SDL_SCANCODE_LEFTBRACKET:  return '[';
		case SDL_SCANCODE_RIGHTBRACKET: return ']';
		case SDL_SCANCODE_BACKSLASH:    return '\\';
		case SDL_SCANCODE_SEMICOLON:    return ';';
		case SDL_SCANCODE_APOSTROPHE:   return '\'';
		case SDL_SCANCODE_COMMA:        return ',';
		case SDL_SCANCODE_PERIOD:       return '.';
		case SDL_SCANCODE_SLASH:        return '/';
		default:                        return 0;
	}
}

static keyNum_t IN_TranslateSDLToQ3Key( const SDL_KeyboardEvent *keysym, qboolean down )
{
	keyNum_t key = 0;
	const int usKey = IN_ScancodeToUSKey( keysym->scancode );

	if( usKey )
	{
		key = usKey;
	}
	else if( keysym->scancode >= SDL_SCANCODE_1 && keysym->scancode <= SDL_SCANCODE_0 )
	{
		// Always map the number keys as such even if they actually map
		// to other characters (eg, "1" is "&" on an AZERTY keyboard).
		// This is required for SDL before 2.0.6, except on Windows
		// which already had this behavior.
		if( keysym->scancode == SDL_SCANCODE_0 )
			key = '0';
		else
			key = '1' + keysym->scancode - SDL_SCANCODE_1;
	}
	else if( keysym->key >= SDLK_SPACE && keysym->key < SDLK_DELETE )
	{
		// These happen to match the ASCII chars
		key = (int)keysym->key;
	}
	else if (keysym->scancode == SDL_SCANCODE_GRAVE)
	{
		// Added in OPM
		// so the console can be toggled properly
		key = '`';
	}
	else
	{
		switch( keysym->key )
		{
			case SDLK_PAGEUP:       key = K_PGUP;          break;
			case SDLK_KP_9:         key = K_KP_PGUP;       break;
			case SDLK_PAGEDOWN:     key = K_PGDN;          break;
			case SDLK_KP_3:         key = K_KP_PGDN;       break;
			case SDLK_KP_7:         key = K_KP_HOME;       break;
			case SDLK_HOME:         key = K_HOME;          break;
			case SDLK_KP_1:         key = K_KP_END;        break;
			case SDLK_END:          key = K_END;           break;
			case SDLK_KP_4:         key = K_KP_LEFTARROW;  break;
			case SDLK_LEFT:         key = K_LEFTARROW;     break;
			case SDLK_KP_6:         key = K_KP_RIGHTARROW; break;
			case SDLK_RIGHT:        key = K_RIGHTARROW;    break;
			case SDLK_KP_2:         key = K_KP_DOWNARROW;  break;
			case SDLK_DOWN:         key = K_DOWNARROW;     break;
			case SDLK_KP_8:         key = K_KP_UPARROW;    break;
			case SDLK_UP:           key = K_UPARROW;       break;
			case SDLK_ESCAPE:       key = K_ESCAPE;        break;
			case SDLK_KP_ENTER:     key = K_KP_ENTER;      break;
			case SDLK_RETURN:       key = K_ENTER;         break;
			case SDLK_TAB:          key = K_TAB;           break;
			case SDLK_F1:           key = K_F1;            break;
			case SDLK_F2:           key = K_F2;            break;
			case SDLK_F3:           key = K_F3;            break;
			case SDLK_F4:           key = K_F4;            break;
			case SDLK_F5:           key = K_F5;            break;
			case SDLK_F6:           key = K_F6;            break;
			case SDLK_F7:           key = K_F7;            break;
			case SDLK_F8:           key = K_F8;            break;
			case SDLK_F9:           key = K_F9;            break;
			case SDLK_F10:          key = K_F10;           break;
			case SDLK_F11:          key = K_F11;           break;
			case SDLK_F12:          key = K_F12;           break;
			case SDLK_F13:          key = K_F13;           break;
			case SDLK_F14:          key = K_F14;           break;
			case SDLK_F15:          key = K_F15;           break;

			case SDLK_BACKSPACE:    key = K_BACKSPACE;     break;
			case SDLK_KP_PERIOD:    key = K_KP_DEL;        break;
			case SDLK_DELETE:       key = K_DEL;           break;
			case SDLK_PAUSE:        key = K_PAUSE;         break;

			case SDLK_LSHIFT:
			case SDLK_RSHIFT:       key = K_SHIFT;         break;

			case SDLK_LCTRL:
			case SDLK_RCTRL:        key = K_CTRL;          break;

#ifdef __APPLE__
			case SDLK_RGUI:
			case SDLK_LGUI:         key = K_COMMAND;       break;
#else
			case SDLK_RGUI:
			case SDLK_LGUI:         key = K_SUPER;         break;
#endif

			case SDLK_RALT:
			case SDLK_LALT:         key = K_ALT;           break;

			case SDLK_KP_5:         key = K_KP_5;          break;
			case SDLK_INSERT:       key = K_INS;           break;
			case SDLK_KP_0:         key = K_KP_INS;        break;
			case SDLK_KP_MULTIPLY:  key = K_KP_STAR;       break;
			case SDLK_KP_PLUS:      key = K_KP_PLUS;       break;
			case SDLK_KP_MINUS:     key = K_KP_MINUS;      break;
			case SDLK_KP_DIVIDE:    key = K_KP_SLASH;      break;

			case SDLK_MODE:         key = K_MODE;          break;
			case SDLK_HELP:         key = K_HELP;          break;
			case SDLK_PRINTSCREEN:  key = K_PRINT;         break;
			case SDLK_SYSREQ:       key = K_SYSREQ;        break;
			case SDLK_MENU:         key = K_MENU;          break;
			case SDLK_APPLICATION:	key = K_MENU;          break;
			case SDLK_POWER:        key = K_POWER;         break;
			case SDLK_UNDO:         key = K_UNDO;          break;
			case SDLK_SCROLLLOCK:   key = K_SCROLLOCK;     break;
			case SDLK_NUMLOCKCLEAR: key = K_KP_NUMLOCK;    break;
			case SDLK_CAPSLOCK:     key = K_CAPSLOCK;      break;

			default:
				if( !( keysym->key & SDLK_SCANCODE_MASK ) && keysym->scancode <= 95 )
				{
					// Map Unicode characters to 95 world keys using the key's scan code.
					// FIXME: There aren't enough world keys to cover all the scancodes.
					// Maybe create a map of scancode to quake key at start up and on
					// key map change; allocate world key numbers as needed similar
					// to SDL 1.2.
					key = K_WORLD_0 + (int)keysym->scancode;
				}
				break;
		}
	}

	if( in_keyboardDebug->integer )
		IN_PrintKey( keysym, key, down );

	if( IN_IsConsoleKey( key, 0 ) )
	{
		// Console keys can't be bound or generate characters
		key = K_CONSOLE;
	}

	return key;
}

/*
===============
IN_GobbleMotionEvents
===============
*/
static void IN_GobbleMotionEvents( void )
{
	SDL_Event dummy[ 1 ];
	int val = 0;

	// Gobble any mouse motion events
	SDL_PumpEvents( );
	while( ( val = SDL_PeepEvents( dummy, 1, SDL_GETEVENT,
		SDL_EVENT_MOUSE_MOTION, SDL_EVENT_MOUSE_MOTION ) ) > 0 ) { }

	if ( val < 0 )
		Com_Printf( "IN_GobbleMotionEvents failed: %s\n", SDL_GetError( ) );
}

/*
===============
IN_ActivateMouse
===============
*/
/*
===============
IN_SetPlaying

Open-F.A.K.K.2: while the game has the mouse it has the keyboard too. Text
input is off then (with it on, macOS composes dead keys and shows their
accent marks, and answers held keys with its accent picker); it is on for
the console, the menus and loading. In full screen the system's own
shortcuts (Command-Tab, Mission Control) are held off as well
(in_grabkeyboard; SDL's keyboard grab, built with SDL_MAC_NO_SANDBOX).
===============
*/
static void IN_SetPlaying( qboolean playing, qboolean isFullscreen )
{
	const bool grab = playing && isFullscreen && in_grabkeyboard->integer;

	if ( playing && SDL_TextInputActive( SDL_window ) ) {
		SDL_StopTextInput( SDL_window );
	} else if ( !playing && !SDL_TextInputActive( SDL_window ) ) {
		SDL_StartTextInput( SDL_window );
	}
	if ( SDL_GetWindowKeyboardGrab( SDL_window ) != grab ) {
		SDL_SetWindowKeyboardGrab( SDL_window, grab );
	}
}

static void IN_ActivateMouse( qboolean isFullscreen )
{
	if( SDL_WasInit( SDL_INIT_VIDEO ) )
		IN_SetPlaying( qtrue, isFullscreen );

	if (!mouseAvailable || !SDL_WasInit( SDL_INIT_VIDEO ) )
		return;

	if( !mouseActive )
	{
		SDL_SetWindowRelativeMouseMode( SDL_window, true );
		SDL_SetWindowMouseGrab( SDL_window, true );

		IN_GobbleMotionEvents( );
	}

	// in_nograb makes no sense in fullscreen mode
	if( !isFullscreen )
	{
		if( in_nograb->modified || !mouseActive )
		{
			if( in_nograb->integer ) {
				SDL_SetWindowRelativeMouseMode( SDL_window, false );
				SDL_SetWindowMouseGrab( SDL_window, false );
			} else {
				SDL_SetWindowRelativeMouseMode( SDL_window, true );
				SDL_SetWindowMouseGrab( SDL_window, true );
			}

			in_nograb->modified = qfalse;
		}
	}

	mouseActive = qtrue;
}

/*
===============
IN_DeactivateMouse
===============
*/
static void IN_DeactivateMouse( qboolean isFullscreen )
{
	if( !SDL_WasInit( SDL_INIT_VIDEO ) )
		return;

	IN_SetPlaying( qfalse, isFullscreen );

	// Always show the cursor when the mouse is disabled (Open-F.A.K.K.2:
	// in full screen too; the menus use the system cursor)
	SDL_ShowCursor( );

	if( !mouseAvailable )
		return;

	if( mouseActive )
	{
		IN_GobbleMotionEvents( );

		// in full screen the pointer stays on the game's display
		SDL_SetWindowMouseGrab( SDL_window, isFullscreen ? true : false );
		SDL_SetWindowRelativeMouseMode( SDL_window, false );

		// Don't warp the mouse unless the cursor is within the window
		if( SDL_GetWindowFlags( SDL_window ) & SDL_WINDOW_MOUSE_FOCUS )
		{
			int width, height;
			SDL_GetWindowSize( SDL_window, &width, &height );
			SDL_WarpMouseInWindow( SDL_window, width / 2.0f, height / 2.0f );
		}

		mouseActive = qfalse;
	}
}

// We translate axes movement into keypresses
static int joy_keys[16] = {
	K_LEFTARROW, K_RIGHTARROW,
	K_UPARROW, K_DOWNARROW,
	K_JOY17, K_JOY18,
	K_JOY19, K_JOY20,
	K_JOY21, K_JOY22,
	K_JOY23, K_JOY24,
	K_JOY25, K_JOY26,
	K_JOY27, K_JOY28
};

// translate hat events into keypresses
// the 4 highest buttons are used for the first hat ...
static int hat_keys[16] = {
	K_JOY29, K_JOY30,
	K_JOY31, K_JOY32,
	K_JOY25, K_JOY26,
	K_JOY27, K_JOY28,
	K_JOY21, K_JOY22,
	K_JOY23, K_JOY24,
	K_JOY17, K_JOY18,
	K_JOY19, K_JOY20
};


struct
{
	qboolean buttons[SDL_GAMEPAD_BUTTON_COUNT + 1]; // +1 because old max was 16, current SDL_GAMEPAD_BUTTON_COUNT is 15
	unsigned int oldaxes;
	int oldaaxes[MAX_JOYSTICK_AXIS];
	unsigned int oldhats;
} stick_state;


/*
===============
IN_InitJoystick
===============
*/
static void IN_InitJoystick( void )
{
	int i = 0;
	int total = 0;
	char buf[16384] = "";

	if (gamepad)
		SDL_CloseGamepad(gamepad);

	if (stick != NULL)
		SDL_CloseJoystick(stick);

	stick = NULL;
	gamepad = NULL;
	memset(&stick_state, '\0', sizeof (stick_state));

	// SDL 2.0.4 requires SDL_INIT_JOYSTICK to be initialized separately from
	// SDL_INIT_GAMEPAD for SDL_OpenJoystick() to work correctly,
	// despite https://wiki.libsdl.org/SDL_Init (retrieved 2016-08-16)
	// indicating SDL_INIT_JOYSTICK should be initialized automatically.
	if (!SDL_WasInit(SDL_INIT_JOYSTICK))
	{
		Com_DPrintf("Calling SDL_Init(SDL_INIT_JOYSTICK)...\n");
		if (!SDL_Init(SDL_INIT_JOYSTICK))
		{
			Com_DPrintf("SDL_Init(SDL_INIT_JOYSTICK) failed: %s\n", SDL_GetError());
			return;
		}
		Com_DPrintf("SDL_Init(SDL_INIT_JOYSTICK) passed.\n");
	}

	if (!SDL_WasInit(SDL_INIT_GAMEPAD))
	{
		Com_DPrintf("Calling SDL_Init(SDL_INIT_GAMEPAD)...\n");
		if (!SDL_Init(SDL_INIT_GAMEPAD))
		{
			Com_DPrintf("SDL_Init(SDL_INIT_GAMEPAD) failed: %s\n", SDL_GetError());
			return;
		}
		Com_DPrintf("SDL_Init(SDL_INIT_GAMEPAD) passed.\n");
	}

	SDL_JoystickID *ids = SDL_GetJoysticks(&total);
	Com_DPrintf("%d possible joysticks\n", total);

	// Print list and build cvar to allow ui to select joystick.
	for (i = 0; i < total; i++)
	{
		const char *name = SDL_GetJoystickNameForID(ids[i]);
		Q_strcat(buf, sizeof(buf), name ? name : "");
		Q_strcat(buf, sizeof(buf), "\n");
	}

	Cvar_Get( "in_availableJoysticks", "", CVAR_ROM );

	// Update cvar on in_restart or controller add/remove.
	Cvar_Set( "in_availableJoysticks", buf );

	if( !in_joystick->integer ) {
		Com_DPrintf( "Joystick is not active.\n" );
		SDL_QuitSubSystem(SDL_INIT_GAMEPAD);
		SDL_free(ids);
		return;
	}

	in_joystickNo = Cvar_Get( "in_joystickNo", "0", CVAR_ARCHIVE );
	if( in_joystickNo->integer < 0 || in_joystickNo->integer >= total )
		Cvar_Set( "in_joystickNo", "0" );

	// Open-F.A.K.K.2 (chunk 6.3): sticks move and turn in proportion
	in_joystickUseAnalog = Cvar_Get( "in_joystickUseAnalog", "1", CVAR_ARCHIVE );

	if (total == 0) {
		Com_Printf( "Game controller: none\n" );
		SDL_free(ids);
		return;
	}
	const SDL_JoystickID id = ids[in_joystickNo->integer];
	SDL_free(ids);

	stick = SDL_OpenJoystick( id );

	if (stick == NULL) {
		Com_DPrintf( "No joystick opened: %s\n", SDL_GetError() );
		return;
	}

	if (SDL_IsGamepad(id))
		gamepad = SDL_OpenGamepad(id);

	Com_Printf( "Game controller: %s%s\n", SDL_GetJoystickName( stick ), gamepad ? "" : " (no gamepad mapping)" );
	Com_DPrintf( "Joystick %d opened\n", in_joystickNo->integer );
	Com_DPrintf( "Name:       %s\n", SDL_GetJoystickName(stick) );
	Com_DPrintf( "Axes:       %d\n", SDL_GetNumJoystickAxes(stick) );
	Com_DPrintf( "Hats:       %d\n", SDL_GetNumJoystickHats(stick) );
	Com_DPrintf( "Buttons:    %d\n", SDL_GetNumJoystickButtons(stick) );
	Com_DPrintf( "Balls:      %d\n", SDL_GetNumJoystickBalls(stick) );
	Com_DPrintf( "Use Analog: %s\n", in_joystickUseAnalog->integer ? "Yes" : "No" );
	Com_DPrintf( "Is gamepad: %s\n", gamepad ? "Yes" : "No" );

}

/*
===============
IN_ShutdownJoystick
===============
*/
static void IN_ShutdownJoystick( void )
{
	if ( !SDL_WasInit( SDL_INIT_GAMEPAD ) )
		return;

	if ( !SDL_WasInit( SDL_INIT_JOYSTICK ) )
		return;

	if (gamepad)
	{
		SDL_CloseGamepad(gamepad);
		gamepad = NULL;
	}

	if (stick)
	{
		SDL_CloseJoystick(stick);
		stick = NULL;
	}

	SDL_QuitSubSystem(SDL_INIT_GAMEPAD);
	SDL_QuitSubSystem(SDL_INIT_JOYSTICK);
}


static qboolean KeyToAxisAndSign(int keynum, int *outAxis, int *outSign)
{
	const char *bind;

	if (!keynum)
		return qfalse;

	bind = Key_GetBinding(keynum);

	if (!bind || *bind != '+')
		return qfalse;

	*outSign = 0;

	if (Q_stricmp(bind, "+forward") == 0)
	{
		*outAxis = j_forward_axis->integer;
		*outSign = j_forward->value > 0.0f ? 1 : -1;
	}
	else if (Q_stricmp(bind, "+back") == 0)
	{
		*outAxis = j_forward_axis->integer;
		*outSign = j_forward->value > 0.0f ? -1 : 1;
	}
	else if (Q_stricmp(bind, "+moveleft") == 0)
	{
		*outAxis = j_side_axis->integer;
		*outSign = j_side->value > 0.0f ? -1 : 1;
	}
	else if (Q_stricmp(bind, "+moveright") == 0)
	{
		*outAxis = j_side_axis->integer;
		*outSign = j_side->value > 0.0f ? 1 : -1;
	}
	else if (Q_stricmp(bind, "+lookup") == 0)
	{
		*outAxis = j_pitch_axis->integer;
		*outSign = j_pitch->value > 0.0f ? -1 : 1;
	}
	else if (Q_stricmp(bind, "+lookdown") == 0)
	{
		*outAxis = j_pitch_axis->integer;
		*outSign = j_pitch->value > 0.0f ? 1 : -1;
	}
	else if (Q_stricmp(bind, "+left") == 0)
	{
		*outAxis = j_yaw_axis->integer;
		*outSign = j_yaw->value > 0.0f ? 1 : -1;
	}
	else if (Q_stricmp(bind, "+right") == 0)
	{
		*outAxis = j_yaw_axis->integer;
		*outSign = j_yaw->value > 0.0f ? -1 : 1;
	}
	else if (Q_stricmp(bind, "+moveup") == 0)
	{
		*outAxis = j_up_axis->integer;
		*outSign = j_up->value > 0.0f ? 1 : -1;
	}
	else if (Q_stricmp(bind, "+movedown") == 0)
	{
		*outAxis = j_up_axis->integer;
		*outSign = j_up->value > 0.0f ? -1 : 1;
	}

	return *outSign != 0;
}

/*
===============
IN_KeyFor
===============
*/
static keyNum_t IN_KeyFor( SDL_GamepadButton sdlButton )
{
	switch(sdlButton)
	{
		case SDL_GAMEPAD_BUTTON_SOUTH:               return K_PAD0_A;
		case SDL_GAMEPAD_BUTTON_EAST:               return K_PAD0_B;
		case SDL_GAMEPAD_BUTTON_WEST:               return K_PAD0_X;
		case SDL_GAMEPAD_BUTTON_NORTH:               return K_PAD0_Y;
		case SDL_GAMEPAD_BUTTON_BACK:            return K_PAD0_BACK;
		case SDL_GAMEPAD_BUTTON_GUIDE:           return K_PAD0_GUIDE;
		case SDL_GAMEPAD_BUTTON_START:           return K_PAD0_START;
		case SDL_GAMEPAD_BUTTON_LEFT_STICK:       return K_PAD0_LEFTSTICK_CLICK;
		case SDL_GAMEPAD_BUTTON_RIGHT_STICK:      return K_PAD0_RIGHTSTICK_CLICK;
		case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER:    return K_PAD0_LEFTSHOULDER;
		case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER:   return K_PAD0_RIGHTSHOULDER;
		case SDL_GAMEPAD_BUTTON_DPAD_UP:         return K_PAD0_DPAD_UP;
		case SDL_GAMEPAD_BUTTON_DPAD_DOWN:       return K_PAD0_DPAD_DOWN;
		case SDL_GAMEPAD_BUTTON_DPAD_LEFT:       return K_PAD0_DPAD_LEFT;
		case SDL_GAMEPAD_BUTTON_DPAD_RIGHT:      return K_PAD0_DPAD_RIGHT;
#if SDL_VERSION_ATLEAST( 2, 0, 14 )
		case SDL_GAMEPAD_BUTTON_MISC1:           return K_PAD0_MISC1;
		case SDL_GAMEPAD_BUTTON_RIGHT_PADDLE1:         return K_PAD0_PADDLE1;
		case SDL_GAMEPAD_BUTTON_LEFT_PADDLE1:         return K_PAD0_PADDLE2;
		case SDL_GAMEPAD_BUTTON_RIGHT_PADDLE2:         return K_PAD0_PADDLE3;
		case SDL_GAMEPAD_BUTTON_LEFT_PADDLE2:         return K_PAD0_PADDLE4;
		case SDL_GAMEPAD_BUTTON_TOUCHPAD:        return K_PAD0_TOUCHPAD;
#endif

		default:
			Com_Error(ERR_DROP, "IN_KeyFor: unhandled SDL button: %d", sdlButton);
			break;
	}

	return 0;
}

/*
===============
IN_GamepadMove
===============
*/
static void IN_GamepadMove( void )
{
	int i;
	int translatedAxes[MAX_JOYSTICK_AXIS];
	qboolean translatedAxesSet[MAX_JOYSTICK_AXIS];

	SDL_UpdateGamepads();

	// check buttons
	for (i = 0; i < SDL_GAMEPAD_BUTTON_COUNT; i++)
	{
		SDL_GamepadButton sdlButton = SDL_GAMEPAD_BUTTON_SOUTH + i;
		qboolean pressed = SDL_GetGamepadButton(gamepad, sdlButton);
		if (pressed != stick_state.buttons[i])
		{
			Com_QueueEvent(in_eventTime, SE_KEY, IN_KeyFor(sdlButton), pressed, 0, NULL);
			stick_state.buttons[i] = pressed;
		}
	}

	// must defer translated axes until all real axes are processed
	// must be done this way to prevent a later mapped axis from zeroing out a previous one
	if (in_joystickUseAnalog->integer)
	{
		for (i = 0; i < MAX_JOYSTICK_AXIS; i++)
		{
			translatedAxes[i] = 0;
			translatedAxesSet[i] = qfalse;
		}
	}

	// check axes
	for (i = 0; i < SDL_GAMEPAD_AXIS_COUNT; i++)
	{
		int axis = SDL_GetGamepadAxis(gamepad, SDL_GAMEPAD_AXIS_LEFTX + i);
		int oldAxis = stick_state.oldaaxes[i];

		// Smoothly ramp from dead zone to maximum value
		float f = ((float)abs(axis) / 32767.0f - in_joystickThreshold->value) / (1.0f - in_joystickThreshold->value);

		if (f < 0.0f)
			f = 0.0f;

		axis = (int)(32767 * ((axis < 0) ? -f : f));

		if (axis != oldAxis)
		{
			const int negMap[SDL_GAMEPAD_AXIS_COUNT] = { K_PAD0_LEFTSTICK_LEFT,  K_PAD0_LEFTSTICK_UP,   K_PAD0_RIGHTSTICK_LEFT,  K_PAD0_RIGHTSTICK_UP, 0, 0 };
			const int posMap[SDL_GAMEPAD_AXIS_COUNT] = { K_PAD0_LEFTSTICK_RIGHT, K_PAD0_LEFTSTICK_DOWN, K_PAD0_RIGHTSTICK_RIGHT, K_PAD0_RIGHTSTICK_DOWN, K_PAD0_LEFTTRIGGER, K_PAD0_RIGHTTRIGGER };

			qboolean posAnalog = qfalse, negAnalog = qfalse;
			int negKey = negMap[i];
			int posKey = posMap[i];

			if (in_joystickUseAnalog->integer)
			{
				int posAxis = 0, posSign = 0, negAxis = 0, negSign = 0;

				// get axes and axes signs for keys if available
				posAnalog = KeyToAxisAndSign(posKey, &posAxis, &posSign);
				negAnalog = KeyToAxisAndSign(negKey, &negAxis, &negSign);

				// positive to negative/neutral -> keyup if axis hasn't yet been set
				if (posAnalog && !translatedAxesSet[posAxis] && oldAxis > 0 && axis <= 0)
				{
					translatedAxes[posAxis] = 0;
					translatedAxesSet[posAxis] = qtrue;
				}

				// negative to positive/neutral -> keyup if axis hasn't yet been set
				if (negAnalog && !translatedAxesSet[negAxis] && oldAxis < 0 && axis >= 0)
				{
					translatedAxes[negAxis] = 0;
					translatedAxesSet[negAxis] = qtrue;
				}

				// negative/neutral to positive -> keydown
				if (posAnalog && axis > 0)
				{
					translatedAxes[posAxis] = axis * posSign;
					translatedAxesSet[posAxis] = qtrue;
				}

				// positive/neutral to negative -> keydown
				if (negAnalog && axis < 0)
				{
					translatedAxes[negAxis] = -axis * negSign;
					translatedAxesSet[negAxis] = qtrue;
				}
			}

			// keyups first so they get overridden by keydowns later

			// positive to negative/neutral -> keyup
			if (!posAnalog && posKey && oldAxis > 0 && axis <= 0)
				Com_QueueEvent(in_eventTime, SE_KEY, posKey, qfalse, 0, NULL);

			// negative to positive/neutral -> keyup
			if (!negAnalog && negKey && oldAxis < 0 && axis >= 0)
				Com_QueueEvent(in_eventTime, SE_KEY, negKey, qfalse, 0, NULL);

			// negative/neutral to positive -> keydown
			if (!posAnalog && posKey && oldAxis <= 0 && axis > 0)
				Com_QueueEvent(in_eventTime, SE_KEY, posKey, qtrue, 0, NULL);

			// positive/neutral to negative -> keydown
			if (!negAnalog && negKey && oldAxis >= 0 && axis < 0)
				Com_QueueEvent(in_eventTime, SE_KEY, negKey, qtrue, 0, NULL);

			stick_state.oldaaxes[i] = axis;
		}
	}

	// set translated axes
	if (in_joystickUseAnalog->integer)
	{
		for (i = 0; i < MAX_JOYSTICK_AXIS; i++)
		{
			if (translatedAxesSet[i])
				Com_QueueEvent(in_eventTime, SE_JOYSTICK_AXIS, i, translatedAxes[i], 0, NULL);
		}
	}
}


/*
===============
IN_JoyMove
===============
*/
static void IN_JoyMove( void )
{
	unsigned int axes = 0;
	unsigned int hats = 0;
	int total = 0;
	int i = 0;

	if (gamepad)
	{
		IN_GamepadMove();
		return;
	}

	if (!stick)
		return;

	SDL_UpdateJoysticks();

	// update the ball state.
	total = SDL_GetNumJoystickBalls(stick);
	if (total > 0)
	{
		int balldx = 0;
		int balldy = 0;
		for (i = 0; i < total; i++)
		{
			int dx = 0;
			int dy = 0;
			SDL_GetJoystickBall(stick, i, &dx, &dy);
			balldx += dx;
			balldy += dy;
		}
		if (balldx || balldy)
		{
			// !!! FIXME: is this good for stick balls, or just mice?
			// Scale like the mouse input...
			if (abs(balldx) > 1)
				balldx *= 2;
			if (abs(balldy) > 1)
				balldy *= 2;
			Com_QueueEvent( in_eventTime, SE_MOUSE, balldx, balldy, 0, NULL );
		}
	}

	// now query the stick buttons...
	total = SDL_GetNumJoystickButtons(stick);
	if (total > 0)
	{
		if (total > ARRAY_LEN(stick_state.buttons))
			total = ARRAY_LEN(stick_state.buttons);
		for (i = 0; i < total; i++)
		{
			qboolean pressed = (SDL_GetJoystickButton(stick, i) != 0);
			if (pressed != stick_state.buttons[i])
			{
				Com_QueueEvent( in_eventTime, SE_KEY, K_JOY1 + i, pressed, 0, NULL );
				stick_state.buttons[i] = pressed;
			}
		}
	}

	// look at the hats...
	total = SDL_GetNumJoystickHats(stick);
	if (total > 0)
	{
		if (total > 4) total = 4;
		for (i = 0; i < total; i++)
		{
			((Uint8 *)&hats)[i] = SDL_GetJoystickHat(stick, i);
		}
	}

	// update hat state
	if (hats != stick_state.oldhats)
	{
		for( i = 0; i < 4; i++ ) {
			if( ((Uint8 *)&hats)[i] != ((Uint8 *)&stick_state.oldhats)[i] ) {
				// release event
				switch( ((Uint8 *)&stick_state.oldhats)[i] ) {
					case SDL_HAT_UP:
						Com_QueueEvent( in_eventTime, SE_KEY, hat_keys[4*i + 0], qfalse, 0, NULL );
						break;
					case SDL_HAT_RIGHT:
						Com_QueueEvent( in_eventTime, SE_KEY, hat_keys[4*i + 1], qfalse, 0, NULL );
						break;
					case SDL_HAT_DOWN:
						Com_QueueEvent( in_eventTime, SE_KEY, hat_keys[4*i + 2], qfalse, 0, NULL );
						break;
					case SDL_HAT_LEFT:
						Com_QueueEvent( in_eventTime, SE_KEY, hat_keys[4*i + 3], qfalse, 0, NULL );
						break;
					case SDL_HAT_RIGHTUP:
						Com_QueueEvent( in_eventTime, SE_KEY, hat_keys[4*i + 0], qfalse, 0, NULL );
						Com_QueueEvent( in_eventTime, SE_KEY, hat_keys[4*i + 1], qfalse, 0, NULL );
						break;
					case SDL_HAT_RIGHTDOWN:
						Com_QueueEvent( in_eventTime, SE_KEY, hat_keys[4*i + 2], qfalse, 0, NULL );
						Com_QueueEvent( in_eventTime, SE_KEY, hat_keys[4*i + 1], qfalse, 0, NULL );
						break;
					case SDL_HAT_LEFTUP:
						Com_QueueEvent( in_eventTime, SE_KEY, hat_keys[4*i + 0], qfalse, 0, NULL );
						Com_QueueEvent( in_eventTime, SE_KEY, hat_keys[4*i + 3], qfalse, 0, NULL );
						break;
					case SDL_HAT_LEFTDOWN:
						Com_QueueEvent( in_eventTime, SE_KEY, hat_keys[4*i + 2], qfalse, 0, NULL );
						Com_QueueEvent( in_eventTime, SE_KEY, hat_keys[4*i + 3], qfalse, 0, NULL );
						break;
					default:
						break;
				}
				// press event
				switch( ((Uint8 *)&hats)[i] ) {
					case SDL_HAT_UP:
						Com_QueueEvent( in_eventTime, SE_KEY, hat_keys[4*i + 0], qtrue, 0, NULL );
						break;
					case SDL_HAT_RIGHT:
						Com_QueueEvent( in_eventTime, SE_KEY, hat_keys[4*i + 1], qtrue, 0, NULL );
						break;
					case SDL_HAT_DOWN:
						Com_QueueEvent( in_eventTime, SE_KEY, hat_keys[4*i + 2], qtrue, 0, NULL );
						break;
					case SDL_HAT_LEFT:
						Com_QueueEvent( in_eventTime, SE_KEY, hat_keys[4*i + 3], qtrue, 0, NULL );
						break;
					case SDL_HAT_RIGHTUP:
						Com_QueueEvent( in_eventTime, SE_KEY, hat_keys[4*i + 0], qtrue, 0, NULL );
						Com_QueueEvent( in_eventTime, SE_KEY, hat_keys[4*i + 1], qtrue, 0, NULL );
						break;
					case SDL_HAT_RIGHTDOWN:
						Com_QueueEvent( in_eventTime, SE_KEY, hat_keys[4*i + 2], qtrue, 0, NULL );
						Com_QueueEvent( in_eventTime, SE_KEY, hat_keys[4*i + 1], qtrue, 0, NULL );
						break;
					case SDL_HAT_LEFTUP:
						Com_QueueEvent( in_eventTime, SE_KEY, hat_keys[4*i + 0], qtrue, 0, NULL );
						Com_QueueEvent( in_eventTime, SE_KEY, hat_keys[4*i + 3], qtrue, 0, NULL );
						break;
					case SDL_HAT_LEFTDOWN:
						Com_QueueEvent( in_eventTime, SE_KEY, hat_keys[4*i + 2], qtrue, 0, NULL );
						Com_QueueEvent( in_eventTime, SE_KEY, hat_keys[4*i + 3], qtrue, 0, NULL );
						break;
					default:
						break;
				}
			}
		}
	}

	// save hat state
	stick_state.oldhats = hats;

	// finally, look at the axes...
	total = SDL_GetNumJoystickAxes(stick);
	if (total > 0)
	{
		if (in_joystickUseAnalog->integer)
		{
			if (total > MAX_JOYSTICK_AXIS) total = MAX_JOYSTICK_AXIS;
			for (i = 0; i < total; i++)
			{
				Sint16 axis = SDL_GetJoystickAxis(stick, i);
				float f = ( (float) abs(axis) ) / 32767.0f;
				
				if( f < in_joystickThreshold->value ) axis = 0;

				if ( axis != stick_state.oldaaxes[i] )
				{
					Com_QueueEvent( in_eventTime, SE_JOYSTICK_AXIS, i, axis, 0, NULL );
					stick_state.oldaaxes[i] = axis;
				}
			}
		}
		else
		{
			if (total > 16) total = 16;
			for (i = 0; i < total; i++)
			{
				Sint16 axis = SDL_GetJoystickAxis(stick, i);
				float f = ( (float) axis ) / 32767.0f;
				if( f < -in_joystickThreshold->value ) {
					axes |= ( 1 << ( i * 2 ) );
				} else if( f > in_joystickThreshold->value ) {
					axes |= ( 1 << ( ( i * 2 ) + 1 ) );
				}
			}
		}
	}

	/* Time to update axes state based on old vs. new. */
	if (axes != stick_state.oldaxes)
	{
		for( i = 0; i < 16; i++ ) {
			if( ( axes & ( 1 << i ) ) && !( stick_state.oldaxes & ( 1 << i ) ) ) {
				Com_QueueEvent( in_eventTime, SE_KEY, joy_keys[i], qtrue, 0, NULL );
			}

			if( !( axes & ( 1 << i ) ) && ( stick_state.oldaxes & ( 1 << i ) ) ) {
				Com_QueueEvent( in_eventTime, SE_KEY, joy_keys[i], qfalse, 0, NULL );
			}
		}
	}

	/* Save for future generations. */
	stick_state.oldaxes = axes;
}

/*
===============
IN_ProcessEvents
===============
*/
static void IN_ProcessEvents( void )
{
	SDL_Event e;
	keyNum_t key = 0;
	static keyNum_t lastKeyDown = 0;

	if( !SDL_WasInit( SDL_INIT_VIDEO ) )
			return;

	while( SDL_PollEvent( &e ) )
	{
		switch( e.type )
		{
			case SDL_EVENT_KEY_DOWN:
				if ( e.key.repeat && CL_KeyCatchers( ) == 0 )
					break;

				if( ( key = IN_TranslateSDLToQ3Key( &e.key, qtrue ) ) )
					Com_QueueEvent( in_eventTime, SE_KEY, key, qtrue, 0, NULL );

				if( key == K_BACKSPACE )
					Com_QueueEvent( in_eventTime, SE_CHAR, CTRL('h'), 0, 0, NULL );
				else if (key == K_ENTER || key == K_TAB || key == K_ESCAPE) // Added in OPM: mostly used by UINotepad
					Com_QueueEvent( in_eventTime, SE_CHAR, key, 0, 0, NULL);
				else if( Key_IsDown( K_CTRL ) && key >= 'a' && key <= 'z' )
					Com_QueueEvent( in_eventTime, SE_CHAR, CTRL(key), 0, 0, NULL );

				lastKeyDown = key;
				break;

			case SDL_EVENT_KEY_UP:
				if( ( key = IN_TranslateSDLToQ3Key( &e.key, qfalse ) ) )
					Com_QueueEvent( in_eventTime, SE_KEY, key, qfalse, 0, NULL );

				lastKeyDown = 0;
				break;

			case SDL_EVENT_TEXT_INPUT:
				if( lastKeyDown != K_CONSOLE )
				{
					const char *c = e.text.text;

					// Quick and dirty UTF-8 to UTF-32 conversion
					while( *c )
					{
						int utf32 = 0;

						if( ( *c & 0x80 ) == 0 )
							utf32 = *c++;
						else if( ( *c & 0xE0 ) == 0xC0 ) // 110x xxxx
						{
							utf32 |= ( *c++ & 0x1F ) << 6;
							utf32 |= ( *c++ & 0x3F );
						}
						else if( ( *c & 0xF0 ) == 0xE0 ) // 1110 xxxx
						{
							utf32 |= ( *c++ & 0x0F ) << 12;
							utf32 |= ( *c++ & 0x3F ) << 6;
							utf32 |= ( *c++ & 0x3F );
						}
						else if( ( *c & 0xF8 ) == 0xF0 ) // 1111 0xxx
						{
							utf32 |= ( *c++ & 0x07 ) << 18;
							utf32 |= ( *c++ & 0x3F ) << 12;
							utf32 |= ( *c++ & 0x3F ) << 6;
							utf32 |= ( *c++ & 0x3F );
						}
						else
						{
							Com_DPrintf( "Unrecognised UTF-8 lead byte: 0x%x\n", (unsigned int)*c );
							c++;
						}

						if( utf32 != 0 )
						{
							if( IN_IsConsoleKey( 0, utf32 ) )
							{
								Com_QueueEvent( in_eventTime, SE_KEY, K_CONSOLE, qtrue, 0, NULL );
								Com_QueueEvent( in_eventTime, SE_KEY, K_CONSOLE, qfalse, 0, NULL );
							}
							else
								Com_QueueEvent( in_eventTime, SE_CHAR, utf32, 0, 0, NULL );
						}
          }
        }
				break;

			case SDL_EVENT_MOUSE_MOTION:
				IN_ClearScriptedPointer( ); // the real mouse moved
				if( mouseActive )
				{
					// SDL 3 reports sub-pixel motion; carry the fractions to the next event.
					static float restX, restY;
					const float x = e.motion.xrel + restX, y = e.motion.yrel + restY;
					const int   dx = (int)x, dy = (int)y;
					restX = x - (float)dx;
					restY = y - (float)dy;
					if( !dx && !dy )
						break;
					Com_QueueEvent( in_eventTime, SE_MOUSE, dx, dy, 0, NULL );
				}
				break;

			case SDL_EVENT_MOUSE_BUTTON_DOWN:
			case SDL_EVENT_MOUSE_BUTTON_UP:
				{
					int b;
					switch( e.button.button )
					{
						case SDL_BUTTON_LEFT:   b = K_MOUSE1;     break;
						case SDL_BUTTON_MIDDLE: b = K_MOUSE3;     break;
						case SDL_BUTTON_RIGHT:  b = K_MOUSE2;     break;
						case SDL_BUTTON_X1:     b = K_MOUSE4;     break;
						case SDL_BUTTON_X2:     b = K_MOUSE5;     break;
						default:                b = K_AUX1 + ( e.button.button - SDL_BUTTON_X2 + 1 ) % 16; break;
					}
					Com_QueueEvent( in_eventTime, SE_KEY, b,
						( e.type == SDL_EVENT_MOUSE_BUTTON_DOWN ? qtrue : qfalse ), 0, NULL );
				}
				break;

			case SDL_EVENT_MOUSE_WHEEL:
				if( e.wheel.y > 0 )
				{
					Com_QueueEvent( in_eventTime, SE_KEY, K_MWHEELUP, qtrue, 0, NULL );
					Com_QueueEvent( in_eventTime, SE_KEY, K_MWHEELUP, qfalse, 0, NULL );
				}
				else if( e.wheel.y < 0 )
				{
					Com_QueueEvent( in_eventTime, SE_KEY, K_MWHEELDOWN, qtrue, 0, NULL );
					Com_QueueEvent( in_eventTime, SE_KEY, K_MWHEELDOWN, qfalse, 0, NULL );
				}
				break;

			case SDL_EVENT_GAMEPAD_ADDED:
			case SDL_EVENT_GAMEPAD_REMOVED:
				if (in_joystick->integer)
					IN_InitJoystick();
				break;

			case SDL_EVENT_QUIT:
				Cbuf_ExecuteText(EXEC_NOW, "quit Closed window\n");
				break;

			case SDL_EVENT_WINDOW_RESIZED:
				{
					int width, height;

					width = e.window.data1;
					height = e.window.data2;

					// ignore this event on fullscreen
					if( CL_IsFullscreen( ) )
					{
						break;
					}

					// check if size actually changed (Open-F.A.K.K.2: the
					// window's size is r_width/r_height, in points, which
					// the window's events are in too)
					if( Cvar_VariableIntegerValue( "r_width" ) == width
						&& Cvar_VariableIntegerValue( "r_height" ) == height )
					{
						break;
					}

					Cvar_SetValue( "r_width", width );
					Cvar_SetValue( "r_height", height );

					// Wait until user stops dragging for 1 second, so
					// we aren't constantly recreating the renderer while
					// they drag...
					vidRestartTime = Sys_Milliseconds( ) + 1000;
				}
				break;

			case SDL_EVENT_WINDOW_MINIMIZED:    Cvar_SetValue( "com_minimized", 1 ); break;
			case SDL_EVENT_WINDOW_RESTORED:
			case SDL_EVENT_WINDOW_MAXIMIZED:    Cvar_SetValue( "com_minimized", 0 ); break;
			case SDL_EVENT_WINDOW_FOCUS_LOST:   Cvar_SetValue( "com_unfocused", 1 ); break;
			case SDL_EVENT_WINDOW_FOCUS_GAINED: Cvar_SetValue( "com_unfocused", 0 ); break;

#if defined(PROTOCOL_HANDLER) && defined(__APPLE__)
			case SDL_EVENT_DROP_FILE:
				{
					const char *filename = e.drop.data;

					// Handle macOS open URL event. URL protocol scheme must be set in Info.plist.
					if( !Q_strncmp( filename, PROTOCOL_HANDLER ":", strlen( PROTOCOL_HANDLER ":" ) ) )
					{
						char *protocolCommand = Sys_ParseProtocolUri( filename );

						if( protocolCommand )
						{
							Cbuf_ExecuteText( EXEC_APPEND, va( "%s\n", protocolCommand ) );
							free( protocolCommand );
						}
					}

				}
				break;
#endif

			default:
				break;
		}
	}
}

/*
===============
IN_Frame
===============
*/
void IN_Frame( void )
{
	qboolean loading;

	// Open-F.A.K.K.2: nothing to read before CL_InitRef opens the window
	if( !SDL_window )
		return;

	IN_JoyMove( );

	// If not DISCONNECTED (main menu) or ACTIVE (in game), we're loading
	loading = CL_IsLoading( );

	const qboolean isFullscreen = CL_IsFullscreen( );

	// Open-F.A.K.K.2: the menus point with the system cursor (chunk 6.4), so
	// the mouse is let go for them in full screen too; Quake 3 kept it in
	// relative mode there, which hides the cursor, and drew its own
	if( CL_KeyCatchers( ) & (KEYCATCH_CONSOLE|KEYCATCH_UI) )
	{
		// a menu or the console is up
		IN_DeactivateMouse( isFullscreen );
	}
	else if( loading )
	{
		IN_DeactivateMouse( isFullscreen );
	}
	else if( !( SDL_GetWindowFlags( SDL_window ) & SDL_WINDOW_INPUT_FOCUS ) )
	{
		// Window not got focus
		IN_DeactivateMouse( isFullscreen );
	}
	else
		IN_ActivateMouse( isFullscreen );

	IN_ProcessEvents( );

	// Set event time for next frame to earliest possible time an event could happen
	in_eventTime = Sys_Milliseconds( );

	// In case we had to delay actual restart of video system
	if( ( vidRestartTime != 0 ) && ( vidRestartTime < Sys_Milliseconds( ) ) )
	{
		vidRestartTime = 0;
		Cbuf_AddText( "vid_restart\n" );
	}
}

/*
===============
IN_VirtualPad_f

Open-F.A.K.K.2 (chunk 6.3, suite T6.7): a gamepad that exists only in SDL,
for tests that plug one in, press its buttons, move its sticks and pull it
out again, through the same events a real one sends:

  in_virtualpad attach
  in_virtualpad button <a|b|x|y|back|guide|start|leftstick|rightstick|
                        leftshoulder|rightshoulder|dpup|dpdown|dpleft|
                        dpright> <0|1>
  in_virtualpad axis <leftx|lefty|rightx|righty|lefttrigger|righttrigger>
                     <-32768..32767>

(SDL's names. A virtual trigger rests at -32768: 0 is half pulled.)
  in_virtualpad detach
===============
*/
static SDL_JoystickID virtualPadId;
static SDL_Joystick *virtualPad;

static void IN_VirtualPad_f( void )
{
	const char *what = Cmd_Argv( 1 );

	if( !Q_stricmp( what, "attach" ) )
	{
		SDL_VirtualJoystickDesc desc;

		if( virtualPad )
			return;
		if( !SDL_WasInit( SDL_INIT_GAMEPAD ) && !SDL_InitSubSystem( SDL_INIT_GAMEPAD ) )
		{
			Com_Printf( "in_virtualpad: %s\n", SDL_GetError() );
			return;
		}
		// a test's window may not have focus, and SDL drops controller
		// presses then; a real controller still follows the focus
		SDL_SetHint( SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1" );
		SDL_INIT_INTERFACE( &desc );
		desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
		desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
		desc.nbuttons = SDL_GAMEPAD_BUTTON_DPAD_RIGHT + 1;
		desc.button_mask = ( 1u << ( SDL_GAMEPAD_BUTTON_DPAD_RIGHT + 1 ) ) - 1;
		desc.axis_mask = ( 1u << SDL_GAMEPAD_AXIS_COUNT ) - 1;
		desc.name = "Open-F.A.K.K.2 virtual gamepad";
		virtualPadId = SDL_AttachVirtualJoystick( &desc );
		virtualPad = virtualPadId ? SDL_OpenJoystick( virtualPadId ) : NULL;
		if( !virtualPad )
		{
			Com_Printf( "in_virtualpad: %s\n", SDL_GetError() );
			return;
		}
		// triggers at rest (a virtual axis starts at 0, a half-pulled trigger)
		SDL_SetJoystickVirtualAxis( virtualPad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, SDL_JOYSTICK_AXIS_MIN );
		SDL_SetJoystickVirtualAxis( virtualPad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, SDL_JOYSTICK_AXIS_MIN );
		return;
	}
	if( !virtualPad )
	{
		Com_Printf( "in_virtualpad: attach first\n" );
		return;
	}
	if( !Q_stricmp( what, "detach" ) )
	{
		SDL_CloseJoystick( virtualPad );
		SDL_DetachVirtualJoystick( virtualPadId );
		virtualPad = NULL;
		virtualPadId = 0;
		SDL_ResetHint( SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS );
	}
	else if( !Q_stricmp( what, "button" ) )
	{
		const SDL_GamepadButton button = SDL_GetGamepadButtonFromString( Cmd_Argv( 2 ) );
		if( button == SDL_GAMEPAD_BUTTON_INVALID )
			Com_Printf( "in_virtualpad: no button %s\n", Cmd_Argv( 2 ) );
		else if( !SDL_SetJoystickVirtualButton( virtualPad, button, atoi( Cmd_Argv( 3 ) ) != 0 ) )
			Com_Printf( "in_virtualpad: %s\n", SDL_GetError() );
	}
	else if( !Q_stricmp( what, "axis" ) )
	{
		const SDL_GamepadAxis axis = SDL_GetGamepadAxisFromString( Cmd_Argv( 2 ) );
		if( axis == SDL_GAMEPAD_AXIS_INVALID )
			Com_Printf( "in_virtualpad: no axis %s\n", Cmd_Argv( 2 ) );
		else
			SDL_SetJoystickVirtualAxis( virtualPad, axis, (Sint16)atoi( Cmd_Argv( 3 ) ) );
	}
}

/*
===============
IN_Event_f

Open-F.A.K.K.2 (suites T6.6, T6.7, chunk 6.7): keyboard and mouse events
pushed into SDL's queue, so they take the same path as the user's:

  in_event key <SDL scancode name, as "W" or "Left Ctrl"> <0|1>
  in_event button <1 left|2 middle|3 right|4|5> <0|1>
  in_event wheel <up|down>
  in_event motion <dx> <dy>
  in_event text <characters>
  in_event pointer <fx> <fy>   (the interface's pointer, at fractions of the
                                window's width and height)

Motion goes straight to the client: SDL reads the mouse only while the
window has focus, which a test's window may not.
===============
*/
static void IN_Event_f( void )
{
	const char *what = Cmd_Argv( 1 );
	SDL_Event e;

	SDL_zero( e );
	if( !Q_stricmp( what, "key" ) )
	{
		// the name may have spaces ("Left Ctrl"): every word but the last
		char name[ 64 ] = "";
		int i;
		SDL_Scancode scancode;
		for( i = 2; i < Cmd_Argc() - 1; i++ )
		{
			if( i > 2 )
				Q_strcat( name, sizeof( name ), " " );
			Q_strcat( name, sizeof( name ), Cmd_Argv( i ) );
		}
		scancode = SDL_GetScancodeFromName( name );
		if( scancode == SDL_SCANCODE_UNKNOWN )
		{
			Com_Printf( "in_event: no key %s\n", name );
			return;
		}
		e.type = atoi( Cmd_Argv( Cmd_Argc() - 1 ) ) ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
		e.key.windowID = SDL_GetWindowID( SDL_window );
		e.key.scancode = scancode;
		e.key.key = SDL_GetKeyFromScancode( scancode, SDL_KMOD_NONE, false );
		e.key.down = e.type == SDL_EVENT_KEY_DOWN;
	}
	else if( !Q_stricmp( what, "button" ) )
	{
		e.type = atoi( Cmd_Argv( 3 ) ) ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
		e.button.windowID = SDL_GetWindowID( SDL_window );
		e.button.button = (Uint8)atoi( Cmd_Argv( 2 ) );
		e.button.down = e.type == SDL_EVENT_MOUSE_BUTTON_DOWN;
		e.button.clicks = 1;
	}
	else if( !Q_stricmp( what, "wheel" ) )
	{
		e.type = SDL_EVENT_MOUSE_WHEEL;
		e.wheel.windowID = SDL_GetWindowID( SDL_window );
		e.wheel.y = !Q_stricmp( Cmd_Argv( 2 ), "down" ) ? -1.0f : 1.0f;
	}
	else if( !Q_stricmp( what, "text" ) )
	{
		// typed characters, as the text input events keys make
		const char *c = Cmd_ArgsFrom( 2 );
		for( ; *c; c++ )
			Com_QueueEvent( Sys_Milliseconds(), SE_CHAR, (unsigned char)*c, 0, 0, NULL );
		return;
	}
	else if( !Q_stricmp( what, "pointer" ) )
	{
		// the interface's pointer, at a fraction of the window's size
		int w = 0, h = 0;
		SDL_GetWindowSizeInPixels( SDL_window, &w, &h );
		IN_SetScriptedPointer( (int)( atof( Cmd_Argv( 2 ) ) * w ), (int)( atof( Cmd_Argv( 3 ) ) * h ) );
		CL_SetMousePos( (int)( atof( Cmd_Argv( 2 ) ) * w ), (int)( atof( Cmd_Argv( 3 ) ) * h ) );
		return;
	}
	else if( !Q_stricmp( what, "motion" ) )
	{
		Com_QueueEvent( Sys_Milliseconds(), SE_MOUSE, atoi( Cmd_Argv( 2 ) ), atoi( Cmd_Argv( 3 ) ), 0, NULL );
		return;
	}
	else
	{
		Com_Printf( "usage: in_event <key|button|wheel|motion|text|pointer> ...\n" );
		return;
	}
	if( !SDL_PushEvent( &e ) )
		Com_Printf( "in_event: %s\n", SDL_GetError() );
}

/*
===============
IN_Init
===============
*/
void IN_Init( void *windowData )
{
	SDL_WindowFlags appState;

	if( !SDL_WasInit( SDL_INIT_VIDEO ) )
	{
		Com_Error( ERR_FATAL, "IN_Init called before SDL_Init( SDL_INIT_VIDEO )" );
		return;
	}

	SDL_window = (SDL_Window *)windowData;

	Com_DPrintf( "\n------- Input Initialization -------\n" );

	in_keyboardDebug = Cvar_Get( "in_keyboardDebug", "0", CVAR_ARCHIVE );

	// mouse variables
	in_mouse = Cvar_Get( "in_mouse", "1", CVAR_ARCHIVE );
	in_nograb = Cvar_Get( "in_nograb", "0", CVAR_ARCHIVE );
	in_grabkeyboard = Cvar_Get( "in_grabkeyboard", "1", CVAR_ARCHIVE );

	// Open-F.A.K.K.2 (chunk 6.3): game controllers work out of the box
	in_joystick = Cvar_Get( "in_joystick", "1", CVAR_ARCHIVE|CVAR_LATCH );
	in_joystickThreshold = Cvar_Get( "joy_threshold", "0.15", CVAR_ARCHIVE );

#if defined(PROTOCOL_HANDLER) && defined(__APPLE__)
	SDL_SetEventEnabled( SDL_EVENT_DROP_FILE, true );
#endif

	SDL_StartTextInput( SDL_window );

	mouseAvailable = ( in_mouse->value != 0 );
	IN_DeactivateMouse( CL_IsFullscreen( ) );

	appState = SDL_GetWindowFlags( SDL_window );
	Cvar_SetValue( "com_unfocused",	( appState & SDL_WINDOW_INPUT_FOCUS ) ? 0 : 1 );
	Cvar_SetValue( "com_minimized", ( appState & SDL_WINDOW_MINIMIZED ) ? 1 : 0 );

	IN_InitJoystick( );
	Cmd_AddCommand( "in_virtualpad", IN_VirtualPad_f );
	Cmd_AddCommand( "in_event", IN_Event_f );
	Com_DPrintf( "------------------------------------\n" );
}

/*
===============
IN_Shutdown
===============
*/
void IN_Shutdown( void )
{
	SDL_StopTextInput( SDL_window );
	SDL_SetWindowKeyboardGrab( SDL_window, false );

	IN_DeactivateMouse( CL_IsFullscreen( ) );
	mouseAvailable = qfalse;

	Cmd_RemoveCommand( "in_virtualpad" );
	Cmd_RemoveCommand( "in_event" );
	if( virtualPad )
	{
		SDL_CloseJoystick( virtualPad );
		SDL_DetachVirtualJoystick( virtualPadId );
		virtualPad = NULL;
		virtualPadId = 0;
	}
	IN_ShutdownJoystick( );

	SDL_window = NULL;
}

/*
===============
IN_Restart
===============
*/
void IN_Restart( void )
{
	IN_ShutdownJoystick( );
	IN_Init( SDL_window );
}
