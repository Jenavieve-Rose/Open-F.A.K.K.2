/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * Open-F.A.K.K.2 - chunk 9.5: the installed app's session log.
 *
 * Everything the console prints goes to
 * ~/Library/Logs/Open-F.A.K.K.2/openfakk2.log from the first line on, so a
 * player can send it with a bug report (Console.app shows it under Log
 * Reports). The five sessions before are kept as openfakk2-1.log (newest)
 * to openfakk2-5.log. It is written only when the program runs from an app
 * bundle, so the tests and the bare build-folder program leave no logs;
 * FAKK2_LOG=1 forces it on, FAKK2_LOG=0 off.
 */
#include <errno.h>
#include <execinfo.h>
#include <mach-o/dyld.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "../qcommon/q_shared.h"
#include "../qcommon/qcommon.h"
#include "sys_local.h"

#define LOG_KEEP 5

static FILE *sys_logFile;
static int   sys_logState; /* 0 not tried yet, 1 open, -1 off */

static int Sys_LogWanted( void )
{
	const char *env = getenv( "FAKK2_LOG" );
	char        exe[PATH_MAX];
	uint32_t    size = sizeof( exe );

	if ( env && env[0] ) {
		return env[0] != '0';
	}
	if ( _NSGetExecutablePath( exe, &size ) != 0 ) {
		return 0;
	}
	return strstr( exe, ".app/Contents/MacOS/" ) != NULL;
}

static void Sys_LogOpen( void )
{
	const char *home = getenv( "HOME" );
	char        dir[PATH_MAX], from[PATH_MAX], to[PATH_MAX];
	time_t      now;
	int         i;

	sys_logState = -1;
	if ( !Sys_LogWanted( ) || !home || !home[0] ) {
		return;
	}
	{
		static const char *const levels[] = { "/Library", "/Library/Logs", ( "/Library/Logs/" HOMEPATH_NAME ) };
		for ( i = 0; i < 3; i++ ) {
			snprintf( dir, sizeof( dir ), "%s%s", home, levels[i] );
			if ( mkdir( dir, 0755 ) != 0 && errno != EEXIST ) {
				return;
			}
		}
	}

	/* openfakk2-4 -> -5, ..., openfakk2 -> -1 */
	for ( i = LOG_KEEP - 1; i >= 0; i-- ) {
		if ( i == 0 ) {
			snprintf( from, sizeof( from ), "%s/openfakk2.log", dir );
		} else {
			snprintf( from, sizeof( from ), "%s/openfakk2-%d.log", dir, i );
		}
		snprintf( to, sizeof( to ), "%s/openfakk2-%d.log", dir, i + 1 );
		rename( from, to );
	}

	snprintf( from, sizeof( from ), "%s/openfakk2.log", dir );
	sys_logFile = fopen( from, "w" );
	if ( !sys_logFile ) {
		return;
	}
	sys_logState = 1;
	now = time( NULL );
	fprintf( sys_logFile, "Open-F.A.K.K.2 session log, started %s", ctime( &now ) );
	fflush( sys_logFile );
}

/* Writes one console message, without its colour codes, and flushes, so the
   log is whole up to a crash. */
void Sys_LogFileWrite( const char *msg )
{
	char        line[MAXPRINTMSG];
	size_t      n = 0;
	const char *p;

	if ( sys_logState == 0 ) {
		Sys_LogOpen( );
	}
	if ( sys_logState != 1 || !msg ) {
		return;
	}
	for ( p = msg; *p && n < sizeof( line ) - 1; p++ ) {
		if ( Q_IsColorString( p ) ) {
			p++;
			continue;
		}
		line[n++] = *p;
	}
	line[n] = '\0';
	fputs( line, sys_logFile );
	fflush( sys_logFile );
}

/* From the fatal-signal handler: the signal and a backtrace, so the log on
   its own shows where the game stopped; the full report, with every thread,
   is the .ips macOS writes to ~/Library/Logs/DiagnosticReports. */
void Sys_LogFileSignal( int signum )
{
	void *frames[128];
	int   n;

	if ( sys_logState != 1 ) {
		return;
	}
	fprintf( sys_logFile, "\nReceived signal %d. macOS writes the crash report to "
	                      "~/Library/Logs/DiagnosticReports (openfakk2-*.ips).\nBacktrace:\n", signum );
	fflush( sys_logFile );
	n = backtrace( frames, (int)( sizeof( frames ) / sizeof( frames[0] ) ) );
	backtrace_symbols_fd( frames, n, fileno( sys_logFile ) );
}

void Sys_LogFileClose( void )
{
	if ( sys_logFile ) {
		fclose( sys_logFile );
		sys_logFile = NULL;
	}
	sys_logState = -1;
}
