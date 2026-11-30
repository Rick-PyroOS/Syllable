/*
 *  SyslogDemo: logging from plain C with syslog() (way 2 of the three in
 *  README.md).
 *
 *  This is the same <syslog.h> API as on any Unix: openlog(), syslog(),
 *  setlogmask(), closelog().  What is Syllable's own is the library behind
 *  it: glibc's syslog() writes to the /dev/log socket, which Syllable
 *  doesn't have, so a program links libsyslog first (-lsyslog, before libc;
 *  in this tree: LIBS libsyslog in CMakeLists.txt).  Its syslog() sends each
 *  line to syslogserver, which writes it to
 *
 *      /var/log/system.log                      (every line)
 *      /var/log/services/app/syslogdemo-c.log   (this tag's own file)
 *
 *  A ported Unix program needs no source change at all, only -lsyslog.
 *
 *  syslog() never waits: if syslogserver isn't running (or its port is
 *  full) the line goes to stderr when the program runs under init or
 *  asked for LOG_CONS, else nowhere (as glibc drops it without a syslogd).
 */
#include <stdio.h>
#include <errno.h>
#include <syslog.h>
#include <atheos/msgport.h>

#include "syslog_c.h"

/* Is syslogserver there?  Only for the status line: syslog() itself
   doesn't say whether the line got anywhere. */
static int syslogserver_is_up( void )
{
	return find_port( "l:syslog_server" ) >= 0;
}

void syslogdemo_c_open( void )
{
	/* ident: the tag.  "app/<name>" is the convention for applications;
	   the "/" makes a folder: services/app/syslogdemo-c.log.
	   LOG_PID: glibc's way of asking for the pid in the line; Syllable's
	   log always has it ("app/syslogdemo-c[312]?"), so it changes nothing
	   here, but keeps the call portable.
	   LOG_USER: the facility.  Syllable's log has no facilities (the tag
	   says where a line is from); it is accepted and ignored. */
	openlog( SYSLOGDEMO_C_TAG, LOG_PID, LOG_USER );
}

void syslogdemo_c_close( void )
{
	closelog();
}

int syslogdemo_c_send( int nLevel, const char *pzText )
{
	/* Always pass the text as an argument, never as the format: a "%" in
	   what the user typed would be read as a conversion */
	syslog( nLevel, "%s", pzText );
	return syslogserver_is_up();
}

int syslogdemo_c_selftest( const char *pzToken )
{
	static const char *apzLevel[] = { "emerg", "alert", "crit", "err", "warning", "notice", "info", "debug" };
	int nSent = 0;
	int i;

	syslogdemo_c_open();

	/* One line at each of syslog's eight levels.  LOG_EMERG ... LOG_DEBUG
	   are 0 ... 7; in the log the level is a word: "warning:". */
	for( i = LOG_EMERG; i <= LOG_DEBUG; i++ )
	{
		syslog( i, "selftest syslog %s %s", apzLevel[i], pzToken );
		nSent++;
	}

	/* %m is strerror( errno ), as in glibc */
	errno = ENOENT;
	syslog( LOG_ERR, "selftest syslog errno %s: %m", pzToken );
	nSent++;

	/* setlogmask(): which levels get through.  LOG_UPTO( LOG_INFO ) is
	   emerg ... info, so this debug line goes nowhere. */
	setlogmask( LOG_UPTO( LOG_INFO ) );
	syslog( LOG_DEBUG, "selftest syslog masked %s", pzToken );
	setlogmask( LOG_UPTO( LOG_DEBUG ) );

	syslogdemo_c_close();
	return nSent;
}
