// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - TIKI models for the server, by integer handle (chunk 4.2).
//
// FAKK2's game module names a model by its CS_MODELS configstring index. The
// first query on an index parses the .tik file named there (engine/formats),
// then loads its skeleton (.skb) and one animation file per animation alias
// (.ska), or for a vertex-animated model one .tan per alias. Every answer comes
// from those files:
//
//   surfaces       the mesh surfaces (.skb, or the first .tan), with the
//                  flags and skins the .tik "surface" lines give them
//   tags           the skeleton's bones, or the .tan tags
//   frames, times  the animation file's frame count, frame time, total time
//   deltas         per-frame and total movement, times the .tik scale
//   bounds         per-frame bounds; a model's bounds enclose every frame of
//                  every animation (openmohaa's TIKI_CalculateBounds)
//   commands       the .tik server commands; "first" is frame 0, "last" and
//                  "end" the last frame, "every" every frame
//   tags in a pose the phase 2 evaluator (legs, torso, cross-blends) with the
//                  entity's bone controllers applied to their bones
//
// Handles are checked on every call: an index outside 1..MAX_MODELS-1, or one
// whose configstring is empty, is counted and answered as "no model" (A4.2).

#include <algorithm>

#include "fc_local.h"

#include "fakk/audio.h"
#include "fakk/skeletal.h"
#include "fakk/tan.h"
#include "fakk/tiki.h"

#include <cmath>
#include <map>
#include <memory>

namespace fc {
namespace {

struct Anim {
    std::unique_ptr<fakk::SkaAnim> ska;
    std::unique_ptr<fakk::TanModel> tan;
    // Server commands with special frames resolved: frame >= 0 or one of
    // TIKI_FRAME_CMD_ENTRY / EXIT / EVERY_FRAME.
    std::vector<fakk::TikiCommand> commands;
};

struct Model {
    std::string        name;   // the configstring it was loaded from
    bool               tiki = false;
    fakk::TikiModel    def;
    bool               skeletal = false;
    fakk::SkbModel     skb;
    std::vector<Anim>  anims;
    std::vector<fakk::TikiCommand> init;
    std::vector<std::string> surfaces;
    std::vector<int32_t>     surfaceFlags;
    std::vector<int32_t>     surfaceSkins;
    std::vector<std::string> tags;
    float              mins[3] = {0, 0, 0};
    float              maxs[3] = {0, 0, 0};
};

// A configstring slot's model and the level's alias list for it. The loaded
// data is shared and outlives the level (g_loaded), as the original engine's
// TIKI cache did; alias lists belong to the level and its saves.
struct Handle {
    std::shared_ptr<Model> model;
    AliasList_t           *aliases = nullptr;
};

std::map<int, Handle>                         g_models;
std::map<std::string, std::shared_ptr<Model>> g_loaded;   // by lower-case name
int                                   g_badHandles = 0;

std::string Lower( std::string s )
{
    for ( char &c : s ) {
        if ( c >= 'A' && c <= 'Z' ) {
            c = char( c - 'A' + 'a' );
        } else if ( c == '\\' ) {
            c = '/';
        }
    }
    return s;
}

bool EndsWith( const std::string &s, const char *suffix )
{
    const size_t n = strlen( suffix );
    return s.size() >= n && s.compare( s.size() - n, n, suffix ) == 0;
}

const char *ConfigName( int index )
{
    if ( index <= 0 || index >= MAX_MODELS ) {
        return nullptr;
    }
    const char *name = SV_GetConfigstring( CS_MODELS + index );
    return ( name && name[ 0 ] ) ? name : nullptr;
}

void AddBounds( Model &m, const float b[ 2 ][ 3 ], bool &first )
{
    for ( int i = 0; i < 3; i++ ) {
        if ( first || b[ 0 ][ i ] < m.mins[ i ] ) {
            m.mins[ i ] = b[ 0 ][ i ];
        }
        if ( first || b[ 1 ][ i ] > m.maxs[ i ] ) {
            m.maxs[ i ] = b[ 1 ][ i ];
        }
    }
    first = false;
}

// The .tik server commands of one animation, with "first", "last", "end"
// resolved against its frame count (openmohaa's TIKI_FixFrameNum).
std::vector<fakk::TikiCommand> ResolveCommands( const std::vector<fakk::TikiCommand> &list, int numFrames,
                                                const std::string &model, const std::string &alias )
{
    std::vector<fakk::TikiCommand> out;
    for ( fakk::TikiCommand cmd : list ) {
        if ( cmd.frame == fakk::kTikiFrameLast || cmd.frame == fakk::kTikiFrameEnd ) {
            cmd.frame = numFrames > 0 ? numFrames - 1 : 0;
        } else if ( cmd.frame >= numFrames && numFrames > 0 ) {
            Com_DPrintf( "TIKI: frame %d of %s in %s is past its %d frames\n", cmd.frame, alias.c_str(),
                         model.c_str(), numFrames );
            cmd.frame = 0;
        }
        out.push_back( cmd );
    }
    return out;
}

void Load( Model &m )
{
    const std::string name = Lower( m.name );
    if ( !EndsWith( name, ".tik" ) ) {
        return;   // a brush model ("*3"), sprite or other non-TIKI model
    }

    auto reader = []( const std::string &path, std::string &text ) { return ReadGameFile( path, text ); };
    std::string error;
    if ( !fakk::ParseTiki( name, reader, m.def, &error ) ) {
        Com_DPrintf( "TIKI: %s: %s\n", name.c_str(), error.c_str() );
        return;
    }
    m.tiki = true;

    std::string bytes;
    if ( !m.def.skelModel.empty() ) {
        if ( ReadGameFile( m.def.skelModel, bytes ) &&
             fakk::LoadSkb( reinterpret_cast<const uint8_t *>( bytes.data() ), bytes.size(), m.skb, &error ) ) {
            m.skeletal = true;
            for ( const fakk::SkelSurface &s : m.skb.surfaces ) {
                m.surfaces.push_back( s.name );
            }
            for ( const fakk::SkelBone &b : m.skb.bones ) {
                m.tags.push_back( b.name );
            }
        } else {
            Com_DPrintf( "TIKI: %s: skeleton %s: %s\n", name.c_str(), m.def.skelModel.c_str(), error.c_str() );
        }
    }

    // Retail numbers animations in alias order, not file order: the .cik
    // caches Ritual's tools compiled list them sorted, and saves and
    // entityState_t carry those numbers (a holstered weapon_flashbang saved
    // in anim 1, "idle", would otherwise replay "fire" and its shoot command).
    std::stable_sort( m.def.anims.begin(), m.def.anims.end(), []( const fakk::TikiAnim &a, const fakk::TikiAnim &b ) {
        return Q_stricmp( a.alias.c_str(), b.alias.c_str() ) < 0;
    } );

    bool firstBounds = true;
    m.anims.resize( m.def.anims.size() );
    for ( size_t i = 0; i < m.def.anims.size(); i++ ) {
        const fakk::TikiAnim &def  = m.def.anims[ i ];
        Anim                 &anim = m.anims[ i ];
        int                   numFrames = 0;
        if ( ReadGameFile( def.file, bytes ) ) {
            const auto *data = reinterpret_cast<const uint8_t *>( bytes.data() );
            if ( m.skeletal ) {
                auto ska = std::make_unique<fakk::SkaAnim>();
                if ( fakk::LoadSka( data, bytes.size(), *ska, &error ) && !ska->frames.empty() ) {
                    for ( const fakk::SkaFrame &f : ska->frames ) {
                        AddBounds( m, f.bounds, firstBounds );
                    }
                    numFrames = int( ska->frames.size() );
                    anim.ska  = std::move( ska );
                }
            } else {
                auto tan = std::make_unique<fakk::TanModel>();
                if ( fakk::LoadTan( data, bytes.size(), *tan, &error ) && !tan->frames.empty() ) {
                    for ( const fakk::TanFrame &f : tan->frames ) {
                        AddBounds( m, f.bounds, firstBounds );
                    }
                    if ( m.surfaces.empty() && m.tags.empty() ) {
                        for ( const fakk::TanSurface &s : tan->surfaces ) {
                            m.surfaces.push_back( s.name );
                        }
                        for ( const fakk::TanTag &t : tan->tags ) {
                            m.tags.push_back( t.name );
                        }
                    }
                    numFrames = int( tan->frames.size() );
                    anim.tan  = std::move( tan );
                }
            }
        }
        if ( !numFrames ) {
            Com_DPrintf( "TIKI: %s: animation %s (%s) did not load\n", name.c_str(), def.alias.c_str(),
                         def.file.c_str() );
        }
        anim.commands = ResolveCommands( def.server, numFrames ? numFrames : 1, name, def.alias );
    }

    // Retail leaves out an animation whose file does not load, so the ones
    // after it move down a number: gruff.tik's cache has no sit_gesture1,
    // whose .ska is missing from the retail data.
    for ( size_t i = m.anims.size(); i-- > 0; ) {
        if ( !m.anims[ i ].ska && !m.anims[ i ].tan ) {
            m.anims.erase( m.anims.begin() + std::ptrdiff_t( i ) );
            m.def.anims.erase( m.def.anims.begin() + std::ptrdiff_t( i ) );
        }
    }

    // openmohaa's sanity limit on absurd bounds
    const float size = std::sqrt( ( m.maxs[ 0 ] - m.mins[ 0 ] ) * ( m.maxs[ 0 ] - m.mins[ 0 ] ) +
                                  ( m.maxs[ 1 ] - m.mins[ 1 ] ) * ( m.maxs[ 1 ] - m.mins[ 1 ] ) +
                                  ( m.maxs[ 2 ] - m.mins[ 2 ] ) * ( m.maxs[ 2 ] - m.mins[ 2 ] ) );
    if ( firstBounds || size > 100000.0f ) {
        for ( int i = 0; i < 3; i++ ) {
            m.mins[ i ] = -4;
            m.maxs[ i ] = 4;
        }
    } else {
        // The .tik "origin" moves the model, so its box: the .cik caches
        // hold the frames' union plus the origin, unscaled (obj_bowl.tik's
        // "origin 0 0 .5" lifts its box half a unit).
        for ( int i = 0; i < 3; i++ ) {
            m.mins[ i ] += m.def.origin[ i ];
            m.maxs[ i ] += m.def.origin[ i ];
        }
    }

    // Surface flags and skin counts from the .tik "surface" lines: a line
    // names one surface, or "all"; later lines change earlier ones.
    m.surfaceFlags.assign( m.surfaces.size(), 0 );
    m.surfaceSkins.assign( m.surfaces.size(), 0 );
    for ( const fakk::TikiSurface &s : m.def.surfaces ) {
        for ( size_t i = 0; i < m.surfaces.size(); i++ ) {
            if ( Q_stricmp( s.name.c_str(), "all" ) && Q_stricmp( s.name.c_str(), m.surfaces[ i ].c_str() ) ) {
                continue;
            }
            m.surfaceFlags[ i ] = ( m.surfaceFlags[ i ] | s.setFlags ) & ~s.clearFlags;
            if ( !s.shaders.empty() ) {
                m.surfaceSkins[ i ] = int32_t( s.shaders.size() );
            }
        }
    }

    m.init = m.def.initServer;
}

// A handle past the configstring table that only DescribeModelFile uses, so a
// dump can describe any model without taking a slot.
constexpr int          kProbeIndex = MAX_MODELS;
std::unique_ptr<Model> g_probe;

// The model behind a handle, loading it on first use; nullptr (and a count)
// for a bad handle.
Model *Get( int index, bool countBad = true )
{
    if ( index == kProbeIndex && g_probe ) {
        return g_probe.get();
    }
    const char *name = ConfigName( index );
    if ( !name ) {
        if ( countBad ) {
            g_badHandles++;
        }
        return nullptr;
    }
    auto it = g_models.find( index );
    if ( it != g_models.end() && Q_stricmp( it->second.model->name.c_str(), name ) ) {
        if ( it->second.aliases ) {
            Alias_ListDelete( it->second.aliases );
        }
        g_models.erase( it );
        it = g_models.end();
    }
    if ( it == g_models.end() ) {
        std::shared_ptr<Model> &cached = g_loaded[ Lower( name ) ];
        if ( !cached ) {
            cached       = std::make_shared<Model>();
            cached->name = name;
            Load( *cached );
        }
        Handle handle;
        handle.model = cached;
        it           = g_models.emplace( index, handle ).first;
    }
    return it->second.model.get();
}

Model *GetTiki( int index )
{
    Model *m = Get( index );
    return ( m && m->tiki ) ? m : nullptr;
}

const Anim *GetAnim( int modelindex, int animnum, Model **model = nullptr )
{
    Model *m = GetTiki( modelindex );
    if ( model ) {
        *model = m;
    }
    if ( !m || animnum < 0 || size_t( animnum ) >= m->anims.size() ) {
        return nullptr;
    }
    return &m->anims[ size_t( animnum ) ];
}

int FrameCount( const Anim &a )
{
    if ( a.ska ) {
        return int( a.ska->frames.size() );
    }
    if ( a.tan ) {
        return int( a.tan->frames.size() );
    }
    return 1;   // an animation whose file is missing behaves as one still frame
}

// The arguments point into the loaded model, which lives until the map
// changes, as the original engine's pointed into its TIKI cache.
qboolean FillCommands( const std::vector<fakk::TikiCommand> &list, int frame, bool all, tiki_cmd_t *out )
{
    out->num_cmds = 0;
    for ( const fakk::TikiCommand &cmd : list ) {
        if ( !all && cmd.frame != frame && !( frame >= 0 && cmd.frame == fakk::kTikiFrameEvery ) ) {
            continue;
        }
        if ( cmd.args.empty() || out->num_cmds >= TIKI_CMD_MAX_CMDS ) {
            continue;
        }
        tiki_singlecmd_t &single = out->cmds[ out->num_cmds++ ];
        single.num_args          = 0;
        for ( const std::string &arg : cmd.args ) {
            if ( single.num_args >= TIKI_CMD_MAX_ARGS ) {
                break;
            }
            single.args[ single.num_args++ ] = const_cast<char *>( arg.c_str() );
        }
    }
    return out->num_cmds > 0;
}

float ModelScale( const Model &m )
{
    return m.def.scale;
}

void QuatMultiply( const float a[ 4 ], const float b[ 4 ], float out[ 4 ] )
{
    // Hamilton product a * b, quaternions as x, y, z, w
    out[ 0 ] = a[ 3 ] * b[ 0 ] + a[ 0 ] * b[ 3 ] + a[ 1 ] * b[ 2 ] - a[ 2 ] * b[ 1 ];
    out[ 1 ] = a[ 3 ] * b[ 1 ] - a[ 0 ] * b[ 2 ] + a[ 1 ] * b[ 3 ] + a[ 2 ] * b[ 0 ];
    out[ 2 ] = a[ 3 ] * b[ 2 ] + a[ 0 ] * b[ 1 ] - a[ 1 ] * b[ 0 ] + a[ 2 ] * b[ 3 ];
    out[ 3 ] = a[ 3 ] * b[ 3 ] - a[ 0 ] * b[ 0 ] - a[ 1 ] * b[ 1 ] - a[ 2 ] * b[ 2 ];
}

orientation_t Identity()
{
    orientation_t o;
    Com_Memset( &o, 0, sizeof( o ) );
    o.axis[ 0 ][ 0 ] = o.axis[ 1 ][ 1 ] = o.axis[ 2 ][ 2 ] = 1;
    return o;
}

// One channel of a pose: an animation at a frame, cross-blending out of
// another. The time is the frame's start, so the frame's own key is sampled.
fakk::AnimChannel Channel( const Model &m, int anim, int frame, int fromAnim, int fromFrame, float lerp )
{
    fakk::AnimChannel ch;
    auto sample = [ & ]( int a, int f, fakk::AnimSample &out ) {
        if ( a < 0 || size_t( a ) >= m.anims.size() || !m.anims[ size_t( a ) ].ska ) {
            return false;
        }
        const fakk::SkaAnim *ska = m.anims[ size_t( a ) ].ska.get();
        const int            n   = int( ska->frames.size() );
        f                        = f < 0 ? 0 : ( f >= n ? n - 1 : f );
        out.anim                 = ska;
        out.time                 = float( f ) * ska->frameTime;
        out.loop                 = false;
        return true;
    };
    sample( anim, frame, ch.to );
    if ( lerp < 1.0f && sample( fromAnim, fromFrame, ch.from ) ) {
        ch.blend = lerp < 0 ? 0 : lerp;
    } else {
        ch.from  = fakk::AnimSample();
        ch.blend = 1;
    }
    return ch;
}

orientation_t SkeletalTag( const Model &m, int tag, float scale, const int *boneTag, const vec4_t *boneQuat,
                           const fakk::PoseInput &input )
{
    orientation_t o = Identity();
    if ( !input.legs.to.anim ) {
        return o;
    }
    std::vector<fakk::BonePose> local;
    std::string                 error;
    if ( !fakk::EvaluateLocalPose( m.skb, input, local, &error ) ) {
        Com_DPrintf( "TIKI: %s: %s\n", m.name.c_str(), error.c_str() );
        return o;
    }
    // Bone controllers turn a bone in its own frame, after the animation.
    if ( boneTag && boneQuat ) {
        for ( int c = 0; c < NUM_BONE_CONTROLLERS; c++ ) {
            const int bone = boneTag[ c ];
            if ( bone < 0 || size_t( bone ) >= local.size() ) {
                continue;
            }
            float q[ 4 ];
            QuatMultiply( local[ size_t( bone ) ].quat, boneQuat[ c ], q );
            const float len = std::sqrt( q[ 0 ] * q[ 0 ] + q[ 1 ] * q[ 1 ] + q[ 2 ] * q[ 2 ] + q[ 3 ] * q[ 3 ] );
            if ( len > 0 ) {
                for ( int k = 0; k < 4; k++ ) {
                    local[ size_t( bone ) ].quat[ k ] = q[ k ] / len;
                }
            }
        }
    }
    std::vector<fakk::BoneTransform> pose;
    fakk::ComposePose( m.skb, local, pose );
    if ( tag < 0 || size_t( tag ) >= pose.size() ) {
        return o;
    }
    const float s = scale * ModelScale( m );
    for ( int i = 0; i < 3; i++ ) {
        o.origin[ i ] = pose[ size_t( tag ) ].origin[ i ] * s;
        for ( int j = 0; j < 3; j++ ) {
            o.axis[ i ][ j ] = pose[ size_t( tag ) ].axis[ i ][ j ];
        }
    }
    return o;
}

orientation_t TanTag( const Model &m, int anim, int frame, int tag, float scale )
{
    orientation_t o = Identity();
    if ( anim < 0 || size_t( anim ) >= m.anims.size() || !m.anims[ size_t( anim ) ].tan ) {
        return o;
    }
    const fakk::TanModel &tan = *m.anims[ size_t( anim ) ].tan;
    if ( tag < 0 || size_t( tag ) >= tan.tags.size() || tan.tags[ size_t( tag ) ].frames.empty() ) {
        return o;
    }
    const auto &frames = tan.tags[ size_t( tag ) ].frames;
    const int   n      = int( frames.size() );
    frame              = frame < 0 ? 0 : ( frame >= n ? n - 1 : frame );
    const fakk::TanTagFrame &f = frames[ size_t( frame ) ];
    const float              s = scale * ModelScale( m );
    for ( int i = 0; i < 3; i++ ) {
        o.origin[ i ] = f.origin[ i ] * s;
        for ( int j = 0; j < 3; j++ ) {
            o.axis[ i ][ j ] = f.axis[ i ][ j ];
        }
    }
    return o;
}

AliasList_t *Aliases( int modelindex, bool create )
{
    Model *m = Get( modelindex );
    if ( !m || modelindex == kProbeIndex ) {
        return nullptr;
    }
    Handle &h = g_models[ modelindex ];
    if ( !h.aliases && create ) {
        h.aliases = AliasList_New( m->name.c_str() );
    }
    return h.aliases;
}

// Sound lengths, by name: decoded once.
std::map<std::string, float> g_soundLengths;
std::map<std::string, std::vector<byte>> g_amplitudes;

std::string WithExtension( const std::string &path, const char *ext )
{
    const size_t dot   = path.find_last_of( '.' );
    const size_t slash = path.find_last_of( '/' );
    if ( dot == std::string::npos || ( slash != std::string::npos && dot < slash ) ) {
        return path + ext;
    }
    return path.substr( 0, dot ) + ext;
}

} // namespace

bool ReadGameFile( const std::string &path, std::string &out )
{
    void *buffer = nullptr;
    long  length = FS_ReadFile( path.c_str(), &buffer );
    if ( length < 0 || !buffer ) {
        return false;
    }
    out.assign( static_cast<const char *>( buffer ), size_t( length ) );
    FS_FreeFile( buffer );
    return true;
}

// A TIKI model: brush models ("*3") and sprites are not models here. The game
// relies on it: Entity::Shader refuses TIKI models, so scripts that set brush
// entities' shaders error if a brush counts as a model, and Entity::setModel
// runs init commands and sizes from the TIKI only for models.
qboolean IsModel( int index )
{
    return GetTiki( index ) ? qtrue : qfalse;
}

const char *NameForNum( int modelindex )
{
    return ConfigName( modelindex );
}

int NumAnims( int modelindex )
{
    Model *m = GetTiki( modelindex );
    return m ? int( m->anims.size() ) : 0;
}

int NumSkins( int modelindex )
{
    Model *m = GetTiki( modelindex );
    if ( !m ) {
        return 0;
    }
    int skins = 0;
    for ( int n : m->surfaceSkins ) {
        skins = n > skins ? n : skins;
    }
    return skins;
}

int NumSurfaces( int modelindex )
{
    Model *m = GetTiki( modelindex );
    return m ? int( m->surfaces.size() ) : 0;
}

int NumTags( int modelindex )
{
    Model *m = GetTiki( modelindex );
    return m ? int( m->tags.size() ) : 0;
}

qboolean InitCommands( int modelindex, tiki_cmd_t *tiki_cmd )
{
    tiki_cmd->num_cmds = 0;
    Model *m           = GetTiki( modelindex );
    return m ? FillCommands( m->init, 0, true, tiki_cmd ) : qfalse;
}

void CalculateBounds( int modelindex, float scale, vec3_t mins, vec3_t maxs )
{
    Model *m = GetTiki( modelindex );
    if ( !m ) {
        VectorClear( mins );
        VectorClear( maxs );
        return;
    }
    const float s = scale * ModelScale( *m );
    for ( int i = 0; i < 3; i++ ) {
        mins[ i ] = m->mins[ i ] * s;
        maxs[ i ] = m->maxs[ i ] * s;
    }
}

const char *Anim_NameForNum( int modelindex, int animnum )
{
    Model *m = GetTiki( modelindex );
    if ( !m || animnum < 0 || size_t( animnum ) >= m->def.anims.size() ) {
        return nullptr;
    }
    return m->def.anims[ size_t( animnum ) ].alias.c_str();
}

int Anim_NumForName( int modelindex, const char *name )
{
    Model *m = GetTiki( modelindex );
    if ( !m || !name ) {
        return -1;
    }
    for ( size_t i = 0; i < m->def.anims.size(); i++ ) {
        if ( !Q_stricmp( m->def.anims[ i ].alias.c_str(), name ) ) {
            return int( i );
        }
    }
    return -1;
}

// Among the aliases that are `name` followed by digits, or `name` itself, one
// at random, weighted by the .tik weights.
int Anim_Random( int modelindex, const char *name )
{
    Model *m = GetTiki( modelindex );
    if ( !m || !name ) {
        return -1;
    }
    const size_t     len = strlen( name );
    std::vector<int> matches;
    float            total = 0;
    for ( size_t i = 0; i < m->def.anims.size(); i++ ) {
        const std::string &alias = m->def.anims[ i ].alias;
        if ( alias.size() < len || Q_stricmpn( alias.c_str(), name, int( len ) ) ) {
            continue;
        }
        bool digits = true;
        for ( size_t k = len; k < alias.size(); k++ ) {
            digits = digits && alias[ k ] >= '0' && alias[ k ] <= '9';
        }
        if ( digits ) {
            matches.push_back( int( i ) );
            total += m->def.anims[ i ].weight;
        }
    }
    if ( matches.empty() ) {
        return -1;
    }
    const float pick = randweight() * total;
    float       sum  = 0;
    for ( int i : matches ) {
        sum += m->def.anims[ size_t( i ) ].weight;
        if ( sum > pick ) {
            return i;
        }
    }
    return matches.back();
}

int Anim_NumFrames( int modelindex, int animnum )
{
    const Anim *a = GetAnim( modelindex, animnum );
    return a ? FrameCount( *a ) : 0;
}

float Anim_Time( int modelindex, int animnum )
{
    const Anim *a = GetAnim( modelindex, animnum );
    if ( !a ) {
        return 0;
    }
    if ( a->ska ) {
        return a->ska->totalTime;
    }
    if ( a->tan ) {
        return a->tan->totalTime;
    }
    return 0;
}

void Anim_Delta( int modelindex, int animnum, vec3_t delta )
{
    Model      *m = nullptr;
    const Anim *a = GetAnim( modelindex, animnum, &m );
    VectorClear( delta );
    if ( !a ) {
        return;
    }
    const float *d = a->ska ? a->ska->totalDelta : ( a->tan ? a->tan->totalDelta : nullptr );
    if ( d ) {
        VectorScale( d, ModelScale( *m ), delta );
    }
}

// The sum of every frame's movement taken positive per axis: an animation
// that steps forward and back has no total delta but does move.
void Anim_AbsoluteDelta( int modelindex, int animnum, vec3_t delta )
{
    Model      *m = nullptr;
    const Anim *a = GetAnim( modelindex, animnum, &m );
    VectorClear( delta );
    if ( !a ) {
        return;
    }
    if ( a->ska ) {
        for ( const fakk::SkaFrame &f : a->ska->frames ) {
            for ( int i = 0; i < 3; i++ ) {
                delta[ i ] += std::fabs( f.delta[ i ] );
            }
        }
    } else if ( a->tan ) {
        for ( const fakk::TanFrame &f : a->tan->frames ) {
            for ( int i = 0; i < 3; i++ ) {
                delta[ i ] += std::fabs( f.delta[ i ] );
            }
        }
    }
    VectorScale( delta, ModelScale( *m ), delta );
}

int Anim_Flags( int modelindex, int animnum )
{
    Model *m = GetTiki( modelindex );
    if ( !m || animnum < 0 || size_t( animnum ) >= m->def.anims.size() ) {
        return 0;
    }
    return m->def.anims[ size_t( animnum ) ].flags;
}

qboolean Anim_HasCommands( int modelindex, int animnum )
{
    const Anim *a = GetAnim( modelindex, animnum );
    return ( a && !a->commands.empty() ) ? qtrue : qfalse;
}

qboolean Frame_Commands( int modelindex, int animnum, int framenum, tiki_cmd_t *tiki_cmd )
{
    tiki_cmd->num_cmds = 0;
    const Anim *a      = GetAnim( modelindex, animnum );
    return a ? FillCommands( a->commands, framenum, false, tiki_cmd ) : qfalse;
}

void Frame_Delta( int modelindex, int animnum, int framenum, vec3_t delta )
{
    Model      *m = nullptr;
    const Anim *a = GetAnim( modelindex, animnum, &m );
    VectorClear( delta );
    if ( !a || framenum < 0 || framenum >= FrameCount( *a ) ) {
        return;
    }
    const float *d = nullptr;
    if ( a->ska ) {
        d = a->ska->frames[ size_t( framenum ) ].delta;
    } else if ( a->tan ) {
        d = a->tan->frames[ size_t( framenum ) ].delta;
    }
    if ( d ) {
        VectorScale( d, ModelScale( *m ), delta );
    }
}

float Frame_Time( int modelindex, int animnum, int framenum )
{
    const Anim *a = GetAnim( modelindex, animnum );
    if ( !a ) {
        return 0;
    }
    if ( a->ska ) {
        return a->ska->frameTime;
    }
    if ( a->tan ) {
        const int n = int( a->tan->frames.size() );
        framenum    = framenum < 0 ? 0 : ( framenum >= n ? n - 1 : framenum );
        return a->tan->frames[ size_t( framenum ) ].frameTime;
    }
    return 0;
}

void Frame_Bounds( int modelindex, int animnum, int framenum, float scale, vec3_t mins, vec3_t maxs )
{
    Model      *m = nullptr;
    const Anim *a = GetAnim( modelindex, animnum, &m );
    if ( !a || ( !a->ska && !a->tan ) ) {
        CalculateBounds( modelindex, scale, mins, maxs );
        return;
    }
    const int n = FrameCount( *a );
    framenum    = framenum < 0 ? 0 : ( framenum >= n ? n - 1 : framenum );
    const float( *b )[ 3 ] =
        a->ska ? a->ska->frames[ size_t( framenum ) ].bounds : a->tan->frames[ size_t( framenum ) ].bounds;
    const float s = scale * ModelScale( *m );
    for ( int i = 0; i < 3; i++ ) {
        mins[ i ] = ( b[ 0 ][ i ] + m->def.origin[ i ] ) * s;
        maxs[ i ] = ( b[ 1 ][ i ] + m->def.origin[ i ] ) * s;
    }
}

int Surface_NameToNum( int modelindex, const char *name )
{
    Model *m = GetTiki( modelindex );
    if ( !m || !name ) {
        return -1;
    }
    for ( size_t i = 0; i < m->surfaces.size(); i++ ) {
        if ( !Q_stricmp( m->surfaces[ i ].c_str(), name ) ) {
            return int( i );
        }
    }
    return -1;
}

const char *Surface_NumToName( int modelindex, int num )
{
    Model *m = GetTiki( modelindex );
    if ( !m || num < 0 || size_t( num ) >= m->surfaces.size() ) {
        return nullptr;
    }
    return m->surfaces[ size_t( num ) ].c_str();
}

int Surface_Flags( int modelindex, int num )
{
    Model *m = GetTiki( modelindex );
    if ( !m || num < 0 || size_t( num ) >= m->surfaceFlags.size() ) {
        return 0;
    }
    return m->surfaceFlags[ size_t( num ) ];
}

int Surface_NumSkins( int modelindex, int num )
{
    Model *m = GetTiki( modelindex );
    if ( !m || num < 0 || size_t( num ) >= m->surfaceSkins.size() ) {
        return 0;
    }
    return m->surfaceSkins[ size_t( num ) ];
}

int Tag_NumForName( int modelindex, const char *name )
{
    Model *m = GetTiki( modelindex );
    if ( !m || !name ) {
        return -1;
    }
    for ( size_t i = 0; i < m->tags.size(); i++ ) {
        if ( !Q_stricmp( m->tags[ i ].c_str(), name ) ) {
            return int( i );
        }
    }
    return -1;
}

const char *Tag_NameForNum( int modelindex, int num )
{
    Model *m = GetTiki( modelindex );
    if ( !m || num < 0 || size_t( num ) >= m->tags.size() ) {
        return nullptr;
    }
    return m->tags[ size_t( num ) ].c_str();
}

orientation_t Tag_Orientation( int modelindex, int anim, int frame, int num, float scale, int *bone_tag,
                               vec4_t *bone_quat )
{
    Model *m = GetTiki( modelindex );
    if ( !m ) {
        return Identity();
    }
    if ( !m->skeletal ) {
        return TanTag( *m, anim, frame, num, scale );
    }
    fakk::PoseInput input;
    input.legs = Channel( *m, anim, frame, -1, 0, 1 );
    return SkeletalTag( *m, num, scale, bone_tag, bone_quat, input );
}

orientation_t Tag_OrientationEx( int modelindex, int anim, int frame, int num, float scale, int *bone_tag,
                                 vec4_t *bone_quat, int crossblend_anim, int crossblend_frame, float crossblend_lerp,
                                 qboolean uselegs, qboolean usetorso, int torso_anim, int torso_frame,
                                 int torso_crossblend_anim, int torso_crossblend_frame, float torso_crossblend_lerp )
{
    Model *m = GetTiki( modelindex );
    if ( !m ) {
        return Identity();
    }
    if ( !m->skeletal ) {
        return TanTag( *m, anim, frame, num, scale );
    }
    fakk::PoseInput input;
    if ( uselegs || !usetorso ) {
        input.legs = Channel( *m, anim, frame, crossblend_anim, crossblend_frame, crossblend_lerp );
    }
    if ( usetorso ) {
        input.torso = Channel( *m, torso_anim, torso_frame, torso_crossblend_anim, torso_crossblend_frame,
                               torso_crossblend_lerp );
        if ( !input.legs.to.anim ) {
            // torso only: it drives every bone
            input.legs  = input.torso;
            input.torso = fakk::AnimChannel();
        }
    }
    return SkeletalTag( *m, num, scale, bone_tag, bone_quat, input );
}

qboolean Alias_Add( int modelindex, const char *alias, const char *name, const char *parameters )
{
    AliasList_t *list = Aliases( modelindex, true );
    return list ? Alias_ListAdd( list, alias, name, parameters ) : qfalse;
}

const char *Alias_FindRandom( int modelindex, const char *alias )
{
    AliasList_t *list = Aliases( modelindex, false );
    return list ? Alias_ListFindRandom( list, alias ) : nullptr;
}

void Alias_Dump( int modelindex )
{
    AliasList_t *list = Aliases( modelindex, false );
    if ( list ) {
        Alias_ListDump( list );
    }
}

void Alias_Clear( int modelindex )
{
    AliasList_t *list = Aliases( modelindex, false );
    if ( list ) {
        Alias_ListClear( list );
    }
}

const char *Alias_FindDialog( int modelindex, const char *alias, int random, int entity_number )
{
    AliasList_t *list = Aliases( modelindex, false );
    return list ? Alias_ListFindDialog( list, alias, random, entity_number ) : nullptr;
}

// The save code walks every index from 0 to MAX_MODELS: an empty slot is
// a normal answer here, not a bad handle.
void *Alias_GetList( int modelindex )
{
    if ( !ConfigName( modelindex ) ) {
        return nullptr;
    }
    auto it = g_models.find( modelindex );
    return it == g_models.end() ? nullptr : it->second.aliases;
}

void Alias_UpdateDialog( int model_index, const char *alias, int number_of_times_played, byte been_played_this_loop,
                         int last_time_played )
{
    AliasList_t *list = Aliases( model_index, false );
    if ( list ) {
        Alias_ListUpdateDialog( list, alias, number_of_times_played, been_played_this_loop, last_time_played );
    }
}

void Alias_AddActorDialog( int model_index, const char *alias, int actor_number, int number_of_times_played,
                           byte been_played_this_loop, int last_time_played )
{
    AliasList_t *list = Aliases( model_index, false );
    if ( list ) {
        Alias_ListAddActorDialog( list, alias, actor_number, number_of_times_played, been_played_this_loop,
                                  last_time_played );
    }
}

// The length of a sound: its .lip file's first value when there is one (the
// lip-sync tool wrote it from the decoded sound), else the decoded length.
float SoundLength( const char *path )
{
    if ( !path || !path[ 0 ] ) {
        return 0;
    }
    const std::string key = Lower( path );
    auto              it  = g_soundLengths.find( key );
    if ( it != g_soundLengths.end() ) {
        return it->second;
    }
    float       seconds = 0;
    std::string bytes, error;
    fakk::LipSync lip;
    if ( ReadGameFile( WithExtension( key, ".lip" ), bytes ) && fakk::ParseLipSync( bytes, lip, &error ) ) {
        seconds = lip.seconds;
    } else if ( ReadGameFile( key, bytes ) ) {
        fakk::Sound sound;
        if ( fakk::DecodeSound( reinterpret_cast<const uint8_t *>( bytes.data() ), bytes.size(), sound, &error ) ) {
            seconds = float( sound.seconds() );
        }
    }
    g_soundLengths[ key ] = seconds;
    return seconds;
}

// A dialog line's mouth levels from its .lip file, one byte each. Retail
// files hold levels up to 651; the game reads bytes, so they are clamped at
// 255 (docs/DEVIATIONS.md).
byte *SoundAmplitudes( const char *name, int *number_of_amplitudes )
{
    *number_of_amplitudes = 0;
    if ( !name || !name[ 0 ] ) {
        return nullptr;
    }
    const std::string key = Lower( name );
    auto              it  = g_amplitudes.find( key );
    if ( it == g_amplitudes.end() ) {
        std::vector<byte> levels;
        std::string       bytes, error;
        fakk::LipSync     lip;
        if ( ReadGameFile( WithExtension( key, ".lip" ), bytes ) && fakk::ParseLipSync( bytes, lip, &error ) ) {
            for ( uint16_t level : lip.levels ) {
                levels.push_back( byte( level > 255 ? 255 : level ) );
            }
        }
        it = g_amplitudes.emplace( key, std::move( levels ) ).first;
    }
    *number_of_amplitudes = int( it->second.size() );
    return it->second.empty() ? nullptr : it->second.data();
}

std::string DescribeModelFile( const char *name )
{
    g_probe       = std::make_unique<Model>();
    g_probe->name = name;
    Load( *g_probe );
    std::string text = DescribeModel( kProbeIndex );
    g_probe.reset();
    return text;
}

std::string DescribeModel( int modelindex )
{
    Model *m = GetTiki( modelindex );
    if ( !m ) {
        return "";
    }
    char line[ 512 ];
    Com_sprintf( line, sizeof( line ), "%s anims %d surfaces %d tags %d skins %d bounds %.3f %.3f %.3f %.3f %.3f %.3f\n",
                 m->name.c_str(), int( m->anims.size() ), int( m->surfaces.size() ), int( m->tags.size() ),
                 NumSkins( modelindex ), m->mins[ 0 ], m->mins[ 1 ], m->mins[ 2 ], m->maxs[ 0 ], m->maxs[ 1 ],
                 m->maxs[ 2 ] );
    std::string text = line;
    for ( size_t i = 0; i < m->anims.size(); i++ ) {
        vec3_t delta;
        Anim_Delta( modelindex, int( i ), delta );
        Com_sprintf( line, sizeof( line ), "  %d %s frames %d time %.4f frametime %.4f delta %.3f %.3f %.3f flags %d\n",
                     int( i ), m->def.anims[ i ].alias.c_str(), Anim_NumFrames( modelindex, int( i ) ),
                     Anim_Time( modelindex, int( i ) ), Frame_Time( modelindex, int( i ), 0 ), delta[ 0 ], delta[ 1 ],
                     delta[ 2 ], Anim_Flags( modelindex, int( i ) ) );
        text += line;
    }
    return text;
}

} // namespace fc

extern "C" {

void FC_ClearModels( void )
{
    for ( auto &entry : fc::g_models ) {
        if ( entry.second.aliases ) {
            Alias_ListDelete( entry.second.aliases );
        }
    }
    fc::g_models.clear();   // the loaded data stays in g_loaded for later levels
}

void FC_ModelChanged( int modelindex )
{
    auto it = fc::g_models.find( modelindex );
    if ( it != fc::g_models.end() ) {
        if ( it->second.aliases ) {
            Alias_ListDelete( it->second.aliases );
        }
        fc::g_models.erase( it );
    }
}

int FC_BadHandleCount( void )
{
    return fc::g_badHandles;
}

} // extern "C"
