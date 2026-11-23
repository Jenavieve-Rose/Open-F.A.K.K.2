/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Open-F.A.K.K.2 - FAKK2 alias lists and the babble dialog system (chunk 4.4).
 *
 * The structures are Ritual's (game/shared/alias.h): the game module walks a
 * model's list itself when it saves (ArchiveAliases in g_main.cpp), so the
 * engine must build lists in exactly that layout. The behaviour follows
 * Ritual's "Dialog System" document (fakk2-master/docs):
 *
 *   alias <alias> <real name> [global] [stop] [timeout <s>] [maxuse <n>] [weight <w>]
 *
 * A random pick (Alias_ListFindRandom) chooses by weight among the aliases
 * that start with the name asked for (snd_taunt -> snd_taunt1 .. snd_taunt9).
 * A dialog pick (Alias_ListFindDialog) plays the lines of a range in order,
 * or by weight with "randompick", skipping any a stop, maxuse or timeout rule
 * holds back and any already played in this pass; once every line has been
 * played the pass starts again. Counts are kept per actor unless the alias is
 * global. New aliases go to the front of the data list, as in the engine
 * openmohaa descends from; the retail saves record the order (T4.11).
 *
 * This replaces openmohaa's alias.c, whose nodes have MOHAA's layout. */

#include "fc_engine.h"
#include "fakkcompat.h"

#include <ctype.h>

#define MAX_FOUND	256

static AliasList_t	*fc_globalAliases;

/* The clock for timeouts: the server's level time in milliseconds. */
static int FC_AliasNow( void )
{
	return FC_LevelTimeMsec();
}

static void CopyLower( char *dest, const char *src, size_t size )
{
	size_t i;

	for ( i = 0; i + 1 < size && src[ i ]; i++ ) {
		dest[ i ] = (char)tolower( (unsigned char)src[ i ] );
	}
	dest[ i ] = 0;
}

AliasList_t *AliasList_New( const char *name )
{
	AliasList_t *list = Z_TagMalloc( sizeof( AliasList_t ), TAG_TIKI );

	Com_Memset( list, 0, sizeof( *list ) );
	if ( name ) {
		Q_strncpyz( list->name, name, sizeof( list->name ) );
	}
	return list;
}

static void FreeActors( AliasListNode_t *node )
{
	AliasActorNode_t *actor;
	AliasActorNode_t *next;

	for ( actor = node->actor_list; actor; actor = next ) {
		next = actor->next;
		Z_Free( actor );
	}
	node->actor_list = NULL;
}

void Alias_ListClear( AliasList_t *list )
{
	AliasListNode_t *node;
	AliasListNode_t *next;

	if ( !list ) {
		return;
	}
	if ( list->sorted_list ) {
		Z_Free( list->sorted_list );
	}
	for ( node = list->data_list; node; node = next ) {
		next = node->next;
		FreeActors( node );
		Z_Free( node );
	}
	list->num_in_list = 0;
	list->dirty = qfalse;
	list->sorted_list = NULL;
	list->data_list = NULL;
}

void Alias_ListDelete( AliasList_t *list )
{
	if ( !list ) {
		return;
	}
	Alias_ListClear( list );
	Z_Free( list );
}

void Alias_ListClearActors( AliasList_t *list )
{
	AliasListNode_t *node;

	if ( !list ) {
		return;
	}
	for ( node = list->data_list; node; node = node->next ) {
		FreeActors( node );
	}
}

/* The parameters after an alias's real name. */
static void ParseParameters( AliasListNode_t *node, const char *parameters )
{
	const char	*p = parameters;
	const char	*token;

	if ( !p ) {
		return;
	}
	for ( ;; ) {
		token = COM_Parse( (char **)&p );
		if ( !token[ 0 ] ) {
			break;
		}
		if ( !Q_stricmp( token, "global" ) ) {
			node->global_flag = qtrue;
		} else if ( !Q_stricmp( token, "stop" ) ) {
			node->stop_flag = qtrue;
		} else if ( !Q_stricmp( token, "timeout" ) ) {
			node->timeout = (float)atof( COM_Parse( (char **)&p ) );
		} else if ( !Q_stricmp( token, "maxuse" ) ) {
			node->maximum_use = atoi( COM_Parse( (char **)&p ) );
		} else if ( !Q_stricmp( token, "weight" ) ) {
			node->weight = (float)atof( COM_Parse( (char **)&p ) );
		} else {
			Com_DPrintf( "Unknown parameter %s for alias %s\n", token, node->alias_name );
		}
	}
}

static int CompareNodes( const void *a, const void *b )
{
	const AliasListNode_t *n1 = *(const AliasListNode_t * const *)a;
	const AliasListNode_t *n2 = *(const AliasListNode_t * const *)b;

	return strcmp( n1->alias_name, n2->alias_name );
}

void Alias_ListSort( AliasList_t *list )
{
	AliasListNode_t	*node;
	int				i;

	if ( !list->dirty ) {
		return;
	}
	if ( list->sorted_list ) {
		Z_Free( list->sorted_list );
		list->sorted_list = NULL;
	}
	if ( list->num_in_list > 0 ) {
		list->sorted_list = Z_TagMalloc( list->num_in_list * (int)sizeof( AliasListNode_t * ), TAG_TIKI );
		for ( i = 0, node = list->data_list; node && i < list->num_in_list; i++, node = node->next ) {
			list->sorted_list[ i ] = node;
		}
		qsort( list->sorted_list, (size_t)list->num_in_list, sizeof( AliasListNode_t * ), CompareNodes );
	}
	list->dirty = qfalse;
}

AliasListNode_t *Alias_ListFindNode( AliasList_t *list, const char *alias )
{
	char	key[ MAX_ALIAS_NAME_LENGTH ];
	int		l, r, m, diff;

	if ( !list || !alias ) {
		return NULL;
	}
	Alias_ListSort( list );
	CopyLower( key, alias, sizeof( key ) );

	l = 0;
	r = list->num_in_list - 1;
	while ( l <= r ) {
		m = ( l + r ) / 2;
		diff = strcmp( key, list->sorted_list[ m ]->alias_name );
		if ( !diff ) {
			return list->sorted_list[ m ];
		}
		if ( diff > 0 ) {
			l = m + 1;
		} else {
			r = m - 1;
		}
	}
	return NULL;
}

const char *Alias_ListFind( AliasList_t *list, const char *alias )
{
	AliasListNode_t *node = Alias_ListFindNode( list, alias );

	return node ? node->real_name : NULL;
}

qboolean Alias_ListAdd( AliasList_t *list, const char *alias, const char *name, const char *parameters )
{
	AliasListNode_t	*node;
	char			key[ MAX_ALIAS_NAME_LENGTH ];

	if ( !list || !alias || !name ) {
		return qfalse;
	}
	CopyLower( key, alias, sizeof( key ) );

	for ( node = list->data_list; node; node = node->next ) {
		if ( !strcmp( node->alias_name, key ) ) {
			if ( Q_stricmp( node->real_name, name ) ) {
				Com_DPrintf( "Duplicate alias %s in list %s\n", alias, list->name );
			}
			return qtrue;
		}
	}

	node = Z_TagMalloc( sizeof( AliasListNode_t ), TAG_TIKI );
	Com_Memset( node, 0, sizeof( *node ) );
	Q_strncpyz( node->alias_name, key, sizeof( node->alias_name ) );
	Q_strncpyz( node->real_name, name, sizeof( node->real_name ) );
	node->weight = 1.0f;
	ParseParameters( node, parameters );

	node->next = list->data_list;
	list->data_list = node;
	list->num_in_list++;
	list->dirty = qtrue;
	return qtrue;
}

float randweight( void )
{
	return (float)( rand() & 0x7fff ) / (float)0x8000;
}

/* The aliases that start with `alias`, excluding longer names that continue
 * with an underscore (snd_door must not pick snd_door_stop1). */
static int FindRange( AliasList_t *list, const char *alias, AliasListNode_t **found, int max, float *totalWeight )
{
	char	key[ MAX_ALIAS_NAME_LENGTH ];
	size_t	len;
	int		i, count;

	*totalWeight = 0;
	if ( !list || !alias || !alias[ 0 ] ) {
		return 0;
	}
	Alias_ListSort( list );
	CopyLower( key, alias, sizeof( key ) );
	len = strlen( key );

	count = 0;
	for ( i = 0; i < list->num_in_list && count < max; i++ ) {
		AliasListNode_t *node = list->sorted_list[ i ];

		if ( strncmp( key, node->alias_name, len ) || node->alias_name[ len ] == '_' ) {
			continue;
		}
		found[ count++ ] = node;
		*totalWeight += node->weight;
	}
	return count;
}

void Alias_ListFindRandomRange( AliasList_t *list, const char *alias, int *min_index, int *max_index, float *total_weight )
{
	AliasListNode_t	*found[ MAX_FOUND ];
	int				count, i;

	*min_index = -1;
	*max_index = -1;
	*total_weight = 0;
	count = FindRange( list, alias, found, MAX_FOUND, total_weight );
	if ( !count ) {
		return;
	}
	for ( i = 0; i < list->num_in_list; i++ ) {
		if ( list->sorted_list[ i ] == found[ 0 ] ) {
			*min_index = i;
		}
		if ( list->sorted_list[ i ] == found[ count - 1 ] ) {
			*max_index = i;
		}
	}
}

const char *Alias_ListFindRandom( AliasList_t *list, const char *alias )
{
	AliasListNode_t	*found[ MAX_FOUND ];
	float			total, pick, sum;
	int				count, i;

	count = FindRange( list, alias, found, MAX_FOUND, &total );
	if ( !count ) {
		return NULL;
	}
	pick = randweight() * total;
	sum = 0;
	for ( i = 0; i < count; i++ ) {
		sum += found[ i ]->weight;
		if ( sum > pick ) {
			return found[ i ]->real_name;
		}
	}
	return found[ count - 1 ]->real_name;
}

void Alias_ListDump( AliasList_t *list )
{
	int i;

	if ( !list ) {
		return;
	}
	Alias_ListSort( list );
	Com_Printf( "Alias list %s: %d aliases\n", list->name, list->num_in_list );
	for ( i = 0; i < list->num_in_list; i++ ) {
		AliasListNode_t *node = list->sorted_list[ i ];
		Com_Printf( "%-32s %-48s weight %g\n", node->alias_name, node->real_name, node->weight );
	}
}

int Alias_IsGlobal( AliasListNode_t *node, int actor_number )
{
	return node->global_flag || actor_number < 0;
}

AliasActorNode_t *Alias_FindActor( AliasListNode_t *node, int actor_number )
{
	AliasActorNode_t *actor;

	for ( actor = node->actor_list; actor; actor = actor->next ) {
		if ( actor->actor_number == actor_number ) {
			return actor;
		}
	}
	return NULL;
}

static AliasActorNode_t *AddActor( AliasListNode_t *node, int actor_number )
{
	AliasActorNode_t *actor = Alias_FindActor( node, actor_number );

	if ( actor ) {
		return actor;
	}
	actor = Z_TagMalloc( sizeof( AliasActorNode_t ), TAG_TIKI );
	Com_Memset( actor, 0, sizeof( *actor ) );
	actor->actor_number = actor_number;
	actor->next = node->actor_list;
	node->actor_list = actor;
	return actor;
}

/* The counters a dialog line keeps for one speaker. */
typedef struct {
	int		*times;
	byte	*playedThisLoop;
	int		*lastTime;
} dialogState_t;

static void StateFor( AliasListNode_t *node, int actor_number, qboolean create, dialogState_t *out )
{
	static int	zeroTimes, zeroLast;
	static byte	zeroLoop;

	if ( Alias_IsGlobal( node, actor_number ) ) {
		out->times = &node->number_of_times_played;
		out->playedThisLoop = &node->been_played_this_loop;
		out->lastTime = &node->last_time_played;
		return;
	}
	if ( create ) {
		AliasActorNode_t *actor = AddActor( node, actor_number );

		out->times = &actor->number_of_times_played;
		out->playedThisLoop = &actor->been_played_this_loop;
		out->lastTime = &actor->last_time_played;
		return;
	}
	{
		AliasActorNode_t *actor = Alias_FindActor( node, actor_number );

		if ( actor ) {
			out->times = &actor->number_of_times_played;
			out->playedThisLoop = &actor->been_played_this_loop;
			out->lastTime = &actor->last_time_played;
			return;
		}
	}
	zeroTimes = zeroLast = 0;
	zeroLoop = 0;
	out->times = &zeroTimes;
	out->playedThisLoop = &zeroLoop;
	out->lastTime = &zeroLast;
}

/* Whether a line may be said now: stop, maxuse and timeout rules. */
static qboolean Allowed( const AliasListNode_t *node, const dialogState_t *state, int now )
{
	if ( node->stop_flag && *state->times > 0 ) {
		return qfalse;
	}
	if ( node->maximum_use > 0 && *state->times >= node->maximum_use ) {
		return qfalse;
	}
	if ( node->timeout > 0 && *state->times > 0 && now - *state->lastTime < (int)( node->timeout * 1000.0f ) ) {
		return qfalse;
	}
	return qtrue;
}

const char *Alias_ListFindDialog( AliasList_t *list, const char *alias, int random, int actor_number )
{
	AliasListNode_t	*found[ MAX_FOUND ];
	AliasListNode_t	*usable[ MAX_FOUND ];
	dialogState_t	state;
	float			total, weight, pick, sum;
	int				count, numUsable, pass, i;
	int				now = FC_AliasNow();
	AliasListNode_t	*chosen = NULL;

	count = FindRange( list, alias, found, MAX_FOUND, &total );
	if ( !count ) {
		return NULL;
	}

	/* A pass plays each allowed line once; when none is left, a new pass. */
	for ( pass = 0; pass < 2 && !chosen; pass++ ) {
		numUsable = 0;
		weight = 0;
		for ( i = 0; i < count; i++ ) {
			StateFor( found[ i ], actor_number, qfalse, &state );
			if ( !Allowed( found[ i ], &state, now ) || *state.playedThisLoop ) {
				continue;
			}
			usable[ numUsable++ ] = found[ i ];
			weight += found[ i ]->weight;
		}

		if ( !numUsable ) {
			/* start a new pass over the range */
			for ( i = 0; i < count; i++ ) {
				StateFor( found[ i ], actor_number, qfalse, &state );
				*state.playedThisLoop = 0;
			}
			continue;
		}

		if ( random ) {
			pick = randweight() * weight;
			sum = 0;
			chosen = usable[ numUsable - 1 ];
			for ( i = 0; i < numUsable; i++ ) {
				sum += usable[ i ]->weight;
				if ( sum > pick ) {
					chosen = usable[ i ];
					break;
				}
			}
		} else {
			chosen = usable[ 0 ];
		}
	}

	if ( !chosen ) {
		return NULL;
	}

	StateFor( chosen, actor_number, qtrue, &state );
	( *state.times )++;
	*state.playedThisLoop = 1;
	*state.lastTime = now;
	return chosen->real_name;
}

void Alias_ListUpdateDialog( AliasList_t *list, const char *alias, int number_of_times_played, byte been_played_this_loop, int last_time_played )
{
	AliasListNode_t *node = Alias_ListFindNode( list, alias );

	if ( !node ) {
		return;
	}
	node->number_of_times_played = number_of_times_played;
	node->been_played_this_loop = been_played_this_loop;
	node->last_time_played = last_time_played;
}

void Alias_ListAddActorDialog( AliasList_t *list, const char *alias, int actor_number, int number_of_times_played, byte been_played_this_loop, int last_time_played )
{
	AliasListNode_t		*node = Alias_ListFindNode( list, alias );
	AliasActorNode_t	*actor;

	if ( !node ) {
		return;
	}
	actor = AddActor( node, actor_number );
	actor->number_of_times_played = number_of_times_played;
	actor->been_played_this_loop = been_played_this_loop;
	actor->last_time_played = last_time_played;
}

/* ---- the global list (gi.GlobalAlias_*, and the client's sounds later) ---- */

static AliasList_t *GlobalList( void )
{
	if ( !fc_globalAliases ) {
		fc_globalAliases = AliasList_New( "global" );
	}
	return fc_globalAliases;
}

const char *Alias_Find( const char *alias )
{
	return Alias_ListFind( GlobalList(), alias );
}

qboolean Alias_Add( const char *alias, const char *name, const char *parameters )
{
	return Alias_ListAdd( GlobalList(), alias, name, parameters );
}

qboolean Alias_Delete( const char *alias )
{
	AliasList_t		*list = GlobalList();
	AliasListNode_t	**link;
	char			key[ MAX_ALIAS_NAME_LENGTH ];

	CopyLower( key, alias, sizeof( key ) );
	for ( link = &list->data_list; *link; link = &( *link )->next ) {
		if ( !strcmp( ( *link )->alias_name, key ) ) {
			AliasListNode_t *node = *link;

			*link = node->next;
			FreeActors( node );
			Z_Free( node );
			list->num_in_list--;
			list->dirty = qtrue;
			return qtrue;
		}
	}
	return qfalse;
}

const char *Alias_FindRandom( const char *alias )
{
	return Alias_ListFindRandom( GlobalList(), alias );
}

void Alias_Dump( void )
{
	Alias_ListDump( GlobalList() );
}

void Alias_Clear( void )
{
	if ( fc_globalAliases ) {
		Alias_ListDelete( fc_globalAliases );
		fc_globalAliases = NULL;
	}
}
