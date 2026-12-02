/*
 *  syslog_test: a plain C program that logs with syslog(), linked with
 *  libsyslog (-lsyslog) the way a ported daemon would be: no other change.
 *  init_test runs it and looks for its lines in /var/log/system.log.
 *  Test images only.
 *
 *      syslog_test TAG TOKEN [COUNT]
 *
 *  Logs, tagged TAG (openlog() with LOG_PID):
 *      warning  "syslog warning TOKEN"
 *      debug    "syslog masked TOKEN"        (setlogmask() up to notice: not sent)
 *      err      "syslog errno TOKEN: No such file or directory"   (%m)
 *      info     "syslog line TOKEN N ..."    COUNT times (default 0)
 */
#include <stdio.h>
#include <stdlib.h>
#include <errno.h>
#include <syslog.h>

int main( int argc, char **argv )
{
	int i, nCount;
	const char *pzToken;
	if( argc < 3 )
	{
		fprintf( stderr, "usage: syslog_test TAG TOKEN [COUNT]\n" );
		return 2;
	}
	pzToken = argv[2];
	nCount = argc > 3 ? atoi( argv[3] ) : 0;
	openlog( argv[1], LOG_PID, LOG_DAEMON );
	syslog( LOG_WARNING, "syslog warning %s", pzToken );
	setlogmask( LOG_UPTO( LOG_NOTICE ) );
	syslog( LOG_DEBUG, "syslog masked %s", pzToken );
	setlogmask( 0xff );
	errno = ENOENT;
	syslog( LOG_ERR, "syslog errno %s: %m", pzToken );
	for( i = 0; i < nCount; i++ )
		syslog( LOG_INFO, "syslog line %s %d with some more text to fill the line", pzToken, i );
	closelog();
	return 0;
}
