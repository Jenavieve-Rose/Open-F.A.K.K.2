// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - the mock engine's hand-written imports (chunk 3.7); see
// MockEngine.h. The rest are generated stubs (MockImports.generated.cpp).

// engine/formats and the standard headers before Ritual's (min/max macros).
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <memory>
#include <sstream>

#include "fakk/gamedata.h"

#include "MockEngine.h"
#include "TestSupport.h"

namespace mock {
namespace {

struct OpenFile {
    std::string                name;
    std::vector<unsigned char> data;
    size_t                     pos = 0;
};

struct State {
    std::map<std::string, int>                         calls;
    std::vector<std::string>                           log;
    std::map<std::string, cvar_t *>                    cvars;
    std::vector<std::string>                           args;
    std::string                                        argsLine;
    std::map<std::string, std::vector<unsigned char>>  written;
    std::map<int, OpenFile>                            open;
    int                                                nextHandle = 1;
    std::vector<std::string>                           configstrings = std::vector<std::string>( MAX_CONFIGSTRINGS );
    std::map<int, std::string>                         userinfo;
    std::string                                        fakkDir;
    std::vector<std::string>                           extraRoots;
    std::unique_ptr<fakk::GameData>                    data;
    debugline_t                                       *debugLines    = nullptr;
    int                                                numDebugLines = 0;
    std::string                                        scratch;
};

State &S()
{
    // Never destroyed: the game's own globals (ScriptMaster, the level) call
    // back into the mock from their destructors at exit.
    static State *state = new State;
    return *state;
}

game_import_t gi;

std::string Lower( std::string s )
{
    for ( char &c : s ) {
        if ( c >= 'A' && c <= 'Z' ) {
            c = char( c - 'A' + 'a' );
        }
        if ( c == '\\' ) {
            c = '/';
        }
    }
    return s;
}

PORT_PRINTF( 1, 0 ) std::string Format( const char *fmt, va_list ap )
{
    char buffer[ 8192 ];
    vsnprintf( buffer, sizeof( buffer ), fmt, ap );
    return buffer;
}

void Print( const std::string &text )
{
    S().log.push_back( text );
    if ( std::getenv( "FAKK2_MOCK_VERBOSE" ) ) {
        std::fputs( text.c_str(), stderr );
    }
}

// --- printing and errors ------------------------------------------------

PORT_PRINTF( 1, 2 ) void Mock_Printf( const char *fmt, ... )
{
    Record( "Printf" );
    va_list ap;
    va_start( ap, fmt );
    Print( Format( fmt, ap ) );
    va_end( ap );
}

PORT_PRINTF( 1, 2 ) void Mock_DPrintf( const char *fmt, ... )
{
    Record( "DPrintf" );
    va_list ap;
    va_start( ap, fmt );
    Print( Format( fmt, ap ) );
    va_end( ap );
}

PORT_PRINTF( 1, 2 ) void Mock_DebugPrintf( const char *fmt, ... )
{
    Record( "DebugPrintf" );
    va_list ap;
    va_start( ap, fmt );
    Print( Format( fmt, ap ) );
    va_end( ap );
}

PORT_PRINTF( 2, 3 ) void Mock_Error( int level, const char *fmt, ... )
{
    Record( "Error" );
    va_list ap;
    va_start( ap, fmt );
    GameError error{ level, Format( fmt, ap ) };
    va_end( ap );
    Print( "ERROR: " + error.message + "\n" );
    throw error;
}

PORT_PRINTF( 2, 3 ) void Mock_SendServerCommand( int client, const char *fmt, ... )
{
    Record( "SendServerCommand" );
    va_list ap;
    va_start( ap, fmt );
    Print( "server command " + std::to_string( client ) + ": " + Format( fmt, ap ) );
    va_end( ap );
}

PORT_PRINTF( 2, 3 ) void Mock_centerprintf( gentity_t *, const char *fmt, ... )
{
    Record( "centerprintf" );
    va_list ap;
    va_start( ap, fmt );
    Print( "centre print: " + Format( fmt, ap ) );
    va_end( ap );
}

PORT_PRINTF( 4, 5 ) void Mock_locationprintf( gentity_t *, int, int, const char *fmt, ... )
{
    Record( "locationprintf" );
    va_list ap;
    va_start( ap, fmt );
    Print( "location print: " + Format( fmt, ap ) );
    va_end( ap );
}

// --- time and memory ----------------------------------------------------

int Mock_Milliseconds( void )
{
    using namespace std::chrono;
    static const steady_clock::time_point start = steady_clock::now();
    return int( duration_cast<milliseconds>( steady_clock::now() - start ).count() );
}

void *Mock_Malloc( int size )
{
    Record( "Malloc" );
    return std::calloc( 1, size_t( size > 0 ? size : 1 ) );
}

void Mock_Free( void *block )
{
    Record( "Free" );
    std::free( block );
}

// --- cvars and commands -------------------------------------------------

char *Dup( const char *text )
{
    char *copy = static_cast<char *>( std::malloc( std::strlen( text ) + 1 ) );
    std::strcpy( copy, text );
    return copy;
}

void SetValue( cvar_t *var, const char *value )
{
    std::free( var->string );
    var->string = Dup( value );
    var->value  = float( std::atof( value ) );
    var->integer = std::atoi( value );
    var->modified = qtrue;
    var->modificationCount++;
}

cvar_t *Mock_cvar( const char *name, const char *value, int flags )
{
    Record( "cvar" );
    auto it = S().cvars.find( Lower( name ) );
    if ( it != S().cvars.end() ) {
        it->second->flags |= flags;
        return it->second;
    }
    cvar_t *var      = static_cast<cvar_t *>( std::calloc( 1, sizeof( cvar_t ) ) );
    var->name        = Dup( name );
    var->resetString = Dup( value ? value : "" );
    var->flags       = flags;
    SetValue( var, value ? value : "" );
    S().cvars[ Lower( name ) ] = var;
    return var;
}

void Mock_cvar_set( const char *name, const char *value )
{
    Record( "cvar_set" );
    cvar_t *var = Mock_cvar( name, value, 0 );
    SetValue( var, value );
}

int Mock_argc( void )
{
    Record( "argc" );
    return int( S().args.size() );
}

char *Mock_argv( int n )
{
    Record( "argv" );
    static char empty[ 1 ] = "";
    if ( n < 0 || size_t( n ) >= S().args.size() ) {
        return empty;
    }
    return const_cast<char *>( S().args[ size_t( n ) ].c_str() );
}

const char *Mock_args( void )
{
    Record( "args" );
    return S().argsLine.c_str();
}

void Mock_AddCommand( const char *cmd )
{
    Record( "AddCommand" );
    S().calls[ std::string( "AddCommand:" ) + cmd ]++;
}

void Mock_SendConsoleCommand( const char *text )
{
    Record( "SendConsoleCommand" );
    Print( std::string( "console command: " ) + text );
}

// --- collision ----------------------------------------------------------
// The mock has no world: every trace runs its full length and hits nothing.

void EmptyTrace( trace_t *result, const vec3_t end )
{
    std::memset( result, 0, sizeof( *result ) );
    result->fraction = 1.0f;
    VectorCopy( end, result->endpos );
    result->entityNum = ENTITYNUM_NONE;
}

void Mock_trace( trace_t *result, const vec3_t start, const vec3_t mins, const vec3_t maxs, const vec3_t end,
                 int passEntityNum, int contentmask, qboolean cylinder )
{
    Record( "trace" );
    EmptyTrace( result, end );
}

void Mock_ClipToEntity( trace_t *trace, const vec3_t start, const vec3_t mins, const vec3_t maxs, const vec3_t end,
                        int entityNum, int contentmask )
{
    Record( "ClipToEntity" );
    EmptyTrace( trace, end );
}

byte *Mock_SoundAmplitudes( const char *name, int *number_of_amplitudes )
{
    Record( "SoundAmplitudes" );
    if ( number_of_amplitudes ) {
        *number_of_amplitudes = 0;
    }
    return nullptr;
}

// --- files --------------------------------------------------------------

// A file under `root` whose path matches `key` ignoring case (the example
// maps' names are mixed case; Linux file systems are not case-blind).
bool ReadLooseIgnoringCase( const std::string &root, const std::string &key, std::vector<unsigned char> &out )
{
    std::string dir = root;
    size_t      start = 0;
    while ( start < key.size() ) {
        const size_t      slash = key.find( '/', start );
        const std::string part  = key.substr( start, slash == std::string::npos ? std::string::npos : slash - start );
        std::string       match;
        for ( const std::string &name : fakktest::ListDirectory( dir ) ) {
            if ( Lower( name ) == part ) {
                match = name;
                break;
            }
        }
        if ( match.empty() ) {
            return false;
        }
        dir += "/" + match;
        if ( slash == std::string::npos ) {
            break;
        }
        start = slash + 1;
    }
    std::ifstream in( dir, std::ios::binary );
    if ( !in ) {
        return false;
    }
    out.assign( std::istreambuf_iterator<char>( in ), std::istreambuf_iterator<char>() );
    return true;
}

bool ReadAny( const std::string &qpath, std::vector<unsigned char> &out )
{
    State     &s   = S();
    const auto key = Lower( qpath );
    auto       w   = s.written.find( key );
    if ( w != s.written.end() ) {
        out = w->second;
        return true;
    }
    if ( s.fakkDir.empty() ) {
        return false;
    }
    std::ifstream loose( s.fakkDir + "/" + qpath, std::ios::binary );
    if ( loose ) {
        out.assign( std::istreambuf_iterator<char>( loose ), std::istreambuf_iterator<char>() );
        return true;
    }
    for ( const std::string &root : s.extraRoots ) {
        if ( ReadLooseIgnoringCase( root, key, out ) ) {
            return true;
        }
    }
    const fakk::PakFile  *pak   = nullptr;
    const fakk::PakEntry *entry = s.data ? s.data->find( key, &pak ) : nullptr;
    if ( !entry ) {
        return false;
    }
    std::vector<uint8_t> bytes;
    if ( !pak->read( *entry, bytes, nullptr ) ) {
        return false;
    }
    out.assign( bytes.begin(), bytes.end() );
    return true;
}

int Mock_FS_ReadFile( const char *name, void **buf, qboolean quiet )
{
    Record( "FS_ReadFile" );
    std::vector<unsigned char> data;
    if ( !ReadAny( name, data ) ) {
        if ( buf ) {
            *buf = nullptr;
        }
        return -1;
    }
    if ( buf ) {
        unsigned char *copy = static_cast<unsigned char *>( std::malloc( data.size() + 1 ) );
        std::memcpy( copy, data.data(), data.size() );
        copy[ data.size() ] = 0;
        *buf = copy;
    }
    return int( data.size() );
}

void Mock_FS_FreeFile( void *buf )
{
    Record( "FS_FreeFile" );
    std::free( buf );
}

void Mock_FS_WriteFile( const char *qpath, const void *buffer, int size )
{
    Record( "FS_WriteFile" );
    const unsigned char *bytes = static_cast<const unsigned char *>( buffer );
    S().written[ Lower( qpath ) ].assign( bytes, bytes + ( size > 0 ? size : 0 ) );
}

fileHandle_t Mock_FS_FOpenFileWrite( const char *qpath )
{
    Record( "FS_FOpenFileWrite" );
    const int handle    = S().nextHandle++;
    S().open[ handle ].name = Lower( qpath );
    return handle;
}

fileHandle_t Mock_FS_FOpenFileAppend( const char *qpath )
{
    Record( "FS_FOpenFileAppend" );
    const int handle = S().nextHandle++;
    OpenFile &file   = S().open[ handle ];
    file.name        = Lower( qpath );
    ReadAny( qpath, file.data );
    file.pos = file.data.size();
    return handle;
}

char *Mock_FS_PrepFileWrite( const char *filename )
{
    Record( "FS_PrepFileWrite" );
    S().scratch = filename;
    return const_cast<char *>( S().scratch.c_str() );
}

int Mock_FS_Write( const void *buffer, int len, fileHandle_t f )
{
    Record( "FS_Write" );
    auto it = S().open.find( f );
    if ( it == S().open.end() || len < 0 ) {
        return 0;
    }
    OpenFile &file = it->second;
    if ( file.pos + size_t( len ) > file.data.size() ) {
        file.data.resize( file.pos + size_t( len ) );
    }
    std::memcpy( file.data.data() + file.pos, buffer, size_t( len ) );
    file.pos += size_t( len );
    return len;
}

int Mock_FS_Read( void *buffer, int len, fileHandle_t f )
{
    Record( "FS_Read" );
    auto it = S().open.find( f );
    if ( it == S().open.end() || len < 0 ) {
        return 0;
    }
    OpenFile    &file = it->second;
    const size_t left = file.pos < file.data.size() ? file.data.size() - file.pos : 0;
    const size_t n    = size_t( len ) < left ? size_t( len ) : left;
    std::memcpy( buffer, file.data.data() + file.pos, n );
    file.pos += n;
    return int( n );
}

void Mock_FS_FCloseFile( fileHandle_t f )
{
    Record( "FS_FCloseFile" );
    auto it = S().open.find( f );
    if ( it != S().open.end() ) {
        S().written[ it->second.name ] = it->second.data;
        S().open.erase( it );
    }
}

int Mock_FS_FTell( fileHandle_t f )
{
    Record( "FS_FTell" );
    auto it = S().open.find( f );
    return it == S().open.end() ? 0 : int( it->second.pos );
}

int Mock_FS_FSeek( fileHandle_t f, long offset, int origin )
{
    Record( "FS_FSeek" );
    auto it = S().open.find( f );
    if ( it == S().open.end() ) {
        return -1;
    }
    OpenFile &file = it->second;
    long      base = origin == FS_SEEK_SET ? 0 : origin == FS_SEEK_END ? long( file.data.size() ) : long( file.pos );
    file.pos       = size_t( base + offset < 0 ? 0 : base + offset );
    return 0;
}

void Mock_FS_Flush( fileHandle_t f )
{
    Record( "FS_Flush" );
    auto it = S().open.find( f );
    if ( it != S().open.end() ) {
        S().written[ it->second.name ] = it->second.data;
    }
}

const char *Mock_GetArchiveFileName( const char *filename, const char *extension )
{
    Record( "GetArchiveFileName" );
    S().scratch = std::string( "save/" ) + filename + "." + extension;
    return S().scratch.c_str();
}

const char *Mock_GameDir( void )
{
    Record( "GameDir" );
    return "fakk";
}

// --- configstrings, userinfo, indexes -----------------------------------

void Mock_setConfigstring( int index, const char *val )
{
    Record( "setConfigstring" );
    if ( index >= 0 && index < MAX_CONFIGSTRINGS ) {
        S().configstrings[ size_t( index ) ] = val ? val : "";
    }
}

char *Mock_getConfigstring( int index )
{
    Record( "getConfigstring" );
    static char empty[ 1 ] = "";
    if ( index < 0 || index >= MAX_CONFIGSTRINGS ) {
        return empty;
    }
    return const_cast<char *>( S().configstrings[ size_t( index ) ].c_str() );
}

void Mock_setUserinfo( int index, const char *val )
{
    Record( "setUserinfo" );
    S().userinfo[ index ] = val ? val : "";
}

void Mock_getUserinfo( int index, char *buffer, int bufferSize )
{
    Record( "getUserinfo" );
    Q_strncpyz( buffer, S().userinfo[ index ].c_str(), bufferSize );
}

// The engine's index registries: the name's slot in a configstring range,
// added on first use. Index 0 means none.
int Index( int start, int max, const char *name )
{
    if ( !name || !name[ 0 ] ) {
        return 0;
    }
    for ( int i = 1; i < max; i++ ) {
        std::string &slot = S().configstrings[ size_t( start + i ) ];
        if ( slot.empty() ) {
            slot = name;
            return i;
        }
        if ( Port_stricmp( slot.c_str(), name ) == 0 ) {
            return i;
        }
    }
    throw GameError{ ERR_DROP, std::string( "mock: out of index slots for " ) + name };
}

int Mock_modelindex( const char *name )
{
    Record( "modelindex" );
    return Index( CS_MODELS, MAX_MODELS, name );
}

int Mock_soundindex( const char *name )
{
    Record( "soundindex" );
    return Index( CS_SOUNDS, MAX_SOUNDS, name );
}

int Mock_imageindex( const char *name )
{
    Record( "imageindex" );
    return Index( CS_IMAGES, MAX_IMAGES, name );
}

int Mock_itemindex( const char *name )
{
    Record( "itemindex" );
    return Index( CS_ITEMS, MAX_ITEMS, name );
}

qboolean Mock_IsModel( int index )
{
    Record( "IsModel" );
    return index > 0 && index < MAX_MODELS && !S().configstrings[ size_t( CS_MODELS + index ) ].empty();
}

const char *Mock_NameForNum( int index )
{
    Record( "NameForNum" );
    if ( index <= 0 || index >= MAX_MODELS ) {
        return nullptr;
    }
    return S().configstrings[ size_t( CS_MODELS + index ) ].c_str();
}

void Mock_LocateGameData( gentity_t *, int, int, playerState_t *, int )
{
    Record( "LocateGameData" );
}

} // namespace

// --- public ---------------------------------------------------------------

void Record( const char *name )
{
    S().calls[ name ]++;
}

int Calls( const std::string &name )
{
    auto it = S().calls.find( name );
    return it == S().calls.end() ? 0 : it->second;
}

const std::vector<std::string> &Log()
{
    return S().log;
}

void Reset()
{
    State &s = S();
    for ( auto &entry : s.cvars ) {
        std::free( entry.second->name );
        std::free( entry.second->string );
        std::free( entry.second->resetString );
        std::free( entry.second );
    }
    s.cvars.clear();
    s.calls.clear();
    s.log.clear();
    s.args.clear();
    s.argsLine.clear();
    s.written.clear();
    s.open.clear();
    s.configstrings.assign( MAX_CONFIGSTRINGS, std::string() );
    s.userinfo.clear();
    s.extraRoots.clear();
    s.debugLines    = nullptr;
    s.numDebugLines = 0;
}

void AddLooseRoot( const std::string &dir )
{
    S().extraRoots.push_back( dir );
}

void NewMap()
{
    // SV_SpawnServer clears every configstring before the game spawns a map.
    S().configstrings.assign( MAX_CONFIGSTRINGS, std::string() );
}

bool UseGameData( const std::string &fakkDir, std::string *error )
{
    auto data = std::make_unique<fakk::GameData>();
    if ( !fakk::OpenGameData( fakkDir, *data, error ) ) {
        return false;
    }
    S().fakkDir = fakkDir;
    S().data    = std::move( data );
    return true;
}

void SetCommand( const std::string &line )
{
    S().args.clear();
    std::istringstream words( line );
    for ( std::string word; words >> word; ) {
        S().args.push_back( word );
    }
    const size_t space = line.find( ' ' );
    S().argsLine       = space == std::string::npos ? "" : line.substr( space + 1 );
}

bool WrittenFile( const std::string &qpath, std::vector<unsigned char> *out )
{
    auto it = S().written.find( Lower( qpath ) );
    if ( it == S().written.end() ) {
        return false;
    }
    *out = it->second;
    return true;
}

std::vector<std::string> Written()
{
    std::vector<std::string> names;
    for ( const auto &entry : S().written ) {
        names.push_back( entry.first );
    }
    return names;
}

void PutFile( const std::string &qpath, const std::vector<unsigned char> &data )
{
    S().written[ Lower( qpath ) ] = data;
}

const char *Configstring( int index )
{
    return S().configstrings[ size_t( index ) ].c_str();
}

game_import_t *Imports()
{
    std::memset( &gi, 0, sizeof( gi ) );
    FillGeneratedImports( gi );

    gi.Printf             = Mock_Printf;
    gi.trace              = Mock_trace;
    gi.ClipToEntity       = Mock_ClipToEntity;
    gi.SoundAmplitudes    = Mock_SoundAmplitudes;
    gi.DPrintf            = Mock_DPrintf;
    gi.DebugPrintf        = Mock_DebugPrintf;
    gi.Error              = Mock_Error;
    gi.Milliseconds       = Mock_Milliseconds;
    gi.Malloc             = Mock_Malloc;
    gi.Free               = Mock_Free;
    gi.cvar               = Mock_cvar;
    gi.cvar_set           = Mock_cvar_set;
    gi.argc               = Mock_argc;
    gi.argv               = Mock_argv;
    gi.args               = Mock_args;
    gi.AddCommand         = Mock_AddCommand;
    gi.FS_ReadFile        = Mock_FS_ReadFile;
    gi.FS_FreeFile        = Mock_FS_FreeFile;
    gi.FS_WriteFile       = Mock_FS_WriteFile;
    gi.FS_FOpenFileWrite  = Mock_FS_FOpenFileWrite;
    gi.FS_FOpenFileAppend = Mock_FS_FOpenFileAppend;
    gi.FS_PrepFileWrite   = Mock_FS_PrepFileWrite;
    gi.FS_Write           = Mock_FS_Write;
    gi.FS_Read            = Mock_FS_Read;
    gi.FS_FCloseFile      = Mock_FS_FCloseFile;
    gi.FS_FTell           = Mock_FS_FTell;
    gi.FS_FSeek           = Mock_FS_FSeek;
    gi.FS_Flush           = Mock_FS_Flush;
    gi.GetArchiveFileName = Mock_GetArchiveFileName;
    gi.SendConsoleCommand = Mock_SendConsoleCommand;
    gi.SendServerCommand  = Mock_SendServerCommand;
    gi.setConfigstring    = Mock_setConfigstring;
    gi.getConfigstring    = Mock_getConfigstring;
    gi.setUserinfo        = Mock_setUserinfo;
    gi.getUserinfo        = Mock_getUserinfo;
    gi.modelindex         = Mock_modelindex;
    gi.soundindex         = Mock_soundindex;
    gi.imageindex         = Mock_imageindex;
    gi.itemindex          = Mock_itemindex;
    gi.IsModel            = Mock_IsModel;
    gi.NameForNum         = Mock_NameForNum;
    gi.GameDir            = Mock_GameDir;
    gi.centerprintf       = Mock_centerprintf;
    gi.locationprintf     = Mock_locationprintf;
    gi.LocateGameData     = Mock_LocateGameData;
    gi.DebugLines         = &S().debugLines;
    gi.numDebugLines      = &S().numDebugLines;
    return &gi;
}

} // namespace mock
