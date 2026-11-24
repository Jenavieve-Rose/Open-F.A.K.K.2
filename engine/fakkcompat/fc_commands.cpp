// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - console commands of the compat layer, and the save-file
// reading the server needs (chunks 4.2 and 4.5).
//
//   tikiquery <model.tik>   the model's counts, bounds and, per animation,
//                           frames, times, total delta and flags: the
//                           engine's answers to the game's TIKI queries,
//                           which suite T4.2 compares with reviewed values
//   tikistats               loaded models and bad handles seen (A4.2)

#include "fc_local.h"

#include "fakk/save.h"

#include <algorithm>

namespace {

void TikiQuery_f( void )
{
    if ( Cmd_Argc() < 2 ) {
        Com_Printf( "usage: tikiquery <model.tik> [...]\n" );
        return;
    }
    if ( sv.state != SS_GAME && sv.state != SS_LOADING ) {
        Com_Printf( "tikiquery: needs a running level (model handles are configstring slots)\n" );
        return;
    }
    for ( int i = 1; i < Cmd_Argc(); i++ ) {
        const int   index = SV_ModelIndex( Cmd_Argv( i ) );
        std::string text  = fc::DescribeModel( index );
        if ( text.empty() ) {
            Com_Printf( "tikiquery: %s is not a TIKI model\n", Cmd_Argv( i ) );
            continue;
        }
        // Com_Printf has a message limit; print line by line
        size_t start = 0;
        while ( start < text.size() ) {
            size_t end = text.find( '\n', start );
            if ( end == std::string::npos ) {
                end = text.size();
            }
            Com_Printf( "tiki %s\n", text.substr( start, end - start ).c_str() );
            start = end + 1;
        }
    }
}

// tikidump [model.tik ...]: tikiquery for models named directly, or for
// every .tik in the search path, without taking configstring slots (T4.2).
void TikiDump_f( void )
{
    std::vector<std::string> names;
    for ( int i = 1; i < Cmd_Argc(); i++ ) {
        names.push_back( Cmd_Argv( i ) );
    }
    if ( names.empty() ) {
        int    count = 0;
        char **list  = FS_ListFilteredFiles( "models", ".tik", nullptr, qtrue, &count, qfalse );
        for ( int i = 0; i < count; i++ ) {
            names.push_back( std::string( "models/" ) + list[ i ] );
        }
        FS_FreeFileList( list );
        std::sort( names.begin(), names.end(), []( const std::string &a, const std::string &b ) {
            return Q_stricmp( a.c_str(), b.c_str() ) < 0;
        } );
    }
    int described = 0;
    for ( const std::string &name : names ) {
        const std::string text = fc::DescribeModelFile( name.c_str() );
        if ( text.empty() ) {
            Com_Printf( "tikidump: %s is not a TIKI model\n", name.c_str() );
            continue;
        }
        size_t start = 0;
        while ( start < text.size() ) {
            size_t end = text.find( '\n', start );
            if ( end == std::string::npos ) {
                end = text.size();
            }
            Com_Printf( "tiki %s\n", text.substr( start, end - start ).c_str() );
            start = end + 1;
        }
        described++;
    }
    Com_Printf( "tikidump %d models\n", described );
}

// tracebox <x y z> <minx miny minz maxx maxy maxz> <drop> [passent]: a
// developer probe of gi.trace, the way Entity::droptofloor calls it.
void TraceBox_f( void )
{
    if ( Cmd_Argc() < 11 ) {
        Com_Printf( "usage: tracebox x y z minx miny minz maxx maxy maxz drop [passent]\n" );
        return;
    }
    vec3_t start, mins, maxs, end;
    for ( int i = 0; i < 3; i++ ) {
        start[ i ] = float( atof( Cmd_Argv( 1 + i ) ) );
        mins[ i ]  = float( atof( Cmd_Argv( 4 + i ) ) );
        maxs[ i ]  = float( atof( Cmd_Argv( 7 + i ) ) );
    }
    VectorCopy( start, end );
    end[ 2 ] -= float( atof( Cmd_Argv( 10 ) ) );
    const int pass = Cmd_Argc() > 11 ? atoi( Cmd_Argv( 11 ) ) : ENTITYNUM_NONE;
    trace_t   tr;
    SV_Trace( &tr, start, mins, maxs, end, pass, CONTENTS_SOLID, qfalse );   // MASK_SOLID
    const char *model = "";
    if ( tr.entityNum >= 0 && tr.entityNum < ENTITYNUM_MAX_NORMAL ) {
        model = sv.configstrings[ CS_MODELS + SV_GentityNum( tr.entityNum )->s.modelindex ];
    }
    Com_Printf( "tracebox fraction %.3f startsolid %d allsolid %d entity %d (%s) end %.2f %.2f %.2f\n", tr.fraction,
                tr.startsolid, tr.allsolid, tr.entityNum, model, tr.endpos[ 0 ], tr.endpos[ 1 ], tr.endpos[ 2 ] );
}

// areaents <entnum>: what gi.AreaEntities returns for an entity's box, the
// query G_TouchTriggers makes (a developer probe).
void AreaEnts_f( void )
{
    if ( Cmd_Argc() < 2 ) {
        Com_Printf( "usage: areaents <entnum>\n" );
        return;
    }
    gentity_t *ent = SV_GentityNum( atoi( Cmd_Argv( 1 ) ) );
    int        list[ MAX_GENTITIES ];
    const int  n = SV_AreaEntities( ent->absmin, ent->absmax, list, MAX_GENTITIES );
    Com_Printf( "areaents %d box %.1f %.1f %.1f %.1f %.1f %.1f:", ent->s.number, ent->absmin[ 0 ], ent->absmin[ 1 ],
                ent->absmin[ 2 ], ent->absmax[ 0 ], ent->absmax[ 1 ], ent->absmax[ 2 ] );
    for ( int i = 0; i < n; i++ ) {
        Com_Printf( " %d", list[ i ] );
    }
    Com_Printf( "\n" );
}

void TikiStats_f( void )
{
    int models = 0;
    for ( int i = 1; i < MAX_MODELS; i++ ) {
        models += fc::IsModel( i ) ? 1 : 0;
    }
    Com_Printf( "tikistats models %d badhandles %d imports %d of %d\n", models, FC_BadHandleCount(),
                FC_NumFilledImports(), FC_NumImports() );
}

} // namespace

extern "C" {

void FC_AddCommands( void )
{
    Cmd_AddCommand( "tikiquery", TikiQuery_f );
    Cmd_AddCommand( "tikistats", TikiStats_f );
    Cmd_AddCommand( "tikidump", TikiDump_f );
    Cmd_AddCommand( "importcalls", FC_PrintImportCalls );
    Cmd_AddCommand( "tracebox", TraceBox_f );
    Cmd_AddCommand( "areaents", AreaEnts_f );
}

// The level time a .sav recorded: its Level object's second field (after
// framenum). -1 if the file is not a level archive.
int FC_SavedLevelTime( const char *qpath )
{
    std::string bytes;
    if ( !fc::ReadGameFile( qpath, bytes ) ) {
        return -1;
    }
    fakk::LevelSave level;
    std::string     error;
    const auto     *data = reinterpret_cast<const uint8_t *>( bytes.data() );
    if ( !fakk::ParseLevelSave( data, bytes.size(), level, &error ) ) {
        Com_Printf( "%s: %s\n", qpath, error.c_str() );
        return -1;
    }
    for ( const fakk::ArchivedObject &obj : level.globals ) {
        if ( obj.className == "Level" && obj.dataSize >= 8 && obj.dataOffset + 8 <= bytes.size() ) {
            int32_t inttime = 0;
            memcpy( &inttime, data + obj.dataOffset + 4, sizeof( inttime ) );
            return inttime >= 0 ? inttime : -1;
        }
    }
    return -1;
}

} // extern "C"
