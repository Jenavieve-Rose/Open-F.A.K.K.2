// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - the mock engine for the game-module tests (chunk 3.7).
//
// A test double for every member of fgame's game_import_t: printing, errors,
// memory, cvars, commands, files, configstrings and the debug-line buffer
// behave like the engine's; everything else (collision, TIKI, sound) is a
// recording stub that counts its calls and returns zero
// (MockImports.generated.cpp, from scripts/gen-mock-imports.py). File reads
// come from the retail data through engine/formats, written files stay in
// memory.
//
// The standard headers come first: Ritual's q_shared.h defines min and max
// as macros.
#pragma once

#include <cstdarg>
#include <map>
#include <string>
#include <vector>

#include "g_local.h"

namespace mock {

// gi.Error throws this; the engine would longjmp out of the frame.
struct GameError {
    int         level;
    std::string message;
};

// Clears every record and all state (cvars, files, configstrings, log).
void Reset();

// Reads files from the retail "fakk" folder (its paks and loose files).
// Without it, only files the game wrote are readable.
bool UseGameData( const std::string &fakkDir, std::string *error );

// The import table for GetGameAPI.
game_import_t *Imports();

// Counts a call to an import; Calls() reads the count.
void Record( const char *name );
int  Calls( const std::string &name );

// Printed lines (Printf, DPrintf, DebugPrintf, centre prints, server commands).
const std::vector<std::string> &Log();

// Sets the command line argc / argv / args answer.
void SetCommand( const std::string &line );

// A file the game wrote, or empty; Written() lists them.
bool WrittenFile( const std::string &qpath, std::vector<unsigned char> *out );
std::vector<std::string> Written();
// Makes a file readable as if the game had written it (save tests).
void PutFile( const std::string &qpath, const std::vector<unsigned char> &data );

const char *Configstring( int index );

void FillGeneratedImports( game_import_t &gi );

} // namespace mock
