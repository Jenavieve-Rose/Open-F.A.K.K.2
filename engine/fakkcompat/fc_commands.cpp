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

// importexercise [error]: calls, through the import table, each import the
// retail game code never calls during play, so suite T4.1 sees every entry
// run. "error" calls gi.Error instead, which drops the server.
void ImportExercise_f( void )
{
    if ( sv.state != SS_GAME ) {
        Com_Printf( "importexercise: needs a running level\n" );
        return;
    }
    const game_import_t *gi = static_cast<const game_import_t *>( FC_GameImports() );
    if ( Cmd_Argc() > 1 && !Q_stricmp( Cmd_Argv( 1 ), "handles" ) ) {
        // audit A4.2: out-of-range, empty and stale handles give empty
        // answers and are counted, without a crash
        const int before = FC_BadHandleCount();
        const int stale  = SV_ModelIndex( "models/weapon_axe.tik" );
        const int handles[] = { -1, 0, MAX_MODELS, MAX_MODELS + 100, 0x7fffffff, MAX_MODELS - 1 };
        int       answers   = 0;
        for ( int h : handles ) {
            vec3_t mins, maxs;
            gi->CalculateBounds( h, 1.0f, mins, maxs );
            answers += gi->NumAnims( h ) + gi->NumSurfaces( h ) + gi->NumTags( h );
            answers += gi->Anim_NameForNum( h, 0 ) != nullptr;
            answers += gi->Tag_NumForName( h, "tag_weapon" ) >= 0;
            answers += int( gi->Anim_Time( h, 0 ) != 0 );
            answers += gi->Alias_GetList( h ) != nullptr;
        }
        // a handle whose configstring now names another model answers for
        // the new one (a stale cache entry is reloaded)
        const int axeAnims = gi->NumAnims( stale );
        SV_SetConfigstring( CS_MODELS + stale, "models/weapon_flashbang.tik" );
        const int nowAnims = gi->NumAnims( stale );
        SV_SetConfigstring( CS_MODELS + stale, "models/weapon_axe.tik" );
        Com_Printf( "importexercise handles answers %d bad %d stale %d -> %d -> %d\n", answers,
                    FC_BadHandleCount() - before, axeAnims, nowAnims, gi->NumAnims( stale ) );
        return;
    }
    if ( Cmd_Argc() > 1 && !Q_stricmp( Cmd_Argv( 1 ), "error" ) ) {
        gi->Error( ERR_DROP, "importexercise: gi.Error %d", 7 );
        return;
    }

    gi->DebugPrintf( "importexercise DebugPrintf %d\n", 1 );
    Com_Printf( "importexercise Milliseconds %d\n", gi->Milliseconds() >= 0 );
    Com_Printf( "importexercise args \"%s\"\n", gi->args() );
    Com_Printf( "importexercise GameDir %s\n", gi->GameDir() );

    const char *probe = "importexercise.txt";
    gi->FS_WriteFile( probe, "abc", 3 );
    fileHandle_t f = gi->FS_FOpenFileAppend( probe );
    gi->FS_Write( "def", 3, f );
    gi->FS_Flush( f );
    gi->FS_FCloseFile( f );
    char        text[ 8 ] = {};
    fileHandle_t r        = 0;
    FS_FOpenFileRead( probe, &r, qfalse, qtrue );
    const int got = r ? gi->FS_Read( text, 6, r ) : 0;
    if ( r ) {
        FS_FCloseFile( r );
    }
    Com_Printf( "importexercise FS_Read %d %s\n", got, text );
    Com_Printf( "importexercise FS_PrepFileWrite %d\n", gi->FS_PrepFileWrite( probe ) != nullptr );
    Com_Printf( "importexercise GetArchiveFileName %s\n", gi->GetArchiveFileName( "x/y", "sav" ) );
    gi->DebugGraph( 1.0f, 0 );

    char userinfo[ MAX_INFO_STRING ];
    gi->getUserinfo( 0, userinfo, sizeof( userinfo ) );
    gi->setUserinfo( 0, userinfo );

    gentity_t  *player = SV_GentityNum( 0 );
    vec3_t      above;
    VectorCopy( player->currentOrigin, above );
    above[ 2 ] += 32;
    Com_Printf( "importexercise pointbrushnum %d\n", gi->pointbrushnum( player->currentOrigin, 0 ) );
    Com_Printf( "importexercise inPVSIgnorePortals %d\n", gi->inPVSIgnorePortals( player->currentOrigin, above ) );
    const int area = CM_LeafArea( CM_PointLeafnum( player->currentOrigin ) );
    Com_Printf( "importexercise AreasConnected %d\n", gi->AreasConnected( area, area ) );
    trace_t tr;
    gi->ClipToEntity( &tr, above, player->mins, player->maxs, player->currentOrigin, 0, CONTENTS_BODY );
    Com_Printf( "importexercise ClipToEntity %.3f %d\n", tr.fraction, tr.entityNum );

    // A brush entity: the world's first inline model on a spare entity.
    for ( int i = 1; i < sv.num_entities; i++ ) {
        gentity_t *ent = SV_GentityNum( i );
        if ( ent->bmodel && ent->s.modelindex > 0 ) {
            const char *name = sv.configstrings[ CS_MODELS + ent->s.modelindex ];
            gi->SetBrushModel( ent, name );
            gi->AdjustAreaPortalState( ent, qfalse );
            Com_Printf( "importexercise SetBrushModel %s\n", name );
            break;
        }
    }

    const int mi = SV_ModelIndex( "models/weapon_axe.tik" );
    vec3_t    mins, maxs;
    gi->Frame_Bounds( mi, 0, 0, 1.0f, mins, maxs );
    Com_Printf( "importexercise model %d skins %d tags %d anim0 %s surface0 flags %d skins %d tag0 %s bounds %.3f %.3f\n",
                mi, gi->NumSkins( mi ), gi->NumTags( mi ), gi->Anim_NameForNum( mi, 0 ), gi->Surface_Flags( mi, 0 ),
                gi->Surface_NumSkins( mi, 0 ), gi->Tag_NameForNum( mi, 0 ), mins[ 2 ], maxs[ 2 ] );
    gi->Alias_Add( mi, "exercise_dialog", "sound/weapons/axe/wimp1.wav", "" );
    Com_Printf( "importexercise Alias_FindDialog %s\n", gi->Alias_FindDialog( mi, "exercise_dialog", 0, 1 ) );
    gi->Alias_AddActorDialog( mi, "exercise_dialog", 1, 2, 0, 0 );
    gi->Alias_Dump( mi );
    gi->Alias_Clear( mi );
    gi->GlobalAlias_Dump();
    gi->GlobalAlias_Clear();
    gi->StopSound( 0, CHAN_AUTO );
    Com_Printf( "importexercise done\n" );
}

// tracebox <x y z> <minx miny minz maxx maxy maxz> <drop> [passent]: a
// developer probe of gi.trace, the way Entity::droptofloor calls it.
void TraceBox_f( void )
{
    if ( Cmd_Argc() < 11 ) {
        Com_Printf( "usage: tracebox x y z minx miny minz maxx maxy maxz drop [passent [dx dy [contentmask]]]\n" );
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
    if ( Cmd_Argc() > 13 ) {   // a horizontal move as well
        end[ 0 ] += float( atof( Cmd_Argv( 12 ) ) );
        end[ 1 ] += float( atof( Cmd_Argv( 13 ) ) );
    }
    const int mask = Cmd_Argc() > 14 ? atoi( Cmd_Argv( 14 ) ) : CONTENTS_SOLID;   // MASK_SOLID by default
    trace_t   tr;
    SV_Trace( &tr, start, mins, maxs, end, pass, mask, qfalse );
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
    // the number comes from the console: an entity of the running level only
    // (audit A8.5; SV_GentityNum does no bounds check)
    const int num = atoi( Cmd_Argv( 1 ) );
    if ( !sv.gentities || num < 0 || num >= sv.num_entities ) {
        Com_Printf( "areaents: no entity %d\n", num );
        return;
    }
    gentity_t *ent = SV_GentityNum( num );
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
    Cmd_AddCommand( "importexercise", ImportExercise_f );
    Cmd_AddCommand( "importcalls", FC_PrintImportCalls );
    Cmd_AddCommand( "tracebox", TraceBox_f );
    Cmd_AddCommand( "areaents", AreaEnts_f );
}

qboolean FC_CheckLevelArchive( const char *qpath, char *why, int whySize )
{
    std::string bytes;
    if ( !fc::ReadGameFile( qpath, bytes ) ) {
        Q_strncpyz( why, "cannot read the file", whySize );
        return qfalse;
    }
    fakk::LevelSave level;
    std::string     error;
    if ( !fakk::ParseLevelSave( reinterpret_cast<const uint8_t *>( bytes.data() ), bytes.size(), level, &error ) ) {
        Q_strncpyz( why, error.c_str(), whySize );
        return qfalse;
    }
    if ( level.gameApiVersion != GAME_API_VERSION || level.savegameVersion != 8 ) {
        Com_sprintf( why, whySize, "written by game API %d, savegame version %d (this game: %d, 8)",
                     level.gameApiVersion, level.savegameVersion, GAME_API_VERSION );
        return qfalse;
    }
    return qtrue;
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
